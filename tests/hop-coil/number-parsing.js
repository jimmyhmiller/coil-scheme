"use strict";
const inputs=["", " ", "\t-0", "\u00a0", "\uFEFF-41\u3000","1\u00a02","\u180e",
  "0x12", "-0x2", "+0x3", "0x", "0X1.2p+3", "0b1100", "0o17", "0B02",
  "0xffffffffffffffffff", "0x20000000000001", "0x20000000000003", "0x40000000000005",
  "Infinity", "-Infinity", "Inf", "INFINITY","Infinity1","NaN", "42e", "1e-7",
  "2.e+5", "1.3.5", "2e+4abc", ".", "-.5", "1\u0000", "100000000000000000000000",
  "1.05E+309","1e-390","0x"+"f".repeat(258), "0b"+"0".repeat(200)+"1"];
function show(s) {
    console.log(+s, Number(s), Number.parseInt(s), Number.parseFloat(s),
        Number.parseInt(s,16), Number.parseInt(s,2));
}
for(const s of inputs) show(s);
let seen="";
const x={toString:function(){seen+="x";return "00ff";}};
const r={valueOf:function(){seen+="r";return 16;}};
console.log(Number.parseInt(x,r),seen);
