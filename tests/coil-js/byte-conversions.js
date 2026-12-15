// Boundaries of partial chunks and views with nonzero offsets.
for (let n = 0; n < 129; ++n) {
  const value = Uint8Array.from({ length: n }, (_, i) => i * 173 + n);
  const hex = value.toHex();
  if (Uint8Array.fromHex(hex.toUpperCase()).toHex() !== hex) throw Error("hex");
  for (const alphabet of ["base64", "base64url"]) {
    for (const omitPadding of [false, true]) {
      const text = value.toBase64({ alphabet, omitPadding });
      const other = Uint8Array.fromBase64(text, { alphabet });
      if (other.toHex() !== hex) throw Error("base64");
      if (!(n % 17)) console.log(n, text);
    }
  }
}
for (const code of ["AA=", "AA==", "Av==", " AA  A\n =", "b2s=", "zzzz?", "a", "abc", "1_1-", "AAA=\u00a0"]) {
  for (const lastChunkHandling of ["strict", "loose", "stop-before-partial"]) {
    // Compare complete conversions here. Bounded chunk consumption
    // has separate assertions in coil-js-spec/byte-boundaries.js.
    const out = new Uint8Array(6).fill(255);
    const target = out.subarray(1, 5);
    try {
      const {read, written} = target.setFromBase64(code, { lastChunkHandling });
      console.log(read, written, out.toHex());
    } catch (e) { console.log(e.name, out.toHex()); }
  }
}
const dst = new Uint8Array(3);
for (const s of ["FF", "f1F2XX", "f0a", "0042aacc"]) {
  try { console.log(dst.setFromHex(s).written, dst.toHex()); }
  catch (e) { console.log(e.name, dst.toHex()); }
}
