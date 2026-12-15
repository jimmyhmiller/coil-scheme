"use strict";
function hex(s) {
    let units=[];
    for(let i=0;i<s.length;i++) units.push(s.charCodeAt(i).toString(16));
    return units.join("-");
}
for (const value of ["", "hello", "𝄞", "\ud800a", "\udc00", "\ud800\ud800\udfff", "𝄞\udfff\ud800", "\ud800\udc00\udc00"]) {
    console.log(value.isWellFormed(), hex(value.toWellFormed()), hex(value.normalize()));
}
for (const s of ["e\u0301", "Å", "\u212b\uFB01", "각", "𝅗𝅥", "q\u0307\u0323"]) {
    console.log(hex(s.normalize()), ...["NFD","NFC","NFKD","NFKC"].map(form=>hex(s.normalize(form))));
    console.log(s.localeCompare(s.normalize("NFD")));
}
console.log("ÄßΣ".toLocaleLowerCase(), "héllöß".toLocaleUpperCase());
console.log(Math.sign("abc".localeCompare("xyz")), Math.sign("z".localeCompare("a")));
let log=[];
const receiver={toString(){log.push("receiver");return "a\u0301";}};
const form={toString(){log.push("form");return "NFC";}};
console.log(String.prototype.normalize.call(receiver,form),log.join(","));
for (const method of ["normalize","isWellFormed","toWellFormed","localeCompare","toLocaleLowerCase","toLocaleUpperCase"]) {
    const fn=String.prototype[method];
    console.log(fn.name,fn.length);
    for(const x of [null,undefined,Symbol()]) try {fn.call(x);} catch(e){console.log(e.name);}
}
for(const x of ["nfc",null,Symbol()]) try {"ascii".normalize(x);} catch(e){console.log(e.name);}
for(const input of ["Σ","A.Σ","A.Σ.B","A Σ","\u01C5́Σ","IΣ’","A\u0301Σ\u0300a","İΣ"]) {
    console.log(hex(input.toLowerCase()), hex(input.toLocaleLowerCase()));
}
