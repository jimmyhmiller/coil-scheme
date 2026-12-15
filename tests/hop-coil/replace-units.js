"use strict";
function edit(s) {
    return [s.replace("x",""),s.replace("x","$"),s.replace("x","\u03bb"),
      s.replace("\u03bb","x"),s.replace("\ud800","\u0000"),s.replace("x","$&x"),
      s.replace("xx","123"),s.replace("","0")];
}
function show(s) {console.log(JSON.stringify(edit(s)));}
for(const value of ["","x","xx","\u03bb","\ud800","\ud800\udc00","\u0000x\u0000"]) show(value);
for(let i=0;i<=10;i++) {
    for(let j=0;j<=10;j++) show("a".repeat(i)+"x"+"b".repeat(j));
}
const old=String.prototype.replace;
String.prototype.replace=function(k,v){return "["+this+"]"+k+"="+v;};
show("test");
String.prototype.replace=old;
show({replace(a,b){return b+a;}});
