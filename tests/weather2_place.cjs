// Offline Chromium test of the second weather place on the web page.
// Point WEBUI_HTML at src/webui.html:
//   WEBUI_HTML=src/webui.html node tests/weather2_place.cjs
// The place search is answered by this test, so no network is needed.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {chromium} = require('playwright-core');
const html = fs.readFileSync(process.env.WEBUI_HTML,'utf8');
// A name with marked letters: the screen fonts cannot draw them, so the
// page must save it in plain letters ("Łódź" as "Lodz").
// The place an overtaken (stale) search answers with: it must never be shown.
const OLD = {id:2950159,name:'Berlin',latitude:52.52437,longitude:13.41053,country:'Germany',timezone:'Europe/Berlin'};
const LODZ = {id:3093133,name:'Łódź',latitude:51.77058,longitude:19.47395,country:'Poland',timezone:'Europe/Warsaw'};

// Open the page with the settings `clock`; `writes` collects what it saves.
async function openPage(browser,clock,writes) {
 const page=await browser.newPage({viewport:{width:900,height:880}});
 const state={mode:'mini',brightness:60,chip:'esp8266',rotation:0,apPassSet:true,clock};
 page.on('pageerror',e=>{throw e});
 await page.route('**/*',async route=>{
  const req=route.request(), url=new URL(req.url());
  if(url.hostname==='geocoding-api.open-meteo.com'){
   // "slow..." names are answered late, so that a newer search overtakes
   // them: "slow" with a place, "slowfail" with a server error.
   // "Look up ID": the place with that GeoNames ID.
   if(url.pathname.endsWith('/get'))return route.fulfill({json:LODZ});
   const name=url.searchParams.get('name');
   if(name.startsWith('slow'))await new Promise(done=>setTimeout(done,700));
   if(name==='slowfail')return route.fulfill({status:500,body:''});
   return route.fulfill({json:{results:[name==='slow'?OLD:LODZ]}});
  }
  if(url.pathname==='/')return route.fulfill({contentType:'text/html; charset=utf-8',body:html});
  if(url.pathname==='/api/config'){
   if(req.method()==='GET')return route.fulfill({json:state});
   const patch=req.postDataJSON();
   writes.push(patch);
   Object.assign(state.clock,patch.clock);
   return route.fulfill({json:{ok:true,reboot:false}});
  }
  if(url.pathname==='/api/status')return route.fulfill({json:{fw:'USP Mini',mode:'sta',connected:true,version:'0.6.1'}});
  return route.abort();
 });
 page.setDefaultTimeout(4000);
 await page.goto('http://mock.test/');
 await page.waitForFunction(()=>window.configReady);
 return page;
}
// Press the main Save button and wait until the save is over.
async function save(page) {
 await page.locator('#saveSettings').click();
 await page.waitForFunction(()=>!document.getElementById('saveSettings').disabled);
}

