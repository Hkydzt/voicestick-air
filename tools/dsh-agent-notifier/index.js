import http from "node:http";
import fs from "node:fs";

export const name = "voicestick-agent-notifier";
export const inject = [];

/* 32x32 RGB565 little-endian DSH badge (blue tile with white D). */
const DSH_ICON_RGB565_BASE64 = "vyq/Kr8qvyq/Kr8qvyq/Kr8qvyr/////////////////////////////vyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8q/////////////////////////////78qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kv////////////////////////////+/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyr/////////////////////////////vyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8q/////////////////////////////78qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kv////////////////////////////+/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyr/////////////////////////////vyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8q/////////////////////////////78qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kv////////////////////////////+/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyr/////////////////////////////vyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8q/////////////////////////////78qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kv//////////vyq/Kr8q//////////+/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyr//////////78qvyq/Kv//////////vyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8q//////////+/Kr8qvyr//////////78qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kv//////////vyq/Kr8q//////////+/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyr//////////78qvyq/Kv//////////vyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8q//////////+/Kr8qvyr//////////78qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kv//////////vyq/Kr8q//////////+/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyr//////////78qvyq/Kv//////////vyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8q//////////+/Kr8qvyr//////////78qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kv//////////vyq/Kr8q//////////+/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyr/////////////////////////////vyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8q/////////////////////////////78qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kv////////////////////////////+/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyr/////////////////////////////vyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8q/////////////////////////////78qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kv////////////////////////////+/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyr/////////////////////////////vyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8q/////////////////////////////78qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kv////////////////////////////+/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyr/////////////////////////////vyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyq/Kr8q/////////////////////////////78qvyq/Kr8qvyq/Kr8qvyq/Kr8qvyo=";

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

function notify(id, title, message) {
  log("post id=" + id);
  void post({
    id,
    agent: "DeepSeek Harness",
    title,
    message,
    icon_rgb565_base64: DSH_ICON_RGB565_BASE64,
    open: { kind: "url", url: "D:\\DSH\\DeepSeek Harness.exe" }
  });
}

export function apply(ctx) {
  log("apply");
  const subagentIds = new Set();
  let activeSubagents = 0;
  ctx.on("subagent/start", (info) => {
    ++activeSubagents;
    if (info?.id) subagentIds.add(String(info.id));
    log("subagent/start runId=" + String(info?.runId) + " id=" + String(info?.id));
  });
  ctx.on("session/event", (session, event) => {
    log("event:" + String(event?.type) + " reason=" + JSON.stringify(event?.data?.reason));
    if (!event || event.type !== "turn/end") return;
    if (event.data?.reason?.kind !== "completed") return;
    const sid = session?.id?.toString?.() ?? "unknown";
    if (activeSubagents > 0 || subagentIds.has(sid)) return; /* handled once by subagent/end */
    notify("dsh:" + sid + ":" + String(event.data.turn), "任务完成", "DSH 已完成任务");
  });

  /* DSH subagent (one "镜头"/subtask) completion. */
  ctx.on("subagent/end", (info) => {
    log("subagent/end runId=" + String(info?.runId) + " id=" + String(info?.id) +
        " stopReason=" + JSON.stringify(info?.stopReason));
    if (activeSubagents > 0) --activeSubagents;
    if (info?.id) subagentIds.delete(String(info.id));
    /* Subagent completion is deliberately silent. Only the main session
       turn/end produces a VoiceStick Agent notification. */
  });
}