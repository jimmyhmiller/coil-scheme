"use strict";
const key=Symbol("field"), proto={}, child=Object.create(proto);
let calls=0;
function get() {calls++;return this.n;}
function set(n) {calls++;this.n=n;}
proto.__defineGetter__(key,get);
proto.__defineSetter__(key,set);
console.log(child.__lookupGetter__(key)===get,child.__lookupSetter__(key)===set,calls);
child[key]=7;
console.log(child[key],child.n,calls,proto.propertyIsEnumerable(key));
Object.defineProperty(child,key,{value:undefined});
console.log(child.__lookupGetter__(key),child.__lookupSetter__(key),calls);
const history=[];
const proxy=new Proxy({},{
    getOwnPropertyDescriptor(o,k){history.push(k);},
    getPrototypeOf(o){history.push("prototype");return proto;}
});
console.log(proxy.__lookupGetter__(key)===get,history[0]===key,history[1]);
try {
    child.__defineGetter__({toString(){calls++;return "x";}},3);
} catch (e) { console.log(e.name,calls); }
