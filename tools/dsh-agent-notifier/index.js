import http from "node:http";
import fs from "node:fs";

export const name = "voicestick-agent-notifier";
export const inject = [];

function post(body) {
  return new Promise((resolve) => {
    const payload = JSON.stringify(body);
    const req = http.request({
      host: "127.0.0.1",
      port: 17860,
      path: "/agent/complete",
      method: "POST",
      headers: { "Content-Type": "application/json", "Content-Length": Buffer.byteLength(payload) },
      timeout: 3000
    }, (res) => { res.resume(); res.on("end", resolve); });
    req.on("error", resolve);
    req.on("timeout", () => { req.destroy(); resolve(); });
    req.end(payload);
  });
}

function log(line) {
  try { fs.appendFileSync("C:\\Users\\Admin\\.dsh\\voicestick-agent-notifier.log", new Date().toISOString() + " " + line + "\n"); } catch {}
}

export function apply(ctx) {
  log("apply");
  ctx.on("session/event", (session, event) => {
    log("event:" + String(event?.type) + " reason=" + JSON.stringify(event?.data?.reason));
    if (!event || event.type !== "turn/end") return;
    if (event.data?.reason?.kind !== "completed") return;
    const sid = session?.id?.toString?.() ?? "unknown";
    void post({
      id: "dsh:" + sid + ":" + String(event.data.turn),
      agent: "DeepSeek Harness",
      title: "任务完成",
      message: "DSH 已完成任务",
      open: { kind: "url", url: "D:\\DSH\\DeepSeek Harness.exe" }
    });
  });
}