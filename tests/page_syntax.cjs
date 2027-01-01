// The scripts of the settings page must be JavaScript of 2017, so that the
// page also opens in the browsers of older phones. The browser of the other
// tests is new and would not notice newer code. The tool that makes the page
// smaller (tools/webui_minify.py) could add such code by itself.
//
// Run: python3 tools/run_web_tests.py, or this file alone:
//   WEBUI_HTML=src/webui.html node tests/page_syntax.cjs
const fs = require('fs');
const acorn = require('acorn');

const page = fs.readFileSync(process.env.WEBUI_HTML || 'src/webui.html', 'utf8');
const scripts = [...page.matchAll(/<script>([\s\S]*?)<\/script>/g)];
if (!scripts.length) throw new Error('no script found in the page');
for (const [, code] of scripts) acorn.parse(code, { ecmaVersion: 2017 });
console.log(`${scripts.length} script blocks: PASS`);
