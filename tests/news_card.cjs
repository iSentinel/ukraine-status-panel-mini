// Offline Chromium check of the card "What is new" on the Status tab.
//
// The test checks that:
//   1. the card names the version of src/config.h, so that a new version
//      never goes out with the news of the last one;
//   2. it is shown when the panel says so, whole in the language of the
//      page: Ukrainian, Russian or English;
//   3. its button tells the panel and hides the card; when the panel could
//      not save that, the card stays;
//   4. a panel without news, or with older firmware, does not show it;
//   5. a page left open while the panel was updated from another browser
//      does not show its old texts as the news of the new version.
//
// Run:  WEBUI_HTML=src/webui.html node tests/news_card.cjs
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const {chromium} = require('playwright-core');
const html = fs.readFileSync(process.env.WEBUI_HTML || 'src/webui.html', 'utf8');
const config = fs.readFileSync(path.join(__dirname, '../src/config.h'), 'utf8');
const VERSION = config.match(/#define FW_VERSION\s+"([\d.]+)"/)[1];

const TITLES = {en: 'What is new in ', uk: 'Що нового в ', ru: 'Что нового в '};

// Opens the page in the language `lang`. `news`: the field miniNews of the
// status (undefined: older firmware). `code`: the answer to the button.
// `version`: the firmware the panel reports.
async function openPanel(browser, {lang = 'en', news, code = 200, version = VERSION} = {}) {
  const page = await browser.newPage();
  const seen = {errors: [], posts: 0, version};
  page.on('pageerror', e => seen.errors.push(e.message));
  await page.route('**/*', route => {
    const url = new URL(route.request().url()).pathname;
    if (url === '/') return route.fulfill({contentType: 'text/html; charset=utf-8', body: html});
    if (url === '/api/config') {
      return route.fulfill({json: {mode: 'mini', brightness: 60, chip: 'esp8266', rotation: 0,
        auth: {user: 'admin', passSet: true}, clock: {lang, miniScreens: 11}}});
    }
    if (url === '/api/status') {
      return route.fulfill({json: {fw: 'USP Mini', mode: 'sta', connected: true,
        version: seen.version, miniNews: news}});
    }
    if (url === '/api/news/seen' && route.request().method() === 'POST') {
      seen.posts++;
      return route.fulfill({status: code, json: code === 200 ? {ok: true} : {ok: false, error: 'Not saved'}});
    }
    return route.abort();
  });
  page.setDefaultTimeout(4000);
  await page.goto('http://mock.test/');
  await page.waitForFunction(() => window.configReady &&
    document.getElementById('statusBox').textContent.includes('USP Mini'));
  return {page, seen};
}

async function main() {
  const browser = await chromium.launch();
  try {
    // 1 and 2. The version and the languages.
    for (const [lang, title] of Object.entries(TITLES)) {
      const {page, seen} = await openPanel(browser, {lang, news: true});
      const card = page.locator('#newsCard');
      assert(await card.isVisible(), 'no card in ' + lang);
      assert.equal(await card.locator('h2').textContent(), title + VERSION,
        'write the news of this version in the card (src/webui.html)');
      const lines = await card.locator('li, button, a').allTextContents();
      assert(lines.length >= 4);
      for (const line of lines) {
        assert(!line.includes(' / '), 'not in one language: ' + line);
        assert.equal(/[А-Яа-яІіЇїЄєҐґЁё]/.test(line), lang !== 'en', line);
      }
      assert.deepEqual(seen.errors, []);
      await page.close();
    }

    // 3. The button.
    let {page, seen} = await openPanel(browser, {news: true});
    await page.click('#newsCard button');
    await page.waitForFunction(() => document.getElementById('newsCard').hidden);
    assert.equal(seen.posts, 1);
    await page.close();
    ({page, seen} = await openPanel(browser, {news: true, code: 503}));
    await page.click('#newsCard button');
    await page.waitForFunction(() => document.getElementById('toast').classList.contains('show'));
    assert(await page.isVisible('#newsCard'), 'the card is gone though nothing was saved');
    await page.close();

    // 4. No news.
    for (const news of [false, undefined]) {
      ({page} = await openPanel(browser, {news}));
      assert(!await page.isVisible('#newsCard'), 'a card without news');
      await page.close();
    }

    // 5. A test build has the news of its version; then the panel is updated.
    ({page, seen} = await openPanel(browser, {news: true, version: VERSION + '-dev1'}));
    assert(await page.isVisible('#newsCard'), 'no card in a test build');
    seen.version = '999.0.0';
    await page.evaluate(() => loadStatus());
    await page.waitForFunction(() => document.getElementById('newsCard').hidden);
    assert.equal(seen.posts, 0);
    assert.deepEqual(seen.errors, []);
    await page.close();
  } finally {
    await browser.close();
  }
  console.log('news card: ok');
}

main().catch(error => { console.error(error); process.exit(1); });
