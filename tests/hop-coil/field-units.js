"use strict";
function Cursor(text,offset) {
    this.text=text;
    this.length=text.length;
    this.offset=offset;
    this.limit=text.length;
    this.count=0;
}
function read(c) {
    const old=c.offset++;
    let a=c.text.charCodeAt(c.offset);
    const b=c.text.charCodeAt(++c.offset);
    const d=c.text.charCodeAt(c.offset-1);
    const e=c.text.charCodeAt(c.offset++);
    const f=--c.offset;
    c.count++;
    return [old,a,b,d,e,f,c.offset,c.count,c.limit];
}
function show(c) { console.log(JSON.stringify(read(c))); }
const text="x\u03bby\ud83d\ude00z";
for(const i of [0,1,-2,6,-8,"0",1.5,9007199254740991,-9007199254740991]) show(new Cursor(text,i));
const custom=new Cursor(text,1);
const before=String.prototype.charCodeAt;
String.prototype.charCodeAt=function(i) {custom.count+=10;return before.call(this,i)+1;};
show(custom);
String.prototype.charCodeAt=before;
show(custom);
const log=[];
const c=new Cursor(text,1);
let offset=0;
Object.defineProperty(c,"offset",{
    get:function(){log.push("get");return offset;},
    set:function(v){log.push("set "+v); offset=v;}
});
show(c);
console.log(log.join(","));
const other=new Cursor(text,1);
Object.defineProperty(other,"text",{get:function(){this.offset++;return text;}});
show(other);
const grown=new Cursor(text,1);
for(let i=0;i<12;i++) grown["extra"+i]=i;
show(grown);
for(let i=0;i<12;i++) delete grown["extra"+i];
show(grown);
try {show(Object.freeze(new Cursor(text,0)));} catch(e) {console.log(e.name);}

// Argument effects may change either the selected function or the receiver.
const trace=[];
function getReceiver() {
    trace.push("receiver");
    return {
        id:"target",
        get slice() {
            trace.push("get");
            return function(i){trace.push(this.id, i, arguments.length);};
        }
    };
}
function arg() {trace.push("arg");return 3;}
getReceiver().slice(arg());
const methodOwner = {
    charCodeAt(i){trace.push("first",i);},
    change(){this.charCodeAt=function(i){trace.push("second",i);};return 9;}
};
function pick(x) {return x.charCodeAt(x.change());}
pick(methodOwner);
pick(methodOwner);
console.log(trace.join(","));
