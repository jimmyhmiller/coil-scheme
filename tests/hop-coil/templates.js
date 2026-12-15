"use strict";
var n=45;
console.log(JSON.stringify(`x\\y\n\t\u03B1\x22`));
console.log(JSON.stringify(`\n${n}\\s.+${n+1}\t`));
console.log(`hi\`\${n}!${n}$`);
console.log(`$${n}$$${n}$$`);
console.log(`line 1\
line 2`);
console.log(new RegExp(`^\\d{2}${n}$`).test("0045"));
const events=[];
function part(name,fail) {
    events.push("eval "+name);
    return {toString(){events.push("convert "+name);if(fail)throw name;return name;}};
}
function show(a,b,c) {return `${a}.${b}.${c}`;}
function chain(a,b,c,d,e,f) {return `${a}${b}${c}${d}${e}${f}`;}
for(const value of ["","x","ab","123","abcd","\u0000","\ud83d\ude00","\u03bb",123.75,-4,true,undefined,null]) {
    console.log(JSON.stringify([show(value,"",value),chain("",value,".",value,"",value)]));
}
console.log(JSON.stringify(chain("","","","","","")));
console.log(`${part("one")}-${part("two")}-${part("three")}`);
try {console.log(`${part("A")}-${part("B",true)}-${part("C")}`);} catch(e) {events.push(e);}
console.log(JSON.stringify(events));
const changed={toString(){return "string";},valueOf(){return 4;}};
console.log(1+changed+"!"+changed,show(changed,4,changed));

function tag(strings,...args){
    const desc=Object.getOwnPropertyDescriptor(strings,"raw");
    console.log(Object.isFrozen(strings),Object.isFrozen(strings.raw),desc.enumerable,desc.configurable,desc.writable,
                JSON.stringify(strings),JSON.stringify(strings.raw),args.join());
    return strings;
}
function tagged(n){return tag`q\n${n}\x4e${n+1}\8`;}
console.log(tagged(1)===tagged(2));
const id=x=>x;
console.log(id`hello`===id`hello`);
const nested=()=>()=>id`reused`;
console.log(nested()()===nested()());
const make=()=>new Function("id","return id`dynamic`;");
const a1=make(),a2=make();
console.log(a1(id)===a1(id),a1(id)===a2(id));
const obj={f(s,n){return this===obj?s[0]+n:"bad";}};
console.log(obj.f`v${101}`.toUpperCase(),String.raw`a\n${"u"}v`);
console.log(String.raw({raw:{length:3,get 0(){return "a";},1:"b",2:"c"}}, {toString(){return "-";}}));
console.log(`${{x:9}.x} ${(1,2)}`);
