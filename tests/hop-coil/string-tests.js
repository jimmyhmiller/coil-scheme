"use strict";
let reads=0;
function token(x) { reads++; return x; }
function decode(x) {
    switch(token(x)) {
    case "": return 1;
    case "\0": return 2;
    case "a": return 3;
    case "a\0": return 4;
    case "a\0b": return 5;
    case "ba": return 6;
    case "ab": return 7;
    case "漢é": return 8;
    case "😀": return 9;
    case "x😀": return 10;
    case '\\"': return 11;
    case "xy":
    case "xyz": return 12;
    default:return -1;
    }
}
function eq(x) {
    return [token(x)==="",token(x)==="a",token(x)==="a\0",token(x)==="abc",
        "漢字😀"===token(x),token(x)!=="<>\"",token(x)==="😀",token(x)==="a\0b\0"];
}
for(const x of ["","\0","a","a\0","a\0b","ab","ba","a\0b\0","abc","漢é","😀","x😀","漢字😀",'\\"','<>"',"xy","xyz","abcde",undefined,null,0,1,false,true,{},[],new String("a"),{toString(){throw 8;}}])
    console.log(decode(x),JSON.stringify(eq(x)),reads);
function longSwitch(xs) {
    let out="";
    for(let i=0;i<xs.length;i++) {
        switch(token(xs[i])) {
        case "repeat": out+="a"; continue;
        case "repent": out+="b"; continue;
        case "rep": out+="c"; continue;
        case "rep\x00": out+="d"; continue;
        case "repentance": out+="e"; continue;
        case "rep123456789012": out+="f"; continue;
        case "😀😀😀": out+="g"; continue;
        case "repeat!": throw 18;
        default:out+="_";continue;
        }
    }
    return out;
}
console.log(longSwitch(["repeat","repent","rep","rep\x00","repentance","rep123456789012","😀😀😀",
    "rep123456789013","rep1234567890123","rep\x00\x00","😀😀😄","rép",false,1,"repent"]),reads);
function fallThrough(xs) {
    const result=[];
    for(let i=0;i<xs.length;i++) {
        switch(xs[i]) {
        case "step":result.push(i);
        case "next":result.push("next");continue;
        case "done":return result;
        default:result.push("none");
        }
        result.push("end");
    }
    return result;
}
console.log(JSON.stringify(fallThrough(["other","step","next","done","step"])));
try {longSwitch(["rep","repeat!","rep"]);} catch(e) {console.log(e,reads);}
// Include different objects with the same key bytes and collisions in
// both overlapping comparison spans, at every possible displacement.
function check(left,right,obj) {
    return [left===right,left==right,right in obj,obj[right],Object.prototype.hasOwnProperty.call(obj,right)];
}
const chars="a\x00b😀λc漢😄z";
for(let n=0;n<=chars.length;n++) {
    const a=chars.slice(0,n), obj={};
    obj[a]=n;
    for(let i=0;i<=n;i++) {
        const b=i===n?["",a].join(""):a.slice(0,i)+"x"+a.slice(i+1);
        console.log(JSON.stringify(check(a,b,obj)));
    }
}
// A shared case body can remain a lexical exit. Evaluating later labels
// is forbidden after the first hit, and a selected arm can fall through.
function shared(label, visit) {
    const seen = [];
    function next(x) { seen.push(x); return x; }
    try {
        switch (label) {
            case next("egg"):
            case next("eggbox"):
            case next("eggplant"):
                visit(seen);
                return seen.join("-");
            case next("cup"):
            case next("saucer"):
                seen.push("used");
            default:
                seen.push("end");
        }
    } finally {
        seen.push("finally");
    }
    return seen.join("-");
}
for (const s of ["egg","eggbox","eggplant","cup","saucer","mug"]) {
    console.log(shared(s, xs => xs.push("visited")));
}
