#!/usr/bin/env node
// ask-chatgpt.mjs — open a ChatGPT conversation URL in a VISIBLE Chrome window (CDP 9222,
// profile ~/.chrome-arena) and ask the AI inside it a question, waiting for the full answer.
//
// Subcommands:
//   open <url>                                   open/reuse a tab for <url> (starts Chrome if needed)
//   tabs                                         list page tabs (id, url)
//   state [--tab <id>]                           JSON state of the tab (composer, last answer, status)
//   ask <url> <prompt-file> [--out FILE] [--attach F ...] [--max-wait S] [--no-wait]
//   ask <url> --text "..."   [--out FILE] [--attach F ...] [--max-wait S] [--no-wait]
//   answer [--out FILE] [--tab <id>]             print/save the last answer text
//   page [--out FILE] [--tab <id>]               dump page innerText
//   download <name>                              click a download button (saves to ~/Downloads)
//
// Env: CDP_PORT (default 9222), CHROME_PROFILE (default ~/.chrome-arena),
//      CHROME_BIN (default /Applications/Google Chrome.app/Contents/MacOS/Google Chrome),
//      ASK_TAB_ID (force a specific tab id for state/answer/page)
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { spawn } from 'node:child_process';

const PORT = Number(process.env.CDP_PORT || 9222);
const PROFILE = process.env.CHROME_PROFILE || path.join(os.homedir(), '.chrome-arena');
const CHROME = process.env.CHROME_BIN || '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome';
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const log = (...a) => console.error('[ask]', ...a);

async function cdpJson(p, opts) {
  const r = await fetch(`http://127.0.0.1:${PORT}${p}`, { ...opts, signal: AbortSignal.timeout(4000) });
  const t = await r.text();
  try { return JSON.parse(t); } catch { return t; }
}

async function chromeUp() {
  try { await cdpJson('/json/version'); return true; } catch { return false; }
}

async function ensureChrome() {
  if (await chromeUp()) return { launched: false };
  log('Chrome CDP not reachable on', PORT, '— launching visible Chrome with profile', PROFILE);
  const args = [
    `--remote-debugging-port=${PORT}`,
    `--user-data-dir=${PROFILE}`,
    '--no-first-run', '--no-default-browser-check',
    '--window-size=1500,1000', '--window-position=60,40',
    'about:blank',
  ];
  const child = spawn(CHROME, args, { detached: true, stdio: 'ignore' });
  child.unref();
  const t0 = Date.now();
  while (Date.now() - t0 < 45000) {
    await sleep(700);
    if (await chromeUp()) { await sleep(800); return { launched: true, pid: child.pid }; }
  }
  throw new Error('Chrome did not open CDP port ' + PORT + ' within 45s');
}

async function listPages() {
  const list = await cdpJson('/json/list');
  return (Array.isArray(list) ? list : []).filter((t) => t.type === 'page');
}

const normUrl = (u) => { try { const x = new URL(u); return x.origin + x.pathname + x.search; } catch { return u; } };

async function openTab(url, { reuse = true } = {}) {
  await ensureChrome();
  const pages = await listPages();
  if (reuse) {
    const hit = pages.find((p) => normUrl(p.url) === normUrl(url));
    if (hit) {
      try { await cdpJson('/json/activate/' + hit.id); } catch {}
      log('reusing tab', hit.id.slice(0, 8), hit.url);
      return hit;
    }
  }
  const created = await cdpJson('/json/new?' + encodeURIComponent(url), { method: 'PUT' });
  if (!created || !created.id) throw new Error('could not create tab: ' + JSON.stringify(created).slice(0, 300));
  try { await cdpJson('/json/activate/' + created.id); } catch {}
  log('opened tab', created.id.slice(0, 8), url);
  return created;
}

