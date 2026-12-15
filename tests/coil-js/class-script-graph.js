class Counter {
  #x = 1;
  get #value() { return this.#x; }
  set #value(v) { this.#x = v; }
  run(n) { return this.#value += n; }
}
const counter = new Counter();
console.log(counter.run(1));
import("./fixtures/shared-counter.mjs").then(m => {
  console.log(counter.run(2), m.value);
});
