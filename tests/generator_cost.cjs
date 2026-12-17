// Offline Chromium test of the generator cost calculator on the "Rates" tab
// (fuel prices card, docs/FUEL_PRICES.md). Point WEBUI_HTML at the page.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {chromium} = require('playwright-core');
const html = fs.readFileSync(process.env.WEBUI_HTML,'utf8');

// Prices the way the panel sends them (src/MiniFuelStatus.h): kopecks per
// litre, "old" after 36 hours, a fuel without a price left out.
const PRICES={wog:{old:false,a95:8190,dp:9490,lpg:5990},
 klo:{old:true,a95:7970,dp:9170}};

// Opens the page against a mock panel whose status carries `prices`.
// Returns the page, its errors and a short way to find an element.
async function openPanel(browser,prices,lang='en') {
 const page=await browser.newPage({viewport:{width:390,height:880}});
 const errors=[];
 page.on('pageerror',e=>errors.push(e.message));
 const status={fw:'USP Mini',mode:'sta',connected:true,version:'0.6.1',
  miniFuelError:'',miniFuelTime:1797260000,miniFuelChains:2};
 if(prices)status.miniFuelPrices=prices;
 await page.route('**/*',route=>{
  const path=new URL(route.request().url()).pathname;
  if(path==='/')return route.fulfill({contentType:'text/html; charset=utf-8',body:html});
  if(path==='/api/config')return route.fulfill({json:{mode:'mini',chip:'esp8266',brightness:60,
   clock:{lang,miniScreens:1|512,miniFuel:5,miniRotateSec:5}}});
  if(path==='/api/status')return route.fulfill({json:status});
  return route.abort();
 });
 page.setDefaultTimeout(4000);
 await page.addInitScript(l=>localStorage.setItem('uspLang',l),lang);
 await page.goto('http://mock.test/');
 await page.waitForFunction(()=>window.configReady);
 await page.locator('#navRates').click();
 return {page,errors,el:id=>page.locator('#'+id)};
}

// The table as text rows: [chain, price, cost].
async function tableRows(page) {
 return page.$$eval('#genCost tr',rows=>rows.slice(1).map(r=>
  Array.from(r.cells).map(c=>c.textContent.trim())));
}

// The pure calculation, without the page around it.
async function calculation(browser) {
 const {page,errors}=await openPanel(browser,PRICES);
 const costs=await page.evaluate(p=>[
  generatorCosts(p,'a95',1.5,2),
  generatorCosts(p,'lpg',1.5,2),
  generatorCosts(null,'a95',1.5,2),
  generatorCosts(p,'a95',0,2),
  generatorCosts(p,'a95',1.5,25)],PRICES);
 // 81.90 UAH x 1.5 L/h x 2 h = 245.70: rounded to whole hryvnias.
 assert.deepEqual(costs[0],[{chain:'WOG',price:8190,old:false,cost:246},
  {chain:'KLO',price:7970,old:true,cost:239}]);
 assert.deepEqual(costs[1],[{chain:'WOG',price:5990,old:false,cost:180}],'KLO has no gas');
 assert.deepEqual(costs[2],[],'no prices: no cost');
 assert.deepEqual(costs[3],[],'no consumption: no cost');
 assert.deepEqual(costs[4],[],'more than 24 hours: no cost');
 assert.deepEqual(errors,[]);
 console.log('PASS generator cost calculation');
 await page.close();
}

// The card: a note until the consumption is entered, then one row per
// chain, the old chain marked; the inputs survive a reload.
async function card(browser) {
 const {page,errors,el}=await openPanel(browser,PRICES);
 assert(await el('genCalc').isVisible());
 assert.match(await el('genNote').innerText(),/Enter the consumption/);
 assert.equal(await page.locator('#genCost tr').count(),0);
 await el('genLph').fill('1.5');
 await el('genHours').fill('2');
 assert(!await el('genNote').isVisible());
 assert.deepEqual(await tableRows(page),
  [['WOG','81.90','≈ 246'],['KLO (old)','79.70','≈ 239']]);
 assert.equal(await page.locator('#genCost tr.old').count(),1);
 await el('genFuel').selectOption('lpg');
 assert.deepEqual(await tableRows(page),[['WOG','59.90','≈ 180']]);
 await page.reload();
 await page.waitForFunction(()=>window.configReady);
 assert.equal(await el('genLph').inputValue(),'1.5');
 assert.equal(await el('genHours').inputValue(),'2');
 assert.equal(await el('genFuel').inputValue(),'lpg');
 assert.equal(await page.locator('#genCost tr').count(),2);
 assert.deepEqual(errors,[]);
 console.log('PASS generator cost card');
 await page.close();
}

// A panel with no prices (fuel screen off, or an older firmware): no cost,
// only the note that says what to do. The page is in Ukrainian here.
async function noPrices(browser) {
 const {page,errors,el}=await openPanel(browser,null,'uk');
 await el('genLph').fill('1.5');
 assert.match(await el('genNote').innerText(),/Цін на пальне на панелі ще немає/);
 assert.equal(await page.locator('#genCost tr').count(),0);
 assert.deepEqual(errors,[]);
 console.log('PASS generator cost without prices');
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
  await calculation(browser);
  await card(browser);
  await noPrices(browser);
 }finally{await browser.close()}
})().catch(e=>{console.error(e);process.exitCode=1});