async function connect(tabId) {
  let tab;
  if (tabId) {
    const pages = await listPages();
    tab = pages.find((p) => p.id === tabId) || pages.find((p) => p.id.startsWith(tabId));
    if (!tab) throw new Error('no tab ' + tabId);
  } else {
    const pages = await listPages();
    tab = pages.find((p) => p.url.startsWith('https://chatgpt.com'));
    if (!tab) throw new Error('no chatgpt.com tab open');
  }
  const ws = new WebSocket(tab.webSocketDebuggerUrl);
  await new Promise((res, rej) => { ws.onopen = res; ws.onerror = (e) => rej(new Error('ws error ' + (e.message || ''))); });
  let id = 0; const pending = new Map(); const handlers = new Map();
  ws.onmessage = (ev) => {
    const msg = JSON.parse(ev.data);
    if (msg.id && pending.has(msg.id)) {
      const p = pending.get(msg.id); pending.delete(msg.id);
      if (msg.error) p.rej(new Error(JSON.stringify(msg.error))); else p.res(msg.result);
    } else if (msg.method && handlers.has(msg.method)) {
      for (const h of handlers.get(msg.method)) h(msg.params);
    }
  };
  const on = (method, fn) => { if (!handlers.has(method)) handlers.set(method, []); handlers.get(method).push(fn); };
  const send = (method, params = {}) => new Promise((res, rej) => {
    const i = ++id; pending.set(i, { res, rej });
    ws.send(JSON.stringify({ id: i, method, params }));
    setTimeout(() => { if (pending.has(i)) { pending.delete(i); rej(new Error('CDP timeout: ' + method)); } }, 30000);
  });
  const ev = async (expr) => {
    const r = await send('Runtime.evaluate', { expression: expr, awaitPromise: true, returnByValue: true, userGesture: true });
    if (r.exceptionDetails) throw new Error('EVAL: ' + JSON.stringify(r.exceptionDetails).slice(0, 600));
    return r.result.value;
  };
  const click = async (x, y) => {
    for (const type of ['mouseMoved', 'mousePressed', 'mouseReleased'])
      await send('Input.dispatchMouseEvent', { type, x, y, button: type === 'mouseMoved' ? 'none' : 'left', clickCount: type === 'mouseMoved' ? 0 : 1 });
  };
  return { tab, send, ev, click, on, close: () => ws.close() };
}

const COMPOSER = `(document.querySelector('#prompt-textarea') || [...document.querySelectorAll('div.ProseMirror[contenteditable=true]')].find(e => e.getBoundingClientRect().width > 0) || document.querySelector('div.ProseMirror[contenteditable=true]') || document.querySelector('textarea'))`;

async function getState(c) {
  const js = `(() => {
    const comp = ${COMPOSER};
    const bodies = [...document.querySelectorAll('[data-history-message-id], [data-response-body], [data-message-author-role="assistant"]')];
    const last = bodies[bodies.length - 1];
    const lastText = last ? (last.innerText || '') : '';
    const statusSpans = [...document.querySelectorAll('[role=status]')].map(e => (e.textContent || '').trim()).filter(Boolean);
    const stopBtn = [...document.querySelectorAll('button[data-testid="stop-button"], button[aria-label*="Stop" i]')].find(b => b.getBoundingClientRect().width > 0);
    const lastIsAssistant = !!last && (/^ChatGPT said:/.test(lastText) || last.hasAttribute('data-response-body') || last.hasAttribute('data-completed-response-item') || last.getAttribute('data-message-author-role') === 'assistant');
    const sendBtn = [...document.querySelectorAll('button[aria-label="Send"], button[data-testid="send-button"], button[aria-label*="Send" i]')].find(b => b.getBoundingClientRect().width > 0);
    return JSON.stringify({
      url: location.href, title: document.title, ready: document.readyState,
      composerLen: comp ? (comp.innerText || comp.value || '').replace(/\\n+$/,'').length : -1,
      composerEmpty: comp ? (comp.innerText || comp.value || '').trim().length === 0 : true,
      nAnswers: bodies.length,
      lastAnswerId: last ? (last.getAttribute('data-response-body') || last.getAttribute('data-history-message-id')) : null,
      lastLen: lastText.length,
      lastTail: lastText.slice(-160),
      lastHash: lastText ? (() => { let h = 0; for (let i = 0; i < lastText.length; i++) h = (h * 31 + lastText.charCodeAt(i)) | 0; return h.toString(16) + ':' + lastText.length; })() : null,
      status: statusSpans.slice(-3),
      complete: statusSpans.includes('Response complete') || (lastIsAssistant && !stopBtn),
      lastIsAssistant,
      stop: !!stopBtn,
      send: sendBtn ? { disabled: !!sendBtn.disabled, x: Math.round(sendBtn.getBoundingClientRect().x + sendBtn.getBoundingClientRect().width / 2), y: Math.round(sendBtn.getBoundingClientRect().y + sendBtn.getBoundingClientRect().height / 2) } : null,
      bodyTail: (document.body.innerText || '').slice(-300),
    });
  })()`;
  return JSON.parse(await c.ev(js));
}

