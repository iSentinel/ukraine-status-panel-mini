// Offline Chromium check of the menu and of the overview, the cards at the
// top of the Status tab (issue 542).
//
// Run: WEBUI_HTML=src/webui.html node tests/overview.cjs
// (tools/run_web_tests.py --each-build runs it on every page).
//
// 1. The cards say what the status reply says, in every language. An alert
//    state that can not be confirmed is never shown as "no alert".
// 2. A card names the region of the reply, not the one being typed.
// 3. A card opens its settings, and keeps the keyboard focus on a new reply.
// 4. Every tab has its picture, fits a phone and a computer, and has the
//    save button in sight.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {chromium} = require('playwright-core');
const html = fs.readFileSync(process.env.WEBUI_HTML, 'utf8');
const hasPower = html.includes('id="navPower"');

const CONFIG = {mode: 'mini', brightness: 60, chip: 'esp8266', rotation: 0, apPassSet: true,
  mqtt: {}, aida64: {enabled: false, host: '', port: 8080},
  clock: {lang: 'en', miniRotateSec: 15, miniAlertRegion: 31, miniSvitlobot: {mode: 0}}};
const STATUS = {fw: 'USP Mini', mode: 'sta', connected: true, synced: true, version: '0.7.0',
  ssid: '<b>Home</b>', rssi: -58, heap: 30000, uptime: 600, miniAlert: 'clear', miniAlertError: '',
  miniAlertRegion: 'Kyiv city', miniAlertRegionId: 31, miniAlertsToday: 2, miniAlertsTodaySec: 5640,
  miniWeatherCity: 'Kyiv', miniWeatherSeen: true, miniWeatherFresh: true,
  ...(hasPower ? {miniPowerEnabled: true, miniPowerState: 1, miniPowerError: '', miniSvitlobot: 'off'} : {})};
const ALERT = {miniAlert: 'active', miniAlertObservedSec: 860, miniAlertType: 'drone'};

// A page whose panel answers with STATUS and the changes in `t.now`;
// t.now = null: the panel does not answer.
async function openPage(browser, width = 1280, config = CONFIG) {
  const t = {now: {}, errors: []};
  t.page = await browser.newPage({viewport: {width, height: 800}});
  t.page.on('pageerror', e => t.errors.push(e.message));
  await t.page.route('**/*', route => {
    const path = new URL(route.request().url()).pathname;
    if (path === '/') return route.fulfill({contentType: 'text/html; charset=utf-8', body: html});
    if (path === '/api/config') return route.fulfill({json: config});
    if (path === '/api/status' && t.now) return route.fulfill({json: {...STATUS, ...t.now}});
    return route.abort();
  });
  t.page.setDefaultTimeout(5000);
  await t.page.goto('http://mock.test/');
  await t.page.waitForFunction(() => window.configReady && lastStatusAt);
  return t;
}

// The cards after one more status reply: {tab: [look, name, main, note]}.
async function cards(t, now) {
  t.now = now;
  await t.page.evaluate(() => loadStatus());
  return t.page.evaluate(() => Object.fromEntries([...document.querySelectorAll('.tile')].map(e =>
    [e.dataset.open, [e.className.replace('tile', '').trim(), ...[...e.children].map(c => c.textContent)]])));
}

