// Needs: USP_MINI_AIDA64
// Exercise the real settings and status helpers without a running device.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const page = fs.readFileSync(process.env.WEBUI_HTML || 'src/webui.html', 'utf8');
const fields = {aidaOn:true, scrAida:true, aidaHost:'192.168.1.10', aidaPort:'8080'};
const ctx = {gv:k=>fields[k], gc:k=>fields[k], C:{}};
for (const name of ['ipv4', 'aidaSettings', 'aidaStatus']) {
  const start = page.indexOf('function ' + name + '(');
  assert.ok(start >= 0);
  const body = page.slice(start).split(/\n(?=function |\/\/|<)/)[0];
  vm.runInNewContext(body, ctx);
}
assert.deepEqual({...ctx.aidaSettings()}, {enabled:true, host:'192.168.1.10', port:8080, inRotation:true});
fields.scrAida = false;
assert.equal(ctx.aidaSettings().inRotation, false);
for (const host of ['', 'localhost', '127.0.0.1', '10.1.2.256', '010.0.0.1', '224.1.2.3']) {
  fields.aidaHost = host;
  assert.throws(ctx.aidaSettings, /IPv4/);
}
fields.aidaOn = false;
fields.aidaHost = '';
assert.equal(ctx.aidaSettings().enabled, false);
for (const port of ['0', '65536', '1.5', '']) {
  fields.aidaPort = port;
  assert.throws(ctx.aidaSettings, /Port/);
}
const data = {miniAida64Fresh:true, miniAida64CpuLoad100:0, miniAida64CpuPower100:1045};
assert.equal(ctx.aidaStatus(data), '');
ctx.C.aida64 = {enabled:true};
assert.equal(ctx.aidaStatus(data), 'CPU 0% · CPU 10.45 W');
data.miniAida64Fps100 = 6000;
assert.match(ctx.aidaStatus(data), /FPS 60$/);
data.miniAida64Fps100 = 0;
assert.match(ctx.aidaStatus(data), /FPS 0$/);
data.miniAida64Fresh = false;
assert.equal(ctx.aidaStatus(data), 'Offline');
data.miniAida64Connected = true;
assert.match(ctx.aidaStatus(data), /^Waiting/);
console.log('PASS AIDA64 settings and status');
