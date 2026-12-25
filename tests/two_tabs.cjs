// Offline Chromium check of two windows with the settings page of one panel.
//
// Both windows read the settings, then each saves a change of its own. The
// made-up panel keeps what it has for every key that is not sent, as the
// real one does (Settings.cpp, settingsApplyJson). The test checks that:
//   1. a save keeps what the other window changed meanwhile, on another tab,
//      on the same tab and among the screens in rotation; when both change
//      the same setting, the last save wins;
//   2. settings that belong together (alert region and district) are sent
//      together;
//   3. parts of one group (screen colours, MQTT) changed in two windows
//      both stay;
//   4. while nobody else changed anything, all settings are sent as before,
//      and nothing is taken for a change when the status arrives;
//   5. stored settings that the page would refuse open without an error,
//      and such a page never undoes a change made in another window;
//   6. two saves at the same moment end with the settings of the last one:
//      a known limit, the change of the first one is lost.
//
// Run:  WEBUI_HTML=src/webui.html node tests/two_tabs.cjs
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {chromium} = require('playwright-core');
const html = fs.readFileSync(process.env.WEBUI_HTML || 'src/webui.html', 'utf8');
// Groups of which the panel takes single parts and keeps the others.
const IN_PARTS = ['display', 'auth', 'mqtt'];

// Settings of a panel; `clock` replaces some of its clock part. `reads`
// counts the reads of the settings, `hold` delays the saves (see section 6).
function newPanel(clock = {}) {
  return {writes: [], reads: 0, hold: Promise.resolve(), settings: {mode: 'mini', brightness: 60,
    chip: 'esp8266', rotation: 0, apPassSet: true, hostname: 'kitchen',
    wifi: [{ssid: 'Home', passSet: true}], auth: {user: 'admin', passSet: false},
    display: {colorOrder: 'auto', invert: false, rGain: 100, gGain: 100, bGain: 100},
    mqtt: {enabled: true, host: '192.168.1.10', port: 1883, user: '', passSet: false,
      topic: 'home/panel', discovery: true, widgetTopic: '', commands: false},
    clock: {lang: 'en', tz: 'Europe/Kyiv', tzPosix: 'EET-2EEST,M3.5.0/3,M10.5.0/4', weatherCity: 0,
      miniScreens: 11, miniRotateSec: 15, nightLevel: 5, miniAlertRegion: 31,
      miniDistrict: {key: '', name: ''}, miniPower: {operator: '', group: ''}, ...clock}}};
}

// Keeps the sent keys, as the panel does.
function applySave(panel, sent) {
  panel.writes.push(sent);
  const {clock, ...rest} = structuredClone(sent);
  for (const group of IN_PARTS) {
    if (rest[group]) rest[group] = {...panel.settings[group], ...rest[group]};
  }
  Object.assign(panel.settings, rest);
  Object.assign(panel.settings.clock, clock);
}

// Answers one request of the page as the panel would.
async function answer(route, panel) {
  const req = route.request(), path = new URL(req.url()).pathname;
  if (path === '/') return route.fulfill({contentType: 'text/html; charset=utf-8', body: html});
  if (path === '/api/config' && req.method() === 'GET') {
    panel.reads += 1;
    return route.fulfill({json: panel.settings});
  }
  if (path === '/api/config') {
    await panel.hold;
    applySave(panel, req.postDataJSON());
    return route.fulfill({json: {ok: true, reboot: false}});
  }
  if (path === '/api/status') {
    return route.fulfill({json: {fw: 'USP Mini', mode: 'sta', connected: true, version: '0.6.2',
      miniPowerEnabled: false, miniDiagScreen: true}});
  }
  return route.abort();
}

// Opens a window with the settings page of `panel`.
async function openWindow(browser, panel) {
  const page = await browser.newPage();
  const errors = [];
  page.on('pageerror', e => errors.push(e.message));
  await page.route('**/*', route => answer(route, panel));
  page.setDefaultTimeout(4000);
  await page.goto('http://mock.test/');
  await page.waitForFunction(() => window.configReady && window.fwStatus);
  return {page, errors};
}

const openTwo = (browser, panel) => Promise.all([openWindow(browser, panel), openWindow(browser, panel)]);

// Sets fields by their id (a number, a text or a tick).
function fill(window, fields) {
  return window.page.evaluate(values => {
    for (const [id, value] of Object.entries(values)) {
      const field = document.getElementById(id);
      if (typeof value === 'boolean') field.checked = value; else field.value = value;
    }
  }, fields);
}

// Sets fields, saves and waits until the save has ended.
async function save(window, fields) {
  await fill(window, fields);
  await window.page.evaluate(() => saveAll());
  await window.page.waitForFunction(() => !window.settingsSaving && window.configReady);
  assert.deepEqual(window.errors, []);
}