async function checkAlertCard(browser) {
  const t = await openPage(browser);
  const alert = async now => (await cards(t, now)).alertSettings;
  assert.deepEqual(await alert({}), ['', 'Alerts · Kyiv city', 'No alert', 'today: 2, in total 1:34']);
  assert.deepEqual(await alert(ALERT),
    ['on', 'Alerts · Kyiv city', 'Alert', 'for 0:14 · drone · today: 2, in total 1:34']);
  const near = {miniNearestKind: 4, miniNearestKm: 23, miniNearestSide: 1, miniNearestApproaching: true};
  assert.match((await alert({...ALERT, ...near}))[3], /ballistic missile ~23 km, north-east, approaching/);
  assert.deepEqual((await alert({...ALERT, miniAlert: 'stale-active'})).slice(0, 3),
    ['old', 'Alerts · Kyiv city', 'Alert, old data']);
  assert.deepEqual((await alert({miniAlert: 'unknown'})).slice(0, 3), ['old', 'Alerts · Kyiv city', 'Not known']);

  await alert({});
  const lost = await cards(t, null);
  assert.deepEqual(lost.alertSettings, ['old', 'Alerts · Kyiv city', 'Not known', 'last known: No alert']);
  for (const [tab, card] of Object.entries(lost)) assert.equal(card[0], 'old', tab + ' without the panel');
  assert.equal(await t.page.isVisible('#healthBox'), false, 'no "Everything works" without the panel');
  assert.equal(await t.page.isVisible('#statusNotice'), true);
  assert.equal((await alert({}))[2], 'No alert', 'the panel is back');
  assert.equal(await t.page.isVisible('#healthBox'), true);

  assert.deepEqual(await cards(t, {mode: 'ap'}), {}, 'no cards in setup mode');
  assert.deepEqual(t.errors, []);
  await t.page.close();

  const off = await openPage(browser, 1280, {...CONFIG, clock: {...CONFIG.clock, miniAlerts: false}});
  assert.equal((await cards(off, {})).alertSettings[2], 'Switched off');
  await off.page.close();
}

async function checkPowerCard(browser) {
  const t = await openPage(browser);
  const power = async now => (await cards(t, now)).powerSettings;
  if (!hasPower) {
    assert.equal(await power({}), undefined);
    return t.page.close();
  }
  assert.deepEqual(await power({}), ['', 'Power', 'Schedule received', '']);
  assert.deepEqual((await power({miniPowerState: 2})).slice(0, 3), ['old', 'Power', 'The schedule is old']);
  assert.deepEqual((await power({miniPowerState: 0})).slice(0, 3), ['old', 'Power', 'No schedule']);
  assert.equal((await power({miniPowerEmergency: true}))[2], 'Emergency outages');
  assert.equal((await power({miniPowerState: 0, miniPowerWaiting: true}))[2], 'Not published yet');
  // The main source fails, but the backup source says why there is no plan.
  const problems = more => t.page.evaluate(s => healthProblems(s).filter(p => /^Power/.test(p)).length,
    {synced: true, miniPowerEnabled: true, miniPowerError: 'HTTP 404', ...more});
  assert.equal(await problems({}), 1);
  assert.equal(await problems({miniPowerWaiting: true}), 0);
  const mains = {miniSvitlobot: 'power off', miniMainsMinutes: 47, miniMainsExact: false};
  assert.deepEqual(await power(mains), ['', 'Power', 'No power', 'for >0:47 · Schedule received']);
  // without an answer neither state of the mains is shown as the one of now
  for (const [state, words] of [['power on', 'Power is on'], ['power off', 'No power']]) {
    const now = {...mains, miniSvitlobot: state};
    await power(now);
    assert.deepEqual(await power(null),
      ['old', 'Power', 'Not known', `last known: ${words} for >0:47 · Schedule received`]);
    assert.equal((await power(now))[2], words, 'the panel is back');
  }
  await power({});
  assert.deepEqual(await power(null), ['old', 'Power', 'Not known', 'last known: Schedule received']);
  assert.equal(await power({miniPowerEnabled: false}), undefined);
  assert.deepEqual(t.errors, []);
  await t.page.close();
}

