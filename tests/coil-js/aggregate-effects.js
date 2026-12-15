let log = "";
const step = x => { log += x; return x };
const effect = [{ a: step("a") }, { [step("b")]: 1 }, { ...{ get c() { return step("c"); } } }];
const spread = [...{ *[Symbol.iterator]() { yield step("d") } }];
class Effectful { static a = step("e"); static { step("f") } }
class Heritage extends (step("g"), Object) {}
class Computed { [step("h")]() {} }
class Live { field = step("i"); key() { return this.field; } }
const kept = [() => new Live().key()];
console.log(kept[0](), log);
try { const preserve = { value: later }; const later = 1; }
catch (e) { console.log(e.name); }
try { new TDZ(); class TDZ {} }
catch (e) { console.log(e.name); }

