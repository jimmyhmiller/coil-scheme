"use strict";
function check(fn) {
    try { console.log(fn()); } catch(e) { console.log(e.name); }
}
const storage=new SharedArrayBuffer(3,{maxByteLength:32});
const bytes=new Uint8Array(storage);
const pairs=new Uint16Array(storage,2);
const fixed=new Uint8Array(storage,1,2);
const view=new DataView(storage,2);
const tail=bytes.subarray(1);
const copy=structuredClone({storage,bytes,pairs,fixed});
function status() {
    console.log(storage.byteLength,storage.maxByteLength,storage.growable,
                bytes.length,bytes.join(),pairs.length,fixed.length,tail.length,view.byteLength,
                copy.storage.byteLength,copy.storage.maxByteLength,copy.storage.growable,
                copy.bytes.buffer===copy.storage,copy.bytes.join(),copy.pairs.length,copy.fixed.length);
}
bytes.set([1,2,3]);
status();
console.log(storage.grow(3));
storage.grow(6);
status();
Atomics.store(copy.bytes,5,127);
copy.storage.grow(9);
status();
const calls=[];
check(()=>storage.grow({valueOf(){calls.push("grow");copy.storage.grow(16);return 11;}}));
check(()=>storage.grow(NaN));
check(()=>storage.grow(33));
check(()=>storage.grow(-1));
check(()=>storage.grow(2**53));
const plain=storage.slice(2,12);
console.log(plain.growable,plain.byteLength,plain.maxByteLength,new Uint8Array(plain).join());
check(()=>plain.grow({valueOf(){calls.push("fixed");return 11;}}));
console.log(calls.join());
status();
check(()=>new SharedArrayBuffer(2,{maxByteLength:1}));
check(()=>new SharedArrayBuffer(0,{maxByteLength:2**50}));
check(()=>SharedArrayBuffer.prototype.grow.call(new ArrayBuffer(1,{maxByteLength:2}),2));
const target=function(){}.bind();
Object.defineProperty(target,"prototype",{get(){calls.push("prototype");throw new SyntaxError();}});
check(()=>Reflect.construct(SharedArrayBuffer,[0,{get maxByteLength(){calls.push("options");return 4;}}],target));
console.log(calls.join());
const empty=new SharedArrayBuffer(0,{maxByteLength:4});
const initiallyEmpty=new DataView(empty);
empty.grow(3);
console.log(initiallyEmpty.byteLength,new Uint8Array(empty).join());
