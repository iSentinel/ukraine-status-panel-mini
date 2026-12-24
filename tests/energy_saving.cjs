// Offline Chromium test of the "Energy saving" card on the Brightness tab:
// the saved choices are shown, new ones are saved, and the card tells
// whether the panel saves now.
// Needs: USP_MINI_SAVING, USP_MINI_WIDGETS
//   WEBUI_HTML=src/webui.html node tests/energy_saving.cjs
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {chromium} = require('playwright-core');
const html = fs.readFileSync(process.env.WEBUI_HTML, 'utf8');

// Open the Brightness tab of a panel with the settings `clock` and the
// extra status fields `state`. `writes` collects what the page saves.
async function openPage(browser, clock, state, writes) {
  const page = await browser.newPage({viewport: {width: 360, height: 880}});
  page.on('pageerror', e => { throw e; });
  await page.route('**/*', async route => {
    const req = route.request(), url = new URL(req.url());
    if (url.pathname === '/') return route.fulfill({contentType: 'text/html; charset=utf-8', body: html});
    if (url.pathname === '/api/config') {
      if (req.method() === 'POST') {
        writes.push(req.postDataJSON());
        Object.assign(clock, writes[writes.length - 1].clock);
        return route.fulfill({json: {ok: true, reboot: false}});
      }
      return route.fulfill({json: {mode: 'mini', brightness: 60, chip: 'esp8266', rotation: 0, apPassSet: true, clock}});
    }
    if (url.pathname === '/api/status')
      return route.fulfill({json: {fw: 'USP Mini', mode: 'sta', connected: true, version: '0.6.2', ...state}});
    return route.abort();
  });
  page.setDefaultTimeout(4000);
  await page.goto('http://mock.test/');
  await page.waitForFunction(() => window.configReady);
  await page.waitForFunction(() => !document.getElementById('statusBox').hidden);
  await page.locator('nav [data-t="brightnessSettings"]').click();
  return page;
}

async function save(page) {
  await page.locator('#saveSettings').click();
  await page.waitForFunction(() => !document.getElementById('saveSettings').disabled);
}

(async () => {
  const browser = await chromium.launch();
  try {
    // A new panel: everything is off, and nothing is said about the state.
    let writes = [];
    let page = await openPage(browser, {lang: 'en', miniScreens: 3},
      {miniSaving: 'off', miniSavingCharge: -1, miniWidgets: true}, writes);
    assert(!await page.locator('#miniSaveNight').isChecked());
    assert(!await page.locator('#miniSaveBatteryOn').isChecked());
    assert.equal(await page.locator('#savingNow').innerText(), '');
    await save(page);
    assert.equal(writes[0].clock.miniSaveNight, false);
    assert.equal(writes[0].clock.miniSaveBattery, 0);
    // Both reasons on; a charge out of range is pulled to the nearest one.
    await page.locator('#miniSaveNight').check();
    await page.locator('#miniSaveBatteryOn').check();
    await page.locator('#miniSaveBattery').fill('99');
    await page.locator('#miniSaveLevel').fill('0');
    await save(page);
    assert.equal(writes[1].clock.miniSaveNight, true);
    assert.equal(writes[1].clock.miniSaveBattery, 90);
    assert.equal(writes[1].clock.miniSaveLevel, 0);
    await page.close();

    // Saved choices are shown, with the state and the charge.
    const chosen = {lang: 'uk', miniScreens: 3, miniSaveBattery: 25, miniSaveLevel: 5};
    page = await openPage(browser, {...chosen}, {miniSaving: 'battery', miniSavingCharge: 18, miniWidgets: true}, []);
    assert(await page.locator('#miniSaveBatteryOn').isChecked());
    assert.equal(await page.locator('#miniSaveBattery').inputValue(), '25');
    assert.equal(await page.locator('#miniSaveLevel').inputValue(), '5');
    assert.equal(await page.locator('#savingNow').innerText(), 'Зараз: заощаджує, батарея розряджена. Заряд 18%');
    if (process.env.SHOT) await page.locator('#savingCard').screenshot({path: process.env.SHOT});
    await page.close();
    page = await openPage(browser, {...chosen, lang: 'ru'}, {miniSaving: 'off', miniSavingCharge: -1, miniWidgets: true}, []);
    assert.equal(await page.locator('#savingNow').innerText(), 'Сейчас: работает как обычно. Заряд неизвестен');
    await page.close();

    // A board without the Home server screen has only the night choice, and
    // firmware without energy saving has no card.
    page = await openPage(browser, {lang: 'en', miniScreens: 3}, {miniSaving: 'off', miniSavingCharge: -1}, []);
    assert(await page.locator('#miniSaveNight').isVisible());
    assert(!await page.locator('#saveBatteryBox').isVisible());
    await page.close();
    page = await openPage(browser, {lang: 'en', miniScreens: 3}, {miniWidgets: true}, []);
    assert(!await page.locator('#savingCard').isVisible());
  } finally {
    await browser.close();
  }
  console.log('PASS: energy saving choices are shown and saved, the state is told');
})().catch(e => { console.error(e); process.exit(1); });
