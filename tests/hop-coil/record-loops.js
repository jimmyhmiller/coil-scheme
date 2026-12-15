"use strict";
const log=[];
function Span(s) {
    this.text=s;
    this.pos=0;
    this.first=-1;
    this.count=0;
    this.total=0;
}
function consume(s) {
    let code=s.text.charCodeAt(s.pos);
    let count=0;
    while(code!==0) {
        if(code===97) {
            if(s.first===-1) s.first=s.pos;
            s.count++;
        } else if (code===98) {
            s.total=s.total+1;
        } else if(code===33) {
            log.push("stop",s.pos,s.count,s.total);
            break;
        } else break;
        count++;
        code=s.text.charCodeAt(++s.pos);
    }
    return count;
}
function read(s) {
    try {log.push(consume(s));} catch(e){log.push("error",e.name);}
    log.push(s.first,s.count,s.total,s.pos);
}
for(const text of ["aabb\0","ab!","bba\0","bbab","x","", "bbb\u00f3"]) read(new Span(text));
const grown=new Span("ababab\0");
for(let i=0;i<11;i++) grown["extra"+i]=i;
read(grown);
const counter=new Span("aaabb\0");
counter.count=9007199254740991;
read(counter);
const observed=new Span("aab\0");
let n=0;
Object.defineProperty(observed,"count",{get(){log.push("get",n);return n;},set(v){n=v;log.push("set",v);}});
read(observed);
const hidden=new Span("aab\0");
Object.defineProperty(hidden,"total",{writable:false});
read(hidden);
const dispatched=new Span("bbba\0");
dispatched.total={valueOf(){log.push("number",dispatched.pos);return 7;}};
read(dispatched);
const strings=new Span("ab\0");
strings.total="yes";
read(strings);
const original=String.prototype.charCodeAt;
String.prototype.charCodeAt=function(i){
    log.push("char",i);
    return original.call(this,i);
};
read(new Span("aab\0"));
String.prototype.charCodeAt=original;
read(new Span("aba\0"));
console.log(JSON.stringify(log));
const input=new Span("data");
let updateTo=41;
function reset(s,x) {
    s.first=-1;
    s.pos=x;
    s.total=updateTo;
    s.count=0;
    log.push(s.pos,s.first,s.total,s.count,s.text,s.pos);
}
reset(input,13);
reset(input,undefined);
reset(input,{point:9});
Object.defineProperty(input,"pos",{set(v){updateTo=v+10;},get(){return 6;}});
reset(input,14);
const locked=new Span("fixed");
Object.defineProperty(locked,"total",{writable:false});
try {reset(locked,9);} catch(e){log.push(e.name,locked.first,locked.pos,locked.total,locked.count);}
console.log(JSON.stringify(log.slice(-23)));
