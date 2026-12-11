#!/usr/bin/env python3
"""VoiceStick 姿态实时监视器：直接通过 BLE 连接设备，打印加速度与倾斜。

不经过 VoiceStick 客户端，也不读日志。运行前请先关闭 VoiceStick 客户端
（同一设备通常只能被一个中心连接）。首次使用如提示需要配对，请按住设备的
侧键 3 秒打开配对窗口，或在 Windows 设置里配对一次。

用法:
  python tilt_monitor.py                 # 自动扫描名字以 VS 开头的设备
  python tilt_monitor.py --name VS-FC30
  python tilt_monitor.py --address AA:BB:CC:DD:EE:FF
  python tilt_monitor.py --seconds 20    # 跑 20 秒后自动退出（测试用）
"""
import argparse, asyncio, json, math, struct, sys, time

from bleak import BleakClient, BleakScanner

# 默认设备地址（可从 Windows 已配对设备里查到；VS-FC30）。重连广播通常不可发现，
# 所以扫描失败时回退到这个地址。换设备/重新配对后用 --address 指定。
FALLBACK_ADDRESS = "1C:E4:CB:65:FC:32"

SERVICE_UUID = "8f2f0b84-6e6f-4b23-88f7-3a3ceafc5100"
STREAM_TX_UUID = "8f2f0b84-6e6f-4b23-88f7-3a3ceafc5101"  # device->app notify (imu/audio/input)
CONTROL_TX_UUID = "8f2f0b84-6e6f-4b23-88f7-3a3ceafc5102" # device->app notify (rpc/events)
CONTROL_RX_UUID = "8f2f0b84-6e6f-4b23-88f7-3a3ceafc5103" # app->device write (rpc)

TYPE_IMU = 0x03
TYPE_CTRL_JSON = 0x10
TYPE_CTRL_CHUNK = 0x1F

DIR_NAMES = {0: "左倾", 1: "右倾", 2: "前倾", 3: "后倾"}


def frame_json(obj):
    payload = json.dumps(obj, separators=(",", ":")).encode("utf-8")
    return struct.pack("<BBH", 2, TYPE_CTRL_JSON, len(payload)) + payload


class Tilt:
    """Upright-neutral tilt: at rest gravity is on +Y (ay~1). Tilt in X = left/right,
    tilt in Z = forward/back. Uses |ax| / |az| directly (no drifting baseline)."""
    def __init__(self, trigger=0.40, release=0.18, hold_ms=250):
        self.trigger = trigger; self.release = release; self.hold_ms = hold_ms
        self.armed = True; self.cand = None; self.cand_t = 0

    def update(self, ax, ay, az, now_ms):
        # match the device level dot: horizontal=-ay, vertical=-ax
        h, v = -ay, -ax
        mx, mz = abs(h), abs(v)
        if mx < self.release and mz < self.release:
            self.armed = True; self.cand = None
            return None, (mx, mz)
        if not self.armed:
            return None, (mx, mz)
        roll_dom = mx >= mz
        prim = mx if roll_dom else mz
        if prim < self.trigger:
            self.cand = None; return None, (mx, mz)
        d = (1 if h >= 0 else 0) if roll_dom else (2 if v >= 0 else 3)
        if self.cand != d:
            self.cand = d; self.cand_t = now_ms; return None, (mx, mz)
        if now_ms - self.cand_t >= self.hold_ms:
            self.armed = False; self.cand = None
            return d, (mx, mz)
        return None, (mx, mz)


