// Offline Chromium check of two windows with the settings page of one panel.
//
// Both windows read the settings, then each saves a change of its own. The
// made-up panel keeps what it has for every key that is not sent, as the
// real one does (Settings.cpp, settingsApplyJson). The test checks that:
//   1. a save keeps what the other window changed meanwhile, on another tab,
//      on the same tab and among the screens in rotation;
//   2. settings that belong together (alert region and district) are sent
//      together;
//   3. when both change the same setting, the last save wins;
//   4. while nobody else changed anything, all settings are sent as before;
//   5. stored settings that the page would refuse open without an error, and
//      nothing is taken for a change when the status arrives.
//
// Run:  WEBUI_HTML=src/webui.html node tests/two_tabs.cjs
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {chromium} = require('playwright-core');
const html = fs.readFileSync(process.env.WEBUI_HTML || 'src/webui.html', 'utf8');

// Settings of a panel; `clock` replaces some of its clock part.
function newPanel(clock = {}) {
  return {writes: [], settings: {mode: 'mini', brightness: 60, chip: 'esp8266', rotation: 0,
    apPassSet: true, hostname: 'kitchen', wifi: [{ssid: 'Home', passSet: true}],
    auth: {user: 'admin', passSet: false},
    clock: {lang: 'en', tz: 'Europe/Kyiv', tzPosix: 'EET-2EEST,M3.5.0/3,M10.5.0/4', weatherCity: 0,
      miniScreens: 11, miniRotateSec: 15, nightLevel: 5, miniAlertRegion: 31,
      miniDistrict: {key: '', name: ''}, miniPower: {operator: '', group: ''}, ...clock}}};
}

// Keeps the sent keys, as the panel does.
function applySave(panel, sent) {
  panel.writes.push(sent);
  const {clock, ...rest} = structuredClone(sent);
  Object.assign(panel.settings, rest);
  Object.assign(panel.settings.clock, clock);
}

// Opens a window with the settings page of `panel`.
async function openWindow(browser, panel) {
  const page = await browser.newPage();
  const errors = [];
  page.on('pageerror', e => errors.push(e.message));
  await page.route('**/*', route => {
    const req = route.request(), path = new URL(req.url()).pathname;
    if (path === '/') return route.fulfill({contentType: 'text/html; charset=utf-8', body: html});
    if (path === '/api/config' && req.method() === 'GET') return route.fulfill({json: panel.settings});
    if (path === '/api/config') {
      applySave(panel, req.postDataJSON());
      return route.fulfill({json: {ok: true, reboot: false}});
    }
    if (path === '/api/status') {
      return route.fulfill({json: {fw: 'USP Mini', mode: 'sta', connected: true, version: '0.6.2',
        miniPowerEnabled: false, miniDiagScreen: true}});
    }
    return route.abort();
  });
  page.setDefaultTimeout(4000);
  await page.goto('http://mock.test/');
  await page.waitForFunction(() => window.configReady && window.fwStatus);
  return {page, errors};
}

// Sets fields by their id (a number, a text or a tick) and saves.
async function save(window, fields) {
  await window.page.evaluate(values => {
    for (const [id, value] of Object.entries(values)) {
      const field = document.getElementById(id);
      if (typeof value === 'boolean') field.checked = value; else field.value = value;
    }
    return saveAll();
  }, fields);
  await window.page.waitForFunction(() => !window.settingsSaving && window.configReady);
  assert.deepEqual(window.errors, []);
}

async function main() {
  const browser = await chromium.launch();
  try {
    // 1. Different settings of both windows stay.
    let panel = newPanel();
    let first = await openWindow(browser, panel), second = await openWindow(browser, panel);
    await save(first, {brightness: 40, nightLevel: 9, scrWeather: false});
    await save(second, {miniRotateSec: 30, scrDiag: true, hostname: 'office'});
    let {settings} = panel;
    assert.equal(settings.brightness, 40);
    assert.equal(settings.clock.nightLevel, 9);
    assert.equal(settings.clock.miniRotateSec, 30);
    assert.equal(settings.hostname, 'office');
    // Clock 1, power 8 and diagnostics 8192; weather 2 is off.
    assert.equal(settings.clock.miniScreens, 1 + 8 + 8192);
    assert(!('wifi' in panel.writes[1]), 'an untouched Wi-Fi list was sent');
    // The second window now shows what the first one saved.
    assert.equal(await second.page.inputValue('#brightness'), '40');

    // 3. The same setting: the last save wins.
    await save(first, {brightness: 70});
    await save(second, {brightness: 20});
    assert.equal(settings.brightness, 20);
    await first.page.close();
    await second.page.close();

    // 2. A district belongs to its region.
    panel = newPanel({miniAlertRegion: 27});
    first = await openWindow(browser, panel);
    second = await openWindow(browser, panel);
    await save(first, {miniAlertRegion: 31});
    await second.page.evaluate(() => {
      const list = document.getElementById('miniDistrict');
      list.value = list.options[1].value;
    });
    await save(second, {});
    ({settings} = panel);
    assert.equal(settings.clock.miniAlertRegion, 27);
    assert(settings.clock.miniDistrict.key, 'the district was not saved');
    await first.page.close();
    await second.page.close();

    // 4. One window alone: everything is sent.
    panel = newPanel();
    first = await openWindow(browser, panel);
    await save(first, {brightness: 40});
    const [sent] = panel.writes;
    assert.equal(sent.hostname, 'kitchen');
    assert.deepEqual(sent.wifi, [{ssid: 'Home'}]);
    assert.equal(sent.clock.nightLevel, 5);
    await first.page.close();

    // 5. "Plan vs actual" without a Shelly is refused on a save, not on
    // opening the page; and nothing looks changed after opening it.
    if (html.includes('id="miniShellyHost"')) {
      first = await openWindow(browser, newPanel({miniPowerLayout: 3}));
      assert(await first.page.isVisible('#status'), 'another tab was opened');
      assert.equal(await first.page.textContent('#miniShellyStatus'), '');
      assert.deepEqual(first.errors, []);
      await first.page.close();
    }
    first = await openWindow(browser, newPanel());
    assert(await first.page.evaluate(() => JSON.stringify(collect()) === JSON.stringify(formLoaded)),
      'untouched settings look changed');
  } finally {
    await browser.close();
  }
  console.log('two tabs: ok');
}

main().catch(error => { console.error(error); process.exit(1); });
