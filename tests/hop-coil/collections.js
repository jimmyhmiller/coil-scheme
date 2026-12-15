"use strict";
function print(v){console.log(JSON.stringify(v));}
function get(map,k) {return map.get(k);}
function has(table,k) {return table.has(k);}
function put(map,k,v) {return map.set(k,v);}
function add(set,k) {return set.add(k);}
function del(table,k) {return table.delete(k);}
const key={id:1};
const sym=Symbol("same");
const map=new Map(), set=new Set();
for(const k of [key,sym,-0,NaN,"abc",undefined,null,false,1.5,17,2147483648,"",Infinity]) {
    const value={n:map.size};
    print([put(map,k,value)===map,add(set,k)===set,get(map,k)===value,has(map,k),has(set,k)]);
}
for(const k of [key,sym,0,0/0,["a","bc"].join(""),undefined,null,false,1.5,17,2147483648,"",Infinity]) {
    const item=get(map,k);
    print([item.n,has(set,k),map.size,set.size]);
    const v={k:item.n};
    put(map,k,v);
    print([get(map,k)===v,del(map,k),del(map,k),del(set,k),del(set,k)]);
}
print([set.keys===set.values,map.keys===map.values]);
for(const k of ["a","b","c"]) put(map,k,k);
const iter=map.keys();
print(iter.next());
del(map,"b");
del(map,"a");
put(map,"a","new");
print(iter.next());
print(iter.next());
print(iter.next());
map.clear();
put(map,"x","late");
print(iter.next());
const weak=new WeakMap();
const ws=new WeakSet();
print([put(weak,key,"found")===weak,add(ws,key)===ws,get(weak,key),has(ws,key),del(weak,key),del(ws,key)]);
for (const bad of [
    ()=>Map.prototype.get.call(set,1),
    ()=>Map.prototype.set.call(weak,key,2),
    ()=>Set.prototype.has.call(map,0),
    ()=>Set.prototype.delete.call(map,"x"),
    ()=>WeakMap.prototype.has.call(map,key)
]) {
    try {print(bad());} catch(e) {console.log(e.name);}
}
const old=Map.prototype.get;
Map.prototype.get=function(k){return "wrapped "+k;};
print(get(map,"x"));
Map.prototype.get=old;
print(get(map,"x"));
for(const k of [2n,2n**80n,-(2n**80n),"a\x00b","漢字😀"]) put(map,k,"value");
for(const k of [2,2n,2n**80n,-(2n**80n),"a\x00c","a\x00b","漢字😀"]) {
    print([get(map,k),has(map,k),del(map,k)]);
}
