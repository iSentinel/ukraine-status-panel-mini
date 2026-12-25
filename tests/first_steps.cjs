// Offline Chromium check of the card "First steps" on the Status tab.
//
// The card is shown on a new panel. The test checks that:
//   1. it advises to set a password while the page has none, in all three
//      page languages, and its button leads to the password field;
//   2. the advice is gone when a password is set, the other steps stay;
//   3. it is back after the password was removed;
//   4. a panel that is set up already does not show the card.
//
// Run:  WEBUI_HTML=src/webui.html node tests/first_steps.cjs
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {chromium} = require('playwright-core');
const html = fs.readFileSync(process.env.WEBUI_HTML || 'src/webui.html', 'utf8');

const ADVICE = {en: 'set a password', uk: 'задайте пароль', ru: 'задайте пароль'};

// Opens the page of a new panel. `passSet`: it has a page password.
// `clock` adds saved settings of the clock part.
async function openPanel(browser, {lang = 'en', passSet = false, clock = {}} = {}) {
  const page = await browser.newPage();
  const errors = [];
  page.on('pageerror', e => errors.push(e.message));
  page.on('dialog', dialog => dialog.accept());
  await page.route('**/*', route => {
    const path = new URL(route.request().url()).pathname;
    if (path === '/') return route.fulfill({contentType: 'text/html; charset=utf-8', body: html});
    if (path === '/api/config') {
      if (route.request().method() === 'POST') return route.fulfill({json: {ok: true, reboot: false}});
      return route.fulfill({json: {mode: 'mini', brightness: 60, chip: 'esp8266', rotation: 0,
        auth: {user: 'admin', passSet}, clock: {lang, miniScreens: 11, ...clock}}});
    }
    if (path === '/api/status') {
      return route.fulfill({json: {fw: 'USP Mini', mode: 'sta', connected: true, version: '0.6.0'}});
    }
    return route.abort();
  });
  page.setDefaultTimeout(4000);
  await page.goto('http://mock.test/');
  await page.waitForFunction(() => window.configReady);
  return {page, errors};
}

async function main() {
  const browser = await chromium.launch();
  try {
    // 1. No password yet.
    for (const [lang, text] of Object.entries(ADVICE)) {
      const {page, errors} = await openPanel(browser, {lang});
      const advice = page.locator('#firstStepsPass');
      assert((await advice.innerText()).includes(text), 'no advice in ' + lang);
      await advice.locator('button').click();
      assert(await page.isVisible('#authPass'), 'the password field is not open');
      assert.equal(await page.evaluate(() => document.activeElement.id), 'authPass');
      assert.deepEqual(errors, []);
      await page.close();
    }

    // 2 and 3. A password is set, then removed.
    let {page, errors} = await openPanel(browser, {passSet: true});
    assert(await page.isVisible('#firstSteps'));
    assert(!await page.isVisible('#firstStepsPass'), 'advice though a password is set');
    await page.click('nav button[data-t=update]');
    await page.click('#authRemoveBtn');
    await page.waitForFunction(() => !document.getElementById('firstStepsPass').hidden);
    assert.deepEqual(errors, []);
    await page.close();

    // 4. A panel with a power group is not new.
    ({page, errors} = await openPanel(browser, {clock: {miniPower: {operator: 'kyiv-dtek', group: '3.1'}}}));
    assert(!await page.isVisible('#firstSteps'), 'first steps on a panel that is set up');
    assert.deepEqual(errors, []);
  } finally {
    await browser.close();
  }
  console.log('first steps: ok');
}

main().catch(error => { console.error(error); process.exit(1); });
