'use strict';
async function init(x) {
  const first = await x;
  const { a, b } = await Promise.resolve({ a: first + 10, b: first + 2 });
  const sum = a + b;
  try { first = await Promise.resolve(99); }
  catch (e) { console.log(e.name); }
  return [first, a, b, sum];
}
function* values() {
  const name = yield 'start';
  const later = yield name + '!';
  return name + later;
}
const g = values();
console.log(g.next().value, g.next('js').value, g.next('!').value);
init(7).then(xs => console.log(xs.join(',')));
