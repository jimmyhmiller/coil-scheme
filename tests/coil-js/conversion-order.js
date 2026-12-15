const events = [];
function mark(label, value) { events.push(label); return value; }
const object = {
  [Symbol.toPrimitive](hint) { return mark(hint, this.value); },
  value: "10",
};
function mutate() { object.value = "20"; return mark("mutate", "|"); }
console.log(`${object}${mutate()}${object}pre${object}${object}--${object}${object}post${object}${object}${object}`);
console.log(events.join());
events.length = 0;
try { console.log(`${object}/${Symbol("no")}/${mutate()}`); }
catch (e) { console.log(e.name, events.join()); }
console.log(`${"\ud83d"}${"\ude44"}:${-0}:${true}:${null}:${undefined}:${1n}`);
console.log(String(Symbol("yes")), Number(199n), Number(-0), Boolean(0n), Boolean(object));
console.log(parseInt(object), parseInt(object, { valueOf() { return mark("radix", 16); } }), events.join());
function tailNumber(Number, arg) { "use strict"; return Number(arg); }
function tailInt(parseInt, arg) { "use strict"; return parseInt(arg, 10); }
function other(...args) { return args.join("-"); }
console.log(tailNumber(Number, "27"), tailNumber(other, "003"));
console.log(tailInt(parseInt, "007"), tailInt(other, "008"));
function inner(String, Number, Boolean, parseInt) {
  console.log(String(12), Number(13), Boolean(0), parseInt(15, 7), parseInt(15));
}
function replacement(...args) { return "other/" + args.join(":"); }
inner(replacement, replacement, replacement, replacement);
const saved = [String, Number, Boolean, parseInt];
function change(name, result) { globalThis[name] = replacement; return result; }
const values = [String(change("String", 8)), Number(change("Number", "42")),
                Boolean(change("Boolean", 2)), parseInt("17", change("parseInt", 8))];
const more = [String(8), Number(9), Boolean(2), parseInt("17", 8)];
[globalThis.String, globalThis.Number, globalThis.Boolean, globalThis.parseInt] = saved;
console.log(JSON.stringify(values), JSON.stringify(more));
console.log(String(), Number(), Boolean(), parseInt(...["19", 10]));
console.log(Number(1, mark("ignored", 0)), String(2, mark("also", 0)), events.join());
