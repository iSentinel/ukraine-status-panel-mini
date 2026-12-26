// Offline Chromium test of the AIDA64 tab: what the page saves for it and
// the line of PC readings on Status. The real page runs in the browser, so
// the test works on the page as written and on the minified one.
// Needs: USP_MINI_AIDA64
// Point WEBUI_HTML at src/webui.html:
//   WEBUI_HTML=src/webui.html node tests/aida64_settings.cjs
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {chromium} = require('playwright-core');
const html = fs.readFileSync(process.env.WEBUI_HTML,'utf8');

// Open the page of a firmware with the AIDA64 screen, sensors switched off.
async function openPage(browser) {
 const page=await browser.newPage({viewport:{width:900,height:880}});
 const state={mode:'mini',brightness:60,chip:'esp8266',rotation:0,apPassSet:true,
  clock:{lang:'en',weatherCity:0,miniScreens:3},
  aida64:{enabled:false,inRotation:true,priority:true,largeTemperature:true,host:'',port:8080,limits:{load:[70,90],cpu:[70,85],gpu:[75,88],drive:[55,70]}}};
 page.on('pageerror',e=>{throw e});
 await page.route('**/*',async route=>{
  const url=new URL(route.request().url());
  if(url.pathname==='/')return route.fulfill({contentType:'text/html; charset=utf-8',body:html});
  if(url.pathname==='/api/config')return route.fulfill({json:state});
  if(url.pathname==='/api/status')
   return route.fulfill({json:{fw:'USP Mini',mode:'sta',connected:true,version:'0.6.2'}});
  return route.abort();
 });
 page.setDefaultTimeout(4000);
 await page.goto('http://mock.test/');
 await page.waitForFunction(()=>window.configReady);
 return page;
}
// Fill the fields of the tab and return what the page would save, or the
// text of the error it reports instead.
function settings(page,fields) {
 return page.evaluate(f=>{
  document.getElementById('aidaOn').checked=f.on;
  document.getElementById('scrAida').checked=f.rotation;
  document.getElementById('aidaFirst').checked=!!f.first;
  document.getElementById('aidaLargeTemp').checked=!!f.large;
  document.getElementById('aidaHost').value=f.host;
  document.getElementById('aidaPort').value=f.port;
  try{return {saved:aidaSettings()}}catch(e){return {error:e.message}}
 },fields);
}
// The Status line for the readings `data` while the settings say `enabled`.
function statusLine(page,enabled,data) {
 return page.evaluate(([on,s])=>{C.aida64=on?{enabled:true}:undefined;return aidaStatus(s)},[enabled,data]);
}

(async()=>{
 const browser=await chromium.launch();
 const page=await openPage(browser);
 // The box of the priority PC screen shows the saved choice.
 assert.equal(await page.evaluate(()=>document.getElementById('aidaFirst').checked),true);
 // So does the box of the large temperature.
 assert.equal(await page.evaluate(()=>document.getElementById('aidaLargeTemp').checked),true);
 const fields={on:true,rotation:true,host:'192.168.1.10',port:'8080'};
 assert.deepEqual((await settings(page,fields)).saved,
  {enabled:true,host:'192.168.1.10',port:8080,inRotation:true,priority:false,largeTemperature:false,limits:{load:[70,90],cpu:[70,85],gpu:[75,88],drive:[55,70]}});
 fields.rotation=false;
 assert.equal((await settings(page,fields)).saved.inRotation,false);
 // The priority PC screen: off unless ticked, and shown as saved.
 fields.first=true;
 assert.equal((await settings(page,fields)).saved.priority,true);
 fields.first=false;
 // The large temperature: off unless ticked.
 fields.large=true;
 assert.equal((await settings(page,fields)).saved.largeTemperature,true);
 fields.large=false;
 // Switched on, the address must be a usable IPv4 address of a computer.
 for(const host of ['','localhost','127.0.0.1','10.1.2.256','010.0.0.1','224.1.2.3']){
  fields.host=host;
  assert.match((await settings(page,fields)).error,/IPv4/);
 }
 // Switched off, an empty address is saved as it is.
 fields.on=false;fields.host='';
 assert.equal((await settings(page,fields)).saved.enabled,false);
 for(const port of ['0','65536','1.5','']){
  fields.port=port;
  assert.match((await settings(page,fields)).error,/Port/);
 }
 // Colour limits: what the table holds is saved; yellow must stay below
 // red and red inside the range of the reading.
 fields.port='8080';
 const limit=async(id,value)=>{
  await page.evaluate(([i,v])=>{document.getElementById(i).value=v},[id,value]);
  return settings(page,fields)};
 assert.deepEqual((await limit('aidaWarn_cpu','60')).saved.limits.cpu,[60,85]);
 for(const [id,value] of [['aidaWarn_cpu','85'],['aidaWarn_cpu','0'],['aidaWarn_cpu','60.5'],
                          ['aidaWarn_cpu',''],['aidaHigh_load','101'],['aidaHigh_gpu','151']]){
  const before=await page.evaluate(i=>document.getElementById(i).value,id);
  assert.match((await limit(id,value)).error,/Colours/,id+'='+value);
  await limit(id,before);
 }
 // Status: nothing while the sensors are off, then the fresh readings.
 const data={miniAida64Fresh:true,miniAida64CpuLoad100:0,miniAida64CpuPower100:1045};
 assert.equal(await statusLine(page,false,data),'');
 assert.equal(await statusLine(page,true,data),'CPU 0% · CPU 10.45 W');
 data.miniAida64Fps100=6000;
 assert.match(await statusLine(page,true,data),/FPS 60$/);
 data.miniAida64Fps100=0;
 assert.match(await statusLine(page,true,data),/FPS 0$/);
 data.miniAida64Fresh=false;
 assert.equal(await statusLine(page,true,data),'Offline');
 data.miniAida64Connected=true;
 assert.match(await statusLine(page,true,data),/^Waiting/);
 await browser.close();
 console.log('PASS AIDA64 settings and status');
})().catch(e=>{console.error(e);process.exit(1)});
