// Offline Chromium test of the editor of own screens on the Screens tab
// ("clock.miniOwn"): the saved ones are shown, built, moved and saved, and
// what the panel would refuse is not sent.
// Needs: USP_MINI_OWN_SCREENS
//   WEBUI_HTML=src/webui.html node tests/own_screens.cjs
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {chromium} = require('playwright-core');
const html = fs.readFileSync(process.env.WEBUI_HTML, 'utf8');
// A page cut without USP_MINI_WIDGETS never offers values of a home server.
const HOME_VALUES = html.includes('ownHomeShown(s.miniWidgets');

// Open the Screens tab of a panel with these own screens (undefined: a
// firmware without them). `writes` collects what the page saves.
async function openPage(browser, miniOwn, writes, miniWidgets = true, miniScreens = 3) {
  const page = await browser.newPage({viewport: {width: 360, height: 880}});
  const state = {mode: 'mini', brightness: 60, chip: 'esp8266', rotation: 0, apPassSet: true,
    clock: {lang: 'en', miniScreens, miniOwn}};
  page.on('pageerror', e => { throw e; });
  await page.route('**/*', async route => {
    const req = route.request(), url = new URL(req.url());
    if (url.pathname === '/') return route.fulfill({contentType: 'text/html; charset=utf-8', body: html});
    if (url.pathname === '/api/config') {
      if (req.method() === 'GET') return route.fulfill({json: state});
      writes.push(req.postDataJSON().clock);
      Object.assign(state.clock, writes[writes.length - 1]);
      return route.fulfill({json: {ok: true, reboot: false}});
    }
    if (url.pathname === '/api/status')
      return route.fulfill({json: {fw: 'USP Mini', mode: 'sta', connected: true, version: '0.6.2', miniWidgets}});
    return route.abort();
  });
  page.setDefaultTimeout(4000);
  await page.goto('http://mock.test/');
  await page.waitForFunction(() => window.configReady);
  await page.waitForFunction(() => window.lastStatusAt);
  await page.locator('nav [data-t="screenSettings"]').click();
  return page;
}
async function save(page) {
  await page.locator('#saveSettings').click();
  await page.waitForFunction(() => !document.getElementById('saveSettings').disabled);
}
const row = (page, i) => page.locator('.ownRow').nth(i);
const choose = (page, i, list, value) => row(page, i).locator('select').nth(list).selectOption(value);
const problem = page => page.locator('#ownWhy').textContent();
const SAVED = [{on: true, at: 1, layout: 'Home|c30|w21Outside|n1420270101New Year'}, {on: false, at: 17, layout: ''}];

// The saved screens come back unchanged, each at its place in the list.
async function unchanged(browser) {
  const writes = [], page = await openPage(browser, SAVED, writes);
  assert.deepEqual((await page.evaluate(() => screenOrder())).slice(0, 3), [0, 16, 11]);
  assert.equal(await page.locator('#scrOwn1').isChecked(), true);
  assert.equal(await page.locator('.ownRow').count(), 3);
  assert.equal(await row(page, 2).locator('input[type=date]').inputValue(), '2027-01-01');
  await save(page);
  assert.deepEqual(writes[0].miniOwn, SAVED);
  assert.equal(writes[0].miniScreenOrder.length, 16, 'older firmware refuses a longer list');
  // Moved up: the first of all screens.
  await page.locator('#screenOrder [data-page="16"] .moveUp').click();
  await save(page);
  assert.equal(writes[1].miniOwn[0].at, 0);
  await page.close();
}

// Build the second screen from nothing.
async function build(browser) {
  const writes = [], page = await openPage(browser, SAVED, writes);
  await page.locator('#ownPick').selectOption('1');
  assert.equal(await page.locator('.ownRow').count(), 0);
  await page.locator('#ownTitle').fill('Ser|ver');
  await page.locator('#ownAdd').click();
  assert.match(await problem(page), /text row is empty/);
  const kind = HOME_VALUES ? '2' : 'w';
  await choose(page, 0, 0, kind);
  await choose(page, 0, 1, '3');
  await choose(page, 0, 2, '3');
  await row(page, 0).locator('input').fill('Load|');
  await page.locator('#ownAdd').click();
  await row(page, 1).locator('input').fill('Garage');
  await row(page, 1).locator('button').first().click();   // up
  assert.equal(await problem(page), '');
  await page.locator('#scrOwn2').check();
  await save(page);
  assert.deepEqual(writes[0].miniOwn[1], {on: true, at: 17, layout: `Server|t20Garage|${kind}33Load`});
  assert.deepEqual(writes[0].miniOwn[0], SAVED[0], 'the other screen stays');
  await row(page, 0).locator('button').last().click();    // remove
  await row(page, 0).locator('button').last().click();
  await save(page);
  assert.equal(writes[1].miniOwn[1].layout, '');
  await page.close();
}

