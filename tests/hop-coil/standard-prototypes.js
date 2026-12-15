"use strict";
const p={x:1};
const q={__proto__:p,y:2};
const s={["__proto__"]:3};
const k="__proto__";
const u={[k]:p};
const __proto__=0;
const t={__proto__};
const noProto={__proto__:null};
noProto.__proto__=1;
console.log(q.x,s.__proto__,u.__proto__===p,t.__proto__,noProto.__proto__,Object.getPrototypeOf(noProto));
const log=[];
Object.defineProperty(Object.prototype,"other",{set(x){log.push(x);},configurable:true});
const key=Symbol("name");
const tracker=new Proxy({get other(){log.push("getter");return 7;},[key]:8},{
    ownKeys(t){log.push("keys");return Reflect.ownKeys(t);},
    getOwnPropertyDescriptor(t,k){log.push("check "+String(k));return Object.getOwnPropertyDescriptor(t,k);}
});
const copy={...null,...q,...u,...tracker};
console.log(copy.y,copy.__proto__===p,Object.getPrototypeOf(copy)===Object.prototype,copy.other,copy[key],log.join());
delete Object.prototype.other;
const o={get 0(){return this.n;},set 0(v){this.n=v+2;},get v(){return this[0];}};
o[0]=4;
console.log(o.v,o.n);
console.log(Array.isArray(Array.prototype),Array.prototype.length,"length" in Object.create(Array.prototype));
console.log(typeof Function.prototype,Function.prototype(),String.prototype.length);
console.log(Object.prototype.toString.call(Number.prototype),Object.prototype.toString.call(Boolean.prototype));
function lookup(a,i){return a[i];}
const a=[1,,3];
console.log(lookup(a,1),lookup(a,1));
Array.prototype[1]=22;
const got=lookup(a,1);
delete Array.prototype[1];
console.log(got,lookup(a,1),Array.prototype.length);
Array.prototype.length=0;
