// Offline Chromium smoke test. Point WEBUI_HTML at the decompressed build asset.
// Needs: USP_MINI_POWER, USP_MINI_CURRENCY, USP_MINI_CRYPTO
// (It also sets the power layout and SvitloBot: a page without the Power
// and SvitloBot tabs is checked by tests/page_parts.cjs, a page without
// one of the two rates cards by tests/rates_parts.cjs.)
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {chromium} = require('playwright-core');
const html = fs.readFileSync(process.env.WEBUI_HTML,'utf8');
// Opens the page against a mock panel that keeps `state` and records every
// settings write.
async function openPanel(browser,width,state,extraStatus={}) {
 const page=await browser.newPage({viewport:{width,height:880}});
 const errors=[],writes=[];
 page.on('pageerror',e=>errors.push(e.message));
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
   connected:true,version:'0.6.0-rc6',miniPowerEnabled:true,miniShelly:true,miniFuelError:'disabled',miniWorldClock:true,...extraStatus}});
  return route.abort();
 });
 page.setDefaultTimeout(4000);
 await page.goto('http://mock.test/');
 await page.waitForFunction(()=>window.configReady);
 return {page,writes,errors,el:id=>page.locator('#'+id)};
}
async function check(browser,width,lang,name,chip) {
 const state={mode:'mini',brightness:60,chip,rotation:0,apPassSet:true,
  clock:{lang,miniScreens:123,miniCurrency:{source:0,list:3,crypto:7},miniRotateSec:5,
   // A build with SvitloBot always sends this object (without the key).
   miniSvitlobot:{mode:0,keySet:false,offSec:120,host:''}}};
 const {page,writes,errors,el}=await openPanel(browser,width,state);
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
 // PrivatBank has no PLN (review CUR-01): its box is greyed but keeps its
 // tick, which is saved and survives a reload; only PLN is not saved at all.
 assert(await el('curPLN').isDisabled() && !await el('curUSD').isDisabled());
 await el('miniCurrencySource').selectOption('2');
 assert(!await el('curPLN').isDisabled());
 await el('curPLN').check();
 await el('miniCurrencySource').selectOption('0');
 assert(await el('curPLN').isDisabled() && await el('curPLN').isChecked());
 await el('saveRates').click();
 await page.waitForFunction(()=>!document.getElementById('saveRates').disabled);
 assert.deepEqual(state.clock.miniCurrency,{source:0,list:7,crypto:7});
 await page.reload();
 await page.waitForFunction(()=>window.configReady);
 await el('navRates').click();
 assert(await el('curPLN').isDisabled() && await el('curPLN').isChecked());
 await el('miniCurrencySource').selectOption('2');
 assert(!await el('curPLN').isDisabled() && await el('curPLN').isChecked());
 writes.length=0;
 await el('miniCurrencySource').selectOption('0');
 await el('curUSD').uncheck();
 await el('curEUR').uncheck();
 await el('saveRates').click();
 assert.equal(writes.length,0);
 assert(await el('toast').isVisible());
 await el('curEUR').check();
 await el('miniCurrencySource').selectOption('2');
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
 await el('openCurrency').click();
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
 const order=()=>page.evaluate(()=>screenOrder());
 const shown=()=>page.locator('#screenOrder li:visible').evaluateAll(rows=>rows.map(r=>Number(r.dataset.page)));
 const defaults=[0,11,1,10,3,5,6,7,4,8,9,13,12,15,2,14];
 const step=(id,way)=>page.locator('#screenOrder li[data-page="'+id+'"] .move'+way);
 assert.deepEqual(await order(),defaults);
 assert.deepEqual(await shown(),[0,11,1,10,3,5,6,4,8,9]);
 assert(await step(0,'Up').isDisabled() && await step(9,'Down').isDisabled());
 assert.equal(await el('miniRotation').evaluate(e=>e.scrollWidth<=e.clientWidth),true);
 await el('scrVoltage').check();
 if(process.env.SCREEN_DIR)await el('miniRotation').screenshot({path:process.env.SCREEN_DIR+'/order-'+lang+'.png'});
 await el('scrVoltage').uncheck();
 await page.evaluate(()=>{
  featureShown(['scrPowerBox','scrVoltageBox'],false);
  refreshOrder();
  document.querySelector('[data-page="10"] .moveDown').click();
 });
 assert.deepEqual(await order(),[0,11,1,5,3,10,6,7,4,8,9,13,12,15,2,14]);
 await page.evaluate(()=>{
  featureShown(['scrPowerBox','scrVoltageBox'],true);
  setScreenOrder([0,0,10,3,5,6,7,4,8,9]);
 });
 assert.deepEqual(await order(),defaults);
 await step(4,'Up').click();
 assert.deepEqual(await order(),[0,11,1,10,3,5,4,7,6,8,9,13,12,15,2,14]);
 await el('resetScreenOrder').click();
 assert.deepEqual(await order(),defaults);
 await step(0,'Down').click();
 const custom=[11,0,1,10,3,5,6,7,4,8,9,13,12,15,2,14];
 assert.deepEqual(await order(),custom);
 await page.locator('nav [data-t="alertSettings"]').click();
 await el('miniAlertPriority').uncheck();
 await el('miniAlertInRotation').check();
 await page.locator('nav [data-t="screenSettings"]').click();
 // The diagnostics (13), sports (12), home server (15) and map (14) rows stay
 // hidden: this panel has no such screens.
 assert.deepEqual(await shown(),custom.filter(id=>id!==12&&id!==13&&id!==15&&id!==2&&id!==14));
 await page.locator('nav [data-t="alertSettings"]').click();
 await el('miniAlertPriority').check();
 await page.locator('nav [data-t="screenSettings"]').click();
 assert.deepEqual(await shown(),[11,0,1,10,3,5,6,4,8,9]);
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
 assert.deepEqual(state.clock.miniScreenOrder,custom);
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
 assert.deepEqual(await order(),custom);
 assert.equal(writes.at(-1).clock.miniScreenOrder,undefined);
 assert.equal(await el('scrWeather').isChecked(),true);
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
// A panel restored from an old backup with only PLN and PrivatBank and the
// currency screen on (review CUR-01): other settings still save, the Rates
// tab is refused until a currency the source gives is ticked.
async function legacyBackup(browser) {
 const state={mode:'mini',brightness:60,chip:'esp8266',rotation:0,apPassSet:true,
  clock:{lang:'en',miniScreens:123,miniCurrency:{source:0,list:4,crypto:7},miniRotateSec:5}};
 const {page,writes,errors,el}=await openPanel(browser,390,state);
 await el('navRates').click();
 assert(await el('curPLN').isChecked() && await el('curPLN').isDisabled());
 assert(!await el('curUSD').isChecked() && !await el('curEUR').isChecked());
 await el('saveRates').click();
 assert.equal(writes.length,0);
 assert(await el('toast').isVisible());
 await page.locator('nav [data-t="screenSettings"]').click();
 await el('saveSettings').click();
 await page.waitForFunction(()=>!document.getElementById('saveSettings').disabled);
 assert.equal(writes.length,1);
 assert.equal(writes[0].clock.miniCurrency,undefined);
 await el('navRates').click();
 await el('curUSD').check();
 await el('saveRates').click();
 await page.waitForFunction(()=>!document.getElementById('saveRates').disabled);
 assert.deepEqual(state.clock.miniCurrency,{source:0,list:5,crypto:7});
 assert.deepEqual(errors,[]);
 console.log('PASS legacy PLN-only PrivatBank backup');
 await page.close();
}
// A build without the power schedule (nopower) sends no "miniSvitlobot"
// object: the SvitloBot tab and screen are hidden, and saving neither sends
// SvitloBot settings nor keeps the SvitloBot screen (bit 256) from an old
// backup.
async function noSvitlobot(browser) {
 const state={mode:'mini',brightness:60,chip:'esp8266',rotation:0,apPassSet:true,
  clock:{lang:'en',miniScreens:1|2|256,miniCurrency:{source:0,list:3,crypto:7},miniRotateSec:5}};
 const {page,writes,errors,el}=await openPanel(browser,390,state);
 assert(await el('navSvitlobot').isHidden());
 assert(await el('svitlobotSettings').isHidden());
 await page.locator('nav [data-t="screenSettings"]').click();
 assert(await el('scrSvitlobotBox').isHidden());
 const shown=await page.locator('#screenOrder li:visible')
  .evaluateAll(rows=>rows.map(r=>Number(r.dataset.page)));
 assert(!shown.includes(8));
 await el('saveSettings').click();
 await page.waitForFunction(()=>!document.getElementById('saveSettings').disabled);
 assert.equal(writes.length,1);
 assert.equal(writes[0].clock.miniSvitlobot,undefined);
 assert.equal(writes[0].clock.miniScreens&256,0);
 assert.equal(writes[0].clock.miniScreens&3,3);
 assert.deepEqual(errors,[]);
 console.log('PASS nopower build without SvitloBot');
 await page.close();
}
// A build without room for the average row (full SDC2 and C2) sends no
// "miniFuelAverage": the row and its source line are hidden, but a saved
// choice of it is kept when the chains are saved (a backup from another
// build loses nothing).
async function fuelAverageNotBuilt(browser) {
 const state={mode:'mini',brightness:60,chip:'esp32c2',rotation:0,apPassSet:true,
  clock:{lang:'en',miniScreens:1|512,miniFuel:64|1,miniRotateSec:5}};
 const {page,writes,errors,el}=await openPanel(browser,390,state);
 await el('navRates').click();
 assert(await el('fuelChain0').isVisible());
 assert(!await el('fuelAverageBox').isVisible() && !await el('fuelAverageHint').isVisible());
 await el('fuelChain1').check();
 await el('saveFuel').click();
 await page.waitForFunction(()=>!document.getElementById('saveFuel').disabled);
 assert.equal(writes.length,1);
 assert.equal(writes[0].clock.miniFuel,64|1|2);
 // The kept row counts as one of the four, even with its box gone from
 // the page (a page made without it).
 await page.evaluate(()=>document.getElementById('fuelAverageBox')?.remove());
 await el('fuelChain2').check();
 await el('fuelChain3').click();        // a fifth row is not taken
 assert(!await el('fuelChain3').isChecked());
 assert.equal(await page.evaluate(()=>fuelList()),64|1|2|4);
 // Only the kept row: the page sends it as it is, the panel shows its
 // default chains (tests/test_fuel_average_off.cpp).
 for(const id of ['fuelChain0','fuelChain1','fuelChain2'])await el(id).uncheck();
 assert.equal(await page.evaluate(()=>fuelList()),64);
 assert.deepEqual(errors,[]);
 console.log('PASS fuel average row hidden when not built');
 await page.close();
}
// "Save fuel" saves only the fuel chains and the fuel screen bit: unsaved
// edits of the currency list, of other screens and of the screen order on
// the same page are not sent and stay on the page (review of #58).
async function fuelSaveOnly(browser) {
 const state={mode:'mini',brightness:60,chip:'esp8266',rotation:0,apPassSet:true,
  clock:{lang:'en',miniScreens:1|2|32,miniCurrency:{source:0,list:3,crypto:7},miniRotateSec:5,
   miniFuel:1,miniScreenOrder:[0,11,1,10,3,5,6,7,4,8,9,13,12,15]}};
 const {page,writes,errors,el}=await openPanel(browser,390,state);
 // Unsaved order edit: the weather row is moved up, above the world clock.
 await page.locator('nav [data-t="screenSettings"]').click();
 await page.locator('#screenOrder li[data-page="1"] .moveUp').click();
 const moved=await page.evaluate(()=>screenOrder());
 assert.notDeepEqual(moved,state.clock.miniScreenOrder);
 await el('navRates').click();
 await el('curEUR').uncheck();          // unsaved currency edit
 await el('scrCrypto').check();         // unsaved screen edit (crypto, bit 64)
 await el('fuelChain1').check();        // the fuel edit to save
 await el('scrFuel').check();
 await el('saveFuel').click();
 await page.waitForFunction(()=>!document.getElementById('saveFuel').disabled);
 assert.equal(writes.length,1);
 assert.deepEqual(Object.keys(writes[0].clock).sort(),['miniFuel','miniScreens']);
 assert.equal(writes[0].clock.miniFuel,3);
 assert.equal(writes[0].clock.miniScreens,1|2|32|512);
 assert.deepEqual(state.clock.miniCurrency,{source:0,list:3,crypto:7});
 assert.deepEqual(state.clock.miniScreenOrder,[0,11,1,10,3,5,6,7,4,8,9,13,12,15]);
 // The unsaved edits are still on the page.
 assert(!await el('curEUR').isChecked() && await el('scrCrypto').isChecked());
 assert.deepEqual(await page.evaluate(()=>screenOrder()),moved);
 assert.deepEqual(errors,[]);
 console.log('PASS fuel save sends only fuel');
 await page.close();
}
// The average of Ukraine is a row of its own (bit 64): it loads, saves and
// counts as one of the four rows like a chain.
async function fuelAverage(browser) {
 const state={mode:'mini',brightness:60,chip:'esp8266',rotation:0,apPassSet:true,
  clock:{lang:'en',miniScreens:1|512,miniFuel:64|1,miniRotateSec:5}};
 const {page,writes,errors,el}=await openPanel(browser,390,state,{miniFuelAverage:true});
 await el('navRates').click();
 assert(await el('fuelAverageBox').isVisible() && await el('fuelAverageHint').isVisible());
 assert(await el('fuelChain6').isChecked() && await el('fuelChain0').isChecked());
 await el('fuelChain1').check();
 await el('fuelChain2').check();
 await el('fuelChain3').click();        // a fifth row is not taken
 assert(!await el('fuelChain3').isChecked());
 await el('saveFuel').click();
 await page.waitForFunction(()=>!document.getElementById('saveFuel').disabled);
 assert.equal(writes.length,1);
 assert.equal(writes[0].clock.miniFuel,64|1|2|4);
 assert.deepEqual(errors,[]);
 console.log('PASS fuel average row');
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
  await legacyBackup(browser);
  await noSvitlobot(browser);
  // A page made for a build without fuel prices has no fuel card
  // (docs/WEB_PAGE_PARTS.md): nothing to save there.
  if(html.includes('id="miniFuelCard"')){
   await fuelSaveOnly(browser);
   if(html.includes('id="fuelAverageBox"'))await fuelAverage(browser);
   await fuelAverageNotBuilt(browser);
  }
  else console.log('SKIP fuel save: this page has no fuel card');
 }finally{await browser.close()}
})().catch(e=>{console.error(e);process.exitCode=1});
