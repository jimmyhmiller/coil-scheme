// FromBase64 stops reading at a full destination. Node 26.5.0 can
// report a syntax error in the unread suffix. Test incrementally
// decoded bytes and the input cursor against the specification.
function check(ok) { if (!ok) throw Error("incorrect chunk boundary"); }
for (const mode of ["strict", "loose", "stop-before-partial"]) {
  const options = { lastChunkHandling: mode };
  for (const n of [0, 1, 2, 3, 4]) {
    for (const code of ["AA=", "AA==", "Av==", " AA  A\n =", "b2s=", "zzzz?", "a", "abc", "1_1-", "AAA=\u00a0"]) {
      const out = new Uint8Array(6).fill(255);
      const target = out.subarray(1, n + 1);
      let got, error;
      try { got = target.setFromBase64(code, options); }
      catch (e) { error = e; }
      let expected = "error", bytes = "";
      if (n === 0) expected = 0;
      else if (code === "zzzz?") {
        if (n < 3) expected = 0;
        else {
          bytes = "cf3cf3";
          if (n === 3) expected = 4;
        }
      } else if (code === "a" || code === "AA=") {
        if (mode === "stop-before-partial") expected = 0;
      } else if (code === "AA==" || (code === "Av==" && mode !== "strict")) {
        expected = 4;
        bytes = code === "AA==" ? "00" : "02";
      } else if (code !== "Av==" && code !== "1_1-") {
        if (n === 1) expected = 0;
        else if (code === "b2s=") { expected = 4; bytes = "6f6b"; }
        else if (code === " AA  A\n =") { expected = code.length; bytes = "0000"; }
        else if (code === "abc" && mode === "loose") { expected = 3; bytes = "69b7"; }
        else if (code === "abc" && mode === "stop-before-partial") expected = 0;
      }
      if (expected === "error") check(error instanceof SyntaxError);
      else check(!error && got.read === expected && got.written === bytes.length / 2);
      check(out.toHex() === ("ff" + bytes).padEnd(12, "f"));
    }
  }
}
console.log("pass");
