// Offline Chromium check of the place search on the Place tab.
//
// The page asks Open-Meteo for places. Here those answers are made up (the
// test needs no internet), but they follow what Open-Meteo really sends:
// it matches a name only in the language of the request, so "Warszawa"
// asked in Ukrainian finds a park in Ohio, and only a Polish request finds
// Warsaw. The test checks that:
//   1. a place typed in the browser's own language (Polish) is found even
//      when the page is in Ukrainian;
//   2. a picked name keeps only letters the screen can draw
//      ("Łódź" is saved as "Lodz", Cyrillic letters stay as they are);
//   3. the picked place is what the page saves;
//   4. a place saved with empty fields explains how to find the place,
//      instead of only asking for latitude and longitude;
//   5. a search in one language that fails or stalls does not hide the
//      places found in the other one; only when both fail is it an error;
//   6. an English browser in Poland finds Warsaw once Polish is picked as
//      the "Second search language", still with two requests, and the
//      choice is still there after the page is opened again; picking the
//      page language makes one request; a wrong stored value counts as
//      "Browser language"; a browser that blocks storage still uses the
//      choice while the page is open;
//   7. a panel still on a city of the old built-in list (Kyiv) keeps it
//      on an unrelated save; a found or typed place replaces it, and
//      emptying that place later does not bring the old city back;
//   8. a place typed by hand without all of name, latitude and longitude
//      is refused, nothing is sent;
//   9. another old list city (Lviv) is named in the page language, also
//      after a language switch, and kept on save;
//  10. a place in Ukraine only offers to set the alert region (a button),
//      and sets it when that button is pressed; a place elsewhere never
//      touches the alert region;
//  11. a slow answer for the button of an old place (the place lookup or
//      the power operator list) changes nothing once another place is
//      picked, the place fields are edited by hand, or a save started:
//      also with a slow save and when reading the settings back fails;
//  12. picking a place outside Ukraine never switches the alerts off by
//      itself, with the time zone box ticked or not; only its own button
//      does;
//  13. a Ukrainian village without a Ukrainian name in GeoNames
//      (Новопетрівка near Zaporizhzhia) is found by its Latin name, is
//      shown as typed and with its district (a place abroad with the same
//      Latin name keeps its own name); a place far down a long
//      answer is offered too; the Latin spelling follows the official
//      rules, and a name without Ukrainian letters makes no extra request.
//
// Run:  WEBUI_HTML=src/webui.html node tests/place_search.cjs
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {chromium} = require('playwright-core');
const html = fs.readFileSync(process.env.WEBUI_HTML || 'src/webui.html', 'utf8');
// Milliseconds the made-up Open-Meteo waits before it answers an ID lookup
// ("get"); the checks of a slow answer set it.
let getDelay = 0;
// Other slow or failing answers for check 11: milliseconds before the power
// operator list answers (it then fails) and before a save is answered, and
// whether reading the settings back after a save fails.
const slow = {operators: 0, save: 0, rereadFails: false};

// Places as Open-Meteo sends them (shortened to the fields the page reads).
const WARSAW = {id: 756135, name: 'Warszawa', latitude: 52.22977, longitude: 21.01178,
  country_code: 'PL', admin1: 'Województwo mazowieckie', timezone: 'Europe/Warsaw'};
const OHIO = {id: 5175742, name: 'Warszawa Neighborhood Historic District',
  latitude: 41.4595, longitude: -81.64485, country_code: 'US', admin1: 'Ohio',
  timezone: 'America/New_York'};
const LODZ = {id: 3093132, name: 'Łódź', latitude: 52.2, longitude: 17.6,
  country_code: 'PL', admin1: 'Wielkopolskie', timezone: 'Europe/Warsaw'};
const LVIV = {id: 702550, name: 'Львів', latitude: 49.83826, longitude: 24.02324,
  country_code: 'UA', admin1: 'Львівська область', timezone: 'Europe/Kyiv'};
const KYIV = {id: 703448, name: 'Київ', latitude: 50.45466, longitude: 30.5238,
  country_code: 'UA', admin1: 'Місто Київ', timezone: 'Europe/Kyiv'};

