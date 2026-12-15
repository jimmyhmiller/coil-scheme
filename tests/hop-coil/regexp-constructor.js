"use strict";
function make(source) { return new RegExp(source); }
function test(s) {
  const first=make(s), second=make(s);
  first.lastIndex=7;
  first.exec=function(){return ["changed"];};
  first.custom=42;
  const third=make(s);
  console.log(first!==second,second!==third,third.lastIndex,third.custom,
    JSON.stringify(third.exec("example 23")),third.source);
}
test("a");
test("x"+"ample");
test("([a-z]+) (\\d+)");
test("");
test("[0-9]+");
test("abc");
test("abcd");
test("a"+String.fromCharCode(98)+"cd");
let calls=0;
const source={toString(){calls++;return "[a-z]+";}};
test(source); console.log(calls);
test(/ex/);
test(undefined);
try { make("("); } catch(e) { console.log(e.name); }
test("example");
function fill(k) { for(let i=0;i<k;++i) new RegExp("x"+i); }
fill(600);
test("example");