// The region is changed in the settings but not saved: the card keeps the
// region its data is about. Texts from the panel never become HTML.
async function checkWhatACardNames(browser) {
  const t = await openPage(browser);
  await t.page.evaluate(() => sv('miniAlertRegion', 20));
  assert.equal((await cards(t, {})).alertSettings[1], 'Alerts · Kyiv city');
  const region = {miniAlertRegion: 'regional', miniAlertRegionId: 20, miniAlertDistrict: '<i>x</i>'};
  assert.equal((await cards(t, region)).alertSettings[1], 'Alerts · Sumy region, <i>x</i>');
  assert.equal((await cards(t, {miniWeatherCity: '<img src=x>'})).weatherSettings[2], '<img src=x>');
  assert.equal(await t.page.textContent('#netLine'), 'Wi-Fi: <b>Home</b>, -58 dBm');
  assert.deepEqual((await cards(t, {miniWeatherFresh: false})).weatherSettings,
    ['old', 'Weather', 'Kyiv', 'the data is old']);

  await cards(t, {});
  await t.page.focus('.tile[data-open=weatherSettings]');
  // the same cards, an alert that starts, the next minute of it, no answer
  for (const now of [{uptime: 700}, ALERT, {...ALERT, miniAlertObservedSec: 920}, null, {}]) {
    await cards(t, now);
    assert.equal(await t.page.evaluate(() => document.activeElement.dataset.open), 'weatherSettings');
  }
  await t.page.keyboard.press('Enter');
  assert.equal(await t.page.isVisible('#weatherSettings'), true, 'a card opens its settings');
  assert.deepEqual(t.errors, []);
  await t.page.close();
}

// The words of the cards follow the language of the page at once.
async function checkLanguages(browser) {
  const t = await openPage(browser);
  await cards(t, ALERT);
  for (const [lang, name, main] of [['uk', 'Тривоги · м. Київ', 'Тривога'], ['ru', 'Тревоги · г. Киев', 'Тревога'],
    ['en', 'Alerts · Kyiv city', 'Alert']]) {
    await t.page.evaluate(l => applyLang(l), lang);
    assert.deepEqual(await t.page.locator('.tile').first().locator('.name,b').allTextContents(), [name, main]);
  }
  await t.page.close();
}

// Every tab at one width: its picture, no sideways scrolling, the save button.
async function checkTabs(browser, width) {
  const t = await openPage(browser, width);
  await cards(t, ALERT);
  for (const lang of ['uk', 'ru', 'en']) {
    await t.page.evaluate(l => applyLang(l), lang);
    const tabs = await t.page.$$eval('nav button:not([hidden])', all => all.map(b => b.dataset.t));
    assert.equal(tabs[tabs.length - 1], 'update');
    for (const tab of tabs) {
      const where = `${tab}, ${lang}, ${width} px`;
      await t.page.click(`nav [data-t=${tab}]`);
      const seen = await t.page.evaluate(name => {
        const inside = r => r.left >= 0 && r.right <= innerWidth + 1 && r.top >= 0 && r.bottom <= innerHeight + 1;
        const button = document.querySelector(`nav [data-t=${name}]`);
        return {path: (button.querySelector('path') || {getAttribute: () => ''}).getAttribute('d'),
          tab: inside(button.getBoundingClientRect()), sideways: document.documentElement.scrollWidth - innerWidth,
          save: inside(document.getElementById('saveSettings').getBoundingClientRect()),
          bar: getComputedStyle(document.getElementById('saveBar')).display};
      }, tab);
      assert.match(seen.path, /^M/, 'picture: ' + where);
      assert.ok(seen.tab, 'the chosen tab is in sight: ' + where);
      assert.ok(seen.sideways <= 0, 'fits the width: ' + where);
      if (tab === 'ratesSettings') assert.equal(seen.bar, 'none', 'this tab has a button of its own');
      else assert.ok(seen.save, 'the save button is in sight: ' + where);
    }
  }
  assert.deepEqual(t.errors, []);
  await t.page.close();
}

(async () => {
  const browser = await chromium.launch();
  try {
    await checkAlertCard(browser);
    await checkPowerCard(browser);
    await checkWhatACardNames(browser);
    await checkLanguages(browser);
    await Promise.all([320, 390, 899, 900, 1280].map(width => checkTabs(browser, width)));
  } finally {
    await browser.close();
  }
  console.log('PASS: overview: cards, regions, languages, tabs at five widths');
})().catch(e => { console.error(e); process.exit(1); });
