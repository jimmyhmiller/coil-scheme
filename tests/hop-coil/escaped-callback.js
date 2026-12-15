// The outer call may use a direct entry, but the function expression's
// own name escapes via a second callback, with a full JS calling convention.
function visit(node, visitor, test) {
  if (node === undefined) return node;
  const v = visitor(node);
  return test(v) ? v : undefined;
}
function outer(n, child) {
  let state;
  for (let x of [n]) {
    x = visit(x, function recur(node) {
      if (!node.kind) return node;
      switch (node.kind) {
        case 2:
          if (!state) state = child(node);
          return state;
        default:
          return child(node, recur);
      }
    }, x => x != null);
    console.log(x.kind);
  }
}
outer({kind: 1}, (n, f) => f ? f({kind: 2}) : {kind: 3});
let saved;
function store(f) { saved = f; }
function invoke(f, v) { return f(v); }
console.log(invoke(function capture(v) {
  store(capture);
  return v * 2;
}, 3));
console.log(saved.call({}, 16), saved.length);
