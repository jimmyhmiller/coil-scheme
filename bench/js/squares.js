"use strict";

function sumSquares(a, rounds) {
   let sum = 0.0;
   for (let r = 0; r < rounds; r++) {
      for (let i = 0; i < a.length; i++) {
         const x = a[i];
         sum += x * x;
      }
   }
   return sum;
}

const a = new Array(65536);
for (let i = 0; i < a.length; i++) a[i] = (i % 64) + 0.5;
console.log(sumSquares(a, 1024));
