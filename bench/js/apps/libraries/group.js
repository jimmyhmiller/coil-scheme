import groupBy from 'lodash-es/groupBy.js';
function prepare(i) {
  const rows=[];
  for(let j=0;j<64;j++) rows.push({id:i*64+j,region:'zone'+((i+j)%5)});
  return rows;
}
function work(rows) { return groupBy(rows, 'region'); }
function score(result) { return result.zone0.length + result.zone3[0].id; }
