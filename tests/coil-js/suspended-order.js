const events = [];
const key = {toString() { events.push("key"); return "k"; }};
const src = {get value() { events.push("spread"); return 3; }};
const receiver = {
  id: "receiver",
  call(x, y) { return [this.id, x, y].join("-"); },
  tag(parts, x) { return [this.id, parts.raw[0], x].join("-"); },
};
function* compute() {
  const a = {
    [yield 1]: yield 2, ...src,
    [yield 3](z) { return this.value + z; },
    get [yield 4]() { return this.k; },
    [yield 5]: function () {},
  };
  const x = `a${yield 6}b${yield 7}c`;
  const y = receiver.tag`t${yield 8}`;
  const skipped = null?.[yield "skip"]?.(yield "skip").next;
  const call = receiver?.[yield 9]?.(yield 10, ...(yield 11));
  const deleted = delete receiver?.[yield 12];
  return [a.k, a.f(1), a.g, a.name.name, x, y, skipped, call, deleted].join("|");
}
const it = compute();
for (const v of [undefined, key, 42, "f", "g", "name", key, "s", 9, "call", "a", ["b"], "id"]) {
  const r = it.next(v);
  console.log(r.value, r.done, events.join(","));
}

function* enclosing() {
  try {
    for ([src[yield "key"]] of [[4]]) yield "body";
  } finally {
    events.push("finally");
  }
}
const sub = enclosing();
console.log(sub.next().value, sub.return(1).value, events.join(","));
