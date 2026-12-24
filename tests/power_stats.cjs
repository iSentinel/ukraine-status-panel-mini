// Offline Chromium test of the mains statistics card (Power tab, F23).
// Needs: USP_MINI_POWER_STATS
// Point WEBUI_HTML at src/webui.html:
//   WEBUI_HTML=src/webui.html node tests/power_stats.cjs
//
// Checks that:
//  - time with and without power is split at midnight of the panel's zone;
//  - the days when the clocks change have 23 and 25 hours;
//  - time without records is "unknown" and never "no power";
//  - weeks begin on Monday, months by the calendar;
//  - an outage over midnight or a restart is counted once;
//  - records of years ago or of the future do not keep the browser busy;
//  - an empty history gives an explanation;
//  - the screen layout "Statistics" is offered only by a panel that has it.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {chromium} = require('playwright-core');
const html = fs.readFileSync(process.env.WEBUI_HTML, 'utf8');
const HOUR = 3600;
const at = text => Date.parse(text) / 1000;

async function openPage(browser, lang, stats) {
  const page = await browser.newPage({viewport: {width: 420, height: 900}, timezoneId: 'America/New_York'});
  page.on('pageerror', e => { throw e; });
  await page.route('**/*', route => {
    const path = new URL(route.request().url()).pathname;
    if (path === '/') return route.fulfill({contentType: 'text/html; charset=utf-8', body: html});
    if (path === '/api/config')
      return route.fulfill({json: {mode: 'mini', brightness: 60, chip: 'esp8266', rotation: 0, apPassSet: true,
        clock: {lang, tz: 'Europe/Kyiv', miniScreens: 3}}});
    if (path === '/api/status')
      return route.fulfill({json: {fw: 'USP Mini', mode: 'sta', connected: true, version: '0.6.1', miniPowerEnabled: true, ...stats}});
    if (path === '/api/history') return route.fulfill({contentType: 'application/octet-stream', body: ''});
    return route.abort();
  });
  page.setDefaultTimeout(4000);
  await page.goto('http://mock.test/');
  await page.waitForFunction(() => window.configReady);
  return page;
}

// Times with a known state as historySpans() gives them; 1: on, 2: off.
const span = (from, to, mains) => ({from, to, mains, alert: 1, source: 1});
const count = (page, spans, now, by) =>
  page.evaluate(([s, n, b]) => statsCount(s, n, b), [spans, now, by]);
const hours = groups => groups.map(g => [g.key, g.on / HOUR, g.off / HOUR, g.all / HOUR, g.cuts]);

// The panel is in Kyiv, the browser of this test in New York.
async function testDays(page) {
  // Thursday 24.12.2026, Kyiv: midnight is 22:00 UTC.
  const spans = [
    span(at('2026-12-22T22:00Z'), at('2026-12-23T20:00Z'), 1),   // 23.12 00:00–22:00
    span(at('2026-12-23T20:00Z'), at('2026-12-24T01:10Z'), 2),   // to 24.12 03:10
    span(at('2026-12-24T01:15Z'), at('2026-12-24T04:00Z'), 2),   // after a restart, to 06:00
    span(at('2026-12-24T06:00Z'), at('2026-12-24T08:00Z'), 1)];  // 08:00–10:00
  const groups = await count(page, spans, at('2026-12-24T10:00Z'), 'day');
  assert.deepEqual(groups.map(g => [g.key, g.cuts]), [['2026-12-23', 1], ['2026-12-24', 0]]);
  assert.deepEqual([groups[0].on, groups[0].off, groups[0].all], [22 * HOUR, 2 * HOUR, 24 * HOUR]);
  assert.equal(groups[1].off, 6 * HOUR - 300, 'five minutes of the restart are not known');
  assert.equal(groups[1].on, 2 * HOUR);
  assert.equal(groups[1].all, 12 * HOUR);
}

// Kyiv moves the clocks on 28.03.2027 and 31.10.2027.
async function testClockChange(page) {
  const spring = [span(at('2027-03-27T22:00Z'), at('2027-03-28T21:00Z'), 1)];
  const march = hours(await count(page, spring, at('2027-03-29T22:00Z'), 'day'));
  assert.deepEqual(march[0], ['2027-03-28', 23, 0, 23, 0]);
  assert.deepEqual(march[1], ['2027-03-29', 0, 0, 24, 0], 'a day without records is not known');
  const autumn = [span(at('2027-10-30T21:00Z'), at('2027-10-31T22:00Z'), 2)];
  assert.deepEqual(hours(await count(page, autumn, at('2027-10-31T22:00Z'), 'day')), [['2027-10-31', 0, 25, 25, 1]]);
}

