// Offline Chromium test of the event history card (Status tab, F13).
// Needs: USP_MINI_HISTORY
// Point WEBUI_HTML at src/webui.html:
//   WEBUI_HTML=src/webui.html node tests/event_history.cjs
//
// Checks that:
//  - the switch is off on a panel that does not have the setting yet, and
//    "Save settings" sends it;
//  - both files are read part by part, the older one first;
//  - time that the panel did not see is never shown as a state;
//  - a short pause (a restart) does not split one event into two;
//  - a damaged record is left out;
//  - the CSV file has every record;
//  - losses of the Wi-Fi and the exact cause of a start are shown, and they
//    make no hole in the time with power;
//  - the history is deleted only after "yes", and a failure is told;
//  - a panel that does not answer gives a message, not an endless wait.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {chromium} = require('playwright-core');
const html = fs.readFileSync(process.env.WEBUI_HTML, 'utf8');
const START = 1, CHANGE = 2, CHECK = 3, STOP = 4, WIFI_LOST = 5, WIFI_BACK = 6;
const ON = 1, OFF = 2, CLEAR = 1 << 2, ALERT = 2 << 2, SHELLY = 1 << 4;
const MIN = 60, HOUR = 3600;
const T0 = 1798000000;   // some moment in December 2026
const HOLD = 3900;       // kEventHoldSec in src/MiniEventLog.h

// One record as it is in the panel's file (EventRecord in MiniEventLog.h).
function record(at, kind, state, detail = 0) {
  const bytes = Buffer.alloc(8);
  bytes.writeUInt32LE(at, 0);
  bytes[4] = kind; bytes[5] = state; bytes[6] = detail;
  let crc = 255;
  for (let i = 0; i < 7; i++) {
    crc ^= bytes[i];
    for (let bit = 0; bit < 8; bit++) crc = (crc & 128 ? crc << 1 ^ 7 : crc << 1) & 255;
  }
  bytes[7] = crc;
  return bytes;
}

// The same record and number are in tests/test_event_log.cpp, so the panel and
// this test agree on the check byte.
assert.equal(record(0x04030201, CHANGE, 0x15)[7], 0xF7);

// Open the page of a panel. `panel` has the settings, the two files and what
// the page asked for.
async function openPage(browser, panel) {
  const page = await browser.newPage({viewport: {width: 900, height: 880}});
  panel.asked = []; panel.writes = [];
  page.on('pageerror', e => { throw e; });
  await page.route('**/*', async route => {
    const req = route.request(), url = new URL(req.url());
    if (url.pathname === '/') return route.fulfill({contentType: 'text/html; charset=utf-8', body: html});
    if (url.pathname === '/api/config') {
      if (req.method() === 'GET')
        return route.fulfill({json: {mode: 'mini', brightness: 60, chip: 'esp8266', rotation: 0, apPassSet: true, clock: {lang: 'en', miniScreens: 3, ...panel.clock}}});
      panel.writes.push(req.postDataJSON());
      return route.fulfill({json: {ok: true, reboot: false}});
    }
    if (url.pathname === '/api/status')
      return route.fulfill({json: {fw: 'USP Mini', mode: 'sta', connected: true, version: '0.6.1', ...panel.status}});
    if (url.pathname === '/api/history') {
      const file = url.searchParams.get('file'), from = Number(url.searchParams.get('from'));
      panel.asked.push(file + from);
      if (panel.broken) return route.abort();
      return route.fulfill({contentType: 'application/octet-stream',
        body: (panel[file] || Buffer.alloc(0)).subarray(from * 8, from * 8 + 2048)});
    }
    if (url.pathname === '/api/history/clear') {
      if (panel.keeps) return route.fulfill({status: 500, json: {ok: false, error: 'History not deleted'}});
      panel.cleared = (panel.cleared || 0) + 1;
      return route.fulfill({json: {ok: true}});
    }
    return route.abort();
  });
  page.setDefaultTimeout(4000);
  await page.goto('http://mock.test/');
  await page.waitForFunction(() => window.configReady);
  return page;
}

// Press "Show" and return the rows of the table as lists of texts.
async function show(page) {
  await page.evaluate(() => historyShow());
  return page.$$eval('#historyTable tr', rows => rows.map(r => [...r.cells].map(c => c.textContent)));
}

