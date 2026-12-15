function read(value) { return value.tag; }
function inspect(x) { const a = x.tag, b = x.extra; return [a, b, x.tag].join(':'); }
function record(tag, extra) { this.tag = tag; this.extra = extra; }
const far = { tag: 'far' };
const proto = Object.create(far);
const orphan = Object.create(null), parent = Object.create(null);
let gets = 0;
const late = { get tag() { return ++gets; } };
const values = [
  new record('a', 1), {extra: 2, tag: 'b'}, {p: 1, tag: 'c', extra: 2},
  Object.create(proto), Object.create(parent), Object.create({tag: 'near'}),
  Object.create(late), late, orphan, 'abc'
];
for (let i = 0; i < 48; i++) {
  const row = {['prop' + i]: 0, tag: i};
  if (i % 3 === 0) for (let j = 0; j < 24; j++) row['field'+j] = j;
  values.push(row);
}
function check() {
  let list = [];
  for (let i = 0; i < values.length; i++) {
    const x = values[i];
    list.push(read(x), inspect(x));
  }
  console.log(list.join('|'));
}
String.prototype.tag = 'word';
check(); check();
Object.defineProperty(far, 'tag', {get() { return this === values[3] ? 'receiver' : 'error'; }});
parent.tag = 'added';
Object.setPrototypeOf(values[5], null);
values[1].tag = 'updated';
delete values[10].tag;
String.prototype.tag = 'text';
check(); check();
delete String.prototype.tag;
check();
console.log(gets);
