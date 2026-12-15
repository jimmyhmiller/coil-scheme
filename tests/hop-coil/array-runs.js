"use strict";
function collect(xs, dest) {
    var i = 0;
    for (; i < xs.length; i++) {
        if (xs[i]) dest.push(xs[i]);
    }
    return [i, dest];
}
function append(xs, dest, select) {
    var i = -1, n = xs.length;
    while (++i < n) {
        var v = xs[i];
        dest.push(select(v));
    }
    return i;
}
function by(key) { return function(x) { return x[key]; }; }
function values(xs, dest) {
    console.log(JSON.stringify(collect(xs, dest)));
}
values([1,0,2,false,3,4,5,6,7,8,9,10,11], []);
values([0,1,,3,4], []);
var reads = 0, input = [2,3,5,7,11];
Object.defineProperty(input, 2, {get() { reads++; input.length = 4; return 90 + reads; }});
values(input, []);
console.log(reads);
var out = [];
out.push = function(x) { this[this.length] = 2*x; };
values([1,2,3], out);
var a = [{a:1,b:101},{a:2,b:102},{a:3,b:103},{a:4,b:104}];
var b = [];
console.log(append(a,b,by("a")), append(a,b,by("b")), JSON.stringify(b));
Object.defineProperty(a[2],"a",{get(){ reads++; return -1; }});
console.log(append(a,b,by("a")),reads,JSON.stringify(b));
var c = [1,2,3,4];
console.log(append(c,c,function(x){return x;}),JSON.stringify(c));
var calls = 0;
try { append(a,b,function(x){ if (++calls===3) throw "done"; return x.b; }); }
catch(e) { console.log(e,calls,JSON.stringify(b)); }