// The setting: off without the key, sent by "Save settings".
async function testSwitch(browser) {
  const panel = {clock: {tz: 'Europe/Kyiv'}, status: {miniHistoryFails: 2}};
  const page = await openPage(browser, panel);
  assert.equal(await page.locator('#miniHistory').isChecked(), false);
  await page.waitForFunction(() => document.getElementById('historyFails').textContent);
  await page.locator('#miniHistory').evaluate(e => { e.checked = true; });
  await page.locator('#saveSettings').click();
  await page.waitForFunction(() => !document.getElementById('saveSettings').disabled);
  assert.equal(panel.writes.at(-1).clock.miniHistory, true);
  assert.deepEqual(await show(page), []);
  assert.match(await page.locator('#historyNote').textContent(), /No records yet/);
  await page.close();
}

// A day with a power cut, an alert, a restart and hours without a panel.
async function testEvents(browser) {
  const damaged = record(T0 + 20 * MIN, CHANGE, OFF | ALERT);
  damaged[5] ^= 1;
  const cut = T0 + 30 * MIN, back = cut + 45 * MIN, boot = back + 20 * MIN;
  const lost = boot + MIN, again = lost + 5 * HOUR;
  const panel = {
    clock: {tz: 'Europe/Kyiv'}, status: {},
    old: Buffer.concat([
      record(T0, START, 0, 1), record(T0 + 10, CHECK, ON | CLEAR | SHELLY), damaged,
      record(cut, CHANGE, OFF | CLEAR | SHELLY)]),
    new: Buffer.concat([
      record(cut + 15 * MIN, CHANGE, OFF | ALERT | SHELLY),
      record(back, CHANGE, ON | ALERT | SHELLY),
      // a restart from the web page: a minute without records
      record(boot, STOP, ON | ALERT | SHELLY), record(boot + 20, START, 0, 0),
      record(lost, CHECK, ON | ALERT | SHELLY),
      // then the panel lost its own power for five hours
      record(again, START, 0, 1), record(again + 10, CHECK, ON | CLEAR | SHELLY),
      record(again + 10 + 10 * MIN, CHANGE, OFF | CLEAR | SHELLY)])
  };
  const page = await openPage(browser, panel);
  const spans = await page.evaluate(now => historyRead().then(r => historySpans(r, now)), again + 3 * HOUR);
  assert.deepEqual(panel.asked, ['old0', 'new0'], 'a file shorter than a part needs one request');
  assert.ok(!spans.some(s => s.from >= lost && s.from < again), 'nothing is known up to a start');
  assert.equal(spans.at(-1).to, again + 10 + 10 * MIN + HOLD, 'the last state holds 65 minutes, not for ever');

  const rows = await show(page);
  const texts = rows.map(r => r[1]);
  assert.deepEqual(texts.filter(t => /ower on/.test(t)).length, 3, texts.join('; '));
  const power = rows.filter(r => r[1] === 'No power');
  assert.deepEqual(power.map(r => r[2]), ['1:05', '0:45']);
  assert.deepEqual(rows.filter(r => r[1] === 'Alert').map(r => r[2]), ['0:50'], 'a restart does not split an alert');
  assert.equal(texts.filter(t => /Panel got power/.test(t)).length, 2);
  assert.equal(texts.filter(t => /Panel restarted/.test(t)).length, 1);
  // 1798000000 is 23.12.2026 04:26:40 UTC, 06:26 in Kyiv in winter.
  assert.match(rows.at(-1)[0], /23\.12.*06:26/);

  const csv = (await page.evaluate(() => historyRead().then(historyTable))).trim().split('\r\n');
  assert.equal(csv.length, 1 + 11, 'a line for each whole record');
  assert.equal(csv[0], 'time_utc,unix,record,power,alert,power_source,start,start_cause,wifi_reason,wifi_losses_counted');
  assert.equal(csv[1], '2026-12-23T04:26:40Z,1798000000,start,unknown,unknown,,power on,,,');
  assert.match(csv[3], /,change,off,clear,shelly,,,,$/);
  await page.close();
}

