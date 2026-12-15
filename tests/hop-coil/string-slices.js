"use strict";
function from(source,skip) {
    return source.slice(skip,-skip);
}
function use(s,flat) {
    console.log(typeof s,typeof s==="string",s==flat,s===flat,s!==flat,s.length,s[0],s.at(-1));
    console.log(s.charCodeAt(5),s.codePointAt(8),s.indexOf("b"),s.substring(4,1),s.substr(-3));
    console.log(JSON.stringify(s)===JSON.stringify(flat),JSON.parse(JSON.stringify(s))===s);
    console.log([s].includes(flat),[flat].indexOf(s),[s,s].join("|")===flat+"|"+flat);
    console.log(new Map([[s,3]]).get(flat),new Set([s,flat]).size,s.trim()===flat.trim());
    const dict={};
    dict[s]=7;
    console.log(dict[s],dict[flat],Object.hasOwn(dict,flat),Object.keys(dict)[0]===flat);
    const m=/^(..)(.*)$/s.exec(s);
    console.log(m[1],m[2].length,m.input===flat,m.index,Array.from(s).length);
    let count=0;
    for(const c of s) count+=c.length;
    for(const c of s) { count+=c.length; break; }
    console.log(count,(s+"!").length,s<flat+"!");
}
const unit="ab💡c\n";
const flat=unit.repeat(130);
const surround=":k"+flat+"..";
use(from(surround,2),flat);
const ascii="a".repeat(128);
use(from("*"+ascii+"*",1),ascii);
let rest=surround;
for(let i=0;i<115;i++) rest=rest.slice(1,-1);
use(rest,Array.from({length:rest.length},(_,i)=>surround[115+i]).join(""));
const original=String.prototype.slice;
String.prototype.slice=function() {return this===rest?"own":"other";};
const changed=rest.slice(2);
String.prototype.slice=original;
console.log(changed);
const pattern=from("!"+ascii+"!",1);
function has(source) {return new RegExp(source).test(ascii);}
console.log(has(pattern),has(ascii),has(pattern));
for(const n of [0,1,3,15,63,64,65,100,350]) {
    const value=rest.slice(-n);
    console.log(n,value.length,value.charCodeAt(0),value.charCodeAt(value.length-1));
}
