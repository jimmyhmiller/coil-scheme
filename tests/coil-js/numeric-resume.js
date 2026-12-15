function scale(src, dst, count) {
  let i, total=0, q=0;
  for (i=count; i--;) {
    total += src[i] * 3;
    q = total / 7 | 0;
    dst[i] = total % 7;
  }
  return [i, total, q, dst];
}
function backwards(a,b,n) {
  let j,carry=0;
  for (j=n; j>0;) {
    carry = carry + a[j-1] * b[j];
    b[j--] = carry % 100;
    carry = carry / 100 | 0;
  }
  return [j,carry,b];
}
function move(a,n) {
  let i, tmp, j=0;
  for(i=0;i<n;i++) {
    tmp = a[i++];
    a[j++] = tmp + a[i];
  }
  return [a,i,j,tmp];
}
const trace=[];
for(const src of [[1,2,3],[16777216,9,5],[0,1,0],["8",4,8],[-1,9,8],[2,,7],[0.5,4,3]]) {
  console.log(JSON.stringify(scale(src,new Array(src.length),src.length)));
}
const a=[7,6,5,4];
Object.defineProperty(a,1,{get(){ trace.push("read");return 99; }});
const proto=Object.create(Array.prototype);
Object.defineProperty(proto,"1",{set(v){trace.push("set "+v)}});
const b=new Array(a.length);
Object.setPrototypeOf(b,proto);
console.log(JSON.stringify(scale(a,b,a.length)),trace.join());
const src=[1,2,3,4], dst=[];
const probe=new Proxy(src,{ get(t,k){trace.push("p "+k);return t[k];} });
console.log(JSON.stringify(scale(probe,dst,4)),trace.join());
console.log(JSON.stringify(scale(src,Object.freeze([0,0,0,0]),4)));
console.log(JSON.stringify(scale(src,src,4)));
console.log(JSON.stringify(backwards([2,4,6,8],[1,20,30,40,50],4)));
console.log(JSON.stringify(backwards([2,4,"6",8],[1,20,30,40,50],4)));
console.log(JSON.stringify(move([1,2,3,4,5,6],6)));
console.log(JSON.stringify(move([1,2,3,{},5,6],6)));
function shifts(s) {
  let j, k=4;
  for(j=0;j<3;++j) {
    k = k << s[j];
    s[j] = k >>> 1;
  }
  return [s,k,j];
}
console.log(JSON.stringify(shifts([2,1,31])));
function conversion(a,count) {
  let i;
  for(i=count;i--;) a[i] = i;
  return [a,i];
}
console.log(JSON.stringify(conversion([],3)));
console.log(JSON.stringify(conversion([],0)));
console.log(JSON.stringify(conversion([], {valueOf(){trace.push("count");return 2;}})),trace.join());
function exception(a) {
  "use strict";
  let i=9, sum=0;
  try { for(i=4; i--;) { sum += a[i]; a[i] = sum; } }
  catch(e) { return [e.name, i, sum, a]; }
}
const locked=[1,2,3,4];
Object.defineProperty(locked, "1", {writable:false});
console.log(JSON.stringify(exception(locked)));

