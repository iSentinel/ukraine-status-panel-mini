// Offline Chromium test of the MQTT tab of the settings page.
//
// Needs: USP_MINI_MQTT
//
// Run: WEBUI_HTML=src/webui.html node tests/mqtt_settings.cjs
//
// The panel is made up by this test, so no panel, no broker and no network
// are needed. The test checks that:
//   1. a firmware without MQTT (no "mqtt" in the settings) shows no MQTT
//      tab and sends no "mqtt" object on a save;
//   2. the saved MQTT settings are shown, and the stored password is never
//      put into the page;
//   3. a save with an untouched password field sends no password, so the
//      panel keeps the stored one;
//   4. a typed password is sent; "Remove the stored password" sends
//      "removePass" instead;
//   5. a wrong broker address (also a name: the panel takes only an IPv4
//      address), port or topic is refused in the page, with a note in the
//      page language, and nothing is sent;
//   6. switching the report on without a broker address is refused;
//   7. the Status tab shows the MQTT line only while the report is on;
//   8. the topic for the Home server screen (issue 108) is shown, sent
//      and checked like the other topic, and its status line is shown
//      while the panel listens; on a page without that field (builds with
//      -D USP_MINI_MQTT_WIDGETS=0) the key is not sent at all, so the
//      panel keeps the stored topic;
//   9. the "commands" box (issue 108, phase 4) is off for settings
//      without the key, is sent as true or false, and the status line of
//      the command topic is shown while the panel listens there; on a page
//      without the box the key is not sent.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {chromium} = require('playwright-core');
const html = fs.readFileSync(process.env.WEBUI_HTML, 'utf8');
// The page has the field for the Home server topic (not cut out).
const widgetField = html.includes('id="mqttWidgetTopic"');

// MQTT settings as the panel sends them: the password is never in them.
const SAVED = {enabled: true, host: '192.168.1.10', port: 1884, user: 'panel',
  passSet: true, topic: 'home/panel_1', discovery: false, widgetTopic: 'home/ups'};

// Notes of the page for a refused value, by page language.
const NOTE = {
  en: {host: 'Enter the broker address', port: 'Invalid port',
    topic: 'Invalid topic'},
  uk: {host: 'Введіть адресу брокера', port: 'Невірний порт',
    topic: 'Невірна тема'},
  ru: {host: 'Введите адрес брокера', port: 'Неверный порт',
    topic: 'Неверная тема'},
};

// Opens the page against a made-up panel. `mqtt` is the saved "mqtt"
// object (undefined: a firmware without MQTT), `status` extra status keys.
// Returns the page, the list of settings writes and the page errors.
async function openPanel(browser, lang, mqtt, status = {}) {
  const page = await browser.newPage({viewport: {width: 900, height: 900}});
  const errors = [];
  const writes = [];
  const state = {mode: 'mini', brightness: 60, chip: 'esp8266', rotation: 0,
    apPassSet: true, hostname: '', effectiveHostname: 'usp-ultra-d85812',
    clock: {lang, miniScreens: 123, miniRotateSec: 5}};
  if (mqtt) state.mqtt = mqtt;
  page.on('pageerror', (e) => errors.push(e.message));
  await page.route('**/*', async (route) => {
    const req = route.request();
    const path = new URL(req.url()).pathname;
    if (path === '/') {
      return route.fulfill({contentType: 'text/html; charset=utf-8',
        body: html});
    }
    if (path === '/api/config') {
      if (req.method() === 'GET') return route.fulfill({json: state});
      writes.push(req.postDataJSON());
      return route.fulfill({json: {ok: true, reboot: false}});
    }
    if (path === '/api/status') {
      return route.fulfill({json: Object.assign({fw: 'USP Mini', mode: 'sta',
        connected: true, version: '0.6.1-dev'}, status)});
    }
    return route.abort();
  });
  page.setDefaultTimeout(4000);
  await page.goto('http://mock.test/');
  await page.waitForFunction(() => window.configReady);
  return {page, writes, errors};
}

// Presses "Save settings" and waits until the page is ready again.
async function save(page) {
  await page.evaluate(() => saveAll());
  await page.waitForFunction(
    () => !settingsSaving && !document.getElementById('saveSettings').disabled);
}

// 1. A firmware without MQTT: no tab, no "mqtt" in the save.
async function checkNotBuilt(browser) {
  const {page, writes, errors} = await openPanel(browser, 'en', undefined);
  assert.equal(await page.locator('#navMqtt').isHidden(), true, 'tab hidden');
  await save(page);
  assert.equal(writes.length, 1);
  assert.equal('mqtt' in writes[0], false, 'no mqtt object sent');
  assert.deepEqual(errors, []);
  await page.close();
}

// 2-4. Saved settings are shown; the password rules of a save.
async function checkPassword(browser) {
  const {page, writes, errors} = await openPanel(browser, 'en', SAVED);
  await page.locator('#navMqtt').click();
  assert.equal(await page.locator('#mqttHost').inputValue(), '192.168.1.10');
  assert.equal(await page.locator('#mqttPort').inputValue(), '1884');
  assert.equal(await page.locator('#mqttTopic').inputValue(), 'home/panel_1');
  assert.equal(await page.locator('#mqttDiscovery').isChecked(), false);
  assert.equal(await page.locator('#mqttPass').inputValue(), '', 'no password in the page');
  await save(page);
  const sent = {enabled: true, host: '192.168.1.10', port: 1884, user: 'panel',
    topic: 'home/panel_1', discovery: false};
  if (widgetField) Object.assign(sent, {widgetTopic: 'home/ups', commands: false});
  assert.deepEqual(writes[0].mqtt, sent);
  await page.locator('#mqttPass').fill('secret');
  await save(page);
  assert.equal(writes[1].mqtt.pass, 'secret', 'typed password sent');
  assert.equal('removePass' in writes[1].mqtt, false);
  await page.locator('#mqttRemovePass').check();
  await save(page);
  assert.equal(writes[2].mqtt.removePass, true, 'removal sent');
  assert.equal('pass' in writes[2].mqtt, false);
  assert.deepEqual(errors, []);
  await page.close();
}

