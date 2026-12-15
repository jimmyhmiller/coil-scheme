'use strict';
function attach(owner, emit, value) {
  emit(function forward(extra) { return [owner.id, this.id, value, extra].join(':'); });
}
function dispatch(value) {
  const results = [];
  attach(this, callback => results.push(callback.call({id: 'inner'}, 2)), value);
  return results[0];
}
const obj = { id: 'outer', dispatch };
console.log(obj.dispatch(3));
console.log(obj.dispatch.call({id:'other'},4));
