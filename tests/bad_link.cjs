// Offline Chromium check of the settings page on a bad connection. The
// answers come from tools/mock_panel.py, which spoils them on purpose
// (tools/link_faults.py). Saves on a bad connection: tests/save_once.cjs.
//
// For every fault (cut, closed, refused, late and no answer at all):
//   - an open page says that the panel is unavailable, keeps what was
//     typed, never sends two status requests at once, and is well again by
//     itself after the first good answer;
//   - a page opened during the fault says why it has no settings, does not
//     let them be saved, and reads them after Retry.
// A slow answer (3 seconds) is still taken.
//
// Run:  WEBUI_HTML=src/webui.html node tests/bad_link.cjs
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {chromium} = require('playwright-core');
const {startMock} = require('../tools/check_page.cjs');
const html = fs.readFileSync(process.env.WEBUI_HTML || 'src/webui.html', 'utf8');

const FAULTS = ['cut', 'close', 'error', 'late', 'silent'];
const TYPED = 'Typed by hand';
// The page's limits for the settings and for the status, and its pause.
const CONFIG_MS = 20000, STATUS_MS = 8000, PAUSE_MS = 5000;

async function link(mock, fault) {
  const answer = await fetch(new URL('/mock/link', mock.url), {method: 'POST', body: fault});
  assert.equal(answer.status, 200, fault);
}

// Opens the page under test with the made-up clock of the browser.
// `t.most` is the largest number of status requests at one moment.
async function openPage(browser, mock) {
  const t = {page: await browser.newPage(), now: 0, most: 0, asked: 0}, {page} = t;
  const isStatus = request => request.url().endsWith('/api/status');
  page.on('request', r => { if (isStatus(r)) { t.asked++; t.most = Math.max(t.most, ++t.now); } });
  for (const end of ['requestfinished', 'requestfailed']) page.on(end, r => { if (isStatus(r)) t.now--; });
  await page.clock.install();
  await page.route(mock.url, route => route.fulfill({contentType: 'text/html; charset=utf-8', body: html}));
  await page.goto(mock.url);
  return t;
}

// Moves the page's clock on in short steps, until `check` (in the page) is
// true or `ms` are over; says whether it became true. The answers of the
// server are real, so each step waits a little; on a busy computer they
// take longer.
async function runOn(page, ms, check = () => false) {
  for (let passed = 0; passed <= ms; passed += 1000) {
    if (await page.evaluate(check)) return true;
    await page.clock.runFor(1000);
    await new Promise(done => setTimeout(done, 50));
  }
  return false;
}

async function until(page, ms, check, what) {
  assert(await runOn(page, ms, check), 'not in time: ' + what);
}

// A page that still waits for its first status looks the same as a page
// that has it, so the time of the last answer is asked for too.
const isWell = () => configReady && lastStatusAt !== null &&
  !document.getElementById('statusBox').hidden && document.getElementById('statusNotice').hidden;
const isLost = () => document.getElementById('statusBox').hidden &&
  !document.getElementById('statusNotice').hidden && lastStatusAt !== null;

async function testOpenPage(browser, mock, fault) {
  await link(mock, 'good');
  const t = await openPage(browser, mock), {page} = t;
  // No clock to move here: the first answers only need real time.
  await page.waitForFunction(isWell, null, {timeout: 15000});
  await page.evaluate(name => { document.querySelector('#wifiTable .ws').value = name; }, TYPED);
  await link(mock, fault);
  await until(page, PAUSE_MS + STATUS_MS + 1000, isLost, `${fault}: the page says so`);
  const before = t.asked;
  await runOn(page, 2 * (PAUSE_MS + STATUS_MS));
  assert(t.asked > before, `${fault}: the page goes on asking`);
  assert.equal(t.most, 1, `${fault}: one status request at a time`);
  assert.equal(await page.evaluate(isLost), true, `${fault}: still said`);
  await link(mock, 'good');
  await until(page, PAUSE_MS + STATUS_MS + 1000, isWell, `${fault}: well again by itself`);
  assert.equal(await page.inputValue('#wifiTable .ws'), TYPED, `${fault}: the typed text stays`);
  await page.close();
}

async function testNewPage(browser, mock, fault) {
  await link(mock, fault);
  const {page} = await openPage(browser, mock);
  await until(page, CONFIG_MS + 1000, () => !document.getElementById('retryConfig').disabled,
    `${fault}: Retry is offered`);
  assert.equal(await page.isVisible('#configNotice'), true, `${fault}: a note`);
  assert.equal(await page.isDisabled('#saveSettings'), true, `${fault}: nothing to save`);
  await link(mock, 'good');
  await page.click('#retryConfig');
  await until(page, CONFIG_MS, isWell, `${fault}: the settings after Retry`);
  assert.equal(await page.isVisible('#configNotice'), false, `${fault}: no note any more`);
  assert.equal(await page.isDisabled('#saveSettings'), false, `${fault}: they can be saved`);
  await page.close();
}

// Here the clock is the real one: the answer needs 3 real seconds.
async function testSlow(browser, mock) {
  await link(mock, 'slow');
  const page = await browser.newPage();
  await page.route(mock.url, route => route.fulfill({contentType: 'text/html; charset=utf-8', body: html}));
  await page.goto(mock.url);
  await page.waitForFunction(isWell, null, {timeout: 15000});
  await page.close();
}

async function main() {
  const mock = await startMock(), browser = await chromium.launch();
  try {
    for (const fault of FAULTS) {
      await testOpenPage(browser, mock, fault);
      await testNewPage(browser, mock, fault);
    }
    await testSlow(browser, mock);
  } finally {
    await browser.close();
    mock.stop();
  }
  console.log('the page on a bad connection: ok');
}

main().catch(error => { console.error(error); process.exit(1); });
