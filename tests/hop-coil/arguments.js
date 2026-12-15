function count(x,y) {
    x = 10;
    y = x+5;
    return [arguments.length,x,y];
}
function mapped(x,y) {
    x = 10;
    arguments[1] = 11;
    return [arguments.length,arguments[0],x,y];
}
function setLength(x) {
    x = 23;
    arguments.length=5;
    return [arguments.length,x];
}
function capture(x) {
    x++;
    return function() { return x; };
}
function calls(f) {
    return [f(),f(1),f(1,2),f(1,2,3),f(1,2,3,4,5,6)];
}
console.log(JSON.stringify(calls(count)));
console.log(JSON.stringify(calls(mapped)));
console.log(JSON.stringify(calls(setLength)));
console.log(JSON.stringify(count(1,2,3)),capture(7)());
function Box(a) {
    a = a||7;
    this.size=arguments.length;
    this.a=a;
}
console.log(JSON.stringify(new Box()),JSON.stringify(new Box(3,4)));
function wide(value) {
    return value.f(mark(1),mark(2),mark(3),mark(4),mark(5),mark(6),mark(7));
}
var trace="";
function mark(n) { trace+=String(n); return n*10; }
var obj={
    offset:2,
    get f(){ trace+="g"; return function(a,b,c,d,e,f,g) {return this.offset+a+b+c+d+e+f+g;}; }
};
console.log(wide(obj),trace);
console.log(wide({f:function(a,b){return a+b+arguments.length;}}),trace);
console.log(wide({f:function(a,b,c,d,e,f,g,h){return h;}}));
function read(a,b,c){ a++; return [a,b,c,arguments.length]; }
var fs=[count,read,function(){return arguments.length;}];
for(var i=0;i<fs.length;i++) {
    var fn=fs[i];
    console.log(JSON.stringify([fn(),fn(1),fn(1,2),fn(1,2,3),fn(1,2,3,4)]));
}
function indices(array, i, v) {
    array[i]=v;
    return [array[i],array[String(i)],array.length];
}
var arr=[];
var nums=[-129,-128,-10,-1,0,1,126,127,128,129];
for (var j=0;j<nums.length;j++) console.log(JSON.stringify(indices(arr,nums[j],j)));
