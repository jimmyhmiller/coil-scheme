function follow(list, index, count) {
  let sum = 0;
  for (let i = 0; i < count; i++) {
    const t = list[index];
    list[index] = list[t];
    list[t] = index;
    index = t;
    sum = (sum + index) | 0;
  }
  return [sum, index, list.join(), list.undefined].join(":");
}
for (const a of [[1, 2, 3, 0], [0], [2, , 0], [7, 0], [-1, 0], [1.5, 2], [0, "1"]]) {
  console.log(follow(a, 0, 12));
}
console.log(follow([1, 2, 0], 4, 5));
console.log(follow([], 0, 0));
console.log(follow(Object.freeze([1, 2, 0]), 1, 2));
let reads = 0;
const access = [1, 2, 0];
Object.defineProperty(access, 2, {get() { ++reads; return 1; }});
console.log(follow(access, 0, 7), reads);
function change(list, where) {
  let cursor = 0;
  for (let i = 0; i < 3; i++) {
    const t = list[cursor];
    list[t] = where;
    cursor = t;
  }
  return [cursor, list.join(), list.undefined].join(":");
}
console.log(change([1, 0], 41), change([1, 0], 1));
