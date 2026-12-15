// Reuse the pinned benchmark's own data generators and server driver.
// These functions live in a CLI module that unconditionally runs an entire
// build. Extract complete declarations by syntax, without editing upstream.
import {readFileSync, writeFileSync} from 'node:fs';
import {spawn} from 'node:child_process';
import {createRequire} from 'node:module';
import {join} from 'node:path';
import {fileURLToPath, pathToFileURL} from 'node:url';

const out = fileURLToPath(new URL('../../../out/js/', import.meta.url));
const {parse} = createRequire(join(out,'competitors/package.json'))('acorn');
const root = join(out, 'upstream/scriptc');
const suiteRoot = join(root, 'benchmarks/runtime');
const {readWorkloads,workloadCategory} = await import(pathToFileURL(join(suiteRoot,'workloads.mjs')));
const workloads = readWorkloads(suiteRoot);
const [mode,work,...args] = process.argv.slice(2);
const code = readFileSync(join(root,'scripts/bench-runtime.mjs'),'utf8');
const ast = parse(code,{ecmaVersion:'latest',sourceType:'module'});
function load(names, bindings) {
    const functions = names.map(name => {
        const declaration = ast.body.find(n => n.type === 'FunctionDeclaration' && n.id.name === name);
        if (!declaration) throw Error('missing upstream function ' + name);
        return code.slice(declaration.start,declaration.end);
    });
    return Function(...Object.keys(bindings),
        '"use strict";\n' + functions.join('\n') + '\nreturn {' + names.join(',') + '}')(...Object.values(bindings));
}
if (mode === 'prepare') {
    const {generateInput} = load(['generateInput','deployManifest','makeRandom'],{writeFileSync,work,join});
    const inputs = new Map();
    const cases = [];
    for (const w of workloads) {
        if (args.length && !args.includes(w.name)) continue;
        if (w.input && !inputs.has(w.input)) inputs.set(w.input,generateInput(w.input));
        cases.push({...w, category:workloadCategory(w),entry:join(suiteRoot,w.entry),
            args:w.args.map(a => a === '{input}' ? inputs.get(w.input) : a)});
    }
    console.log(JSON.stringify(cases));
} else if (mode === 'server') {
    const [name,ms,cmd,...argv] = args;
    const {runServer,serverFailure} = load(['runServer','serverFailure'],
        {spawn,join,suiteRoot,timeoutMs:Number(ms)});
    const session = await runServer(cmd,argv,workloads.find(w => w.name === name));
    console.log(JSON.stringify({...session, failure:serverFailure(session)}));
} else throw Error('unknown mode ' + mode);
