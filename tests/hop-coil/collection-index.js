"use strict";
var keys=[{}, [], function f(x){return x;}, Object.freeze({p:2}), /rx/, Symbol("key"),
          null, undefined, true, false, "", "missing", -0, NaN, Infinity,
          5, 5.25, -42, BigInt("123456789012345678901234"), BigInt(1)];
var table=new Map();
var set=new Set();
for(var i=0;i<keys.length;i++) {
    table.set(keys[i],i);
    set.add(keys[i]);
}
keys[0].x=12;
keys[1].push(3);
console.log(keys[0].x,keys[1][0],keys[2](123),keys[3].p,keys[4].test("rx"));
console.log(table.size,set.size,table.get(0),table.get(0/0),table.get(10/2),
            table.get(BigInt("123456789012345678901234")),set.has("miss"+"ing"));
console.log(keys.map(function(k){return table.get(k);}).join(),table.has({}),set.has([]));
for(var k of keys) {
    console.log(table.delete(k),set.delete(k),table.delete(k));
}
for(var r=0;r<5;r++) {
    for(var j=0;j<33;j++) table.set(j,j+r);
    for(var j=0;j<27;j++) table.delete(j);
    console.log([...table.keys()].join(),[...table.values()].join(),table.size);
}
var it=table.keys();
console.log(it.next().value);
table.delete(27);
table.delete(28);
table.set(27,66);
console.log(it.next().value);
for(var i=0;i<35;i++) table.set(i,i*i);
console.log(it.next().value);
table.clear();
table.set(8,"a");
console.log(it.next().value,it.next().done);
table.set(1,"b");
console.log(it.next().done);
table.forEach(function(v,k,t){
    console.log(v,k,t===table);
    if(k===8) {t.delete(1);t.set(2,"c");}
});
var weak=new WeakMap(), weakSet=new WeakSet(), live=[];
for(var i=0;i<75;i++) {
    var item={i:i};
    weak.set(item,{back:item});
    weakSet.add(item);
    if(i%3===0) live.push(item);
}
for(var i=0;i<live.length;i++) {
    var item=live[i];
    console.log(weak.get(item).back===item,weakSet.has(item),weak.delete(item),weak.has(item));
    weak.set(item,99);
}
console.log(weak.get(live[12]),weakSet.delete(live[4]),weakSet.has(live[4]));
try {weakSet.add(Symbol.for("registered"));} catch(e){console.log(e.name);}
