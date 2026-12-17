// Offline Chromium check of the "today's totals" hint on the Power settings.
//
// Needs: USP_MINI_POWER_TOTALS
//
// Run: WEBUI_HTML=src/webui.html node tests/power_totals_hint.cjs
//
// The hint says that the bottom line of the "Plan vs actual" layouts shows
// today's totals. Only a build that has them (USP_MINI_POWER_TOTALS=1)
// sends "miniPowerTotals" in /api/status; without it the page must not show
// the hint, whichever layout is chosen. The page made for a build without
// the totals (NM-TV-154, C2, SDC2) has no hint at all: that page is
// checked by tests/power_totals_cut.cjs.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {chromium} = require('playwright-core');
const html = fs.readFileSync(process.env.WEBUI_HTML, 'utf8');

// [does the panel send miniPowerTotals, saved layout, hint shown]
const cases = [
  [true, 3, true],    // Plan vs actual (Shelly)
  [true, 4, true],    // Plan and IP estimate (SvitloBot)
  [true, 0, false],   // two bands: no totals there
  [false, 3, false],  // the panel does not report the totals
  [false, 4, false],
];

// Opens the page against a mock panel with the Power screen, Shelly and the
// saved layout; `totals` says whether the status has miniPowerTotals.
async function openPanel(browser, totals, layout) {
  const page = await browser.newPage();
  const errors = [];
  const state = {mode: 'mini', brightness: 60, chip: 'esp32', rotation: 0,
    apPassSet: true, hostname: '', effectiveHostname: 'usp-nmtv-d85812',
    clock: {lang: 'en', miniScreens: 9, miniRotateSec: 5,
      miniPowerLayout: layout}};
  const status = {fw: 'USP Mini', mode: 'sta', connected: true,
    version: '0.6.2-dev', miniPowerEnabled: true, miniShelly: {}};
  if (totals) status.miniPowerTotals = true;
  page.on('pageerror', (e) => errors.push(e.message));
  await page.route('**/*', async (route) => {
    const path = new URL(route.request().url()).pathname;
    if (path === '/') {
      return route.fulfill({contentType: 'text/html; charset=utf-8',
        body: html});
    }
    if (path === '/api/config') return route.fulfill({json: state});
    if (path === '/api/status') return route.fulfill({json: status});
    return route.abort();
  });
  page.setDefaultTimeout(4000);
  await page.goto('http://mock.test/');
  await page.waitForFunction(() => window.configReady);
  // The status reply decides whether the Plan vs actual layouts exist.
  await page.waitForFunction(
    () => !document.getElementById('planHostOption').hidden);
  return {page, errors};
}

// Checks one case: is the hint shown, and are there no page errors.
async function check(browser, totals, layout, shown) {
  const {page, errors} = await openPanel(browser, totals, layout);
  const hidden = await page.locator('#planTodayHint')
    .evaluate((e) => e.hidden);
  assert.equal(!hidden, shown,
    'hint for totals=' + totals + ' layout=' + layout);
  assert.deepEqual(errors, []);
  await page.close();
}

(async () => {
  const browser = await chromium.launch({headless: true});
  try {
    for (const [totals, layout, shown] of cases) {
      await check(browser, totals, layout, shown);
    }
    console.log('PASS: totals hint only on builds that have the totals');
  } finally {
    await browser.close();
  }
})().catch((e) => {
  console.error(e);
  process.exitCode = 1;
});
