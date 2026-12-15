"use strict";
const data=new SharedArrayBuffer(32);
const words=new Int32Array(data,4,2);
const bytes=new Uint8Array(data);
console.log(words.buffer===data,data.byteLength,words.length,Atomics.isLockFree(4));
console.log(Atomics.add(words,0,9),Atomics.compareExchange(words,0,9,-2),bytes[4]);
console.log(Atomics.compareExchange(words,0,9,12),Atomics.load(words,0));
console.log(Atomics.store(bytes,8,257),Atomics.xor(bytes,8,9),words[1]);
console.log(Atomics.wait(words,1,7),Atomics.wait(words,1,8,1),Atomics.notify(words,1));
const copy=new Int32Array(data.slice(4,12));
Atomics.or(words,0,1);
console.log(copy.join(","),words.join(","));
const wide=new BigInt64Array(data,16);
console.log(String(Atomics.store(wide,0,BigInt(-1))),String(Atomics.add(wide,0,BigInt(2))),String(wide[0]));
try { Atomics.load(words,-1); } catch(e) { console.log(e.name); }
try { Atomics.wait(new Int32Array(2),1,8,0); } catch(e) { console.log(e.name); }
try { Atomics.store(new Float64Array(1),0,1); } catch(e) { console.log(e.name); }
