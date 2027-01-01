// Offline Chromium test of the "Home server values" screen on the web page
// (Screens -> Screen rotation), the screen fed by /api/widgets.
// Needs: USP_MINI_WIDGETS
// Needs: USP_MINI_CRYPTO
// (it moves a screen past the crypto row of the screen order)
// Point WEBUI_HTML at src/webui.html:
//   WEBUI_HTML=src/webui.html node tests/widgets_screen.cjs
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {chromium} = require('playwright-core');
const html = fs.readFileSync(process.env.WEBUI_HTML,'utf8');

// Open the Screens tab with the settings `clock`. `built` is true for a
// firmware with the screen (its status says "miniWidgets":true). `writes`
// collects what the page saves, `asked` the screens asked for with the
// "show now" buttons.
async function openPage(browser,clock,built,writes,asked) {
 const page=await browser.newPage({viewport:{width:900,height:880}});
 const state={mode:'mini',brightness:60,chip:'esp8266',rotation:0,apPassSet:true,clock};
 const status={fw:'USP Mini',mode:'sta',connected:true,version:'0.6.2'};
 if(built)status.miniWidgets=true;
 page.on('pageerror',e=>{throw e});
 await page.route('**/*',async route=>{
  const req=route.request(), url=new URL(req.url());
  if(url.pathname==='/')return route.fulfill({contentType:'text/html; charset=utf-8',body:html});
  if(url.pathname==='/api/config'){
   if(req.method()==='GET')return route.fulfill({json:state});
   const patch=req.postDataJSON();
   writes.push(patch);
   Object.assign(state.clock,patch.clock);
   return route.fulfill({json:{ok:true,reboot:false}});
  }
  if(url.pathname==='/api/screen'){asked.push(req.postData());return route.fulfill({json:{ok:true}});}
  if(url.pathname==='/api/status')return route.fulfill({json:status});
  return route.abort();
 });
 page.setDefaultTimeout(4000);
 await page.goto('http://mock.test/');
 await page.waitForFunction(()=>window.configReady);
 await page.locator('nav [data-t="screenSettings"]').click();
 return page;
}
// Press the main Save button and wait until the save is over.
async function save(page) {
 await page.locator('#saveSettings').click();
 await page.waitForFunction(()=>!document.getElementById('saveSettings').disabled);
}

(async()=>{
 const browser=await chromium.launch();
 // 1. Settings of an older firmware: eleven screens in the order. The new
 //    screen is off and goes to the end of the order.
 let writes=[],asked=[];
 let page=await openPage(browser,{lang:'en',weatherCity:0,miniScreens:3,
  miniScreenOrder:[0,11,1,10,3,5,6,7,4,8,9]},true,writes,asked);
 const row=page.locator('#scrWidgetsBox');
 assert(await row.isVisible());
 assert(!await page.locator('#scrWidgets').isChecked());
 assert.match(await row.innerText(),/Home server/);
 await save(page);
 assert.equal(writes[0].clock.miniScreens&32768,0);
 assert.deepEqual(writes[0].clock.miniScreenOrder,[0,11,1,10,3,5,6,7,4,8,9,13,12,15,2,14]);
 // 2. Switched on and moved up: it changes places with the row above it
 //    that is shown (crypto; the hidden rows keep their places).
 await page.locator('#scrWidgets').check();
 await page.locator('#screenOrder li[data-page="15"] .moveUp').click();
 await save(page);
 assert.equal(writes[1].clock.miniScreens&32768,32768);
 assert.deepEqual(writes[1].clock.miniScreenOrder,[0,11,1,10,3,5,15,7,4,8,9,13,12,6,2,14]);
 // 3. "Show now" asks the panel for this screen by its name.
 // The click ends before the request is sent, so wait for its answer
 await Promise.all([page.waitForResponse('**/api/screen'), page.locator('#screenOrder li[data-page="15"] .peek').click()]);
 assert.deepEqual(asked,['page=widgets']);
 await page.close();
 // 4. Saved settings are shown again, in Ukrainian.
 writes=[];asked=[];
 page=await openPage(browser,{lang:'uk',weatherCity:0,miniScreens:1|32768,
  miniScreenOrder:[15,0,11,1,10,3,5,6,7,4,8,9,13,12]},true,writes,asked);
 assert(await page.locator('#scrWidgets').isChecked());
 assert.match(await page.locator('#scrWidgetsBox').innerText(),/Домашній сервер/);
 assert.deepEqual(await page.evaluate(()=>screenOrder()),[15,0,11,1,10,3,5,6,7,4,8,9,13,12,2,14]);
 // 5. Switched off again and saved: the panel gets the screen switched
 //    off, the clock stays on, and the page shows it off after a reload.
 await page.locator('#scrWidgets').uncheck();
 await save(page);
 assert.equal(writes[0].clock.miniScreens,1);
 await page.reload();
 await page.waitForFunction(()=>window.configReady);
 assert(!await page.locator('#scrWidgets').isChecked());
 await page.close();
 // 6. A build without the screen (USP_MINI_WIDGETS=0) hides its row. The
 //    stored choice stays as it was when another screen is switched off.
 writes=[];asked=[];
 page=await openPage(browser,{lang:'en',weatherCity:0,miniScreens:3|32768},false,writes,asked);
 assert(!await page.locator('#scrWidgetsBox').isVisible());
 await page.locator('#scrTime').uncheck();
 await save(page);
 assert.equal(writes[0].clock.miniScreens,2|32768);
 await page.close();
 await browser.close();
 console.log('PASS: home server screen: old settings, switch on, order, show now, reload, switch off, build without it');
})().catch(e=>{console.error(e);process.exit(1)});
