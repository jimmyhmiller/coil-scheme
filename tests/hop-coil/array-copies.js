"use strict";
const original=Object.freeze([9,,1,undefined,21,,3]);
function report(x) {
    console.log(x.join("/"),Object.keys(x).length,Object.getPrototypeOf(x)===Array.prototype);
}
report(original.toSorted());
report(original.toSorted((x,y)=>x-y));
report(original.toReversed());
report(original.with(-2,"ok"));
report(original.toSpliced());
report(original.toSpliced(1));
report(original.toSpliced(1,2,"a","b","c"));
report(original);
const seen=[];
const source=new Proxy({length:4,0:"d",1:"a",3:"b"},{
    get(x,key) { seen.push(key); return x[key]; },
    has() { throw new Error("unexpected has"); },
    set() { throw new Error("unexpected set"); }
});
for (const method of [
    x=>Array.prototype.toSorted.call(x),
    x=>Array.prototype.toReversed.call(x),
    x=>Array.prototype.with.call(x,-3,"z"),
    x=>Array.prototype.toSpliced.call(x,1,2,"new")
]) {
    seen.length=0;
    report(method(source));
    console.log(seen.join());
}
const wide={length:2**53,9007199254740990:"end"};
report(Array.prototype.toSpliced.call(wide,0,2**53-2));
try { Array.prototype.toSpliced.call(wide,0,0,1); } catch (e) { console.log(e.name); }
try { original.with(7,0); } catch (e) { console.log(e.name); }
const dirty=[1,4,2];
report(dirty.toSorted((x,y)=>{dirty.length=0;return y-x;}));
console.log(dirty.length);
