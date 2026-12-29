// Run the page's real save/status functions with delayed responses and no I/O.
const assert = require("node:assert/strict");
const fs = require("node:fs");
const vm = require("node:vm");
const path = require("node:path");
const file = process.argv[2] || path.join(__dirname, "../src/webui.html");
const page = fs.readFileSync(file, "utf8");

function source(name) {
  const start = page.indexOf("function " + name + "(");
  assert.ok(start >= 0, name);
  const end = page.indexOf("\n", start);
  if (page[end - 1] === "}") return page.slice(start, end);
  return page.slice(start, page.indexOf("\n}", start) + 2);
}

async function run() {
  const pending = [];
  const timers = new Map();
  let id = 0;
  const ctx = vm.createContext({
    configReady: true, settingsSaving: false, statusHeld: 0, statusTimer: 0,
    statusRead: null, STATUS_MS: 5000, document: {hidden: false},
    collectWifi: () => [], toast: () => {}, configSaved: () => true,
    setTimeout(fn, ms) { timers.set(++id, ms); return id; },
    clearTimeout(key) { timers.delete(key); },
    fetch(url, opt) {
      assert.equal(url, "/api/config");
      assert.equal(opt.method, "POST");
      assert.equal(opt.signal, undefined);
      return new Promise(resolve => pending.push(() => resolve({
        ok: true, json: async () => ({ok: true, reboot: true})
      })));
    }
  });
  const functions = ["j", "saveWifi", "quiet", "statusHold", "statusRelease",
                     "loadStatus", "statusNext"];
  vm.runInContext(functions.map(source).join("\n"), ctx);
  ctx.statusNext();
  assert.equal(timers.size, 1);
  ctx.saveWifi();
  ctx.saveWifi();
  assert.equal(pending.length, 2);
  assert.equal(ctx.statusHeld, 2);
  assert.equal(timers.size, 0);
  pending[0]();
  await new Promise(resolve => setImmediate(resolve));
  await ctx.loadStatus();
  assert.equal(ctx.statusHeld, 1);
  assert.equal(timers.size, 0);
  pending[1]();
  await new Promise(resolve => setImmediate(resolve));
  assert.equal(ctx.statusHeld, 0);
  assert.deepEqual([...timers.values()], [5000]);
  console.log("PASS reproduced two saves, status held until both settle");
}
run().catch(error => { console.error(error); process.exitCode = 1; });
