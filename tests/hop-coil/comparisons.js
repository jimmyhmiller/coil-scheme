function isSeparator(c) {
  return c===0 || c===1 || 60===c || c===61 || c===62 || c===123 || c===124;
}
function classify(x) {
  return [isSeparator(x), x===0, x===1, 2===x, x===9007199254740991];
}
const values=[null,undefined,true,false,'1',{},-1,-0,0,1,2,59,60,61,62,63,122,123,124,125,
              1.1,Infinity,NaN,9007199254740991,9007199254740992,BigInt(1)];
for (const v of values) console.log(JSON.stringify(classify(v)));
function half(x) { return x / 2; }
for (let x=-1; x<251; ++x) console.log(x,isSeparator(half(x)));
var reads=0;
const a={get n() { return ++reads; }};
console.log(a.n===2 || a.n===3 || a.n===4,reads);
function changing(i) {return i===1 || ++i===3 || i===5;}
console.log(changing(1),changing(2),changing(3),changing(4));
