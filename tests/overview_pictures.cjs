// Offline Chromium check of the pictures on the cards of the overview: the
// alert map, the outage schedule and the weather (issue 542).
//
// Run: WEBUI_HTML=src/webui.html node tests/overview_pictures.cjs
// (tools/run_web_tests.py --each-build runs it on every page).
//
// 1. The pictures say what GET /api/view says; what is not known is left out.
// 2. Old numbers are grey and give no countdown.
// 3. After a save the numbers of the old settings go, also a reply that was
//    on its way. A refused save changes nothing.
// 4. The panel gets one request at a time, and none for the pictures while
//    the page is hidden or another tab is open.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const {chromium} = require('playwright-core');
const html = fs.readFileSync(process.env.WEBUI_HTML, 'utf8');
const hasPower = html.includes('id="navPower"');
const hasMap = html.includes('function drawMap');

// The table the panel sends for GET /api/map.
const shapes = fs.readFileSync(path.join(__dirname, '../src/MiniAlertMapShapes.h'), 'utf8')
  .split('USP_FLASH = {')[1].split('};')[0].match(/\d+/g).map(Number);
const CONFIG = {mode: 'mini', brightness: 60, chip: 'esp8266', rotation: 0, apPassSet: true,
  mqtt: {}, aida64: {enabled: false, host: '', port: 8080},
  clock: {lang: 'en', miniRotateSec: 15, miniAlertRegion: 31, miniScreens: 1, miniSvitlobot: {mode: 0}}};
const STATUS = {fw: 'USP Mini', mode: 'sta', connected: true, synced: true, version: '0.7.0', build: 'abc123',
  ssid: 'Home', rssi: -58, heap: 30000, uptime: 600, miniAlert: 'clear', miniAlertError: '',
  miniAlertRegion: 'Kyiv city', miniAlertRegionId: 31, miniWeatherCity: 'Kyiv', miniWeatherSeen: true,
  miniWeatherFresh: true, sun: '07:53-15:55',
  ...(hasPower ? {miniPowerEnabled: true, miniPowerState: 1, miniPowerError: '', miniSvitlobot: 'off'} : {})};
const WEATHER = {place: 'Kyiv', fresh: true, temp: -2, feels: -7, humidity: 84, wind: 5, code: 73,
  days: [['01.01', 0, -6], ['02.01', 3, -1]]};
// Area 1 yellow, area 2 with red districts, Kyiv (the last one) red.
const VIEW = {minute: 600, map: '16000000000000000000000002', mapFresh: true, mapAgeSec: 60,
  weather: WEATHER, group: '3.1', today: [[0, 240, 1], [240, 480, 2], [480, 720, 1], [720, 960, 2], [960, 1440, 1]],
  tomorrow: [[0, 120, 3], [120, 1440, 1]]};

// A page whose panel answers with t.status and t.view (null: no answer).
// t.busy: requests in hand now, t.most: the most at one time.
async function openPage(browser, view = VIEW, width = 1280) {
  const t = {status: STATUS, view, errors: [], asked: [], busy: 0, most: 0, wait: 0, save: {ok: true}};
  t.page = await browser.newPage({viewport: {width, height: 900}});
  t.page.on('pageerror', e => t.errors.push(e.message));
  await t.page.route('**/*', async route => {
    const name = new URL(route.request().url()).pathname;
    if (name === '/') return route.fulfill({contentType: 'text/html; charset=utf-8', body: html});
    if (name === '/api/config') {
      return route.fulfill({json: route.request().method() === 'POST' ? t.save : CONFIG});
    }
    t.asked.push(name);
    t.most = Math.max(t.most, ++t.busy);
    const answer = {'/api/status': t.status, '/api/view': t.view}[name];
    // unref: a reply nobody waits for any more does not hold the test up
    if (name === '/api/view' && t.wait) await new Promise(done => setTimeout(done, t.wait).unref());
    t.busy--;
    if (name === '/api/map' && hasMap) {
      return route.fulfill({contentType: 'application/octet-stream', body: Buffer.from(shapes)});
    }
    return answer ? route.fulfill({json: answer}) : route.abort();
  });
  t.page.setDefaultTimeout(5000);
  await t.page.goto('http://mock.test/');
  await t.page.waitForFunction(sign => window.configReady && document.querySelector(sign),
    hasMap ? '#tiles canvas' : '.pic');
  return t;
}

