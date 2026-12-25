// Offline Chromium test of the timer card on the Screens tab: what it sends
// to the panel (POST /api/screen) and how it shows the running timer.
// Needs: USP_MINI_TIMER
//   WEBUI_HTML=src/webui.html node tests/timer.cjs
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {chromium} = require('playwright-core');
const html = fs.readFileSync(process.env.WEBUI_HTML, 'utf8');

(async () => {
  const browser = await chromium.launch();
  try {
    const asked = [], timer = {miniTimer: 'off', miniTimerLeft: 0};
    let refuse = false;
    const page = await browser.newPage({viewport: {width: 360, height: 880}});
    page.on('pageerror', e => { throw e; });
    await page.route('**/*', async route => {
      const url = new URL(route.request().url());
      if (url.pathname === '/') return route.fulfill({contentType: 'text/html; charset=utf-8', body: html});
      if (url.pathname === '/api/config')
        return route.fulfill({json: {mode: 'mini', brightness: 60, chip: 'esp8266', rotation: 0,
          apPassSet: true, clock: {lang: 'uk', miniScreens: 3}}});
      if (url.pathname === '/api/screen') {
        asked.push(route.request().postData());
        return refuse ? route.fulfill({status: 400, json: {error: 'timer: 0 to 180'}})
          : route.fulfill({json: {ok: true}});
      }
      if (url.pathname === '/api/status')
        return route.fulfill({json: {fw: 'USP Mini', mode: 'sta', connected: true, version: '0.6.2', ...timer}});
      return route.abort();
    });
    page.setDefaultTimeout(4000);
    const state = text => page.waitForFunction(
      want => document.getElementById('timerState').textContent === want, text);
    await page.goto('http://mock.test/');
    await page.waitForFunction(() => window.configReady);
    await page.locator('nav [data-t="screenSettings"]').click();
    await page.locator('#timerCard').waitFor();
    assert.equal(await page.locator('#timerStop').isVisible(), false);

    // A usual timer: the page shows what the panel answers.
    await page.locator('#timerWork').fill('12');
    Object.assign(timer, {miniTimer: 'work', miniTimerLeft: 605});
    await page.locator('#timerStart').click();
    await state('Триває, лишилось 10:05');
    assert.equal(asked.pop(), 'timer=12&rounds=1&rest=5');

    // The ready-made rounds are put into the card.
    Object.assign(timer, {miniTimer: 'rest', miniTimerLeft: 9});
    await page.locator('#timerPomodoro').click();
    await state('Перерва, лишилось 0:09');
    assert.equal(asked.pop(), 'timer=25&rounds=4&rest=5');
    assert.equal(await page.locator('#timerRounds').inputValue(), '4');

    Object.assign(timer, {miniTimer: 'done', miniTimerLeft: 0});
    await page.evaluate(() => window.loadStatus());
    await state('Час вийшов');

    Object.assign(timer, {miniTimer: 'off'});
    await page.locator('#timerStop').click();
    await state('');
    assert.equal(asked.pop(), 'timer=0');
    assert.equal(await page.locator('#timerStop').isVisible(), false);

    // The panel refuses a wrong number: its reason is shown.
    refuse = true;
    await page.locator('#timerWork').fill('999');
    await page.locator('#timerStart').click();
    await page.waitForFunction(() => document.body.textContent.includes('timer: 0 to 180'));
  } finally {
    await browser.close();
  }
  console.log('PASS: the timer card starts, shows and stops the timer');
})().catch(e => { console.error(e); process.exit(1); });
