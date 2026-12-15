"use strict";
var types=[Int8Array,Uint8Array,Uint8ClampedArray,Int16Array,Uint16Array,Int32Array,Uint32Array,Float32Array,Float64Array];
for (var T of types) {
    var nums=new T([-1,-130,0.5,1.5,2.5,3.75,255,256,65537,4294967295,NaN,Infinity]);
    console.log(T.name,nums.length,nums.byteLength,nums.BYTES_PER_ELEMENT,
                nums instanceof T, Array.isArray(nums), ArrayBuffer.isView(nums),
                Object.prototype.toString.call(nums),nums.join());
    var v=nums.subarray(-9,-2);
    console.log(v.byteOffset,v.length,v.buffer===nums.buffer,v.at(-1));
    v[2]=31;
    console.log(nums[5],v.slice(0,3).join(),[...v.keys()].join(),[...v].join());
    console.log(v.map(x=>x-1).join(),v.some(x=>x===31),v.reduce((s,x)=>s+x,0));
}
var buf=new ArrayBuffer(12);
var words=new Uint16Array(buf,2,4);
words[0]=0x4a27;
var b=new Uint8Array(buf);
console.log(b.join(),new Uint8Array(buf.slice(2,4)).join(),buf.byteLength);
b.set(b.subarray(2,7),3);
console.log(b.join());
words.set(b.subarray(2,6));
console.log(words.join(),b.join());
var value={valueOf(){console.log("converted");return 7;}};
words["-0"]=value;
words[8]=value;
words["-1"]=value;
words["01"]="ok";
words.x=1;
console.log(words[-1],words[8],words["-0"],words["01"],Object.keys(words).join(),2 in words);
console.log(JSON.stringify(Object.getOwnPropertyDescriptor(words,"0")));
Object.defineProperty(words,"1",{value:10});
console.log(JSON.stringify(words),[...words.entries()].join());
try { delete words[2]; } catch(e) { console.log(e.name); }
try { Object.defineProperty(words,"4",{value:10}); } catch(e) { console.log(e.name); }
try { Object.defineProperty(words,"1",{writable:false}); } catch(e) { console.log(e.name); }
try { new Uint16Array(buf,1); } catch(e) { console.log(e.name); }
try { words.set(b); } catch(e) { console.log(e.name); }
try { new Int32Array(-1); } catch(e) { console.log(e.name); }
try { Object.freeze(words); } catch(e) { console.log(e.name); }
var a=new BigInt64Array([BigInt(-1), BigInt("9223372036854775808"), BigInt("18446744073709551616")]);
var unsigned=new BigUint64Array(a.buffer);
console.log(a.join(),unsigned.join());
try { a[0]=1; } catch(e) { console.log(e.name); }
