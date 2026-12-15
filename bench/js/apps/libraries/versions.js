import satisfies from 'semver/functions/satisfies.js';
function prepare(i) { return (i%4)+'.'+(i%15)+'.'+i+(i%9===0?'-rc.1':''); }
function work(version) { return satisfies(version, '^1.2.3 || >=2.1.0 <3'); }
function score(result) { return result ? 1 : 0; }
