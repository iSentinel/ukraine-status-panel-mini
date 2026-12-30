// Offline preview logic smoke test; no browser or firmware required.
const fs = require("node:fs");
const vm = require("node:vm");
const assert = require("node:assert/strict");
const path = require("node:path");
const html = fs.readFileSync(path.join(__dirname,"preview.html"),"utf8");
const script = html.split("<script>")[1].split("</script>")[0];
const nodes = {};
function node(tag) {
  return {tag,value:"0",checked:false,children:[],attrs:{},events:{},
    add(o){this.children.push(o)}, append(o){this.children.push(o)},
    replaceChildren(){this.children=[]}, setAttribute(k,v){this.attrs[k]=v},
    addEventListener(k,f){this.events[k]=f}};
}
const document = {getElementById(id){return nodes[id] ??= node(id)},
  createElementNS(ns,tag){return node(tag)}};
const context = vm.createContext({document,Option:function(label,value){this.label=label;this.value=value}});
vm.runInContext(script,context);
let count=0;
for(const size of ["240","r240","r360"]) for(let theme=0;theme<6;theme++)
for(let widget=0;widget<8;widget++) for(const stale of [false,true])
for(const alert of [false,true]){
  Object.assign(nodes.size,{value:size});
  nodes.theme.value=String(theme);nodes.widget.value=String(widget);
  nodes.stale.checked=stale;nodes.alert.checked=alert;
  nodes.size.events.change();
  const s=nodes.screen, shape=size==="240"?"rect":"circle";
  assert.equal(s.attrs.width,size==="r360"?360:240);
  assert.equal(s.children[0].tag,shape);
  const labels=s.children.filter(n=>n.tag==="text").map(n=>n.textContent);
  assert.equal(labels.length,3);
  if(alert){assert.equal(labels[0],"AIR ALERT");assert.equal(labels[1],"KYIV");assert.equal(s.children[1].tag,shape)}
  else if(stale&&widget!==0){assert.equal(labels[1],"—");assert.equal(labels[2],"Source stale")}
  else assert.notEqual(labels[1],"—");
  count++;
}
for(let i=0;i<12;i++){nodes.sheet.value=String(i);nodes.sheet.events.change();assert.ok(fs.existsSync(path.join(__dirname,nodes.art.src)));assert.equal(nodes.source.href,nodes.art.src);assert.match(nodes.issue.href,/issues\/\d+$/)}
console.log("PASS: "+count+" preview states and 12 gallery links (mock DOM, not browser rendering)");
