#!/usr/bin/env python3
"""Run the shared JS regressions through the native Coil frontend and Scheme AOT."""
import argparse
from concurrent.futures import ThreadPoolExecutor, as_completed
from pathlib import Path
import os
import sys
import subprocess
import tempfile
import json
import time

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'tools'))
import js_toolchain


def run(cmd, folder, stage, timeout, env=None):
    start = time.monotonic()
    result = subprocess.run(cmd, capture_output=True, cwd=ROOT, timeout=timeout, env=env)
    (folder / (stage + '.out')).write_bytes(result.stdout)
    (folder / (stage + '.err')).write_bytes(result.stderr)
    if result.returncode:
        detail = (result.stderr or result.stdout).decode(errors='replace').strip()
        raise RuntimeError(f'exit {result.returncode} {detail[:500]}')
    return time.monotonic() - start, (result.stdout, result.stderr)


def check(file, work, options):
    row = {'name': file.stem}
    folder = work / file.stem
    folder.mkdir()
    binary = folder / 'program'
    flags = ['--no-opt'] if options.no_opt else []
    if options.compact:
        flags.append('--compact')
    try:
        stage = 'frontend'
        row['frontend_s'], _ = run([options.compiler, *flags, file], folder, stage, options.timeout)
        if options.frontend_only:
            return row
        stage = 'scheme'
        codegen = ['--compact'] if options.compact else []
        row['scheme_s'], _ = run([js_toolchain.driver(options.tool_env, 'scheme-aot'), '--with-coil-js', *codegen, folder / 'frontend.out',
                                  '-o', binary], folder, stage, options.timeout, options.tool_env)
        stage = 'reference'
        if options.standard:
            # Independent assertions for standard behavior that is missing
            # or differs in the installed Node. An exception, diagnostic,
            # or missing success marker fails the test.
            reference = (b'pass\n', b'')
            row['reference'] = 'standard'
        else:
            _, reference = run(['node', '--disable-warning=MODULE_TYPELESS_PACKAGE_JSON', file],
                               folder, stage, options.timeout)
            row['reference'] = 'node'
        for stage in (['native', 'stress'] if options.stress else ['native']):
            env = os.environ.copy()
            if stage == 'stress':
                env['SCHEME_GC_STRESS'] = '1'
            row[stage+'_s'], got = run([binary, file], folder, stage, options.timeout, env)
            for stream, received, expected in zip(('stdout', 'stderr'), got, reference):
                if received != expected:
                    i = next((i for i, (a,b) in enumerate(zip(received, expected)) if a != b),
                             min(len(received), len(expected)))
                    raise RuntimeError(f'{stream} byte {i} expected {expected[i:i+90]!r}, got {received[i:i+90]!r}')
        if not options.keep:
            binary.unlink()
    except (OSError, RuntimeError, subprocess.TimeoutExpired) as exc:
        row.update(stage=stage, error=str(exc))
    return row


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('files', nargs='*', type=Path)
    p.add_argument('--jobs', type=int, default=3)
    p.add_argument('--timeout', type=int, default=90)
    p.add_argument('--compiler', type=Path, help='use an existing frontend binary')
    p.add_argument('--keep', action='store_true', help='retain passing binaries')
    p.add_argument('--no-opt', action='store_true')
    p.add_argument('--stress', action='store_true')
    p.add_argument('--compact', action='store_true', help='test compact native code generation')
    p.add_argument('--standard', action='store_true',
                   help='run standalone assertions from tests/coil-js-spec instead of comparing to Node')
    p.add_argument('--frontend-only', action='store_true')
    p.add_argument('--json', type=Path)
    opts = p.parse_args()
    folders = ('coil-js-spec',) if opts.standard else ('hop-coil', 'coil-js')
    files = sorted(f.resolve() for f in opts.files) or sorted(
        f for folder in folders for f in (ROOT/'tests'/folder).glob('*.js'))
    if not files or len(set(f.stem for f in files)) != len(files):
        p.error('expected unique JS tests')
    location = ROOT / 'out/js/coil-frontend'
    location.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix='tests-', dir=location))
    opts.tool_env, hashes = js_toolchain.prepare(work, compiler=opts.compiler, translate_only=opts.frontend_only)
    opts.compiler = work/'toolchain/coil-js'
    (work/'toolchain.json').write_text(json.dumps(hashes, indent=2) + '\n')
    print(f'{len(files)} cases in {work}', flush=True)
    target = opts.json or work / 'results.json'
    results = []
    with ThreadPoolExecutor(opts.jobs) as pool:
        futures = [pool.submit(check, file, work, opts) for file in files]
        for f in as_completed(futures):
            r = f.result()
            results.append(r)
            print(len(results), r['name'], r.get('stage', 'ok'),
                  r.get('error', '').replace('\n',' ')[:230], flush=True)
            target.write_text(json.dumps(results, indent=2) + '\n')
    passed = sum('error' not in r for r in results)
    print(f'{passed} of {len(files)} passed')
    return 0 if passed == len(files) else 1


if __name__ == '__main__':
    raise SystemExit(main())
