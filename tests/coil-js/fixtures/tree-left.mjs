import { odd } from './tree-right.mjs';
export let visits = 0;
export function even(n) {
  visits++;
  return n ? odd(n - 1) : true;
}
export function unused() {
  return 'unused-module-export' + new Date(0).getTime();
}
const initialize = console.log('left');
