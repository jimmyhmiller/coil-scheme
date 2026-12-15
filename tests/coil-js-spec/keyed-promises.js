// Promise allKeyed/allSettledKeyed, including observable enumeration order.
function check(condition) {
  if (!condition) throw new Error('keyed promise assertion failed');
}
async function run() {
  const token = Symbol('s');
  const {promise, resolve} = Promise.withResolvers();
  const events = [];
  const target = Object.create({ inherited: 10 });
  Object.defineProperties(target, {
    first: {enumerable: true, get() { delete this.removed; return promise; }},
    removed: {value: 99, enumerable: true, configurable: true},
    ['__proto__']: {value: 2, enumerable: true},
    hidden: {get() { throw Error('hidden property read'); }},
    [token]: {value: Promise.resolve(3), enumerable: true},
  });
  const all = Promise.allKeyed(new Proxy(target, {
    ownKeys(t) { events.push('keys'); return Reflect.ownKeys(t); },
    getOwnPropertyDescriptor(t,k) {
      events.push('desc:' + String(k)); return Reflect.getOwnPropertyDescriptor(t,k);
    },
    get(t,k) { events.push('get:' + String(k)); return t[k]; },
  }));
  check(events.join(' ') === 'keys desc:first get:first desc:removed desc:__proto__ get:__proto__ desc:hidden desc:Symbol(s) get:Symbol(s)');
  resolve(1);
  const result = await all;
  check(Object.getPrototypeOf(result) === null && result.first === 1);
  check(result.__proto__ === 2 && result[token] === 3);
  check(Reflect.ownKeys(result).map(String).join() === 'first,__proto__,Symbol(s)');
  const settled = await Promise.allSettledKeyed({
    bad: Promise.reject(4), good: { then(accept,reject) { accept(5); reject(6); } },
  });
  check(settled.bad.status === 'rejected' && settled.bad.reason === 4);
  check(settled.good.status === 'fulfilled' && settled.good.value === 5);
  console.log('pass');
}
run();
