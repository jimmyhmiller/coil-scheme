// An initializer in an outer lexical scope can occur between two groups
// of locals. Capturing the result must preserve both scope and order.
function run(check, read, convert) {
  var trace = [];
  function resolve(location) {
    const existing = check(location);
    if (existing) return existing;
    const file = read(location);
    const specifier = read(location) ? convert(location) : convert(file);
    const mode = specifier && check(specifier) ? read(file, specifier) : convert(file);
    const next = read(specifier);
    return suggest(next);

    function suggest(value) { return mode === 12 ? value : convert(value); }
  }
  return resolve('test');
}
for (const value of [0, 11, 13]) {
  const calls = [];
  const read = (x) => (calls.push(x), value);
  console.log(run(() => false, read, x => x + 1), calls.join(','));
}
