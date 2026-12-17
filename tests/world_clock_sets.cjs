// Offline Chromium test of the world clock settings with many different
// sets of cities (Clock -> World clock), from tests/world_zones.json.
// Needs: USP_MINI_WORLD_CLOCK
//
// tests/world_clock.cjs checks each part of the settings once. This test
// checks the zones and sets of tests/world_zones.json, which
// tests/test_world_clock_sets.cpp then checks on the panel's side:
//   1. for every zone found with the city search, the page works out the
//      rule written in world_zones.json (the date is fixed at its
//      "fixedDate", because the page looks at the coming year);
//   2. every set of up to four clocks, picked from the zone list or with
//      the city search, in the page language of the set, is saved as the
//      list the panel expects: zone, rule and city name, in order;
//   3. after the page is opened again, the saved clocks are shown as they
//      were picked.
//
// Run:  WEBUI_HTML=src/webui.html node tests/world_clock_sets.cjs
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const {chromium} = require('playwright-core');
const html = fs.readFileSync(process.env.WEBUI_HTML || 'src/webui.html', 'utf8');
const fixture = JSON.parse(fs.readFileSync(path.join(__dirname, 'world_zones.json'), 'utf8'));
// Zones found with the search, by zone name.
const found = Object.fromEntries(fixture.zones.map(z => [z.zone, z]));

// The place Open-Meteo would send for a zone of world_zones.json.
function placeOf(zone, index) {
  return {id: 1000 + index, name: zone.name, latitude: 0, longitude: 0,
    country: 'Test', timezone: zone.zone};
}

// Open the page with the clock settings `clock`. Saved settings are
// collected in `writes` and kept, so a new page reads them back.
async function openPage(browser, clock, writes) {
  const page = await browser.newPage({viewport: {width: 900, height: 880}});
  await page.clock.setFixedTime(new Date(fixture.fixedDate));
  const state = {mode: 'mini', brightness: 60, chip: 'esp8266', rotation: 0, apPassSet: true, clock};
  page.on('pageerror', e => { throw e; });
  await page.route('**/*', route => {
    const req = route.request(), url = new URL(req.url());
    if (url.hostname === 'geocoding-api.open-meteo.com') {
      const index = fixture.zones.findIndex(z => z.name === url.searchParams.get('name'));
      return route.fulfill({json: index < 0 ? {} : {results: [placeOf(fixture.zones[index], index)]}});
    }
    if (url.pathname === '/') return route.fulfill({contentType: 'text/html; charset=utf-8', body: html});
    if (url.pathname === '/api/config' && req.method() === 'GET') return route.fulfill({json: state});
    if (url.pathname === '/api/config') {
      const patch = req.postDataJSON();
      writes.push(patch);
      Object.assign(state.clock, patch.clock);
      return route.fulfill({json: {ok: true, reboot: false}});
    }
    if (url.pathname === '/api/status') return route.fulfill({json: {fw: 'USP Mini', mode: 'sta',
      connected: true, version: '0.6.1', miniWorldClock: true}});
    return route.abort();
  });
  page.setDefaultTimeout(4000);
  await page.goto('http://mock.test/');
  await page.waitForFunction(() => window.configReady);
  await page.locator('nav [data-t="clockSettings"]').click();
  return page;
}

// Pick `zone` for world clock number `i`: from the zone list when the
// page has it there, else with the city search. Returns what the panel
// should get for this clock.
async function pickClock(page, i, zone) {
  const p = 'world' + i;
  if (!found[zone]) {
    await page.locator('#' + p + 'Tz').selectOption(zone);
    const rule = await page.evaluate(z => TZMAP[z], zone);
    // The page suggests the city part of the zone name.
    return {tz: zone, tzPosix: rule, label: zone.split('/').pop().replace(/_/g, ' ').slice(0, 12)};
  }
  await page.locator('#' + p + 'Query').fill(found[zone].name);
  await page.locator('#' + p + 'Query').press('Enter');
  await page.locator('#' + p + 'Matches').selectOption('0');
  return {tz: zone, tzPosix: found[zone].posix, label: found[zone].label};
}

// Press the main Save button and wait until the save is over.
async function save(page) {
  await page.locator('#saveSettings').click();
  await page.waitForFunction(() => !document.getElementById('saveSettings').disabled);
}

// 2 and 3. One set: pick, save, check what was sent, open again.
async function checkSet(browser, set) {
  const writes = [];
  let page = await openPage(browser, {lang: set.lang, weatherCity: 0, miniScreens: 3}, writes);
  const expected = [];
  for (const [i, zone] of set.clocks.entries()) expected.push(await pickClock(page, i, zone));
  assert(await page.locator('#scrWorld').isChecked() || !set.clocks.some(z => found[z]),
    'a found city switches the world clock screen on');
  await save(page);
  assert.deepEqual(writes[0].clock.worldClocks, expected, set.clocks.join(', '));
  await page.close();
  page = await openPage(browser, writes[0].clock, writes);
  for (const [i, clock] of expected.entries()) {
    assert.equal(await page.locator('#world' + i + 'Tz').inputValue(), clock.tz);
    assert.equal(await page.locator('#world' + i + 'Label').inputValue(), clock.label);
  }
  await page.close();
}

(async () => {
  const browser = await chromium.launch();
  // 1. The rule of every zone found with the search.
  const page = await openPage(browser, {lang: 'en', weatherCity: 0, miniScreens: 3}, []);
  for (const zone of fixture.zones)
    assert.equal(await page.evaluate(z => tzPosixFor(z), zone.zone), zone.posix, zone.zone);
  await page.close();
  for (const set of fixture.sets) await checkSet(browser, set);
  await browser.close();
  console.log('PASS: world clock sets: ' + fixture.zones.length + ' found zones, ' +
    fixture.sets.length + ' sets of clocks');
})().catch(e => { console.error(e); process.exit(1); });