(async()=>{
 const browser=await chromium.launch();
 // 1. Settings of an older firmware: no second place, a 9-entry order.
 let writes=[];
 let page=await openPage(browser,{lang:'en',weatherCity:0,miniScreens:3,miniScreenOrder:[0,1,3,5,6,7,4,8,9]},writes);
 await page.locator('nav [data-t="weatherSettings"]').click();
 assert.equal(await page.locator('#weather2Label').inputValue(),'');
 assert(!await page.locator('#scrWeather2').isChecked());
 await save(page);
 assert.equal(writes[0].clock.weather2Location,null);
 assert.equal(writes[0].clock.miniScreens&1024,0);
 assert.deepEqual(writes[0].clock.miniScreenOrder,[0,11,1,10,3,5,6,7,4,8,9,13,12,15,2,14]);
 // 2. Find a place: it fills the fields and switches its screen on.
 await page.locator('#weather2Query').fill('Lodz');
 await page.locator('#weather2Query').press('Enter');
 await page.locator('#weather2Matches').selectOption('0');
 assert.equal(await page.locator('#weather2Label').inputValue(),'Lodz');
 await save(page);
 assert.deepEqual(writes[1].clock.weather2Location,{id:3093133,label:'Lodz',lat:51.77058,lon:19.47395});
 assert.equal(writes[1].clock.miniScreens&1024,1024);
 assert.equal(writes[1].clock.weatherCity,0);   // the main place is not touched
 // Combined display uses the same saved bits, and suppresses the separate row.
 await page.locator('#miniWeatherLayout').selectOption('1');
 assert(await page.locator('#screenOrder [data-page="10"]').evaluate(el=>el.hidden));
 assert.equal(await page.evaluate(()=>collect().clock.miniWeatherLayout),1);
 assert.equal(await page.evaluate(()=>collect().clock.miniScreens&1026),1026);
 await page.locator('#miniWeatherLayout').selectOption('2');
 assert.equal(await page.evaluate(()=>collect().clock.miniWeatherLayout),2);
 await page.locator('#miniWeatherLayout').selectOption('0');
 // The longest forecast: the panel keeps and shows five days.
 await page.locator('#miniForecastDays').selectOption('5');
 assert.equal(await page.evaluate(()=>collect().clock.miniForecastDays),5);
 // The moving weather picture: off until the owner switches it on.
 assert.equal(await page.evaluate(()=>collect().clock.miniWeatherMotion),false);
 await page.locator('#miniWeatherMotion').check();
 assert.equal(await page.evaluate(()=>collect().clock.miniWeatherMotion),true);
 // The rotation list has a check box for city 2 that is the same switch
 // as "Show its weather screen" on the Weather tab, both ways.
 await page.locator('nav [data-t="screenSettings"]').click();
 assert(await page.locator('#rotWeather2').isChecked());
 await page.locator('#rotWeather2').uncheck();
 await page.locator('nav [data-t="weatherSettings"]').click();
 assert(!await page.locator('#scrWeather2').isChecked());
 // A layout picture picks its layout; with city 2 off the page says why
 // the shared screen is not used, and city 2 keeps its row.
 await page.locator('.layoutPic[data-layout="2"]').click();
 assert.equal(await page.locator('#miniWeatherLayout').inputValue(),'2');
 assert.match(await page.locator('#weatherLayoutWhy').innerText(),/both weather screens/);
 assert(!await page.locator('#screenOrder [data-page="10"]').evaluate(el=>el.hidden));
 await page.locator('#scrWeather2').check();
 assert.equal(await page.locator('#weatherLayoutWhy').innerText(),'');
 // City 1 counts too: a hand edit that leaves it without a longitude
 // stops the shared screen at once, and fixing it brings it back.
 const lon=await page.locator('#miniLon').inputValue();
 await page.locator('#miniLat').fill('50');
 await page.locator('#miniLon').fill('');
 assert.match(await page.locator('#weatherLayoutWhy').innerText(),/city 1/);
 await page.locator('#miniLon').fill(lon||'30');
 assert.equal(await page.locator('#weatherLayoutWhy').innerText(),'');
 assert(await page.locator('#rotWeather2').isChecked());
 await page.locator('.layoutPic[data-layout="0"]').click();
 // City 2 can be looked up by its GeoNames ID, like city 1.
 await page.locator('#weather2Query').fill('3093133');
 await page.locator('#weather2Card button',{hasText:'Look up ID'}).click();
 await page.locator('#weather2Matches').selectOption('0');
 assert.equal(await page.locator('#weather2Label').inputValue(),'Lodz');
 assert(!await page.locator('#screenOrder [data-page="10"]').evaluate(el=>el.hidden));
 // 3. Coordinates typed by hand lose the GeoNames ID; wrong ones are refused.
 await page.locator('#weather2Lat').fill('52.23');
 await save(page);
 assert.equal(writes[2].clock.weather2Location.id,0);
 assert.equal(writes[2].clock.weather2Location.lat,52.23);
 await page.locator('#weather2Lat').fill('');
 await page.locator('#saveSettings').click();
 await page.locator('#toast').waitFor({state:'visible'});
 assert.equal(writes.length,3);
 await page.close();
 // 3a. Answers out of order: an older, slower search must not replace the
 // result of a newer one, whether it ends with places or with an error.
 writes=[];
 page=await openPage(browser,{lang:'en',weatherCity:0,miniScreens:3},writes);
 await page.locator('nav [data-t="weatherSettings"]').click();
 const options=()=>page.locator('#weather2Matches option').allInnerTexts();
 for(const older of ['slow','slowfail']){
  await page.locator('#weather2Query').fill(older);
  await page.locator('#weather2Query').press('Enter');
  await page.locator('#weather2Query').fill('Lodz');
  await page.locator('#weather2Query').press('Enter');
  await page.locator('#weather2Matches').waitFor({state:'visible'});
  await page.waitForTimeout(1000);   // the older answer has arrived by now
  const shown=await options();
  assert.equal(shown.length,2,older);
  assert(shown[1].includes('Łódź') && !shown.join().includes('Berlin'),older);
  assert(!await page.locator('#weather2Status.err').count(),older);
  await page.locator('#weather2Matches').selectOption('0');
  assert.equal(await page.locator('#weather2Label').inputValue(),'Lodz',older);
 }
 // 3b. "Remove" while a search is on its way: its late answer shows nothing.
 await page.locator('#weather2Query').fill('slow');
 await page.locator('#weather2Query').press('Enter');
 await page.locator('#weather2Card button',{hasText:'Remove city 2'}).click();
 await page.waitForTimeout(1000);
 assert(!await page.locator('#weather2Matches').isVisible());
 assert.equal(await page.locator('#weather2Label').inputValue(),'');
 assert.equal(await page.locator('#weather2Status').innerText(),'');
 await save(page);
 assert.equal(writes[0].clock.weather2Location,null);
 await page.close();
 // 4. A saved place is shown again, and "Remove" sends null.
 writes=[];
 page=await openPage(browser,{lang:'uk',weatherCity:0,miniScreens:1027,
  weather2Location:{id:756135,label:'Warsaw',lat:52.22977,lon:21.01178}},writes);
 assert.equal(await page.locator('#weather2Label').inputValue(),'Warsaw');
 assert.equal(await page.locator('#weather2Lon').inputValue(),'21.01178');
 assert(await page.locator('#scrWeather2').isChecked());
 await page.locator('nav [data-t="weatherSettings"]').click();
 await page.locator('#weather2Card button',{hasText:'Прибрати місто 2'}).click();
 await save(page);
 assert.equal(writes[0].clock.weather2Location,null);
 await page.close();
 // 5. Each layout is saved and read back after a reload; with a shared
 // screen the city 2 row leaves the rotation list. Settings without the
 // layout, or with a value the page does not know, read as 0 and save 0.
 const both={id:756135,label:'Warsaw',lat:52.22977,lon:21.01178};
 for(const [saved,shown] of [[undefined,'0'],[7,'0']]){
  writes=[];
  page=await openPage(browser,{lang:'en',weatherCity:0,miniScreens:1027,weather2Location:both,
   ...(saved===undefined?{}:{miniWeatherLayout:saved})},writes);
  assert.equal(await page.locator('#miniWeatherLayout').inputValue(),shown,'layout '+saved);
  await save(page);
  assert.equal(writes[0].clock.miniWeatherLayout,0,'layout '+saved);
  await page.close();
 }
 writes=[];
 page=await openPage(browser,{lang:'en',weatherCity:0,miniScreens:1027,weather2Location:both},writes);
 for(const layout of ['1','2','0']){
  await page.locator('nav [data-t="weatherSettings"]').click();
  await page.locator('#miniWeatherLayout').selectOption(layout);
  await save(page);
  assert.equal(writes.at(-1).clock.miniWeatherLayout,Number(layout));
  assert.equal(writes.at(-1).clock.miniScreens&1026,1026,'both weather bits kept, layout '+layout);
  await page.reload();
  await page.waitForFunction(()=>window.configReady);
  assert.equal(await page.locator('#miniWeatherLayout').inputValue(),layout);
  assert.equal(await page.locator('#screenOrder [data-page="10"]').evaluate(el=>el.hidden),layout!=='0');
 }
 await browser.close();
 console.log('PASS: second weather place: old settings, search, typed coordinates, wrong value, answers out of order, remove, layout save and read back');
})().catch(e=>{console.error(e);process.exit(1)});
