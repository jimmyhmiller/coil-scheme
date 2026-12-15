"use strict";
function hold(original, choose) {
    var copy = original;
    function alter() {
        original = {val: original.val + 20};
        return 'val';
    }
    var before = original[alter()];
    if (choose) copy.val++;
    return [before, original.val, copy.val];
}
function select(v) {
    var current = v;
    var get = function () { return current; };
    var saved = current;
    current = {val: 7};
    function nested(current) {
        var saved = current;
        return [saved, get().val];
    }
    return [nested(9), saved.val, get().val];
}
function flags(x) {
    function test(x) {
        if (x===0) return true;
        if (x===1) return false;
        if (x===2) return 0;
        if (x===3) return "";
        if (x===4) return null;
        if (x===5) return void 0;
        return "pass";
    }
    return test(x) ? "ok" : "no";
}
console.log(JSON.stringify(hold({val:4},false)),JSON.stringify(hold({val:6},true)));
console.log(JSON.stringify(select({val:2})));
for(var i = 0; i <= 6; i++) console.log(flags(i));
function compare(a,b) {return [a===a,a===b,b===b];}
console.log(JSON.stringify(compare(0/0,0/0)));
console.log(JSON.stringify(compare("abcde","abcdx")));
console.log(JSON.stringify(compare("abcdef","abcdxf")));
console.log(JSON.stringify(compare(0,-0)));

// The function is hoisted, then the var initializer writes the same binding.
function replace() {return 31;}
console.log(replace());
var replace = {answer: 42};
console.log(replace.answer, typeof replace);
function local() {
    function assign(x) { return x + 7; }
    var first = assign(1);
    var assign = {n: first};
    return assign.n;
}
console.log(local());
