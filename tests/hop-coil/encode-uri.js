"use strict";
const plain="abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.!~*'()";
const reserved=";/?:@&=+$,#";
let calls=0;
for(const x of ["", plain, reserved, "% %21", '"<>[]{}', "aé亜😀", "\ud800", "abc\udc00", {toString(){calls++;return reserved;}}]) {
    for(const encode of [encodeURI,encodeURIComponent]) {
        try { console.log(encode(x)); } catch(e) { console.log(e.name); }
    }
}
console.log(calls);
