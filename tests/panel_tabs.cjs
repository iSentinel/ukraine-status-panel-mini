// Offline Chromium test of the tabs of the settings page that had no
// browser test: the alert districts, the brightness schedules, the Shelly
// meter and the colours.
//
// The panel is made up by this test. It checks that:
//   1. Alerts: every region offers its districts in alphabetical order
//      after "the whole region"; each district is saved with its key and
//      its name, and both fit the panel's fields; a renamed district keeps
//      its old key and gets its new name; a stored district is shown
//      again; another region forgets the district;
//   2. Brightness: the stored schedules are shown and sent back unchanged;
//      the light sensor and the sun schedule are never on together; fade
//      minutes outside 0..120 are pulled into the range; the note under
//      the sun schedule follows the panel's status;
//   3. Shelly (when the page has the card): a good address is saved with
//      model and phase; the phase is offered only for the three-phase
//      model; a wrong address is refused with a note and nothing is sent;
//      typing an address switches the voltage screen on;
//   4. Colours: the stored colours are shown and sent back; a part
//      without its tick is sent as "" (the usual colour); a ready set
//      fills the background and all parts; the panel colour sliders are
//      sent and "reset" puts them back to 100.
//
// Run:  WEBUI_HTML=src/webui.html node tests/panel_tabs.cjs
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const {chromium} = require('playwright-core');
const html = fs.readFileSync(process.env.WEBUI_HTML || 'src/webui.html', 'utf8');

// The sizes of the panel's district fields (bytes with the end mark),
// read from the firmware source so the page and the panel cannot drift.
const evidence = fs.readFileSync(path.join(__dirname, '..', 'src', 'MiniRegionalEvidence.h'), 'utf8');
const KEY_SIZE = Number(/kDistrictKeySize=(\d+)/.exec(evidence)[1]);
const NAME_SIZE = Number(/kDistrictNameSize=(\d+)/.exec(evidence)[1]);
// The district keys of every alert region, as the alert list writes them:
// {region number: [keys]}. Ukraine has 136 districts (126 and 10 in
// Crimea); Kyiv city (31) has none. A change of the page's list must be
// made here too, on purpose.
const DISTRICTS = JSON.parse(fs.readFileSync(path.join(__dirname, 'alert_districts.json'), 'utf8'));
// The ready colour sets of the clock screen: background, then the parts
// in the order digits, colon, seconds, date, city, second clock.
const PRESETS = {
  standard: ['', ['', '', '', '', '', '']],
  black: ['#000000', ['', '', '', '', '', '']],
  amber: ['#1a0f00', ['#ffb000', '#ff8c00', '#e09a1a', '#ffc966', '#e0aa66', '#ffb000']],
  ice: ['#06121f', ['#d6f0ff', '#7cc8ff', '#7cc8ff', '#bfe3ff', '#9cc4e0', '#7cc8ff']],
  terminal: ['#000000', ['#33ff66', '#22cc55', '#22cc55', '#66ff99', '#3fcf6a', '#33ff66']],
  red: ['#000000', ['#ff3b30', '#ff3b30', '#ff5a50', '#ff6a60', '#ff5a50', '#ff3b30']],
};

// Settings of the made-up panel: something stored in every tab under test.
const STORED = {
  mode: 'mini', brightness: 60, chip: 'esp8266', rotation: 0, apPassSet: true,
  autoBrightness: false, backlightInverted: false,
  display: {colorOrder: 'bgr', invert: true, rGain: 90, gGain: 110, bGain: 120},
  clock: {
    lang: 'uk', tz: 'Europe/Kyiv', tzPosix: 'EET-2EEST,M3.5.0/3,M10.5.0/4', weatherCity: 0,
    lat: 50.45, lon: 30.52, miniScreens: 3, miniAlerts: true, miniAlertRegion: 27,
    miniDistrict: {key: 'стрийський', name: 'Стрийський'},
    nightEnabled: true, nightStart: '23:15', nightEnd: '06:45', nightLevel: 10,
    miniCurfewOn: true, miniCurfewStart: '00:30', miniCurfewEnd: '04:30',
    sunEnabled: true, sunLow: 15, sunRise: 30, sunSet: 90, sunOverlap: 2,
    miniBackground: '#102030', miniClockFace: 1,
    miniClockColors: {digits: '#ff8800', colon: '', seconds: '', date: '#00ff00', city: '', second: ''},
    miniShelly: {host: '192.168.1.50', type: 0, phase: 2},
  },
};
// What the panel reports: a build with the power schedule and Shelly.
const STATUS = {fw: 'USP Mini', mode: 'sta', connected: true, version: '0.6.1',
  miniPowerEnabled: true, miniShelly: ''};

