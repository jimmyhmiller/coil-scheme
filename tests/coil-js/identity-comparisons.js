const seen = [];
function effect(x) { seen.push(String(x)); return x; }
function canonical(a) {
  return [a === void 0, undefined === a, a !== undefined, a == null, null != a, void 0 == a,
          a == undefined, a !== true, false === a, a === !a, typeof a === "number" === a];
}
function local(undefined, other) {
  return [undefined === other, undefined == other, other !== undefined, undefined != other];
}
for (const x of [0, true, false, -0, NaN, null, undefined, 0n, "0", "undefined", Symbol(), {}, []]) {
  console.log(JSON.stringify(canonical(x)), JSON.stringify(local(x,"0")));
}
console.log(effect(1) === void effect(2), void effect(3) !== effect(4),
            null == effect(5), effect(6) == void 0, effect(7) == void effect(8));
console.log(effect(9) === (void effect(10) === null), (!effect(11)) === effect(12), seen.join(","));
const num = {valueOf() { throw Error("no conversion"); }};
console.log(num == null, num == undefined, num === false, num === {}, num === new Object(num));
try { ((v) => { console.log(v === undefined); let undefined; })(1); } catch (e) { console.log(e.name); }
let calls=0;
console.log((++calls === 1) === true, calls, (calls++ < 7) === false, calls);
function compare(undefined, left) { return left == undefined; }
console.log(compare("1",1),compare("foo",null));
