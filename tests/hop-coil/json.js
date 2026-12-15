"use strict";
var input='{"a":3,"a":4,"x\\u0020a":"Y\\nZ","left":[-0,0,10,1e3,1.25e-5,999999999999999,9007199254740993],"__proto__":null}';
var obj=JSON.parse(input);
console.log(JSON.stringify(obj),1/obj.left[0]);
console.log(JSON.stringify({again:obj},["again","a","x a"],2));
var list=["short","\\","a\rb","x\u0000\u001f","\uD800","\uDFFF","\uDBFF","\uD900","\uDC00","\uD8AFx\uDE00","\uD83D\uDE04",null,true,false,0,-0,1/0,0/0,1.25];
for(var i=0;i<list.length;i++) console.log(JSON.stringify(list[i]));
var revived=JSON.parse('{"x":2,"nested":[3,4],"gone":"x"}',function(key,value){
    if(key==="gone") return;
    return typeof value==="number" ? value*3 : value;
});
console.log(JSON.stringify(revived,function(key,value){return key==="x"?value/2:value;}));
function invalid(s) {
    try { JSON.parse(s); return "parsed"; }
    catch(err) { return err.name; }
}
console.log(invalid("+1"),invalid("1."),invalid("-"),invalid("05"),invalid('{"a":1,}'),invalid('"x\\u1"'));
var fields=[], items=[];
for(var n=0;n<70;n++) {
  fields.push('"v'+n+'":{"index":'+n+',"index":'+(n+1)+'}');
  items.push('["\\u2603",'+n+',null]');
}
for(var count of [0,1,31,32,33,64,70]) {
  const prefix=fields.slice(0,count);
  prefix.push('"v0":"final"');
  const value=JSON.parse('{"o":{'+prefix.join(",")+'},"a":['+items.slice(0,count).join(",")+']}');
  console.log(Object.keys(value.o).length,value.o.v0,JSON.stringify(value.a));
}
