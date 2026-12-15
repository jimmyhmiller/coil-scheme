"use strict";
// A recursive invocation reuses the same static layout descriptor with
// a different field order. Changes during an argument or RHS must also
// be observed by the immediately following access.
function sum(x, callback) {
  const start = x.a + x.b + x.c;
  const inner = callback ? callback(x) : 0;
  return start + inner + x.c + x.a + x.b;
}
function update(x, callback) {
  const start = x.a + x.b + x.c;
  x.a = x.c + callback(x);
  return start + x.c + x.a + x.b;
}
const short={a:1,b:2,c:3};
const reverse={c:40,b:50,a:60};
console.log(sum(short, function () {return sum(reverse,null);}));
console.log(sum(reverse, function (x) {
  delete x.a;
  x.a=5;
  return x.a;
}));
let counts=0;
const o={a:10,b:20,c:30};
console.log(update(o,function(x) {
  Object.defineProperty(x,"a",{
    configurable:true,
    set:function(n){counts+=n;},
    get:function(){return counts;}
  });
  return 3;
}),counts);
console.log(sum(o, function(x){
  Object.defineProperty(x,"c",{get:function(){return ++counts;}});
  return sum(short,null);
}),counts);
const frozen = {a:4,b:5,c:6};
try { update(frozen,function(x){Object.freeze(x);return 1;}); }
catch(e) { console.log(e.name, frozen.a); }
const grow = {a:8,b:9,c:10};
console.log(update(grow,function(x) {
  for(let i=0;i<32;++i) x["k"+i]=i;
  for(let i=0;i<32;++i) delete x["k"+i];
  return x.b;
}));
console.log(sum(Object.create(short),null));
console.log(sum("abc",null));
try {sum(null,null);} catch(e) {console.log(e.name);}
