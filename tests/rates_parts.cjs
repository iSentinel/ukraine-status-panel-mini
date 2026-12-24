// Offline Chromium test of the Rates tab on the page of a build without
// the currency screen, without the crypto screen, or without both
// (docs/WEB_PAGE_PARTS.md). It also passes on the full page.
//
//   python3 tools/run_web_tests.py --off USP_MINI_CRYPTO
//   python3 tools/run_web_tests.py --off USP_MINI_CURRENCY
// or alone: WEBUI_HTML=src/webui.html node tests/rates_parts.cjs
//
// The made-up panel has both screens switched on and rates settings that
// differ from the usual ones, as after an update from a full build. Checked:
//   - a card that is left out has no row in the screen order;
//   - "Save rates" sends back the stored choices of the missing card, and
//     its screen bit stays;
//   - switching the present card off changes only its own screen bit;
//   - the main "Save settings" keeps both bits and the whole screen order;
//   - "Save rates" is hidden with no card to save, and the Rates tab is
//     hidden when the fuel card is missing too;
//   - no page error.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {chromium} = require('playwright-core');
const html = fs.readFileSync(process.env.WEBUI_HTML, 'utf8');

const CURRENCY = 32, CRYPTO = 64;   // bits of the two screens in "miniScreens"
const ORDER = [0, 11, 1, 10, 3, 5, 6, 7, 4, 8, 9, 13, 12, 15, 2, 14];
const RATES = {source: 2, list: 6, crypto: 2097152};   // National Bank, EUR + PLN, SHIB
const has = {currency: html.includes('id="scrCurrency"'),
  crypto: html.includes('id="scrCrypto"'), fuel: html.includes('id="scrFuel"')};

// Opens the page against the made-up panel; every settings write is kept.
async function openPanel(browser) {
  const page = await browser.newPage(), errors = [], writes = [];
  const state = {mode: 'mini', brightness: 60, chip: 'esp32', rotation: 0, apPassSet: true,
    clock: {lang: 'en', miniScreens: 1 | CURRENCY | CRYPTO, miniRotateSec: 15,
      miniScreenOrder: ORDER, miniCurrency: structuredClone(RATES)}};
  page.on('pageerror', e => errors.push(e.message));
  await page.route('**/*', async route => {
    const req = route.request(), path = new URL(req.url()).pathname;
    if (path === '/') return route.fulfill({contentType: 'text/html; charset=utf-8', body: html});
    if (path === '/api/config') {
      if (req.method() === 'GET') return route.fulfill({json: state});
      writes.push(req.postDataJSON());
      Object.assign(state.clock, req.postDataJSON().clock);
      return route.fulfill({json: {ok: true, reboot: false}});
    }
    if (path === '/api/status') {
      return route.fulfill({json: {fw: 'USP Mini', mode: 'sta', connected: true, version: '0.6.1'}});
    }
    return route.abort();
  });
  page.setDefaultTimeout(4000);
  await page.goto('http://mock.test/');
  await page.waitForFunction(() => window.configReady);
  return {page, writes, errors};
}

// Presses a Save button and waits until the save is over.
async function save(page, id) {
  await page.locator('#' + id).click();
  await page.waitForFunction(button => !document.getElementById(button).disabled, id);
}

// The rows of the screen order and the buttons follow the cards.
async function checkShown(page) {
  const hidden = id => page.evaluate(name => document.getElementById(name).hidden, id);
  assert.equal(await hidden('scrCurrencyBox'), !has.currency);
  assert.equal(await hidden('scrCryptoBox'), !has.crypto);
  assert.equal(await hidden('saveRates'), !has.currency && !has.crypto);
  assert.equal(await hidden('navRates'), !has.currency && !has.crypto && !has.fuel);
}

// "Save rates": nothing changed, then the present cards switched off.
async function checkRatesSave(page, writes) {
  await page.locator('#navRates').click();
  await save(page, 'saveRates');
  assert.deepEqual(writes.pop().clock, {miniScreens: 1 | CURRENCY | CRYPTO, miniCurrency: RATES});
  let screens = 1 | CURRENCY | CRYPTO;
  for (const [shown, id, bit] of [[has.currency, 'scrCurrency', CURRENCY],
    [has.crypto, 'scrCrypto', CRYPTO]]) {
    if (!shown) continue;
    await page.locator('#' + id).uncheck();
    await save(page, 'saveRates');
    screens &= ~bit;
    assert.deepEqual(writes.pop().clock, {miniScreens: screens, miniCurrency: RATES});
    await page.locator('#' + id).check();
    await save(page, 'saveRates');
    screens |= bit;
    assert.equal(writes.pop().clock.miniScreens, screens);
  }
}

(async () => {
  const browser = await chromium.launch({headless: true});
  try {
    const {page, writes, errors} = await openPanel(browser);
    await checkShown(page);
    if (has.currency || has.crypto) await checkRatesSave(page, writes);
    await page.locator('nav [data-t="screenSettings"]').click();
    await save(page, 'saveSettings');
    const sent = writes.pop().clock;
    assert.equal(sent.miniScreens & (CURRENCY | CRYPTO), CURRENCY | CRYPTO);
    assert.deepEqual(sent.miniScreenOrder, ORDER);
    assert.equal(sent.miniCurrency, undefined);   // only "Save rates" sends it
    assert.deepEqual(errors, []);
    console.log('PASS rates cards on the page:', JSON.stringify(has));
  } finally {
    await browser.close();
  }
})().catch(error => {
  console.error(error);
  process.exit(1);
});
