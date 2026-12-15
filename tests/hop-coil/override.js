var text="alpha", a=[1,2];
console.log(text.charCodeAt(1), text.charAt(2), Array.isArray(a));
String.prototype.charCodeAt = function(i) { return 777+i; };
String.prototype.charAt = function(i) { return this.length + "-" + i; };
Array.isArray = function(x) { return false; };
console.log(text.charCodeAt(1), text.charAt(2), Array.isArray(a));
function C(x) { this.x=x; }
C.prototype.f=function() {return this.x;};
var c = new C(5);
for(var i=0;i<4;i++) {
  console.log(c.f(), c.other, c.x);
  c.x++;
  if(i===0) C.prototype.f=function(){return this.x*10;};
  if(i===1) C.prototype.other="ok";
  if(i===2) Object.defineProperty(C.prototype,"f",{get:function(){return function(){return 10;};}});
}
