// Offline Chromium test of the web page with different cities for the
// weather, the alerts, the power schedule and the time zone.
//
// The panel is used in Ukraine and abroad, and its places do not have to
// be the same city: the weather can be for Lviv while the alerts are for
// Kharkiv, and the second weather place can be in another country. This
// test checks that:
//   1. every Ukrainian region (as GeoNames names it in Ukrainian) gives its
//      own alert region; Kyiv city and Kyiv region, Chernivtsi and
//      Chernihiv are never mixed up; Crimea and Sevastopol share one;
//   2. a main place in Ukraine sets its alert region, power operator and
//      time zone, and a second weather place in another city changes none
//      of them; one save sends all of them;
//   3. a main place abroad sets only its time zone: the alert region of
//      home (Kharkiv) and the alerts stay until the "abroad" button is
//      pressed; a place in Ukraine later brings the alerts back;
//   4. with "Also set the time zone" off, a place on the other side of the
//      world keeps the panel's time zone.
//
// Run:  WEBUI_HTML=src/webui.html node tests/place_sets.cjs
// Needs: USP_MINI_POWER
// (The power operator is part of every check. The place search on a page
// without the Power tab is checked by tests/place_search.cjs.)
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {chromium} = require('playwright-core');
const html = fs.readFileSync(process.env.WEBUI_HTML || 'src/webui.html', 'utf8');

// Places as Open-Meteo sends them (only the fields the page reads), by
// the name typed into the search.
const PLACES = {
  'Львів': {id: 702550, name: 'Львів', latitude: 49.83826, longitude: 24.02324,
    country_code: 'UA', admin1: 'Львівська область', timezone: 'Europe/Kyiv'},
  'Одеса': {id: 698740, name: 'Одеса', latitude: 46.47747, longitude: 30.73262,
    country_code: 'UA', admin1: 'Одеська область', timezone: 'Europe/Kyiv'},
  'Харків': {id: 706483, name: 'Харків', latitude: 49.98081, longitude: 36.25272,
    country_code: 'UA', admin1: 'Харківська область', timezone: 'Europe/Kyiv'},
  'Київ': {id: 703448, name: 'Київ', latitude: 50.45466, longitude: 30.5238,
    country_code: 'UA', admin1: 'Місто Київ', timezone: 'Europe/Kyiv'},
  'Warszawa': {id: 756135, name: 'Warszawa', latitude: 52.22977, longitude: 21.01178,
    country_code: 'PL', admin1: 'Województwo mazowieckie', timezone: 'Europe/Warsaw'},
  'New York': {id: 5128581, name: 'New York', latitude: 40.71427, longitude: -74.00597,
    country_code: 'US', admin1: 'New York', timezone: 'America/New_York'},
  'Tokyo': {id: 1850147, name: 'Tokyo', latitude: 35.6895, longitude: 139.69171,
    country_code: 'JP', admin1: 'Tokyo', timezone: 'Asia/Tokyo'},
};
// Power operators of the made-up catalogue: one for each Ukrainian place above.
const OPERATORS = [
  {id: 'lvivoblenergo', name_uk: 'Львівобленерго'},
  {id: 'dtek-oem', name_uk: 'ДТЕК Одеські електромережі'},
  {id: 'kharkivoblenergo', name_uk: 'Харківобленерго'},
  {id: 'dtek-kem', name_uk: 'ДТЕК Київські електромережі'},
];
// 1. Region names as GeoNames gives them in Ukrainian, and the number of
//    the alert region the page must pick for each.
const REGIONS = [
  ['Місто Київ', '31'], ['Київська область', '14'], ['Вінницька область', '4'],
  ['Волинська область', '8'], ['Дніпропетровська область', '9'], ['Донецька область', '28'],
  ['Житомирська область', '10'], ['Закарпатська область', '11'], ['Запорізька область', '12'],
  ['Івано-Франківська область', '13'], ['Кіровоградська область', '15'],
  ['Луганська область', '16'], ['Львівська область', '27'], ['Миколаївська область', '17'],
  ['Одеська область', '18'], ['Полтавська область', '19'], ['Рівненська область', '5'],
  ['Сумська область', '20'], ['Тернопільська область', '21'], ['Харківська область', '22'],
  ['Херсонська область', '23'], ['Хмельницька область', '3'], ['Черкаська область', '24'],
  ['Чернівецька область', '26'], ['Чернігівська область', '25'],
  ['Автономна Республіка Крим', '9999'], ['Місто Севастополь', '9999'],
];
// Settings of a panel at home in Kyiv, with the alerts on.
const KYIV_PANEL = {lang: 'uk', tz: 'Europe/Kyiv', tzPosix: 'EET-2EEST,M3.5.0/3,M10.5.0/4',
  weatherCity: 0, miniScreens: 11, miniAlerts: true, miniAlertRegion: 31};

