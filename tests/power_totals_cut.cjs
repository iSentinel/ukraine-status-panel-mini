// Offline Chromium check of the Power settings on every page, including
// the page of a build without today's power totals.
//
// Run: WEBUI_HTML=src/webui.html node tests/power_totals_cut.cjs
//
// The hint about the totals and the one line of script that shows it are
// marked "@if USP_MINI_POWER_TOTALS" in src/webui.html, so the page of a
// build without the totals (NM-TV-154, C2, SDC2) has neither. This test
// runs on every page that has the Power tab
// (tools/run_web_tests.py --each-build); a page without the Power tab is
// checked by tests/page_parts.cjs:
//   - a page has both the hint and its script, or neither of them;
//   - on a page without them, even a status that says the panel has the
//     totals breaks nothing: no script error, the "Plan vs actual" layouts
//     and their hints still follow the chosen layout.
// The visibility of the hint on a page that has it is checked by
// tests/power_totals_hint.cjs.
// Needs: USP_MINI_POWER
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {chromium} = require('playwright-core');
const html = fs.readFileSync(process.env.WEBUI_HTML, 'utf8');

const HINT = 'id="planTodayHint"';
// Terser may normalize quote style and remove whitespace.
const CODE = /\$\(\s*(['"])planTodayHint\1\s*\)/;

// Opens the page against a mock panel with the Power screen, Shelly and
// the saved layout. The status always says the panel has the totals.
async function openPanel(browser, layout) {
  const page = await browser.newPage();
  const errors = [];
  const state = {mode: 'mini', brightness: 60, chip: 'esp32', rotation: 0,
    apPassSet: true, hostname: '', effectiveHostname: 'usp-sdc2-4d5e6f',
    clock: {lang: 'en', miniScreens: 9, miniRotateSec: 5,
      miniPowerLayout: layout}};
  const status = {fw: 'USP Mini', mode: 'sta', connected: true,
    version: '0.6.2-dev', variant: 'sdc2-shelly', miniPowerEnabled: true,
    miniShelly: {}, miniPowerTotals: true};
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
  await page.waitForFunction(
    () => !document.getElementById('planHostOption').hidden);
  return {page, errors};
}

// The hint of a layout is shown only with that layout chosen.
async function checkLayout(browser, layout) {
  const {page, errors} = await openPanel(browser, layout);
  assert.equal(await page.locator('#planTodayHint').count(), 0);
  const shown = async (id) => !(await page.locator(id)
    .evaluate((e) => e.hidden));
  assert.equal(await shown('#planFactHint'), layout === 3, 'Shelly hint');
  assert.equal(await shown('#planHostHint'), layout === 4, 'IP hint');
  // The status text was drawn after the totals line was read.
  const status = await page.locator('#statusBox').textContent();
  assert.ok(status.includes('0.6.2-dev'), 'status box filled');
  assert.deepEqual(errors, []);
  await page.close();
}

(async () => {
  const hint = html.includes(HINT);
  assert.equal(CODE.test(html), hint,
    'the hint and its script line come and go together');
  if (hint) {
    console.log('PASS: page with the totals hint (see power_totals_hint.cjs)');
    return;
  }
  const browser = await chromium.launch({headless: true});
  try {
    for (const layout of [0, 3, 4]) await checkLayout(browser, layout);
    console.log('PASS: page without the totals works with any status');
  } finally {
    await browser.close();
  }
})().catch((e) => {
  console.error(e);
  process.exitCode = 1;
});