async function waitComposer(c, maxS = 90) {
  const t0 = Date.now();
  while (Date.now() - t0 < maxS * 1000) {
    try {
      const st = await getState(c);
      if (st.composerLen >= 0 && st.ready === 'complete') return st;
      if (Date.now() - t0 > 12000 && Date.now() - t0 < 12500) { try { await c.send('Page.reload', {}); } catch {} }
    } catch {}
    await sleep(1000);
  }
  throw new Error('composer did not appear in ' + maxS + 's (not logged in? wrong page?) state=' + JSON.stringify(await getState(c)).slice(0, 500));
}

async function focusComposer(c) {
  const r = JSON.parse(await c.ev(`(() => { const e = ${COMPOSER}; if (!e) return 'null'; e.scrollIntoView({block:'center'}); const r = e.getBoundingClientRect(); return JSON.stringify({ x: Math.round(r.x + r.width / 2), y: Math.round(r.y + Math.min(r.height / 2, 60)) }); })()`));
  if (!r) throw new Error('no composer on page');
  await c.click(r.x, r.y);
  await sleep(250);
}

async function clearComposer(c) {
  await focusComposer(c);
  await c.ev(`(() => { const e = ${COMPOSER}; e.focus(); const sel = window.getSelection(); const range = document.createRange(); range.selectNodeContents(e); sel.removeAllRanges(); sel.addRange(range); document.execCommand('delete'); return 1; })()`);
  await sleep(200);
}

async function typeText(c, text) {
  await clearComposer(c);
  for (let i = 0; i < text.length; i += 4000) {
    await c.send('Input.insertText', { text: text.slice(i, i + 4000) });
    await sleep(150);
  }
  await sleep(700);
  const got = await c.ev(`(() => { const e = ${COMPOSER}; return e ? (e.innerText || e.value || '') : ''; })()`);
  const want = text.replace(/\n+$/, '');
  const norm = (s) => s.replace(/\s+/g, ' ').trim();
  const ok = norm(got) === norm(want) || got.replace(/\n+$/, '').startsWith(want.slice(0, 200));
  return { typed: got.replace(/\n+$/, '').length, want: want.length, ok, tail: got.slice(-120) };
}

