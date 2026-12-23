// Offline Chromium test of the ready AIDA64 profile and of the card
// "Readings now" of the AIDA64 tab.
//
// The page builds the profile (function aidaProfile of src/webui.html);
// the same text is kept in assets/aida64/usp-mini.rslcd for people who
// take it from the repository. This test checks that the two are equal,
// that the file is plain ASCII and that every label in it is one the
// firmware reads (src/MiniAida64Stream.h).
// Needs: USP_MINI_AIDA64
// Point WEBUI_HTML at src/webui.html:
//   WEBUI_HTML=src/webui.html node tests/aida64_profile.cjs
// After a change of the profile in the page, write the file again:
//   WEBUI_HTML=src/webui.html node tests/aida64_profile.cjs --update
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const {chromium} = require('playwright-core');

const ROOT = path.resolve(__dirname,'..');
const PROFILE = path.join(ROOT,'assets','aida64','usp-mini.rslcd');
const html = fs.readFileSync(process.env.WEBUI_HTML,'utf8');

// The labels the firmware reads, taken from its list of keys ("CPU_LOAD ").
function firmwareLabels() {
 const code=fs.readFileSync(path.join(ROOT,'src','MiniAida64Stream.h'),'utf8');
 const list=code.match(/= \{("CPU_LOAD [^}]*)\}/);
 assert.ok(list,'the list of keys in MiniAida64Stream.h was not found');
 return list[1].match(/"[^"]*"/g).map(key=>key.slice(1,-2));
}
// Open the AIDA64 tab of a firmware whose settings hold `aida64`.
async function openPage(browser,aida64) {
 const page=await browser.newPage({viewport:{width:900,height:880},acceptDownloads:true});
 const state={mode:'mini',brightness:60,chip:'esp8266',rotation:0,apPassSet:true,
  clock:{lang:'en',weatherCity:0,miniScreens:3},aida64};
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
 await page.locator('nav [data-t="aidaSettings"]').click();
 return page;
}
// Show the status `s` on the page and return the text of "Readings now".
async function live(page,s) {
 await page.evaluate(status=>{
  showStatus(Object.assign({fw:'USP Mini',mode:'sta',connected:true,version:'0.6.2'},status));
 },s);
 return page.locator('#aidaLive').innerText();
}
// Check the text of the profile: its frame, its labels and its units.
function checkProfile(text) {
 assert.ok(/^[\x20-\x7e\r\n]*$/.test(text),'the profile must be plain ASCII');
 const lines=text.split('\r\n');
 assert.deepEqual(lines.slice(0,3),['<LCDVER>200</LCDVER>','<LCDBGCOLOR>0</LCDBGCOLOR>','<LCDPAGE1>']);
 assert.deepEqual(lines.slice(-2),['</LCDPAGE1>','']);
 const items=lines.slice(3,-2).map(line=>{
  const m=line.match(/^ <ID>\[SIMPLE\](\w+)<\/ID>.*<SHWLBL>1<\/SHWLBL><LBL>(\w+)<\/LBL><SHWUNT>1<\/SHWUNT><UNT>([^<]*)<\/UNT><ITMX>0<\/ITMX><ITMY>(\d+)<\/ITMY>$/);
  assert.ok(m,'unexpected line: '+line);
  return {id:m[1],label:m[2],unit:m[3],y:Number(m[4])};
 });
 // Every sensor once, every line in a place of its own.
 assert.equal(new Set(items.map(i=>i.id)).size,items.length);
 items.forEach((item,n)=>assert.equal(item.y,n*12));
 // Every label of the firmware is in the profile, and no other label.
 assert.deepEqual([...new Set(items.map(i=>i.label))],firmwareLabels());
 const units={CPU_LOAD:'%',RAM_LOAD:'%',GPU_LOAD:'%',CPU_TEMP:' C',SSD_TEMP:' C',
  GPU_TEMP:' C',CPU_POWER:' W',
  NET_RX:' KB/s',NET_TX:' KB/s',FPS:' FPS'};
 items.forEach(item=>assert.equal(item.unit,units[item.label],item.id));
}

(async()=>{
 const browser=await chromium.launch();
 const page=await openPage(browser,{enabled:true,inRotation:true,host:'192.168.1.10',port:8080});
 // 1. The profile of the page and the file of the repository are the same.
 const text=await page.evaluate(()=>aidaProfile());
 checkProfile(text);
 if(process.argv.includes('--update')){
  fs.mkdirSync(path.dirname(PROFILE),{recursive:true});
  fs.writeFileSync(PROFILE,text);
 }
 assert.equal(fs.readFileSync(PROFILE,'utf8'),text,
  'assets/aida64/usp-mini.rslcd differs from the page: run this test with --update');
 // 2. The button hands over the same text as a file with the right name.
 const [download]=await Promise.all([page.waitForEvent('download'),
  page.locator('#aidaSteps button').click()]);
 assert.equal(download.suggestedFilename(),'usp-mini.rslcd');
 assert.equal(fs.readFileSync(await download.path(),'utf8'),text);
 // 3. Readings now: fresh readings, one row each; a missing one says so.
 let shown=await live(page,{miniAida64Fresh:true,miniAida64Connected:true,
  miniAida64CpuLoad100:800,miniAida64CpuTemp100:4850,miniAida64Rx100:0,
  miniAida64GpuLoad100:6400,miniAida64GpuTemp100:7700});
 assert.match(shown,/Readings arrive/);
 assert.match(shown,/CPU load\s+8%/);
 assert.match(shown,/CPU temperature\s+48\.5 °C/);
 assert.match(shown,/Download\s+0 KB\/s/);
 assert.match(shown,/GPU load\s+64%/);
 assert.match(shown,/GPU temperature\s+77 °C/);
 assert.match(shown,/Memory in use\s+no sensor "RAM_LOAD"/);
 assert.ok(!shown.includes(' / '),'one language only: '+shown);
 // 4. No link: the reason in plain words and the time of the next try.
 shown=await live(page,{miniAida64Fresh:false,miniAida64Connected:false,
  miniAida64Error:'connect',miniAida64RetryInMs:4200});
 assert.match(shown,/No connection/);
 assert.match(shown,/The PC does not answer/);
 assert.match(shown,/Next try, seconds\s+5/);
 assert.ok(!/CPU load/.test(shown));
 shown=await live(page,{miniAida64Fresh:false,miniAida64Connected:true,miniAida64Error:'stale'});
 assert.match(shown,/Connected, waiting for readings/);
 assert.match(shown,/Import the ready profile/);
 // 5. Reading switched off in the settings.
 await page.evaluate(()=>{C.aida64.enabled=false});
 assert.match(await live(page,{miniAida64Fresh:false}),/Reading is off/);
 // 6. The words follow the language of the page.
 await page.evaluate(()=>{C.aida64.enabled=true});
 await page.evaluate(()=>applyLang('uk'));
 shown=await live(page,{miniAida64Fresh:true,miniAida64Connected:true,miniAida64CpuLoad100:800});
 assert.match(shown,/Показання надходять/);
 assert.match(shown,/Навантаження CPU\s+8%/);
 assert.match(shown,/немає датчика «FPS»/);
 assert.match(shown,/немає датчика «GPU_LOAD»/);
 // 7. The advice to reserve the address stands under the address field.
 assert.match(await page.textContent('#aidaCard'),/Закріпіть цю адресу за ПК в роутері/);
 await browser.close();
 console.log('PASS AIDA64 profile and readings');
})().catch(e=>{console.error(e);process.exit(1)});
