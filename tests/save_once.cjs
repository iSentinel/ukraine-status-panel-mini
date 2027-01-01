// Offline Chromium check of the saves of the settings page (#473).
//
// The made-up panel is a small web server on this computer, because it must
// be able to stop in the middle of an answer. The browser's clock is a
// made-up one, so the time limits pass at once. Checked for "Save & connect",
// "Save settings", "Save rates", "Save fuel" (on a page that has it) and the
// import of a settings file:
//   - two taps send one save, and no other save can start meanwhile;
//   - without an answer, or with half of one, the save ends after its time
//     limit, says that the outcome is not known, keeps what was typed and is
//     never sent again by itself; the page then asks for the status again;
//   - an answer that comes after the limit changes nothing;
//   - Retry, which replaces what is typed, does nothing while a save runs;
//   - a refused save says why, and the buttons work again;
//   - before a planned restart the buttons stay off.
//
// Run:  WEBUI_HTML=src/webui.html node tests/save_once.cjs
const assert = require('node:assert/strict');
const fs = require('node:fs');
const http = require('node:http');
const {chromium} = require('playwright-core');
const html = fs.readFileSync(process.env.WEBUI_HTML || 'src/webui.html', 'utf8');

const SAVE_MS = 20000;   // the page's limit for one request of a save
const TYPED = 'Typed by hand';
const SETTINGS = {mode: 'mini', brightness: 60, chip: 'esp32', rotation: 0, apPassSet: true,
  hostname: 'kitchen', wifi: [{ssid: 'Home', passSet: true}], auth: {user: 'admin', passSet: false},
  display: {colorOrder: 'auto', invert: false, rGain: 100, gGain: 100, bGain: 100},
  clock: {lang: 'en', tz: 'Europe/Kyiv', tzPosix: 'EET-2EEST,M3.5.0/3,M10.5.0/4', weatherCity: 0,
    miniScreens: 11, miniRotateSec: 15, nightLevel: 5, miniAlertRegion: 31,
    miniDistrict: {key: '', name: ''}, miniPower: {operator: '', group: ''}}};
const STATUS = {fw: 'USP Mini', mode: 'sta', connected: true, version: '0.7.0', uptime: 100,
  miniPowerEnabled: false, miniFuelError: ''};   // it has fuel prices
const HAS_FUEL = html.includes('id="saveFuel"');
const SAVES = ['saveWifi()', 'saveAll()', 'saveRatesOnly()', 'importCfg()',
  ...(HAS_FUEL ? ['saveRatesOnly(true)'] : [])];

// How the panel answers a request: `mode` is 'good', 'reboot', 'refuse',
// 'silent' (nothing comes) or 'half' (the answer stops in the middle).
function reply(res, mode, good) {
  if (mode === 'silent') return;
  res.setHeader('Content-Type', 'application/json');
  if (mode === 'refuse') res.statusCode = 400;
  const text = JSON.stringify(mode === 'refuse' ? {ok: false, error: 'Bad value'}
    : mode === 'reboot' ? {ok: true, reboot: true} : good);
  if (mode === 'half') res.write(text.slice(0, 5));
  else res.end(text);
}

function startPanel() {
  const panel = {saves: 0, statuses: 0, read: 'good', save: 'good', open: []};
  panel.server = http.createServer((req, res) => {
    const path = new URL(req.url, 'http://panel').pathname;
    if (path === '/') {
      res.setHeader('Content-Type', 'text/html; charset=utf-8');
      return res.end(html);
    }
    if (path === '/api/status') {
      panel.statuses++;
      return reply(res, 'good', STATUS);
    }
    if (req.method === 'POST') {
      panel.saves++;
      panel.open.push(res);
      req.resume();
      return req.on('end', () => reply(res, panel.save, {ok: true, reboot: false}));
    }
    if (path === '/api/config') return reply(res, panel.read, SETTINGS);
    res.statusCode = 404;
    return res.end('{}');
  });
  return new Promise(done => panel.server.listen(0, '127.0.0.1', () => done(panel)));
}

const realPause = ms => new Promise(done => setTimeout(done, ms));

// Waits (in real time) until `check` is true: the server's answers are real.
async function until(check, what) {
  for (let i = 0; i < 200; i++) {
    if (await check()) return;
    await realPause(25);
  }
  assert.fail(`still waiting: ${what}`);
}

const buttonsOff = page => page.evaluate(() => ['saveSettings', 'saveRates', 'saveFuel', 'saveWifiBtn']
  .filter(id => document.getElementById(id)).map(id => document.getElementById(id).disabled));
const noticeShown = page => page.evaluate(() => !document.getElementById('configNotice').hidden);
const toastText = page => page.evaluate(() => document.getElementById('toast').textContent);
const free = page => page.evaluate(() => configReady && !settingsSaving && statusHeld === 0);

// Opens the page of a panel and types the name of a network.
async function openPage(browser, panel) {
  const page = await browser.newPage();
  page.on('dialog', dialog => dialog.accept());
  await page.clock.install();
  await page.goto(`http://127.0.0.1:${panel.server.address().port}/`);
  await until(() => free(page), 'the settings');
  await until(() => page.evaluate(() => fwStatus !== null), 'the status');
  await page.evaluate(name => { document.querySelector('#wifiTable .ws').value = name; }, TYPED);
  await page.setInputFiles('#cfgFile', {name: 'c.json', mimeType: 'application/json',
    buffer: Buffer.from(JSON.stringify(SETTINGS))});
  Object.assign(panel, {saves: 0, statuses: 0, open: []});
  return page;
}

