// Needs: USP_MINI_MEDS
// Offline Chromium test of the medicines card on the settings page (Screens
// tab). Point WEBUI_HTML at src/webui.html:
//   WEBUI_HTML=src/webui.html node tests/meds.cjs
// The panel is answered by this test, so no network is needed.
const assert=require('node:assert/strict');
const fs=require('node:fs');
const {chromium}=require('playwright-core');
const html=fs.readFileSync(process.env.WEBUI_HTML,'utf8');
const NOW=Date.UTC(2027,0,5,13,20)/1000;   // Tuesday 15:20 in Kyiv
const SAVED='1111100 2027-01-01 00:00 2027-01-31 08:00,20:00 Вітамін D|1 таблетка';

// Open the page of a panel with the settings `clock`. `panel` collects what
// the page sends and holds what the panel answers.
async function openPage(browser,clock,panel) {
 const page=await browser.newPage({viewport:{width:900,height:880}});
 const state={mode:'mini',brightness:60,chip:'esp8266',rotation:0,apPassSet:true,clock};
 Object.assign(panel,{writes:[],wishes:[],doses:[],files:{old:'',new:''},fail:false,...panel});
 page.on('pageerror',e=>{throw e});
 await page.clock.setFixedTime(NOW*1000);
 await page.route('**/*',async route=>{
  const req=route.request(),url=new URL(req.url());
  if(url.pathname==='/')return route.fulfill({contentType:'text/html; charset=utf-8',body:html});
  if(url.pathname==='/api/config'){
   if(req.method()==='GET')return route.fulfill({json:state});
   const patch=req.postDataJSON();
   panel.writes.push(patch); Object.assign(state.clock,patch.clock);
   return route.fulfill({json:{ok:true,reboot:false}});
  }
  if(url.pathname==='/api/meds')return answerMeds(route,req,url,panel);
  if(url.pathname==='/api/status')return route.fulfill({json:{fw:'USP Mini',mode:'sta',connected:true,version:'0.7.0',miniSportsError:'disabled'}});
  return route.abort();
 });
 page.setDefaultTimeout(4000);
 await page.goto('http://mock.test/');
 await page.waitForFunction(()=>window.configReady);
 await page.locator('nav [data-t="screenSettings"]').click();
 return page;
}
// The panel's /api/meds: two doses or 100 bytes in one answer, so that the
// page has to ask for more parts, also in the middle of a letter.
function answerMeds(route,req,url,panel) {
 if(panel.fail)return route.fulfill({status:503,json:{ok:false,error:'Not saved'}});
 if(req.method()==='POST'){
  panel.wishes.push(req.postData());
  const form=new URLSearchParams(req.postData());
  if(form.get('do')==='clear')panel.files={old:'',new:''};
  panel.doses=panel.doses.map(d=>d.includes(' '+form.get('at')+' ')?form.get('do')+d.slice(1):d);
  return route.fulfill({json:{ok:true}});
 }
 const from=Number(url.searchParams.get('from')),file=url.searchParams.get('file');
 const body=file?Buffer.from(panel.files[file]).subarray(from,from+100):panel.doses.slice(from,from+2).map(d=>d+'\n').join('');
 return route.fulfill({contentType:'text/plain; charset=utf-8',body});
}
async function save(page) {
 await page.locator('#saveSettings').click();
 await page.waitForFunction(()=>!document.getElementById('saveSettings').disabled);
}

// The list: loaded, saved unchanged, a new medicine, wrong rows.
async function checkList(browser) {
 const panel={};
 const page=await openPage(browser,{lang:'en',weatherCity:0,miniScreens:3,tz:'Europe/Kyiv',miniMeds:SAVED,miniMedsPrivate:false},panel);
 const row=n=>page.locator('#medRows .eventRow').nth(n);
 const field=(n,name,i=0)=>row(n).locator('[data-f='+name+']').nth(i);
 await save(page);
 assert.equal(panel.writes[0].clock.miniMeds,SAVED);
 // The dose alone does not start the medicine anew, another time does.
 await field(0,'dose').fill('2 таблетки');
 await save(page);
 assert.equal(panel.writes[1].clock.miniMeds,SAVED.replace('1 таблетка','2 таблетки'));
 await field(0,'time',1).fill('21:00');
 await page.locator('#medAdd').click();
 await field(1,'name').fill('  Omega|3 ');
 await field(1,'dose').fill('5 ml');
 await field(1,'time',0).fill('22:30');
 await field(1,'time',2).fill('09:05');
 await field(1,'time',3).fill('09:05');
 await field(1,'first').fill('2027-01-10');
 await row(1).locator('.medDays input').nth(6).uncheck();
 await page.locator('#medAdd').click();   // a row without a name is left out
 await page.locator('#miniMedsPrivate').check();
 await save(page);
 assert.equal(panel.writes[2].clock.miniMeds,
  '1111100 2027-01-05 15:20 2027-01-31 08:00,21:00 Вітамін D|2 таблетки\n'+
  '1111110 2027-01-10 00:00 ---------- 09:05,22:30 Omega/3|5 ml');
 assert.equal(panel.writes[2].clock.miniMedsPrivate,true);
 // What the panel would refuse stops the save with a note.
 const wrong=async(change,note)=>{
  await change();
  await page.locator('#saveSettings').click();
  await page.waitForFunction(text=>document.getElementById('medsStatus').textContent.includes(text),note)};
 await wrong(()=>field(1,'last').fill('2027-01-09'),'before the first');
 await field(1,'last').fill('');
 await wrong(()=>field(1,'name').fill('я'.repeat(25)),'too long');
 await field(1,'name').fill('я'.repeat(24));
 await wrong(async()=>{await field(1,'time',0).fill('');await field(1,'time',1).fill('')},'Choose the time');
 await field(1,'time',0).fill('08:00');
 await field(0,'name').fill('Medicine 193');   // two names with one key in the panel
 await wrong(()=>field(1,'name').fill('Medicine 263'),'similar name');
 await field(0,'name').fill('Omega');
 await wrong(()=>field(1,'name').fill('Omega'),'similar name');
 assert.equal(panel.writes.length,3);
 // One name on other days or at another time is fine.
 for(let i=0;i<5;i++)await row(1).locator('.medDays input').nth(i).uncheck();
 await row(1).locator('.medDays input').nth(6).check();
 await save(page);
 for(let i=0;i<5;i++)await row(1).locator('.medDays input').nth(i).check();
 await field(1,'time',0).fill('09:00');
 await save(page);
 assert.equal(panel.writes.length,5);
 while(await row(0).count())await row(0).locator('button').click();
 for(let i=0;i<8;i++)await page.locator('#medAdd').click();
 assert(await page.locator('#medAdd').isDisabled());
 await page.close();
}