// Answer one request of the page. `t.state` is what the panel keeps,
// `t.writes` what was saved, `t.status` what /api/status says.
function answer(route, t) {
  const req = route.request(), url = new URL(req.url());
  if (url.pathname === '/' && url.hostname === 'mock.test')
    return route.fulfill({contentType: 'text/html; charset=utf-8', body: html});
  if (url.pathname === '/api/config' && req.method() === 'GET') return route.fulfill({json: t.state});
  if (url.pathname === '/api/config') {
    const patch = req.postDataJSON();
    t.writes.push(patch);
    Object.assign(t.state.clock, patch.clock);   // read back after the save
    Object.assign(t.state, {...patch, clock: t.state.clock});
    return route.fulfill({json: {ok: true, reboot: false}});
  }
  if (url.pathname === '/api/status') return route.fulfill({json: t.status});
  return route.abort();
}

// Open the page of the made-up panel on the tab `tab`.
async function openPage(browser, tab) {
  const t = {writes: [], state: structuredClone(STORED), status: {...STATUS}};
  t.page = await browser.newPage({viewport: {width: 900, height: 880}});
  t.page.on('pageerror', e => { throw e; });
  await t.page.route('**/*', route => answer(route, t));
  t.page.setDefaultTimeout(4000);
  await t.page.goto('http://mock.test/');
  await t.page.waitForFunction(() => window.configReady);
  await t.page.locator('nav [data-t="' + tab + '"]').click();
  return t;
}

// Press Save and return what the page sent to the panel.
async function save(t) {
  const before = t.writes.length;
  await t.page.click('#saveSettings');
  await t.page.waitForFunction(() => !document.getElementById('saveSettings').disabled);
  assert.equal(t.writes.length, before + 1, 'one save was sent');
  return t.writes[before];
}

// Press Save when the form has a mistake: a new message must come up and
// nothing may be sent, also not a moment later.
async function saveRefused(t) {
  const before = t.writes.length;
  // Take an earlier message away, so the wait below sees only a new one.
  await t.page.evaluate(() => { const toast = document.getElementById('toast');
    toast.classList.remove('show', 'err'); toast.textContent = ''; });
  await t.page.click('#saveSettings');
  await t.page.waitForFunction(() => { const toast = document.getElementById('toast');
    return toast.classList.contains('show') && toast.classList.contains('err') && toast.textContent; });
  await t.page.waitForTimeout(300);   // a save, if any was started, has reached the panel by now
  assert.equal(await t.page.isEnabled('#saveSettings'), true, 'no save is on its way');
  assert.equal(t.writes.length, before, 'a form with a mistake is not sent');
}

// The districts the page offers for each alert region:
// {region: [{value, text}, ...]} and what Save would send for each.
function readDistricts(page) {
  return page.evaluate(() => {
    const out = {}, region = document.getElementById('miniAlertRegion');
    const list = document.getElementById('miniDistrict');
    for (const option of region.options) {
      region.value = option.value;
      region.dispatchEvent(new Event('change'));
      out[option.value] = {disabled: list.disabled, chosen: list.value, rows: []};
      for (const row of list.options) {
        list.value = row.value;
        out[option.value].rows.push({value: row.value, text: row.text, sent: districtSetting()});
      }
    }
    return out;
  });
}

