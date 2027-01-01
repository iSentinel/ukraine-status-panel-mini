// Offline Chromium test of the alert map line in the screen list
// (Screens -> Screen rotation, docs/ALERT_MAP.md).
// Needs: USP_MINI_CRYPTO
// (it moves a screen past the crypto row of the screen order)
// Point WEBUI_HTML at src/webui.html:
//   WEBUI_HTML=src/webui.html node tests/alert_map_screen.cjs
//
// Checks that:
//  - the line is shown only when the panel says it has the screen
//    ("miniMapError" in /api/status);
//  - its check box follows bit 16384 of "miniScreens" and saves it;
//  - an order saved before the screen existed gets it at the end, and the
//    screen can be moved like the others;
//  - its "show now" button asks the panel for the screen "map";
//  - a panel without the screen keeps the owner's choice when saving;
//  - the page of a build with the screen names the source of the shapes;
//  - the views, the enlarged region and the threat signs ("miniMap") are
//    shown as stored, and a save sends them without the alert region;
//  - the occupied territory has its check box in the alert settings;
//  - the names of the regions are in the language of the page.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const {chromium} = require('playwright-core');
const html = fs.readFileSync(process.env.WEBUI_HTML, 'utf8');
const MAP = 16384;
const ORDER = [0, 11, 1, 10, 3, 5, 6, 7, 4, 8, 9, 13, 12, 15, 2];   // saved without the map

// Open the page of a panel with the settings `clock`. `hasScreen` is
// whether the panel's build has the alert map. `writes` collects
// what the page saves, `asked` the screens asked for with "show now".
async function openPage(browser, clock, hasScreen, writes, asked) {
  const page = await browser.newPage({viewport: {width: 900, height: 880}});
  const state = {mode: 'mini', brightness: 60, chip: 'esp8266', rotation: 0, apPassSet: true, clock};
  const status = {fw: 'USP Mini', mode: 'sta', connected: true, version: '0.6.1'};
  if (hasScreen) status.miniMapError = 'disabled';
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
  const row = page.locator('#scrMapBox');
  await page.waitForFunction(() => !document.getElementById('scrMapBox').hidden);
  assert(!await page.locator('#scrMap').isChecked());
  assert.deepEqual(await page.evaluate(() => screenOrder()), [...ORDER, 14]);
  // Switched on and moved up by one. The rows of screens this panel lacks
  // are hidden and skipped: the map changes places with the crypto screen.
  await page.locator('#scrMap').check();
  await row.locator('.moveUp').click();
  await save(page);
  assert.equal(writes[0].clock.miniScreens, 3 | MAP);
  assert.deepEqual(writes[0].clock.miniScreenOrder, [0, 11, 1, 10, 3, 5, 14, 7, 4, 8, 9, 13, 12, 15, 2, 6]);
  // "Show now" asks the panel for the screen by its name.
  // The click ends before the request is sent, so wait for its answer
  await Promise.all([page.waitForResponse('**/api/screen'), row.locator('.peek').click()]);
  assert.deepEqual(asked, ['page=map']);
  // Switched off again: the bit goes away.
  await page.locator('#scrMap').uncheck();
  await save(page);
  assert.equal(writes[1].clock.miniScreens, 3);
  await page.close();
}

// A panel without the screen: the line is hidden, and a save keeps the
// bit and the place the owner set on another build.
async function withoutScreen(browser) {
  const writes = [], asked = [], order = [14, ...ORDER];
  const page = await openPage(browser, {lang: 'en', miniScreens: 3 | MAP, miniScreenOrder: order}, false, writes, asked);
  assert(await page.locator('#scrMapBox').isHidden());
  if (await page.locator('#mapOccupiedBox').count()) {
    await page.locator('nav [data-t="alertSettings"]').click();
    assert(await page.locator('#mapOccupiedBox').isHidden());
  }
  await save(page);
  assert.equal(writes[0].clock.miniScreens, 3 | MAP);
  assert.deepEqual(writes[0].clock.miniScreenOrder, order);
  await page.close();
}

