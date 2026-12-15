"use strict";
const raw=JSON.rawJSON("123456789012345678901234567890");
console.log(Object.getPrototypeOf(raw)===null,Object.isFrozen(raw),Object.keys(raw).join());
console.log(JSON.stringify({raw,x:JSON.rawJSON('"-0"'),y:JSON.rawJSON("-0.00e3")}));
console.log(JSON.isRawJSON(raw),JSON.isRawJSON(new Proxy(raw,{})),JSON.isRawJSON({rawJSON:"42"}));
console.log(JSON.stringify([1,2],(k,v)=>k==="1"?raw:v));
for(const x of [""," null","12 ","[2]","{}","NaN","-","05","false,true"]) {
    try {console.log(JSON.rawJSON(x));} catch(e) {console.log(e.name);}
}
const sources=[];
const obj=JSON.parse(' {"num": 1234567890123456789, "a":"\\u0062","sub":{"x":0},"sub":[1e-3,-0,false,null]} ',
    function(k,v,c) {
        sources.push([k,c.source,arguments.length,Object.keys(c).join()]);
        if(k==="num") return JSON.rawJSON(c.source);
        return v;
    });
console.log(JSON.stringify(obj),JSON.stringify(sources));
const changes=JSON.parse('[1,2,{"x":4},-0,5]',function(k,v,c) {
    console.log(k,c.source);
    if(k==="0") {
        Object.defineProperty(this,"1",{configurable:false,value:2,writable:true});
        this[2]={x:4};
        this[3]=0;
        delete this[4];
    }
    if(k==="1") return 37;
    return v;
});
console.log(JSON.stringify(changes));
const many=JSON.parse("["+new Array(75).fill("9007199254740993").join(",")+"]",
    (k,v,c)=>typeof v==="number"?c.source:v);
console.log(many.length,many[74]);
for(const s of ["\uDF06\uDF06\uD834\uD834","\uDBFF\uDFFF","\uD800\uFC00",
    "\u{FFFF}","\uFFFF","\uD800\u{DC00}","\u{D800}\uDC00"]) {
    console.log(JSON.stringify(s),s.length,s.charCodeAt(0),s.charCodeAt(1));
}
