"use strict";
const log=[];
function input(limit) {
    let i=0;
    return {
        [Symbol.iterator](){
            log.push("open");
            return this;
        },
        next(){
            const n=i++;
            log.push("step"+n);
            return {
                get done(){log.push("done"+n);return n===limit;},
                get value(){log.push("read"+n);return n%2 ? n : undefined;}
            };
        },
        return(){log.push("close");return {done:true};}
    };
}
function fill(){log.push("default");return 7;}
function fail(){log.push("fail");throw 3;}
const [a=fill(),,b=fill()]=input(6);
console.log(a,b,log.join());
log.length=0;
const [c,,d,...tail]=input(1);
console.log(c,d,tail.length,log.join());
log.length=0;
const []=input(0);
console.log(log.join());
log.length=0;
try {const [x=fail(),y]=input(3);} catch(e){console.log(e,log.join());}
log.length=0;
let x,y,z;
const it=input(4);
console.log(([x=fill(),y,...z]=it)===it,x,y,z.join("/"),log.join());
log.length=0;
const sym=Symbol("omit");
const key={toString(){log.push("key");return "a";}};
const from={get a(){log.push("a");return 1;},[sym]:9,b:12};
const {[key]:one,[sym]:two,...others}=from;
console.log(one,two,Object.keys(others).join(),Object.getOwnPropertySymbols(others).length,log.join());
for([x,{a:y}={a:5}] of [[3],[4,{a:9}]]) console.log(x,y);
for(const [{a:[v]=[4]}={}] of [[{a:[6]}],[],[{}]]) console.log(v);
async function check() {
    for await (const [,a=2,...rest] of [[8],[7,6,5]]) console.log(a,rest.join());
    for await ({b:x,...z} of [{a:2,b:1}]) console.log(x,z.a);
}
check();
