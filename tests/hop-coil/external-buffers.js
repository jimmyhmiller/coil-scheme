// Write a few isolated pages above 32-bit offsets. The backing store
// should not require the full address range to be physically resident.
const offset = 2 ** 32 + 128;
let bytes = new ArrayBuffer(offset + 32);
let view = new Uint8Array(bytes, offset, 16);
view[3] = 71;
console.log(bytes.byteLength, view.byteOffset, view[3], view[6]);
const moved = bytes.transfer();
console.log(bytes.detached, view.length, new DataView(moved).getUint8(offset + 3));
const smaller = new ArrayBuffer(40 * 1024 * 1024, { maxByteLength: 50 * 1024 * 1024 });
let b = new Uint8Array(smaller);
b[9] = 37;
b[b.length - 1] = 55;
smaller.resize(64);
console.log(b.length, b[9]);
smaller.resize(40 * 1024 * 1024);
console.log(b.length, b[9], b[b.length - 1]);
for (let i = 0; i < 7; i++) {
  const count = 36 * 1024 * 1024 + i;
  const store = new ArrayBuffer(count);
  new Uint8Array(store)[4] = 13;
  const transferred = store.transferToFixedLength(8);
  console.log(new Uint8Array(transferred)[4], new Uint8Array(moved, offset, 16)[3]);
}