// Two villages of one name: only the first has a Ukrainian name in GeoNames.
const NOVOPETRIVKA_BERDIANSK = {id: 699361, name: 'Новопетрівка', latitude: 46.82669,
  longitude: 36.89371, country_code: 'UA', admin1: 'Запорізька область',
  admin2: 'Бердянський район', timezone: 'Europe/Kyiv'};
const NOVOPETRIVKA = {id: 11125185, name: 'Novopetrivka', latitude: 48.06659,
  longitude: 34.98616, country_code: 'UA', admin1: 'Запорізька область',
  admin2: 'Запорізький район', timezone: 'Europe/Kyiv'};
// Spelled in the catalogue in another way than by the official rules.
const MYKOLAI_POLE = {...NOVOPETRIVKA, id: 11125174, name: 'Mykolay-Pole',
  latitude: 48.07171, longitude: 34.89942};
// A place abroad with the same Latin name (made up).
const FOREIGN = {...NOVOPETRIVKA, id: 2000, name: 'Novopetrivka', country_code: 'MD',
  admin1: 'Chisinau', admin2: undefined, timezone: 'Europe/Chisinau'};
// Other places of the same name that Open-Meteo lists before it.
const NAMESAKES = Array.from({length: 17}, (_, i) => ({...NOVOPETRIVKA, id: 1000 + i,
  admin1: 'Одеська область', admin2: 'Березівський район'}));

// Answer of the made-up Open-Meteo for one search: name and language.
function geocoding(url) {
  const name = url.searchParams.get('name'), lang = url.searchParams.get('language');
  if (name === 'Warszawa') return {results: lang === 'pl' ? [WARSAW, OHIO] : [OHIO]};
  if (name === 'Łódź') return {results: [LODZ]};
  if (name === 'Київ') return {results: [KYIV]};
  if (name === 'Львів') return {results: [LVIV]};
  if (/^новопетрівка$/i.test(name) && lang === 'uk') return {results: [NOVOPETRIVKA_BERDIANSK]};
  if (name === 'mykolai-pole') return {results: [MYKOLAI_POLE]};
  // As the real service: no more places than the page asked for.
  if (name === 'novopetrivka')
    return {results: [FOREIGN, ...NAMESAKES, NOVOPETRIVKA].slice(0, Number(url.searchParams.get('count')))};
  return {};
}

// Opens the page in a browser set to `locale` and returns it with the list
// of saved settings and of the languages the page searched in. `broken`
// maps a search language to "fail" (no answer) or "stall" (never answers).
// `init` (optional) is a script run in the page before its own scripts,
// with `initArg` as its argument. `clock` (optional) replaces saved
// settings of the clock part, for example the weather place.
async function openPage(browser, locale, broken = {}, init = null, initArg, clock = {}) {
  const context = await browser.newContext({locale});
  const page = await context.newPage();
  if (init) await page.addInitScript(init, initArg);
  const errors = [], writes = [], langs = [];
  page.on('pageerror', e => errors.push(e.message));
  const state = {mode: 'mini', brightness: 60, chip: 'esp8266', rotation: 0, apPassSet: true,
    clock: {lang: 'uk', weatherCity: 0, miniScreens: 11, miniRotateSec: 15, ...clock}};
  await page.route('**/*', async route => {
    const req = route.request(), url = new URL(req.url());
    if (url.hostname === 'geocoding-api.open-meteo.com') {
      const lang = url.searchParams.get('language');
      langs.push(lang);
      if (broken[lang] === 'fail') return route.abort();
      if (broken[lang] === 'stall') return;   // the page must give up by itself
      if (url.pathname.endsWith('/get')) await new Promise(done => setTimeout(done, getDelay));
      return route.fulfill({json: geocoding(url), headers: {'access-control-allow-origin': '*'}});
    }
    if (url.hostname === 'svitlopulse.andrewboyko.name') {
      await new Promise(done => setTimeout(done, slow.operators));
      return route.abort();
    }
    if (url.pathname === '/api/config' && req.method() === 'GET' && writes.length && slow.rereadFails)
      return route.abort();
    if (url.pathname === '/') return route.fulfill({contentType: 'text/html; charset=utf-8', body: html});
    if (url.pathname === '/api/config') {
      if (req.method() === 'GET') return route.fulfill({json: state});
      const sent = req.postDataJSON();
      writes.push(sent);
      await new Promise(done => setTimeout(done, slow.save));
      // Keep the weather place as the panel does: one of the two forms.
      const {weatherCity, weatherLocation} = sent.clock || {};
      if (weatherLocation) {delete state.clock.weatherCity; state.clock.weatherLocation = weatherLocation;}
      else if (weatherCity !== undefined) {delete state.clock.weatherLocation; state.clock.weatherCity = weatherCity;}
      return route.fulfill({json: {ok: true, reboot: false}});
    }
    if (url.pathname === '/api/status') return route.fulfill({json: {fw: 'USP Mini', mode: 'sta',
      connected: true, version: '0.6.0'}});
    return route.abort();
  });
  page.setDefaultTimeout(4000);
  await page.goto('http://mock.test/');
  await page.waitForFunction(() => window.configReady);
  return {page, context, errors, writes, langs};
}

