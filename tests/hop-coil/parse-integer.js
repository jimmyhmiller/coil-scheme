'use strict';
const log = [];
function parse(s,radix) {
    const x = parseInt(s,radix);
    log.push([String(s),String(radix),String(x),Object.is(x,-0)]);
}
for(const s of ["", "9", "000", "123456789012345","999999999999999", "1234567890123456",
                "069", "-0", "0x1f", "0b10", " +40 ", "2.75", "12e4", "⒌", "12z", "\t09"]) {
    parse(s,undefined);
    parse(s,0);
    parse(s,10);
    parse(s,16);
    parse(s,2);
}
const x = parseInt({toString(){log.push("str");return "233";}},
                   {valueOf(){log.push("number");return 8;}});
console.log(x,JSON.stringify(log));

console.log(Object.is(-0,0),Object.is(NaN,NaN),Object.is({},{}),Object.is());
