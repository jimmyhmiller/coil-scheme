"use strict";
function read(obj, index) {
    var keys = Object.keys(obj);
    var n = keys.length;
    delete obj.first;
    obj.extra = 3;
    return [n, keys[index], keys[0], keys.length];
}
function expose(obj) {return Object.keys(obj);}
function change(obj) {
    var keys = Object.keys(obj);
    keys[0] = "mutated";
    return keys;
}
function snapshot(obj) {
    var keys = Object.keys(obj);
    return function() {return keys;};
}
function input() {return {first:1,second:2};}
console.log(JSON.stringify(read(input(),1)));
console.log(JSON.stringify(read(input(),9)));
console.log(JSON.stringify(read(input(),"0")));
console.log(JSON.stringify(read([4,5,6],2)));
console.log(JSON.stringify(read({"5":6,"3":7,"a":8},0)));
console.log(JSON.stringify(change(input())),JSON.stringify(expose(input())));
var a=snapshot(input());
console.log(a()===a(),a()===expose(input()));
Object.defineProperty(Array.prototype, "peek", {configurable:true, get:function() {
    this[0]="replaced";
    this.push("extra");
    return this[1];
}});
console.log(JSON.stringify(read(input(),"peek")));
console.log(JSON.stringify(read(input(),0)));
delete Array.prototype.peek;

function compareKeys(left,right) {
    var names=Object.keys(left), n=names.length;
    var values=[];
    for (var i=0;i<n;i++) {
        var k=names[i];
        values.push(Object.prototype.hasOwnProperty.call(right,k));
        values.push(left[k]);
        values.push(right[k]);
    }
    return JSON.stringify(values);
}
function pairs(left,right) {
    console.log(compareKeys(left,right));
    console.log(compareKeys(left,right));
}
pairs({a:0,b:1}, {a:2,b:3});
pairs({b:0,a:1}, {a:2,b:3});
pairs({z:2,5:5,3:3}, {z:0,5:7,3:8});
var deleted={a:3,b:4,c:5};
delete deleted.a;
pairs(deleted,deleted);
var hidden={a:1,b:2};
Object.defineProperty(hidden,"a",{enumerable:false,value:1});
pairs(hidden,hidden);
var left={a:1,b:2}, right={a:11,b:22};
Object.defineProperty(left,"a",{get:function(){
    delete right.a; right.c=33; return 4;
}});
pairs(left,right);
var signed={a:3};
signed[Symbol("test")]=1;
signed.c=4;
pairs(signed,signed);
var own=Object.keys;
function changeMethod(o,k,f) {o[k]=f;}
changeMethod(Object,"keys",function(){return ["c","a","z"];});
pairs(signed,signed);
changeMethod(Object,"keys",own);

// The original receiver is selected before evaluation of the index.
// Writes in a getter or in the index expression must stay observable.
function reread(o) {
    let keys;
    keys = Object.keys(o);
    const got = [];
    for (let i=keys.length; i--;) {
        let k=keys[i];
        got.push(o[k]);
    }
    const old = keys[(keys = ["new"], 0)];
    return [got.join(), old, keys[0]];
}
console.log(JSON.stringify(reread(input())));
function descending(o) {
    let ks;
    ks = Object.keys(o);
    const out = [];
    for (let i=ks.length; i--;) {
        const k=ks[i];
        out.push(o[k]);
    }
    return out.join(",");
}
const edits = {first:0, middle:1, get last() { delete this.middle; this.next=4; return 2; }};
console.log(descending(edits), descending(edits));
