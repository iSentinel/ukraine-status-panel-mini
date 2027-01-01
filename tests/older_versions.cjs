// Offline Chromium check of "Show earlier versions" in the settings page
// (checkOlder() in src/webui.html, #485): going back to an earlier release.
//
// GitHub is made up: the test answers the requests for the lists and the
// files, and the upload to the panel is only noted. Checked:
//   - without the tick only the usual list is read, and nothing older is
//     offered;
//   - with the tick the earlier releases of the panel's own build are
//     offered, the newest first, whatever the order of the list;
//   - entries with a wrong file, of another board or build, repeated ones,
//     test versions and versions that are not older are left out;
//   - a list that is broken, too long, missing or late offers nothing;
//   - the answer of a check is dropped after the tick is changed;
//   - nothing is sent to the panel after "Cancel", with a wrong checksum or
//     after the panel got another firmware, also while the file is being
//     downloaded (the panel itself is asked before the upload);
//   - a panel that changes while its list is read, or before another
//     version is picked, is offered what fits its new firmware;
//   - the panel is asked to run the picked version, and another one after
//     the restart is reported;
//   - the lists in firmware/ are accepted by the page.
//
// Run:  WEBUI_HTML=src/webui.html node tests/older_versions.cjs
const assert = require('node:assert/strict');
const crypto = require('node:crypto');
const fs = require('node:fs');
const path = require('node:path');
const {chromium} = require('playwright-core');
const root = path.join(__dirname, '..');
// The source page only names its shared files, a built page holds them.
const html = fs.readFileSync(process.env.WEBUI_HTML || 'src/webui.html', 'utf8')
  .replace(/^\/\/@include (\S+)$/gm, (_, name) => fs.readFileSync(path.join(root, 'src', name), 'utf8'));

const IMAGE = Buffer.from('made-up firmware');
const SHA = crypto.createHash('sha256').update(IMAGE).digest('hex');
const NONE = 'No earlier version for this build on GitHub';
const INVALID = 'The list on GitHub is not valid';
const UNREADABLE = 'Could not read GitHub';

// One release of a made-up list with the Shelly build of the Ultra.
function release(version, change = {}, build = 'esp8266') {
  return {version, files: {[build]:
    {name: `usp-mini-${version}-shelly.bin`, size: IMAGE.length, sha256: SHA, ...change}}};
}

// What the made-up GitHub answers: file name -> {status, body, wait}.
let github = {};
let asked = [];
// The firmware that the made-up panel reports; null: it does not answer.
let panel = null;

async function answer(route) {
  const url = new URL(route.request().url());
  if (url.hostname === 'mock.test' && url.pathname === '/')
    return route.fulfill({contentType: 'text/html; charset=utf-8', body: html});
  if (url.pathname === '/api/status' && panel) return route.fulfill({json: panel});
  if (url.hostname !== 'raw.githubusercontent.com') return route.abort();
  const name = url.pathname.split('/').pop();
  asked.push(name);
  const {status = 200, body = '', wait} = github[name] || {status: 404};
  if (wait) await wait;
  return route.fulfill({status, body, headers: {'Access-Control-Allow-Origin': '*'}});
}

// Sets the panel's firmware and the tick, and forgets the last offer.
function setPanel(page, version, variant = 'esp8266', older = true) {
  asked = [];
  panel = {version, variant, uptime: 100};
  return page.evaluate(([version, variant, older]) => {
    fwStatus = {version, variant, uptime: 100, at: performance.now()};
    document.getElementById('onlOlder').checked = older;
    onlineClear();
  }, [version, variant, older]);
}

// What the page offers now.
function offer(page) {
  return page.evaluate(() => {
    const shown = id => !document.getElementById(id).hidden;
    return {text: $('onlMsg').textContent, button: shown('onlBtn'),
      versions: shown('onlVersionBox') ? [...$('onlVersion').options].map(o => o.text) : []};
  });
}

async function check(page) {
  await page.evaluate(() => checkOnline());
  await page.waitForFunction(() => !/^Checking/.test($('onlMsg').textContent));
  return offer(page);
}

// The answer to a list, given as an object or as a text.
function setList(list, name = 'history-esp8266.json') {
  github = {[name]: {body: typeof list === 'string' ? list : JSON.stringify(list)}};
}

async function testUsualCheck(page) {
  github = {'latest.json': {body: JSON.stringify(release('0.7.0'))}};
  await setPanel(page, '0.7.1', 'esp8266', false);
  const usual = await check(page);
  assert.deepEqual(asked, ['latest.json']);
  assert.equal(usual.text, 'The panel has a newer version than GitHub: 0.7.0');
  assert.equal(usual.button, false);
}

