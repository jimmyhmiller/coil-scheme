"use strict";
class Entry {
    constructor(cost, next, nested) {
        this.cost = cost;
        this.links = [next, nested];
    }
    get next() { return this.links[0]; }
    get nested() { return this.links[1]; }
}
function costOf(node) {
    let result = 0;
    while (node !== undefined) {
        result += node.cost;
        result += costOf(node.nested);
        node = node.next;
    }
    return result;
}

const leaf = new Entry(3);
const tail = new Entry(5, undefined, leaf);
const first = new Entry(7, tail, leaf);
console.log(costOf(first), costOf(undefined));
for (const value of [1.25, -0, 9007199254740991, "5", false]) {
    leaf.cost = value;
    console.log(costOf(first), Object.is(costOf(leaf), -0));
}
const events = [];
leaf.cost = { valueOf() { events.push("convert"); return 4; } };
console.log(costOf(first), events.join());
leaf.cost = 3;

const other = Object.create(null);
other.cost = 2;
other.links = [];
other.nested = leaf;
console.log(costOf(new Entry(1, other)));
const different = new Entry(11);
Object.setPrototypeOf(different, {
    get nested() { events.push("other"); return leaf; }
});
console.log(costOf(new Entry(1, different)), events.join());
const wrapped = new Proxy(leaf, {
    get(target, key, self) {
        events.push(key);
        return Reflect.get(target, key, self);
    }
});
console.log(costOf(new Entry(1, wrapped)), events.join());

const empty = new Entry(8);
delete empty.links[1];
Object.setPrototypeOf(empty.links, {
    get 1() { events.push("hole"); return leaf; }
});
console.log(costOf(new Entry(1, empty)), events.join());
const deferred = new Entry(10);
Object.defineProperty(deferred.links, "1", {
    get() { events.push("index"); this[0] = tail; return undefined; }
});
console.log(costOf(deferred), events.join());

Object.defineProperty(first, "nested", {
    configurable: true,
    get() { events.push("shadow"); return undefined; }
});
console.log(costOf(first), events.join());
delete first.nested;
const getter = Object.getOwnPropertyDescriptor(Entry.prototype, "nested").get;
Object.defineProperty(Entry.prototype, "nested", {
    get() { events.push("replace"); return this.links[1]; }
});
console.log(costOf(first), events.join());
Object.defineProperty(Entry.prototype, "nested", { get: getter });
console.log(costOf(first), events.join());
Object.defineProperty(tail, "cost", {
    get() { events.push("throw"); throw new RangeError(); }
});
try { costOf(first); } catch (e) { console.log(e.name, events.join()); }
try { costOf(new Entry(1, null)); } catch (e) { console.log(e.name); }

let visits = 0;
function count(node) {
    if (node === undefined) return 0;
    ++visits;
    return node.cost + count(node.next) + count(node.nested);
}
console.log(count(new Entry(1, leaf, leaf)), visits);
