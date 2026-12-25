// Offline Chromium test of the owner's wishes on the Screens tab: own time
// of each screen, the pinned screen and the events ("clock.miniRotation").
// The real page runs in the browser with made-up answers of the panel.
// Needs: USP_MINI_SMART_ROTATION
//   WEBUI_HTML=src/webui.html node tests/screen_plan.cjs
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {chromium} = require('playwright-core');
const html = fs.readFileSync(process.env.WEBUI_HTML, 'utf8');
// A page without the outage schedule does not offer the events; it must
// send the stored ones back.
const EVENTS = html.includes('id="miniPowerOperator"');

// Open the Screens tab of a panel with the settings `clock`. `writes`
// collects what the page saves.
async function openPage(browser, clock, writes) {
  const page = await browser.newPage({viewport: {width: 360, height: 880}});
  const state = {mode: 'mini', brightness: 60, chip: 'esp8266', rotation: 0, apPassSet: true, clock};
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
    if (url.pathname === '/api/status')
      return route.fulfill({json: {fw: 'USP Mini', mode: 'sta', connected: true, version: '0.6.2'}});
    return route.abort();
  });
  page.setDefaultTimeout(4000);
  await page.goto('http://mock.test/');
  await page.waitForFunction(() => window.configReady);
  await page.locator('nav [data-t="screenSettings"]').click();
  return page;
}

// Press the main Save button, wait for the end and return the saved wishes.
async function save(page, writes) {
  await page.locator('#saveSettings').click();
  await page.waitForFunction(() => !document.getElementById('saveSettings').disabled);
  return writes[writes.length - 1].clock.miniRotation;
}
// The time field of the screen with this number.
const ownSec = (page, id) => page.locator(`#screenOrder [data-page="${id}"] .ownSec`);
const NONE = new Array(16).fill(0);

// A new panel: nothing is set, and a save says so.
async function newPanel(browser) {
  const writes = [], page = await openPage(browser, {lang: 'en', miniScreens: 3, miniRotateSec: 20}, writes);
  assert.equal(await ownSec(page, 0).inputValue(), '');
  assert.equal(await ownSec(page, 0).getAttribute('placeholder'), '20', 'the common time as a hint');
  assert.equal(await page.locator('#pinnedScreen').inputValue(), '-1');
  assert.deepEqual(await save(page, writes), {sec: NONE, pin: -1, events: 0});
  // Times out of range are pulled in; the pin and the events are saved.
  await ownSec(page, 1).fill('2');
  await ownSec(page, 0).fill('900');
  await page.locator('#pinnedScreen').selectOption('1');
  if (EVENTS) await page.locator('#eventMains').check();
  const sec = NONE.slice();
  sec[0] = 300;
  sec[1] = 5;
  assert.deepEqual(await save(page, writes), {sec, pin: 1, events: EVENTS ? 2 : 0});
  // The alert is never offered for pinning.
  assert.equal(await page.locator('#pinnedScreen option[value="7"]').count(), 0);
  await page.close();
}

// Saved wishes are shown, stay with their screens when the order changes,
// and a wish for a screen this panel hides is not lost.
async function savedWishes(browser) {
  const plan = {sec: [0, 45, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 90], pin: 13, events: 3};
  const writes = [], page = await openPage(browser, {lang: 'uk', miniScreens: 3, miniRotation: plan}, writes);
  assert.equal(await ownSec(page, 1).inputValue(), '45');
  assert(await page.locator('#scrDiagBox').isHidden());
  assert.equal(await page.locator('#pinnedScreen').inputValue(), '13');
  assert.equal(await page.locator('#rotationEvents').isVisible(), EVENTS);
  assert(await page.locator('#eventOutage').isChecked() && await page.locator('#eventMains').isChecked());
  await page.locator('#screenOrder [data-page="1"] .moveUp').click();
  assert.deepEqual(await save(page, writes), {...plan, sec: [...plan.sec, 0, 0]});
  // Nothing sticks out of a phone's screen.
  assert(await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth));
  await page.close();
}

(async () => {
  const browser = await chromium.launch();
  try {
    await newPanel(browser);
    await savedWishes(browser);
  } finally {
    await browser.close();
  }
  console.log('PASS: own time of a screen, pinned screen and events are shown and saved');
})().catch(e => { console.error(e); process.exit(1); });