// The panel's clock was wrong for a while, or the panel was off for years.
async function testLongGaps(page) {
  const now = at('2026-12-24T10:00Z'), today = at('2026-12-23T22:00Z');
  const recent = span(today, today + 2 * HOUR, 2);
  const old = span(at('2001-01-01T00:00Z'), at('2001-01-01T01:00Z'), 2);
  for (const by of ['day', 'week', 'month']) {
    const groups = await count(page, [old, recent], now, by);
    assert.deepEqual(hours(groups), [[groups[0].key, 0, 2, 12, 1]], 'time before the limit is left out');
  }
  // A year without records, then the clock jumped to 2050 and back.
  const future = span(at('2050-01-01T00:00Z'), at('2050-01-01T01:00Z'), 1);
  const edge = span(now - 200 * 24 * HOUR - HOUR, now - 200 * 24 * HOUR + HOUR, 1);
  const groups = await count(page, [edge, future, recent], now, 'day');
  assert.equal(groups.length, 201, '200 days, the first and the last one are cut');
  assert.equal(groups[0].on, HOUR, 'only the part after the limit');
  assert.equal(groups.at(-1).key, '2026-12-24');
  assert.equal(groups.reduce((sum, g) => sum + g.all, 0), 200 * 24 * HOUR);
  // The most work there can be: every step asks for the day once.
  const steps = await page.evaluate(([spans, end]) => {
    const real = historyFormat;
    let asked = 0;
    historyFormat = (...look) => { const f = real(...look); return {format: t => { asked++; return f.format(t); }}; };
    statsCount(spans, end, 'day');
    historyFormat = real;
    return asked;
  }, [[old, edge, future, recent], now]);
  assert.ok(steps <= 200 * 96 + 100, String(steps));
}

async function testWeeksAndMonths(page) {
  // Sunday 27.12.2026 22:00 to Monday 04:00; then Friday 1.1.2027 00:00–01:00, Kyiv.
  const spans = [span(at('2026-12-27T20:00Z'), at('2026-12-28T02:00Z'), 2),
    span(at('2026-12-31T22:00Z'), at('2026-12-31T23:00Z'), 2)];
  const now = at('2026-12-31T23:00Z');
  assert.deepEqual(hours(await count(page, spans, now, 'week')),
    [['2026-12-21', 0, 2, 2, 1], ['2026-12-28', 0, 5, 97, 1]]);
  assert.deepEqual(hours(await count(page, spans, now, 'month')),
    [['2026-12', 0, 6, 98, 1], ['2027-01', 0, 1, 1, 1]]);
  assert.match(await page.evaluate(() => statsName('2026-12-21', 'day')), /^Mon,? 21\/12$/);
  assert.equal(await page.evaluate(() => statsName('2026-12-21', 'week')), '21/12 – 27/12');
  assert.equal(await page.evaluate(() => statsName('2026-12', 'month')), 'December 2026');
}

// The table: the newest day first, numbers and the bar.
async function testTable(page) {
  await page.evaluate(() => statsShow());
  assert.match(await page.locator('#statsNote').textContent(), /No records of the mains yet/);
  assert.equal(await page.locator('#statsTable tr').count(), 0);
  await page.evaluate(() => {
    const now = Math.floor(Date.now() / 1000);
    window.historyRead = async () => [[now - 3000, 3, 1], [now - 1800, 2, 2]]
      .map(([at, kind, mains]) => ({at, kind, detail: 0, mains, alert: 1, source: 1}));
    return statsShow();
  });
  const rows = await page.$$eval('#statsTable tr', r => r.map(x => [...x.cells].map(c => c.textContent)));
  assert.equal(rows[0][2], 'No power, h:min');
  // Near midnight in Kyiv the half hour can fall on two days.
  const minutes = rows.slice(1).reduce((sum, r) => sum + 60 * r[2].split(':')[0] + Number(r[2].split(':')[1]), 0);
  assert.ok(Math.abs(minutes - 30) <= 1, String(minutes));
  assert.equal(rows.slice(1).reduce((sum, r) => sum + Number(r[3]), 0), 1);
  assert.equal(await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth), true);
}

// The layout of the Power screen, by "miniPowerStats" in the status.
async function testLayout(browser) {
  for (const stats of [{miniPowerStats: true}, {}]) {
    const page = await openPage(browser, 'en', stats);
    await page.waitForFunction(() => document.getElementById('fwVer').textContent.includes('0.6.1'));
    assert.equal(await page.evaluate(() => document.getElementById('planStatsOption').hidden), !stats.miniPowerStats);
    await page.close();
  }
}

(async () => {
  const browser = await chromium.launch();
  try {
    const page = await openPage(browser, 'en');
    await testDays(page);
    await testClockChange(page);
    await testLongGaps(page);
    await testWeeksAndMonths(page);
    await testTable(page);
    await testLayout(browser);
  } finally {
    await browser.close();
  }
  console.log('PASS: mains statistics: days, clock changes, long gaps, weeks, months, unknown time, table');
})().catch(e => { console.error(e); process.exit(1); });
