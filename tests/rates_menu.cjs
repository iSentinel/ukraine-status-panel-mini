// Offline Chromium smoke test. Point WEBUI_HTML at the decompressed build asset.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {chromium} = require('playwright-core');
const html = fs.readFileSync(process.env.WEBUI_HTML,'utf8');
async function check(browser,width,lang,name,chip) {
 const page=await browser.newPage({viewport:{width,height:880}});
 const errors=[],writes=[];
 page.on('pageerror',e=>errors.push(e.message));
 const state={mode:'mini',brightness:60,chip,rotation:0,apPassSet:true,
  clock:{lang,miniScreens:123,miniCurrency:{source:0,list:3,crypto:7},miniRotateSec:5}};
 await page.route('**/*',async route=>{
  const req=route.request(), path=new URL(req.url()).pathname;
  if(path==='/')return route.fulfill({contentType:'text/html; charset=utf-8',body:html});
  if(path==='/api/config'){
   if(req.method()==='GET')return route.fulfill({json:state});
   const patch=req.postDataJSON();
   writes.push(patch);
   Object.assign(state.clock,patch.clock);
   return route.fulfill({json:{ok:true,reboot:false}});
  }
  if(path==='/api/status')return route.fulfill({json:{fw:'USP Mini',mode:'sta',
   connected:true,version:'0.6.0-rc6',miniPowerEnabled:true,miniShelly:true}});
  return route.abort();
 });
 page.setDefaultTimeout(4000);
 await page.goto('http://mock.test/');
 await page.waitForFunction(()=>window.configReady);
 const el=id=>page.locator('#'+id);
 assert.equal(await el('navRates').innerText(),name);
 assert.equal(await page.locator('nav button[data-t=ratesSettings]').count(),1);
 await el('navRates').click();
 assert(await el('ratesSettings').isVisible());
 assert(!await el('saveSettings').isVisible());
 assert.equal(await page.locator('#miniCurrencySource option[value="1"]').isDisabled(),chip==='esp8266');
 assert(await el('scrCurrency').isChecked() && await el('scrCrypto').isChecked());
 assert.equal(await page.locator('#coinChoices input').count(),24);
 assert(await el('coinSHIB').isDisabled());
 assert.equal(await el('coinSelectedCount').innerText(),'3');
 assert(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth));
 if(process.env.SCREEN_DIR)await page.screenshot({path:process.env.SCREEN_DIR+'/rates-'+lang+'.png',fullPage:true});
 await el('miniCurrencySource').selectOption('2');
 await el('curPLN').check();
 await el('curUSD').uncheck();
 await el('coinBTC').uncheck();
 await el('coinETH').uncheck();
 await el('coinSOL').uncheck();
 await el('saveRates').click();
 assert.equal(writes.length,0);
 assert(await el('toast').isVisible());
 await el('coinSOL').check();
 await el('scrCurrency').uncheck();
 state.clock.miniScreens=107;
 await el('saveRates').click();
 await page.waitForFunction(()=>!document.getElementById('saveRates').disabled);
 assert.deepEqual(writes,[{clock:{miniScreens:75,miniCurrency:{source:2,list:6,crypto:4}}}]);
 await page.reload();
 await page.waitForFunction(()=>window.configReady);
 await page.locator('nav [data-t="screenSettings"]').click();
 await page.locator('#miniRotation button').click();
 assert(await el('ratesSettings').isVisible());
 assert(await el('coinSOL').isChecked() && !await el('coinETH').isChecked());
 assert(!await el('scrCurrency').isChecked() && await el('scrCrypto').isChecked());
 assert.equal(await el('miniCurrencySource').inputValue(),'2');
 await el('scrCurrency').check();
 await el('curPLN').uncheck();
 await el('curEUR').uncheck();
 await page.locator('nav [data-t="screenSettings"]').click();
 await el('saveSettings').click();
 await page.waitForFunction(()=>!document.getElementById('saveSettings').disabled);
 assert.equal(writes.length,2);
 assert.equal(writes[1].clock.miniCurrency,undefined);
 assert.equal(writes[1].clock.miniScreens&96,64);
 assert.equal(state.clock.miniCurrency.source,2);
 assert.equal(state.clock.miniCurrency.crypto,4);
 assert(!await el('ratesSettings').isVisible());
 await el('navRates').click();
 assert(await el('scrCurrency').isChecked());
 assert(!await el('curPLN').isChecked() && !await el('curEUR').isChecked());
 await el('coinSearch').fill('shib');
 assert(await el('coinSHIB').isVisible());
 assert(!await el('coinBTC').isVisible());
 await el('coinSHIB').check();
 await el('coinSearch').fill('pepe');
 await el('coinPEPE').check();
 assert.equal(await el('coinSelectedCount').innerText(),'3');
 await el('coinSearch').fill('');
 assert(await el('coinICP').isDisabled());
 await el('curEUR').check();
 await el('saveRates').click();
 await page.waitForFunction(()=>!document.getElementById('saveRates').disabled);
 assert.equal(state.clock.miniCurrency.crypto,4+2097152+4194304);
 await page.reload();await page.waitForFunction(()=>window.configReady);
 await el('navRates').click();
 assert(await el('coinSHIB').isChecked() && await el('coinPEPE').isChecked());
 // The separate SvitloBot screen must survive rates-only writes.
 await page.locator('nav [data-t="screenSettings"]').click();
 await el('scrSvitlobot').check();
 await el('navPower').click();
 await el('miniPowerLayout').selectOption('4');
 assert(await el('planHostHint').isVisible());
 const count=writes.length;
 await el('saveSettings').click();
 assert.equal(writes.length,count); // no IP mode configured yet
 await page.locator('nav [data-t="svitlobotSettings"]').click();
 await el('miniSvitlobotMode').selectOption('3');
 await el('miniSvitlobotKey').fill('fixture');
 await el('miniSvitlobotHost').fill('192.0.2.10');
 await el('saveSettings').click();
 await page.waitForFunction(()=>!document.getElementById('saveSettings').disabled);
 assert.equal(writes.length,count+1);
 assert.equal(state.clock.miniScreens&256,256);
 assert.equal(state.clock.miniPowerLayout,4);
 assert.equal(state.clock.miniSvitlobot.mode,3);
 await el('navRates').click();
 await el('saveRates').click();
 await page.waitForFunction(()=>!document.getElementById('saveRates').disabled);
 assert.equal(state.clock.miniScreens&256,256);
 assert.equal(state.clock.miniScreens&96,96);
 await page.reload();await page.waitForFunction(()=>window.configReady);
 await page.locator('nav [data-t="screenSettings"]').click();
 assert(await el('scrSvitlobot').isChecked());
 if(process.env.SCREEN_DIR)await el('miniRotation').screenshot({path:process.env.SCREEN_DIR+'/screen-'+lang+'.png'});
 await el('navPower').click();
 assert.equal(await el('miniPowerLayout').inputValue(),'4');
 assert(await el('planHostHint').isVisible());
 if(process.env.SCREEN_DIR)await el('miniPowerLayout').locator('..').screenshot({path:process.env.SCREEN_DIR+'/plan-'+lang+'.png'});
 await el('miniPowerLayout').selectOption('3');
 assert(await el('planFactHint').isVisible());
 assert(!await el('planHostHint').isVisible());
 assert(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth));
 await page.evaluate(()=>featureShown(['planFactOption'],false));
 assert(await el('planFactOption').evaluate(o=>o.hidden));
 assert.deepEqual(errors,[]);
 console.log('PASS',lang,width,chip,name);
 await page.close();
}
(async()=>{
 const launch={headless:true};
 if(process.env.BUNDLED_CHROMIUM){
  const lib=require('@sparticuz/chromium');
  launch.executablePath=await lib.executablePath();
  launch.args=lib.args.filter(x=>x!=='--single-process');
 }
 const browser=await chromium.launch(launch);
 try {
  await check(browser,390,'ru','Курсы','esp8266');
  await check(browser,1280,'uk','Курси','esp32c2');
  await check(browser,320,'en','Rates','esp32');
 }finally{await browser.close()}
})().catch(e=>{console.error(e);process.exitCode=1});
