// Test of tools/check_page.cjs, which looks through every tab of the
// settings page in every language, width and theme.
//
//   1. The real page, with the made-up panel, has no script error, no failed
//      request, no tab wider than the window and no double id.
//   2. A page with these faults is reported, each fault by its name.
//   3. Nothing but the settings, the status, the history and the doses of
//      medicines is asked for, and nothing is sent.
//
// Run:  WEBUI_HTML=src/webui.html node tests/check_page_tool.cjs
const assert = require('node:assert/strict');
const fs = require('node:fs');
const http = require('node:http');
const {chromium} = require('playwright-core');
const {checkPage, startMock} = require('../tools/check_page.cjs');
const html = fs.readFileSync(process.env.WEBUI_HTML || 'src/webui.html', 'utf8');

// Faults the page is known to have (issue 573). Remove a line when it is repaired.
const KNOWN = [/ no name: /, / text does not fit: <button id="openCrypto"/];

// A small page with one tab and one fault of each kind.
const FAULTY = `<!doctype html><nav><button data-t="one">One</button></nav>
<main style="width:2000px"><i id="twin"></i><i id="twin"></i><input id="mute">
<label>Named <input id="named"></label><select id="list"><option>A choice</option></select>
<button id="tight" style="width:20px;white-space:nowrap;overflow:hidden">Long text</button></main>
<script>var configReady=true,lastStatusAt=1;function applyLang(){}function setTheme(){}function openTab(){}
fetch('/api/status');fetch('/api/meds?from=0');fetch('/api/meds',{method:'POST',body:'do=clear'}).catch(()=>{});fetch('/api/reboot',{method:'POST'}).catch(()=>{});fetch('/api/scan').catch(()=>{});
setTimeout(()=>{throw Error('broken script')})</script>`;

// A server of the page `text`. What is not the page goes to `rest`.
function serve(text, rest) {
  const server = http.createServer((req, res) => {
    if (req.url !== '/') return rest(req, res);
    res.setHeader('Content-Type', 'text/html; charset=utf-8');
    return res.end(text);
  });
  return new Promise(done => server.listen(0, '127.0.0.1', () => done({
    url: `http://127.0.0.1:${server.address().port}/`,
    stop: () => { server.closeAllConnections(); server.close(); },
  })));
}

async function testRealPage(browser) {
  const mock = await startMock(), asked = new Set();
  // The page under test is that of WEBUI_HTML, the answers are the mock's.
  const front = await serve(html, async (req, res) => {
    asked.add(`${req.method} ${new URL(req.url, mock.url).pathname}`);
    const answer = await fetch(new URL(req.url, mock.url));
    res.writeHead(answer.status, {'Content-Type': answer.headers.get('content-type')});
    res.end(Buffer.from(await answer.arrayBuffer()));
  });
  try {
    const {tabs, looks, problems} = await checkPage(browser, {url: front.url});
    assert(tabs >= 6, 'the tabs of the page');
    assert.equal(looks, tabs * 3 * 2 * 3, 'every width, theme and language');
    // The made-up panel has a medicine, so the page reads its doses at once.
    if (html.includes('id="medsCard"')) assert(asked.has('GET /api/meds'), 'the doses are read');
    assert.deepEqual([...problems.keys()].filter(text => !KNOWN.some(known => known.test(text))), []);
  } finally {
    front.stop();
    mock.stop();
  }
}

async function testFaults(browser) {
  const asked = [];
  const panel = await serve(FAULTY, (req, res) => {
    asked.push(`${req.method} ${req.url}`);
    res.statusCode = 503;
    res.end();
  });
  try {
    const {problems} = await checkPage(browser, {url: panel.url});
    const found = [...problems.keys()].join('\n');
    for (const text of ['two elements with the id twin', 'script error: broken script', 'answer 503: /api/status',
      'request stopped: POST /api/reboot', 'request stopped: POST /api/meds', 'request stopped: GET /api/scan', 'one: wider than the window',
      'no name: <input id="mute"', 'no name: <select id="list"', 'text does not fit: <button id="tight"'])
      assert(found.includes(text), `not reported: ${text}\n${found}`);
    assert(!found.includes('id="named"'), 'a field with a label is right');
    assert.deepEqual(asked.sort(), ['GET /api/meds?from=0', 'GET /api/status'], 'nothing else reaches the panel');
  } finally {
    panel.stop();
  }
}

// A panel that is not there is a result of the check, not a crash.
async function testNoPanel(browser) {
  const {times, looks, problems} = await checkPage(browser, {url: 'http://127.0.0.1:9/', opens: 2});
  assert.deepEqual([times, looks], [[], 0]);
  assert([...problems.keys()].some(text => text.startsWith('the page did not open')));
}

async function main() {
  const browser = await chromium.launch();
  try {
    await testRealPage(browser);
    await testFaults(browser);
    await testNoPanel(browser);
  } finally {
    await browser.close();
  }
  console.log('check of the whole page: ok');
}

main().catch(error => { console.error(error); process.exit(1); });
