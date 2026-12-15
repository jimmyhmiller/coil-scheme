"use strict";
const trace=[];
function* counted(n) {
    try { for(let i=0;i<n;i++) {trace.push(i);yield i;} }
    finally { trace.push("end"); }
}
const chain=counted(10).map((n,i)=>n+i).filter(n=>n%4===0).drop(1).take(2);
console.log(trace.join(),chain.next().value,trace.join());
console.log(chain.toArray().join(),trace.join(),chain.next().done);
class List extends Iterator {
    constructor(values){ super();this.values=values;this.pos=0; }
    next(){ return this.pos<this.values.length ? {value:this.values[this.pos++]} : {done:true}; }
}
const seq=new List([4,5,6]);
console.log(seq instanceof Iterator,Iterator.from(seq)===seq,Object.prototype.toString.call(seq));
console.log(seq.flatMap((x,i)=>[i,x]).reduce((t,x,i)=>t+x*i));
const it=Iterator.from("a😄b");
console.log(it.take(2).toArray().join("/"),it.next().value);
console.log(Iterator.concat([1,2],new Set([3,4]),counted(3)).find(x=>x===4));
console.log(Iterator.from([1,2,3]).some(x=>x===2),Iterator.from([1,2,3]).every(x=>x<3));
let count=0;
const obj={get next(){trace.push("get next");return ()=>({value:count++,done:count>6});},
    get return(){trace.push("get return");return function(){trace.push("return");return {};};}};
const wrapped=Iterator.from(obj);
console.log(wrapped.take(1).toArray().join(),trace.join());
let joined="";
wrapped.forEach((v,i)=>{joined+=i+"/"+v;});
console.log(joined);
const raw=Iterator.prototype.map.call({next(){return {value:9};},return(){trace.push("throw close");throw 4;}},()=>{throw 123;});
try {raw.next();} catch(e){console.log(e,trace.join(),raw.next().done);}
let rec;
rec=Iterator.from([5]).map(x=>{try{rec.next();}catch(e){console.log(e instanceof TypeError);}return x;});
console.log(rec.next().value);
const outer=counted(3).flatMap(x=>counted(x+1));
console.log(outer.next().value,outer.return().done,trace.join());
