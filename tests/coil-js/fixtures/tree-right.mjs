import { even } from './tree-left.mjs';
export function odd(n) {
  return n ? even(n - 1) : false;
}
export const ignored = () => /unused-module-pattern/;
console.log('right');
