// Offline Chromium check of the row "Failed requests since the start" in the
// device list of the Status tab. The test checks that:
//   1. it lists the sources that failed, in the page language, and works out
//      the failed alert checks from the panel's two alert counts;
//   2. it says 0 when nothing failed;
//   3. it is not there for a panel that does not send the counts.
//
// Run:  WEBUI_HTML=src/webui.html node tests/source_fails.cjs
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {chromium} = require('playwright-core');
const html = fs.readFileSync(process.env.WEBUI_HTML || 'src/webui.html', 'utf8');

const TITLES = {en: 'Failed requests since the start', uk: 'Невдалих запитів від запуску',
  ru: 'Неудачных запросов с запуска'};

// Returns the text of the row on a page in `lang` ("" without the row), for
// a panel that adds `extra` to its status.
async function rowText(browser, lang, extra) {
  const page = await browser.newPage();
  const errors = [];
  page.on('pageerror', e => errors.push(e.message));
  await page.route('**/*', route => {
    const path = new URL(route.request().url()).pathname;
    if (path === '/') return route.fulfill({contentType: 'text/html; charset=utf-8', body: html});
    if (path === '/api/config') {
      return route.fulfill({json: {mode: 'mini', brightness: 60, chip: 'esp8266', rotation: 0,
        clock: {lang, miniScreens: 11}}});
    }
    if (path === '/api/status') {
      return route.fulfill({json: {fw: 'USP Mini', mode: 'sta', connected: true, version: '0.6.2',
        uptime: 5000000, reset: 'Power On', ...extra}});
    }
    return route.abort();
  });
  page.setDefaultTimeout(4000);
  await page.goto('http://mock.test/');
  await page.waitForFunction(() => window.configReady);
  await page.waitForFunction(() => document.querySelectorAll('#statusBox .kv').length > 3);
  const rows = (await page.locator('#statusBox .kv').allInnerTexts()).map(t => t.replace(/\s+/g, ' '));
  assert.deepEqual(errors, []);
  await page.close();
  return rows.find(text => text.startsWith(TITLES[lang])) || '';
}

async function main() {
  const browser = await chromium.launch();
  try {
    // 1. Failed sources and 4 failed alert checks.
    const failed = {miniAlertChecks: 100, miniAlertGoodChecks: 96, miniFails: {weather: 3, power: 1, backup: 2}};
    assert.equal(await rowText(browser, 'en', failed),
      TITLES.en + ' Alerts: 4; Weather: 3; Power schedule: 1; Backup schedule: 2');
    assert.equal(await rowText(browser, 'uk', failed),
      TITLES.uk + ' Тривоги: 4; Погода: 3; Графік світла: 1; Запасний графік: 2');
    assert.equal(await rowText(browser, 'ru', failed),
      TITLES.ru + ' Тревоги: 4; Погода: 3; График света: 1; Запасной график: 2');

    // 2 and 3. Nothing failed; an older panel.
    assert.equal(await rowText(browser, 'en',
      {miniAlertChecks: 100, miniAlertGoodChecks: 100, miniFails: {}}), TITLES.en + ' 0');
    assert.equal(await rowText(browser, 'en', {miniAlertChecks: 100, miniAlertGoodChecks: 96}), '');
  } finally {
    await browser.close();
  }
  console.log('source fails: ok');
}

main().catch(error => { console.error(error); process.exit(1); });
