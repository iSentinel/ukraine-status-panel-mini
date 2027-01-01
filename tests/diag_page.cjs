// Offline Chromium check of the page /diag of the diagnostic firmware
// (src/web/diag.html) and of the link to it on the settings page.
//
// The test checks that:
//   1. the settings page shows the link only when the panel says that it
//      runs the diagnostic firmware;
//   2. /diag has every text in the picked language, and shows the number of
//      the panel, the state of its reports and the last report in full;
//   3. a text in a report is shown as text, never as part of the page;
//   4. the data is deleted only after "yes".
//
// Run:  WEBUI_HTML=src/webui.html node tests/diag_page.cjs
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const {chromium} = require('playwright-core');
const settings = fs.readFileSync(process.env.WEBUI_HTML || 'src/webui.html', 'utf8');
const diag = fs.readFileSync(path.join(__dirname, '../src/web/diag.html'), 'utf8');
const ID = '000102030405060708090a0b0c0d0e0f';

// Opens `address` of a made-up panel. `answers`: address -> [code, body].
async function open(browser, address, answers) {
  const page = await browser.newPage();
  const seen = {errors: [], posts: []};
  page.on('pageerror', e => seen.errors.push(String(e)));
  await page.route('**/*', route => {
    const request = route.request(), url = new URL(request.url()).pathname;
    if (request.method() === 'POST') seen.posts.push(url);
    if (url === '/') return route.fulfill({contentType: 'text/html; charset=utf-8', body: settings});
    if (url === '/diag') return route.fulfill({contentType: 'text/html; charset=utf-8', body: diag});
    const [status, body] = answers[url] || [404, ''];
    return route.fulfill({status, contentType: 'application/json', body});
  });
  await page.goto('http://panel.test' + address);
  return {page, seen};
}

async function link(browser) {
  for (const miniDiag of [true, undefined]) {
    const {page} = await open(browser, '/', {
      '/api/config': [200, JSON.stringify({mode: 'mini', brightness: 60, chip: 'esp8266', rotation: 0, clock: {lang: 'uk', miniScreens: 3}})],
      '/api/status': [200, JSON.stringify({fw: 'USP Mini', version: '0.7.0-diag', variant: 'esp8266', mode: 'sta', connected: true, uptime: 5, miniDiag})]});
    await page.waitForFunction(() => document.getElementById('statusBox').textContent.includes('USP Mini'));
    assert.equal(await page.isVisible('#diagNote'), miniDiag === true);
    if (miniDiag) assert.equal(await page.locator('#diagNote a').textContent(), 'Діагностична прошивка: надсилає звіти автору');
    await page.close();
  }
}

async function texts(browser) {
  const report = JSON.stringify({v: 1, id: ID, fw: '<img src=x onerror=alert(1)>'});
  const {page, seen} = await open(browser, '/diag', {
    '/api/diag': [200, JSON.stringify({id: ID, waiting: true, forget: false, status: -1, takenAgo: 1260})],
    '/api/diag/report': [200, report],
    '/api/diag/forget': [200, '{"ok":true}']});
  await page.waitForFunction(() => document.getElementById('report').textContent.includes('"v"'));
  assert.equal(await page.textContent('#id'), ID);
  assert.deepEqual(JSON.parse(await page.textContent('#report')), JSON.parse(report));
  assert.equal(await page.locator('img').count(), 0);
  for (const [button, word] of [['Українська', 'чекає'], ['Русский', 'ждёт'], ['English', 'waits']]) {
    await page.click(`text=${button}`);
    const state = await page.textContent('#state');
    assert(state.includes(word) && state.includes('21.') && state.includes('-1.'), state);
    for (const text of await page.locator('[data-t]').allTextContents()) {
      assert(text.trim(), 'an empty text in ' + button);
      if (button === 'English') assert(!/[А-Яа-яІіЇїЄєҐґЁё]/.test(text), text);
    }
  }
  page.once('dialog', dialog => dialog.dismiss());
  await page.click('#forget');
  assert.deepEqual(seen.posts, []);
  page.once('dialog', dialog => dialog.accept());
  // The answer, not the request: only then the handler above has noted the POST.
  await Promise.all([page.waitForResponse('**/api/diag/forget'), page.click('#forget')]);
  assert.deepEqual(seen.posts, ['/api/diag/forget']);
  assert.deepEqual(seen.errors, []);
  await page.close();
}

async function noReport(browser) {
  const {page, seen} = await open(browser, '/diag', {
    '/api/diag': [200, JSON.stringify({id: ID, waiting: false, forget: false, status: 0, takenAgo: -1})]});
  await page.click('text=English');
  await page.waitForFunction(() => document.getElementById('report').textContent === 'No report yet.');
  assert.equal(await page.textContent('#state'), 'No report yet.');
  assert.deepEqual(seen.errors, []);
  await page.close();
}

async function main() {
  const browser = await chromium.launch(process.env.CHROMIUM ? {executablePath: process.env.CHROMIUM} : {});
  try {
    await link(browser);
    await texts(browser);
    await noReport(browser);
  } finally {
    await browser.close();
  }
  console.log('diagnostic page: ok');
}

main().catch(error => { console.error(error); process.exit(1); });
