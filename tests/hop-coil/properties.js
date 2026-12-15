function inspect(o, k) {
    var own = Object.prototype.hasOwnProperty;
    console.log(own.call(o,k), o[k], Object.keys(o).join("-"));
}
var p = {alpha:1}, q = Object.create(p);
var key="alpha";
inspect(q,key);
q[key]=2;
inspect(q,key);
q[key]=3;
inspect(q,key);
delete q[key];
inspect(q,key);
Object.defineProperty(q,key,{get:function(){return p.alpha*4;},enumerable:true,configurable:true});
inspect(q,key);
p.alpha=11;
inspect(q,key);
delete q[key];
inspect(q,key);
var a = {one:0,two:2,three:3}, b = {one:10,two:20,three:30};
var keys = Object.keys(a);
keys[0]="two";
keys.pop();
inspect(a,"one");
inspect(b,"one");
inspect(b,"three");
var arr = [a,b];
for(var i=0;i<arr.length;i++) inspect(arr[i],"two");