// 5-6. Wrong values are refused in the page and nothing is sent.
async function checkRefused(browser, lang) {
  const {page, writes, errors} = await openPanel(browser, lang, SAVED);
  const cases = [
    ['#mqttHost', 'mqtt://192.168.1.10', NOTE[lang].host],
    ['#mqttHost', 'homeassistant.local', NOTE[lang].host],
    ['#mqttHost', '192.168.1.256', NOTE[lang].host],
    ['#mqttHost', '', NOTE[lang].host],
    ['#mqttPort', '70000', NOTE[lang].port],
    ['#mqttTopic', 'home/#', NOTE[lang].topic],
    ['#mqttTopic', '/home', NOTE[lang].topic],
  ];
  if (widgetField) {
    cases.push(['#mqttWidgetTopic', 'home/+/ups', NOTE[lang].topic],
        ['#mqttWidgetTopic', 'home/ups/', NOTE[lang].topic]);
  }
  for (const [field, value, note] of cases) {
    const before = await page.locator(field).inputValue();
    await page.locator(field).evaluate((e, v) => { e.value = v; }, value);
    await page.evaluate(() => saveAll());
    const shown = await page.locator('#mqttStatus').textContent();
    assert.ok(shown.includes(note), lang + ' ' + field + '=' + value + ': ' + shown);
    await page.locator(field).evaluate((e, v) => { e.value = v; }, before);
  }
  assert.equal(writes.length, 0, 'nothing sent for refused values');
  assert.deepEqual(errors, []);
  await page.close();
}

// 7. The Status tab: an MQTT line only while the report is on.
async function checkStatus(browser) {
  const on = await openPanel(browser, 'en', SAVED,
    {mqtt: 'waiting', mqttError: 'broker not reachable', mqttSent: 0});
  await on.page.waitForFunction(
    () => document.getElementById('status').textContent.includes('broker not reachable'));
  await on.page.close();
  const off = await openPanel(browser, 'en', SAVED, {mqtt: 'off', mqttError: ''});
  await off.page.waitForFunction(
    () => document.getElementById('status').textContent.includes('0.6.1-dev'));
  const text = await off.page.locator('#status').textContent();
  assert.equal(text.includes('MQTT'), false, 'no MQTT line while off');
  await off.page.close();
}

// 8. The Home server topic: shown, changed, cleared; its status line.
async function checkWidgetTopic(browser) {
  const {page, writes, errors} = await openPanel(browser, 'en', SAVED,
    {mqtt: 'online', mqttListen: 'on', mqttHeard: 3,
      mqttHeardError: 'old retained message skipped, send a new one'});
  await page.locator('#navMqtt').click();
  if (!widgetField) {
    await save(page);
    assert.equal('widgetTopic' in writes[0].mqtt, false, 'no field: stored topic kept');
    assert.deepEqual(errors, []);
    await page.close();
    return;
  }
  assert.equal(await page.locator('#mqttWidgetTopic').inputValue(), 'home/ups');
  await page.locator('#mqttWidgetTopic').fill('  lab/server_1 ');
  await save(page);
  assert.equal(writes[0].mqtt.widgetTopic, 'lab/server_1', 'trimmed topic sent');
  await page.locator('#mqttWidgetTopic').fill('');
  await save(page);
  assert.equal(writes[1].mqtt.widgetTopic, '', 'empty: no values over MQTT');
  await page.waitForFunction(
    () => document.getElementById('status').textContent.includes('received 3'));
  const text = await page.locator('#status').textContent();
  assert.ok(text.includes('old retained message skipped'), text);
  assert.deepEqual(errors, []);
  await page.close();
}

// 9. The commands box and the status line of the command topic.
async function checkCommands(browser) {
  const {page, writes, errors} = await openPanel(browser, 'en', {...SAVED, commands: true},
    {mqtt: 'online', mqttCommands: 'refused', mqttCommandsHeard: 0});
  await page.locator('#navMqtt').click();
  if (!widgetField) {
    await save(page);
    assert.equal('commands' in writes[0].mqtt, false, 'no box: stored value kept');
    assert.deepEqual(errors, []);
    await page.close();
    return;
  }
  assert.equal(await page.locator('#mqttCommands').isChecked(), true);
  await page.locator('#mqttCommands').uncheck();
  await save(page);
  assert.equal(writes[0].mqtt.commands, false, 'unchecked: false sent');
  await page.waitForFunction(
    () => document.getElementById('status').textContent.includes('MQTT commands'));
  const text = await page.locator('#status').textContent();
  assert.ok(text.includes('refused'), text);
  assert.deepEqual(errors, []);
  await page.close();
}

(async () => {
  const browser = await chromium.launch({headless: true});
  try {
    await checkNotBuilt(browser);
    await checkPassword(browser);
    for (const lang of ['en', 'uk', 'ru']) await checkRefused(browser, lang);
    await checkStatus(browser);
    await checkWidgetTopic(browser);
    await checkCommands(browser);
    console.log('PASS: MQTT tab');
  } finally {
    await browser.close();
  }
})().catch((e) => {
  console.error(e);
  process.exitCode = 1;
});
