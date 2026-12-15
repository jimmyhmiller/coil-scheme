"use strict";
const trace=[];
class Reader {
  constructor(tests) { this.tests=tests; }
  one(s) {
    const m=this.tests.first.exec(s);
    if(m) return "first:"+m[0];
  }
  two(s) {
    const m=this.tests.second.exec(s);
    if(m && m[0].length>0) return "second:"+m[0];
  }
  three(s) {
    const m=this.tests.third.exec(s);
    if(m) return "third:"+m[0];
  }
}
function pick(o,s) {
  let result;
  if(result=o.one(s)) return result;
  if(result=o.two(s)) return result;
  if(result=o.three(s)) return result;
  return result===undefined ? "none" : "unexpected";
}
const patterns={first:/^a/,second:/^b/,third:/^c/};
const reader=new Reader(patterns);
function run(s) { trace.push(pick(reader,s)); }
function warm() { run("z"); run("z"); run("cat"); run("boat"); run("apple"); }
warm();
run(""); run("λ"); run(12);
const proto=Reader.prototype, second=proto.two;
proto.two=function(s){return "new:"+s;}; run("z"); proto.two=second; warm();
reader.three=function(s){return "own:"+s;}; run("z"); delete reader.three; warm();
// Reuse a named write site and a shared expression after the
// method group has been observed with a plain numeric lastIndex.
function setIndex(re,v) {re.lastIndex=v;}
const shared=patterns.third;
const secondReader=new Reader({first:/^a/,second:/^b/,third:shared});
for(let i=0;i<3;i++) {
    setIndex(shared,0);
    run("z"); trace.push(pick(secondReader,"z"));
    setIndex(shared,{valueOf(){trace.push("object index");return 0;}});
    run("z"); trace.push(pick(secondReader,"z"));
}
Object.defineProperty(shared,"lastIndex",{value:0});
warm();
const original=patterns.first;
function replace(obj,k,v) { obj[k]=v; }
replace(patterns,"first",/^z/); run("z"); replace(patterns,"first",original); warm();
Object.defineProperty(patterns,"first",{configurable:true,get(){trace.push("getter");return /^z/;}});
run("z"); run("y");
Object.defineProperty(patterns,"first",{configurable:true,value:original,writable:true}); warm();
original.lastIndex={valueOf(){trace.push("index");return 0;}}; run("z"); original.lastIndex=0; warm();
replace(original,"exec",function(){trace.push("own exec");return ["own"];}); run("z"); delete original.exec; warm();
const exec=RegExp.prototype.exec;
replace(RegExp.prototype,"exec",function(){trace.push("changed");return ["ok"];}); run("z");
replace(RegExp.prototype,"exec",exec); warm();
const re=Object.create(RegExp.prototype);
replace(re,"exec",function(){trace.push("prototype");return ["new"];});
Object.setPrototypeOf(original,re); run("z"); Object.setPrototypeOf(original,RegExp.prototype); warm();
reader.tests={first:/^z/,second:/^b/,third:/^c/}; run("z"); reader.tests=patterns; warm();
patterns.second=/^z/g; run("z"); run("z"); run("z"); trace.push(patterns.second.lastIndex);
patterns.second=/^b/; warm();
proto.one=function() { patterns.third=/^z/; }; run("z");
console.log(JSON.stringify(trace));
