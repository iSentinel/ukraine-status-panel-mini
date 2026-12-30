// Offline Chromium check of a Wi-Fi search that goes wrong (#476).
//
// The made-up panel answers /api/scan when the test says so. Checked:
//   - a failed search says so, an empty list says "No networks found";
//   - several taps start one search, and the button works again after it;
//   - a search without an answer ends after 20 seconds, and an answer that
//     comes later does not replace the list of a newer search.
//
// Run:  WEBUI_HTML=src/webui.html node tests/wifi_scan_fail.cjs
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {chromium} = require('playwright-core');
const html = fs.readFileSync(process.env.WEBUI_HTML || 'src/webui.html', 'utf8');

const SCAN_MS = 20000;
const CONFIG = {mode: 'mini', brightness: 60, chip: 'esp32', rotation: 0, apPassSet: true,
  clock: {lang: 'en', miniScreens: 11, miniRotateSec: 15}, wifi: [{ssid: 'Home', passSet: true}]};
const STATUS = {fw: 'USP Mini', mode: 'sta', connected: true, version: '0.7.0', uptime: 100};
const network = ssid => [{ssid, rssi: -50, enc: true}];

// Opens the Wi-Fi tab. `scans` gets every search request, not answered yet.
async function openWifiTab(browser, scans) {
  const page = await browser.newPage();
  await page.clock.install();
  await page.route('**/*', route => {
    const path = new URL(route.request().url()).pathname;
    if (path === '/') return route.fulfill({contentType: 'text/html; charset=utf-8', body: html});
    if (path === '/api/config') return route.fulfill({json: CONFIG});
    if (path === '/api/status') return route.fulfill({json: STATUS});
    if (path === '/api/scan') return scans.push(route);
    return route.abort();
  });
  await page.goto('http://mock.test/');
  await page.waitForFunction(() => window.configReady);
  await page.locator('[data-t="wifi"]').click();
  return page;
}

async function main() {
  const browser = await chromium.launch(), scans = [];
  try {
    const page = await openWifiTab(browser, scans);
    const list = page.locator('#scanList');
    const button = page.getByRole('button', {name: 'Scan networks'});
    const started = async count => {
      for (let i = 0; i < 200 && scans.length < count; i++) await new Promise(done => setTimeout(done, 25));
      assert.equal(scans.length, count);
    };
    const shows = text => list.getByText(text).waitFor({timeout: 5000});

    await page.evaluate(() => { scan(); scan(); scan(); });
    await started(1);
    assert(await button.isDisabled());
    await scans[0].fulfill({status: 503, json: {error: 'the search failed, try again'}});
    await shows('The search failed');

    await button.click();   // waits until the button works again
    await started(2);
    await scans[1].fulfill({json: []});
    await shows('No networks found');

    await button.click();
    await started(3);
    await page.clock.runFor(SCAN_MS + 100);
    await shows('The search failed');
    await button.click();
    await started(4);
    await scans[3].fulfill({json: network('New')});
    await shows('New');
    await scans[2].fulfill({json: network('Old')}).catch(() => {});   // its request has ended
    await new Promise(done => setTimeout(done, 200));
    assert(!(await list.textContent()).includes('Old'));
    assert.equal(scans.length, 4);
  } finally {
    await browser.close();
  }
  console.log('wifi search that fails: ok');
}

main().catch(error => { console.error(error); process.exit(1); });