// A screen the panel would refuse is not sent, and the page says why.
async function refused(browser) {
  const writes = [], page = await openPage(browser, [{on: true, at: 16, layout: '|c30|c30'}, SAVED[1]], writes);
  assert.equal(await problem(page), '');
  await page.locator('#ownAdd').click();
  await choose(page, 2, 0, 'n');
  assert.match(await problem(page), /Choose the date/);
  await row(page, 2).locator('input[type=date]').fill('2027-03-08');
  assert.match(await problem(page), /too high/);
  await page.locator('#saveSettings').click();
  await page.waitForFunction(() => /too high/.test(document.getElementById('toast').textContent));
  assert.equal(writes.length, 0);
  await choose(page, 1, 1, '1');
  assert.equal(await problem(page), '');
  await row(page, 2).locator('input[type=text]').fill('я'.repeat(25));
  assert.match(await problem(page), /Too much text/);
  // Six rows are the most.
  for (let i = 3; i < 6; ++i) await page.locator('#ownAdd').click();
  assert.equal(await page.locator('#ownAdd').isVisible(), false);
  await page.close();
}

// The rows about the panel itself. The age of the Shelly data is offered only
// where the page has the settings of the Shelly; a saved one always stays.
async function panelRows(browser) {
  const saved = [{on: true, at: 1, layout: 'Panel|r20|A20Alerts'}, SAVED[1]];
  const writes = [], page = await openPage(browser, saved, writes);
  const offered = i => row(page, i).locator('.ownWhat option').evaluateAll(all => all.map(o => o.value));
  const shelly = await page.locator('#miniShellyHost').count() > 0;
  for (const kind of ['r', 'A', 'W']) assert((await offered(0)).includes(kind), kind);
  assert.equal((await offered(0)).includes('S'), shelly);
  await save(page);
  assert.deepEqual(writes[0].miniOwn, saved);
  await choose(page, 1, 0, 'W');
  assert.equal(await problem(page), '');
  await save(page);
  assert.equal(writes[1].miniOwn[0].layout, 'Panel|r20|W20Alerts');
  await page.evaluate(() => { ownNow().rows[1].kind = 'S'; ownShow(); });
  assert((await offered(1)).includes('S'));
  await page.close();
}

// Only an own screen is on: a save of something else, or of the rates, must
// not switch on the clock. With no screen left the panel itself keeps it.
async function onlyOwn(browser) {
  for (const i of [0, 1]) {
    const own = [0, 1].map(n => ({on: n === i, at: n, layout: 'Home|c30'}));
    const writes = [], page = await openPage(browser, own, writes, true, 0);
    await page.evaluate(() => sv('brightness', 41));
    await save(page);
    assert.equal(writes[0].miniScreens, 0);
    assert.deepEqual(writes[0].miniOwn, own);
    if (await page.locator('#saveRates').count()) {
      await page.evaluate(() => saveRatesOnly());
      await page.waitForFunction(() => !document.getElementById('saveRates').disabled);
      assert.equal(writes.pop().miniScreens, 0);
    }
    if (await page.locator('#saveFuel').count()) {
      await page.evaluate(() => saveRatesOnly(true));
      await page.waitForFunction(() => !document.getElementById('saveFuel').disabled);
      assert.equal(writes.pop().miniScreens, 0);
    }
    await page.locator('#scrOwn' + (i + 1)).uncheck();
    await save(page);
    const last = writes[writes.length - 1];
    assert.equal(last.miniScreens, 0);
    assert.equal(last.miniOwn[i].on, false);
    await page.close();
  }
}

// The preview draws something for every kind of row.
async function preview(browser) {
  const page = await openPage(browser, [{on: false, at: 16, layout: ''}, SAVED[1]], []);
  const ink = () => page.evaluate(() => {
    const data = document.getElementById('ownPreview').getContext('2d').getImageData(0, 30, 240, 165).data;
    let bright = 0;
    for (let i = 0; i < data.length; i += 4) bright += data[i] + data[i + 1] + data[i + 2] > 300;
    return bright;
  });
  assert.equal(await ink(), 0);
  await page.locator('#ownAdd').click();
  for (const kind of ['c', 'd', 'w', 'r', 'A', 'W', ...(HOME_VALUES ? ['1', '4'] : [])]) {
    await choose(page, 0, 0, kind);
    assert(await ink() > 50, `nothing drawn for ${kind}`);
  }
  await page.close();
}

(async () => {
  const browser = await chromium.launch();
  try {
    await unchanged(browser);
    await build(browser);
    await refused(browser);
    await panelRows(browser);
    await onlyOwn(browser);
    await preview(browser);
    // A panel without the home server screen does not offer its values.
    const plain = await openPage(browser, SAVED, [], false);
    assert.equal(await row(plain, 0).locator('.ownWhat option[value="1"]').count(), 0);
    await plain.close();
    // A firmware without own screens: no card, no rows, nothing sent.
    const writes = [], page = await openPage(browser, undefined, writes);
    assert.equal(await page.locator('#ownCard').isVisible(), false);
    assert.equal(await page.locator('#screenOrder li').count(), 16);
    await save(page);
    assert.equal('miniOwn' in writes[0], false);
  } finally {
    await browser.close();
  }
  console.log('PASS: own screens are shown, built, checked and saved');
})().catch(e => { console.error(e); process.exit(1); });
