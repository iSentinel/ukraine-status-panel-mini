// Offline Chromium test of "Settings backup" on the System tab: export
// and import of the settings, in the three page languages.
//
// Run: WEBUI_HTML=src/webui.html node tests/settings_backup.cjs
//
// The panel is made up by this test, so no panel and no network are needed.
// The test checks that:
//   1. "Export settings" downloads /api/export without any question, so the
//      file has no passwords;
//   2. "Full copy with passwords" first warns in the page language; only
//      after "OK" it downloads /api/export?secrets=1, after "Cancel" nothing;
//      while the panel has no page password, it only says in the page
//      language that one is needed, asks nothing and downloads nothing,
//      and so it does again after the password is removed;
//   3. "Import & reboot" without a file, or with a file that is not JSON,
//      only shows a note in the page language and sends nothing;
//   4. a JSON file is sent to /api/import exactly as it is, as JSON, only
//      after the owner agreed to the restart; after "Cancel" nothing is sent;
//   5. a refused import shows the reason of the panel, a failed request a
//      note, and in both cases the page is not reloaded;
//   6. after a good import the page is reloaded 8 seconds later, not before.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {chromium} = require('playwright-core');
const html = fs.readFileSync(process.env.WEBUI_HTML, 'utf8');

// A small settings file as the panel exports it.
const BACKUP = '{"mode":"mini","brightness":40,"clock":{"lang":"en"}}\n';
// The full copy differs from it, so the test can tell the two downloads
// apart.
const FULL_BACKUP = '{"mode":"mini","wifi":[{"ssid":"Home","pass":"x"}]}\n';

// Texts the owner sees, by page language.
const TEXT = {
  en: {warn: 'The file will hold your Wi-Fi passwords', pick: 'Pick a config',
    notJson: 'Not valid JSON', done: 'Imported, rebooting',
    failed: 'Import failed',
    lost: 'The panel did not answer', needPass: 'First set a page password', reboot: 'Apply this configuration and reboot?'},
  uk: {warn: 'У файлі будуть ваші паролі Wi-Fi', pick: 'Спершу виберіть файл',
    notJson: 'Файл не є правильним JSON', done: 'Імпортовано',
    failed: 'Не вдалося імпорт',
    lost: 'Панель не відповіла', needPass: 'Спершу задайте нижче пароль',
    reboot: 'Застосувати ці налаштування й перезавантажити?'},
  ru: {warn: 'В файле будут ваши пароли Wi-Fi', pick: 'Сначала выберите файл',
    notJson: 'Файл не является правильным JSON', done: 'Импортировано',
    failed: 'Не удалось импорт',
    lost: 'Панель не ответила', needPass: 'Сначала задайте ниже пароль',
    reboot: 'Применить эти настройки и перезагрузить?'},
};

// Opens the System tab against a made-up panel. `panel.importAnswer` says
// how the panel answers an import: 'ok', 'refuse' or 'fail'. Returns the
// page; `panel` collects the export downloads, imports and questions.
async function openPage(browser, lang, panel) {
  const page = await browser.newPage({viewport: {width: 900, height: 900}});
  page.on('pageerror', (e) => panel.errors.push(e.message));
  page.on('dialog', (d) => {
    panel.questions.push(d.message());
    return panel.agree ? d.accept() : d.dismiss();
  });
  await page.route('**/*', (route) => answer(route, lang, panel));
  await page.clock.install();
  page.setDefaultTimeout(4000);
  await page.goto('http://mock.test/');
  await page.waitForFunction(() => window.configReady);
  await page.locator('nav [data-t="update"]').click();
  return page;
}

// Answers one request of the page like a panel would.
function answer(route, lang, panel) {
  const req = route.request();
  const url = new URL(req.url());
  if (url.pathname === '/') {
    panel.loads++;
    return route.fulfill({contentType: 'text/html; charset=utf-8', body: html});
  }
  if (url.pathname === '/api/config' && req.method() === 'POST') {
    // The only change this test makes: the page password is removed.
    panel.passSet = false;
    return route.fulfill({json: {ok: true}});
  }
  if (url.pathname === '/api/config') {
    return route.fulfill({json: {mode: 'mini', brightness: 60,
      chip: 'esp8266', rotation: 0, apPassSet: true, clock: {lang},
      auth: {user: 'admin', passSet: panel.passSet}}});
  }
  if (url.pathname === '/api/status') {
    return route.fulfill({json: {fw: 'USP Mini', mode: 'sta',
      connected: true, version: '0.6.1'}});
  }
  if (url.pathname === '/api/export') {
    panel.exports.push(url.search);
    const body = url.search ? FULL_BACKUP : BACKUP;
    return route.fulfill({body, headers: {'Content-Type':
      'application/json', 'Content-Disposition':
      'attachment; filename="usp-mini-config.json"'}});
  }
  if (url.pathname === '/api/import') return answerImport(route, panel);
  return route.abort();
}

