// Offline smoke test for the standalone gallery. The firmware variants all
// have the same gallery, so only exercise it on the default web test run.
'use strict';
const assert = require('node:assert/strict');
const path = require('node:path');
const {pathToFileURL} = require('node:url');
const {chromium} = require('playwright-core');

async function exercise(page) {
  const errors=[];
  page.on('pageerror', error => errors.push(error.message));
  page.on('request', req => { if (/^https?:/.test(req.url())) errors.push(req.url()); });
  const file = path.resolve(__dirname,'../tools/clock_faces/index.html');
  await page.goto(pathToFileURL(file).href);
  await page.click('#play');
  assert.equal(await page.locator('#grid canvas').count(),9);
  const distinct = () => page.evaluate(() => new Set(Array.from(
    document.querySelectorAll('#grid canvas'), c => c.toDataURL())).size);
  assert.equal(await distinct(),9);
  await page.click('#noon');
  assert.equal(await page.textContent('#readout'),'12:00:00');
  await page.locator('.card').first().click();
  await page.click('#nextMin');
  assert.equal(await page.textContent('#focusTime'),'12:01:00');
  await page.click('#next');
  assert.equal(await page.textContent('#name'),'Солнечная дуга');
  await page.click('#close');
  await page.selectOption('#city','9');
  assert(await page.isDisabled('#rise'));
  await page.selectOption('#lang','1');
  await page.selectOption('#state','test');
  assert.equal(await distinct(),9);
  await page.selectOption('#state','invalid');
  assert.equal(await distinct(),1);
  for(const width of [360,768,1200]){
    await page.setViewportSize({width,height:840});
    assert(await page.evaluate(() => document.documentElement.scrollWidth<=innerWidth),
      'horizontal overflow at '+width);
  }
  assert.deepEqual(errors,[]);
}

async function main(){
  const html=process.env.WEBUI_HTML;
  if(html && path.resolve(html)!==path.resolve(__dirname,'../src/webui.html'))return;
  const browser=await chromium.launch();
  try {
    const page=await browser.newPage({offline:true,reducedMotion:'reduce'});
    page.setDefaultTimeout(5000);
    await exercise(page);
    console.log('PASS offline clock gallery');
  } finally {await browser.close()}
}
main().catch(e=>{console.error(e);process.exitCode=1});