async function attachFiles(c, files) {
  const abs = files.map((f) => path.resolve(f));
  const names = abs.map((f) => path.basename(f));
  // ChatGPT attach menu: button[aria-label="Add files and more"] -> menuitem "Files and folders" -> native chooser.
  // Intercept the chooser (Page.setInterceptFileChooserDialog) so no native dialog blocks, and feed the files straight in.
  let chooser = null;
  c.on('Page.fileChooserOpened', (p) => { chooser = p; });
  try { await c.send('Page.enable'); } catch {}
  await c.send('Page.setInterceptFileChooserDialog', { enabled: true });
  const rectOf = async (jsFind) => JSON.parse(await c.ev(`(() => { const e = ${jsFind}; if (!e) return 'null'; e.scrollIntoView({block:'center'}); const r = e.getBoundingClientRect(); return JSON.stringify({ x: Math.round(r.x + r.width / 2), y: Math.round(r.y + r.height / 2) }); })()`));
  let menuOpened = false;
  const btn = await rectOf(`[...document.querySelectorAll('button')].find(b => { const a = (b.getAttribute('aria-label') || ''); const r = b.getBoundingClientRect(); return r.width > 0 && r.height > 0 && (/Add files and more/i.test(a) || /attach/i.test(a) || /add files/i.test(a)); })`);
  if (btn) {
    await c.click(btn.x, btn.y);
    await sleep(900);
    const item = await rectOf(`[...document.querySelectorAll('[role=menuitem],[role=option],button,li')].find(e => { const t = (e.innerText || ''); const r = e.getBoundingClientRect(); return r.width > 0 && r.height > 0 && /Files and folders|Upload from computer|Add photos|computer/i.test(t) && t.length < 80; })`);
    if (item) { await c.click(item.x, item.y); menuOpened = true; await sleep(1200); }
  }
  if (!chooser) {
    // maybe an input[type=file] is in the DOM already (no chooser opened)
    const t0 = Date.now();
    while (Date.now() - t0 < 3000 && !chooser) await sleep(300);
  }
  let target = null;
  if (chooser && chooser.backendNodeId) target = { backendNodeId: chooser.backendNodeId };
  if (!target) {
    const doc = await c.send('DOM.getDocument', { depth: -1, pierce: true });
    const nodes = await c.send('DOM.querySelectorAll', { nodeId: doc.root.nodeId, selector: 'input[type=file]' });
    if (nodes.nodeIds.length) target = { nodeId: nodes.nodeIds[nodes.nodeIds.length - 1] };
  }
  try { await c.send('Page.setInterceptFileChooserDialog', { enabled: false }); } catch {}
  if (!target) throw new Error('no file input / chooser (attach button found: ' + !!btn + ', menu opened: ' + menuOpened + ')');
  await c.send('DOM.setFileInputFiles', { ...target, files: abs });
  const t0 = Date.now();
  while (Date.now() - t0 < 90000) {
    await sleep(1500);
    const txt = await c.ev('document.body.innerText');
    if (names.every((n) => txt.includes(n))) return { attached: names, waited_ms: Date.now() - t0, chooser: !!chooser };
  }
  const txt = await c.ev('document.body.innerText');
  return { attached: names.filter((n) => txt.includes(n)), missing: names.filter((n) => !txt.includes(n)), chooser: !!chooser };
}

async function sendPrompt(c) {
  const st = await getState(c);
  if (!st.send) throw new Error('no Send button (composer empty?) state=' + JSON.stringify({ composerLen: st.composerLen }));
  if (st.send.disabled) throw new Error('Send button disabled');
  await c.click(st.send.x, st.send.y);
  await sleep(900);
  let s2 = await getState(c);
  if (s2.composerEmpty || s2.composerLen === 0) return { sent: true };
  await focusComposer(c);
  for (const type of ['keyDown', 'keyUp']) await c.send('Input.dispatchKeyEvent', { type, key: 'Enter', code: 'Enter', windowsVirtualKeyCode: 13 });
  await sleep(900);
  s2 = await getState(c);
  return { sent: s2.composerEmpty || s2.composerLen === 0, composerLen: s2.composerLen };
}

async function waitDone(c, maxS = 3600) {
  const t0 = Date.now();
  let prevHash = null, stable = 0;
  const base = await getState(c);
  while (Date.now() - t0 < maxS * 1000) {
    const st = await getState(c);
    const h = st.lastHash;
    if (h === prevHash) stable++; else stable = 0;
    prevHash = h;
    const newAnswer = st.lastAnswerId !== base.lastAnswerId || st.lastLen !== base.lastLen;
    const done = st.complete && !st.stop && stable >= 2 && (newAnswer || st.nAnswers > base.nAnswers);
    if (process.env.ASK_VERBOSE) log('poll', JSON.stringify({ t: Math.round((Date.now() - t0) / 1000), len: st.lastLen, stop: st.stop, complete: st.complete, stable }));
    if (done) return { done: true, seconds: Math.round((Date.now() - t0) / 1000), state: st };
    await sleep(st.stop ? 4000 : 8000);
  }
  return { done: false, state: await getState(c) };
}

