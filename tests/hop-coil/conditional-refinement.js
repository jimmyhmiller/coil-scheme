'use strict';
function nonNumeric(s) {
  return typeof s === 'string' && number(s) === false;
}
function number(x) {
  return (x = Number(x)) >= 0 ? x : false;
}
function classify(value, check) {
  if (typeof value === 'object' && value !== null) return 'object';
  else if (nonNumeric(value)) return 'name';
  if (typeof check === 'boolean' && value !== undefined) return 'present';
  return typeof value;
}
function mutated(value) {
  if (typeof value === 'string' && (value = 1)) return typeof value;
}
function passedThrough(value, flag) {
  return value && typeof flag === 'string';
}
for (const value of [null, 'text', 0, '77', -1, true, undefined, {}]) {
  console.log(classify(value, 1), classify(value, true), mutated(value), passedThrough(value, ''));
}
