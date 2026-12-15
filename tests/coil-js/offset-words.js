const source = new Uint8Array([0, 3, 7, 9, 11, 8, 24]);
const table = new Int32Array(new ArrayBuffer(80), 12, 16);
const wide = new Uint32Array(table.buffer, table.byteOffset, table.length);
for (let i = 0; i < table.length; ++i) table[i] = Math.imul(i - 9, 0x4fffffff);
function mix(buffer, values, initial, shift, mask) {
  let v = initial;
  let carried = 0;
  for (let i = 0; i < buffer.length; i++) {
    carried += v;
    v = values[(buffer[i] ^ v) & 15] ^ (v >>> 33) | (v >>> shift) & mask;
  }
  return [v, carried].join();
}
function shift(v, limit) {
  for (let i = 0; i < limit; i++) {
    v = table[v & 15] ^ v >>> 8;
  }
  return v;
}
for (const v of [-2147483648, -1, 1, 2147483647, 4294967295, 2 ** 45 + 1, -0, NaN]) {
  console.log(mix(source, table, v, 24, 1234), mix(source, wide, v, 31, -11111));
  console.log(1 / shift(v, 0), shift(v, 1), shift(v, 32));
}
