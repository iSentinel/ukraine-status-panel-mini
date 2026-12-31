// Offline Chromium test of the page language: every sentence of the settings
// page must have its Ukrainian and Russian text.
//
// It checks that:
//   1. every row of the translation table has three texts, and its English
//      key has no spaces at the ends or doubled: the page looks a text up
//      without them, so such a row would never be found;
//   2. in Ukrainian and in Russian no English sentence is left on the page.
//      A sentence here is three English words in a row, so names such as
//      "Jolpica F1" or "GitHub: Ukraine Status Panel Mini" need no list;
//   3. the hint about the alert sources says in each language which source is
//      the main one and which is the backup (docs/ALERT_SOURCES.md).
//
// Run:  WEBUI_HTML=src/webui.html node tests/page_language.cjs
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {chromium} = require('playwright-core');
const html = fs.readFileSync(process.env.WEBUI_HTML || 'src/webui.html', 'utf8');

// The hint about the alert sources: the city of Kyiv, then every other place.
const SOURCES = {
  en: ['Kyiv city: the main source is Kyiv Digital, the backup is siren.pp.ua, which ' +
    'does not name the threat. alerts.in.ua only adds the mark of ballistic missiles.',
  'Other regions and districts: the main source is siren.pp.ua, the backup is NEPTUN. ' +
    'The districts of Crimea and the Alchevsk, Dovzhansk, Luhansk and Rovenky districts ' +
    'have only NEPTUN.'],
  uk: ['Київ: основне джерело Kyiv Digital, запасне siren.pp.ua, воно не називає загрозу. ' +
    'alerts.in.ua лише додає позначку балістики.',
  'Інші області й райони: основне джерело siren.pp.ua, запасне NEPTUN. Для районів Криму ' +
    'та Алчевського, Довжанського, Луганського й Ровеньківського районів є лише NEPTUN.'],
  ru: ['Киев: основной источник Kyiv Digital, запасной siren.pp.ua, он не называет угрозу. ' +
    'alerts.in.ua только добавляет отметку о баллистике.',
  'Другие области и районы: основной источник siren.pp.ua, запасной NEPTUN. Для районов ' +
    'Крыма и Алчевского, Довжанского, Луганского и Ровеньковского районов есть только NEPTUN.'],
};

// Rows of the table that the page can never use, or that miss a language.
function badRows() {
  return I18N.filter(row => row.length !== 3 || !row.every(Boolean) ||
    row[0] !== row[0].replace(/\s+/g, ' ').trim()).map(row => row[0]);
}

// Texts and placeholders with an English sentence. Skipped places (city
// names, code samples) stay as they are on purpose.
function englishLeft() {
  const sentence = /\b[a-z']{2,} [a-z']{2,} [a-z']{2,}\b/i, found = [];
  // Long names of programs, which stay in English.
  const names = /Ukraine Status Panel Mini|RivaTuner Statistics Server/g;
  const add = text => { if (sentence.test(text.replace(names, ''))) found.push(text.trim()); };
  const walker = document.createTreeWalker(document.body, NodeFilter.SHOW_TEXT);
  while (walker.nextNode())
    if (!walker.currentNode.parentElement.closest(I18N_SKIP)) add(walker.currentNode.nodeValue);
  document.querySelectorAll('[placeholder]').forEach(field => add(field.placeholder));
  return found;
}

// The page of a panel that answers every request with an empty object.
async function openPage(browser) {
  const page = await browser.newPage();
  await page.route('**/*', route => new URL(route.request().url()).pathname === '/'
    ? route.fulfill({contentType: 'text/html', body: html}) : route.fulfill({json: {}}));
  await page.goto('http://panel.test/');
  return page;
}

async function main() {
  const browser = await chromium.launch();
  try {
    const page = await openPage(browser);
    assert.deepEqual(await page.evaluate(badRows), [], 'rows that are never found');
    for (const lang of ['en', 'uk', 'ru']) {
      await page.evaluate(picked => applyLang(picked), lang);
      if (lang !== 'en')
        assert.deepEqual(await page.evaluate(englishLeft), [], 'not translated: ' + lang);
      const hints = await page.$$eval('#miniAlertOptions .hint', all => all.map(e => e.textContent));
      for (const text of SOURCES[lang]) assert(hints.includes(text), 'missing: ' + text);
    }
  } finally {
    await browser.close();
  }
  console.log('PASS: page language: every sentence is translated');
}

main().catch(error => { console.error(error); process.exit(1); });