// 1a. Every district of every region, without saving.
async function checkDistrictLists(browser) {
  const t = await openPage(browser, 'alertSettings');
  assert.equal(await t.page.inputValue('#miniDistrict'), 'стрийський', 'the stored district is shown');
  const regions = await readDistricts(t.page);
  const bytes = text => Buffer.byteLength(text, 'utf8');
  const sorter = new Intl.Collator('uk');
  let count = 0;
  assert.deepEqual(Object.keys(regions).sort(), Object.keys(DISTRICTS).sort(), 'the regions of the list');
  for (const [region, list] of Object.entries(regions)) {
    const [whole, ...rows] = list.rows;
    assert.deepEqual(rows.map(row => row.value).sort(), DISTRICTS[region], 'region ' + region + ': its districts');
    assert.deepEqual(whole.sent, {key: '', name: ''}, 'region ' + region + ': first is the whole region');
    assert.equal(list.chosen, '', 'region ' + region + ': a new region starts with the whole region');
    assert.equal(list.disabled, rows.length === 0, 'region ' + region + ': list is off only when empty');
    const names = rows.map(row => row.sent.name);
    assert.deepEqual(names, [...names].sort(sorter.compare), 'region ' + region + ': in alphabetical order');
    assert.equal(new Set(names).size, rows.length, 'region ' + region + ': no name twice');
    for (const row of rows) {
      assert.equal(row.sent.key, row.value);
      assert.ok(row.text.startsWith(row.sent.name), row.text);
      assert.ok(bytes(row.sent.key) < KEY_SIZE, row.sent.key + ' fits the key field of the panel');
      assert.ok(bytes(row.sent.name) < NAME_SIZE, row.sent.name + ' fits the name field of the panel');
      count++;
    }
  }
  assert.deepEqual([Object.keys(regions).length, count], [26, 136], 'all regions and districts were read');
  await t.page.close();
  return count;
}

// 1b. Saving a district, a renamed district and a change of region.
async function checkDistrictSave(browser) {
  const t = await openPage(browser, 'alertSettings');
  let sent = (await save(t)).clock;
  assert.deepEqual([sent.miniAlertRegion, sent.miniDistrict],
    [27, {key: 'стрийський', name: 'Стрийський'}], 'the stored district is sent back');
  await t.page.selectOption('#miniDistrict', 'червоноградський');
  sent = (await save(t)).clock;
  assert.deepEqual(sent.miniDistrict, {key: 'червоноградський', name: 'Шептицький'},
    'a renamed district: old key for the alert list, new name for the screen');
  assert.equal(await t.page.inputValue('#miniDistrict'), 'червоноградський', 'shown again after the save');
  await t.page.selectOption('#miniAlertRegion', '22');
  sent = (await save(t)).clock;
  assert.deepEqual([sent.miniAlertRegion, sent.miniDistrict], [22, {key: '', name: ''}],
    'another region forgets the district');
  await t.page.selectOption('#miniDistrict', 'ізюмський');
  await t.page.setChecked('#miniAlertFrame', true);
  await t.page.fill('#miniCurfewStart', '23:00');
  sent = (await save(t)).clock;
  assert.deepEqual([sent.miniDistrict.name, sent.miniAlertFrame, sent.miniCurfewOn, sent.miniCurfewStart,
    sent.miniCurfewEnd], ['Ізюмський', true, true, '23:00', '04:30']);
  await t.page.close();
}

// 2. The brightness tab.
async function checkBrightness(browser) {
  const t = await openPage(browser, 'brightnessSettings');
  const light = c => [c.nightEnabled, c.nightStart, c.nightEnd, c.nightLevel,
    c.sunEnabled, c.sunLow, c.sunRise, c.sunSet, c.sunOverlap];
  let sent = await save(t);
  assert.deepEqual(light(sent.clock), light(STORED.clock), 'the stored schedules are sent back');
  assert.deepEqual([sent.brightness, sent.autoBrightness], [60, false]);

  await t.page.click('#autoBrightness');
  assert.equal(await t.page.isChecked('#sunEnabled'), false, 'the light sensor switches the sun schedule off');
  await t.page.click('#sunEnabled');
  assert.equal(await t.page.isChecked('#autoBrightness'), false, 'the sun schedule switches the light sensor off');
  await t.page.click('#autoBrightness');
  sent = await save(t);
  assert.deepEqual([sent.autoBrightness, sent.clock.sunEnabled], [true, false]);

  await t.page.fill('#sunRise', '-5');
  await t.page.fill('#sunSet', '120');
  sent = await save(t);
  assert.deepEqual([sent.clock.sunRise, sent.clock.sunSet], [0, 120],
    'fade minutes: below zero becomes 0, the upper end is taken');
  await t.page.fill('#sunRise', '500');
  await t.page.fill('#sunSet', '');
  await t.page.fill('#nightStart', '21:30');
  await t.page.setChecked('#nightEnabled', false);
  await t.page.evaluate(() => { document.getElementById('brightness').value = 35;
    document.getElementById('nightLevel').value = 0; });
  sent = await save(t);
  assert.deepEqual([sent.clock.sunRise, sent.clock.sunSet], [120, 60],
    'fade minutes: too many become 120, none becomes the usual 60');
  assert.deepEqual([sent.brightness, sent.clock.nightEnabled, sent.clock.nightStart, sent.clock.nightLevel],
    [35, false, '21:30', 0]);
  await t.page.close();
}