// Answer one request of the page: the made-up Open-Meteo, power catalogue
// and panel. `state` is what the panel keeps, `writes` what was saved.
function answer(route, state, writes) {
  const req = route.request(), url = new URL(req.url());
  if (url.hostname === 'geocoding-api.open-meteo.com') {
    const id = Number(url.searchParams.get('id'));
    const place = url.pathname.endsWith('/get') ?
      Object.values(PLACES).find(p => p.id === id) : PLACES[url.searchParams.get('name')];
    return route.fulfill({json: url.pathname.endsWith('/get') ? place : {results: place ? [place] : []}});
  }
  if (url.hostname === 'svitlopulse.andrewboyko.name') return route.fulfill({json: {operators: OPERATORS}});
  if (url.pathname === '/') return route.fulfill({contentType: 'text/html; charset=utf-8', body: html});
  if (url.pathname === '/api/config' && req.method() === 'GET') return route.fulfill({json: state});
  if (url.pathname === '/api/config') {
    const patch = req.postDataJSON();
    writes.push(patch);
    Object.assign(state.clock, patch.clock);   // read back after the save
    return route.fulfill({json: {ok: true, reboot: false}});
  }
  if (url.pathname === '/api/status') return route.fulfill({json: {fw: 'USP Mini', mode: 'sta',
    connected: true, version: '0.6.1'}});
  return route.abort();
}

// Open the page of a panel with the clock settings `clock`.
async function openPage(browser, clock) {
  const page = await browser.newPage({viewport: {width: 900, height: 880}});
  const writes = [];
  const state = {mode: 'mini', brightness: 60, chip: 'esp8266', rotation: 0, apPassSet: true,
    clock: {...clock}};   // a copy: saves change it
  page.on('pageerror', e => { throw e; });
  await page.route('**/*', route => answer(route, state, writes));
  page.setDefaultTimeout(4000);
  await page.goto('http://mock.test/');
  await page.waitForFunction(() => window.configReady);
  await page.locator('nav [data-t="weatherSettings"]').click();
  return {page, writes};
}

// Search `name` in the fields whose ids start with `p` ("mini" for the
// main place, "weather2" for the second one) and pick the first place.
async function pick(page, p, name) {
  await page.fill('#' + p + 'Query', name);
  await page.press('#' + p + 'Query', 'Enter');
  await page.waitForFunction(id => document.getElementById(id).options.length > 1, p + 'Matches');
  await page.selectOption('#' + p + 'Matches', '0');
}

// Press the button offered for the main place and wait until the note
// under it changes: the page then has set what the button offers.
async function pressPlaceButton(page) {
  const before = await page.textContent('#cityApplyStatus');
  await page.click('#cityRegion');
  await page.waitForFunction(text => document.getElementById('cityApplyStatus').textContent !== text, before);
}

// Press Save and return what the page sent to the panel. The page then
// reads the settings back, which forgets the button of the picked place.
async function save(t) {
  await t.page.click('#saveSettings');
  await t.page.waitForFunction(() => !document.getElementById('saveSettings').disabled);
  return t.writes[t.writes.length - 1].clock;
}

