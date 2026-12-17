// Offline Chromium test of the parts of the settings page that a build can
// leave out (docs/WEB_PAGE_PARTS.md): fuel prices, world clocks, Shelly.
//
// Run on the full page and on a page without those parts:
//   python3 tools/run_web_tests.py
//   python3 tools/run_web_tests.py --off-all
// or alone: WEBUI_HTML=src/webui.html node tests/page_parts.cjs
//
// The panel is made up by this test: it has a fuel list, a world clock, a
// Shelly meter, the "plan vs actual" power layout and SvitloBot "by Shelly"
// stored, and reports none of these features in its status (like a build
// without them). "Save settings" must then:
//   - with a part on the page: send the stored value back unchanged;
//   - with a part left out of the page: not send its key at all, so the
//     panel keeps the stored value for a later build that has the feature;
//   - keep every stored screen bit (also fuel, 512, whose switch is in the
//     fuel card) and the stored screen order in both cases;
//   - send the power layout "plan vs actual" and SvitloBot "by Shelly"
//     unchanged, also when the Shelly card they depend on is left out;
//   - work without a page error and without a refusal of the form.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {chromium} = require('playwright-core');
const html = fs.readFileSync(process.env.WEBUI_HTML, 'utf8');

// Each part: an element id that only that part has, the settings key it
// owns and the value the made-up panel has stored.
const PARTS = [
  {id: 'miniFuelCard', key: 'miniFuel', stored: 5},
  {id: 'worldClockCard', key: 'worldClocks',
   stored: [{tz: 'Europe/London', tzPosix: 'GMT0BST,M3.5.0/1,M10.5.0', label: 'London'}]},
  {id: 'miniShellyCard', key: 'miniShelly', stored: {host: '192.168.1.50', type: 1, phase: 0}},
];
const SCREENS = 1 | 2 | 16 | 512 | 2048;   // clock, weather, voltage, fuel, world
const ORDER = [0, 11, 1, 10, 3, 5, 6, 7, 4, 8, 9];
const SVITLOBOT = {mode: 2, offSec: 120, host: ''};

// Settings of the made-up panel.
function storedConfig() {
  const clock = {lang: 'en', miniScreens: SCREENS, miniRotateSec: 15,
    miniCurrency: {source: 0, list: 3, crypto: 7}, miniPowerLayout: 3,
    miniScreenOrder: ORDER, miniPower: {operator: 'dtek-kem', group: '1.1'},
    miniSvitlobot: {...SVITLOBOT, keySet: true}};
  for (const part of PARTS) clock[part.key] = structuredClone(part.stored);
  return {mode: 'mini', brightness: 60, chip: 'esp32', rotation: 0, apPassSet: true, clock};
}

// Opens the page against the made-up panel; every settings write is kept.
async function openPanel(browser) {
  const page = await browser.newPage();
  const errors = [], writes = [], state = storedConfig();
  page.on('pageerror', e => errors.push(e.message));
  await page.route('**/*', async route => {
    const req = route.request(), path = new URL(req.url()).pathname;
    if (path === '/') return route.fulfill({contentType: 'text/html; charset=utf-8', body: html});
    if (path === '/api/config') {
      if (req.method() === 'GET') return route.fulfill({json: state});
      writes.push(req.postDataJSON());
      return route.fulfill({json: {ok: true, reboot: false}});
    }
    if (path === '/api/status') return route.fulfill({json: {fw: 'USP Mini', mode: 'sta',
      connected: true, version: '0.6.1', miniPowerEnabled: true}});
    return route.abort();
  });
  page.setDefaultTimeout(4000);
  await page.goto('http://mock.test/');
  await page.waitForFunction(() => window.configReady);
  return {page, writes, errors};
}

(async () => {
  const browser = await chromium.launch({headless: true});
  try {
    const {page, writes, errors} = await openPanel(browser);
    await page.locator('#saveSettings').click();
    await page.waitForFunction(() => !document.getElementById('saveSettings').disabled);
    assert.deepEqual(errors, []);
    assert.equal(writes.length, 1, 'the settings were not saved');
    const sent = writes[0].clock;
    for (const part of PARTS) {
      if (html.includes(`id="${part.id}"`)) {
        assert.deepEqual(sent[part.key], part.stored, part.key);
        console.log('PASS', part.key, 'on the page: stored value sent back');
      } else {
        assert.equal(part.key in sent, false, part.key);
        console.log('PASS', part.key, 'left out of the page: not sent');
      }
    }
    assert.equal(sent.miniScreens, SCREENS, 'stored screens changed');
    assert.deepEqual(sent.miniScreenOrder, ORDER, 'stored screen order changed');
    console.log('PASS screen switches and order kept');
    assert.equal(sent.miniPowerLayout, 3);
    assert.deepEqual(sent.miniSvitlobot, SVITLOBOT);
    console.log('PASS plan vs actual and SvitloBot by Shelly kept');
    await page.close();
  } finally {
    await browser.close();
  }
})().catch(e => { console.error(e); process.exitCode = 1; });
