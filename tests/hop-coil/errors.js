"use strict";
function attempt(fn) {
    try {console.log("result",fn());}
    catch(e){console.log(e.name, e instanceof Error,e instanceof TypeError,e instanceof RangeError,e instanceof SyntaxError);}
    finally {console.log("done");}
}
function get(x){return x.item;}
function extend(x){x.a=7;return x.a;}
attempt(function(){return get(null);});
attempt(function(){return extend(Object.freeze({a:2}));});
attempt(function(){return JSON.parse("[1, bad]");});
attempt(function(){return new Array(-5);});
attempt(function(){return [1,2].map(function(){return get(void 0);});});
attempt(function(){throw new RangeError("out of range");});
attempt(function(){throw Error("failed");});
attempt(function(){return "yes";});
var e=new TypeError("bad",{cause:1});
console.log(String(e),e.cause,e.constructor===TypeError);
var other=TypeError("oops");
console.log(String(other),other instanceof Error,other instanceof TypeError);
console.log(Object.getPrototypeOf(TypeError)===Error);
var Saved=TypeError;
TypeError=function Fake(){};
try {get(null);} catch(err) {console.log(err instanceof Saved,err instanceof TypeError,err.name);}

class DataError extends Error {}
const genuine = new DataError("failed");
const wrap = Proxy.revocable(genuine,{});
wrap.revoke();
const fake = Object.create(Error.prototype);
fake[Symbol.toStringTag] = "Error";
for (const item of [genuine, new TypeError(), fake, Error.prototype, wrap.proxy, new Proxy(genuine, {}), 2n, null]) {
    console.log(Error.isError(item));
}
Object.setPrototypeOf(genuine, null);
console.log(Error.isError(genuine));
for (const obj of [{}, {message:3}, {name:""}, {name:undefined, message:undefined}, null, 5, Symbol()]) {
    try { console.log(Error.prototype.toString.call(obj)); }
    catch (err) { console.log(err.name); }
}
const changes = [];
console.log(Error.prototype.toString.call({
    get name() {changes.push("name"); return {toString() {changes.push("convert"); return "changed";}};},
    get message() {changes.push("message"); return "details";}
}), changes.join(","));