// Answers /api/import as set in `panel.importAnswer`.
function answerImport(route, panel) {
  const req = route.request();
  panel.imports.push({body: req.postData(),
    type: req.headers()['content-type']});
  if (panel.importAnswer === 'fail') return route.abort();
  if (panel.importAnswer === 'refuse') {
    return route.fulfill({status: 400, json: {error: 'Wrong board'}});
  }
  return route.fulfill({json: {ok: true}});
}

// A fresh record of what the made-up panel saw.
function newPanel() {
  return {agree: true, passSet: true, importAnswer: 'ok', errors: [], questions: [],
    exports: [], imports: [], loads: 0};
}

// Waits for the note at the bottom of the page and returns its text.
async function note(page) {
  const toast = page.locator('#toast.show');
  await toast.waitFor({state: 'visible'});
  const text = await toast.textContent();
  await page.evaluate(() => document.getElementById('toast')
    .classList.remove('show'));
  return text;
}

// Picks a file in the import field; `text` is its content.
async function pickFile(page, text) {
  await page.locator('#cfgFile').setInputFiles({name: 'backup.json',
    mimeType: 'application/json', buffer: Buffer.from(text)});
}

// The "Import & reboot" button (its text changes with the page language).
function importButton(page) {
  return page.locator('button[onclick="importCfg()"]');
}

// Lets the page run for `ms` milliseconds of its own (made-up) time.
// Then waits a little real time, so that a reload it started reaches the
// made-up panel before the test looks.
async function wait(page, ms) {
  await page.clock.runFor(ms);
  await page.waitForTimeout(300);
}

// Presses `button`, waits for the file the browser downloads, checks its
// name and returns its content.
async function download(page, button) {
  const [file] = await Promise.all([page.waitForEvent('download'),
    button.click()]);
  assert.equal(file.suggestedFilename(), 'usp-mini-config.json');
  return fs.readFileSync(await file.path(), 'utf8');
}

// Checks 1 and 2: the plain export and the full copy with passwords.
async function checkExport(browser, lang) {
  const panel = newPanel();
  const page = await openPage(browser, lang, panel);
  const plain = page.locator('button[onclick="exportCfg(false)"]');
  assert.equal(await download(page, plain), BACKUP, lang + ': plain file');
  assert.deepEqual(panel.questions, [], lang + ': plain export asks nothing');
  const full = page.locator('button[onclick="exportCfg(true)"]');
  panel.agree = false;
  await full.click();
  assert.equal(panel.questions.length, 1, lang + ': full copy warns');
  assert.ok(panel.questions[0].startsWith(TEXT[lang].warn),
    lang + ': warning in the page language: ' + panel.questions[0]);
  panel.agree = true;
  assert.equal(await download(page, full), FULL_BACKUP, lang + ': full file');
  assert.deepEqual(panel.exports, ['', '?secrets=1'], lang + ': downloads');
  assert.deepEqual(panel.errors, []);
  await page.close();
}

// Presses "Full copy with passwords" on a panel without a page password and
// checks that the page only explains what to do.
async function checkRefused(page, lang, panel) {
  const asked = panel.questions.length;
  await page.locator('button[onclick="exportCfg(true)"]').click();
  assert.ok((await note(page)).startsWith(TEXT[lang].needPass),
    lang + ': page password needed');
  assert.equal(panel.questions.length, asked, lang + ': nothing asked');
  assert.deepEqual(panel.exports, [], lang + ': nothing downloaded');
  assert.equal(await page.evaluate(() => document.activeElement.id),
    'authPass', lang + ': the password field is ready');
}