// Reads the status and the pictures again, with the changes given.
async function again(t, view, status) {
  t.view = view && {...VIEW, ...view};
  t.status = status === null ? null : {...STATUS, ...status};
  await t.page.evaluate(async () => { viewAsked = 0; await loadStatus(); });
}
const text = (t, tab, part) => t.page.locator(`.tile[data-open=${tab}] ${part}`).allTextContents();
const count = (t, selector) => t.page.locator(selector).count();

// Colours of some points of the map, as "r,g,b".
const colours = (t, points) => t.page.evaluate(list => {
  const g = document.querySelector('#tiles canvas').getContext('2d');
  return list.map(p => [...g.getImageData(p[0], p[1], 1, 1).data].slice(0, 3).join());
}, points);

// Where each area is, from the same table: all its points off its borders.
function insides() {
  const cells = [];
  for (let at = 0; at < shapes.length;) {
    const area = shapes[at] >> 3, size = shapes[at++] & 7 || shapes[at++];
    for (let i = 0; i < size; i++) cells.push(area);
  }
  assert.equal(cells.length, 232 * 154, 'the table fills the map');
  const points = {};
  cells.forEach((area, i) => {
    if (area && cells[i - 1] === area && cells[i - 232] === area) (points[area] ||= []).push([i % 232, i / 232 | 0]);
  });
  return points;
}

async function checkMap(browser) {
  const t = await openPage(browser);
  if (!hasMap) {
    assert.equal(await count(t, '#tiles canvas'), 0);
    assert.ok(!t.asked.includes('/api/map'));
    return t.page.close();
  }
  const land = '41,81,82', yellow = '246,189,32', red = '222,52,69', points = insides();
  assert.deepEqual(new Set(await colours(t, points[3])), new Set([land]));
  assert.deepEqual(new Set(await colours(t, points[1])), new Set([yellow]));
  assert.deepEqual(new Set(await colours(t, points[2])), new Set([land, red]), 'stripes: some districts');
  assert.deepEqual(new Set(await colours(t, points[26])), new Set([red]));
  assert.match((await text(t, 'alertSettings', '.cap')).join(), /^with an alert: 3\/26NEPTUN \d/);

  assert.equal(t.asked.filter(n => n === '/api/map').length, 1);
  await again(t, {mapFresh: false});
  assert.equal(await count(t, '[data-open=alertSettings] .pic.dim'), 1, 'old levels are grey');
  assert.equal(t.asked.filter(n => n === '/api/map').length, 1, 'the shapes are read once');
  await again(t, {map: undefined});
  assert.equal(await count(t, '#tiles canvas'), 0, 'the map screen is off');
  assert.deepEqual(t.errors, []);
  await t.page.close();
}

