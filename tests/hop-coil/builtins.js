"use strict";
var originalKeys=Object.keys;
function readKeys(obj) {
    var ks=Object.keys(obj);
    return [ks.length,ks[0],Object.keys(obj).length];
}
var obj={a:10,b:20};
console.log(JSON.stringify(readKeys(obj)));
Object.keys=function(x){return ["other"];};
console.log(JSON.stringify(readKeys(obj)));
Object.defineProperty(Object,"keys",{configurable:true, get:function(){
    console.log("reading");
    return function(x){console.log("called",x.b,this===Object);return ["last","next","more"];};
}});
function input(){console.log("argument");return obj;}
console.log(Object.keys(input())[1]);
console.log(JSON.stringify(readKeys(obj)));
Object.defineProperty(Object,"keys",{value:originalKeys,configurable:true,writable:true});
console.log(JSON.stringify(readKeys(obj)));
var originalStringify=JSON.stringify;
function encode(x){return JSON.stringify(x);}
console.log(encode("before"));
JSON.stringify=function(){return arguments.length;};
console.log(encode("after"),JSON.stringify(obj,null),JSON.stringify(obj,null,2));
JSON.stringify=originalStringify;
console.log(encode("after"));
