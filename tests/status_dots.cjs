// Offline Chromium test of the card "Status dots" (Screens tab): the dots
// can be hidden on each screen on its own.
//
// The panel is made up by this test. It checks that:
//   1. a panel that never had the setting shows the dots on every screen,
//      and saving the page keeps it so;
//   2. every screen of the order list has a check box with the same name;
//      the full-screen alert, which has no dots, has none;
//   3. unticking a screen saves its bit; the choice is shown again after
//      the save, and ticking the screen puts its dots back;
//   4. a screen this build does not offer keeps its choice;
//   5. the names follow the page language.
//
// Run:  WEBUI_HTML=src/webui.html node tests/status_dots.cjs
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {chromium} = require('playwright-core');
const html = fs.readFileSync(process.env.WEBUI_HTML || 'src/webui.html', 'utf8');

const CLOCK = 1, WEATHER = 2, MAP = 16384;   // bits of the screens

// Settings and status of the made-up panel; it has no alert map.
const config = {mode: 'mini', brightness: 60, chip: 'esp8266', clock: {
  lang: 'uk', tz: 'Europe/Kyiv', tzPosix: 'EET-2EEST,M3.5.0/3,M10.5.0/4', weatherCity: 0,
  lat: 50.45, lon: 30.52, miniScreens: 3, miniAlerts: true, miniAlertRegion: 31,
  miniAlertPriority: false, miniAlertInRotation: true}};
const status = {fw: 'USP Mini', mode: 'sta', connected: true, version: '0.6.1'};
const writes = [];   // what the page saved

// Answer one request of the page.
function answer(route) {
  const req = route.request(), url = new URL(req.url());
  if (url.pathname === '/') return route.fulfill({contentType: 'text/html; charset=utf-8', body: html});
  if (url.pathname === '/api/status') return route.fulfill({json: status});
  if (url.pathname !== '/api/config') return route.abort();
  if (req.method() === 'GET') return route.fulfill({json: config});
  writes.push(req.postDataJSON());
  Object.assign(config.clock, writes.at(-1).clock);   // read back after the save
  return route.fulfill({json: {ok: true, reboot: false}});
}

// Press Save and return the hidden screens the page sent.
async function save(page) {
  const before = writes.length;
  await page.click('#saveSettings');
  await page.waitForFunction(() => !document.getElementById('saveSettings').disabled);
  assert.equal(writes.length, before + 1, 'one save was sent');
  return writes.at(-1).clock.miniDotsHidden;
}

// The names of the check boxes, and of the screens in the order list.
const dotNames = page => page.$$eval('#dotScreens label', all => all.map(e => e.textContent));
const screenNames = page => page.$$eval('#screenOrder li:not([hidden]):not([data-page="7"])',
  all => all.map(row => row.firstElementChild.textContent.trim()));

(async () => {
  const browser = await chromium.launch();
  const page = await browser.newPage({viewport: {width: 390, height: 844}});
  page.on('pageerror', e => { throw e; });
  page.setDefaultTimeout(4000);
  await page.route('**/*', answer);
  await page.goto('http://mock.test/');
  await page.waitForFunction(() => window.configReady);
  await page.locator('nav [data-t="screenSettings"]').click();

  // 1, 2. Every screen has the dots, and a check box of its own.
  assert.equal(await page.isVisible('#orderAlert'), true, 'the alert is in the order list');
  assert.deepEqual(await dotNames(page), await screenNames(page), 'one check box for each screen');
  assert.equal(await page.locator('#dotScreens input:not(:checked)').count(), 0, 'all have the dots');
  assert.equal(await save(page), 0, 'nothing is hidden by a save');

  // 3. Hide the dots on two screens, then show them on one again.
  await page.setChecked('#dots0', false);
  await page.setChecked('#dots1', false);
  assert.equal(await save(page), CLOCK | WEATHER);
  assert.equal(await page.isChecked('#dots0'), false, 'shown again after the save');
  await page.setChecked('#dots0', true);
  assert.equal(await save(page), WEATHER);

  // 4. The choice for the alert map stays, also without its check box.
  config.clock.miniDotsHidden = MAP;
  await page.reload();
  await page.waitForFunction(() => window.configReady);
  await page.locator('nav [data-t="screenSettings"]').click();
  assert.equal(await page.isVisible('#dots14'), false, 'this panel has no alert map');
  await page.setChecked('#dots0', false);
  assert.equal(await save(page), MAP | CLOCK);

  // 5. Another language: other names, the same choice.
  for (const [lang, name] of [['ru', 'Часы'], ['en', 'Clock'], ['uk', 'Годинник']]) {
    await page.evaluate(to => applyLang(to), lang);
    assert.equal((await dotNames(page))[0], name);
    assert.deepEqual(await dotNames(page), await screenNames(page), lang + ': the same names');
    assert.equal(await page.isChecked('#dots0'), false, lang + ': the choice stays');
  }
  await browser.close();
  console.log('PASS: status dots of each screen');
})().catch(e => { console.error(e); process.exit(1); });
