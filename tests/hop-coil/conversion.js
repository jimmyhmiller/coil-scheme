function convert(x,y) {console.log(x|0,0|x,x|y,y|x,Number(x));}
var values=[0,1.25,-1.75,2147483648,4294967297,4503599627370495,9e18,1e22,1/0,0/0,
            "", "01","123456789012345","1234567890123456"," 123","2.5","-1.7","1e3","not a number",null,true];
for(var k=0;k<values.length;k++) convert(values[k],5.75);
var calls=0;
convert({valueOf:function(){calls++;return 16;}},9.1);
console.log(calls);

function quotient(x) { return (x / 7) | 0; }
function variable(x, y) { return (x / y) | 0; }
function check(x,y) {
  console.log(quotient(x),variable(x,y),~x,x<y,x<=y,x>y,x>=y,Math.min(x,y),Math.max(x,y));
}
var limits=[0,-0,1,6,7,-8,2147483647,-2147483648,4294967296,9007199254740991,-9007199254740991,
            9007199254740992,9007199254740994,-9007199254740994,1e30,-1e30,Infinity,-Infinity,NaN,0.25,-0.25,"48",null];
for (var i=0;i<limits.length;i++) {
  check(limits[i],3.75);
  check(1.25,limits[i]);
  console.log(variable(limits[i],-3),variable(limits[i],0),variable(limits[i],-0),variable(limits[i],7));
}
var left={valueOf:function(){calls++;return -123;}};
var right={valueOf:function(){calls++;return 10;}};
console.log(quotient(left), variable(left,right), ~right, calls);
try { console.log(quotient(BigInt(10))); } catch (e) { console.log(e.name); }
try { console.log(variable(BigInt(10), BigInt(2))); } catch (e) { console.log(e.name); }
console.log(1e+30, 1e309, 9007199254740993, 0x20000000000001, 0x10000000000000900);
console.log(Math.min(0,-0),Math.max(-0,0),Math.min("13", "9"),Math.min(NaN,left),calls);
var previousMax=Math.max;
Math.max=function(x,y){return arguments.length+":"+x+":"+y;};
console.log(Math.max(7,8));
Math.max=previousMax;
