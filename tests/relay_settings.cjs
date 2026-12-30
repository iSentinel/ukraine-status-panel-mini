// Offline Chromium test of the card "Own alert server" (Alerts tab): what
// the page saves for it and its line on Status.
// Needs: USP_MINI_ALERT_RELAY
// Point WEBUI_HTML at src/webui.html:
//   WEBUI_HTML=src/webui.html node tests/relay_settings.cjs
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {chromium} = require('playwright-core');
const html = fs.readFileSync(process.env.WEBUI_HTML, 'utf8');
const KEY = 'aB3dE5gH7jK9mN1pQ2sT4vW6xY8zA0cD';

// Open the page of a panel whose stored settings have this "alertRelay"
// (undefined: a firmware without the feature).
async function openPage(browser, alertRelay) {
  const page = await browser.newPage();
  const state = {mode: 'mini', brightness: 60, chip: 'esp8266', rotation: 0, apPassSet: true,
    clock: {lang: 'en', miniScreens: 3}, alertRelay};
  page.on('pageerror', e => { throw e; });
  await page.route('**/*', async route => {
    const path = new URL(route.request().url()).pathname;
    if (path === '/') return route.fulfill({contentType: 'text/html; charset=utf-8', body: html});
    if (path === '/api/config') return route.fulfill({json: state});
    if (path === '/api/status') {
      return route.fulfill({json: {fw: 'USP Mini', mode: 'sta', connected: true, version: '0.6.2'}});
    }
    return route.abort();
  });
  page.panel = state;   // what the panel has stored
  page.setDefaultTimeout(4000);
  await page.goto('http://mock.test/');
  await page.waitForFunction(() => window.configReady);
  return page;
}

// Fill the card and return what the page would save, or the error text.
function settings(page, fields) {
  return page.evaluate(f => {
    document.getElementById('relayOn').checked = f.on;
    document.getElementById('relayHost').value = f.host;
    document.getElementById('relayPort').value = f.port;
    document.getElementById('relayKey').value = f.key;
    try { return {saved: relaySettings()}; } catch (e) { return {error: e.message}; }
  }, fields);
}

const cardHidden = page => page.evaluate(() => document.getElementById('relayCard').hidden);

async function newServer(browser) {
  const page = await openPage(browser, {enabled: false, host: '', port: 8642, keySet: false});
  assert.equal(await cardHidden(page), false);
  const good = {on: true, host: '192.168.1.10', port: '8642', key: KEY};
  assert.deepEqual((await settings(page, good)).saved,
    {enabled: true, host: '192.168.1.10', port: 8642, key: KEY});
  for (const host of ['', 'relay.local', '10.1.2.256']) {
    assert.match((await settings(page, {...good, host})).error, /address/, host);
  }
  for (const port of ['0', '65536', '1.5', '']) {
    assert.match((await settings(page, {...good, port})).error, /port/i, port);
  }
  for (const key of ['', KEY.slice(1), KEY.slice(1) + '-']) {
    assert.match((await settings(page, {...good, key})).error, /key/, key);
  }
  // Switched off, empty fields are fine.
  assert.deepEqual((await settings(page, {on: false, host: '', port: '8642', key: ''})).saved,
    {enabled: false, host: '', port: 8642});
  await page.close();
}

// The box that deletes the key: only there while a key is stored.
async function removedKey(browser) {
  const boxHidden = page => page.evaluate(() => document.getElementById('relayRemoveKeyBox').hidden);
  const server = {enabled: false, host: '192.168.1.10', port: 8642};
  const empty = await openPage(browser, {...server, keySet: false});
  assert.equal(await boxHidden(empty), true);
  await empty.close();
  const page = await openPage(browser, {...server, keySet: true});
  assert.equal(await boxHidden(page), false);
  await page.evaluate(() => { document.getElementById('relayRemoveKey').checked = true; });
  const off = {on: false, host: server.host, port: '8642', key: ''};
  assert.deepEqual((await settings(page, off)).saved, {...server, removeKey: true});
  // The server cannot be used without a key, so it is switched off as well.
  assert.deepEqual((await settings(page, {...off, on: true})).saved, {...server, removeKey: true});
  // A new key counts more than the box.
  assert.deepEqual((await settings(page, {...off, on: true, key: KEY})).saved,
    {...server, enabled: true, key: KEY});
  // Loaded again after the save: nothing is ticked.
  await page.evaluate(() => relayLoad({keySet: false}));
  assert.equal(await boxHidden(page), true);
  assert.equal(await page.evaluate(() => document.getElementById('relayRemoveKey').checked), false);
  await page.close();
}

// The key of a server in use is deleted, the page is opened again and another
// setting is saved. The panel is a stand-in that keeps what it is sent.
async function saveAfterRemoval(browser) {
  const page = await openPage(browser, {enabled: true, host: '192.168.1.10', port: 8642, keySet: true});
  const writes = [];
  const save = async fields => {
    await page.evaluate(f => {
      for (const id in f) {
        const e = document.getElementById(id);
        if (e.type === 'checkbox') e.checked = f[id]; else e.value = f[id];
      }
      return saveAll();
    }, fields);
  };
  await page.route('**/api/config', route => {
    const request = route.request();
    if (request.method() !== 'POST') return route.fallback();
    const sent = request.postDataJSON();
    writes.push(sent);
    const {removeKey, ...relay} = sent.alertRelay || {};
    Object.assign(page.panel.alertRelay, relay, removeKey ? {enabled: false, keySet: false} : {});
    return route.fulfill({json: {ok: true}});
  });
  await save({relayRemoveKey: true});
  assert.equal(writes.length, 1);
  assert.equal(writes[0].alertRelay.removeKey, true);
  assert.equal(writes[0].alertRelay.enabled, false);
  await page.reload();
  await page.waitForFunction(() => window.configReady);
  assert.equal(await page.evaluate(() => document.getElementById('relayOn').checked), false);
  await save({brightness: 40});
  assert.equal(writes.length, 2, 'the next save goes through');
  assert.equal('removeKey' in (writes[1].alertRelay || {}), false);
  await page.close();
}

async function storedServer(browser) {
  const page = await openPage(browser, {enabled: true, host: '192.168.1.10', port: 9000, keySet: true});
  // The stored values are shown; an empty key field keeps the stored key.
  assert.deepEqual(await page.evaluate(() => relaySettings()),
    {enabled: true, host: '192.168.1.10', port: 9000});
  const line = status => page.evaluate(s => relayStatus(s), status);
  assert.match(await line({miniRelayOnline: true, miniRelayError: ''}), /^connected/);
  assert.match(await line({miniRelayOnline: false, miniRelayError: ''}), /^waiting/);
  assert.match(await line({miniRelayOnline: false, miniRelayError: 'key'}), /^the keys differ/);
  assert.match(await line({miniRelayOnline: true, miniRelayError: 'no data'}), /cannot confirm the all-clear/);
  await page.close();
}

(async () => {
  const browser = await chromium.launch();
  await newServer(browser);
  await storedServer(browser);
  await removedKey(browser);
  await saveAfterRemoval(browser);
  const other = await openPage(browser, undefined);
  assert.equal(await cardHidden(other), true);
  await browser.close();
  console.log('PASS own alert server: settings and status');
})().catch(e => { console.error(e); process.exit(1); });
