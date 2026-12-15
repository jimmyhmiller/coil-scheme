"use strict";
const events=[];
function probe(input,index) {
    let c;
    c=input[index];
    if(c==="a"||c==="b") c=input[++index];
    if(c==="\0") return 1;
    if(c==="\ud83d") return 2;
    if(c==="\ude00") return 3;
    if(c==="λ") return 4;
    return c==="-"?5:6;
}
function literal(input,k) {
    const c=input[k];
    return c===" "||c==="\n";
}
function escapes(input) {
    let c=input[0];
    return c==="x"?c:input[1]+c;
}
function assigned(input) {
    let c;
    const result=(c=input[0]);
    return [result,c==="x"];
}
function captured(input) {
    let c=input[0];
    const read=()=>c;
    if(c==="a") c=input[1];
    return read();
}
for(const s of ["", "a-", "bb", "aλ", "x", "\0", "😀", " \n", "λ", ["a", "-"], [45], ["aa"], [new String("-")]]) {
    for(const i of [0,1,-1,2]) events.push(probe(s,i),literal(s,i));
}
const child=Object.create({1:"-"});
Object.defineProperty(child,"0",{get(){ events.push("get");return "a"; }});
events.push(probe(child,0));
events.push(literal({"1":" "},{toString(){events.push("key");return "1";}}));
events.push(escapes("xy"),escapes("ab"),assigned("ab"),captured("ab"));
Object.defineProperty(String.prototype,"2",{configurable:true,get(){events.push("inherited");return "-";}});
events.push(probe("ab",1));
delete String.prototype[2];
console.log(JSON.stringify(events));
