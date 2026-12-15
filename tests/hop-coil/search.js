"use strict";
function search(o,k) {return [o.indexOf(k),o.includes(k)];}
for(const input of ["", "test.", "ab2cc", "z\ud83d\ude00", ["A","b","c"], [9,null,".",true,1,"test","a","a"]]) {
  for(const key of [".", "a","b", "", "test", "\ude00", 1]) console.log(JSON.stringify(search(input,key)));
}
let hits=0;
const a=["xxx",, "abc"];
Object.defineProperty(Array.prototype,"1",{get:function(){++hits;return "def";},configurable:true});
const r=search(a,"def");
delete Array.prototype[1];
console.log(JSON.stringify(r),hits);
const old=String.prototype.indexOf;
String.prototype.indexOf=function(key){return key.length+10;};
const changed=search("hi","h");
String.prototype.indexOf=old;
console.log(JSON.stringify(changed));
console.log(JSON.stringify(search({indexOf:function(){return 11;},includes:function(){return 0;}},"a")));
console.log([1,2,3,12,-567,null,undefined,0,9007199254740991,"ok"].join(" | "));
console.log(["a",2.1,"b"].join(""),[0].join(""),[null].join("no"));
console.log("abca".replace("b","ddd"),"abc".replace("",""),"aaa".replace("aa","z"));
for (const n of [0,1,6,12,99,1024,1025]) {
   const x=new Array(n);
   console.log(x.length,0 in x,n-1 in x,x.push(11),x[n]);
}
