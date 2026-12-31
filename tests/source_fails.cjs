// Offline Chromium check of three rows in the device list of the Status tab:
// "Failed requests since the start", "No answer now, asked less often" and
// "Last reset". The test checks that the first row:
//   1. it lists the sources that failed, in the page language, and works out
//      the failed alert checks from the panel's two alert counts;
//   2. it says 0 when nothing failed;
//   3. it is not there for a panel that does not send the counts;
// the second one names the sources that do not answer now with their pause,
// and is not there when all of them answer; and the third one says in words
// why the panel started, or what an older panel sends.
//
// Run:  WEBUI_HTML=src/webui.html node tests/source_fails.cjs
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {chromium} = require('playwright-core');
const html = fs.readFileSync(process.env.WEBUI_HTML || 'src/webui.html', 'utf8');

const TITLES = {en: 'Failed requests since the start', uk: 'Невдалих запитів від запуску',
  ru: 'Неудачных запросов с запуска'};

const PAUSES = {en: 'No answer now, asked less often', uk: 'Зараз не відповідають, питаємо рідше',
  ru: 'Сейчас не отвечают, спрашиваем реже'};
const STARTS = {en: 'Last reset', uk: 'Причина запуску', ru: 'Причина запуска'};

// Returns the text of the row `titles` on a page in `lang` ("" without the
// row), for a panel that adds `extra` to its status.
async function rowText(browser, lang, extra, titles = TITLES) {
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
  await page.locator('#status summary').click();   // the list is under "Details"
  const rows = (await page.locator('#statusBox .kv').allInnerTexts()).map(t => t.replace(/\s+/g, ' '));
  assert.deepEqual(errors, []);
  await page.close();
  return rows.find(text => text.startsWith(titles[lang])) || '';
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

    // The sources that do not answer now.
    const silent = {miniPauses: {weather: 15, fuel: 60}};
    assert.equal(await rowText(browser, 'en', silent, PAUSES),
      PAUSES.en + ' Weather: 15 min; Fuel prices: 60 min');
    assert.equal(await rowText(browser, 'uk', silent, PAUSES),
      PAUSES.uk + ' Погода: 15 хв; Ціни на пальне: 60 хв');
    assert.equal(await rowText(browser, 'ru', {miniPauses: {power: 10}}, PAUSES),
      PAUSES.ru + ' График света: 10 мин');
    assert.equal(await rowText(browser, 'en', {miniPauses: {}}, PAUSES), '');
    assert.equal(await rowText(browser, 'en', {}, PAUSES), '');

    // Why the panel started: every reason of RestartWhy.h has its words.
    assert.equal(await rowText(browser, 'uk', {miniRestart: 'update'}, STARTS),
      STARTS.uk + ' Оновлення прошивки');
    assert.equal(await rowText(browser, 'ru', {miniRestart: 'frozen'}, STARTS),
      STARTS.ru + ' Панель зависла и перезапустилась сама');
    assert.equal(await rowText(browser, 'en', {}, STARTS), STARTS.en + ' Power On');
    const header = fs.readFileSync('src/RestartWhy.h', 'utf8');
    const names = header.split('USP_FLASH = {')[1].split('}')[0].match(/[a-z-]+/g);
    assert.equal(names.length, 14);
    // The event history has only the number of a reason, so the order counts.
    const texts = fs.readFileSync('src/webui.html', 'utf8').split('var RESTART_TEXTS={')[1].split('};')[0];
    assert.deepEqual([...texts.matchAll(/^ ?'?([a-z-]+)'?:/gm)].map(m => m[1]), names);
    for (const name of names) {
      const text = await rowText(browser, 'en', {miniRestart: name}, STARTS);
      assert.notEqual(text, STARTS.en + ' Power On', name + ' has no words');
    }
  } finally {
    await browser.close();
  }
  console.log('source fails: ok');
}

main().catch(error => { console.error(error); process.exit(1); });
