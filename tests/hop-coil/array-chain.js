"use strict";
function append(a,x) {return a.push(x);}
function add(x) {
    const a=[1,2];
    const n=append(a,x);
    return [n,a.length,a[2],Object.prototype.hasOwnProperty.call(a,2)];
}
let effects="";
const data=[add(3),add(4)];
const push=Array.prototype.push;
Array.prototype.push=function(value) { effects+="p"+value; return push.call(this,value+2); };
const replaced=add(6);
Array.prototype.push=push;
const restored=add(8);
const descriptor={
    get(){return 23;},
    set(v){effects+="s"+v;},
    configurable:true
};
Object.defineProperty(Object.prototype,"2",descriptor);
const intercepted=add(10);
const twice=add(11);
delete Object.prototype[2];
const restoredAgain=add(12);
const previous=Object.getPrototypeOf(Array.prototype);
const bridge=Object.create(previous);
Object.defineProperty(bridge,2,descriptor);
Object.setPrototypeOf(Array.prototype,bridge);
const changedParent=add(13);
Object.setPrototypeOf(Array.prototype,previous);
const final=add(14);
console.log(JSON.stringify([data,replaced,restored,intercepted,twice,restoredAgain,changedParent,final,effects]));