async function checkSchedule(browser) {
  const t = await openPage(browser);
  if (!hasPower) {
    assert.equal(await count(t, '.plan'), 0);
    return t.page.close();
  }
  const main = async (view, status) => {
    await again(t, view, status);
    return (await text(t, 'powerSettings', 'b')).join();
  };
  assert.equal(await main({}), 'Outage in 2:00');
  assert.deepEqual(await text(t, 'powerSettings', '.name'), ['Power · 3.1']);
  assert.equal(await count(t, '.plan'), 3, 'two bars for today, one for tomorrow');
  assert.equal(await count(t, '.plan u'), 1, 'one mark for now');
  assert.match(await t.page.getAttribute('[data-open=powerSettings] .pic', 'aria-label'), /04:00–08:00, 12:00–16:00/);
  assert.equal(await main({minute: 300}), 'Outage ends in 3:00');
  assert.equal(await main({minute: 1000}), 'No more outages today');
  // an outage that goes on after midnight
  const night = {minute: 1380, today: [[0, 1320, 1], [1320, 1440, 2]], tomorrow: [[0, 120, 2], [120, 1440, 1]]};
  assert.equal(await main(night), 'Outage ends in 3:00');
  // the next change is certain only when all the time before it is known
  const morning = async (today, tomorrow) => main({minute: 570, today, tomorrow});
  assert.equal(await morning([[0, 600, 1], [600, 660, 1], [660, 720, 2]]), 'Outage in 1:30');
  assert.equal(await morning([[0, 600, 1], [660, 720, 2]]), 'Known outage in 1:30', 'a gap before the outage');
  assert.equal(await morning([[0, 600, 1], [600, 660, 3], [660, 720, 2]]), 'Known outage in 1:30', 'maybe earlier');
  assert.equal(await morning([[0, 600, 2], [600, 1440, 1]]), 'Outage ends in 0:30');
  for (const today of [[[0, 600, 2]], [[0, 600, 2], [660, 1440, 1]], [[0, 600, 2], [600, 1440, 3]]]) {
    assert.equal(await morning(today), 'Planned outage until 10:00', 'another may follow: ' + JSON.stringify(today));
  }
  for (const tomorrow of [undefined, [], [[60, 1440, 1]], [[0, 60, 3], [60, 1440, 1]], [[0, 120, 2]]]) {
    assert.equal(await main({...night, tomorrow}), 'Planned outage until ' + (tomorrow?.[0]?.[2] === 2 ? 'tomorrow 02:00' : '24:00'), 'after midnight: ' + JSON.stringify(tomorrow));
  }
  // a source that names only the outages (the owner's group on 2 January 2027)
  const only = [[0, 30, 2], [480, 720, 2], [720, 750, 2], [1080, 1380, 2]];
  for (const [minute, says] of [[420, 'Known outage in 1:00'], [484, 'Planned outage until 12:30'], [750, 'Known outage in 5:30'], [1380, 'Schedule received']]) {
    assert.equal(await main({minute, today: only, tomorrow: []}), says);
  }
  // the end may be today, or at the same time tomorrow
  for (const [today, tomorrow, end] of [
    [[[540, 720, 2]], [], '12:00'],
    [[[540, 1440, 2]], [[0, 720, 2]], 'tomorrow 12:00'],
    [[[540, 1440, 2]], [[0, 1440, 2]], 'tomorrow 24:00'],
  ]) {
    assert.equal(await main({minute: 600, today, tomorrow}), 'Planned outage until ' + end);
  }
  // midnight comes before the next reply: its "today" is over
  const rollover = {minute: 1439, today: [[0, 1440, 1]], tomorrow: [[0, 60, 1], [60, 120, 2], [120, 1440, 1]]};
  assert.equal(await main(rollover), 'No more outages today');
  assert.equal(await count(t, '[data-open=powerSettings] .pic.dim'), 0);
  await t.page.evaluate(() => { viewAt -= 65000; overview(overviewOf); });
  assert.deepEqual(await text(t, 'powerSettings', 'b'), ['Schedule received']);
  assert.equal(await count(t, '[data-open=powerSettings] .pic.dim'), 1, 'the bars of yesterday are grey');
  assert.equal(await count(t, '.plan u'), 0);
  assert.equal(await main({minute: 0, today: rollover.tomorrow, tomorrow: undefined}), 'Outage in 1:00');
  assert.equal(await count(t, '[data-open=powerSettings] .pic.dim'), 0);
  // a possible outage or an unknown time ahead: nothing is promised
  for (const today of [[[0, 1200, 1], [1200, 1440, 3]], [[0, 1200, 1]], [[0, 900, 1], [960, 1440, 1]], []]) {
    assert.equal(await main({today}), 'Schedule received', JSON.stringify(today));
  }
  assert.equal(await main({minute: -1}), 'Schedule received', 'the panel does not know the time');
  assert.equal(await main({}, {miniPowerEmergency: true}), 'Emergency outages');
  assert.equal(await count(t, '[data-open=powerSettings] .pic.dim'), 1, 'the schedule is not in force');
  assert.equal(await main({}, {miniPowerState: 2}), 'The schedule is old');
  const mains = {miniSvitlobot: 'power on', miniMainsMinutes: 192, miniMainsExact: true};
  assert.equal(await main({}, mains), 'Outage in 2:00');
  assert.match(await t.page.textContent('[data-open=powerSettings]'), /Power is on for 3:12/);
  assert.equal(await main({today: undefined, tomorrow: undefined}, mains), 'Power is on');
  assert.equal(await count(t, '.plan'), 0);
  await checkMeasured(t, main);
  assert.deepEqual(t.errors, []);
  await t.page.close();
}

