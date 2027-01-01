#!/usr/bin/env node
// Looks through the whole settings page as a visitor would: every tab, in
// every language, on a phone, a tablet and a computer, in the dark and the
// light theme. Works with the made-up panel or with a real one.
//
// It reports:
//   - errors of the page's script and failed requests;
//   - tabs that are wider than the window, so that they must be scrolled
//     sideways, and buttons whose text does not fit;
//   - buttons and fields without a name (a screen reader says nothing);
//   - two elements with the same id;
//   - how long the page takes until its settings can be changed.
//
// Nothing is changed on a panel: only the page, its settings, status,
// pictures, event history and doses of medicines are read, and every other
// request is stopped. No button
// except the tabs is pressed.
//
// The help text below has the options and examples.
const fs = require('node:fs');
const path = require('node:path');
const {spawn} = require('node:child_process');
const {parseArgs} = require('node:util');

const HELP = `Check the whole settings page in a browser.

  node tools/check_page.cjs [--url http://PANEL_IP/] [--shots FOLDER] [--opens N]

  --url URL      page of a real panel; without it a made-up panel is started
  --shots DIR    save a picture of every tab here. Pictures of a real panel
                 show its network name, address, place and medicines: do not
                 publish them
  --opens N      open the page N times first and show how long it took (1)
  --help         this text

A panel with a password: put it into the environment variables
USP_PANEL_USER and USP_PANEL_PASSWORD, so that it is not in the list of
running programs.

Examples:
  node tools/check_page.cjs
  node tools/check_page.cjs --shots /tmp/page
  node tools/check_page.cjs --url http://192.168.1.57/ --opens 20

Needs: Node.js 22+, "npm ci" and, for the made-up panel, Python 3.8+ with
loguru. The exit code is 1 when something was found.`;

const WIDTHS = {phone: 360, tablet: 768, computer: 1280};
const LANGS = ['uk', 'ru', 'en'];
const THEMES = ['dark', 'light'];
// All that may be asked of a panel. The panel's other addresses change
// something, or take the radio away for a while (the search for networks).
const READ_ONLY = ['/', '/api/config', '/api/status', '/api/view', '/api/map',
  '/api/history', '/api/meds'];
const OPEN_MS = 60000;      // a busy panel may need this long for its page
const MOCK_START_MS = 15000;

// Starts tools/mock_panel.py; resolves to {url, stop}. Port 0: any free one.
function startMock() {
  const child = spawn('python3', [path.join(__dirname, 'mock_panel.py'), '--port', '0']);
  const stop = () => child.kill();
  return new Promise((done, fail) => {
    let text = '';
    const timer = setTimeout(() => { stop(); fail(Error('no made-up panel: ' + text)); }, MOCK_START_MS);
    child.on('error', fail);
    child.on('exit', () => fail(Error('the made-up panel stopped: ' + text)));
    child.stderr.on('data', part => {
      text += part;
      const url = /open (http:\S+)/.exec(text);
      if (url) { clearTimeout(timer); done({url: url[1], stop}); }
    });
  });
}

// Runs in the page: what is wrong with the tab that is open now.
function tabProblems() {
  const found = [], shown = e => e.checkVisibility({visibilityProperty: true});
  const wide = document.documentElement.scrollWidth - innerWidth;
  if (wide > 0) found.push(`wider than the window by ${wide} points`);
  for (const e of document.querySelectorAll('button,input,select,textarea,a[href]')) {
    if (!shown(e)) continue;
    const name = [e.textContent, e.title, e.placeholder, e.getAttribute('aria-label'),
      namedBy(e), ...[...e.labels || []].map(l => l.textContent)]
      .find(text => text && text.trim());
    const where = `<${e.tagName.toLowerCase()} id="${e.id}" class="${e.className}">`;
    if (!name || (e.tagName === 'SELECT' && !hasOwnName(e))) found.push(`no name: ${where}`);
    if (e.tagName === 'BUTTON' && e.scrollWidth > e.clientWidth + 1) found.push(`text does not fit: ${where}`);
  }
  return found;

  // The text of the elements that aria-labelledby points at; an id that is
  // not on the page gives no name.
  function namedBy(e) {
    return (e.getAttribute('aria-labelledby') || '').split(/\s+/)
      .map(id => id && document.getElementById(id)?.textContent.trim()).filter(Boolean).join(' ');
  }

  // The text of a list is its choices, which do not say what it is for.
  function hasOwnName(list) {
    return list.labels.length || list.title || list.hasAttribute('aria-label') ||
      namedBy(list);
  }
}

// Runs in the page: ids that are used more than once.
function doubleIds() {
  const ids = [...document.querySelectorAll('[id]')].map(e => e.id);
  return [...new Set(ids.filter((id, i) => ids.indexOf(id) !== i))].map(id => 'two elements with the id ' + id);
}

