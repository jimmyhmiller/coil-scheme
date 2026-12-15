"use strict";

function translate(text,prefix,start) {
    let i=start;
    for(;i<text.length;i++) {
        const letter=text[i];
        prefix+=letter==="a"?"":letter==="b"?"BB":letter==="\u0142"?"z":
                letter==="\ud83d"?"H":letter==="\ude00"?"L":letter==="\u0000"?"zero":letter;
    }
    return [prefix,i];
}
function mask(text) {
    let output="";
    for(let i=0;i<text.length;i++) {
        const c=text[i];
        output+=c==="b"?c:c==="\u2600"?"sun":"*";
    }
    return output;
}
function copy(text) {
    let output="";
    for(let i=0;i<text.length;i++) output+=text[i];
    return output;
}
function units(text) {
    const codes=[];
    for(let i=0;i<text.length;i++) codes.push(text.charCodeAt(i));
    return codes.join();
}
for(const s of ["a","zabc\u0142\u2600\0","😀😄","X\ud83d","\ude00","","abc".repeat(250)]) {
    console.log(units(mask(s)),units(copy(s)));
    for(const start of [-1,0,1,s.length,s.length+1]) {
        const [result,end]=translate(s,"*",start);
        console.log(units(result),end);
    }
}
const calls=[];
const object={
    get length(){calls.push("length");return 2;},
    get 0(){calls.push("first");return "a";},
    get 1(){calls.push("second");return 23;}
};
console.log(translate(object,"p",0).join(),calls.join());
console.log(translate(new String("aab"),0,0).join());
const value={valueOf(){calls.push("value");return 7;}};
console.log(translate("ba",value,0).join(),calls.join());
console.log(translate("a",value,1)[0]===value);
function discarded(input,other) {
    let out="";
    for(let i=0;i<input.length;i++) {
        const c=input[i];
        other+c;
        out+=c;
    }
    return out;
}
console.log(discarded("abc",value),calls.join());
