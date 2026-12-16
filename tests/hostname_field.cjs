// Offline Chromium check of the Hostname field of the web page.
//
// Run: WEBUI_HTML=src/webui.html node tests/hostname_field.cjs
//
// The page loads the saved name, then the owner saves an unrelated setting.
// The name sent back must be the saved one, unchanged, except for the old
// automatic names of 0.6.0 (lower-case usp-mini and usp-mini-<12 hex>),
// which mean "automatic" and are sent back empty. The panel reads names the
// same way (src/MiniHostname.h), so a name the owner typed is never lost.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {chromium} = require('playwright-core');
const html = fs.readFileSync(process.env.WEBUI_HTML, 'utf8');

// Saved name -> name the page must send back on an unrelated save.
const cases = [
  ['USP-Mini', 'USP-Mini'],              // typed by hand in 0.6.0: kept
  ['USP-MINI-EC64C9D85812', 'USP-MINI-EC64C9D85812'],
  ['USP-PRO', 'USP-PRO'],                // reserved form saved before 0.6.1
  ['usp-ultra-a1b2c3', 'usp-ultra-a1b2c3'],
  ['Kitchen-Panel', 'Kitchen-Panel'],
  ['usp-mini', ''],                      // old automatic names: empty field
  ['usp-mini-ec64c9d85812', ''],
  ['usp-mini-EC64C9D85812', ''],
  ['', ''],
];

// Opens the page against a mock panel with the saved name `hostname` and
// returns the list of settings writes the page makes.
async function openPanel(browser, hostname) {
  const page = await browser.newPage();
  const errors = [];
  const writes = [];
  const state = {mode: 'mini', brightness: 60, chip: 'esp8266', rotation: 0,
    apPassSet: true, hostname, effectiveHostname: 'usp-ultra-d85812',
    clock: {lang: 'en', miniScreens: 123, miniRotateSec: 5}};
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
      return route.fulfill({json: {ok: true, reboot: false}});
    }
    if (path === '/api/status') {
      return route.fulfill({json: {fw: 'USP Mini', mode: 'sta',
        connected: true, version: '0.6.1-dev'}});
    }
    return route.abort();
  });
  page.setDefaultTimeout(4000);
  await page.goto('http://mock.test/');
  await page.waitForFunction(() => window.configReady);
  return {page, writes, errors};
}

// Loads one saved name, saves an unrelated change (brightness) and checks
// the name in the field and in the write.
async function check(browser, saved, expected) {
  const {page, writes, errors} = await openPanel(browser, saved);
  assert.equal(await page.locator('#hostname').inputValue(), expected,
    'field for ' + saved);
  await page.locator('#brightness').evaluate((e) => {
    e.value = '40';
  });
  await page.evaluate(() => saveAll());
  await page.waitForFunction(
    () => !document.getElementById('saveSettings').disabled);
  assert.equal(writes.length, 1, 'one write for ' + saved);
  assert.equal(writes[0].hostname, expected, 'sent name for ' + saved);
  assert.deepEqual(errors, []);
  await page.close();
}

(async () => {
  const browser = await chromium.launch({headless: true});
  try {
    for (const [saved, expected] of cases) {
      await check(browser, saved, expected);
    }
    console.log('PASS: saved names survive an unrelated save');
  } finally {
    await browser.close();
  }
})().catch((e) => {
  console.error(e);
  process.exitCode = 1;
});