// A page that can only read the panel. `report(what)` gets every problem.
async function newPage(browser, url, report) {
  const context = await browser.newContext({httpCredentials: process.env.USP_PANEL_PASSWORD &&
    {username: process.env.USP_PANEL_USER || 'admin', password: process.env.USP_PANEL_PASSWORD}});
  const page = await context.newPage(), origin = new URL(url).origin;
  page.on('pageerror', error => report('script error: ' + error.message));
  await page.route('**/*', route => {
    const request = route.request(), to = new URL(request.url());
    if (request.method() === 'GET' && to.origin === origin && READ_ONLY.includes(to.pathname)) return route.continue();
    report(`request stopped: ${request.method()} ${to.pathname}`);
    return route.abort();
  });
  page.on('requestfailed', request => {
    const why = request.failure().errorText;
    if (why !== 'net::ERR_FAILED') report(`request failed: ${new URL(request.url()).pathname}, ${why}`);
  });
  page.on('response', answer => {
    if (answer.status() >= 400) report(`answer ${answer.status()}: ${new URL(answer.url()).pathname}`);
  });
  return page;
}

// Opens the page; the seconds until its settings can be changed.
async function open(page, url) {
  const start = Date.now();
  await page.goto(url, {timeout: OPEN_MS});
  await page.waitForFunction(() => configReady && lastStatusAt, null, {timeout: OPEN_MS});
  return (Date.now() - start) / 1000;
}

// Goes through every tab in every language, width and theme.
async function lookThrough(page, report, shots) {
  let looks = 0;
  for (const what of await page.evaluate(doubleIds)) report(what);
  const tabs = await page.$$eval('nav button[data-t]', all => all.filter(b => !b.hidden).map(b => b.dataset.t));
  for (const [device, width] of Object.entries(WIDTHS)) {
    await page.setViewportSize({width, height: 800});
    for (const theme of THEMES) for (const lang of LANGS) {
      await page.evaluate(([l, t]) => { applyLang(l); setTheme(t); }, [lang, theme]);
      for (const tab of tabs) {
        await page.evaluate(name => openTab(name), tab);
        for (const what of await page.evaluate(tabProblems)) report(`${tab}: ${what}`, `${device} ${lang}`);
        if (shots) await page.screenshot({path: path.join(shots, `${tab}-${device}-${theme}-${lang}.png`), fullPage: true});
        looks++;
      }
    }
  }
  return {tabs: tabs.length, looks};
}

// Checks one page. Resolves to {times, tabs, looks, problems}; `problems`
// is a Map from the text of a problem to the set of looks that have it.
async function checkPage(browser, {url, shots, opens = 1}) {
  const problems = new Map(), times = [];
  const report = (what, where = '') => problems.set(what, (problems.get(what) || new Set()).add(where));
  if (shots) fs.mkdirSync(shots, {recursive: true});
  let page;
  for (let i = 0; i < opens; i++) {
    if (page) await page.context().close();
    page = await newPage(browser, url, report);
    try { times.push(await open(page, url)); } catch (error) {
      report('the page did not open: ' + error.message.split('\n')[0]);
    }
  }
  const seen = times.length ? await lookThrough(page, report, shots) : {tabs: 0, looks: 0};
  await page.context().close();
  return {times, ...seen, problems};
}

// Prints the result; true when nothing was found.
function print({times, tabs, looks, problems}, opens) {
  const sorted = [...times].sort((a, b) => a - b), seconds = value => value.toFixed(1) + ' s';
  console.log(`Opened ${times.length} of ${opens} times` + (times.length
    ? `, ready after ${seconds(sorted[sorted.length >> 1])} usually, ${seconds(sorted.at(-1))} at most` : ''));
  console.log(`Looked at ${tabs} tabs, ${looks} times in all`);
  for (const [what, where] of problems) {
    const places = [...where].filter(Boolean), everywhere = Object.keys(WIDTHS).length * LANGS.length;
    const note = places.length === everywhere ? 'everywhere' : places.join(', ');
    console.log(`- ${what}` + (note ? ` (${note})` : ''));
  }
  console.log(problems.size ? `Found: ${problems.size}` : 'Nothing found');
  return !problems.size;
}

async function main() {
  const {values} = parseArgs({options: {url: {type: 'string'}, shots: {type: 'string'},
    opens: {type: 'string', default: '1'}, help: {type: 'boolean'}}});
  if (values.help) return console.log(HELP);
  const opens = Number(values.opens);
  if (!Number.isInteger(opens) || opens < 1 || opens > 1000) throw Error('--opens takes 1 to 1000');
  const {chromium} = require('playwright-core');
  const mock = values.url ? null : await startMock();
  const browser = await chromium.launch();
  try {
    const result = await checkPage(browser, {url: values.url || mock.url, shots: values.shots, opens});
    if (!print(result, opens)) process.exitCode = 1;
  } finally {
    await browser.close();
    if (mock) mock.stop();
  }
}

module.exports = {checkPage, startMock};
if (require.main === module) main().catch(error => { console.error(error.message); process.exitCode = 2; });