async function differentSettingsStay(browser) {
  const panel = newPanel(), {settings} = panel;
  const [first, second] = await openTwo(browser, panel);
  await save(first, {brightness: 40, nightLevel: 9, scrWeather: false});
  await save(second, {miniRotateSec: 30, scrDiag: true, hostname: 'office'});
  assert.equal(settings.brightness, 40);
  assert.equal(settings.clock.nightLevel, 9);
  assert.equal(settings.clock.miniRotateSec, 30);
  assert.equal(settings.hostname, 'office');
  // Clock 1, power 8 and diagnostics 8192; weather 2 is off.
  assert.equal(settings.clock.miniScreens, 1 + 8 + 8192);
  assert(!('wifi' in panel.writes[1]), 'an untouched Wi-Fi list was sent');
  // The second window now shows what the first one saved.
  assert.equal(await second.page.inputValue('#brightness'), '40');
  await save(first, {brightness: 70});
  await save(second, {brightness: 20});
  assert.equal(settings.brightness, 20);
}

async function districtGoesWithRegion(browser) {
  const panel = newPanel({miniAlertRegion: 27}), {settings} = panel;
  const [first, second] = await openTwo(browser, panel);
  await save(first, {miniAlertRegion: 31});
  await second.page.evaluate(() => {
    const list = document.getElementById('miniDistrict');
    list.value = list.options[1].value;
  });
  await save(second, {});
  assert.equal(settings.clock.miniAlertRegion, 27);
  assert(settings.clock.miniDistrict.key, 'the district was not saved');
}

async function partsOfAGroupStay(browser) {
  const panel = newPanel(), {settings} = panel;
  const [first, second] = await openTwo(browser, panel);
  // The MQTT tab is left out of some builds.
  const hasMqtt = html.includes('id="mqttTopic"');
  await save(first, {rGain: 80, ...(hasMqtt && {mqttTopic: 'home/one'})});
  await save(second, {bGain: 90, ...(hasMqtt && {mqttPort: 1884})});
  assert.deepEqual(settings.display, {colorOrder: 'auto', invert: false, rGain: 80, gGain: 100, bGain: 90});
  if (hasMqtt) assert.deepEqual([settings.mqtt.topic, settings.mqtt.port], ['home/one', 1884]);
}

async function oneWindowSendsAll(browser) {
  const panel = newPanel(), window = await openWindow(browser, panel);
  assert(await window.page.evaluate(() => JSON.stringify(collect()) === JSON.stringify(formLoaded)),
    'untouched settings look changed');
  await save(window, {brightness: 40});
  const [sent] = panel.writes;
  assert.equal(sent.hostname, 'kitchen');
  assert.deepEqual(sent.wifi, [{ssid: 'Home'}]);
  assert.equal(sent.clock.nightLevel, 5);
}

// "Plan vs actual" without a Shelly is refused on a save, not on opening.
async function refusedStoredSettings(browser) {
  const panel = newPanel({miniPowerLayout: 3}), {settings} = panel;
  const [first, second] = await openTwo(browser, panel);
  assert(await first.page.isVisible('#status'), 'another tab was opened');
  assert.equal(await first.page.textContent('#miniShellyStatus'), '');
  // Nobody else changed anything: the corrected settings are saved.
  await save(first, {miniShellyHost: '192.168.1.20', brightness: 40});
  assert.equal(settings.brightness, 40);
  // The second window cannot tell what was changed in it: it says so.
  await save(second, {miniShellyHost: '192.168.1.21'});
  assert.equal(panel.writes.length, 1, 'the change of the first window was undone');
  assert.match(await second.page.textContent('#toast'), /changed in another window/);
}

async function savesAtTheSameMoment(browser) {
  const panel = newPanel(), {settings} = panel;
  const [first, second] = await openTwo(browser, panel);
  await fill(first, {brightness: 40, nightLevel: 9});
  await fill(second, {brightness: 60, nightLevel: 5, miniRotateSec: 30});
  let release;
  panel.hold = new Promise(resolve => { release = resolve; });
  panel.reads = 0;
  // Both windows read the settings before either of them has saved.
  for (const {page} of [first, second]) await page.evaluate(() => { saveAll(); });
  while (panel.reads < 2) await first.page.waitForTimeout(20);
  release();
  for (const {page} of [first, second]) await page.waitForFunction(() => !window.settingsSaving);
  assert.equal(panel.writes.length, 2);
  const last = panel.writes[1];
  assert.deepEqual([settings.brightness, settings.clock.nightLevel, settings.clock.miniRotateSec],
    [last.brightness, last.clock.nightLevel, last.clock.miniRotateSec]);
}

async function main() {
  const browser = await chromium.launch();
  try {
    await differentSettingsStay(browser);
    await districtGoesWithRegion(browser);
    await partsOfAGroupStay(browser);
    await oneWindowSendsAll(browser);
    if (html.includes('id="miniShellyHost"')) await refusedStoredSettings(browser);
    await savesAtTheSameMoment(browser);
  } finally {
    await browser.close();
  }
  console.log('two tabs: ok');
}

main().catch(error => { console.error(error); process.exit(1); });
