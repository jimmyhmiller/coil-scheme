"use strict";
function check(fn) {
    try { console.log(fn()); } catch (e) { console.log(e.name); }
}
const buffer=new ArrayBuffer(16,{maxByteLength:48});
const bytes=new Uint8Array(buffer);
const fixed=new Uint16Array(buffer,4,4);
const rest=new Uint16Array(buffer,4);
const data=new DataView(buffer,1);
const slice=new DataView(buffer,8,8);
const tail=rest.subarray(1);
const cut=rest.subarray(1,3);
function show() {
    console.log(buffer.byteLength,buffer.maxByteLength,buffer.resizable,buffer.detached,
                bytes.length,rest.length,rest.byteOffset,fixed.length,fixed.byteOffset,
                tail.length,cut.length,fixed[1],fixed.buffer===buffer);
    check(()=>data.byteLength);
    check(()=>slice.byteOffset);
    check(()=>fixed.at(-1));
}
data.setUint16(0,0x1234);
data.setInt32(4,-17,true);
data.setFloat32(10,1.25);
console.log(bytes.join(),data.getUint16(0,true),data.getInt32(4,true),data.getFloat32(10));
console.log(ArrayBuffer.isView(data),Object.prototype.toString.call(data),slice.buffer===buffer);
show();
buffer.resize(7);
show();
buffer.resize(4);
show();
buffer.resize(3);
show();
buffer.resize(18);
show();
console.log(bytes.join());
check(()=>buffer.resize(49));
check(()=>data.setUint32(14,123));
data.setBigUint64(0,0x8765432112345678n,true);
console.log(data.getBigUint64(0,true).toString(16),data.getBigInt64(0,true).toString(16));
data.setFloat16(5,-1.25,true);
console.log(data.getUint16(5,true).toString(16),data.getFloat16(5,true));
const halves=new Float16Array([1.5,-0,65504,65520,1.00048828125,0.000000059604644775390625]);
console.log(halves.join(),1/halves[1]);
console.log(rest.at({valueOf(){buffer.resize(10);return -1;}}));
buffer.resize(24);
const copy=buffer.transfer();
show();
console.log(copy.byteLength,copy.maxByteLength,copy.resizable,new Uint8Array(copy).join());
const moved=copy.transferToFixedLength(10);
console.log(copy.detached,moved.resizable,moved.maxByteLength,new Uint8Array(moved).join());
check(()=>copy.slice());
check(()=>new Int8Array(buffer));
check(()=>new DataView(buffer));
check(()=>data.getFloat64(0));
check(()=>moved.resize(8));
check(()=>rest.join());
const v=new DataView(moved);
check(()=>v.setUint32(1,{valueOf(){moved.transfer();return 42;}}));
const other=new ArrayBuffer(12,{maxByteLength:24});
const view=new Uint8Array(other);
view.fill(7);
view.fill(1,0,{valueOf(){other.resize(4);return 12;}});
console.log(view.join());
check(()=>Atomics.add(view,0,{valueOf(){other.resize(0);return 10;}}));