// Plan and actual: 00:00 power, 00:05 not measured, 00:10 to 00:20 no power,
// 00:20 no reply.
async function checkMeasured(t, main) {
  const card = '[data-open=powerSettings]', fact = '30221';
  const bars = n => t.page.locator('.plan').nth(n).locator('i').evaluateAll(list =>
    list.map(e => [e.className, parseFloat(e.style.left) * 7.2, parseFloat(e.style.width) * 7.2].map(v => v.toFixed?.(0) ?? v).join(' ')));
  const names = () => t.page.locator('.plan').evaluateAll(list => list.map(e => e.dataset.n || ''));
  await main({minute: 24, fact, factByPing: false});
  assert.deepEqual(await names(), ['plan', 'actual', 'plan', 'actual', '']);
  assert.deepEqual(await bars(1), ['k1 0 5', 'k2 10 10', 'k4 20 5']);
  assert.deepEqual(await bars(3), [], 'the evening is still ahead');
  assert.match(await t.page.getAttribute(card + ' .pic', 'aria-label'), /actual: 00:10–00:20, no reply: 00:20–00:25$/);
  assert.match(await t.page.textContent(card), /yellow: no reply of the Shelly/);
  // emergency outages: the schedule is grey, the measurements are not
  await main({minute: 24, fact}, {miniPowerEmergency: true});
  assert.equal(await count(t, card + ' .pic.dim'), 0);
  assert.equal(await count(t, card + ' .plan.dim'), 3);
  // no schedule or an old one: the card is old, the measurements are not
  const filters = () => t.page.evaluate(card => [`${card} .pic`, '.plan', '.plan:nth-child(3)']
    .map(s => getComputedStyle(document.querySelector(s)).filter), card);
  for (const miniPowerState of [0, 2]) {
    await main({minute: 24, fact}, {miniPowerState, miniSvitlobot: 'off'});
    assert.equal(await count(t, '.old' + card), 1);
    assert.deepEqual(await filters(), ['none', 'grayscale(1)', 'none'], 'state ' + miniPowerState);
    await t.page.evaluate(() => overview(overviewOf, true));
    assert.equal((await filters())[0], 'grayscale(1)', 'no answer: all of it is grey');
  }
  await main({minute: 24, fact, today: undefined, tomorrow: undefined, factByPing: true});
  assert.deepEqual(await names(), ['plan', 'IP', 'plan', 'IP'], 'measurements without a schedule');
  await main({tomorrow: []});
  assert.equal(await count(t, '.plan'), 2, 'nothing is known about tomorrow: no empty bar');
  assert.match(await t.page.textContent(card), /tomorrow: no schedule yet/);
  // after midnight the measurements are those of yesterday
  await main({minute: 1439, fact});
  await t.page.evaluate(() => { viewAt -= 65000; overview(overviewOf); });
  assert.equal(await count(t, card + ' .pic.dim'), 1);
}

