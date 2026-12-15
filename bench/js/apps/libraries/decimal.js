import Big from 'big.js';
function prepare(i) { return (120+i)+'.99'; }
function work(price) { return new Big(price).times('0.85').times('1.0825').toFixed(2); }
function score(result) { return result.length + result.charCodeAt(2); }