const ANSWER_JS = `(() => {
  const hist = [...document.querySelectorAll('[data-history-message-id]')].filter(e => /^ChatGPT said:/.test((e.innerText || '').trim()));
  let e = hist.length ? hist[hist.length - 1] : null;
  if (!e) { const b = [...document.querySelectorAll('[data-response-body], [data-message-author-role="assistant"], [data-completed-response-item]')]; e = b.length ? b[b.length - 1] : null; }
  if (!e) return '';
  let t = e.innerText || '';
  t = t.replace(/^ChatGPT said:\\s*\\n+/, '');
  t = t.replace(/\\n+Show more\\s*$/, '');
  return t;
})()`;

function parseArgs(argv) {
  const pos = []; const opt = { attach: [] };
  for (let i = 0; i < argv.length; i++) {
    const a = argv[i];
    if (a === '--text') { opt.text = argv[++i]; }
    else if (a === '--out') { opt.out = argv[++i]; }
    else if (a === '--tab') { opt.tab = argv[++i]; }
    else if (a === '--max-wait') { opt.maxWait = Number(argv[++i]); }
    else if (a === '--attach') { while (argv[i + 1] && !argv[i + 1].startsWith('--')) opt.attach.push(argv[++i]); }
    else if (a === '--no-wait') { opt.noWait = true; }
    else if (a === '--fresh') { opt.fresh = true; }
    else pos.push(a);
  }
  return { pos, opt };
}

const [cmd, ...rest] = process.argv.slice(2);
const { pos, opt } = parseArgs(rest);

