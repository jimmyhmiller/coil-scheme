"use strict";
function calc(a,b) {
  return [a+b,a-b,a*b,a/b,a%b,-a,a===b,a<b,a>b,a<=b,a>=b, a**b];
}
var n=123456789123456789123456789n, b=3n;
console.log(typeof n,n.toString(),calc(n,b).join(" "));
console.log(!0n,!1n,Boolean(BigInt("0")),BigInt(45)===45n);
function show(n,m) {
    return [n&m,n|m,n^m,n>>m,n<<m,~n].join(" ");
}
console.log(show(255n,3n));
console.log(show(-65535n,37n));
console.log(show(255,3));
console.log(BigInt.asIntN(5,48n).toString(),BigInt.asUintN(8,-3n).toString());
console.log(BigInt("0b10111").toString(2),BigInt("0xffff").toString(16),BigInt("0o12").toString(36));
function compare(a,b){return [a===b,a==b,a>b,a<b,a>=b,a<=b].join(" ");}
console.log(compare(BigInt("9007199254740993"),9007199254740992));
console.log(compare(2n,"2"),compare(-1.5,-1n),compare(n,BigInt(n.toString())));
function failure(f) {try{f();}catch(e){console.log(e.name);}}
failure(function(){return BigInt("1.5");});
failure(function(){return BigInt(1.5);});
failure(function(){return BigInt("0x");});
failure(function(){return n+3;});
failure(function(){return n/0n;});

console.log(BigInt.prototype.toString.length, (255n).toString(16));
