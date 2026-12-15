import {marked} from 'marked';
function prepare(i) {
  return '# Release '+i+'\n\nSee **changes** for [issue '+i+'](/issues/'+i+').\n\n- fixed bugs\n- added tests\n\n`npm install`\n';
}
function work(doc) { return marked.parse(doc); }
function score(result) { return result.length; }
