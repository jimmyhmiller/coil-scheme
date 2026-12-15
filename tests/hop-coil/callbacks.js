"use strict";
function each(xs, f) {
    var acc=0;
    for(var i=0;i<xs.length;i++) {
        acc+=f(xs[i],i,xs);
    }
    return acc;
}
function by(key) {return function(x){return x[key];};}
function offset(n) {return function(x,i){return x.a+n+i;};}
function changed(n) {return function(x){return x.a+n++;};}
var rows=[{a:1,b:11},{a:2,b:13},{a:4,b:17}];
console.log(each(rows,by("a")),each(rows,by("b")));
console.log(each(rows,offset(1)),each(rows,offset(3)),each(rows,changed(5)));
var fs=[by("a"),by("b"),offset(9)];
console.log(each(rows,fs[0]),each(rows,fs[2]));
function invoke(f,a,b) {return f(a,b);}
console.log(invoke(each,rows,function(x){return x.b+1;}));
function stop(x) {if(x.a===2)throw x.a; return 2;}
try {console.log(each(rows,stop));} catch(e) {console.log("threw",e);}
var log=[];
function visit(fn,values) {
    for(var j=0;j<values.length;j++) fn(values[j],log.push(j));
}
function record(k) {return function(v) {log.push(v[k]);};}
visit(record("a"),rows);
visit(record("b"),rows);
console.log(JSON.stringify(log));
function total(a,f) {
    var n=0;
    for(var i=0;i<a.length;i++) n+=f(a[i]);
    return n;
}
function make(scale) {return x=>x*scale;}
console.log(total([1,3,5],make(4)),total([1,3,5],make(7)));
console.log(invoke(total,[1,3,5],function(x){return x+9;}));
