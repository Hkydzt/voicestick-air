import http from "node:http";
import fs from "node:fs";

export const name = "voicestick-agent-notifier";
export const inject = [];

/* 32x32 RGB565 little-endian official DSH whale icon. */
const DSH_ICON_RGB565_BASE64 = "AAAAAAAAAAAAACAAghCCEIIQghCCEIIQghCCEIIQghCCEIIQghCCEIIQghCCEIIQghCCECAAAAAAAAAAAAAAAAAAAAAAAAQhkpS61jznPOc85zznPOc85zznPOc85zznPOc85zznPOc85zznPOc85zznHOea1pKUBCEAAAAAAAAAAAAAKEJ97////////////////////////////////////////////////////////////////33vKEIAAAAAAAAEIZ73//++99//3//f/9//3//f/9//3//f/9//3//f/9//3//f/9//3//f/9/33/ff97/3vvf//37v4xgAAAAAspT//7733//f/9//3//f/9//3//f/9//3//f/9//3//f/9//3//f/9//3//f/9//3//f/9//vvf//5KUAAAgALrW///f/9//3//f/9//3//f/9//3//f/9//3//f/9//3//f/9//3//f/9//3//f/9//3//f/7/3//+61iAAghA85///3//f/9//3//f/9//3//f/9//3//f/9//3/+/99//3//f/9//3//f/9//3//f/9//3//f9///POeCEIIQPOf//9//3//f/9//3//f/9//3//f/9//3////////////9//3///////3/ff/9//3//f/9//v/f//zznghCCEDzn///f/9//3//f/9//////////////////nvdZxlWl/N7/////+94Unf//3//f/9/3vvf///////8854IQghA85///3//f/9//3////zzn9Jyvcy1jTmPPc2tKRiHMUl3v3////5atpyn4vf//////////HN/b3v//HOeCEIIQPOf//9//3//f////Va3IMSUZJSFGIUYhJiGHKWcpTmP///////9VrWchZylShH7vl7U1pYtKVaX//xznghCCEDzn///f/9////9VpQUZZimnMYcphymnKacxhymnMWcpzFIc5///Wc6nKcgxyDFrSmchhynpObvW//8c54IQghA85///3////9vepzGHKacxhymHKYcphymHKYcphymnMWYhSkLb3v//j2tGIcgxpynpOagxUoT/////POeCEIIQPOf//773//8xhAUZhilmKUYhZimnMYcphymHKYcphymnMWcpSkLb3v//TmOHKQk6i0qzlL733////zznghCCEDzn///f/773SUItY7e1Va0xhGpKZimGKYcphymHKacxCTrIMUYhCTq3tc9zJiHPc573/////9////8854IQghAc5/////8854Yp05z///////+e91WtKUJGKacxhymHKfScOMZqSmYhRiGnKYcpkoz//7733//f////POeCEIIQHOf/////HOdmKc9z//++99///////xzn7FpGIacxpzHsWlnO296oMacpyDGHKZat///f/9//3////zznghCCEBzn3//f/13v6DlJSr73///f/9//vvf//5737FpGIacxRiFRjP//MYQlIcgxCTr73v//3//f/9////8854IQghAc39//vvff/+xaBBn4vf//3//f/9//vvf//xzn6DlmKYcphykMWylChymHKW5r///f/9//3//f////POeCEIIQ/N7f957v///TlMMYDFvf/9/33//f/////////5a1RSGHKWYpJSFmKcgxpzE4xv//3//f/9//3////zznghCCEPzev/ee77/3HOfoOQQZs5T//7733//73hzn/////89zJSGnMYcppzFmKTGE///f/9//3//f/9////8854IQghD73r/3nu+e7///NaUEIUUp9Jz/////da2GKRSl//+e94pKBSGnMWYpbmv/////3//f/9//3//f////POeCEIIQ296/937vnu+e79/3UYQEISUhr3O61lnOhinkGE1rXe+e9wxbRiFmKatSNaVd79//3//f/9//3////zznghCCENvWn/d+737vnu+e79/305SGMcMYZimnMWYphjElISlCMYQxhC1jq1IIOug5lrX//9//3//f/9////8854IQghDb1p7vfu9+737vfu9+79//WcZua8c5RSFFIUUhZimGKSlCFJ3f/573POd979//3//f/9//3//f////POeCEIIQu9ae717nfu9+737vfu9+79/3v/e71pat05zTnFWlOcae9///3/ff///////f/9//3//f/9//3////zznghAgAFnGn+9d517nfu9+737vfu9+737vv/f/////////////v/e+97/3v/e/99//3//f/9//3//f/9////+61iAAAABRjP//Pede517nXu9+737vfu9+737vfu9+737vnu+e7573vve+97/3v/ff99//3//f/9//3/++9///spQAAAAA4xg955/vPedd513nXude517vfu9+737vfu9+757vnu+e7573nve+9773vve+97/33/ff9773//+e9wQhAAAAAAAACDo95///n+9+737vfu+e757vnu+f75/3v/e/97/3v/e/99/33/ff/9//3////////////33vKEIAAAAAAAAAAAAA4xhxjFnGu9a71rvWu9a71rvW29bb1tvW29bb3tve/N783vze/N783hzfHN8c55rWkpQEIQAAAAAAAAAAAAAAAAAAAAAgAIIQghCCEIIQghCCEIIQghCCEIIQghCCEIIQghCCEIIQghCCEIIQghAgAAAAAAAAAAAAAAA=";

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
    agent: "DSH",
    title,
    message,
    icon_rgb565_base64: DSH_ICON_RGB565_BASE64,
    open: { kind: "dsh", url: "D:\\DSH\\DeepSeek Harness.exe" }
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