// 2. The note under the sun schedule, from the settings and the status.
async function checkSunNote(browser) {
  const t = await openPage(browser, 'brightnessSettings');
  const note = (clock, status) => t.page.evaluate(([c, s]) => sunNowText(c, s), [clock, status]);
  assert.equal(await note({sunEnabled: false}, {sun: '07:55 - 15:56'}), null, 'schedule off: no note');
  assert.match(await note({sunEnabled: true, lat: 0, lon: 0}, {}), /Set city 1/);
  assert.match(await note({sunEnabled: true, lat: 50.45, lon: 30.52}, {}), /Waiting for the clock/);
  const full = await note({sunEnabled: true, lat: 50.45, lon: 30.52}, {sun: '07:55 - 15:56', bl: 128});
  assert.match(full, /07:55 - 15:56/);
  assert.match(full, /Brightness now: 50%/);
  const early = await note({sunEnabled: true, lat: 50.45, lon: 30.52}, {sun: '07:55 - 15:56', bl: -1});
  assert.doesNotMatch(early, /Brightness now/, 'no "-1%" before the first brightness is set');
  await t.page.close();
}

// 3. The Shelly card of the Power tab. False when this page has no card.
async function checkShelly(browser) {
  // A page without the Power tab (USP_MINI_POWER 0) has no Shelly card either.
  const tab = html.includes('id="powerSettings"') ? 'powerSettings' : 'status';
  const t = await openPage(browser, tab);
  if (!await t.page.$('#miniShellyCard')) {
    // A build without Shelly: the page does not send the stored meter at
    // all, so the panel keeps it for a later build with the feature.
    const sent = (await save(t)).clock;
    assert.equal('miniShelly' in sent, false, 'no Shelly card: the stored meter is not sent');
    assert.deepEqual(t.state.clock.miniShelly, STORED.clock.miniShelly, 'and the panel keeps it');
    await t.page.close();
    return false;
  }
  const phaseShown = () => t.page.isVisible('#miniShellyPhaseBox');
  assert.equal(await t.page.isVisible('#miniShellyCard'), true, 'the card is shown for a build with Shelly');
  assert.equal(await phaseShown(), true, 'three-phase model: the phase is offered');
  let sent = (await save(t)).clock;
  assert.deepEqual(sent.miniShelly, {host: '192.168.1.50', type: 0, phase: 2}, 'the stored meter is sent back');
  assert.equal(sent.miniScreens & 16, 0, 'the voltage screen stays off, as stored');

  await t.page.selectOption('#miniShellyType', '1');
  assert.equal(await phaseShown(), false, 'one-phase model: no phase choice');
  for (const bad of ['shelly.local', '192.168.1', '192.168.1.256', '192.168.1.50:80', 'http://192.168.1.50']) {
    await t.page.fill('#miniShellyHost', bad);
    await saveRefused(t);
    // The page of this panel is in Ukrainian.
    assert.match(await t.page.textContent('#miniShellyStatus'), /IP-адреса Shelly/, bad);
  }
  await t.page.fill('#miniShellyHost', ' 10.0.0.7 ');
  sent = (await save(t)).clock;
  assert.deepEqual(sent.miniShelly, {host: '10.0.0.7', type: 1, phase: 2}, 'spaces round the address are dropped');
  assert.equal(await t.page.textContent('#miniShellyStatus'), '', 'the note of the mistake is gone');
  assert.equal(sent.miniScreens & 16, 16, 'typing an address switches the voltage screen on');

  await t.page.fill('#miniShellyHost', '');
  sent = (await save(t)).clock;
  assert.equal(sent.miniShelly.host, '', 'an empty address switches the meter off');
  await t.page.close();
  return true;
}

