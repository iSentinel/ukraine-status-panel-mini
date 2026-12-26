// Offline Chromium check of a tap on a network in the Wi-Fi scan list
// (issue #331).
//
// Run: WEBUI_HTML=src/webui.html node tests/wifi_scan_pick.cjs
//
// A tap on a network that is already in the list must only put the cursor
// into its password field, not add the network a second time. Names are
// compared exactly, as Wi-Fi does: "Home" and "home" are two networks, and
// a space at the end counts. A tap never removes a row, changes the order
// or touches a password.
//
// "Save & connect" with the same networks restarts a panel in setup mode,
// and the page says so (issue #398).
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {chromium} = require('playwright-core');
const html = fs.readFileSync(process.env.WEBUI_HTML, 'utf8');

// Networks "found" by the scan of the mock panel.
const FOUND = ['Home', 'home', 'Home ', 'Cafe "A&B"', 'New'];

// what:  the case in words
// saved: networks stored in the panel
// taps:  networks tapped in the scan list, in this order
// names: names in the list afterwards
// row:   row with the cursor in its password field, null for none
const cases = [
  {what: 'a saved network after an empty row is not added again',
    saved: ['', 'Home'], taps: ['Home'], names: ['', 'Home'], row: 1},
  {what: 'a saved network in a list without empty rows',
    saved: ['Home', 'Office'], taps: ['Home'],
    names: ['Home', 'Office'], row: 0},
  {what: 'a name with quotes and an ampersand',
    saved: ['Home', 'Cafe "A&B"'], taps: ['Cafe "A&B"'],
    names: ['Home', 'Cafe "A&B"'], row: 1},
  {what: 'a new network takes the first empty row',
    saved: ['Home', '', ''], taps: ['New'],
    names: ['Home', 'New', ''], row: 1},
  {what: 'a new network gets a new row when none is empty',
    saved: ['Home'], taps: ['New'], names: ['Home', 'New'], row: 1},
  {what: 'other letter case is another network',
    saved: ['Home'], taps: ['home'], names: ['Home', 'home'], row: 1},
  {what: 'a space at the end is another network',
    saved: ['Home'], taps: ['Home '], names: ['Home', 'Home '], row: 1},
  {what: 'the same new network tapped twice is added once',
    saved: ['Home'], taps: ['New', 'New'], names: ['Home', 'New'], row: 1},
  {what: 'a saved network in a full list',
    saved: ['A', 'B', 'Home', 'D'], taps: ['Home'],
    names: ['A', 'B', 'Home', 'D'], row: 2},
  {what: 'a new network does not fit into a full list',
    saved: ['A', 'B', 'Home', 'D'], taps: ['New'],
    names: ['A', 'B', 'Home', 'D'], row: null},
  {what: 'a network saved twice before stays as it is',
    saved: ['Home', 'Home'], taps: ['Home'],
    names: ['Home', 'Home'], row: 0},
];

// Opens the Wi-Fi tab against a mock panel with the networks `saved` and
// runs the scan. `mode`: 'sta' is a connected panel, 'ap' one in setup mode.
// Returns the page, its errors and its settings writes.
async function openWifiTab(browser, saved, mode = 'sta') {
  const page = await browser.newPage();
  const errors = [];
  const writes = [];
  const state = {mode: 'mini', brightness: 60, chip: 'esp8266', rotation: 0,
    apPassSet: true, clock: {lang: 'en', miniScreens: 123, miniRotateSec: 5},
    wifi: saved.map((ssid) => ({ssid, passSet: ssid !== ''}))};
  const answers = {
    '/api/status': {fw: 'USP Mini', mode, connected: mode === 'sta',
      version: '0.6.1-dev'},
    '/api/scan': FOUND.map((ssid, i) => ({ssid, rssi: -40 - i, enc: true})),
  };
  page.on('pageerror', (e) => errors.push(e.message));
  await page.route('**/*', async (route) => {
    const req = route.request();
    const path = new URL(req.url()).pathname;
    if (path === '/') {
      return route.fulfill({contentType: 'text/html; charset=utf-8',
        body: html});
    }
    if (path === '/api/config') {
      if (req.method() === 'GET') return route.fulfill({json: state});
      writes.push(req.postDataJSON());
      // Like saveNeedsRestart() in the firmware for unchanged networks
      const reboot = mode === 'ap' && req.postDataJSON().connect === true;
      return route.fulfill({json: {ok: true, reboot}});
    }
    if (answers[path]) return route.fulfill({json: answers[path]});
    return route.abort();
  });
  page.setDefaultTimeout(4000);
  await page.goto('http://mock.test/');
  await page.waitForFunction(() => window.configReady);
  await page.locator('[data-t="wifi"]').click();
  await page.getByRole('button', {name: 'Scan networks'}).click();
  await page.locator('#scanList .net').first().waitFor();
  return {page, errors, writes};
}

// Row whose password field has the cursor, null when no field has it.
function rowWithCursor(page) {
  return page.evaluate(() => {
    const fields = [...document.querySelectorAll('#wifiTable .wp')];
    const row = fields.indexOf(document.activeElement);
    return row < 0 ? null : row;
  });
}

// Taps the networks of one case and checks the list, the cursor and what
// "Save & connect" sends: names only, so the panel keeps every stored
// password, and the wish to connect (issue 398).
async function check(browser, {what, saved, taps, names, row}) {
  const {page, errors, writes} = await openWifiTab(browser, saved);
  for (const ssid of taps) {
    await page.locator('#scanList .net').nth(FOUND.indexOf(ssid)).click();
  }
  const shown = await page.locator('#wifiTable .ws')
    .evaluateAll((fields) => fields.map((f) => f.value));
  assert.deepEqual(shown, names, what);
  assert.equal(await rowWithCursor(page), row, 'cursor: ' + what);
  const answered = page.waitForResponse((r) => r.request().method() === 'POST');
  await page.evaluate(() => saveWifi());
  await answered;
  assert.deepEqual(writes,
    [{wifi: names.filter(Boolean).map((ssid) => ({ssid})), connect: true}],
    'saved: ' + what);
  assert.deepEqual(errors, []);
  await page.close();
}

// A password typed before the tap must still be there after it.
async function checkTypedPassword(browser) {
  const {page, errors} = await openWifiTab(browser, ['Office', 'Home']);
  const field = page.locator('#wifiTable .wp').nth(1);
  await field.fill('new-password');
  await page.locator('#scanList .net').nth(FOUND.indexOf('Home')).click();
  assert.equal(await field.inputValue(), 'new-password');
  assert.equal(await rowWithCursor(page), 1);
  assert.deepEqual(errors, []);
  await page.close();
}

// The button pressed with the same network: what the page then says.
async function checkConnectAgain(browser, mode, message) {
  const {page, errors} = await openWifiTab(browser, ['Home'], mode);
  await page.locator('#saveWifiBtn').click();
  await page.waitForFunction(
    (text) => document.getElementById('toast').textContent === text, message);
  assert.deepEqual(errors, []);
  await page.close();
}

(async () => {
  const browser = await chromium.launch({headless: true});
  try {
    for (const one of cases) await check(browser, one);
    await checkTypedPassword(browser);
    await checkConnectAgain(browser, 'ap', 'Saved — rebooting...');
    await checkConnectAgain(browser, 'sta', 'Saved');
    console.log('PASS: a tap on a saved network does not add it again');
    console.log('PASS: "Save & connect" restarts a panel in setup mode');
  } finally {
    await browser.close();
  }
})().catch((e) => {
  console.error(e);
  process.exitCode = 1;
});
