function grid() {
  return [{a:1,b:"a"}, {a:2,b:false}, {a:3,b:null}, {a:"\uD801",b:-2}, {a:5,b:2},
    {a:6,b:3}, {a:7,b:"hi"}, {a:8,b:6}, {a:9,b:7}, {a:10,b:8},
    {a:11,b:0}, {a:12,b:1}, {a:13,b:3}, {a:14,b:4}, {a:15,b:5}, {a:16,b:true}];
}
const x = grid(), y = grid();
x[0].b = 'other';
delete x[1].a;
x.length = 4;
console.log(x !== y, x[2] !== y[2], JSON.stringify(x), JSON.stringify(y));
const pairs = [[1,2],[3,4],[5,6],[5,6],[5,6],[7,8],[7,8],[9,10],
               [1,2],[3,4],[5,6],[5,6],[5,6],[7,8],[7,8],[9,10]];
pairs[2].push(1);
console.log(pairs[2] !== pairs[3], pairs.join(':'));
function unit() { return [1, true, false, null, -1, "", "0", "[]", "❤", "\n", "a",
  0, 9, 1_234, 123456789012345, "end"]; }
const a = unit();
a.pop();
console.log(a.length, JSON.stringify(unit()));
const more = [1,2,3,4,5,6,7,8,,10,11,12,13,14,-0,1.5];
console.log(more.length, 8 in more, 1/more[14], more[15]);
const order = [];
function entry(n) { order.push(n); return n * n; }
console.log([0,1,2,3,4,5,6,7,8,9,10,11,12,13,entry(1),entry(2)].join(), order.join());
