// Needs: USP_MINI_SPORTS
// Offline Chromium test of the Formula 1 screen on the settings page
// (Screens -> Screen rotation). Point WEBUI_HTML at src/webui.html:
//   WEBUI_HTML=src/webui.html node tests/sports_screen.cjs
// The panel is answered by this test, so no network is needed.
// Needs: USP_MINI_CRYPTO
// (it moves a screen past the crypto row of the screen order)
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {chromium} = require('playwright-core');
const html = fs.readFileSync(process.env.WEBUI_HTML,'utf8');
const SPORTS = 4096;   // bit of the sports screen in "miniScreens"

// Open the page with the settings `clock`. `sports` says whether the
// panel's firmware has the sports screen (its status then has
// "miniSportsError"). `writes` collects what the page saves, `asked` the
// screens asked for with the "show now" buttons.
async function openPage(browser,clock,sports,writes,asked) {
 const page=await browser.newPage({viewport:{width:900,height:880}});
 const state={mode:'mini',brightness:60,chip:'esp8266',rotation:0,apPassSet:true,clock};
 const status={fw:'USP Mini',mode:'sta',connected:true,version:'0.6.1'};
 if(sports)Object.assign(status,{miniSportsError:'disabled',miniF1TablesError:'disabled'});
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
 // 1. A panel with the sports screen and the settings of an older
 //    firmware (eleven screens in the order): the screen is offered, off,
 //    and goes to the end of the order, after the diagnostics screen.
 let writes=[],asked=[];
 let page=await openPage(browser,{lang:'en',weatherCity:0,miniScreens:3,
  miniScreenOrder:[0,11,1,10,3,5,6,7,4,8,9]},true,writes,asked);
 await page.waitForFunction(()=>!document.getElementById('scrSportsBox').hidden);
 assert(!await page.locator('#scrSports').isChecked());
 await save(page);
 assert.equal(writes[0].clock.miniScreens&SPORTS,0);
 assert.deepEqual(writes[0].clock.miniScreenOrder,[0,11,1,10,3,5,6,7,4,8,9,13,12,15,2,14]);
 // 2. Switched on, it is saved; "show now" asks the panel for "sports".
 await page.locator('#scrSports').check();
 await save(page);
 assert.equal(writes[1].clock.miniScreens&SPORTS,SPORTS);
 // The click ends before the request is sent, so wait for its answer
 await Promise.all([page.waitForResponse('**/api/screen'), page.locator('#scrSportsBox .peek').click()]);
 assert.deepEqual(asked,['page=sports']);
 // 3. Moved up by one place, it stays there after the save. The rows of
 //    this panel that are hidden (alert, Shelly, SvitloBot, fuel,
 //    diagnostics) are
 //    skipped: the screen changes places with the crypto screen (6).
 await page.locator('#scrSportsBox .moveUp').click();
 await save(page);
 assert.deepEqual(writes[2].clock.miniScreenOrder,[0,11,1,10,3,5,12,7,4,8,9,13,6,15,2,14]);
 // 4. The Sport card: the race calendar at first; the chosen views and the
 //    competition are saved; without any view the calendar is.
 const view=bit=>page.locator('#sportsViews input[data-sports-bit="'+bit+'"]');
 assert.deepEqual(writes[2].clock.miniSports,{views:1,football:0,remind:0});
 assert(await view(1).isChecked());
 // On a phone every choice keeps its text inside its own box.
 await page.setViewportSize({width:360,height:800});
 assert(await page.locator('#sportsViews label').evaluateAll(all=>all.every(el=>el.scrollWidth<=el.clientWidth+1)));
 await page.setViewportSize({width:900,height:880});
 await view(1).uncheck(); await view(4).check(); await view(16).check(); await view(32).check();
 await page.locator('#miniFootball').selectOption('4');
 await page.locator('#miniSportsRemind').selectOption('30');
 await save(page);
 assert.deepEqual(writes[3].clock.miniSports,{views:52,football:4,remind:30});
 for(const bit of [4,16,32])await view(bit).uncheck();
 await save(page);
 assert.equal(writes[4].clock.miniSports.views,1);
 // The Ukrainian clubs in Europe have no table: its box is hidden.
 await page.locator('#miniFootball').selectOption('1');
 assert(await page.locator('#sportsLeagueBox').isHidden());
 // This panel sent no list of events: their card is hidden, nothing is saved.
 assert(await page.locator('#eventsCard').isHidden());
 assert(await page.locator('#sportsEventsBox').isHidden());
 assert(!('miniEvents' in writes[4].clock));
 await page.close();
 // 5. A panel built without the sports screen: the row is hidden, and a
 //    save keeps the screen's bit as the panel has it (an imported setting).
 writes=[];asked=[];
 page=await openPage(browser,{lang:'uk',weatherCity:0,miniScreens:3|SPORTS},false,writes,asked);
 await page.waitForFunction(()=>document.getElementById('scrSportsBox').hidden);
 await save(page);
 assert.equal(writes[0].clock.miniScreens&SPORTS,SPORTS);
 assert(await page.locator('#sportsCard').isHidden());
 await page.close();
 // 6. Events and reminders: the saved list is shown and comes back
 //    unchanged, also a reminder time that is not in the list of the page.
 writes=[];asked=[];
 const saved='2027-01-05 18:30 n 45 Стоматолог\n2027-03-08 --:-- y - День';
 page=await openPage(browser,{lang:'en',weatherCity:0,miniScreens:3,miniEvents:saved},true,writes,asked);
 await page.waitForFunction(()=>!document.getElementById('eventsCard').hidden);
 await save(page);
 assert.equal(writes[0].clock.miniEvents,saved);
 // A new event; an empty row and a removed one are left out.
 const row=n=>page.locator('#eventRows .eventRow').nth(n);
 await row(0).locator('button').click();
 await page.locator('#eventAdd').click();
 await row(1).locator('[data-f=text]').fill(' Dentist ');
 await row(1).locator('[data-f=day]').fill('2027-02-01');
 await row(1).locator('[data-f=time]').fill('09:05');
 await row(1).locator('[data-f=repeat]').selectOption('w');
 await page.locator('#eventAdd').click();
 await save(page);
 assert.equal(writes[1].clock.miniEvents,'2027-03-08 --:-- y - День\n2027-02-01 09:05 w 30 Dentist');
 // A text that is too long, or no date, stops the save with a note.
 await page.locator('#eventAdd').click();
 await row(2).locator('[data-f=text]').fill('я'.repeat(25));
 await page.locator('#saveSettings').click();
 await page.waitForFunction(()=>document.getElementById('eventsStatus').textContent.includes('too long'));
 await row(2).locator('[data-f=text]').fill('я'.repeat(24));
 await row(2).locator('[data-f=day]').fill('');
 await page.locator('#saveSettings').click();
 await page.waitForFunction(()=>document.getElementById('eventsStatus').textContent.includes('date'));
 assert.equal(writes.length,2);
 // Eight rows at most.
 for(let i=3;i<8;i++)await page.locator('#eventAdd').click();
 assert(await page.locator('#eventAdd').isDisabled());
 await row(7).locator('button').click();
 assert(await page.locator('#eventAdd').isEnabled());
 await browser.close();
 console.log('PASS: sports screen: offered only when built, old order, on, show now, order, views, hidden build, events');
})().catch(e=>{console.error(e);process.exit(1)});