try {
  if (cmd === 'open') {
    const tab = await openTab(pos[0], { reuse: !opt.fresh });
    const c = await connect(tab.id);
    const st = await waitComposer(c, 60);
    console.log(JSON.stringify({ tabId: tab.id, url: st.url, title: st.title, composer: st.composerLen >= 0, nAnswers: st.nAnswers, lastLen: st.lastLen, lastTail: st.lastTail }, null, 1));
    c.close();
  } else if (cmd === 'tabs') {
    const pages = await listPages();
    for (const p of pages) console.log(p.id, p.url);
  } else if (cmd === 'state') {
    const c = await connect(opt.tab || process.env.ASK_TAB_ID);
    console.log(JSON.stringify(await getState(c), null, 1));
    c.close();
  } else if (cmd === 'answer') {
    const c = await connect(opt.tab || process.env.ASK_TAB_ID);
    const text = await c.ev(ANSWER_JS);
    if (opt.out) { fs.writeFileSync(opt.out, text + '\n'); console.log(JSON.stringify({ saved: opt.out, len: text.length })); }
    else console.log(text);
    c.close();
  } else if (cmd === 'page') {
    const c = await connect(opt.tab || process.env.ASK_TAB_ID);
    const text = await c.ev('document.body.innerText');
    if (opt.out) { fs.writeFileSync(opt.out, text); console.log(JSON.stringify({ saved: opt.out, len: text.length })); }
    else console.log(text);
    c.close();
  } else if (cmd === 'download') {
    const name = pos[0];
    const c = await connect(opt.tab || process.env.ASK_TAB_ID);
    const btns = JSON.parse(await c.ev(`JSON.stringify([...document.querySelectorAll('button')].filter(b => /download/i.test(b.getAttribute('aria-label') || '')).map((b, i) => { let p = b.parentElement, ctx = ''; for (let k = 0; k < 4 && p; k++) { ctx = (p.innerText || '').replace(/\\s+/g, ' ').trim(); if (ctx) break; p = p.parentElement; } const r = b.getBoundingClientRect(); return { i, label: b.getAttribute('aria-label'), ctx: ctx.slice(0, 100), x: Math.round(r.x + r.width / 2), y: Math.round(r.y + r.height / 2), vis: r.width > 0 }; }))`));
    let hit = btns.find((b) => (b.label || '').includes(name)) || btns.find((b) => (b.ctx || '').includes(name));
    if (!hit) throw new Error('no download button matching "' + name + '": ' + JSON.stringify(btns.map((b) => b.label + ' / ' + b.ctx)));
    const dir = path.join(os.homedir(), 'Downloads');
    const before = new Set(fs.existsSync(dir) ? fs.readdirSync(dir) : []);
    await c.click(hit.x, hit.y);
    const t0 = Date.now() + 400;
    while (Date.now() - t0 < 30000) {
      await sleep(800);
      const now = fs.existsSync(dir) ? fs.readdirSync(dir) : [];
      const fresh = now.filter((f) => !before.has(f) || fs.statSync(path.join(dir, f)).mtimeMs > t0);
      if (fresh.length) { const f = fresh.sort((a, b) => fs.statSync(path.join(dir, b)).mtimeMs - fs.statSync(path.join(dir, a)).mtimeMs)[0]; console.log(JSON.stringify({ downloaded: path.join(dir, f), size: fs.statSync(path.join(dir, f)).size, button: hit.label || hit.ctx })); process.exit(0); }
    }
    throw new Error('download click produced no new file in ' + dir);
  } else if (cmd === 'send') {
    const c = await connect(opt.tab || process.env.ASK_TAB_ID);
    console.log(JSON.stringify(await sendPrompt(c)));
    c.close();
  } else if (cmd === 'wait') {
    const c = await connect(opt.tab || process.env.ASK_TAB_ID);
    const r = await waitDone(c, opt.maxWait || 3600);
    const text = await c.ev(ANSWER_JS);
    const out = opt.out || `/private/tmp/answer-${Date.now()}.txt`;
    fs.writeFileSync(out, `# ChatGPT answer — ${new Date().toISOString()}\n\n${text}\n`);
    console.log(JSON.stringify({ done: r.done, seconds: r.seconds, saved: out, len: text.length, tail: text.slice(-200) }, null, 1));
    c.close();
  } else if (cmd === 'ask') {
    const url = pos[0];
    const prompt = opt.text ?? (pos[1] ? fs.readFileSync(pos[1], 'utf8') : null);
    if (!url || !prompt) throw new Error('usage: ask-chatgpt.mjs ask <url> <prompt-file> | --text "..."');
    const tab = await openTab(url, { reuse: !opt.fresh });
    const c = await connect(tab.id);
    const st0 = await waitComposer(c, 90);
    log('tab', tab.id.slice(0, 8), st0.url, 'composer ok, answers so far:', st0.nAnswers);
    if (opt.attach.length) log('attach', JSON.stringify(await attachFiles(c, opt.attach)));
    const typed = await typeText(c, prompt);
    log('typed', JSON.stringify({ typed: typed.typed, want: typed.want, ok: typed.ok }));
    if (!typed.ok) throw new Error('composer text mismatch after typing: ' + JSON.stringify(typed));
    const sent = await sendPrompt(c);
    log('sent', JSON.stringify(sent));
    if (!sent.sent) throw new Error('could not send the prompt');
    if (opt.noWait) { console.log(JSON.stringify({ tabId: tab.id, sent: true })); c.close(); process.exit(0); }
    const r = await waitDone(c, opt.maxWait || 3600);
    const text = await c.ev(ANSWER_JS);
    const out = opt.out || `/private/tmp/answer-${Date.now()}.txt`;
    fs.writeFileSync(out, `# ChatGPT answer — ${new Date().toISOString()}\n# ${st0.url}\n\n${text}\n`);
    console.log(JSON.stringify({ done: r.done, seconds: r.seconds, tabId: tab.id, saved: out, len: text.length, tail: text.slice(-200) }, null, 1));
    c.close();
  } else {
    console.error('usage: ask-chatgpt.mjs open <url> | tabs | state | answer [--out F] | page [--out F] | download <name> | ask <url> <prompt-file>|--text "..." [--out F] [--attach F...] [--max-wait S] [--no-wait] [--fresh]');
    process.exitCode = 2;
  }
} catch (e) {
  console.error('ERROR:', e.message);
  process.exit(1);
}
process.exit(0);
