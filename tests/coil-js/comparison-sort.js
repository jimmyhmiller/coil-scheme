const byScore = (a, b) => a.score - b.score || b.level - a.level;
function sort(list) {
  const ordered = list.sort((a, b) => a.score - b.score || b.level - a.level);
  console.log(ordered === list, ordered.map(item => item?.id ?? 'undefined').join());
}
function entry(id, score, level) { return { id, score, level }; }
const a = entry('a', 4, 3), b = entry('b', 4, 4), c = entry('c', 4, 3);
sort([a, b, c, entry('y', -4, 5), entry('z', null, 8)]);
sort([a, c, b, entry('x', 7, 8)]);
sort([a, c, b, entry('x', NaN, 8)]);
sort([, c, undefined, b, a]);
let calls = 0;
const special = { id: 'd', get score() { calls++; return 1; }, level: 1 };
sort([a, special]);
console.log(calls);
let custom = [c, b, a];
custom.sort = function(cmp) {
  console.log(this === custom, cmp(a, b), byScore(c, a));
  return this;
};
sort(custom);
