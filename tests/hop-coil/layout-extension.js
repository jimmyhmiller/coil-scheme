"use strict";
function Record(n) {
    this.left=n;
    this.right=n+1;
    this.step=2;
    this.name="item";
}
function finish(r,change) {
    r.open=true;
    r.closed=false;
    const before=r.left+r.right+r.step+r.min+r.max;
    if(change) change(r);
    return [before,r.name,r.left,r.right,r.step,r.min,r.max,r.open,r.closed];
}
function initialize(r,n,change) {
    r.min=0;
    r.max=n;
    const sum=r.left+r.right+r.step;
    if(r.min>r.max) r.step=-r.step;
    if(r.right===r.left) r.right+=r.step;
    return [sum,r.name,finish(r,change)];
}
const sample=new Record(10);
console.log(Object.keys(sample).join(), 'open' in sample, 'min' in sample);
for(let i=0;i<4;i++) console.log(JSON.stringify(initialize(sample,i)));
const reordered=new Record(9);
reordered.closed=true;
reordered.max=10;
console.log(JSON.stringify(initialize(reordered,-1)));
console.log(JSON.stringify(initialize(sample,4,r=>{
    delete r.open;
    r.open="changed";
    r.extra=true;
    delete r.min;
    r.min=-1;
})));
const plain=new Record(5);
console.log(JSON.stringify(initialize(plain,11)));
const trace=[];
console.log(JSON.stringify(initialize(plain,12,r=>{
    Object.defineProperty(r,"closed",{
        get(){trace.push("get");return this.max;},
        set(v){trace.push("set",v);this.max++;}
    });
})));
console.log(JSON.stringify(initialize(plain,13)),JSON.stringify(trace));
Object.freeze(sample);
try {initialize(sample,20);} catch(e){console.log(e.name);}

// A matching layout may spill, then recover its previous shape. Slot
// accesses after the callback must see the new values and backing store.
const growing = new Record(3);
console.log(JSON.stringify(initialize(growing, 5, r => {
    for (let i = 0; i < 40; i++) r['key' + i] = i;
    for (let i = 39; i >= 0; i--) delete r['key' + i];
    r.left = 99;
    r.name = { after: true };
})));
