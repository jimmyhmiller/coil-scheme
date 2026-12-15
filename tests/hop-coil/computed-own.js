"use strict";
const log=[];
function read(obj,k) {
    if(Object.prototype.hasOwnProperty.call(obj,k)) {
        const value=obj[k];
        return "own:"+String(value);
    }
    return "absent";
}
const parent={get region(){throw new Error("inherited");}};
const obj=Object.create(parent);
function check(key) {
    for (let i=0;i<4;++i) log.push(read(obj,key));
}
check("region");
for(const value of [undefined,null,false,0,"",31]) {
    Object.defineProperty(obj,"region",{configurable:true,value,writable:true});
    check("region");
}
delete obj.region;
check("region");
let hits=0;
Object.defineProperty(obj,"region",{get(){return ++hits;},configurable:true});
check("region");
const key={toString(){log.push("key");return "region";}};
check(key);
delete obj.region;
check("region");
const names=["","a","ab","ab1","ac1","ab11","ac11","abcd0","abce0","abcde0","abcdf0",
    "abcdefgh","abcdxfgh","zbcdefgh","01234567890","01234567810","\u0000","\u03bb","\ud83c\udf0a"];
for(let i=0;i<names.length;i+=2) obj[names[i]]=i;
for(let i=0;i<2;i++) for(const name of names) log.push(read(obj,name));
console.log(JSON.stringify(log));
