"use strict";
function windowOf(value,a,b) {return value.slice(a,b);}
function trim(value) {return value.trim();}
function sub(value,a,b) {return [value.substring(a,b),value.substr(a,b)];}
function replace(value,a,b) {return value.replace(a,b);}
function extract(pattern,s) {return pattern.exec(s);}
function change() {String.prototype.slice=()=> "changed";return 1;}
const ordinary=String.prototype.slice;
const s="a\ud83d\ude00z";
console.log(s.slice(change()),windowOf(s,0,1));
String.prototype.slice=ordinary;
for (const i of [-9,-1,0,2,5,12]) {
    for (const j of [-7,0,3,undefined,15]) {
        console.log(JSON.stringify([windowOf(s,i,j),sub(s,i,j),windowOf([1,2,3],i,j)]));
    }
}
const custom={slice:function(a,b){return this.n+a+b;},n:100};
console.log(windowOf(custom,1,2),windowOf("abc",0,2),windowOf(custom,3,4));
let hits=0;
Object.defineProperty(custom,"slice",{get:function(){
    hits++; return function(){return "getter";};
}});
console.log(windowOf(custom,0,1),windowOf(custom,0,1),hits);
const index={valueOf:function(){ hits++;return 2; }};
console.log(windowOf("abc",index),hits,JSON.stringify(sub("abc",index,0)),hits);
console.log(trim("\ufeff \rhello\u00a0"),trim(""),trim("   "),trim("\u3000xy "));
console.log(replace("aba","a",""),replace("aba","a","[$&]"),replace("a","a",""));
console.log(replace("aba","",1),replace("abc","b",function(x){ return x+x; }));
const rx=/(.)(.)/g;
for(let i=0;i<3;i++) {
    let parts=extract(rx,"abcde");
    console.log(JSON.stringify(parts),rx.lastIndex);
}
let indexReads=0;
rx.lastIndex={valueOf:function(){indexReads++;return 1;}};
console.log(extract(rx,"xyz")[0],indexReads,rx.lastIndex);
Object.freeze(rx);
try {extract(rx,"abc");} catch(e) {console.log(e.name);}
