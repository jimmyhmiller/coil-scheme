import stringify from 'fast-json-stable-stringify';
function prepare(i) {
  return {user:{name:'person '+i, active:i%2===0}, id:i, flags:['a','b'], details:{region:'us', n:10*i}};
}
function work(value) { return stringify(value); }
function score(result) { return result.length; }
