var a=[], property;
function append(x,v){ return x.push(v); }
console.log(append(a,1), append(a,2),a.length);
Object.defineProperty(Array.prototype,"2",{set:function(v){property=v;},configurable:true});
console.log(append(a,7),a.length,property,a[2]);
delete Array.prototype[2];
console.log(append(a,9),a[3]);
a.push=function(x) { this[1]=x;return this.length; };
console.log(append(a,4),a.length,a[1]);
function call(f) { return f(1,2,3); }
console.log(call(function(x){return x+1;}),call(function(a,b,c,d){return d;}));
