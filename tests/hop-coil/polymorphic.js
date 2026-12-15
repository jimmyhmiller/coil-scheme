"use strict";
// Reuse a single access site across enough distinct layouts to evict
// entries. Same shapes can have different prototype objects and values.
function readField(x) { return x.score; }
function inspect(xs) {
  let total=0;
  for(let i=0;i<xs.length;++i) {
    const n=readField(xs[i]);
    if (n!==undefined) total+=n;
  }
  return total;
}
const rows=[], parents=[];
for(let i=0;i<110;++i) {
  const parent={};
  parent["prop"+i]=true;
  parent.score=200+i;
  const row=Object.create(parent);
  if(i%3===1) row.score=i;
  if(i%3===0) row["slot"+i]=i;
  parents.push(parent);
  rows.push(row);
}
for(let k=0;k<3;++k) console.log(inspect(rows));
var invoked=0;
for(let i=0;i<rows.length;++i) {
  if(i%5===0) Object.defineProperty(parents[i],"score",{get:function(){return ++invoked;}});
  else if(i%5===1) delete rows[i].score;
  else if(i%5===2) Object.setPrototypeOf(rows[i],parents[i-1]);
  else if(i%5===3) parents[i].score=-i;
  else { delete parents[i].score; rows[i].score=i+1; }
}
for(let k=0;k<3;++k) console.log(inspect(rows),invoked);

function Large(n) {
  for(let i=0;i<n;i++) this["field"+i]=i;
}
for(const n of [5,15,20,0,33,8,9]) {
  let r=new Large(n);
  console.log(Object.keys(r).length,r.field0,r.field7,r.field18);
}
// Assign through one site at varying offsets, including out-of-line
// storage, collisions, newly frozen slots, and inherited setters.
function update(row,value) { return row.score=value; }
const targets=[];
for(let n=0;n<42;n++) {
  const r=new Large(n%12);
  r["variant"+n]=n;
  r.score=n;
  targets.push(r);
}
for(let n=0;n<4;n++) {
  let sum=0;
  for(let i=0;i<targets.length;i++) {
    const row=targets[i];
    const value={owner:row,id:i+n};
    if(update(row,value)!==value||row.score.owner!==row) throw Error("wrong write");
    sum+=row.score.id+row["variant"+i];
  }
  console.log(sum);
}
let events=[];
const setter={set score(v){ events.push(this.variant7,v); }};
Object.setPrototypeOf(targets[7],setter);
delete targets[7].score;
Object.defineProperty(targets[1],"score",{writable:false});
Object.defineProperty(targets[11],"score",{set(v){events.push(this.variant11,v);}});
Object.freeze(targets[28]);
for(const i of [1,7,11,28,10,7,11,1]) {
  try { console.log(i,update(targets[i],i+30)); }
  catch(e) { console.log(i,e.name,targets[i].score.id); }
}
console.log(events.join(),targets[10].score,Object.hasOwn(targets[7],"score"));