// The two views, the enlarged region and the signs of the threats.
async function views(browser) {
  const writes = [], stored = {views: 2, kinds: true, region: 22, occupied: true};
  // Settings from before the views: Ukraine alone, no signs, no other region.
  let page = await openPage(browser, {lang: 'en', miniScreens: 3 | MAP, miniAlertRegion: 14}, true, writes, []);
  if (!await page.locator('#mapSettings').count()) return page.close();   // page of a build without the map
  await page.waitForFunction(() => !document.getElementById('mapSettings').hidden);
  assert(await page.locator('#mapUkraine').isChecked());
  assert(!await page.locator('#mapOblast').isChecked() && !await page.locator('#mapKinds').isChecked());
  assert.equal(await page.locator('#mapRegion').inputValue(), '0');
  assert.equal(await page.locator('#mapRegion option').count(), 27);   // 26 regions and "alert region"
  await regionNames(page);
  await page.locator('#mapOblast').check();
  await page.locator('#mapKinds').check();
  await page.locator('#mapRegion').selectOption('9999');
  await save(page);
  assert.deepEqual(writes[0].clock.miniMap, {views: 3, kinds: true, region: 9999, occupied: false});
  assert.equal(writes[0].clock.miniAlertRegion, 14);   // the own alert stays
  // With no view ticked the panel shows Ukraine.
  await page.locator('#mapUkraine').uncheck();
  await page.locator('#mapOblast').uncheck();
  await save(page);
  assert.equal(writes[1].clock.miniMap.views, 1);
  await page.close();
  page = await openPage(browser, {lang: 'uk', miniScreens: 3, miniMap: stored}, true, writes, []);
  await save(page);
  assert.deepEqual(writes[2].clock.miniMap, stored);
  await page.close();
}

// The occupied territory has its check box among the alert settings. It is off
// at first, and a save changes nothing else of the alerts or the map.
async function occupied(browser) {
  const writes = [];
  const clock = {lang: 'uk', miniScreens: 3 | MAP, miniAlertRegion: 23,
    miniMap: {views: 1, kinds: false, region: 0}};
  const page = await openPage(browser, clock, true, writes, []);
  if (!await page.locator('#mapOccupiedBox').count()) return page.close();
  await page.locator('nav [data-t="alertSettings"]').click();
  await page.waitForFunction(() => !document.getElementById('mapOccupiedBox').hidden);
  assert(!await page.locator('#mapOccupied').isChecked());
  await save(page);
  await page.locator('#mapOccupied').check();
  await save(page);
  assert.deepEqual(writes[1].clock.miniMap, {views: 1, kinds: false, region: 0, occupied: true});
  writes[0].clock.miniMap.occupied = true;
  assert.deepEqual(writes[1].clock, writes[0].clock);
  await page.close();
}

// The hint tells the day of the table that is in the firmware.
function namesTheDay() {
  const header = fs.readFileSync(path.join(__dirname, '..', 'src', 'MiniOccupiedArea.h'), 'utf8');
  const day = /USP_MINI_OCCUPIED_DATE "(.+)"/.exec(header)[1];
  if (html.includes('id="mapOccupied"')) {
    assert(html.includes(`Data of ${day}`));
    assert.equal(html.split(day.split('-').reverse().join('.')).length, 3);   // two languages
  }
}

// Both lists of regions, and the words of the district list, follow the
// language of the page. Going back to a language brings its names back.
async function regionNames(page) {
  const expected = {
    ru: ['Харьковская область', 'г. Киев', '— вся область —'],
    en: ['Kharkiv region', 'Kyiv city', '— whole region —'],
    uk: ['Харківська область', 'м. Київ', '— уся область —'],
  };
  for (const lang of ['ru', 'en', 'uk', 'en']) {
    const seen = await page.evaluate(async lang => {
      applyLang(lang);
      await new Promise(done => setTimeout(done));
      const text = (list, value) => document.querySelector(`#${list} option[value="${value}"]`).text;
      const all = Array.from(document.querySelectorAll('#mapRegion option,#miniAlertRegion option'));
      return {map: [text('mapRegion', 22), text('mapRegion', 31), text('miniDistrict', '')],
              alert: [text('miniAlertRegion', 22), text('miniAlertRegion', 31), text('miniDistrict', '')],
              mixed: all.filter(o => o.text.includes(' / ') || lang === 'en' && /[а-яіїє]/i.test(o.text)).length,
              found: alertRegionFor('Львівська область')};
    }, lang);
    assert.deepEqual(seen, {map: expected[lang], alert: expected[lang], mixed: 0, found: '27'}, lang);
  }
}

// The licence of the shapes asks for their source wherever the map is.
function namesSource() {
  const hint = html.includes('Alert map: red and yellow');
  for (const text of ['data.humdata.org/dataset/cod-ab-ukr', 'SSPE Kartographia', 'CC BY 3.0 IGO', 'github.com/zhukovyuri/VIINA', 'ODbL 1.0'])
    assert.equal(html.includes(text), hint, text);
}

(async () => {
  namesSource();
  namesTheDay();
  const browser = await chromium.launch();
  try {
    await withScreen(browser);
    await withoutScreen(browser);
    await views(browser);
    await occupied(browser);
  } finally {
    await browser.close();
  }
  console.log('PASS: alert map line: shown only with the screen, saves its bit and order, show now, source named, views saved');
})().catch(e => { console.error(e); process.exit(1); });