// Losses of the Wi-Fi and the exact causes, next to records of 0.7.0.
async function testWifi(browser) {
  const calm = ON | CLEAR | SHELLY;
  const panel = {clock: {tz: 'Europe/Kyiv'}, status: {}, new: Buffer.concat([
    record(T0, START, 0, 0), record(T0 + 10, CHECK, calm),            // 0.7.0
    record(T0 + HOUR, START, 0, 16 + 2), record(T0 + HOUR, CHECK, calm),
    record(T0 + HOUR + 100, WIFI_LOST, calm, 200), record(T0 + HOUR + 142, WIFI_BACK, calm),
    record(T0 + HOUR + 200, WIFI_LOST, calm, 201), record(T0 + HOUR + 800, WIFI_BACK, calm),
    record(T0 + 2 * HOUR, CHECK, calm, 7),
    record(T0 + 2 * HOUR + 60, WIFI_LOST, calm, 4),                   // ended by a restart
    record(T0 + 2 * HOUR + 300, START, 0, 16 + 13), record(T0 + 2 * HOUR + 300, CHECK, calm),
    record(T0 + 2 * HOUR + 400, WIFI_BACK, calm),                     // its beginning was lost
    record(T0 + 2 * HOUR + 500, START, 0, 200)])};                    // of a newer firmware
  const page = await openPage(browser, panel);
  const rows = (await show(page)).reverse().map(r => r.slice(1).join('|'));
  assert.deepEqual(rows.filter(r => !/^(Power on|All clear)/.test(r)), [
    'Panel restarted|', 'Panel started: The supply voltage dropped|',
    'No Wi-Fi, reason code: 200|42 s', 'No Wi-Fi, reason code: 201|0:10',
    'Other Wi-Fi losses in an hour: 7|', 'No Wi-Fi, reason code: 4|',
    'Panel started: The router stopped answering|', 'Panel restarted|']);
  const csv = (await page.evaluate(() => historyRead().then(historyTable))).trim().split('\r\n');
  assert.match(csv[1], /,start,unknown,unknown,,restart,,,$/);
  assert.match(csv[3], /,start,unknown,unknown,,power on,low-power,,$/);
  assert.match(csv[5], /,wifi lost,on,clear,shelly,,,200,$/);
  assert.match(csv[6], /,wifi back,on,clear,shelly,,,,$/);
  assert.match(csv[9], /,check,on,clear,shelly,,,,7$/);
  assert.match(csv[11], /,start,unknown,unknown,,restart,wifi-stuck,,$/);
  // The time with power is the same with and without the Wi-Fi records.
  const known = await page.evaluate(now => historyRead().then(all => [all,
    all.filter(r => r.kind < 5)].map(records => historySpans(records, now)
    .filter(s => s.from >= records[2].at && s.to <= records[2].at + 3600)
    .reduce((sum, s) => sum + s.to - s.from, 0))), T0 + 3 * HOUR);
  assert.deepEqual(known, [HOUR, HOUR]);
  await page.close();
}

// Files of many parts, and the limit of the table.
async function testParts(browser) {
  const many = (from, count) => Buffer.concat(Array.from({length: count},
    (_, i) => record(from + i * 20 * MIN, CHANGE, (i % 2 ? ON : OFF) | CLEAR | SHELLY)));
  const panel = {clock: {tz: 'Europe/Kyiv'}, status: {}, old: many(T0, 512), new: many(T0 + 512 * 20 * MIN, 300)};
  const page = await openPage(browser, panel);
  const rows = await show(page);
  assert.deepEqual(panel.asked, ['old0', 'old256', 'old512', 'new0', 'new256']);
  assert.equal(rows.length, 100);
  assert.match(await page.locator('#historyNote').textContent(), /newest 100/);
  const [download] = await Promise.all([page.waitForEvent('download'), page.evaluate(() => historyCsv())]);
  assert.equal(download.suggestedFilename(), 'panel-history.csv');
  assert.equal(fs.readFileSync(await download.path(), 'utf8').trim().split('\r\n').length, 813);
  await page.close();
}

// "Delete" asks first; a panel that does not answer gives a message.
async function testDeleteAndFailure(browser) {
  const panel = {clock: {}, status: {}, new: record(T0, CHECK, ON | CLEAR)};
  const page = await openPage(browser, panel);
  await page.evaluate(() => { window.confirm = () => false; historyClear(); });
  assert.equal(panel.cleared, undefined);
  await page.evaluate(() => { window.confirm = () => true; historyClear(); });
  await page.waitForFunction(() => /Deleted/.test(document.getElementById('historyNote').textContent));
  assert.equal(panel.cleared, 1);
  panel.keeps = true;
  await page.evaluate(() => historyClear());
  await page.waitForFunction(() => /was not deleted/.test(document.getElementById('historyNote').textContent));
  panel.broken = true;
  await show(page);
  assert.match(await page.locator('#historyNote').textContent(), /could not be read/);
  await page.close();
}

(async () => {
  const browser = await chromium.launch();
  try {
    await testSwitch(browser);
    await testEvents(browser);
    await testWifi(browser);
    await testParts(browser);
    await testDeleteAndFailure(browser);
    console.log('PASS: event history: switch, reading in parts, events, CSV, delete');
  } finally {
    await browser.close();
  }
})().catch(e => { console.error(e); process.exit(1); });
