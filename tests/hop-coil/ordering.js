"use strict";

function asc(v) {return v.sort((a,b)=>a-b);}
function desc(v) {return v.sort((a,b)=>b-a);}
function byScore(v) {return v.sort((a,b)=>a.score-b.score);}
function byLevel(v) {return v.sort((a,b)=>b.level-a.level);}
const scores=[1,-2,0,-0,1.5,2,-2,-0,0,-Infinity,Infinity];
for (const order of [asc,desc]) {
    const print=x=>Object.is(x,-0)?"-0":String(x);
    const a=scores.slice();
    console.log(order(a)===a,a.map(print).join());
    const b=[1,,undefined,3,2,,undefined];
    order(b);
    console.log(b.join(),Object.keys(b).join());
    console.log(order([0,NaN,2]).map(print).join());
    console.log(order([2,"3","10",1]).join());
    const ints=[];
    for(let i=0;i<8192;i++) ints.push((i*13%29)-12);
    order(ints);
    console.log(ints.reduce((s,v,i)=>s+v*i,0));
    const large=[];
    for(let i=0;i<4096;i++) large.push(Math.imul(i,1685332231));
    order(large);
    console.log(large.reduce((s,v,i)=>s+v*(i%7),0));
    const max=Number.MAX_SAFE_INTEGER;
    console.log(order([1,-max,max-1,3,max,-max+1]).join());
    const custom=[7,8,9];
    custom.sort=function(f){return String(f(1,3))+" "+this.length;};
    console.log(order(custom));
    try {order(Object.freeze([4,1]));} catch(e) {console.log(e.name);}
}
const rows=[];
for(let i=0;i<300;i++) rows.push(i%2?{id:i,level:i%5,score:i%7}:{score:i%7,level:i%5,id:i});
const keys=()=>rows.map(row=>row.id).join();
byScore(rows);
console.log(keys());
byLevel(rows);
console.log(keys());
const calls=[];
function item(n) {
    return {get score(){calls.push(n);return n;}};
}
const two=[item(4),item(3)];
byScore(two);
console.log(two[0].score,two[1].score,calls.length);
const observed=[{score:2},new Proxy({score:1},{get(t,k){calls.push(k);return t[k];}})];
byScore(observed);
console.log(observed[0].score,calls.length);
let count=0;
const pair=[3,2];
pair.sort((a,b)=>{count++;return a-b;});
console.log(pair.join(),count);
const r=[{valueOf(){count++;return 2;},score:3},{valueOf(){count++;return 1;},score:2}];
r.sort((a,b)=>{+a;return a.score-b.score;});
console.log(r[0].score,count);
const many=[];
for(let i=0;i<240;i++) many.push(i);
let comparisons=0;
many.sort((a,b)=>{comparisons++;return a===b?0:-1;});
console.log(many.length,new Set(many).size,comparisons>0);
const same=Array.from({length:128},(_,i)=>({a:i%4,i}));
const check=same.slice().sort((x,y)=>x.a-y.a);
console.log(check.every((x,i)=>!i||x.a>check[i-1].a||x.a===check[i-1].a&&x.i>check[i-1].i));
// Stable multi-key ordering, including nullish defaults lowered to
// temporaries by transpilers. A late guard failure must be invisible.
function multi(v) {
    return v.sort((a,b)=>{
        var x,y;
        return ((x=b.score)!=null?x:0)-((y=a.score)!=null?y:0)||a.id-b.id;
    });
}
const ties=Array.from({length:240},(_,i)=>({score:i%5,id:i%11,ordinal:i}));
console.log(multi(ties).map(x=>x.ordinal).join());
console.log(multi([{id:2},{score:null,id:1},{score:3,id:3}]).map(x=>x.id).join());
console.log(multi([{score:Infinity,id:2},{score:Infinity,id:1}]).map(x=>x.id).join());
let reads=0;
const late=[{id:2,get score(){reads++; return 4;}},{id:1,score:4}];
console.log(multi(late).map(x=>x.id).join(),reads);
const replace=[{id:1,score:1},{id:2,score:2}];
replace.sort=function(cmp){return [cmp(this[1],this[0])];};
console.log(multi(replace).join());