class Monitor:
    def __init__(self, args):
        self.args = args
        self.client = None
        self.accel_lsb = 8192.0
        self.stream_id = None
        self.tilt = Tilt()
        self.chunks = {}
        self.next_id = 1
        self.frames = 0; self.last_print = 0.0; self.dropped_conn = False
        self.t0 = time.time()

    async def find_device(self):
        if self.args.address:
            return self.args.address
        print("扫描 BLE 设备…")
        found = await BleakScanner.discover(timeout=8.0, return_adv=True)
        cands = []
        for addr, (dev, adv) in found.items():
            name = dev.name or adv.local_name or ""
            if self.args.name:
                if self.args.name.lower() in name.lower():
                    cands.append((addr, name))
            else:
                if name.upper().startswith("VS"):
                    cands.append((addr, name))
        if not cands:
            print("扫描没找到（重连广播一般不可被发现），改用已配对地址:", FALLBACK_ADDRESS)
            return FALLBACK_ADDRESS
        cands.sort()
        addr, name = cands[0]
        print(f"使用设备: {name}  {addr}")
        return addr

    def on_control(self, _sender, data):
        data = bytes(data)
        if len(data) < 2:
            return
        typ = data[1]
        try:
            if typ == TYPE_CTRL_JSON:
                plen = struct.unpack_from("<H", data, 2)[0]
                self.handle_json(data[4:4+plen].decode("utf-8", "ignore"))
            elif typ == TYPE_CTRL_CHUNK:
                plen = struct.unpack_from("<H", data, 2)[0]
                mid, idx, cnt = data[4], data[5], data[6]
                slice_ = data[7:4+plen]
                buf = self.chunks.setdefault(mid, [b"", 0, cnt])
                if buf[2] != cnt:
                    buf[0] = b""; buf[1] = 0; buf[2] = cnt
                if idx == buf[1]:
                    buf[0] += slice_; buf[1] += 1
                    if buf[1] >= buf[2]:
                        msg = buf[0]; del self.chunks[mid]
                        self.handle_json(msg.decode("utf-8", "ignore"))
        except Exception as e:
            print("control parse error:", e)

    def handle_json(self, text):
        try:
            obj = json.loads(text)
        except Exception:
            return
        res = obj.get("result") or {}
        if isinstance(res, dict):
            if "stream_id" in res and "imu" not in res and self.stream_id is None and "buttons_mask" not in res:
                self.stream_id = res["stream_id"]
            if "imu" in res and isinstance(res["imu"], dict):
                v = res["imu"].get("accel_lsb_per_g")
                if v:
                    self.accel_lsb = float(v)
                    print(f"[info] accel_lsb_per_g = {v}, max_lease_ms={res['imu'].get('max_lease_ms')}")
        if "result" in obj and "stream_id" in (obj.get("result") or {}):
            self.stream_id = obj["result"]["stream_id"]
            print(f"[info] imu stream_id = {self.stream_id}")
        if "error" in obj:
            print("[rpc error]", obj.get("error"))

    def on_stream(self, _sender, data):
        data = bytes(data)
        if len(data) < 4 or data[1] != TYPE_IMU:
            return
        plen = struct.unpack_from("<H", data, 2)[0]
        if len(data) < 12:
            return
        ts = struct.unpack_from("<I", data, 8)[0]
        n = (plen - 8) // 2
        if n < 3:
            return
        ax, ay, az = struct.unpack_from("<hhh", data, 12)
        g = self.accel_lsb if self.accel_lsb else 8192.0
        ax, ay, az = ax/g, ay/g, az/g
        self.frames += 1
        now = time.time()
        if now - self.last_print < 0.1:
            return
        self.last_print = now
        d, (mx, mz) = self.tilt.update(ax, ay, az, int(ts))
        axis = "左右" if mx >= mz else "前后"
        line = (f"ax={ax:+.2f} ay={ay:+.2f} az={az:+.2f} | "
                f"|ax|={mx:.2f} |az|={mz:.2f}  [{axis}]")
        fire = ""
        if d is not None:
            fire = f"   >>> 触发 {DIR_NAMES[d]}"
        t = time.strftime("%H:%M:%S") + f".{int((now%1)*1000):03d}"
        print(f"{t}  {line}{fire}")

    async def renew_loop(self):
        while True:
            await asyncio.sleep(1.5)
            if self.stream_id is None:
                continue
            try:
                await self.client.write_gatt_char(
                    CONTROL_RX_UUID,
                    frame_json({"method": "stream.renew", "params": {"stream_id": self.stream_id}}),
                    response=False)
            except Exception:
                return

    async def run(self):
        addr = await self.find_device()
        print("连接中…（若提示配对，请按住设备侧键 3 秒开配对窗口）")
        self.client = BleakClient(addr)
        try:
            await self.client.connect()
        except Exception as e:
            print("首次连接失败，尝试配对后重试:", e)
            try:
                await self.client.connect()
                await self.client.pair()
            except Exception as e2:
                raise SystemExit(f"连接/配对失败: {e2}. 请先在 Windows 设置里配对该设备。")

        await self.client.start_notify(CONTROL_TX_UUID, self.on_control)
        await self.client.start_notify(STREAM_TX_UUID, self.on_stream)

        # best effort: get info (for accel_lsb_per_g)
        try:
            await self.client.write_gatt_char(
                CONTROL_RX_UUID, frame_json({"id": self.next_id, "method": "device.get_info"}), response=False)
            self.next_id += 1
            await asyncio.sleep(0.6)
        except Exception as e:
            print("get_info 失败(用默认 8192):", e)

        # start imu stream
        rate = self.args.rate
        req = {"id": self.next_id, "method": "stream.start",
               "params": {"kind": "imu", "format": {"channels": ["accel"], "rate_hz": rate},
                          "lease_ms": self.args.lease}}
        self.next_id += 1
        await self.client.write_gatt_char(CONTROL_RX_UUID, frame_json(req), response=False)
        for _ in range(20):
            if self.stream_id is not None:
                break
            await asyncio.sleep(0.1)
        if self.stream_id is None:
            print("未拿到 stream_id，尝试继续…")

        asyncio.create_task(self.renew_loop())
        print("开始接收 (Ctrl+C 退出)。请分别做 左倾/右倾/前倾/后倾 各保持约半秒。")
        start = time.time()
        try:
            while True:
                if self.args.seconds and (time.time() - start) >= self.args.seconds:
                    break
                await asyncio.sleep(0.2)
        except (KeyboardInterrupt, asyncio.CancelledError):
            pass
        finally:
            if self.stream_id is not None:
                try:
                    await self.client.write_gatt_char(
                        CONTROL_RX_UUID,
                        frame_json({"id": self.next_id, "method": "stream.stop",
                                    "params": {"stream_id": self.stream_id}}), response=False)
                except Exception:
                    pass
            try:
                await self.client.disconnect()
            except Exception:
                pass
            print("\n已断开。")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--name", default=None)
    ap.add_argument("--address", default=None)
    ap.add_argument("--rate", type=int, default=50)
    ap.add_argument("--lease", type=int, default=5000)
    ap.add_argument("--seconds", type=int, default=0)
    args = ap.parse_args()
    try:
        asyncio.run(Monitor(args).run())
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
