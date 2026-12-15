function terms(x) {
  return [x === "", x === "a", "ab" === x, x === "abc", "abcd" === x,
          x !== "abcde", x === "abcdef", x === "abcdefg", x === "abcdefgh",
          "abcdefghi" === x, x === "abcdefghij", x === "abcdefghijk",
          x === "abcdefghijkl", x !== "abcdefghijklm", "x\0y" === x,
          x === "λ😀", x === "\ud800", x === "λ😁"].map(Number).join("");
}
for (let i=0;i<=13;i++) {
  const s = "abcdefghijklmn".slice(0,i);
  console.log(terms(s), terms(s + "!"), terms(s.slice(0,-1) + "Z"));
}
for (const s of [undefined, null, false, [], 1, 0n, NaN, "λ😀","λ😁",
                 "mλ😀z".slice(1,-1),"x\0y","\ud800","λ\ud83d",new String("abc"),
                 {toString(){throw 3}},Symbol()]) {
  console.log(terms(s));
}

