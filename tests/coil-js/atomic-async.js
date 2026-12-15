const words = new Int32Array(new SharedArrayBuffer(8));
const mismatch = Atomics.waitAsync(words, 0, 1);
const immediate = Atomics.waitAsync(words, 0, 0, 0);
console.log(mismatch.async, mismatch.value, immediate.async, immediate.value);
const first = Atomics.waitAsync(words, 1, 0);
const second = Atomics.waitAsync(new Int32Array(words.buffer, 4, 1), 0, 0);
console.log(first.async, second.async, Atomics.notify(words, 1, 1));
console.log(Atomics.notify(words, 0), Atomics.notify(words, 1), Atomics.notify(words, 1));
Promise.all([first.value, second.value]).then(results => console.log(results.join()));
