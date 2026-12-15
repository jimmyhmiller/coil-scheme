"use strict";
function add(a,v) { return a.push(v); }
function write(a,i,v) { return a[i]=v; }
function read(a,i) { return a[i]; }
function exercise(a) {
  console.log(a.label,read(a,-1),read(a,0),read(a,4),add(a,1),write(a,4,4),a.length);
}
const row=[];
row.label="tag";
for(let i=0;i<15;i++) row["field"+i]=i;
exercise(row);
row[-1]=42;
exercise(row);
delete row[-1];
exercise(row);
row.push=function(v){return this.label+v;};
exercise(row);
delete row.push;
exercise(row);
const keyed=[];
keyed.label="other";
Object.defineProperty(keyed,"-1",{get(){return this.label;},configurable:true});
console.log(read(keyed,-1),read(keyed,1));
Object.freeze(keyed);
try { add(keyed,2); } catch(e) { console.log(e.name); }
try { write(keyed,3,8); } catch(e) { console.log(e.name); }
Object.defineProperty(Array.prototype,"-1",{get(){return this.label+" fallback";},configurable:true});
console.log(read(row,-1),read(keyed,-1));
delete Array.prototype[-1];
console.log(read(row,-1));
