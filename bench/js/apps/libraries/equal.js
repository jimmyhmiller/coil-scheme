import equal from 'fast-deep-equal';
function prepare(i) {
  const left = {id:i, meta:{name:'item '+i, tags:['a','b','c']}, lines:[{qty:1},{qty:i+2}]};
  const right = JSON.parse(JSON.stringify(left));
  if (i%3===0) right.lines[1].qty++;
  return [left, right];
}
function work(pair) { return equal(pair[0], pair[1]); }
function score(result) { return result ? 1 : 0; }
