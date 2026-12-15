"use strict";
const log=[];
class Box {
    constructor(tag) { this.tag=tag; }
    read(x) {
        const y=this.tag+x;
        if(!y) return;
        return "original:"+y;
    }
}
const a=new Box("a"), b=new Box("b"), proto=Box.prototype, original=proto.read;
const replacement=function(x){ return "changed:"+this.tag+x; };
function invoke(o,x) { log.push(o.read(x)); }
function during(o,f) { log.push(o.read(f())); }
function alter(o,key,v) { o[key]=v; }
function write(o,v) { o.read=v; }
for(let i=0;i<3;i++) {
    invoke(a,i); invoke(b,i);
    write(proto,replacement); invoke(a,i);
    write(proto,original); invoke(b,i);
    alter(proto,"read",replacement); invoke(a,i);
    alter(proto,"read",original); invoke(b,i);
}
during(a,()=>1);
during(a,()=>{ write(proto,replacement); return 2; });
during(a,()=>3);
write(proto,original);
invoke(a,4);
a.read=replacement;
invoke(a,5);
delete a.read;
invoke(a,6);
const other=Object.create(Object.getPrototypeOf(proto));
Object.defineProperty(other,"constructor",{value:Box,writable:true,configurable:true});
Object.defineProperty(other,"read",{value:replacement,writable:true,configurable:true});
Object.setPrototypeOf(b,other);
invoke(b,7); invoke(a,8);
Object.defineProperty(proto,"read",{get(){log.push("get");return replacement;},configurable:true});
invoke(a,9);
Object.defineProperty(proto,"read",{value:original,writable:true,configurable:true});
invoke(a,10);
delete proto.read;
try { invoke(a,11); } catch(e) { log.push(e instanceof TypeError); }
proto.read=original;
invoke(a,12);
for(let i=0;i<12;i++) {
    proto["p"+i]=i;
    invoke(a,i);
}
Object.freeze(proto);
invoke(a,13);
console.log(JSON.stringify(log));
