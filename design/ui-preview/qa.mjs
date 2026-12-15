import { setTimeout as sleep } from 'node:timers/promises';
const pages = await (await fetch('http://127.0.0.1:9223/json')).json();
const page = pages.find(p => p.type === 'page' && p.url.startsWith('http://127.0.0.1:8766'));
if (!page) throw new Error('preview page not found');
const ws = new WebSocket(page.webSocketDebuggerUrl);
let id = 0; const pending = new Map();
ws.onmessage = ev => { const m = JSON.parse(ev.data); if (m.id && pending.has(m.id)) { pending.get(m.id)(m); pending.delete(m.id); } };
const send = (method, params={}) => new Promise((resolve, reject) => { const n = ++id; pending.set(n, m => m.error ? reject(new Error(JSON.stringify(m.error))) : resolve(m.result)); ws.send(JSON.stringify({id:n, method, params})); });
await new Promise((res, rej) => { ws.onopen = res; ws.onerror = rej; });
const expr = `(() => {
  const buttons = [...document.querySelectorAll('.state-tab')];
  const results = {};
  for (const s of buttons.map(b => b.dataset.state)) {
    buttons.find(b => b.dataset.state === s).click();
    results[s] = [...document.querySelectorAll('.screen')].map(x => x.dataset.state);
  }
  document.querySelector('.choose-btn[data-choose="a"]').click();
  const sel = { bar: document.querySelector('#selectionBar').classList.contains('visible'), name: document.querySelector('#selName').textContent, selected: document.querySelector('.option[data-option="a"]').classList.contains('is-selected') };
  document.querySelector('#soundToggle').click();
  const soundOff = document.querySelector('#soundToggle').classList.contains('off');
  document.querySelector('.state-tab[data-state="idle"]').click();
  return { count: document.querySelectorAll('.screen').length, results, sel, soundOff, bootAnim: getComputedStyle(document.querySelector('.a-boot-cat')).animationName };
})()`;
const r = await send('Runtime.evaluate', {expression: expr, returnByValue: true});
console.log(JSON.stringify(r.result.value, null, 2));
ws.close();
