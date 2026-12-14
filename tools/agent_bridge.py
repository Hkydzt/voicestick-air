
#!/usr/bin/env python3
"""VoiceStick Agent reminder bridge.

Agents POST completion events to :17860/agent/complete; this bridge queues them
FIFO and broadcasts the current alert to VoiceStick over Wi-Fi UDP :17861.
The device ACKs with {"type":"ack","id":...} on :17862; the bridge then opens
the configured Claude Desktop window or URL and advances the queue.
"""
import base64, io, json, os, socket, struct, subprocess, threading, time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

HTTP_PORT = int(os.environ.get("VOICESTICK_AGENT_PORT", "17860"))
UDP_DEVICE_PORT = 17861
UDP_ACK_PORT = 17862
TOKEN = os.environ.get("VOICESTICK_AGENT_TOKEN", "")
BROADCAST = os.environ.get("VOICESTICK_AGENT_BROADCAST", "255.255.255.255")

lock = threading.Lock()
queue = []                 # FIFO items; each has id/agent/title/message/icon/open/seq
next_seq = 1
current_id = None
last_broadcast = 0.0


def load_icon(item):
    if item.get("icon_rgb565_base64"):
        raw = base64.b64decode(item["icon_rgb565_base64"])
        return raw[:2048].ljust(2048, b"\0")
    png = item.get("icon_png_base64")
    if png:
        try:
            from PIL import Image
            im = Image.open(io.BytesIO(base64.b64decode(png))).convert("RGBA").resize((32, 32))
            out = bytearray()
            for r, g, b, a in im.getdata():
                # composite on dark background, then RGB565 little-endian
                r = r * a // 255; g = g * a // 255; b = b * a // 255
                v = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
                out += struct.pack("<H", v)
            return bytes(out)
        except Exception as e:
            print("icon decode failed:", e)
    path = item.get("icon_png_path")
    if path and os.path.exists(path):
        try:
            return load_icon({"icon_png_base64": base64.b64encode(open(path, "rb").read()).decode()})
        except Exception as e:
            print("icon path failed:", e)
    return None


def open_target(item):
    target = item.get("open") or {}
    kind = target.get("kind", "")
    try:
        if kind == "claude_desktop":
            ps = r'''
$p = Get-Process Claude -ErrorAction SilentlyContinue | Select-Object -First 1
if ($p) {
  Add-Type @"
using System;
using System.Runtime.InteropServices;
public class Win { [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
[DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int c); }
"@
  [Win]::ShowWindow($p.MainWindowHandle, 9) | Out-Null
  [Win]::SetForegroundWindow($p.MainWindowHandle) | Out-Null
} else { Start-Process "claude://" }
'''
            subprocess.run(["powershell", "-NoProfile", "-Command", ps], timeout=10,
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        elif kind == "url" and target.get("url"):
            os.startfile(target["url"])
        elif target.get("url"):
            os.startfile(target["url"])
    except Exception as e:
        print("open target failed:", e)


def current_item():
    with lock:
        return queue[0] if queue else None


def send_current(sock):
    global current_id, last_broadcast
    with lock:
        if not queue:
            current_id = None
            return
        item = queue[0]
        count = len(queue)
        current_id = item["id"]
        meta = {
            "type": "agent", "id": item["id"], "agent": item.get("agent", "Agent"),
            "title": item.get("title", "任务完成"), "message": item.get("message", ""),
            "index": 1, "count": count, "icon_chunks": 2 if item.get("icon") else 0,
        }
        icon = item.get("icon")
        payload = json.dumps(meta, ensure_ascii=False).encode("utf-8")
        sock.sendto(payload, (BROADCAST, UDP_DEVICE_PORT))
        if icon:
            for i in range(2):
                chunk = icon[i * 1024:(i + 1) * 1024]
                pkt = b"AIVS" + bytes([2, i, 2, 0]) + chunk
                sock.sendto(pkt, (BROADCAST, UDP_DEVICE_PORT))
        last_broadcast = time.time()


def udp_loop():
    global last_broadcast
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
    sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    sock.bind(("", UDP_ACK_PORT))
    sock.settimeout(1.0)
    while True:
        try:
            data, peer = sock.recvfrom(2048)
            try:
                msg = json.loads(data.decode("utf-8"))
            except Exception:
                continue
            if msg.get("type") != "ack":
                continue
            ack_id = msg.get("id", "")
            with lock:
                if not queue or queue[0]["id"] != ack_id:
                    continue
                done = queue.pop(0)
            print("ACK", ack_id, "remaining", len(queue))
            threading.Thread(target=open_target, args=(done,), daemon=True).start()
            with lock:
                last_broadcast = 0
        except socket.timeout:
            pass
        except Exception as e:
            print("udp error:", e)
            time.sleep(0.2)
        cur = current_item()
        if cur and time.time() - last_broadcast > 2.5:
            try:
                send_current(sock)
            except Exception as e:
                print("broadcast error:", e)


class Handler(BaseHTTPRequestHandler):
    def _send(self, code, obj):
        body = json.dumps(obj, ensure_ascii=False).encode("utf-8")
        self.send_response(code)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_POST(self):
        global next_seq
        if self.path.split("?")[0] != "/agent/complete":
            self._send(404, {"error": "not_found"}); return
        if TOKEN and self.headers.get("X-Agent-Token") != TOKEN:
            self._send(401, {"error": "unauthorized"}); return
        try:
            n = int(self.headers.get("Content-Length", "0"))
            obj = json.loads(self.rfile.read(n).decode("utf-8"))
            if not obj.get("id"):
                raise ValueError("id required")
            icon = load_icon(obj)
            with lock:
                # dedupe by id; same agent update in place, keep original FIFO slot
                for existing in queue:
                    if existing["id"] == obj["id"]:
                        existing.update({
                            "agent": obj.get("agent", existing.get("agent", "Agent")),
                            "title": obj.get("title", existing.get("title", "任务完成")),
                            "message": obj.get("message", existing.get("message", "")),
                            "open": obj.get("open", existing.get("open", {})),
                            "icon": icon or existing.get("icon"),
                        })
                        self._send(200, {"queued": False, "duplicate": True, "position": queue.index(existing) + 1})
                        return
                item = {
                    "id": str(obj["id"]), "agent": obj.get("agent", "Agent"),
                    "title": obj.get("title", "任务完成"), "message": obj.get("message", ""),
                    "open": obj.get("open", {}), "icon": icon,
                    "seq": next_seq,
                }
                next_seq += 1
                queue.append(item)
                position = len(queue)
            self._send(200, {"queued": True, "position": position})
        except Exception as e:
            self._send(400, {"error": str(e)})

    def log_message(self, fmt, *args):
        print("http", fmt % args)


if __name__ == "__main__":
    print(f"VoiceStick Agent bridge HTTP :{HTTP_PORT}, UDP :{UDP_DEVICE_PORT} -> ack :{UDP_ACK_PORT}")
    threading.Thread(target=udp_loop, daemon=True).start()
    ThreadingHTTPServer(("0.0.0.0", HTTP_PORT), Handler).serve_forever()
