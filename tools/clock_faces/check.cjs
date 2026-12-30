// Run from the repository root with Node and a C++17 compiler.
'use strict';
const assert = require('node:assert/strict');
const {execFileSync} = require('node:child_process');
const {mkdtempSync, rmSync} = require('node:fs');
const {tmpdir} = require('node:os');
const path = require('node:path');
const F = require('./renderer.js');

function verifyWords() {
  for (let lang=0; lang<3; lang++) {
    for (let i=0; i<1440; i++) {
      const rows = F.words(i,lang);
      assert(rows.length >= 1 && rows.length <= 3);
      assert(rows.every(s => typeof s==='string' && !!s && !s.includes('undefined')));
    }
  }
  assert.deepEqual(F.words(0,1), ['північ']);
  assert.deepEqual(F.words(720,0), ['полдень']);
  assert.deepEqual(F.words(23*60+45,2), ['quarter to','twelve']);
  assert.deepEqual(F.words(15,0), ['четверть','первого']);
  assert.deepEqual(F.words(630,1), ['пів на','одинадцяту']);
  assert.deepEqual(F.words(5,1), ['дванадцята','нуль п’ять']);
}

function verifyEdges() {
  const normal = {kind:'normal',rise:1320,set:90};
  assert.equal(F.daylight(normal,1319).lit,false);
  assert.equal(F.daylight(normal,1320).phase,0);
  assert.equal(F.daylight(normal,89).lit,true);
  assert.equal(F.daylight(normal,90).lit,false);
  assert.equal(F.daylight({kind:'day'},0).lit,true);
  assert.equal(F.daylight({kind:'night'},0).lit,false);
  assert.equal(F.hm(-1),'23:59');
  const day = Date.UTC(2026,11,30);
  const t = F.fromWall(day,0,0,0);
  assert.equal(F.local(t,0).day,day);
  assert.equal(F.local(t,7).day,day-86400000);
  const ny = 7;
  assert.equal(F.local(F.fromWall(Date.UTC(2026,2,8),150,0,ny),ny).min,210);
  assert.equal(F.fromWall(Date.UTC(2026,10,1),90,0,ny),Date.UTC(2026,10,1,5,30));
}

function verifySolar(binary) {
  const input=[],expected=[];
  for(let city=0;city<F.cities.length;city++){
    for(let day=Date.UTC(2026,0,1);day<Date.UTC(2027,0,1);day+=86400000){
      const d=new Date(day),t=F.model(F.fromWall(day,720,0,city),city,1);
      input.push([...F.cities[city].slice(3,5),2026,d.getUTCMonth()+1,d.getUTCDate(),t.offset].join(' '));
      expected.push([['normal','day','night'].indexOf(t.sun.kind),t.sun.rise??0,t.sun.set??0]);
    }
  }
  const got=execFileSync(binary,[],{input:input.join('\n')+'\n',encoding:'utf8'}).trim().split('\n');
  assert.equal(got.length,expected.length);
  let exact=0;
  got.forEach((line,i)=>{
    const v=line.split(' ').map(Number),exp=expected[i];
    assert.equal(v[0],exp[0],input[i]);
    if(line===exp.join(' '))exact++;
    for(let j=1;j<3;j++){
      const diff=Math.abs(v[j]-exp[j]);
      assert(Math.min(diff,1440-diff)<=1,input[i]);
    }
  });
  console.log('SunTimes.cpp parity', exact, 'exact of', got.length, 'within one minute');
}

verifyWords();
verifyEdges();
const tmp = mkdtempSync(path.join(tmpdir(),'mini-clock-'));
try {
  const binary=path.join(tmp,'sun');
  execFileSync('g++',['-std=c++17','-Isrc','-Itests/host_include','src/SunTimes.cpp',
    'tools/clock_faces/sun_probe.cpp','-o',binary],{cwd:path.resolve(__dirname,'../..')});
  verifySolar(binary);
} finally {
  rmSync(tmp,{recursive:true,force:true});
}
console.log('PASS clock face model');
