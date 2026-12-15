const iter = {
  async return() { return 7; },
  async *delete() { yield 3; },
  async default(x) { return x; },
};
console.log(Object.keys(iter).join(','));
Promise.all([iter.return(), iter.delete().next(), iter.default(9)]).then(values => {
  console.log(values[0], values[1].value, values[2]);
});