async function checkWeather(browser) {
  const t = await openPage(browser);
  assert.deepEqual(await text(t, 'weatherSettings', '.name'), ['Weather · Kyiv']);
  assert.deepEqual(await text(t, 'weatherSettings', '.wx'), ['-2°Snow']);
  assert.match(await t.page.textContent('[data-open=weatherSettings]'),
    /feels like -7° · humidity 84% · wind 5 m\/s · ☀ 07:53-15:55/);
  assert.deepEqual(await text(t, 'weatherSettings', '.days>span'), ['01.010°-6°', '02.01+3°-1°']);
  const words = {0: 'Clear', 3: 'Cloudy', 45: 'Fog', 57: 'Drizzle', 66: 'Rain', 82: 'Rain', 86: 'Snow', 99: 'Thunderstorm', 42: 'Not known'};
  for (const [code, word] of Object.entries(words)) {
    await again(t, {weather: {...WEATHER, code: Number(code)}});
    assert.deepEqual(await text(t, 'weatherSettings', '.wx>span'), [word], 'code ' + code);
  }
  await again(t, {weather: {...WEATHER, wind: undefined, fresh: false, place: '<i>x</i>'}});
  assert.doesNotMatch(await t.page.textContent('[data-open=weatherSettings]'), /wind/);
  assert.deepEqual(await text(t, 'weatherSettings', '.name'), ['Weather · <i>x</i>']);
  assert.equal(await count(t, '.old[data-open=weatherSettings]'), 1);
  await again(t, {weather: undefined});
  assert.deepEqual(await text(t, 'weatherSettings', 'b'), ['Kyiv'], 'no numbers yet: the card without a picture');
  assert.deepEqual(t.errors, []);
  await t.page.close();
}

// What happens to the numbers when the panel is silent or was changed.
async function checkOldNumbers(browser) {
  const t = await openPage(browser);
  await again(t, {}, null);
  assert.equal(await count(t, '.tile:not(.old)'), 0, 'no answer: every card is old');
  if (hasPower) assert.deepEqual(await text(t, 'powerSettings', 'b'), ['Not known'], 'no countdown');
  await again(t, {});
  assert.ok(await count(t, '.pic') > 0);
  await again(t, null);
  assert.equal(await count(t, '.tile.old'), 0, 'one lost reply: the numbers are still good');
  await t.page.evaluate(() => { viewAt -= VIEW_OLD_MS + 1000; overview(overviewOf); });
  assert.equal(await count(t, '.pic'), await count(t, '.dim, .old .pic'), 'old pictures are grey');

  // back to a page that was hidden for long: grey until the panel answers
  await again(t, {});
  const look = await t.page.evaluate(() => {
    lastStatusAt = new Date(Date.now() - 60000);
    document.dispatchEvent(new Event('visibilitychange'));
    return document.querySelector('.tile').className;
  });
  assert.match(look, /old/);
  await t.page.waitForFunction(() => !document.querySelector('.tile.old'));
  assert.deepEqual(t.errors, []);
  await t.page.close();
}

async function checkSaves(browser) {
  const t = await openPage(browser);
  const save = answer => t.page.evaluate(a => configSaved(a), answer);
  await save({ok: false, error: 'no'});
  await t.page.evaluate(() => overview(overviewOf));
  assert.ok(await count(t, '.wx') === 1, 'a refused save: the numbers are still those of the panel');

  // a reply with the old settings is on its way while the new ones are saved
  t.wait = 400;
  await t.page.evaluate(() => { viewAsked = 0; window.late = loadStatus(); });
  await t.page.waitForTimeout(150);
  await save({ok: true});
  await t.page.evaluate(() => late.then(() => overview(overviewOf)));
  assert.equal(await count(t, '.pic'), 0, 'numbers of the old settings never come back');
  t.view = {...VIEW, weather: {...WEATHER, place: 'Lviv'}};
  await t.page.evaluate(() => loadStatus());
  assert.deepEqual(await text(t, 'weatherSettings', '.name'), ['Weather · Lviv']);
  assert.deepEqual(t.errors, []);
  await t.page.close();
}

