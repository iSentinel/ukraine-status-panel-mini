// Offline Chromium test of the diagnostics screen line in the screen list
// (Screens -> Screen rotation, F05).
// Needs: USP_MINI_DIAG_SCREEN
// Needs: USP_MINI_CRYPTO
// (it moves a screen past the crypto row of the screen order)
// Point WEBUI_HTML at src/webui.html:
//   WEBUI_HTML=src/webui.html node tests/diag_screen.cjs
//
// Checks that:
//  - the line is shown only when the panel says it has the screen
//    ("miniDiagScreen" in /api/status);
//  - its check box follows bit 8192 of "miniScreens" and saves it;
//  - the screen is last in a new order and can be moved like the others;
//  - its "show now" button asks the panel for the screen "diag";
//  - a panel without the screen keeps the owner's choice when saving.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {chromium} = require('playwright-core');
const html = fs.readFileSync(process.env.WEBUI_HTML, 'utf8');
const DIAG = 8192;
const ORDER = [0, 11, 1, 10, 3, 5, 6, 7, 4, 8, 9, 13, 12, 15];

// Open the page of a panel with the settings `clock`. `hasScreen` is
// whether the panel's build has the diagnostics screen. `writes` collects
// what the page saves, `asked` the screens asked for with "show now".
async function openPage(browser, clock, hasScreen, writes, asked) {
  const page = await browser.newPage({viewport: {width: 900, height: 880}});
  const state = {mode: 'mini', brightness: 60, chip: 'esp8266', rotation: 0, apPassSet: true, clock};
  const status = {fw: 'USP Mini', mode: 'sta', connected: true, version: '0.6.1'};
  if (hasScreen) status.miniDiagScreen = true;
  page.on('pageerror', e => { throw e; });
  await page.route('**/*', async route => {
    const req = route.request(), url = new URL(req.url());
    if (url.pathname === '/') return route.fulfill({contentType: 'text/html; charset=utf-8', body: html});
    if (url.pathname === '/api/config') {
      if (req.method() === 'GET') return route.fulfill({json: state});
      const patch = req.postDataJSON();
      writes.push(patch);
      Object.assign(state.clock, patch.clock);
      return route.fulfill({json: {ok: true, reboot: false}});
    }
    if (url.pathname === '/api/screen') {
      asked.push(req.postData());
      return route.fulfill({json: {ok: true}});
    }
    if (url.pathname === '/api/status') return route.fulfill({json: status});
    return route.abort();
  });
  page.setDefaultTimeout(4000);
  await page.goto('http://mock.test/');
  await page.waitForFunction(() => window.configReady);
  await page.locator('nav [data-t="screenSettings"]').click();
  return page;
}

// Press the main Save button and wait until the save is over.
async function save(page) {
  await page.locator('#saveSettings').click();
  await page.waitForFunction(() => !document.getElementById('saveSettings').disabled);
}

// A panel with the screen: the line is there, off by default, and saves.
async function withScreen(browser) {
  const writes = [], asked = [];
  const page = await openPage(browser, {lang: 'en', miniScreens: 3, miniScreenOrder: ORDER}, true, writes, asked);
  const row = page.locator('#scrDiagBox');
  await page.waitForFunction(() => !document.getElementById('scrDiagBox').hidden);
  assert(!await page.locator('#scrDiag').isChecked());
  assert.deepEqual(await page.evaluate(() => screenOrder()), [...ORDER, 2, 14]);
  // Switched on and moved up by one: the bit and the new order are saved.
  // The rows of screens this panel lacks are hidden and skipped, so the
  // diagnostics screen changes places with the crypto screen (6).
  await page.locator('#scrDiag').check();
  await row.locator('.moveUp').click();
  await save(page);
  assert.equal(writes[0].clock.miniScreens, 3 | DIAG);
  assert.deepEqual(writes[0].clock.miniScreenOrder, [0, 11, 1, 10, 3, 5, 13, 7, 4, 8, 9, 6, 12, 15, 2, 14]);
  // "Show now" asks the panel for the screen by its name.
  // The click ends before the request is sent, so wait for its answer
  await Promise.all([page.waitForResponse('**/api/screen'), row.locator('.peek').click()]);
  assert.deepEqual(asked, ['page=diag']);
  // Switched off again: the bit goes away.
  await page.locator('#scrDiag').uncheck();
  await save(page);
  assert.equal(writes[1].clock.miniScreens, 3);
  await page.close();
}

// A panel without the screen: the line is hidden, and a save keeps the
// bit the owner set on another build.
async function withoutScreen(browser) {
  const writes = [], asked = [];
  const page = await openPage(browser, {lang: 'en', miniScreens: 3 | DIAG, miniScreenOrder: ORDER}, false, writes, asked);
  assert(await page.locator('#scrDiagBox').isHidden());
  await save(page);
  assert.equal(writes[0].clock.miniScreens, 3 | DIAG);
  assert.deepEqual(writes[0].clock.miniScreenOrder, [...ORDER, 2, 14]);
  await page.close();
}

(async () => {
  const browser = await chromium.launch();
  try {
    await withScreen(browser);
    await withoutScreen(browser);
  } finally {
    await browser.close();
  }
  console.log('PASS: diagnostics screen line: shown only with the screen, saves its bit and order, show now');
})().catch(e => { console.error(e); process.exit(1); });
