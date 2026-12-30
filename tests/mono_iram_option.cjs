// Offline Chromium test of the monobank choice on the rates tab.
// Every panel offers monobank. An ESP8266 build without the second memory
// area (the release builds) reads the rates from the project's hourly file
// (docs/MONOBANK_RATES_FILE.md), and a note under the choice says so. A
// trial build with that area (docs/ULTRA_MONOBANK_IRAM.md) sends
// "monoIram": true in /api/config and asks the bank itself, like the ESP32
// boards: no note there.
// Needs: USP_MINI_CURRENCY
// Point WEBUI_HTML at the decompressed build asset.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {chromium} = require('playwright-core');
const html = fs.readFileSync(process.env.WEBUI_HTML, 'utf8');

// Opens the page against a mock panel with the given chip and IRAM flag,
// and returns the monobank <option> element.
async function openRates(browser, chip, monoIram) {
 const page = await browser.newPage({viewport: {width: 390, height: 880}});
 const errors = [];
 page.on('pageerror', e => errors.push(e.message));
 const config = {mode: 'mini', brightness: 60, chip, rotation: 0, apPassSet: true,
  clock: {lang: 'en', miniScreens: 123, miniCurrency: {source: 0, list: 3, crypto: 7},
   miniRotateSec: 5}};
 if (monoIram !== undefined) config.monoIram = monoIram;
 await page.route('**/*', route => {
  const path = new URL(route.request().url()).pathname;
  if (path === '/') return route.fulfill({contentType: 'text/html; charset=utf-8', body: html});
  if (path === '/api/config') return route.fulfill({json: config});
  if (path === '/api/status') return route.fulfill({json: {fw: 'USP Mini', mode: 'sta',
   connected: true, version: '0.6.1', miniFuelError: 'disabled'}});
  return route.abort();
 });
 page.setDefaultTimeout(4000);
 await page.goto('http://mock.test/');
 await page.waitForFunction(() => window.configReady);
 return {page, errors, mono: page.locator('#miniCurrencySource option[value="1"]')};
}

// One case: what the choice and the note under it look like for this chip
// and flag.
async function check(browser, chip, monoIram, fromFile) {
 const {page, errors, mono} = await openRates(browser, chip, monoIram);
 assert.equal(await mono.isDisabled(), false, chip + ' ' + monoIram);
 assert.equal((await mono.textContent()).trim(), 'monobank', chip + ' ' + monoIram);
 assert.equal(await page.locator('#monoFile').getAttribute('hidden') === null, fromFile,
  'note ' + chip + ' ' + monoIram);
 // With monobank chosen all three currencies can be ticked.
 await page.click('#navRates');
 await page.selectOption('#miniCurrencySource', '1');
 for (const box of ['curUSD', 'curEUR', 'curPLN'])
  assert.equal(await page.locator('#' + box).isDisabled(), false, box + ' ' + chip);
 assert.deepEqual(errors, []);
 await page.close();
}

(async () => {
 const launch = {headless: true};
 if (process.env.BUNDLED_CHROMIUM) {
  const lib = require('@sparticuz/chromium');
  launch.executablePath = await lib.executablePath();
  launch.args = lib.args.filter(x => x !== '--single-process');
 }
 const browser = await chromium.launch(launch);
 try {
  await check(browser, 'esp8266', undefined, true);    // release build
  await check(browser, 'esp8266', false, true);        // flag present but off
  await check(browser, 'esp8266', true, false);        // trial build
  await check(browser, 'esp32', undefined, false);
  console.log('mono_iram_option: OK');
 } finally { await browser.close(); }
})().catch(e => { console.error(e); process.exitCode = 1; });
