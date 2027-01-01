// Offline Chromium test of the world clock settings on the web page
// (Clock -> World clock) and of the second clock, which shares its code.
// Needs: USP_MINI_WORLD_CLOCK
// Point WEBUI_HTML at src/webui.html:
//   WEBUI_HTML=src/webui.html node tests/world_clock.cjs
// The place search is answered by this test, so no network is needed.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {chromium} = require('playwright-core');
const html = fs.readFileSync(process.env.WEBUI_HTML,'utf8');
// A city with a marked letter: the screen fonts cannot draw it, so the
// page must suggest the name in plain letters ("Łódź" as "LODZ").
const LODZ = {id:3093133,name:'Łódź',latitude:51.77058,longitude:19.47395,country:'Poland',timezone:'Europe/Warsaw'};
const NEW_YORK_RULE = 'EST5EDT,M3.2.0,M11.1.0';
const WARSAW_RULE = 'CET-1CEST,M3.5.0,M10.5.0/3';

// Open the page with the settings `clock`. `writes` collects what it saves,
// `asked` the screens asked for with the "show now" buttons.
async function openPage(browser,clock,writes,asked) {
 const page=await browser.newPage({viewport:{width:900,height:880}});
 const state={mode:'mini',brightness:60,chip:'esp8266',rotation:0,apPassSet:true,clock};
 page.on('pageerror',e=>{throw e});
 await page.route('**/*',async route=>{
  const req=route.request(), url=new URL(req.url());
  if(url.hostname==='geocoding-api.open-meteo.com')return route.fulfill({json:{results:[LODZ]}});
  if(url.pathname==='/')return route.fulfill({contentType:'text/html; charset=utf-8',body:html});
  if(url.pathname==='/api/config'){
   if(req.method()==='GET')return route.fulfill({json:state});
   const patch=req.postDataJSON();
   writes.push(patch);
   Object.assign(state.clock,patch.clock);
   return route.fulfill({json:{ok:true,reboot:false}});
  }
  if(url.pathname==='/api/screen'){asked.push(req.postData());return route.fulfill({json:{ok:true}});}
  if(url.pathname==='/api/status')return route.fulfill({json:{fw:'USP Mini',mode:'sta',connected:true,version:'0.6.1',miniWorldClock:true}});
  return route.abort();
 });
 page.setDefaultTimeout(4000);
 await page.goto('http://mock.test/');
 await page.waitForFunction(()=>window.configReady);
 await page.locator('nav [data-t="clockSettings"]').click();
 return page;
}
// Press the main Save button and wait until the save is over.
async function save(page) {
 await page.locator('#saveSettings').click();
 await page.waitForFunction(()=>!document.getElementById('saveSettings').disabled);
}
// Find "Lodz" with the search of the clock whose fields start with `p`.
async function findLodz(page,p) {
 await page.locator('#'+p+'Query').fill('Lodz');
 await page.locator('#'+p+'Query').press('Enter');
 await page.locator('#'+p+'Matches').selectOption('0');
}

(async()=>{
 const browser=await chromium.launch();
 // 1. Settings of an older firmware: no world clocks, ten screens in the order.
 let writes=[],asked=[];
 let page=await openPage(browser,{lang:'en',weatherCity:0,miniScreens:3,
  miniScreenOrder:[0,1,10,3,5,6,7,4,8,9]},writes,asked);
 assert.equal(await page.locator('#worldClocks .zoneTitle').count(),4);
 assert(!await page.locator('#scrWorld').isChecked());
 await save(page);
 assert.deepEqual(writes[0].clock.worldClocks,[]);
 assert.equal(writes[0].clock.miniScreens&2048,0);
 assert.deepEqual(writes[0].clock.miniScreenOrder,[0,11,1,10,3,5,6,7,4,8,9,13,12,15,2,14]);
 assert.deepEqual(writes[0].clock.clock2,{tz:'',tzPosix:'',label:''});
 // 2. A zone from the list names the clock after its city; a found city
 //    gives its zone and its name, and switches the screen on.
 await page.locator('#world0Tz').selectOption('America/New_York');
 assert.equal(await page.locator('#world0Label').inputValue(),'New York');
 await findLodz(page,'world2');
 assert.equal(await page.locator('#world2Tz').inputValue(),'Europe/Warsaw');
 assert.equal(await page.locator('#world2Label').inputValue(),'Lodz');
 assert(await page.locator('#scrWorld').isChecked());
 await save(page);
 assert.deepEqual(writes[1].clock.worldClocks,[
  {tz:'America/New_York',tzPosix:NEW_YORK_RULE,label:'New York'},
  {tz:'Europe/Warsaw',tzPosix:WARSAW_RULE,label:'Lodz'}]);
 assert.equal(writes[1].clock.miniScreens&2048,2048);
 // 3. "Show now" asks the panel for the world clock screen.
 await page.locator('nav [data-t="screenSettings"]').click();
 // The click ends before the request is sent, so wait for its answer
 await Promise.all([page.waitForResponse('**/api/screen'), page.locator('#screenOrder li[data-page="11"] .peek').click()]);
 assert.deepEqual(asked,['page=world']);
 // 4. The second clock still works with the same search.
 await page.locator('nav [data-t="clockSettings"]').click();
 await findLodz(page,'clock2');
 assert.equal(await page.locator('#clock2Label').inputValue(),'Lodz');
 await save(page);
 assert.deepEqual(writes[2].clock.clock2,{tz:'Europe/Warsaw',tzPosix:WARSAW_RULE,label:'Lodz'});
 await page.close();
 // 5. Saved clocks are shown again (in Ukrainian), and a clock set to
 //    "Off" is left out of the list.
 writes=[];asked=[];
 page=await openPage(browser,{lang:'uk',weatherCity:0,miniScreens:2049,worldClocks:[
  {tz:'America/New_York',tzPosix:NEW_YORK_RULE,label:'НЬЮ-ЙОРК'},
  {tz:'Europe/Warsaw',tzPosix:WARSAW_RULE,label:'ВАРШАВА'}]},writes,asked);
 assert.equal(await page.locator('#worldClockCard h2').textContent(),'Світовий час');
 assert.equal(await page.locator('#worldClocks .zoneTitle').first().textContent(),'Годинник 1');
 // Names saved in capitals by an older page are shown with only the first
 // letter of each word capital, and are saved that way.
 assert.equal(await page.locator('#world0Label').inputValue(),'Нью-Йорк');
 assert.equal(await page.locator('#world1Label').inputValue(),'Варшава');
 assert(await page.locator('#scrWorld').isChecked());
 await page.locator('#world0Tz').selectOption('');
 await save(page);
 assert.deepEqual(writes[0].clock.worldClocks,[{tz:'Europe/Warsaw',tzPosix:WARSAW_RULE,label:'Варшава'}]);
 await browser.close();
 console.log('PASS: world clocks: old settings, zone list, search, show now, second clock, reload, off');
})().catch(e=>{console.error(e);process.exit(1)});
