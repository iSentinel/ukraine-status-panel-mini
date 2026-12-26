// Offline Chromium test of the PC sensors (AIDA64) row on the web page
// (Screens -> Screen rotation) and of the AIDA64 tab.
// Needs: USP_MINI_AIDA64
// Point WEBUI_HTML at src/webui.html:
//   WEBUI_HTML=src/webui.html node tests/aida64_screen.cjs
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {chromium} = require('playwright-core');
const html = fs.readFileSync(process.env.WEBUI_HTML,'utf8');

// A screen order the owner arranged on a firmware without the PC screen.
const LEGACY_ORDER=[9,8,7,4,6,5,3,10,1,0,11,13,12,15];

// Open the Screens tab. `aida64` is the "aida64" part of the settings, or
// null for a firmware built without the screen. `writes` collects what
// the page saves.
async function openPage(browser,lang,aida64,writes) {
 const page=await browser.newPage({viewport:{width:900,height:880}});
 const clock={lang,weatherCity:0,miniScreens:3,miniScreenOrder:LEGACY_ORDER.slice()};
 const state={mode:'mini',brightness:60,chip:'esp8266',rotation:0,apPassSet:true,clock};
 if(aida64)state.aida64=aida64;
 page.on('pageerror',e=>{throw e});
 await page.route('**/*',async route=>{
  const req=route.request(), url=new URL(req.url());
  if(url.pathname==='/')return route.fulfill({contentType:'text/html; charset=utf-8',body:html});
  if(url.pathname==='/api/config'){
   if(req.method()==='GET')return route.fulfill({json:state});
   const patch=req.postDataJSON();
   writes.push(patch);
   Object.assign(state.clock,patch.clock);
   if(patch.aida64)state.aida64=patch.aida64;
   return route.fulfill({json:{ok:true,reboot:false}});
  }
  if(url.pathname==='/api/status')
   return route.fulfill({json:{fw:'USP Mini',mode:'sta',connected:true,version:'0.6.2'}});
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
 const on={enabled:true,inRotation:true,host:'192.168.1.10',port:8080,limits:{load:[70,90],cpu:[70,85],gpu:[75,88],drive:[55,70]}};
 // 1. The row has a name in each language of the page.
 const names={en:'PC sensors (AIDA64)',uk:'Датчики ПК (AIDA64)',ru:'Датчики ПК (AIDA64)'};
 for(const lang of Object.keys(names)){
  const page=await openPage(browser,lang,on,[]);
  const text=await page.locator('#scrAidaBox').innerText();
  assert.equal(text.split('\n')[0].trim(),names[lang]);
  assert(!text.includes(' / '));
  await page.close();
 }
 // 2. An order saved without the PC screen: the row is last, the other
 //    screens keep their order, and it is saved that way.
 let writes=[];
 let page=await openPage(browser,'en',on,writes);
 assert(await page.locator('#navAida').isVisible());
 assert(await page.locator('#scrAidaBox').isVisible());
 assert(await page.locator('#scrAida').isChecked());
 assert.deepEqual(await page.evaluate(()=>screenOrder()),LEGACY_ORDER.concat(2,14));
 await save(page);
 assert.deepEqual(writes[0].clock.miniScreenOrder,LEGACY_ORDER.concat(2,14));
 assert.equal(writes[0].aida64.inRotation,true);
 // 3. Taken out of the rotation: reading the sensors stays on, and the
 //    saved screens of the other pages do not change.
 await page.locator('#scrAida').uncheck();
 await save(page);
 assert.deepEqual({...writes[1].aida64},{enabled:true,host:'192.168.1.10',port:8080,inRotation:false,priority:false,largeTemperature:false,limits:{load:[70,90],cpu:[70,85],gpu:[75,88],drive:[55,70]}});
 assert.equal(writes[1].clock.miniScreens,writes[0].clock.miniScreens);
 assert.deepEqual(writes[1].clock.miniScreenOrder,LEGACY_ORDER.concat(2,14));
 // 4. Put back and moved up one place: the new place is saved.
 await page.locator('#scrAida').check();
 await page.locator('#screenOrder li[data-page="2"] .moveUp').click();
 await save(page);
 assert.equal(writes[2].aida64.inRotation,true);
 assert.equal(writes[2].clock.miniScreenOrder.length,16);
 assert(writes[2].clock.miniScreenOrder.indexOf(2)<14);
 await page.close();
 // 5. Saved as "not in the rotation": the box is shown unchecked again.
 page=await openPage(browser,'uk',{...on,inRotation:false},[]);
 assert(!await page.locator('#scrAida').isChecked());
 await page.close();
 // 6. A firmware without the screen: no row, no tab, nothing saved for it.
 writes=[];
 page=await openPage(browser,'en',null,writes);
 assert(!await page.locator('#scrAidaBox').isVisible());
 assert(!await page.locator('#navAida').isVisible());
 await save(page);
 assert.equal(writes[0].aida64,undefined);
 await browser.close();
 console.log('PASS AIDA64 screen row, rotation switch and old screen order');
})().catch(e=>{console.error(e);process.exit(1)});
