// Offline Chromium test of the colour theme on the Screens tab
// ("clock.miniTheme"): the saved one is shown, the chosen one is saved.
// Needs: USP_MINI_THEMES
//   WEBUI_HTML=src/webui.html node tests/screen_theme.cjs
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {chromium} = require('playwright-core');
const html = fs.readFileSync(process.env.WEBUI_HTML, 'utf8');
// The names of the themes in the firmware, one for each number.
const names = fs.readFileSync('src/MiniTheme.h', 'utf8').match(/enum class Theme : uint8_t \{([^}]*)\}/)[1];
const COUNT = names.match(/= \d+/g).length;

(async () => {
  const browser = await chromium.launch();
  try {
    const writes = [], clock = {lang: 'uk', miniScreens: 3, miniTheme: 2};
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
        return route.fulfill({json: {fw: 'USP Mini', mode: 'sta', connected: true, version: '0.6.2'}});
      return route.abort();
    });
    page.setDefaultTimeout(4000);
    await page.goto('http://mock.test/');
    await page.waitForFunction(() => window.configReady);
    await page.locator('nav [data-t="screenSettings"]').click();
    const list = page.locator('#miniTheme');
    assert.equal(await list.inputValue(), '2');
    // Every theme of the firmware can be chosen, and no other.
    assert.deepEqual(await list.locator('option').evaluateAll(all => all.map(o => Number(o.value))),
      Array.from({length: COUNT}, (_, i) => i));
    await list.selectOption('4');
    await page.locator('#saveSettings').click();
    await page.waitForFunction(() => !document.getElementById('saveSettings').disabled);
    assert.equal(writes[0].clock.miniTheme, 4);
  } finally {
    await browser.close();
  }
  console.log('PASS: the colour theme is shown and saved');
})().catch(e => { console.error(e); process.exit(1); });