// 4. Look of the large clock: plain digits or flip cards.
async function checkClockFace(browser) {
  const t = await openPage(browser, 'clockSettings');
  assert.equal((await save(t)).clock.miniClockFace, 1, 'the stored look is sent back');
  await t.page.selectOption('#miniClockFace', '0');
  assert.equal((await save(t)).clock.miniClockFace, 0, 'plain digits are sent as a number');
  await t.page.close();
}

// 4a. Colours of the clock screen and its background.
async function checkClockColours(browser) {
  const t = await openPage(browser, 'clockSettings');
  let sent = (await save(t)).clock;
  assert.deepEqual([sent.miniBackground, sent.miniClockColors],
    [STORED.clock.miniBackground, STORED.clock.miniClockColors], 'the stored colours are sent back');

  await t.page.setChecked('#cc_digitsOn', false);
  await t.page.setChecked('#cc_cityOn', true);
  await t.page.evaluate(() => { document.getElementById('cc_city').value = '#123456'; });
  await t.page.locator('nav [data-t="screenSettings"]').click();   // the background is on the Screens tab
  await t.page.setChecked('#miniBackgroundOn', false);
  sent = (await save(t)).clock;
  assert.equal(sent.miniBackground, '', 'no own background: the usual one');
  assert.deepEqual(sent.miniClockColors, {...STORED.clock.miniClockColors, digits: '', city: '#123456'},
    'a part without its tick gets the usual colour');

  await t.page.locator('nav [data-t="clockSettings"]').click();
  const roles = Object.keys(STORED.clock.miniClockColors);
  const offered = await t.page.$$eval('#clockPreset option', all => all.map(o => o.value).filter(Boolean));
  assert.deepEqual(offered, Object.keys(PRESETS), 'the six ready sets are offered');
  for (const [preset, want] of Object.entries(PRESETS)) {
    await t.page.selectOption('#clockPreset', preset);
    const now = await t.page.evaluate(() => collect().clock);
    assert.equal(now.miniBackground, want[0], preset + ': background');
    assert.deepEqual(roles.map(role => now.miniClockColors[role]), want[1], preset + ': parts');
  }
  const sentSet = (await save(t)).clock;   // the last set, "red", as the panel gets it
  assert.deepEqual([sentSet.miniBackground, roles.map(role => sentSet.miniClockColors[role])], PRESETS.red);
  await t.page.close();
}

// 4b. Colour correction of the panel itself (System tab).
async function checkPanelColours(browser) {
  const t = await openPage(browser, 'update');
  let sent = await save(t);
  assert.deepEqual(sent.display, STORED.display, 'the stored correction is sent back');
  await t.page.selectOption('#colorOrder', 'rgb');
  await t.page.setChecked('#colorInvert', false);
  await t.page.locator('button[onclick="resetColors()"]').click();
  assert.deepEqual(await t.page.$$eval('#rgVal,#ggVal,#bgVal', all => all.map(e => e.textContent)),
    ['100', '100', '100'], 'the numbers next to the sliders follow the reset');
  sent = await save(t);
  assert.deepEqual(sent.display, {colorOrder: 'rgb', invert: false, rGain: 100, gGain: 100, bGain: 100});
  await t.page.close();
}

(async () => {
  const browser = await chromium.launch();
  const districts = await checkDistrictLists(browser);
  await checkDistrictSave(browser);
  await checkBrightness(browser);
  await checkSunNote(browser);
  const shelly = await checkShelly(browser);
  await checkClockFace(browser);
  await checkClockColours(browser);
  await checkPanelColours(browser);
  await browser.close();
  console.log('PASS: panel tabs: ' + districts + ' districts, brightness, ' +
    (shelly ? 'Shelly, ' : '(no Shelly card on this page), ') + 'colours');
})().catch(e => { console.error(e); process.exit(1); });
