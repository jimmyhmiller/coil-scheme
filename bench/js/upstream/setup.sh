#!/bin/bash
# Fetch the two benchmark repositories without applying any source patches.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
work=$root/out/js
mkdir -p "$work"/{upstream,competitors}
cd "$here"
node - <<'JS'
const fs = require('node:fs');
const path = require('node:path');
const {execFileSync} = require('node:child_process');
const work = path.resolve('../../../out/js/upstream');
for (const [suite, {repo, revision}] of Object.entries(require('./suites.json'))) {
    const dir = path.join(work, suite);
    const git = (...args) => execFileSync('git', ['-C', dir, ...args], {encoding:'utf8'}).trim();
    if (!fs.existsSync(dir)) {
        fs.mkdirSync(dir);
        git('init', '-q');
        git('fetch', '--depth=1', 'https://github.com/' + repo + '.git', revision);
        git('checkout', '--detach', 'FETCH_HEAD');
    }
    if (git('rev-parse', 'HEAD') !== revision || git('status', '--porcelain')) {
        throw Error('expected a clean checkout of ' + revision + ' at ' + dir);
    }
}
// Use the project's own JS implementations of the thread APIs on Node
// and in the bundle. Only ignored dependency links are added.
const packages = path.join(work, 'scriptc/node_modules/@scriptc');
fs.mkdirSync(packages, {recursive:true});
for (const name of ['threads', 'experimental', 'types']) {
    const dest = path.join(packages, name);
    const src = path.join(work, 'scriptc/packages', name);
    if (!fs.existsSync(dest)) fs.symlinkSync(path.relative(packages, src), dest);
    if (fs.realpathSync(dest) !== src) throw Error('unexpected package ' + dest);
}
JS
cp package.json package-lock.json "$work/competitors/"
(
    cd "$work/competitors"
    npm ci --ignore-scripts --no-audit --no-fund
    node node_modules/scriptc/scripts/install-native.mjs
    node_modules/.bin/scriptc --version
    node_modules/.bin/esbuild --version
)
if [[ ! -x "$work/hop/bin/hopc" ]]; then
    "$root/bench/js/setup.sh"
else
    for patch in "$root"/src/hopc/*.patch; do
        if ! git -C "$work/hop" apply --reverse --check "$patch" 2>/dev/null; then
            "$root/bench/js/setup.sh"
            break
        fi
    done
fi
make -s -C "$root" -j8 js-aot
