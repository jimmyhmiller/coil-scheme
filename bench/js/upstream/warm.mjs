// Re-enter the same bundle in a fresh lexical scope. Only static imports
// live outside the function. The driver requires each iteration to print
// exactly the bytes of the unmodified program before its timing marker.
import {readFileSync,writeFileSync} from 'node:fs';
import {createRequire} from 'node:module';
const {parse}=createRequire(new URL('../../../out/js/competitors/package.json',import.meta.url))('acorn');
const [input,output,count]=process.argv.slice(2);
const code=readFileSync(input,'utf8');
const ast=parse(code,{sourceType:'module',ecmaVersion:'latest'});
const imports=[],body=[];
for (const n of ast.body) {
    if (n.type.startsWith('Export')) throw Error('warm mode needs a program with no exports');
    (n.type==='ImportDeclaration'?imports:body).push(code.slice(n.start,n.end));
}
if (code.includes('__aotHarness')) throw Error('warm driver binding collision');
writeFileSync(output, [
    ...imports,
    'function __aotHarnessTrial() {',
    '"use strict";',
    ...body,
    '}',
    'for (let __aotHarnessIndex=0; __aotHarnessIndex<'+Number(count)+'; __aotHarnessIndex++) {',
    '  const __aotHarnessStart=performance.now();',
    '  __aotHarnessTrial();',
    '  const __aotHarnessTime=performance.now()-__aotHarnessStart;',
    '  console.log("__aotHarnessTime "+__aotHarnessTime);',
    '}',
    ''
].join('\n'));
