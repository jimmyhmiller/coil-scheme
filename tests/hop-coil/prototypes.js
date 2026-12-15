"use strict";
function load(o) {return o.p;}
function check(a,b) {
    console.log(load(a),load(b),load(a),load(b));
}
var base={p:3},other={p:5},mid=Object.create(base);
var a=Object.create(mid),b=Object.create({p:4});
check(a,b);
Object.setPrototypeOf(mid,other);
check(a,b);
other.p=6;
check(a,b);
mid.p=8;
check(a,b);
delete mid.p;
check(a,b);
a.q=9;
Object.defineProperty(other,"p",{configurable:true,get:function(){return this.q;}});
check(a,b);
delete other.p;
check(a,b);
Object.setPrototypeOf(mid,null);
check(a,b);
check({p:10},{q:11,p:12});
check({q:13,p:14},{p:15});
Object.setPrototypeOf(mid,{p:17});
check(a,b);
var first={p:19}, second={q:20,p:21};
check(first,second);
Object.defineProperty(first,"p",{get:function(){return 23;}});
check(first,second);
Object.setPrototypeOf(mid,first);
check(a,b);

// The legacy accessor checks the receiver before ignoring an invalid
// prototype argument. Other primitives are object-coercible.
{
    const setter = Object.getOwnPropertyDescriptor(Object.prototype, "__proto__").set;
    for (const receiver of [null, undefined, 3, true, ""]) {
        for (const value of [undefined, 5, null, {}]) {
            try { console.log(setter.call(receiver, value)); }
            catch (err) { console.log(err.name); }
        }
    }
}