async function testChoice(page) {
  setList({versions: [release('0.6.2'), release('0.10.0'), release('0.9.0')]});
  await setPanel(page, '0.10.1');
  const found = await check(page);
  assert.deepEqual(asked, ['history-esp8266.json']);
  assert.deepEqual(found.versions, ['0.10.0', '0.9.0', '0.6.2']);
  assert(found.button && found.text.startsWith('0.10.1 → 0.10.0, '));
  await page.evaluate(() => { $('onlVersion').selectedIndex = 2; showOlder(); });
  assert((await offer(page)).text.startsWith('0.10.1 → 0.6.2, '));
  // From a test version back to the release before it, not to the next one.
  setList({versions: [release('0.7.1'), release('0.7.0')]});
  await setPanel(page, '0.7.1-dev2');
  assert.deepEqual((await check(page)).versions, ['0.7.0']);
}

async function testWrongEntries(page) {
  setList({versions: [null, {}, {version: '0.6.0'}, release('0.6.2'), release('0.6.2'),
    release('0.7.0'), release('0.8.0'), release('0.6.1-dev3'), release('00.6.1'),
    release('0.5.1', {sha256: 'abc'}), release('0.5.2', {size: 0}), release('0.5.3', {size: 1044465}),
    release('0.5.4', {name: 'usp-mini-0.5.4.bin'}), release('0.5.5', {}, 'esp8266-nopower'),
    release('0.5.6', {name: 'usp-mini-0.5.6-sdc2-shelly.bin'}, 'sdc2')]});
  await setPanel(page, '0.7.0');
  assert.deepEqual((await check(page)).versions, ['0.6.2']);
}

async function testNothingOffered(page) {
  const nothing = {button: false, versions: []};
  const cases = [['{', INVALID], ['{"versions":{}}', INVALID], ['null', INVALID],
    [JSON.stringify({versions: [release('0.6.2')]}) + ' '.repeat(16384), INVALID],
    [{versions: []}, NONE], [{versions: [release('0.7.0')]}, NONE]];
  for (const [list, text] of cases) {
    setList(list);
    await setPanel(page, '0.7.0');
    assert.deepEqual(await check(page), {text, ...nothing});
  }
  github = {};   // a board without a list
  await setPanel(page, '0.7.0', 'pro');
  assert.deepEqual(await check(page), {text: NONE, ...nothing});
  assert.deepEqual(asked, ['history-pro.json']);
  github = {'history-esp8266.json': {status: 500}};
  await setPanel(page, '0.7.0');
  assert.deepEqual(await check(page), {text: UNREADABLE, ...nothing});
  // A private build has no version to compare with: GitHub is not asked.
  await setPanel(page, 'my build');
  assert.deepEqual(await check(page), {text: NONE, ...nothing});
  assert.deepEqual(asked, []);
}

async function testLateAnswer(page) {
  let send;
  setList({versions: [release('0.6.2')]});
  github['history-esp8266.json'].wait = new Promise(resolve => { send = resolve; });
  await setPanel(page, '0.7.0');
  await page.evaluate(() => checkOnline());
  await page.evaluate(() => $('onlOlder').click());
  const done = page.waitForResponse(/history-esp8266/);
  send();
  await (await done).finished();
  await page.waitForTimeout(100);
  assert.deepEqual(await offer(page), {text: '', button: false, versions: []});
  // No answer at all: the check ends after its time limit.
  github['history-esp8266.json'].wait = new Promise(() => {});
  await setPanel(page, '0.7.0');
  await page.evaluate(() => { FW_LIST_MS = 50; });
  assert.equal((await check(page)).text, UNREADABLE);
  await page.evaluate(() => { FW_LIST_MS = 20000; });
}

// The panel gets another firmware while the page has an offer or waits for one.
async function testPanelChanged(page) {
  const both = release('0.6.2');
  Object.assign(both.files, release('0.6.2', {name: 'usp-mini-0.6.2-nopower.bin'}, 'esp8266-nopower').files);
  const change = () => page.evaluate(() => { fwStatus = {...fwStatus, variant: 'esp8266-nopower'}; });
  const settled = () => page.waitForFunction(() => !/^Checking/.test($('onlMsg').textContent));
  for (const [list, text] of [[both, /^0\.7\.0 → 0\.6\.2, Alerts only/], [release('0.6.2'), new RegExp(NONE)]]) {
    // while the list is read
    let send;
    setList({versions: [list]});
    github['history-esp8266.json'].wait = new Promise(resolve => { send = resolve; });
    await setPanel(page, '0.7.0');
    await page.evaluate(() => checkOnline());
    await change();
    send();
    await settled();
    assert.match((await offer(page)).text, text);
    // before another version is picked
    setList({versions: [list]});
    await setPanel(page, '0.7.0');
    await check(page);
    await change();
    await page.evaluate(() => showOlder());
    await settled();
    assert.match((await offer(page)).text, text);
  }
}

