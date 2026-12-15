'use strict';
function make(seed) {
  return class C {
    #one; #two;
    static #a; static #b;
    before = [#one in this, #two in this, #three in this];
    static during = [#a in C, #b in C, #c in C];
    #three;
    #value = seed;
    #inc() { return ++this.#value; }
    get #next() { return this.#inc(); }
    static #c;
    static {
      this.#c = 'c';
      this.#b = 'b';
    }
    static state() { return [this.#a, this.#b, this.#c]; }
    static has(x) { return #one in x; }
    read() { return [this.#one, this.#two, this.#three, this.#next, this.#value]; }
    set(v) { this.#two = v; return eval('this.#two + this.#next'); }
  };
}
const A = make(2);
const B = make(8);
const x = new A();
const y = new B();
console.log(JSON.stringify([x.before, A.during, B.state(), A.has(x), B.has(x), x.read(), y.read()]));
console.log(x.set(11), y.set(13), JSON.stringify(x.read()));
try { A.prototype.read.call(y); } catch (e) { console.log(e.name); }
class Stamp extends class { constructor(obj) { return obj; } } {
  #a; #b;
  static branded(o) { return #a in o && #b in o; }
}
const v = {};
new Stamp(v);
console.log(Stamp.branded(v));
try { new Stamp(v); } catch (e) { console.log(e.name); }