async function checkRequests(browser) {
  const t = await openPage(browser);
  assert.deepEqual(t.asked, ['/api/status', '/api/view', ...(hasMap ? ['/api/map'] : [])]);
  t.asked = [];
  t.wait = 100;
  for (let i = 0; i < 3; i++) await t.page.evaluate(() => Promise.all([loadStatus(), loadStatus()]));
  assert.deepEqual(t.asked, Array(3).fill('/api/status'), 'the numbers are asked for every 30 seconds');
  await t.page.evaluate(() => { viewAsked = 0; openTab('update'); return loadStatus(); });
  assert.ok(!t.asked.includes('/api/view'), 'not on another tab');
  await t.page.evaluate(() => { openTab('status'); return loadStatus(); });
  assert.equal(t.asked.pop(), '/api/view');
  await t.page.evaluate(() => { statusRead = null; viewAsked = 0; statusHold(); return loadView(); });
  assert.notEqual(t.asked.pop(), '/api/view', 'not during a long request');
  assert.equal(t.most, 1, 'one request at a time');
  assert.deepEqual(t.errors, []);
  await t.page.close();
}

// Numbers that do not come never hold the status, and the alert in it, up.
async function checkStatusFirst(browser) {
  const t = await openPage(browser);
  const drops = [];
  t.page.on('requestfailed', r => drops.push(new URL(r.url()).pathname));
  t.asked = [];
  t.wait = 60000;
  t.status = {...STATUS, miniAlert: 'active'};
  await t.page.evaluate(() => { STATUS_MS = 300; viewAsked = 0; loadStatus(); });
  await t.page.waitForFunction(() => document.querySelector('.tile.on'));
  while (t.asked.length < 4) await t.page.waitForTimeout(50);
  assert.deepEqual(t.asked.slice(0, 4), ['/api/status', '/api/view', '/api/status', '/api/status']);
  assert.deepEqual(drops, ['/api/view'], 'given up before the next status');
  assert.equal(await count(t, '.tile.on'), 1);
  // a save has the panel for itself too
  await t.page.evaluate(() => { viewAsked = 0; clearTimeout(statusTimer); return Promise.race([loadStatus(), new Promise(done => setTimeout(done, 200))]); });
  await t.page.evaluate(() => { STATUS_MS = 60000; statusHold(); });
  await t.page.waitForTimeout(100);
  assert.deepEqual(drops, ['/api/view', '/api/view']);
  assert.deepEqual(t.errors, []);
  await t.page.close();
}

// The cards with pictures fit every width in every language.
async function checkWidth(browser, width) {
  const t = await openPage(browser, VIEW, width);
  for (const lang of ['uk', 'ru', 'en']) {
    await t.page.evaluate(l => applyLang(l), lang);
    const out = await t.page.$$eval('.tile, .tile *', all => all.filter(e =>
      e.getBoundingClientRect().right > e.closest('.tile').getBoundingClientRect().right + 1).map(e => e.outerHTML));
    assert.deepEqual(out, [], `${lang}, ${width} px`);
    assert.ok(await t.page.evaluate(() => document.documentElement.scrollWidth <= innerWidth));
  }
  await t.page.close();
}

(async () => {
  const browser = await chromium.launch();
  try {
    await Promise.all([checkMap, checkSchedule, checkWeather, checkOldNumbers, checkSaves, checkRequests, checkStatusFirst]
      .map(check => check(browser)));
    await Promise.all([320, 390, 900, 1280].map(width => checkWidth(browser, width)));
  } finally {
    await browser.close();
  }
  console.log('PASS: overview pictures: map, schedule, weather, old numbers, saves, requests, widths');
})().catch(e => { console.error(e); process.exit(1); });
