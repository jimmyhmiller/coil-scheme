// Include doubles with residual low bits above the signed conversion range.
const values = new Float64Array([0, -0, -Infinity, Infinity, NaN, 1 / 3, -1.9,
  -8.5, 253.5, 254.5, 255.6, 127.5, 2147483647.25, 2147483648.75, 4294967293,
  9007199254740991, 2 ** 63 + 2048, -(2 ** 63 + 32768), 2 ** 80 + 2 ** 28, 1e98]);
const scratch = new ArrayBuffer(512);
const words = new Int32Array(scratch, 20, values.length);
const bytes = new Uint8ClampedArray(values.length);
const floats = new Float32Array(values.length);
const signed = new Int16Array(scratch, 160, values.length);
const codes = new Uint16Array(scratch, 224, values.length);
const octets = new Int8Array(scratch, 320, values.length);
for (let i = 0; i < values.length; i++) {
  words[i] = values[i] | 0;
  bytes[i] = values[i];
  floats[i] = values[i];
  signed[i] = words[i] >> 3;
  codes[i] = signed[i] + 32769;
  octets[i] = codes[i] ^ 88;
}
console.log(words.join(), bytes.join(), floats.join(), signed.join(), codes.join(), octets.join());
let seed = 123456789;
const next = new Uint32Array(513);
for (let i = 0; i < next.length; i++) {
  seed = (seed * 1103515245 + 12345) | 0;
  next[i] = seed >>> 2 ^ seed << 4;
}
console.log(next.join());
