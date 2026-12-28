// Offline Chromium check of the list of builds in the settings page
// (src/web/update_builds.js, made by tools/build_names.py).
//
// Every file of the released update lists (firmware/latest*.json) must be
// accepted for its own build, and refused for another build, for a build
// that is not in the list and when it is too large for the board.
//
// Run:  WEBUI_HTML=src/webui.html node tests/update_builds.cjs
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const {chromium} = require('playwright-core');
const root = path.join(__dirname, '..');
// The source page only names its shared files, a built page holds them.
const html = fs.readFileSync(process.env.WEBUI_HTML || 'src/webui.html', 'utf8')
  .replace(/^\/\/@include (\S+)$/gm, (_, name) => fs.readFileSync(path.join(root, 'src', name), 'utf8'));

// All files of the released lists: [{build, version, file}].
function releasedFiles() {
  const folder = path.join(root, 'firmware');
  return fs.readdirSync(folder).filter(name => /^latest.*\.json$/.test(name)).flatMap(name => {
    const {version, files} = JSON.parse(fs.readFileSync(path.join(folder, name), 'utf8'));
    return Object.entries(files).map(([build, file]) => ({build, version, file}));
  });
}

// What the page says about one file; runs in the page.
function verdicts({build, version, file}) {
  fwStatus = {variant: build};
  const others = Object.keys(BUILD_FILES).filter(name => BUILD_FILES[name] !== BUILD_FILES[build]);
  return {own: goodFile(file, version, build),
    others: others.filter(name => goodFile(file, version, name)),
    unknown: goodFile(file, version, build + '-touch'),
    tooLarge: goodFile({...file, size: fwMax() + 1}, version, build)};
}

async function main() {
  const browser = await chromium.launch();
  try {
    const page = await browser.newPage();
    await page.route('**/*', route => new URL(route.request().url()).pathname === '/'
      ? route.fulfill({contentType: 'text/html; charset=utf-8', body: html}) : route.abort());
    await page.goto('http://mock.test/');
    const files = releasedFiles();
    assert(files.length > 0);
    for (const entry of files) {
      assert.deepEqual(await page.evaluate(verdicts, entry),
        {own: true, others: [], unknown: false, tooLarge: false}, entry.build);
    }
  } finally {
    await browser.close();
  }
  console.log('update builds: ok');
}

main().catch(error => { console.error(error); process.exit(1); });
