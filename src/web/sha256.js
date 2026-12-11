// SHA-256 of an ArrayBuffer as 64 hex digits. The browser's own crypto
// works only on https pages and this page is plain http, so it is done here.
// The constants are the standard ones: fractions of square and cube roots
// of the first prime numbers.
function sha256Hex(buf){
 var K=[],H=[],p=2,ror=function(x,n){return x>>>n|x<<32-n};
 while(K.length<64){
  var prime=true;for(var q=2;q*q<=p;q++)if(p%q===0)prime=false;
  if(prime){if(H.length<8)H.push(Math.pow(p,1/2)%1*4294967296|0);K.push(Math.pow(p,1/3)%1*4294967296|0)}
  p++;
 }
 var n=buf.byteLength,size=(n+72>>6)<<6,m=new Uint8Array(size),v=new DataView(m.buffer),w=new Int32Array(64);
 m.set(new Uint8Array(buf));m[n]=128;
 v.setUint32(size-8,Math.floor(n/536870912));v.setUint32(size-4,n*8>>>0);
 for(var off=0;off<size;off+=64){
  for(var i=0;i<64;i++)w[i]=i<16?v.getUint32(off+i*4):
   w[i-16]+(ror(w[i-15],7)^ror(w[i-15],18)^w[i-15]>>>3)+w[i-7]+(ror(w[i-2],17)^ror(w[i-2],19)^w[i-2]>>>10)|0;
  var a=H[0],b=H[1],c=H[2],d=H[3],e=H[4],f=H[5],g=H[6],h=H[7];
  for(i=0;i<64;i++){
   var t1=h+(ror(e,6)^ror(e,11)^ror(e,25))+(e&f^~e&g)+K[i]+w[i]|0;
   var t2=(ror(a,2)^ror(a,13)^ror(a,22))+(a&b^a&c^b&c)|0;
   h=g;g=f;f=e;e=d+t1|0;d=c;c=b;b=a;a=t1+t2|0;
  }
  H=[H[0]+a|0,H[1]+b|0,H[2]+c|0,H[3]+d|0,H[4]+e|0,H[5]+f|0,H[6]+g|0,H[7]+h|0];
 }
 return H.map(function(x){return ('0000000'+(x>>>0).toString(16)).slice(-8)}).join('');
}
