// Offline Chromium check of the Shelly and SvitloBot diagnostics in the
// "Device" card of the web page.
//
// Run: WEBUI_HTML=src/webui.html node tests/home_diagnostics.cjs
// Needs: USP_MINI_HOME_DIAG
//
// The mock panel answers /api/status with made-up diagnostics: how long ago
// the Shelly gave its last good reading, how many readings failed in a
// row, how long ago the mains source was checked and the service last took
// a report. The card must show them in words, and the health line at the
// top must name a Shelly that stopped answering.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {chromium} = require('playwright-core');
const html = fs.readFileSync(process.env.WEBUI_HTML, 'utf8');

// /api/status of a panel whose Shelly stopped answering 5 minutes ago and
// whose last two SvitloBot reports were not taken.
const failing = {
  fw: 'USP Mini', mode: 'sta', connected: true, synced: true,
  version: '0.6.2-dev', miniAlert: 'clear', heap: 30000, uptime: 600,
  miniShelly: 'stale', miniShellyVoltage: 229, miniShellyError: 'timeout',
  miniShellyAgeSec: 300, miniShellyFails: 4,
  miniSvitlobot: 'power on', miniMainsMinutes: 75, miniMainsExact: true,
  miniMainsCheckAgeSec: 150, miniSvitlobotLast: 'ping',
  miniSvitlobotHttp: 429, miniSvitlobotError: 'too many requests',
  miniSvitlobotAcceptedAgeSec: 190000, miniSvitlobotFails: 2,
};

// The same panel when all is well: a fresh reading, no failures. A panel
// that has no age yet sends no age field at all.
const healthy = {
  fw: 'USP Mini', mode: 'sta', connected: true, synced: true,
  version: '0.6.2-dev', miniAlert: 'clear', heap: 30000, uptime: 600,
  miniShelly: 'reported', miniShellyVoltage: 231, miniShellyError: '',
  miniShellyAgeSec: 12, miniShellyFails: 0,
  miniSvitlobot: 'power on', miniMainsMinutes: 5, miniMainsExact: false,
  miniSvitlobotLast: '', miniSvitlobotHttp: 0, miniSvitlobotError: 'not sent',
  miniSvitlobotFails: 0,
};

// The Shelly and SvitloBot lines are in the part of the card that a panel
// with alerts ("miniAlert") shows, as every real panel does.
// A panel just set up for SvitloBot through a Shelly: no check of the
// source yet, so no age, and the mains state is "waiting".
const fresh = Object.assign({}, healthy, {
  miniShelly: 'unknown', miniShellyAgeSec: undefined, miniShellyFails: 0,
  miniSvitlobot: 'waiting', miniMainsMinutes: 0,
});

// Opens the page against a mock panel with the status `status` and returns
// the text of the device card and of its health line.
async function openPanel(browser, status) {
  const page = await browser.newPage();
  const errors = [];
  const state = {mode: 'mini', brightness: 60, chip: 'esp8266', rotation: 0,
    apPassSet: true, clock: {lang: 'en', miniScreens: 16, miniRotateSec: 5}};
  page.on('pageerror', (e) => errors.push(e.message));
  await page.route('**/*', async (route) => {
    const path = new URL(route.request().url()).pathname;
    if (path === '/') {
      return route.fulfill({contentType: 'text/html; charset=utf-8', body: html});
    }
    if (path === '/api/config') return route.fulfill({json: state});
    if (path === '/api/status') return route.fulfill({json: status});
    return route.abort();
  });
  page.setDefaultTimeout(4000);
  await page.goto('http://mock.test/');
  await page.waitForFunction(() => window.configReady);
  await page.waitForFunction(
    () => document.getElementById('statusBox').textContent.includes('Shelly'));
  const card = await page.locator('#statusBox').textContent();
  const health = await page.locator('#healthBox').textContent();
  await page.close();
  return {card, health, errors};
}

(async () => {
  const browser = await chromium.launch({headless: true});
  try {
    const bad = await openPanel(browser, failing);
    assert.deepEqual(bad.errors, []);
    assert.match(bad.card, /stale; last reading 5 min ago; failed in a row: 4; timeout/);
    assert.match(bad.card, /power on 1:15; source checked 2 min ago \/ ping HTTP 429/);
    assert.match(bad.card, /accepted 2 d ago; not accepted in a row: 2/);
    assert.match(bad.health, /Shelly: no answer from the meter/);
    assert.match(bad.health, /SvitloBot: the report was not accepted/);
    console.log('PASS: failing Shelly and SvitloBot are explained');

    const good = await openPanel(browser, healthy);
    assert.deepEqual(good.errors, []);
    assert.match(good.card, /reported; last reading 12 s ago/);
    assert.doesNotMatch(good.card, /failed in a row|not accepted in a row|accepted .* ago|source checked/);
    assert.doesNotMatch(good.health, /Shelly|SvitloBot/);
    console.log('PASS: a healthy panel shows no failures');

    const waiting = await openPanel(browser, fresh);
    assert.deepEqual(waiting.errors, []);
    assert.match(waiting.card, /waiting; source not checked yet/);
    console.log('PASS: a source not checked yet is named');
  } finally {
    await browser.close();
  }
})().catch((e) => {
  console.error(e);
  process.exitCode = 1;
});
