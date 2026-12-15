"use strict";
const trace=[];
function Cursor(input,start) {
    this.input=input;
    this.pos=start;
    this.limit=-1;
    this.count=0;
}
function boundary(c) {
    trace.push("boundary",c.pos);
    c.extra=true;
    c.limit=c.pos+3;
    return false;
}
function scan(c) {
    var end=c.pos, ch=c.input.charCodeAt(c.pos);
    while(ch!==0) {
        if(ch===35 && boundary(c)) break;
        if(c.pos===c.limit) break;
        if(ch!==32) end=c.pos+1;
        ch=c.input.charCodeAt(++c.pos);
    }
    trace.push(end,c.pos,ch,c.limit);
}
for(const s of ["\0","a bc d  \0","a#bcd\0","a  #x\0","a#\0","aé漢字😀  \0"]) scan(new Cursor(s,0));
scan(new Cursor("a\0",-1));
const short=new Cursor("out",0);
short.limit=5;
scan(short);
let p=0;
const custom=new Cursor("abc\0",0);
Object.defineProperty(custom,"pos",{
    get(){trace.push("read",p);return p;},
    set(v){trace.push("write",v);p=v;}
});
scan(custom);
const unique=new Cursor("abcd\0",0);
Object.defineProperty(unique,"limit",{get(){trace.push("limit",this.pos);return 2;}});
scan(unique);
const original=String.prototype.charCodeAt;
String.prototype.charCodeAt=function(i){
    trace.push("index",i);
    if(i===4) throw i;
    return original.call(this,i);
};
const fail=new Cursor("12345\0",0);
try {scan(fail);} catch(e){trace.push("throw",e,fail.pos);}
String.prototype.charCodeAt=original;
scan(new Cursor("hi\0",0));
console.log(JSON.stringify(trace));
