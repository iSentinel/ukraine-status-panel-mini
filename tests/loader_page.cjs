// Offline Chromium check of the loader's page (src/loader/loader.html):
// the part that asks the panel to download the latest release itself.
//
// The test checks that:
//   1. the Wi-Fi name saved in the chip is filled in, with a hint that the
//      password may stay empty; the hint goes when another name is typed;
//   2. name and password reach the panel unchanged, letters of other
//      alphabets and signs included;
//   3. the page warns that the password goes over an open network;
//   4. the networks the panel found can be chosen from a list, the strongest
//      first and each name once; a name can still be typed;
//   5. a refusal and the reason of the last failure are shown in words.
//
// Run:  node tests/loader_page.cjs
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const {chromium} = require('playwright-core');

const SRC = path.join(__dirname, '..', 'src');
const html = fs.readFileSync(path.join(SRC, 'loader/loader.html'), 'utf8')
  .replace('//@include web/sha256.js', () => fs.readFileSync(path.join(SRC, 'web/sha256.js'), 'utf8'));

// Opens the page of a loader. `info` is added to its facts, `answer` is
// its reply to the request; the received forms are collected in `asked`.
async function openLoader(browser, {info = {}, answer = {status: 200, body: 'ok'}} = {}) {
  const page = await browser.newPage({locale: 'en-US'});
  const asked = [];
  const errors = [];
  page.on('pageerror', e => errors.push(e.message));
  await page.route('**/*', route => {
    const url = new URL(route.request().url());
    if (url.pathname === '/') return route.fulfill({contentType: 'text/html; charset=utf-8', body: html});
    if (url.pathname === '/info') {
      return route.fulfill({json: {version: '0.6.1', room: 1044480, saved: '', fault: '', ...info}});
    }
    if (url.pathname === '/online') {
      asked.push(Object.fromEntries(new URLSearchParams(route.request().postData())));
      return route.fulfill(answer);
    }
    return route.abort();
  });
  page.setDefaultTimeout(4000);
  await page.goto('http://mock.test/');
  await page.waitForFunction(() => document.getElementById('ver').textContent.includes('0.6.1'));
  return {page, asked, errors};
}

async function main() {
  const browser = await chromium.launch();
  try {
    // 1. The saved network.
    let {page, asked, errors} = await openLoader(browser, {info: {saved: 'Дім 2.4'}});
    assert.equal(await page.inputValue('#netName'), 'Дім 2.4');
    assert(await page.isVisible('#netSaved'), 'no hint about the saved password');
    await page.fill('#netName', 'Other');
    assert(!await page.isVisible('#netSaved'), 'the hint stays for another network');

    // 2. What is typed arrives unchanged.
    await page.fill('#netName', 'Кафе & Ко');
    await page.fill('#netPass', 'a+b %=&пароль');
    await page.click('#netGo');
    await page.waitForSelector('#netMsg.good');
    assert.deepEqual(asked, [{name: 'Кафе & Ко', password: 'a+b %=&пароль'}]);
    assert(await page.isDisabled('#netGo'), 'the button can be pressed twice');
    assert.deepEqual(errors, []);
    await page.close();

    // 3. The warning, in each language.
    ({page, errors} = await openLoader(browser));
    for (const [lang, word] of [['en', 'open'], ['uk', 'відкрита'], ['ru', 'открыта']]) {
      await page.click(`[data-l=${lang}]`);
      assert((await page.innerText('#netWarn')).includes(word), 'no warning in ' + lang);
    }
    assert.deepEqual(errors, []);
    await page.close();

    // 4. The list of networks. A name is only text, never markup.
    const odd = '<b>Кафе & Ко</b>';
    ({page, asked, errors} = await openLoader(browser, {info: {saved: 'Home', networks: [
      {name: odd, rssi: -80}, {name: 'Home', rssi: -70}, {name: 'Near', rssi: -40}, {name: 'Home', rssi: -50},
    ]}}));
    const names = await page.$$eval('#netList option', all => all.map(option => option.value));
    assert.deepEqual(names, ['', 'Near', 'Home', odd]);
    assert.equal(await page.inputValue('#netList'), 'Home');
    await page.fill('#netPass', 'old');
    await page.selectOption('#netList', odd);
    assert.equal(await page.inputValue('#netName'), odd);
    assert.equal(await page.inputValue('#netPass'), '', 'the password of another network stays');
    assert(!await page.isVisible('#netSaved'), 'the hint stays for another network');
    await page.fill('#netName', 'Hidden');
    assert.equal(await page.inputValue('#netList'), '');
    await page.selectOption('#netList', 'Home');
    assert(await page.isVisible('#netSaved'), 'no hint for the saved network');
    await page.selectOption('#netList', odd);
    await page.click('#netGo');
    await page.waitForSelector('#netMsg.good');
    assert.deepEqual(asked, [{name: odd, password: ''}]);
    assert.deepEqual(errors, []);
    await page.close();

    // 5. A refusal, then the reason of the last failure, in each language.
    ({page, errors} = await openLoader(browser, {answer: {status: 400, body: 'wifi-form'}}));
    assert(!await page.isVisible('#netSaved'), 'a hint without a saved network');
    assert(!await page.isVisible('#netPick'), 'an empty list is shown');
    await page.click('#netGo');
    await page.waitForSelector('#netMsg.bad');
    assert.match(await page.innerText('#netMsg'), /Enter the Wi-Fi name/);
    assert(!await page.isDisabled('#netGo'), 'no second try after a refusal');
    assert.deepEqual(errors, []);
    await page.close();
    for (const fault of ['wifi', 'time', 'list', 'download', 'memory', 'flash', 'sha256']) {
      ({page, errors} = await openLoader(browser, {info: {fault}}));
      const texts = await page.evaluate(key => Object.values(TX).map(table => table[key]), fault);
      assert(texts.every(Boolean), 'no text in some language for ' + fault);
      assert((await page.innerText('#netMsg')).startsWith(texts[0]), 'the reason is not shown: ' + fault);
      assert.deepEqual(errors, []);
      await page.close();
    }
  } finally {
    await browser.close();
  }
  console.log('loader page: all checks passed');
}

main().catch(error => {
  console.error(error);
  process.exit(1);
});
