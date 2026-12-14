import http from "node:http";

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

export function apply(ctx) {
  ctx.on("session/event", (session, event) => {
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
