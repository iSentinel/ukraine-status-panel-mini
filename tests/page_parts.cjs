// Offline Chromium test of the parts of the settings page that a build can
// leave out (docs/WEB_PAGE_PARTS.md): fuel prices, world clocks, Shelly, MQTT
// and the outage schedule with SvitloBot.
//
// Run on the full page and on a page without those parts:
//   python3 tools/run_web_tests.py
//   python3 tools/run_web_tests.py --off-all
// or alone: WEBUI_HTML=src/webui.html node tests/page_parts.cjs
//
// The panel is made up by this test: it has a fuel list, a world clock, a
// Shelly meter, the "plan vs actual" power layout and SvitloBot "by Shelly"
// stored, and reports none of these features in its status (like a build
// without them). "Save settings" must then:
//   - with a part on the page: send the stored value back unchanged;
//   - with a part left out of the page: not send its key at all, so the
//     panel keeps the stored value for a later build that has the feature;
//   - keep every stored screen bit (also fuel, 512, whose switch is in the
//     fuel card) and the stored screen order in both cases;
//   - send the power layout "plan vs actual" and SvitloBot "by Shelly"
//     unchanged, also when the Shelly card they depend on is left out;
//     a page without the Power and SvitloBot tabs sends none of the power
//     keys, so the panel keeps them for a later build with the schedule;
//   - work without a page error and without a refusal of the form.
// Then the panel's status goes through: with fuel prices (also old ones),
// no answer, and normal again. On every page this must cause no page
// error; on a page without the fuel part the generator calculator (its
// fields and its code) must not be there at all.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {chromium} = require('playwright-core');
const html = fs.readFileSync(process.env.WEBUI_HTML, 'utf8');

// Each part: an element id that only that part has, the settings key it
// owns and the value the made-up panel has stored.
const PARTS = [
  {id: 'miniFuelCard', key: 'miniFuel', stored: 5},
  {id: 'worldClockCard', key: 'worldClocks',
   stored: [{tz: 'Europe/London', tzPosix: 'GMT0BST,M3.5.0/1,M10.5.0', label: 'London'}]},
  {id: 'miniShellyCard', key: 'miniShelly', stored: {host: '192.168.1.50', type: 1, phase: 0}},
  {id: 'mapSettings', key: 'miniMap', stored: {views: 3, kinds: true, region: 22, occupied: true}},
  {id: 'miniPowerOperator', key: 'miniPower', stored: {operator: 'dtek-kem', group: '1.1'}},
];
// Power screen look and SvitloBot: sent back on a page with the Power tab,
// not sent at all on a page without it (USP_MINI_POWER 0).
const POWER_LOOK = {miniPowerLayout: 3, miniPowerLargeCells: true, miniPowerShowProgress: false,
  miniPowerShowNote: true};
// clock, weather, voltage, fuel, world, F1, home server (hidden: no miniWidgets)
const SCREENS = 1 | 2 | 16 | 512 | 2048 | 4096 | 32768;
const ORDER = [0, 11, 1, 10, 3, 5, 6, 7, 4, 8, 9, 13, 12, 15];
const SVITLOBOT = {mode: 2, offSec: 120, host: ''};
// MQTT settings are not inside "clock" and the page never gets the password.
const MQTT = {enabled: true, host: '192.168.1.10', port: 1883, user: 'panel', topic: 'home/panel',
  discovery: true, passSet: true, widgetTopic: 'home/ups', commands: false};

// Settings of the made-up panel.
function storedConfig() {
  const clock = {lang: 'en', miniScreens: SCREENS, miniRotateSec: 15,
    miniCurrency: {source: 0, list: 3, crypto: 7}, ...POWER_LOOK,
    miniScreenOrder: ORDER, miniSvitlobot: {...SVITLOBOT, keySet: true}};
  for (const part of PARTS) clock[part.key] = structuredClone(part.stored);
  return {mode: 'mini', brightness: 60, chip: 'esp32', rotation: 0, apPassSet: true, clock,
    mqtt: structuredClone(MQTT)};
}

// Opens the page against the made-up panel; every settings write is kept.
// Answers of /api/status, changed by the test: a panel that reports no
// optional feature, then one with fuel prices (one chain old), then none.
const PLAIN_STATUS = {fw: 'USP Mini', mode: 'sta', connected: true, version: '0.6.1',
  miniPowerEnabled: true};
const FUEL_STATUS = {...PLAIN_STATUS, miniFuelError: '', miniFuelTime: 1797400000,
  miniFuelChains: 2, miniFuelPrices: {wog: {a95: 5899, dp: 5499}, okko: {a95: 6099, old: true}}};
// A panel that reports MQTT, also to a page built without the MQTT tab.
const MQTT_STATUS = {...PLAIN_STATUS, mqtt: 'waiting', mqttError: 'broker not reachable',
  mqttConnects: 2, mqttSent: 14, mqttAgeSec: 75, mqttOpenMaxMs: 180,
  mqttListen: 'asking', mqttHeard: 0, mqttHeardAgeSec: -1, mqttHeardError: ''};
let statusReply = PLAIN_STATUS;   // null: the panel does not answer

