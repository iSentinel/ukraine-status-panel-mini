// Offline Chromium check of the list of power operators on the Power tab.
//
// The page asks SvitloPulse for the list. Here the answers are made up, so
// the test needs no internet. The test checks that:
//   1. a list that comes fills the suggestions and says how many there are;
//   2. a server that never answers does not leave "Loading…" on the page:
//      it gives up in a few seconds, and the operator and the group typed
//      by hand stay as they are;
//   3. the same when the answer starts but its body never ends;
//   4. a new try after that works;
//   5. a group with one number ("1") is taken for Chernivtsi only, 1 to 12.
//
// Needs: USP_MINI_POWER
// Run:  WEBUI_HTML=src/webui.html node tests/power_operators.cjs
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {chromium} = require('playwright-core');
const html = fs.readFileSync(process.env.WEBUI_HTML || 'src/webui.html', 'utf8');
const CATALOGUE = {operators: [{id: 'kyiv-dtek', name_uk: 'Київ'}, {id: 'lviv-oblenergo', name_uk: 'Львів'}]};
// The page gives up after 5 seconds; the rest is room for a slow computer.
const GIVES_UP_MS = 12000;

// Runs in the page before its own scripts. While `cutAnswer` is set, the
// answer with the list starts, and its body ends only when the page gives
// up. A made-up answer of Playwright always comes whole, so it is done here.
function addCutAnswer() {
  const realFetch = window.fetch;
  window.fetch = (url, options) => {
    if (!window.cutAnswer || !String(url).includes('svitlopulse')) return realFetch(url, options);
    return Promise.resolve(new Response(new ReadableStream({
      start(body) {
        body.enqueue(new TextEncoder().encode('{"operators":['));
        if (options.signal) options.signal.addEventListener('abort', () => body.error(new Error('stopped')));
      }})));
  };
}

// Opens the Power tab. `answers.mode` says how the list is answered:
// "ok" or "stall" (never).
async function openPage(browser, answers) {
  const page = await browser.newPage({locale: 'en-US'});
  const errors = [];
  page.on('pageerror', e => errors.push(e.message));
  await page.addInitScript(addCutAnswer);
  await page.route('**/*', route => {
    const url = new URL(route.request().url());
    if (url.hostname === 'svitlopulse.andrewboyko.name') {
      if (answers.mode === 'stall') return undefined;   // the page must give up by itself
      return route.fulfill({json: CATALOGUE, headers: {'access-control-allow-origin': '*'}});
    }
    if (url.pathname === '/') return route.fulfill({contentType: 'text/html; charset=utf-8', body: html});
    if (url.pathname === '/api/config') {
      return route.fulfill({json: {mode: 'mini', brightness: 60, chip: 'esp8266', rotation: 0,
        clock: {lang: 'en', miniScreens: 11, miniPower: {operator: '', group: ''}}}});
    }
    if (url.pathname === '/api/status') {
      return route.fulfill({json: {fw: 'USP Mini', mode: 'sta', connected: true,
        version: '0.6.0', miniPowerEnabled: false}});
    }
    return route.abort();
  });
  await page.goto('http://mock.test/');
  await page.waitForFunction(() => window.configReady);
  await page.click('nav button[data-t=powerSettings]');
  return {page, errors};
}

// Presses "Load operators" and waits until the status line says `expected`.
async function load(page, expected) {
  await page.click('button[onclick="powerLoadOperators()"]');
  await page.waitForFunction(
    text => document.getElementById('miniPowerLookupStatus').textContent.includes(text),
    expected, {timeout: GIVES_UP_MS});
}

async function main() {
  const browser = await chromium.launch();
  try {
    const answers = {mode: 'ok'};
    const {page, errors} = await openPage(browser, answers);
    const options = page.locator('#miniPowerOperators option');

    // 1. The list comes.
    await load(page, 'Operators: 2');
    assert.equal(await options.count(), 2);

    await page.fill('#miniPowerOperator', 'kyiv-dtek');
    await page.fill('#miniPowerGroup', '3.1');
    for (const mode of ['stall', 'cut']) {
      // 2 and 3. No answer, or one that never ends.
      answers.mode = mode;
      await page.evaluate(cut => { window.cutAnswer = cut; }, mode === 'cut');
      await load(page, 'Catalogue unavailable');
      assert.equal(await page.inputValue('#miniPowerOperator'), 'kyiv-dtek', mode);
      assert.equal(await page.inputValue('#miniPowerGroup'), '3.1', mode);

      // 4. The next try works.
      answers.mode = 'ok';
      await page.evaluate(() => { window.cutAnswer = false; });
      await load(page, 'Operators: 2');
      assert.equal(await options.count(), 2, mode);
    }

    // 5. What the page would send, or "refused".
    const sent = (op, group) => page.evaluate(([op, group]) => {
      sv('miniPowerOperator', op); sv('miniPowerGroup', group);
      try { return powerLocation().group; } catch (e) { return 'refused'; }
    }, [op, group]);
    for (const good of ['1', '9', '10', '12'])
      assert.equal(await sent('chernivtsioblenergo', good), good);
    for (const bad of ['0', '13', '20', '01', '1.1', '12.'])
      assert.equal(await sent('chernivtsioblenergo', bad), 'refused', bad);
    for (const good of ['1.1', '12.1', '60.1'])
      assert.equal(await sent('dtek-kem', good), good);
    for (const bad of ['1', '12', '1.']) assert.equal(await sent('dtek-kem', bad), 'refused', bad);
    assert.deepEqual(errors, []);
  } finally {
    await browser.close();
  }
  console.log('power operators: ok');
}

main().catch(error => { console.error(error); process.exit(1); });