// Types `query`, searches and returns the labels of the found places.
async function search(page, query) {
  await page.locator('nav button[data-t=weatherSettings]').click();
  await page.fill('#miniQuery', query);
  await page.click('button[onclick="miniFind(false)"]');
  // The search is over when the status line no longer says "Searching…".
  await page.waitForFunction(() => {
    const text = document.getElementById('miniFindStatus').textContent;
    return text !== '' && !text.endsWith('…');
  });
  return page.locator('#miniMatches option').allInnerTexts();
}

async function main() {
  const browser = await chromium.launch();
  try {
    // 1. Polish browser, Ukrainian page: Warsaw is found by its Polish name.
    let t = await openPage(browser, 'pl-PL');
    const found = await search(t.page, 'Warszawa');
    assert(found.some(label => label.includes('#756135')), 'Warsaw not found: ' + found);
    assert.deepEqual(t.langs, ['uk', 'pl']);
    // Each place is listed once, even when both searches find it.
    assert.equal(found.filter(label => label.includes('#5175742')).length, 1);

    // 2 and 3. A Polish name is saved with plain letters.
    await search(t.page, 'Łódź');
    await t.page.selectOption('#miniMatches', '0');
    assert.equal(await t.page.inputValue('#miniPlaceLabel'), 'Lodz');
    await t.page.click('#saveSettings');
    await t.page.waitForFunction(() => !window.settingsSaving);
    const saved = t.writes.at(-1).clock.weatherLocation;
    assert.deepEqual(saved, {id: 3093132, label: 'Lodz', lat: 52.2, lon: 17.6});
    assert.deepEqual(t.errors, []);
    await t.context.close();

    // 4. A found place saved before: its fields emptied by hand and saved,
    // nothing is saved and the message points to the search.
    t = await openPage(browser, 'pl-PL', {}, null, undefined,
      {weatherLocation: {id: 3093132, label: 'Lodz', lat: 52.2, lon: 17.6}});
    await t.page.locator('nav button[data-t=weatherSettings]').click();
    for (const id of ['#miniPlaceLabel', '#miniLat', '#miniLon']) await t.page.fill(id, '');
    await t.page.click('#saveSettings');
    assert.match(await t.page.locator('#toast').innerText(), /знайдіть місце/);
    assert.deepEqual(t.writes, []);
    await t.context.close();

    // 7. A panel on Kyiv from the old built-in list (there is no city list
    // on the page any more): the page names it, an unrelated save keeps
    // it, and a found place replaces it.
    t = await openPage(browser, 'uk-UA');
    await t.page.locator('nav button[data-t=weatherSettings]').click();
    assert.equal(await t.page.locator('#weatherCity').count(), 0);
    assert.match(await t.page.innerText('#miniPresetNote'), /Київ/);
    await t.page.click('#saveSettings');
    await t.page.waitForFunction(() => !window.settingsSaving);
    assert.equal(t.writes.at(-1).clock.weatherCity, 0);
    assert.equal(t.writes.at(-1).clock.weatherLocation, undefined);
    await search(t.page, 'Łódź');
    await t.page.selectOption('#miniMatches', '0');
    assert.equal(await t.page.innerText('#miniPresetNote'), '');
    await t.page.click('#saveSettings');
    await t.page.waitForFunction(() => !window.settingsSaving);
    assert.equal(t.writes.at(-1).clock.weatherLocation.id, 3093132);
    assert.equal(t.writes.at(-1).clock.weatherCity, undefined);
    // Coordinates typed by hand, with no internet, are saved too.
    await t.page.fill('#miniPlaceLabel', 'Dacha');
    await t.page.fill('#miniLat', '50.1');
    await t.page.fill('#miniLon', '30.2');
    await t.page.click('#saveSettings');
    await t.page.waitForFunction(() => !window.settingsSaving);
    assert.deepEqual(t.writes.at(-1).clock.weatherLocation, {id: 0, label: 'Dacha', lat: 50.1, lon: 30.2});
    // Fields emptied after that save: the old Kyiv does not come back,
    // the page asks to find a place and sends nothing.
    let count = t.writes.length;
    for (const id of ['#miniPlaceLabel', '#miniLat', '#miniLon']) await t.page.fill(id, '');
    await t.page.click('#saveSettings');
    assert.match(await t.page.locator('#toast').innerText(), /знайдіть місце/);
    assert.equal(t.writes.length, count);
    assert.deepEqual(t.errors, []);
    await t.context.close();

    // 8. An incomplete place typed by hand over an old list city (only a
    // name, or a name and latitude) is refused: nothing is sent and the
    // old city is not saved in its place.
    t = await openPage(browser, 'uk-UA');
    await t.page.locator('nav button[data-t=weatherSettings]').click();
    for (const [label, lat] of [['Dacha', ''], ['Dacha', '50.1']]) {
      await t.page.fill('#miniPlaceLabel', label);
      await t.page.fill('#miniLat', lat);
      await t.page.click('#saveSettings');
      assert.match(await t.page.locator('#toast').innerText(), /./);
      assert.deepEqual(t.writes, [], label + ' ' + lat);
    }
    assert.deepEqual(t.errors, []);
    await t.context.close();

    // 9. Another old list city (Lviv, number 11): the note names it in the
    // page language and follows a language switch; a save keeps it.
    t = await openPage(browser, 'uk-UA', {}, null, undefined, {weatherCity: 11});
    await t.page.locator('nav button[data-t=weatherSettings]').click();
    assert.match(await t.page.innerText('#miniPresetNote'), /Львів/);
    // The language is picked on the System tab.
    for (const [lang, name] of [['ru', /Львов/], ['en', /Lviv/]]) {
      await t.page.locator('nav button[data-t=update]').click();
      await t.page.selectOption('#lang', lang);
      await t.page.locator('nav button[data-t=weatherSettings]').click();
      assert.match(await t.page.innerText('#miniPresetNote'), name);
    }
    await t.page.click('#saveSettings');
    await t.page.waitForFunction(() => !window.settingsSaving);
    assert.equal(t.writes.at(-1).clock.weatherCity, 11);
    assert.equal(t.writes.at(-1).clock.weatherLocation, undefined);
    assert.deepEqual(t.errors, []);
    await t.context.close();

    // 5. One language fails or stalls: the other one's places are listed.
    for (const broken of [{uk: 'fail'}, {pl: 'fail'}, {uk: 'stall'}]) {
      t = await openPage(browser, 'pl-PL', broken);
      t.page.setDefaultTimeout(8000);
      const rows = await search(t.page, 'Warszawa');
      const want = broken.pl ? '#5175742' : '#756135';
      assert(rows.some(label => label.includes(want)), JSON.stringify(broken) + ': ' + rows);
      await t.context.close();
    }
    // Both fail: the page says the search is unavailable.
    t = await openPage(browser, 'pl-PL', {uk: 'fail', pl: 'fail'});
    assert.deepEqual(await search(t.page, 'Warszawa'), []);
    assert.match(await t.page.locator('#miniFindStatus').innerText(), /недоступ/);
    await t.context.close();

    // A browser in one of the page's languages searches in that language
    // only (the second request is the Latin spelling), and a Cyrillic name
    // keeps its letters (й and ї are not "plain letters").
    t = await openPage(browser, 'uk-UA');
    await search(t.page, 'Київ');
    assert.deepEqual(t.langs, ['uk', 'uk']);
    await t.page.selectOption('#miniMatches', '0');
    assert.equal(await t.page.inputValue('#miniPlaceLabel'), 'Київ');
    assert.deepEqual(t.errors, []);
    await t.context.close();

    // 6. English browser, Ukrainian page: Warsaw is not found until Polish
    // is picked as the second search language.
    t = await openPage(browser, 'en-US');
    assert(!(await search(t.page, 'Warszawa')).some(label => label.includes('#756135')));
    assert.deepEqual(t.langs, ['uk', 'en']);
    await t.page.selectOption('#searchLang', 'pl');
    t.langs.length = 0;
    assert((await search(t.page, 'Warszawa')).some(label => label.includes('#756135')));
    assert.deepEqual(t.langs, ['uk', 'pl']);
    // The choice stays in this browser: a reopened page keeps it.
    await t.page.reload();
    await t.page.waitForFunction(() => window.configReady);
    assert.equal(await t.page.inputValue('#searchLang'), 'pl');
    await t.page.locator('nav button[data-t=weatherSettings]').click();
    // "Browser language" brings back the old behaviour.
    await t.page.selectOption('#searchLang', '');
    t.langs.length = 0;
    await search(t.page, 'Warszawa');
    assert.deepEqual(t.langs, ['uk', 'en']);
    // The page language picked as the second one: a single request.
    await t.page.selectOption('#searchLang', 'uk');
    t.langs.length = 0;
    await search(t.page, 'Warszawa');
    assert.deepEqual(t.langs, ['uk']);
    assert.deepEqual(t.errors, []);
    await t.context.close();

    // A wrong stored value, or a language not offered in the list, is
    // treated as "Browser language".
    for (const stored of ['pl&x=1', 'zz']) {
      t = await openPage(browser, 'en-US', {},
        value => localStorage.setItem('uspSearchLang', value), stored);
      assert.equal(await t.page.inputValue('#searchLang'), '', stored);
      await search(t.page, 'Warszawa');
      assert.deepEqual(t.langs, ['uk', 'en'], stored);
      await t.context.close();
    }

    // Storage blocked by the browser: the choice still works on this page.
    t = await openPage(browser, 'en-US', {}, () => {
      Object.defineProperty(window, 'localStorage', {get() {throw Error('blocked');}});
    });
    await t.page.locator('nav button[data-t=weatherSettings]').click();
    await t.page.selectOption('#searchLang', 'pl');
    assert((await search(t.page, 'Warszawa')).some(label => label.includes('#756135')));
    assert.deepEqual(t.langs, ['uk', 'pl']);
    assert.deepEqual(t.errors, []);
    await t.context.close();

    // 13. The village with only a Latin name, last in a long answer.
    t = await openPage(browser, 'uk-UA');
    const villages = await search(t.page, 'новопетрівка');
    assert.deepEqual(villages.filter(label => label.includes('#11125185')),
      ['Новопетрівка, Запорізький район, Запорізька область (#11125185)']);
    // A place abroad keeps the name of the catalogue.
    assert(villages.includes('Novopetrivka, Chisinau (#2000)'), String(villages));
    await t.page.selectOption('#miniMatches', {label: villages.at(-1)});
    assert.equal(await t.page.inputValue('#miniPlaceLabel'), 'Новопетрівка');
    assert.equal(await t.page.inputValue('#miniLat'), '48.06659');
    // A catalogue name in another Latin spelling is shown as typed too.
    assert.match((await search(t.page, 'Миколай-Поле')).at(-1), /^Миколай-Поле, .*#11125174/);
    // Latin spelling: start of a word, "зг", apostrophe, soft sign; none
    // for Latin names and for letters that Ukrainian does not have.
    for (const [name, latin] of [['Новопетрівка', 'novopetrivka'], ['Згурівка', 'zghurivka'],
      ['Єланець', 'yelanets'], ["Кам'янка", 'kamianka'], ['Біла Церква', 'bila tserkva'],
      ['Щасливе', 'shchaslyve'], ['Warszawa', ''], ['Горький', 'horkyi'], ['Крым', '']])
      assert.equal(await t.page.evaluate(text => uaLatin(text), name), latin);
    // A name in Latin letters makes no extra request.
    t.langs.length = 0;
    await search(t.page, 'Warszawa');
    assert.deepEqual(t.langs, ['uk']);
    assert.deepEqual(t.errors, []);
    await t.context.close();

    // 10. The alert region is only offered for a place in Ukraine.
    t = await openPage(browser, 'uk-UA');
    const region = () => t.page.inputValue('#miniAlertRegion');
    const before = await region();
    await search(t.page, 'Львів');
    await t.page.selectOption('#miniMatches', '0');
    assert(await t.page.isVisible('#cityRegion'), 'no button for a place in Ukraine');
    assert.equal(await region(), before, 'region changed before the button was pressed');
    await t.page.click('#cityRegion');
    await t.page.waitForFunction(() => document.getElementById('miniAlertRegion').value === '27');
    assert(!await t.page.isVisible('#cityRegion'));
    await search(t.page, 'Łódź');
    await t.page.selectOption('#miniMatches', '0');
    assert.doesNotMatch(await t.page.innerText('#cityRegion'), /регіон/, 'region offered for a place outside Ukraine');
    assert.equal(await region(), '27');
    assert.deepEqual(t.errors, []);
    await t.context.close();

    // 11. A slow answer for an old place changes nothing.
    const pickLviv = async () => {
      await search(t.page, 'Львів');
      await t.page.selectOption('#miniMatches', '0');
      await t.page.click('#cityRegion');
    };
    const anotherPlace = () => search(t.page, 'Łódź').then(() => t.page.selectOption('#miniMatches', '0'));
    const save = () => t.page.click('#saveSettings');
    // [what, change made while the answer is on its way, slow answers]
    const changes = [
      ['another place', anotherPlace, {get: 700}],
      ['hand edit', () => t.page.fill('#miniLat', '49.9'), {get: 700}],
      ['save', save, {get: 700}],
      ['slow save', save, {get: 300, save: 1500}],
      ['failed reread', save, {get: 700, rereadFails: true}]];
    // A page without the Power tab never asks for the operator list.
    if (html.includes('id="miniPowerOperator"')) {
      changes.push(['slow operator list', anotherPlace, {operators: 1200}]);
    }
    for (const [what, change, delays] of changes) {
      getDelay = delays.get || 0;
      Object.assign(slow, {operators: delays.operators || 0, save: delays.save || 0,
        rereadFails: !!delays.rereadFails});
      t = await openPage(browser, 'uk-UA');
      const first = await t.page.inputValue('#miniAlertRegion');
      await pickLviv();
      await change();
      // Checked twice: while a slow save is still on its way (the form must
      // not show a change that is not being saved), and at the end.
      await t.page.waitForTimeout(800);
      assert.equal(await t.page.inputValue('#miniAlertRegion'), first, what + ', during the save');
      await t.page.waitForTimeout(1500);   // every slow answer has arrived by now
      assert.equal(await t.page.inputValue('#miniAlertRegion'), first, what);
      assert.deepEqual(t.errors, [], what);
      await t.context.close();
    }
    getDelay = 0;
    Object.assign(slow, {operators: 0, save: 0, rereadFails: false});

    // 12. A place abroad: the alerts stay on until its button is pressed.
    for (const tick of [true, false]) {
      t = await openPage(browser, 'uk-UA', {}, null, undefined, {miniAlerts: true});
      await t.page.locator('nav button[data-t=weatherSettings]').click();
      await t.page.setChecked('#cityAll', tick);
      await search(t.page, 'Łódź');
      await t.page.selectOption('#miniMatches', '0');
      assert(await t.page.isChecked('#miniAlerts'), 'alerts switched off by a pick, box ' + tick);
      assert.equal(await t.page.inputValue('#tz') === 'Europe/Warsaw', tick, 'time zone, box ' + tick);
      await t.page.click('#cityRegion');
      assert(!await t.page.isChecked('#miniAlerts'), 'the button did not switch alerts off');
      assert.deepEqual(t.errors, []);
      await t.context.close();
    }
  } finally {
    await browser.close();
  }
  console.log('place search: ok');
}

main().catch(e => {console.error(e); process.exit(1);});
