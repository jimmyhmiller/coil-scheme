// Resumption of a delegated async yield awaits a return argument before
// looking up the delegate method. Rejection is a throw at the yield.
async function drive(fail, missing, queued) {
  const log = [];
  const input = {
    [Symbol.asyncIterator]() { return this; },
    next() { return { value:1, done:false }; },
    get return() {
      log.push("lookup");
      if (!missing) return function (value) {
        log.push("got:" + value);
        return { done:true, value:value + 1 };
      };
    },
    throw(reason) {
      log.push("throw:" + reason);
      return { done:true, value:7 };
    },
  };
  async function* generator() { const x = yield* input; return x + 2; }
  const g = generator();
  const first = g.next();
  if (!queued) await first;
  const last = g.return({
    get then() {
      log.push("resolve");
      return (ok, bad) => fail ? bad("bad") : ok(40);
    }
  });
  const actual = [(await first).value, (await last).value, ...log].join(' ');
  const expected = fail ? '1 9 resolve throw:bad' :
    missing ? '1 40 resolve lookup' : '1 41 resolve lookup got:40';
  if (actual !== expected) throw Error('wrong resumption ' + actual);
}
(async () => {
  for (const queued of [true, false]) {
    await drive(false, false, queued);
    await drive(false, true, queued);
    await drive(true, false, queued);
  }
  console.log('pass');
})();
