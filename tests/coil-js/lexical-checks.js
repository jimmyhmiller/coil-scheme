// Case selection evaluates all tests in the uninitialized environment.
// Direct entry can skip the declaration, while fallthrough can execute it.
function select(n) {
  switch (n) {
    case 0: let x = 7;
    case 1: return x;
    case 2: x = 12; return x;
    case 3: return typeof x;
    case 4: return (() => x)();
    case 5: const [k] = [13]; return k;
    case 6: return k;
    case 7: class C {} return C.name;
    case 8: return C.name;
    case x: return -1;
  }
}
function separate(n) {
  switch (n) {
    case 0: const x = 11; return x;
    case 1: return x;
    default: return (() => x)();
  }
}
function check(run) {
  try { return run(); } catch (err) { return err.name; }
}
for (let i = 0; i <= 9; i++) console.log(i, check(() => select(i)), check(() => separate(i)));

function hoisted() {
  const before = check(read);
  const [left, right = () => left] = [15];
  function read() { return left; }
  return [before, read(), right(), (() => left)()].join(',');
}
function before() {
  const run = () => k;
  const value = check(run);
  let k = 23;
  return value + ',' + run();
}
function defaults(a = () => b, b = a()) { return b; }
function defaultsInBinding() { const {a = () => b, b = a()} = {}; return b; }
function head() { for (let x of [() => x]) return x(); }
console.log(hoisted(), before(), check(defaults), check(defaultsInBinding), check(head));

async function resumed(n) {
  switch (n) {
    case 0: await 0; return (() => k)();
    case 1: let {k} = {k:19}; await 0; return k;
    case 2: return k;
  }
}
function* steps(n) {
  switch (n) {
    case 0: yield 0; return z;
    case 1: const [z] = [3]; yield 1; return z;
  }
}
for (let i = 0; i < 2; i++) {
  const g = steps(i);
  console.log(g.next().value, check(() => g.next().value));
}
Promise.all([0,1,2].map(n => resumed(n).catch(e => e.name)))
  .then(xs => console.log(xs.join(',')));
