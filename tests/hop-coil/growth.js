"use strict";
function add(a, v) { return a.push(v); }
function expand(a,n) {
    for(var i=0;i<n;i++) {
        if(add(a,{id:i})!==a.length) throw Error("push length");
    }
    var total=0;
    for(var j=a.length-n;j<a.length;j++) total+=a[j].id;
    console.log(a.length,total,0 in a,a[0]===undefined);
}
expand([],4099);
expand(["start"],78);
expand(new Array(7),865);
var object={push:function(v){return "changed"+v;}};
console.log(add(object,11));
var plain=[], old=Array.prototype.push;
Array.prototype.push=function(v){return this.length+v;};
var changed=add(plain,82);
Array.prototype.push=old;
console.log(plain.length,changed);
var hits=0;
Object.defineProperty(Array.prototype,"4",{configurable:true,set:function(v){hits+=v;}});
var a=[1,2,3,4];
var n=add(a,9);
delete Array.prototype[4];
console.log(n,a.length,hits,4 in a);
var b=[];
Object.freeze(b);
try {add(b,1);} catch(e){console.log(e.name);}
// In-range overwrites, hole filling, capacity growth, and observable
// receiver changes all use the assignment expression's original value.
function store(a,i,v){return a[i]=v;}
var more=[];
for(var i=0;i<2049;i++) {
    const item={index:i};
    if(store(more,i,item)!==item) throw Error("wrong result");
}
store(more,4100,11);
store(more,2310,33);
console.log(more.length,2050 in more,more[2003].index,more[2310]);
var intercepted=0, array=[0,1,2,3];
Object.defineProperty(Array.prototype,"4",{configurable:true,set:function(n){intercepted=n;}});
var assigned=store(array,4,46);
delete Array.prototype[4];
console.log(array.length,assigned,intercepted);