async function twoTaps(page, panel, save) {
  panel.save = 'silent';
  await page.evaluate(code => { eval(code); eval(code); }, save);
  await until(() => panel.saves > 0, `${save} reaches the panel`);
  for (const other of SAVES) await page.evaluate(code => { eval(code); }, other);
  await page.evaluate(() => document.dispatchEvent(new Event('visibilitychange')));
  await realPause(150);
  assert.equal(panel.saves, 1, `${save}: one save`);
  assert((await buttonsOff(page)).every(Boolean), `${save}: every button is off`);
  assert.equal(await page.evaluate(() => statusHeld), 1);
}

// The end of a save without a whole answer.
async function checkLost(page, panel, save) {
  await page.clock.runFor(SAVE_MS + 100);
  await until(() => free(page), `${save} ends`);
  assert(await noticeShown(page), `${save}: the notice`);
  assert((await toastText(page)).includes('may or may not be saved'));
  assert((await buttonsOff(page)).every(off => !off));
  const before = panel.statuses;
  await page.clock.runFor(5000);
  // Wait in real time: running the clock on would make the page give up on
  // a request that has not reached the panel yet (its limit is 8 seconds).
  await until(() => panel.statuses > before, `${save}: the status is asked for again`);
  for (let i = 0; i < 11; i++) {   // the rest of one more minute
    await page.clock.runFor(5000);
    await realPause(20);
  }
  assert.equal(panel.saves, 1, `${save}: not sent again`);
  assert.equal(await page.inputValue('#wifiTable .ws'), TYPED);
}

async function testLostAnswer(browser, panel, save) {
  const page = await openPage(browser, panel);
  await twoTaps(page, panel, save);
  await checkLost(page, panel, save);
  panel.open.forEach(res => res.end('{"ok":true,"reboot":true}'));   // too late
  await realPause(100);
  assert(await noticeShown(page) && await free(page));
  await page.click('#retryConfig');   // the owner reads the settings again
  await until(async () => !await noticeShown(page), 'the settings are read again');
  assert.equal(await page.inputValue('#wifiTable .ws'), 'Home');
  await page.close();
}

// After a save with a lost answer the owner saves again. Until that save is
// over, Retry must not read the settings over what is typed.
async function testRetryWaits(browser, panel, save) {
  const page = await openPage(browser, panel);
  panel.save = 'silent';
  await page.evaluate(code => { eval(code); }, save);
  await until(() => panel.saves === 1, `${save} reaches the panel`);
  await page.clock.runFor(SAVE_MS + 100);
  await until(async () => await free(page) && await noticeShown(page), `${save} ends`);
  await page.evaluate(code => { eval(code); }, save);
  await until(() => panel.saves === 2, `${save} reaches the panel again`);
  const retry = page.locator('#retryConfig');
  assert(await retry.isVisible() && await retry.isDisabled(), `${save}: Retry is off`);
  await page.evaluate(() => document.getElementById('retryConfig').click());
  await realPause(150);
  assert.equal(await page.inputValue('#wifiTable .ws'), TYPED);
  reply(panel.open[1], 'refuse');
  await until(() => free(page), `${save} is refused`);
  assert(await retry.isEnabled());
  await page.close();
}

async function testHalfAnswer(browser, panel, save) {
  const page = await openPage(browser, panel);
  panel.save = 'half';
  await page.evaluate(code => { eval(code); }, save);
  await until(() => panel.saves > 0, `${save} reaches the panel`);
  await realPause(100);
  await checkLost(page, panel, save);
  await page.close();
}

async function testAnswers(browser, panel, save) {
  const page = await openPage(browser, panel);
  panel.save = 'refuse';
  await page.evaluate(code => { eval(code); }, save);
  await until(async () => panel.saves === 1 && await free(page), `${save} is refused`);
  assert((await toastText(page)).includes('Bad value'));
  assert(!await noticeShown(page));
  panel.save = 'reboot';
  await page.evaluate(code => { eval(code); }, save);
  await until(async () => panel.saves === 2 && await page.evaluate(() => rebootPlanned && !statusHeld),
    `${save} before a restart`);
  assert((await buttonsOff(page)).every(Boolean), `${save}: off until the page is loaded again`);
  await page.close();
}

// The read before a save gets no answer: nothing was sent, and it says so.
async function testReadFails(browser, panel, save) {
  const page = await openPage(browser, panel);
  panel.read = 'silent';
  await page.evaluate(code => { eval(code); }, save);
  await realPause(100);
  await page.clock.runFor(SAVE_MS + 100);
  await until(() => free(page), `${save} ends`);
  assert((await toastText(page)).includes('No answer from the panel'));
  assert(!await noticeShown(page) && panel.saves === 0);
  panel.read = 'good';
  await page.close();
}

async function main() {
  const panel = await startPanel(), browser = await chromium.launch();
  try {
    for (const save of SAVES) {
      await testLostAnswer(browser, panel, save);
      await testRetryWaits(browser, panel, save);
      await testHalfAnswer(browser, panel, save);
      await testAnswers(browser, panel, save);
    }
    await testReadFails(browser, panel, 'saveAll()');
    await testReadFails(browser, panel, 'saveRatesOnly()');
  } finally {
    await browser.close();
    panel.server.closeAllConnections();
    panel.server.close();
  }
  console.log('one save at a time: ok');
}

main().catch(error => { console.error(error); process.exit(1); });
