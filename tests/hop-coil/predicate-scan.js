"use strict";
function tiny(x) {return x.length===1 && x==="x";}
function none(x) {return x===null || x==="none";}
function ok(x) {return x==="yes"||x==="true";}
function dot(x) {return x===".";}
const events=[];
const tinyItem={name:"tiny",accepts:tiny}, noneItem={name:"none",accepts:none};
const items=[tinyItem, noneItem, {name:"bool",accepts:ok},{name:"dot",accepts:dot}];
function State(list,input) {
    this.list=list;
    this.input=input;
    this.answer="-";
    this.index=0;
}
function lookup(state) {
    var i,n,item;
    state.answer="-";
    for(i=0,n=state.list.length;i<n;i+=1) {
        item=state.list[i];
        if(item.accepts(state.input)) {
            state.answer=item.name;
            break;
        }
    }
    state.index=i;
    return state.answer+":"+state.index+":"+item.name+" of "+state.list.length;
}
function check(s) {
    console.log(lookup(s),events.join(","));
}
for(let i=0;i<3;i+=1) for(const s of ["yes","no","x","none",".",""]) check(new State(items,s));
const current=new State(items,"a");
noneItem.accepts=function(input) {
    events.push(input);
    current.input="true";
    return false;
};
check(current);
noneItem.accepts=none;
check(current);
Object.defineProperty(tinyItem,"accepts",{get() {events.push("method");return tiny;},configurable:true});
check(current);
Object.defineProperty(tinyItem,"accepts",{value:tiny,configurable:true});
Object.defineProperty(current,"input",{get(){events.push("input");return ".";},configurable:true});
check(current);
Object.defineProperty(items,1,{get(){events.push("index");return noneItem;},configurable:true});
check(new State(items,"yes"));
delete items[1];
Array.prototype[1]=noneItem;
const result=lookup(new State(items,"none"));
delete Array.prototype[1];
console.log(result);

// Even a guaranteed miss must perform a read of the lexical binding.
try {check(new State([{accepts:number,name:"early"}],"x"));}
catch (err) {console.log(err.name);}
const numbers=/^[1-9][0-9]*$/, hours=/^([012][0-9]):[0-5][0-9]$/;
function number(x) { return numbers.test(x); }
function clock(x) { return hours.exec(x)!==null; }
function letters(x) {
    if(!x.length) return false;
    for(let i=0;i<x.length;i+=1) {
        const n=x.charCodeAt(i);
        if(n<65||n>90) return false;
    }
    return true;
}
const extra=[{accepts:letters,name:"upper"}, {accepts:number,name:"num"}, {accepts:clock,name:"time"}, {accepts:dot,name:"dot"}];
for(let i=0;i<3;i+=1) for(const s of ["42","ABC",".","04:19","zzz",""]) check(new State(extra,s));
const originalChar=String.prototype.charCodeAt;
String.prototype.charCodeAt=function(){events.push("code");return 65;};
check(new State(extra,"zzz"));
String.prototype.charCodeAt=originalChar;
const originalTest=RegExp.prototype.test;
RegExp.prototype.test=function(s){events.push("test",s);return true;};
check(new State(extra,"abc"));
RegExp.prototype.test=originalTest;
const originalExec=RegExp.prototype.exec;
Object.defineProperty(RegExp.prototype,"exec",{value:function(s){events.push("exec",s);return this===hours?[]:null;}});
check(new State(extra,"abc"));
Object.defineProperty(RegExp.prototype,"exec",{value:originalExec});
numbers.lastIndex={valueOf(){events.push("index conversion");return 0;}};
check(new State(extra,"abc"));
numbers.lastIndex=0;
let swap=new State(extra,"unmatched");
const changed={name:"change",accepts(s) {swap.list=extra;events.push("swap");return false;}};
swap.list=[changed, noneItem];
swap.input="42";
check(swap);
