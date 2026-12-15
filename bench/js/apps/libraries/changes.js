import {diffLines} from 'diff';
function prepare(i) {
  const lines=[];
  for(let j=0;j<24;j++) lines.push('setting'+j+' = '+(i+j));
  const old=lines.join('\n');
  lines.splice(i%20,2,'enabled = true');
  return [old, lines.join('\n')];
}
function work(pair) { return diffLines(pair[0],pair[1]); }
function score(result) { return result.length + result[0].value.length; }
