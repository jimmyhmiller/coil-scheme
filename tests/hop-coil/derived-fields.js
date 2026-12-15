"use strict";
const log = [];
class Base {
  item;
  mode = 1;
  constructor(value) { this.item = value; }
}
class Sub extends Base {
  mode = 2;
  name;
  constructor(source, name) {
    super(source.value);
    this.name = name;
  }
}
class Last extends Sub {}
function Alternate(value) {
  this.item = value + 50;
  log.push("alternate");
}
function show(x) {
  console.log(x instanceof Sub, Object.keys(x).join(), x.item, x.mode, x.name, log.join());
}
show(new Sub({value:3}, "plain"));
show(new Last({value:4}, "derived"));
show(Reflect.construct(Sub, [{value:5}, "other"], Alternate));
show(new Sub({get value() {
  log.push("replace");
  return 6;
}}, "original"));
Object.setPrototypeOf(Sub, Alternate);
show(new Sub({value:7}, "changed"));
Object.setPrototypeOf(Sub, Base);
show(new Sub({value:8}, "restored"));
const proxied = new Proxy(Sub, {
  get(t, k, r) { log.push(k); return Reflect.get(t, k, r); }
});
show(new proxied({get value(){log.push("read"); return 9;}}, "proxy"));
try {
  new Sub({get value(){log.push("throw"); throw 42;}}, "unused");
} catch (e) { console.log(e, log.join()); }
class Plain { constructor(x) { this.item = x; } }
class Fields extends Plain {
  name;
  constructor(src, name) { super(src.value); this.name = name; }
}
show(new Fields({value:10}, "plain"));
Object.defineProperty(Fields.prototype, "item", {set(v) { this.mode = v; log.push("setter"); }});
show(new Fields({value:11}, "setter"));
class Returns extends Sub { constructor(x) { if(x) return {}; super({value:12}, "own"); } }
console.log(new Returns(true) instanceof Returns, new Returns(false).name);
class Bare extends Sub { constructor() { return undefined; } }
try { new Bare(); } catch(e) { console.log(e.name); }
