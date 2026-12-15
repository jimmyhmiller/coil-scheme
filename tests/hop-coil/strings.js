function append(a,b) { return a+b; }
var x = "abcde\u03bb\ud83e\udd8a.0123456789", result = 0;
for (var i=0; i<=x.length; i++) {
  for (var j=0; j<=x.length; j++) {
    var s = append(x.slice(0,i), x.slice(j));
    for (var k=0; k<s.length; k++) result = (result * 31 + s.charCodeAt(k)) | 0;
  }
}
console.log(result);
var data = "x-109 Z-73";
console.log(data.replace(/([a-z])-([0-9]+)/ig,function(m,a,b){
  return a.toLowerCase() + "=" + (Number(b)+1);
}));
console.log(data.split(/(-| )/).join(":"));
var re = /([a-z])-([0-9]+)/ig, m;
while((m=re.exec(data))) console.log(m[0],m[1],m[2],m.index,m.input,re.lastIndex);
console.log(re.lastIndex);
var nums = new Array(12);
for(var n=0;n<nums.length;n++) nums[n] = x.charAt(n)|0;
console.log(nums.join(","));
var repeated="";
for(var j=0;j<80;j++) repeated += "a,b;c";
var chunks=repeated.split(/(,)|(;)/);
console.log(chunks.length,chunks.join(":"));
console.log(JSON.stringify(repeated.split(/(,)|(;)/,7)));
console.log(JSON.stringify("he__llo".split("")));
console.log(JSON.stringify("abc".split(/(?:)/)));
console.log(JSON.stringify("abc".split(/(b)/,2)));
console.log(JSON.stringify("".split("")));
console.log(JSON.stringify("a,b".split(",",0)));
console.log(JSON.stringify("abc".split(void 0)));
console.log(["é","test","X\uD83D\uDE00"].join(" | "),["only"].join(""),[].join("-"));