// Presses "Install" for 0.6.2. `sent`: what went to the panel, or null.
// `change` runs in the page before that, `during` here while the file is
// being downloaded.
async function install(page, {agree = true, body = IMAGE, change = () => {}, during} = {}) {
  setList({versions: [release('0.6.2')]});
  github['usp-mini-0.6.2-shelly.bin'] = {body,
    wait: during && new Promise(resolve => setTimeout(() => { during(); resolve(); }, 100))};
  await setPanel(page, '0.7.0');
  await check(page);
  await page.evaluate(change);
  return page.evaluate(async agree => {
    let sent = null, question = '';
    window.confirm = text => { question = text; return agree; };
    window.sendFirmware = (file, name, done, want) => { sent = {size: file.size, name, want}; done(); };
    installOnline();
    while (fwBusy) await new Promise(resolve => setTimeout(resolve, 10));
    return {sent, question, text: $('onlMsg').textContent};
  }, agree);
}

async function testInstall(page) {
  const good = await install(page);
  assert.deepEqual(good.sent, {size: IMAGE.length, name: 'usp-mini-0.6.2-shelly.bin',
    want: {version: '0.6.2', variant: 'esp8266'}});
  assert(good.question.startsWith('0.7.0 → 0.6.2\n\nInstall the earlier version?'));
  const cancelled = await install(page, {agree: false});
  assert.equal(cancelled.sent, null);
  assert(!asked.includes('usp-mini-0.6.2-shelly.bin'));
  const damaged = await install(page, {body: Buffer.from('made-up firmwarE')});
  assert.equal(damaged.sent, null);
  assert.equal(damaged.text, 'Checksum does not match; nothing was installed');
  const replaced = await install(page, {change: () => { fwStatus = {...fwStatus, variant: 'esp8266-nopower'}; }});
  assert.equal(replaced.sent, null);
  assert.equal(replaced.question, '');
  const other = 'The panel has another firmware now; nothing was installed';
  for (const [during, text] of [
    [() => { panel = {...panel, version: '0.7.1'}; }, other],
    [() => { panel = {...panel, variant: 'esp8266-nopower'}; }, other],
    [() => { panel = null; }, 'The panel does not answer; nothing was installed']]) {
    const late = await install(page, {during});
    assert.equal(late.sent, null);
    assert.equal(late.text, text);
  }
}

async function testRestart(page) {
  const text = await page.evaluate(() => {
    panelReturned({version: '0.7.0', variant: 'esp8266'}, {version: '0.6.2', variant: 'esp8266'});
    return $('upMsg').textContent;
  });
  assert.match(text, /0\.7\.0 \(esp8266\).*0\.6\.2 \(esp8266\)/);
}

async function testPublishedLists(page) {
  const folder = path.join(root, 'firmware');
  const names = fs.readdirSync(folder).filter(name => /^history-.*\.json$/.test(name));
  assert(names.length > 0);
  for (const name of names) {
    const body = fs.readFileSync(path.join(folder, name), 'utf8'), {versions} = JSON.parse(body);
    for (const build of Object.keys(versions[0].files)) {
      setList(body, name);
      await setPanel(page, '999.0.0', build);
      assert.deepEqual((await check(page)).versions,
        versions.filter(m => m.files[build]).map(m => m.version), `${name}, ${build}`);
    }
  }
}

async function main() {
  const browser = await chromium.launch();
  try {
    const page = await browser.newPage();
    await page.route('**/*', answer);
    await page.goto('http://mock.test/');
    await page.evaluate(() => { statusHold(); applyLang('en'); });   // no status requests
    for (const test of [testUsualCheck, testChoice, testWrongEntries, testNothingOffered,
      testLateAnswer, testPanelChanged, testInstall, testRestart, testPublishedLists]) await test(page);
  } finally {
    await browser.close();
  }
  console.log('earlier versions: ok');
}

main().catch(error => { console.error(error); process.exit(1); });
