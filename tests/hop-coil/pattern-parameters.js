"use strict";
function describe([first=7,second=first+2,...tail]=[],{count=second}={},total=first+count){
    return [first,second,tail.join("/"),count,total];
}
const names=({name="none"}={},[x=2,y=3]=[10])=>name+":"+(x+y);
console.log(JSON.stringify(describe()),JSON.stringify(describe([3,8,9,10],{count:5})));
console.log(names(),names({name:"n"},[7,8]));
function call([a,...rest],{k,...more}) {return [a,rest.length,k,more.b];}
console.log(JSON.stringify(call("abcdef",{k:3,b:6})));
function defaults([fn=function(){},g=function*(){},a=()=>0,c=class {},named=class Other {}]) {
    return [fn.name,g.name,a.name,c.name,named.name,new fn() instanceof fn].join(",");
}
console.log(defaults([]));
function sum([[a]=[3],...xs],{c:{f}={f:5}}) {return a+xs.length+f;}
console.log(sum([],{}),sum([[7],1,2],{c:{f:-3}}));
