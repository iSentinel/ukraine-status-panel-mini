// Offline Chromium test of the card "USP Hub" (WiFi tab): what the page saves
// for it and its line on Status (docs/HUB.md).
// Point WEBUI_HTML at src/webui.html:
//   WEBUI_HTML=src/webui.html node tests/hub_settings.cjs
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {chromium} = require('playwright-core');
const html = fs.readFileSync(process.env.WEBUI_HTML, 'utf8');

// Open the page of a panel with this stored "hub" (undefined: an older
async function openPage(browser, hub) {
  const page = await browser.newPage();
  const state = {mode: 'mini', brightness: 60, chip: 'esp8266', rotation: 0, apPassSet: true,
    clock: {lang: 'en', miniScreens: 3}, hub};
  page.on('pageerror', e => { throw e; });
  await page.route('**/*', async route => {
    const path = new URL(route.request().url()).pathname;
    if (path === '/') return route.fulfill({contentType: 'text/html; charset=utf-8', body: html});
    if (path === '/api/config') return route.fulfill({json: state});
    if (path === '/api/status') {
      return route.fulfill({json: {fw: 'USP Mini', mode: 'sta', connected: true, version: '0.7.1'}});
    }
    return route.abort();
  });
  page.setDefaultTimeout(4000);
  await page.goto('http://mock.test/');
  await page.waitForFunction(() => window.configReady);
  return page;
}

// Fill the field and return the address the page would save, or the error.
function address(page, text) {
  return page.evaluate(value => {
    document.getElementById('hub').value = value;
    try { return {saved: hubAddress()}; } catch (e) { return {error: e.message}; }
  }, text);
}

async function checkAddresses(browser) {
  const page = await openPage(browser, '192.168.1.10:8080');
  assert.equal(await page.evaluate(() => document.getElementById('hub').value), '192.168.1.10:8080');
  for (const good of ['', '192.168.1.10:8080', ' 10.0.0.2:65535 ']) {
    assert.equal((await address(page, good)).saved, good.trim());
  }
  for (const bad of ['192.168.1.10', '192.168.1.10:', '192.168.1.10:0', '192.168.1.10:65536',
    '192.168.1.300:80', 'hub.local:80', 'http://10.0.0.2:80', '10.0.0.2:80:80']) {
    assert.match((await address(page, bad)).error, /address and port/, bad);
  }
  await page.close();
}

async function checkSave(browser) {
  const page = await openPage(browser, '');
  await address(page, '192.168.1.10:8080');
  assert.equal(await page.evaluate(() => collect().hub), '192.168.1.10:8080');
  const line = status => page.evaluate(s => hubStatus(s), status);
  assert.match(await line({miniHubAnswers: 3, miniHubPaused: false}), /^answers/);
  assert.match(await line({miniHubAnswers: 3, miniHubPaused: true}), /^does not answer/);
  await page.close();
}

async function checkOlderFirmware(browser) {
  const page = await openPage(browser, undefined);
  assert.equal(await page.evaluate(() => document.getElementById('hubCard').hidden), true);
  assert.equal(await page.evaluate(() => 'hub' in collect()), false);
  await page.close();
}

(async () => {
  const browser = await chromium.launch();
  await checkAddresses(browser);
  await checkSave(browser);
  await checkOlderFirmware(browser);
  await browser.close();
  console.log('PASS USP Hub: settings and status');
})().catch(e => { console.error(e); process.exit(1); });