// The doses of today: order, buttons, answers, and a panel that fails.
async function checkToday(browser) {
 const at=h=>NOW-15*3600-1200+h*3600;
 const panel={doses:['A '+at(20)+' 7 Вітамін D|1 таблетка','D '+at(15)+' 9 Dose / Аспірин|','N '+at(8)+' 7 Вітамін D|1 таблетка']};
 const page=await openPage(browser,{lang:'uk',weatherCity:0,miniScreens:3,tz:'Europe/Kyiv',miniMeds:SAVED},panel);
 await page.waitForFunction(()=>document.querySelectorAll('.medDose').length===3);
 await page.evaluate(()=>applyLang('uk'));
 const dose=n=>page.locator('.medDose').nth(n);
 assert.match(await dose(0).innerText(),/05\.01 08:00 Вітамін D, 1 таблетка Не підтверджено/);
 // The name of a medicine is never taken for a text in two languages.
 assert.match(await dose(1).innerText(),/Dose \/ Аспірин Час прийняти/);
 assert.equal(await dose(1).locator('button').count(),3);
 assert.equal(await dose(2).locator('button').count(),2);   // nothing to put off yet
 await dose(1).locator('button').nth(1).click();
 await page.waitForFunction(()=>document.querySelectorAll('.medDose')[1].textContent.includes('Відкладено'));
 await dose(1).locator('button').nth(0).click();
 await page.waitForFunction(()=>document.querySelectorAll('.medDose')[1].querySelectorAll('button').length===1);
 assert.deepEqual(panel.wishes,['do=L&at='+at(15)+'&key=9','do=T&at='+at(15)+'&key=9']);
 panel.fail=true;
 await dose(0).locator('button').first().click();
 await page.waitForFunction(()=>document.getElementById('medNote').textContent.includes('спробуйте'));
 assert.match(await dose(0).innerText(),/Не підтверджено/);
 // On a phone nothing is wider than the card.
 await page.setViewportSize({width:360,height:800});
 assert(await page.locator('#medsCard').evaluate(el=>el.scrollWidth<=el.clientWidth+1));
 await page.close();
}

// The history: both files, the table, the CSV file, deleting.
async function checkHistory(browser) {
 const panel={files:{old:'T 1799128800 1799129520 Вітамін D|1 таблетка|\nT 1799128800 1799129520 Віт\n',
  new:'N 1799172000 1799186400 Вітамін D|1 таблетка|\n\nS 1799128800 1799186460 =A"1||\n'}};
 const page=await openPage(browser,{lang:'en',weatherCity:0,miniScreens:3,tz:'Europe/Kyiv',miniMeds:''},panel);
 await page.locator('#medsCard button',{hasText:'Show'}).click();
 await page.waitForFunction(()=>document.querySelectorAll('#medTable tr').length===3);
 assert.match(await page.locator('#medTable tr').nth(2).innerText(),/05\.01 08:00\s+Вітамін D, 1 таблетка\s+Taken\s+05\.01 08:12/);
 const [file]=await Promise.all([page.waitForEvent('download'),page.locator('#medsCard button',{hasText:'CSV'}).click()]);
 assert.equal(fs.readFileSync(await file.path(),'utf8'),'\ufeffplanned,answer,answered,medicine,dose\r\n'+
  '2027-01-05 08:00,taken,2027-01-05 08:12,"Вітамін D","1 таблетка"\r\n'+
  '2027-01-05 20:00,not confirmed,,"Вітамін D","1 таблетка"\r\n'+
  '2027-01-05 08:00,skipped,2027-01-06 00:01,"\'=A""1",""\r\n');
 page.on('dialog',d=>d.accept());
 await page.locator('#medsCard button',{hasText:'Delete'}).click();
 await page.waitForFunction(()=>!document.querySelectorAll('#medTable tr').length);
 assert.deepEqual(panel.wishes,['do=clear']);
 await page.close();
}

(async()=>{
 const browser=await chromium.launch();
 await checkList(browser);
 await checkToday(browser);
 await checkHistory(browser);
 // A firmware without medicines: the card is hidden and nothing is sent.
 const panel={};
 const page=await openPage(browser,{lang:'en',weatherCity:0,miniScreens:3},panel);
 assert(await page.locator('#medsCard').isHidden());
 assert(await page.locator('#sportsMedsBox').isHidden());
 await save(page);
 assert(!('miniMeds' in panel.writes[0].clock)&&!('miniMedsPrivate' in panel.writes[0].clock));
 await browser.close();
 console.log('PASS: medicines: list, checks, doses of today, answers, history, CSV, hidden card');
})().catch(e=>{console.error(e);process.exit(1)});
