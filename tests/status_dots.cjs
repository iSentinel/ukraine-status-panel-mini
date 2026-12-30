// Offline Chromium test of the card "Status dots" (Screens tab): each dot
// can be taken away from every screen of the panel.
//
// The panel is made up by this test. It checks that:
//   1. a panel that never had the setting shows every dot, and saving the
//      page keeps it so;
//   2. a dot without its tick is saved, the choice is shown again after the
//      save, and a new tick puts the dot back;
//   3. all dots can be taken away;
//   4. a page without the Shelly dot keeps the choice made for it.
//
// Run:  WEBUI_HTML=src/webui.html node tests/status_dots.cjs
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {chromium} = require('playwright-core');
const html = fs.readFileSync(process.env.WEBUI_HTML || 'src/webui.html', 'utf8');

const WIFI = 1, SCHEDULE = 8, SHELLY = 16;   // bits of the dots

// Settings and status of the made-up panel.
const config = {mode: 'mini', brightness: 60, chip: 'esp8266', clock: {
  lang: 'uk', tz: 'Europe/Kyiv', tzPosix: 'EET-2EEST,M3.5.0/3,M10.5.0/4', weatherCity: 0,
  lat: 50.45, lon: 30.52, miniScreens: 3, miniAlerts: true, miniAlertRegion: 31}};
const status = {fw: 'USP Mini', mode: 'sta', connected: true, version: '0.7.0'};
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

// Open the Screens tab.
async function open(page) {
  await page.goto('http://mock.test/');
  await page.waitForFunction(() => window.configReady);
  await page.locator('nav [data-t="screenSettings"]').click();
}

// Press Save and return the dots taken away, as the page sent them.
async function save(page) {
  const before = writes.length;
  await page.click('#saveSettings');
  await page.waitForFunction(() => !document.getElementById('saveSettings').disabled);
  assert.equal(writes.length, before + 1, 'one save was sent');
  return writes.at(-1).clock.miniDotsOff;
}

(async () => {
  const browser = await chromium.launch();
  const page = await browser.newPage({viewport: {width: 390, height: 844}});
  page.on('pageerror', e => { throw e; });
  page.setDefaultTimeout(4000);
  await page.route('**/*', answer);
  await open(page);
  const boxes = page.locator('#statusDots input');
  const hasShelly = await page.locator('#dot16').count() === 1;

  // 1. Every dot is shown.
  assert.equal(await boxes.count(), hasShelly ? 5 : 4, 'a check box for each dot');
  assert.equal(await page.locator('#statusDots input:not(:checked)').count(), 0, 'all dots are shown');
  assert.equal(await save(page), 0, 'a save takes no dot away');

  // 2. Take two dots away, then put one back.
  await page.setChecked('#dot1', false);
  await page.setChecked('#dot8', false);
  assert.equal(await save(page), WIFI | SCHEDULE);
  assert.equal(await page.isChecked('#dot8'), false, 'shown again after the save');
  await page.setChecked('#dot1', true);
  assert.equal(await save(page), SCHEDULE);

  // 3. No dots at all.
  for (const box of await boxes.all()) await box.setChecked(false);
  assert.equal(await save(page), hasShelly ? 31 : 15);

  // 4. The choice for the Shelly dot stays, with or without its check box.
  config.clock.miniDotsOff = SHELLY;
  await open(page);
  await page.setChecked('#dot1', false);
  assert.equal(await save(page), SHELLY | WIFI);
  await browser.close();
  console.log('PASS: status dots' + (hasShelly ? '' : ' (no Shelly on this page)'));
})().catch(e => { console.error(e); process.exit(1); });
