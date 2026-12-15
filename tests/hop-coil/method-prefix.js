"use strict";
const log=[];
function makeClass(tag) {
    return class Reader {
        read(input) {
            const first=this.pick(input);
            if(first) return tag+":"+first;
        }
        pick(input) {log.push("pick",tag,input[0]);return input[0];}
    };
}
function argument(text,cb) {log.push("arg");if(cb)cb();return text;}
function run(obj,text,cb) {log.push(obj.read(argument(text,cb)));}
const A=makeClass("A"),B=makeClass("B"),a=new A(),b=new B();
run(a,"");
run(a,"one");
run(b,"two");
run(a,"abc",()=>{a.read=(v,w)=>[v,w];});
run(a,"xyz");
delete a.read;
run(a,"xxx",()=>{a.pick=s=>s.length;});
let armed=true;
Object.defineProperty(a,"pick",{get(){
    log.push("getter");
    if(armed) {armed=false;run(b,"nested");}
    return s=>{log.push("selector",s);return s.length;};
}});
run(a,"");
run(a,"a");
const displaced=a.read;
a.read=displaced.bind(b);
run(a,"bound");
run({read(s){log.push("other",s);return 0;}},"x");
Object.defineProperty(b,"pick",{get(){log.push("throw");throw 9;}});
try {run(b,"trouble");} catch(e){log.push(e);}
console.log(JSON.stringify(log));
