// A fast string case conversion must not overwrite a caller's live iterator
// when the result aliases its argument.
function capitalize(key) {
  return typeof key === 'symbol' ? 'Symbol' + String(key).slice(7, -1) :
    key[0].toUpperCase() + key.slice(1);
}
function names(object) {
  const result = [];
  for (const key of Reflect.ownKeys(object)) {
    result.push(capitalize(key));
  }
  return result;
}
console.log(names(JSON).join(','));
console.log(names({ ABC: 1, xyz: 2, Apple: 3, [Symbol('id')]: true }).join(','));
console.log(escape('λ\ud800é+ /'), unescape('%u2603%ef%'));
