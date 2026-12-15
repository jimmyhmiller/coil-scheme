"use strict";
class Branch {
  low;
  high;
  constructor(low, high) { this.low = low; this.high = high; }
  size() {
    return 1 + (this.low === null ? 0 : this.low.size()) +
      (this.high === null ? 0 : this.high.size());
  }
}
function weight(x) {
  const low = x.low, high = x.high;
  if (low === null || high === null) return 1;
  return 1 + weight(low) + weight(high);
}
const log = [];
const leaf = new Branch(null, null);
const root = new Branch(leaf, new Branch(leaf, leaf));
console.log(root.size(), weight(root));
const original = Branch.prototype.size;
Branch.prototype.size = function() { log.push("child"); return 9; };
console.log(original.call(root), log.join());
Branch.prototype.size = original;
leaf.size = function() { log.push("own"); return 2; };
console.log(root.size(), log.join());
delete leaf.size;
class Alternate extends Branch { size() { log.push("other"); return "3"; } }
const second = new Alternate(null, null);
console.log(new Branch(second, leaf).size(), log.join());
const instrumented = new Proxy(leaf, {
  get(obj, key, receiver) { log.push(key); return Reflect.get(obj, key, receiver); }
});
console.log(new Branch(instrumented, leaf).size(), log.join());
Object.defineProperty(leaf, "size", {
  get() { log.push("getter"); root.high = null; return original; }
});
console.log(root.size(), log.join());
const observed = {get low() { log.push("low"); return null; }, get high() { log.push("high"); return null; }};
console.log(weight(observed), log.join());
console.log(original.call(observed), log.join());
