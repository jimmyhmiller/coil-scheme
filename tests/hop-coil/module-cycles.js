import * as ns from "../hop-modules/counter.mjs";
import {counter, other, early, add, value, "x-y" as alias} from "../hop-modules/forward.mjs";
console.log(this === undefined, early.join(","), counter === ns, value, ns.default.name);
console.log(String(ns.default), String(add));
console.log(ns.meta !== import.meta, ns.meta.url.endsWith("/counter.mjs"), ns.meta === counter.meta);
console.log(Object.keys(ns).join(","), Object.getPrototypeOf(ns) === null, Object.isExtensible(ns));
console.log(Object.isFrozen(ns), Object.isSealed(ns), Object.prototype.toString.call(ns));
add(10);
const d = Object.getOwnPropertyDescriptor(ns, "value");
console.log(d.value, d.configurable, d.enumerable, d.writable, d.get === undefined);
console.log(Reflect.defineProperty(ns, "value", d), Reflect.defineProperty(ns, "value", {value: 2}));
console.log(Reflect.set(ns, "value", value), Reflect.deleteProperty(ns, "value"));
try { value = 3; } catch (e) { console.log(e.name); }
try { Object.freeze(ns); } catch (e) { console.log(e.name); }
function shadow(value) { return value; }
console.log(shadow(5), other, ns.value, value, alias);
