// Offline Chromium check of the wait after a firmware upload
// (waitForPanel() in src/webui.html, #491).
//
// The browser's clock is a made-up one, so two minutes pass at once. The
// made-up panel answers /api/status after a fixed time. Checked:
//   - a panel that needs several seconds for its answer is still found;
//   - only one request runs at a time, and none after the wait is over;
//   - a panel that did not restart is never taken for a restarted one, also
//     when its answers are slow;
//   - without a usable answer the wait ends after two minutes.
//
// Run:  WEBUI_HTML=src/webui.html node tests/update_wait.cjs
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {chromium} = require('playwright-core');
const html = fs.readFileSync(process.env.WEBUI_HTML || 'src/webui.html', 'utf8');

const WAIT_MS = 120000;
const UPTIME_BEFORE = 300;   // seconds, just before the restart

// Starts one wait in the page. `delay`: time until the answer is there;
// `restarts`: the panel's uptime starts again from zero.
function startWait({delay, restarts, uptimeBefore}) {
  const begun = Date.now();
  const seen = window.seen = {requests: 0, running: 0, most: 0, endedAt: null, found: null};
  window.fetch = (url, {signal}) => new Promise((resolve, reject) => {
    seen.requests++;
    seen.most = Math.max(seen.most, ++seen.running);
    const uptime = (restarts ? 0 : uptimeBefore) + (Date.now() - begun) / 1000;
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
  waitForPanel({uptime: uptimeBefore, at: begun}, null, () => { seen.endedAt = Date.now() - begun; });
}

async function wait(page, delay, restarts) {
  await page.evaluate(startWait, {delay, restarts, uptimeBefore: UPTIME_BEFORE});
  // In steps, so that promises between two timers can finish.
  for (let passed = 0; passed < WAIT_MS + 15000; passed += 100) await page.clock.runFor(100);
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
  } finally {
    await browser.close();
  }
  console.log('wait after an update: ok');
}

main().catch(error => { console.error(error); process.exit(1); });