async function openPanel(browser) {
  const page = await browser.newPage();
  const errors = [], writes = [], state = storedConfig();
  page.on('pageerror', e => errors.push(e.message));
  await page.route('**/*', async route => {
    const req = route.request(), path = new URL(req.url()).pathname;
    if (path === '/') return route.fulfill({contentType: 'text/html; charset=utf-8', body: html});
    if (path === '/api/config') {
      if (req.method() === 'GET') return route.fulfill({json: state});
      writes.push(req.postDataJSON());
      return route.fulfill({json: {ok: true, reboot: false}});
    }
    if (path === '/api/status') {
      return statusReply ? route.fulfill({json: statusReply}) : route.fulfill({status: 503});
    }
    return route.abort();
  });
  page.setDefaultTimeout(4000);
  await page.goto('http://mock.test/');
  await page.waitForFunction(() => window.configReady);
  return {page, writes, errors};
}

// Status with fuel prices, no answer, plain status: no page error. Without
// the fuel part the calculator's fields and functions are not on the page.
async function statusTransitions(page, errors) {
  const fuelPart = html.includes('id="miniFuelCard"');
  for (const reply of [FUEL_STATUS, null, PLAIN_STATUS, MQTT_STATUS, FUEL_STATUS]) {
    statusReply = reply;
    await page.evaluate(() => loadStatus().catch(() => {}));
    // An error while the status is shown is caught by the page, which
    // then says the panel is unavailable: so check what it shows.
    const shown = await page.evaluate(() => document.getElementById('hi').textContent);
    assert.equal(shown === 'Panel unavailable', reply === null,
      `status ${reply ? 'answer' : 'no answer'} shown as "${shown}"`);
  }
  assert.deepEqual(errors, []);
  const mqtt = await page.evaluate(() => ({
    fields: ['navMqtt', 'mqttSettings', 'mqttEnabled', 'mqttPass']
      .filter(id => document.getElementById(id)).length,
    code: ['mqttFeature', 'mqttLoad', 'mqttSettings']
      .filter(name => typeof window[name] === 'function').length,
  }));
  const mqttPart = html.includes('id="mqttCard"');
  assert.deepEqual(mqtt, mqttPart ? {fields: 4, code: 3} : {fields: 0, code: 0});
  console.log('PASS status with MQTT values: no page error;',
    mqttPart ? 'MQTT tab on the page' : 'no MQTT tab or code on the page');
  const calculator = await page.evaluate(() => ({
    fields: ['genCalc', 'genLph', 'genHours', 'genFuel', 'genCost']
      .filter(id => document.getElementById(id)).length,
    code: ['generatorShow', 'generatorCosts', 'generatorLoad']
      .filter(name => typeof window[name] === 'function').length,
  }));
  assert.deepEqual(calculator, fuelPart ? {fields: 5, code: 3} : {fields: 0, code: 0});
  console.log('PASS status with fuel prices, no answer and plain: no page error;',
    fuelPart ? 'calculator on the page' : 'no calculator on the page');
}

(async () => {
  const browser = await chromium.launch({headless: true});
  try {
    const {page, writes, errors} = await openPanel(browser);
    await page.locator('#saveSettings').click();
    await page.waitForFunction(() => !document.getElementById('saveSettings').disabled);
    assert.deepEqual(errors, []);
    assert.equal(writes.length, 1, 'the settings were not saved');
    const sent = writes[0].clock;
    for (const part of PARTS) {
      if (html.includes(`id="${part.id}"`)) {
        assert.deepEqual(sent[part.key], part.stored, part.key);
        console.log('PASS', part.key, 'on the page: stored value sent back');
      } else {
        assert.equal(part.key in sent, false, part.key);
        console.log('PASS', part.key, 'left out of the page: not sent');
      }
    }
    if (html.includes('id="mqttCard"')) {
      const {passSet, ...kept} = MQTT;
      // Without the Home server topic field and the commands box (the same
      // part): those keys are not sent at all.
      if (!html.includes('id="mqttWidgetTopic"')) {
        delete kept.widgetTopic;
        delete kept.commands;
      }
      assert.deepEqual(writes[0].mqtt, kept, 'mqtt');
      console.log('PASS mqtt on the page: stored value sent back, no password');
    } else {
      assert.equal('mqtt' in writes[0], false, 'mqtt');
      console.log('PASS mqtt left out of the page: not sent');
    }
    assert.equal(sent.miniScreens, SCREENS, 'stored screens changed');
    assert.deepEqual(sent.miniScreenOrder, [...ORDER, 2, 14], 'stored screen order changed');
    console.log('PASS screen switches and order kept');
    if (html.includes('id="powerSettings"')) {
      for (const [key, value] of Object.entries(POWER_LOOK)) assert.equal(sent[key], value, key);
      assert.deepEqual(sent.miniSvitlobot, SVITLOBOT);
      console.log('PASS plan vs actual and SvitloBot by Shelly kept');
    } else {
      for (const key of [...Object.keys(POWER_LOOK), 'miniSvitlobot']) {
        assert.equal(key in sent, false, key);
      }
      console.log('PASS power look and SvitloBot left out of the page: not sent');
    }
    await statusTransitions(page, errors);
    await page.close();
  } finally {
    await browser.close();
  }
})().catch(e => { console.error(e); process.exitCode = 1; });