// 1. The alert region of every Ukrainian region name.
async function checkRegions(browser) {
  const t = await openPage(browser, KYIV_PANEL);
  for (const [admin1, region] of REGIONS)
    assert.equal(await t.page.evaluate(name => alertRegionFor(name), admin1), region, admin1);
  await t.page.close();
}

// 2. Weather in Lviv, second weather place in Odesa: the alerts, power
//    operator and time zone follow Lviv only.
async function checkLvivAndOdesa(browser) {
  const t = await openPage(browser, KYIV_PANEL);
  await pick(t.page, 'mini', 'Львів');
  await pressPlaceButton(t.page);
  await pick(t.page, 'weather2', 'Одеса');
  assert.equal(await t.page.inputValue('#miniPowerOperator'), 'lvivoblenergo');
  const sent = await save(t);
  assert.deepEqual(sent.weatherLocation, {id: 702550, label: 'Львів', lat: 49.83826, lon: 24.02324});
  assert.deepEqual(sent.weather2Location, {id: 698740, label: 'Одеса', lat: 46.47747, lon: 30.73262});
  assert.equal(sent.miniAlertRegion, 27);
  assert.equal(sent.miniAlerts, true);
  assert.equal(sent.tz, 'Europe/Kyiv');
  await t.page.close();
}

// 3. A panel from Kharkiv taken to Warsaw: the time zone moves at once,
//    the alerts of Kharkiv stay until the "abroad" button, and come back
//    with a place in Ukraine.
async function checkKharkivAbroad(browser) {
  const t = await openPage(browser, {...KYIV_PANEL, miniAlertRegion: 22});
  await pick(t.page, 'mini', 'Warszawa');
  const form = await t.page.evaluate(() => collect().clock);   // what Save would send now
  assert.deepEqual([form.tz, form.miniAlertRegion, form.miniAlerts], ['Europe/Warsaw', 22, true]);
  await pressPlaceButton(t.page);
  let sent = await save(t);
  assert.deepEqual([sent.miniAlertRegion, sent.miniAlerts, sent.miniOffAbroad], [22, false, 3]);
  await pick(t.page, 'mini', 'Харків');
  await pressPlaceButton(t.page);
  // Checked before the save: an operator without a group is saved as "off".
  assert.equal(await t.page.inputValue('#miniPowerOperator'), 'kharkivoblenergo');
  sent = await save(t);
  assert.deepEqual([sent.tz, sent.miniAlertRegion, sent.miniAlerts, sent.miniOffAbroad],
    ['Europe/Kyiv', 22, true, 0]);
  await t.page.close();
}

// 2 and 4. Places on other continents: New York with Kyiv as the second
// weather place, then Tokyo with "Also set the time zone" off.
async function checkFarPlaces(browser) {
  const t = await openPage(browser, KYIV_PANEL);
  await pick(t.page, 'mini', 'New York');
  await pick(t.page, 'weather2', 'Київ');
  let sent = await save(t);
  assert.deepEqual([sent.tz, sent.miniAlertRegion], ['America/New_York', 31]);
  assert.deepEqual(sent.weatherLocation, {id: 5128581, label: 'New York', lat: 40.71427, lon: -74.00597});
  assert.equal(sent.weather2Location.label, 'Київ');
  await t.page.setChecked('#cityAll', false);
  await pick(t.page, 'mini', 'Tokyo');
  sent = await save(t);
  assert.deepEqual([sent.tz, sent.weatherLocation.label], ['America/New_York', 'Tokyo']);
  await t.page.close();
}

(async () => {
  const browser = await chromium.launch();
  await checkRegions(browser);
  await checkLvivAndOdesa(browser);
  await checkKharkivAbroad(browser);
  await checkFarPlaces(browser);
  await browser.close();
  console.log('PASS: place sets: ' + REGIONS.length + ' regions, Lviv + Odesa, Kharkiv abroad, far places');
})().catch(e => { console.error(e); process.exit(1); });
