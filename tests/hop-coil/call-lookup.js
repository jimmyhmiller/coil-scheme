"use strict";
const data={length:2**53+2,9007199254740989:"x",9007199254740990:"y",slice(){throw Error("wrong slice");}};
console.log(Array.prototype.slice.call(data,9007199254740989,9007199254740991).join());
const ab=new ArrayBuffer(8,{maxByteLength:12});
const bytes=new Uint8Array(ab);
bytes[1]=17;
const end={valueOf(){ab.resize(2);return 4;}};
const copy=Array.prototype.slice.call(bytes,1,end);
console.log(copy.length,copy[0],1 in copy);
const log=[];
const obj={x:1};
const has=Object.prototype.hasOwnProperty;
function prop(){log.push("key");return "x";}
function receiver(){log.push("obj");return obj;}
function lookup(){return Object.prototype.hasOwnProperty.call(receiver(),prop());}
console.log(lookup());
for(const key of ["call","apply"]) {
    Object.defineProperty(has,key,{
        configurable:true,
        get(){
            log.push("read "+key);
            return function(r,k){
                log.push(this===has,r===obj,String(k));
                return false;
            };
        }
    });
}
const result=lookup();
const applied=has.apply(receiver(),[prop()]);
delete has.call;
delete has.apply;
console.log(result,applied,lookup(),log.join());
const set=new Set();
delete Set.prototype[Symbol.toStringTag];
console.log(Array.prototype.toString.call(set));
Object.defineProperty(Map.prototype,Symbol.toStringTag,{value:42});
console.log(Object.prototype.toString.call(new Map()));
