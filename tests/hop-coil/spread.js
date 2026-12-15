"use strict";
function pack(a,b,c,d) { return [a,b,c,d].join("-"); }
function Entry(a,b,c) {this.value = a+b+c;}
const a = [1,2], b = [3,4];
const receiver = { n:"field", f:function(a,b,c,d) {return this.n+pack(a,b,c,d);} };
console.log(pack(...a,...b),pack(0,...a,3),receiver.f(...a,...b));
console.log(new Entry(...a,3).value);
const before = Array.prototype.concat;
let hits = 0;
Array.prototype.concat=function() { hits++; return [9]; };
const copy = [0, ...a, ...b];
const dst = [];
dst.push(...a, ...b, 5);
console.log(pack(...a,...b),copy.join("/"),dst.join("/"),hits);
Array.prototype.concat=before;
const sparse=[1,,3];
const result=[, ...sparse, , 5];
console.log(JSON.stringify(result),0 in result,2 in result,4 in result);
console.log(pack(...a,(a[0]=8),a[0]), a.join(","));
const beforeIterator = Array.prototype[Symbol.iterator];
const log = [];
Object.defineProperty(a, Symbol.iterator, {
  get:function() {
    log.push("read");
    return function() {
      log.push("iterator");
      return beforeIterator.call([6,7]);
    };
  }
});
console.log(pack(...a,log.push("after"),9), log.join(" "));
Array.prototype[Symbol.iterator]=function() {return beforeIterator.call([3,2]);};
const replaced=pack(...[7,8],1,0);
const other=[...[1,2],4];
Array.prototype[Symbol.iterator]=beforeIterator;
console.log(replaced,other.join(" "));
let idx=0;
const iterable = {};
iterable[Symbol.iterator]=function(){
  return { next:function() { return idx===2?{done:true}:{value:++idx,done:false}; }};
};
console.log(pack(...iterable, ...["a","b"]));
function forward() { return pack(...arguments); }
function rest(...items) { return pack(...items); }
console.log(forward(1,2,3,4),rest(1,2,3,4));

function appendField(dest,source,holder) {return dest.push(...source,holder.value);}
function appendMany(dest,source,more) {return dest.push(...source,...more);}
function appendOne(dest,source) {return dest.push(...source);}
const target=[];
console.log(appendField(target,[1,2],{value:3}),target.join("-"));
const alias=[3];
console.log(appendMany(alias,alias,alias),alias.join("-"));
const holes=[];
console.log(appendOne(holes,[1,,3]),1 in holes);
const first=[5,6];
const holder={get value(){first[0]=10;return 7;}};
const output=[];
console.log(appendField(output,first,holder),output.join("-"),first[0]);
const custom={value:"before"};
const source=[2,4];
source[Symbol.iterator]=function(){ custom.value="after";return beforeIterator.call([1]); };
const changed=[];
console.log(appendField(changed,source,custom),changed.join("-"));
let was=Array.prototype.push;
Array.prototype.push=function(x,y){ this[0]=x*y;return -1; };
const override=[];
console.log(appendField(override,[4],{value:2}),override[0]);
Array.prototype.push=was;
const big=[];
console.log(appendMany(big,[1,2,3],[4,5,6]),big.join("-"));
const locked=Object.freeze([1,2]);
try {appendField(locked,[],{value:1});} catch(e) {console.log(e.name);}
