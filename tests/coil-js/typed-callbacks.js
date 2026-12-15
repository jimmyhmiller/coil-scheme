function visit(x, needle) {
  console.log(x.reduce((sum, n) => sum + n * n, -0),
              x.some(n => n > needle), x.every(n => n < 100),
              x.find(n => n > needle), x.findIndex((n,i) => n === i),
              x.map((v,i) => v * 1.5 + i).join());
}
const x = new Float64Array([0,1,-1,10]);
visit(x, 2);
visit(x.subarray(2, 2), 2);
visit([0,5,8,-1], 5);
const y = new Uint8Array([42, 43, 44]);
let calls = 0;
Object.defineProperty(y, 'constructor', {get() {
  ++calls;
  return {get [Symbol.species]() {
    ++calls;
    y[0] += 10;
    return Int16Array;
  }};
}});
const result = y.map(v => v * 5 - 1);
console.log(result.constructor.name, result.join(), calls);
const z = new Float32Array([-1,2,3]);
let factor = 3;
Object.defineProperty(z, 'constructor', {value:{get [Symbol.species]() {
  calls++;
  factor = 7;
  return Float32Array;
}}});
console.log(z.map(v => v * factor).join(), calls);
const input = new Uint16Array([1,2,3,4]);
const trace = [];
Object.defineProperty(input, 'reduce', {get(){
  trace.push('read');
  return function(fn, a) { trace.push(this === input, arguments.length); return a + fn(2,3); };
}});
function value() { trace.push('argument'); return 4; }
console.log(input.reduce((a, v) => a + v, value()), trace.join());
const cols = new Float32Array(8);
function groups(values, count) {
  let s = 0;
  for (let i = 0; i < count; i += 4) {
    s += values[i] + values[i+1] + values[i+2] + values[i+3];
  }
  return s;
}
cols.fill(3);
console.log(groups(cols, 8), groups(cols.subarray(0, 7), 7), groups(cols, -4));
