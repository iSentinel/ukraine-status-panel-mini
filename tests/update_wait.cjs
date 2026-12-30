// Offline Chromium check of the wait after a firmware upload
// (sendFirmware() and waitForPanel() in src/webui.html, #491).
//
// The browser's clock is a made-up one, so two minutes pass at once. The
// made-up panel answers /api/status after a fixed time. Checked:
//   - a panel that needs several seconds for its answer is still found;
//   - only one request runs at a time, and none after the wait is over;
//   - a panel that did not restart is never taken for a restarted one, also
//     when its answers are slow;
//   - without a usable answer the wait ends after two minutes;
//   - setting the computer's clock during the wait changes nothing (#511);
//   - without a status from before the upload, a panel that did not restart
//     is not taken for a restarted one, and one that did is found (#511).
//
// Run:  WEBUI_HTML=src/webui.html node tests/update_wait.cjs
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {chromium} = require('playwright-core');
const html = fs.readFileSync(process.env.WEBUI_HTML || 'src/webui.html', 'utf8');

const WAIT_MS = 120000;
const UPTIME_BEFORE = 300;   // seconds, just before the restart

const UPLOAD_MS = 20000;

// Starts one upload in the page. `delay`: time until an answer is there;
// `restarts`: the panel's uptime starts again from zero after the upload;
// `known`: the page had a status before the upload; `jump`: by how much the
// computer's clock is set forward or back during the wait. The panel has a
// clock of its own, which does not jump.
function startUpload({delay, restarts, known, jump, uptimeBefore, uploadMs}) {
  const realDate = window.realDate = window.realDate || Date.now;
  Date.now = realDate;
  const start = performance.now(), begun = start + uploadMs;
  const seen = window.seen = {requests: 0, running: 0, most: 0, endedAt: null, found: null};
  window.fetch = (url, {signal}) => new Promise((resolve, reject) => {
    seen.requests++;
    seen.most = Math.max(seen.most, ++seen.running);
    const uptime = restarts ? (performance.now() - begun) / 1000
      : uptimeBefore + (performance.now() - start) / 1000;
    const timer = setTimeout(() => {
      seen.running--;
      resolve({json: async () => ({version: '0.7.0', variant: 'sdc2', uptime})});
    }, delay);
    signal.addEventListener('abort', () => {
      if (seen.found || !seen.running) return;
      clearTimeout(timer);
      seen.running--;
      reject(new Error('aborted'));
    });
  });
  window.panelReturned = status => { seen.found = status; };
  // The upload itself always succeeds.
  window.XMLHttpRequest = function() {
    this.upload = {};
    this.open = () => {};
    this.send = () => setTimeout(() => { this.status = 200; this.onload(); }, uploadMs);
  };
  fwStatus = known ? {version: '0.6.2', variant: 'sdc2', uptime: uptimeBefore, at: start} : null;
  sendFirmware(new Blob(['x']), 'x.bin', () => { seen.endedAt = performance.now() - begun; }, null);
  setTimeout(() => { Date.now = () => realDate() + jump; }, uploadMs + 1500);
}

async function wait(page, delay, restarts, {known = true, jump = 0} = {}) {
  await page.evaluate(startUpload, {delay, restarts, known, jump,
    uptimeBefore: UPTIME_BEFORE, uploadMs: UPLOAD_MS});
  // In steps, so that promises between two timers can finish.
  for (let passed = 0; passed < UPLOAD_MS + WAIT_MS + 15000; passed += 100) await page.clock.runFor(100);
  return page.evaluate(() => window.seen);
}

async function main() {
  const browser = await chromium.launch();
  try {
    const page = await browser.newPage();
    await page.clock.install();
    await page.route('**/*', route => new URL(route.request().url()).pathname === '/'
      ? route.fulfill({contentType: 'text/html; charset=utf-8', body: html}) : route.abort());
    await page.goto('http://mock.test/');
    await page.evaluate(() => statusHold());   // no other status requests

    for (const delay of [200, 3100, 4700, 7900]) {
      const seen = await wait(page, delay, true);
      assert(seen.found, `answer after ${delay} ms: the panel was not found`);
      assert.equal(seen.requests, 1);
      assert(seen.endedAt >= 3000 + delay && seen.endedAt <= 3300 + delay);
    }
    for (const [delay, restarts] of [[9200, true], [200, false], [4700, false], [7900, false]]) {
      const seen = await wait(page, delay, restarts);
      assert.equal(seen.found, null, `answer after ${delay} ms, restart: ${restarts}`);
      assert(seen.endedAt >= WAIT_MS && seen.endedAt <= WAIT_MS + 300);
      assert.equal(seen.most, 1);
      assert.equal(seen.running, 0);
    }
    const special = [{jump: 10000}, {jump: -60000}, {jump: 3600000}, {known: false}];
    for (const how of special) {
      const back = await wait(page, 200, true, how);
      assert(back.found, `not found: ${JSON.stringify(how)}`);
      assert(back.endedAt <= 3500);
      const same = await wait(page, 200, false, how);
      assert.equal(same.found, null, `wrongly confirmed: ${JSON.stringify(how)}`);
      assert(same.endedAt >= WAIT_MS && same.endedAt <= WAIT_MS + 300);
    }
  } finally {
    await browser.close();
  }
  console.log('wait after an update: ok');
}

main().catch(error => { console.error(error); process.exit(1); });