// Check 2 without a page password: none was ever set, or it was removed
// while the page was open. The plain export works in both cases.
async function checkExportNoPassword(browser, lang) {
  for (const passSet of [false, true]) {
    const panel = newPanel();
    panel.passSet = passSet;
    const page = await openPage(browser, lang, panel);
    if (passSet) {
      await page.locator('#authRemoveBtn').click();
      await note(page);
    }
    await checkRefused(page, lang, panel);
    const plain = page.locator('button[onclick="exportCfg(false)"]');
    assert.equal(await download(page, plain), BACKUP, lang + ': plain file');
    assert.deepEqual(panel.errors, []);
    await page.close();
  }
}

// Waits up to 2 seconds until `ready()` is true: some answers of the page
// come a moment later (the file is read first).
async function until(page, ready) {
  for (let i = 0; i < 40 && !ready(); i++) await page.waitForTimeout(50);
}

// Check 3: no file, and a file that is not JSON.
async function checkBadFile(browser, lang) {
  const panel = newPanel();
  const page = await openPage(browser, lang, panel);
  const button = importButton(page);
  await button.click();
  assert.ok((await note(page)).startsWith(TEXT[lang].pick),
    lang + ': no file picked');
  await pickFile(page, '{"mode": "mini",');
  await button.click();
  assert.ok((await note(page)).startsWith(TEXT[lang].notJson),
    lang + ': file is not JSON');
  assert.deepEqual(panel.questions, [], lang + ': nothing asked');
  assert.deepEqual(panel.imports, [], lang + ': nothing sent');
  assert.deepEqual(panel.errors, []);
  await page.close();
}

// Checks 4 and 6: "Cancel" sends nothing; "OK" sends the file as it is,
// and the page is reloaded 8 seconds later.
async function checkGoodImport(browser, lang) {
  const panel = newPanel();
  const page = await openPage(browser, lang, panel);
  const button = importButton(page);
  await pickFile(page, BACKUP);
  panel.agree = false;
  await button.click();
  await until(page, () => panel.questions.length > 0);
  assert.deepEqual(panel.questions, [TEXT[lang].reboot],
    lang + ': restart question in the page language');
  assert.deepEqual(panel.imports, [], lang + ': cancelled import sent');
  panel.agree = true;
  await button.click();
  assert.ok((await note(page)).startsWith(TEXT[lang].done),
    lang + ': import done');
  assert.deepEqual(panel.imports, [{body: BACKUP,
    type: 'application/json'}], lang + ': file sent as it is');
  await wait(page, 7000);
  assert.equal(panel.loads, 1, lang + ': reloaded too early');
  await wait(page, 1500);
  await page.waitForFunction(() => window.configReady);
  assert.equal(panel.loads, 2, lang + ': page reloaded after the import');
  assert.deepEqual(panel.errors, []);
  await page.close();
}

// Check 5: the panel refuses the file, or the request fails.
async function checkFailedImport(browser, lang) {
  for (const importAnswer of ['refuse', 'fail']) {
    const panel = newPanel();
    panel.importAnswer = importAnswer;
    const page = await openPage(browser, lang, panel);
    await pickFile(page, BACKUP);
    await importButton(page).click();
    const text = await note(page);
    // Without an answer the panel may still have taken the file (#473).
    const start = importAnswer === 'fail' ? TEXT[lang].lost : TEXT[lang].failed;
    assert.ok(text.startsWith(start), lang + ': ' + text);
    if (importAnswer === 'refuse') {
      assert.ok(text.endsWith('Wrong board'), lang + ': reason ' + text);
    }
    await wait(page, 10000);
    assert.equal(panel.loads, 1, lang + ': reloaded after a failed import');
    assert.deepEqual(panel.errors, []);
    await page.close();
  }
}

(async () => {
  const browser = await chromium.launch({headless: true});
  try {
    for (const lang of ['en', 'uk', 'ru']) {
      await checkExport(browser, lang);
      await checkExportNoPassword(browser, lang);
      await checkBadFile(browser, lang);
      await checkGoodImport(browser, lang);
      await checkFailedImport(browser, lang);
    }
    console.log('PASS: settings export and import in en, uk and ru');
  } finally {
    await browser.close();
  }
})().catch((e) => {
  console.error(e);
  process.exitCode = 1;
});
