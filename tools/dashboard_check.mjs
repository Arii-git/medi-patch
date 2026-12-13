#!/usr/bin/env node
// Headless dashboard check: loads each session JSON through ?session=, fails on console errors,
// page errors or failed imports, and compares the dashboard's summary with the one stored in the
// file (computed by tools/mp_protocol.py).
//
//   node tools/dashboard_check.mjs                          # every data/samples/session_*.json
//   node tools/dashboard_check.mjs captures/wokwi.json      # specific files (repo-relative)
//   node tools/dashboard_check.mjs --channel msedge         # use an installed Edge or Chrome
//
// Needs the playwright package (npm install --no-save playwright) and a browser
// (npx playwright install chromium, or --channel msedge / chrome).
import { createRequire } from 'node:module';
import { createServer } from 'node:http';
import { readFile, readdir } from 'node:fs/promises';
import { extname, join, normalize, resolve, sep } from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = resolve(fileURLToPath(new URL('..', import.meta.url)));
const TYPES = { '.html': 'text/html', '.json': 'application/json', '.js': 'text/javascript',
  '.css': 'text/css', '.csv': 'text/csv', '.svg': 'image/svg+xml', '.png': 'image/png' };

// Summary fields and the largest difference we accept between Python and the browser.
const TOLERANCE = { dur: 1e-6, beats: 0, hrAvg: 0.05, hrMin: 0.05, hrMax: 0.05, missPct: 1e-6, lossPct: 1e-6 };

function loadPlaywright() {
  try {
    return createRequire(import.meta.url)('playwright');
  } catch {
    console.error('playwright not found: npm install --no-save playwright (or set NODE_PATH)');
    process.exit(2);
  }
}

function serve() {
  const server = createServer(async (req, res) => {
    const path = normalize(join(ROOT, decodeURIComponent(new URL(req.url, 'http://x').pathname)));
    const file = path.endsWith(sep) ? join(path, 'index.html') : path;
    if (!file.startsWith(ROOT)) { res.writeHead(403).end(); return; }
    try {
      const body = await readFile(file);
      res.writeHead(200, { 'Content-Type': TYPES[extname(file)] || 'application/octet-stream' }).end(body);
    } catch {
      res.writeHead(404).end();
    }
  });
  return new Promise((ok) => server.listen(0, '127.0.0.1', () => ok(server)));
}

function compare(expected, actual) {
  const bad = [];
  for (const [k, tol] of Object.entries(TOLERANCE)) {
    const e = expected[k], a = actual[k];
    if (e == null && a == null) continue;
    if (e == null || a == null || Math.abs(e - a) > tol) bad.push(`${k}: python ${e}, dashboard ${a}`);
  }
  return bad;
}

async function checkSession(browser, base, rel) {
  const session = JSON.parse(await readFile(join(ROOT, rel), 'utf8'));
  const page = await browser.newPage();
  const errors = [];
  // Only count problems from our own server: the web font comes from the internet and a slow or
  // failed font download on a CI runner must not fail the check.
  const local = (u) => !u || u.startsWith(base);
  page.on('console', (m) => { if (m.type() === 'error' && local(m.location().url)) errors.push(`${m.text()} [${m.location().url}]`); });
  page.on('pageerror', (e) => errors.push(e.message));
  page.on('response', (r) => { if (r.status() >= 400 && local(r.url())) errors.push(`HTTP ${r.status()} ${r.url()}`); });
  await page.goto(`${base}/dashboard/?session=../${rel.split(sep).join('/')}`);
  // importSession() stores the session in IndexedDB with the summary the dashboard computed.
  const stored = await page.waitForFunction((id) => new Promise((ok) => {
    const r = indexedDB.open('medipatch', 1);
    r.onsuccess = () => {
      try {
        const get = r.result.transaction('sessions').objectStore('sessions').get(id);
        get.onsuccess = () => ok(get.result ? get.result.summary : null);
        get.onerror = () => ok(null);
      } catch { ok(null); }
    };
    r.onerror = () => ok(null);
  }), session.id, { timeout: 15000 }).then((h) => h.jsonValue()).catch(() => null);
  const failed = await page.locator('#log .bad').allTextContents();
  await page.close();

  const problems = [...errors.map((e) => `console: ${e}`), ...failed.map((e) => `log: ${e}`)];
  if (!stored) problems.push('session was not imported');
  else if (session.summary) problems.push(...compare(session.summary, stored));
  else problems.push('file has no summary to compare');
  const hr = stored && stored.hrAvg ? `${stored.hrAvg.toFixed(1)} bpm` : 'n/a';
  console.log(`${problems.length ? 'FAIL' : 'ok  '} ${rel}: ${stored ? stored.beats : '?'} beats, HR ${hr}, ` +
    `loss ${stored ? stored.lossPct.toFixed(2) : '?'} %`);
  problems.forEach((p) => console.log(`       ${p}`));
  return problems.length === 0;
}

// The dashboard script declares every function in one scope, so a second declaration with the
// same name silently replaces the first (this once broke frame(), the serial framer).
async function checkDuplicateFunctions() {
  const html = await readFile(join(ROOT, 'dashboard', 'index.html'), 'utf8');
  const seen = new Map();
  for (const m of html.matchAll(/function\s+([A-Za-z_$][\w$]*)\s*\(/g)) {
    seen.set(m[1], (seen.get(m[1]) || 0) + 1);
  }
  const dup = [...seen].filter(([, n]) => n > 1).map(([name]) => name);
  console.log(`${dup.length ? 'FAIL' : 'ok  '} dashboard/index.html: ` +
    (dup.length ? `functions declared more than once: ${dup.join(', ')}` : `${seen.size} unique functions`));
  return dup.length === 0;
}

async function main() {
  const args = process.argv.slice(2);
  let channel;
  const ci = args.indexOf('--channel');
  if (ci >= 0) channel = args.splice(ci, 2)[1];
  const files = args.length ? args.map((f) => normalize(f))
    : (await readdir(join(ROOT, 'data', 'samples')))
      .filter((f) => /^session_.*\.json$/.test(f)).sort().map((f) => join('data', 'samples', f));

  let ok = await checkDuplicateFunctions();
  const { chromium } = loadPlaywright();
  const server = await serve();
  const base = `http://127.0.0.1:${server.address().port}`;
  const browser = await chromium.launch(channel ? { channel } : {});
  try {
    for (const f of files) ok = (await checkSession(browser, base, f)) && ok;
  } finally {
    await browser.close();
    server.close();
  }
  console.log(ok ? 'PASS' : 'FAIL');
  process.exit(ok ? 0 : 1);
}

main().catch((e) => { console.error(e); process.exit(1); });
