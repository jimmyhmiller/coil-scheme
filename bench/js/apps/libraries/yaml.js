import {load} from 'js-yaml';
function prepare(i) {
  return 'service: api-'+i+'\nport: '+(8000+i)+'\nenabled: true\nregions:\n  - east\n  - west\nlimits:\n  cpu: 2\n  memory: 512\n';
}
function work(doc) { return load(doc); }
function score(result) { return result.port + result.limits.memory; }
