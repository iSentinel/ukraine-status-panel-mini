// Offline Chromium check of the Device card on every settings page, the
// full one and the pages of builds without the Shelly and SvitloBot
// diagnostics (USP_MINI_HOME_DIAG=0, docs/WEB_PAGE_PARTS.md).
//
// Run: WEBUI_HTML=src/webui.html node tests/home_diagnostics_any_page.cjs
// (tools/run_web_tests.py --each-build runs it on every page).
//
// The mock panel sends the diagnostic fields, as a panel with the
// diagnostics would, also to a page that has no code for them. Every page
// must show the SvitloBot line as before (state, last request, answer,
// error) without a script error. A page without the diagnostics must
// show none of their words; the full page must show them.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {chromium} = require('playwright-core');
const html = fs.readFileSync(process.env.WEBUI_HTML, 'utf8');
// The full page has the age helper of the diagnostics; a cut page has not.
const hasDiag = html.includes('function agoText(');

const status = {
  fw: 'USP Mini', mode: 'sta', connected: true, synced: true,
  version: '0.6.2-dev', miniAlert: 'clear', heap: 30000, uptime: 600,
  miniShelly: 'stale', miniShellyVoltage: 229, miniShellyError: 'timeout',
  miniShellyAgeSec: 300, miniShellyFails: 4,
  miniSvitlobot: 'power on', miniMainsMinutes: 75, miniMainsExact: true,
  miniMainsCheckAgeSec: 150, miniSvitlobotLast: 'ping',
  miniSvitlobotHttp: 429, miniSvitlobotError: 'too many requests',
  miniSvitlobotAcceptedAgeSec: 7300, miniSvitlobotFails: 2,
};

(async () => {
  const browser = await chromium.launch({headless: true});
  try {
    const page = await browser.newPage();
    const errors = [];
    page.on('pageerror', (e) => errors.push(e.message));
    await page.route('**/*', async (route) => {
      const path = new URL(route.request().url()).pathname;
      if (path === '/') {
        return route.fulfill({contentType: 'text/html; charset=utf-8', body: html});
      }
      if (path === '/api/config') {
        return route.fulfill({json: {mode: 'mini', brightness: 60, chip: 'esp8266',
          rotation: 0, apPassSet: true, clock: {lang: 'en', miniRotateSec: 5}}});
      }
      if (path === '/api/status') return route.fulfill({json: status});
      return route.abort();
    });
    page.setDefaultTimeout(4000);
    await page.goto('http://mock.test/');
    await page.waitForFunction(() => window.configReady);
    await page.waitForFunction(
      () => document.getElementById('statusBox').textContent.includes('SvitloBot'));
    const card = await page.locator('#statusBox').textContent();
    const health = await page.locator('#healthBox').textContent();
    assert.deepEqual(errors, []);
    // The SvitloBot line of 0.6.1 stays on every page.
    assert.match(card, /power on 1:15/);
    assert.match(card, /ping HTTP 429/);
    assert.match(card, /too many requests/);
    assert.match(health, /SvitloBot: the report was not accepted/);
    const words = /source checked|accepted 2 h ago|not accepted in a row|last reading|Shelly: no answer/;
    if (hasDiag) {
      assert.match(card + health, words);
      console.log('PASS: full page shows the diagnostics');
    } else {
      assert.doesNotMatch(card + health, words);
      console.log('PASS: page without the diagnostics keeps the old SvitloBot line');
    }
  } finally {
    await browser.close();
  }
})().catch((e) => {
  console.error(e);
  process.exitCode = 1;
});
