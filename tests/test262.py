#!/usr/bin/env python3
"""Run the original Test262 scripts and harness through a JS frontend and Scheme AOT."""
import argparse
from concurrent.futures import ThreadPoolExecutor, as_completed
import json
import os
from pathlib import Path
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import traceback
import time

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'tools'))
import js_toolchain
OUT = ROOT / 'out/js'
PIN = 'd86b2294eb0a17eaa281ff12c73c473ec864c72f'
UPSTREAM = OUT / 'upstream/test262'
DEFAULT = ('built-ins/TypedArray/prototype/at', 'built-ins/TypedArray/prototype/length',
           'language/expressions/addition', 'language/expressions/multiplication')


def checkout():
    if not UPSTREAM.exists():
        UPSTREAM.mkdir(parents=True)
        subprocess.run(['git', 'init', '-q', UPSTREAM], check=True)
        subprocess.run(['git', 'fetch', '--depth=1', 'https://github.com/tc39/test262.git', PIN],
                       cwd=UPSTREAM, check=True)
        subprocess.run(['git', 'checkout', '-q', '--detach', PIN], cwd=UPSTREAM, check=True)
    def git(*args):
        return subprocess.check_output(['git', *args], cwd=UPSTREAM, text=True).strip()
    if git('rev-parse', 'HEAD') != PIN or git('status', '--porcelain'):
        raise SystemExit(f'Expected a clean Test262 checkout at {PIN} in {UPSTREAM}')
    # Use the same revision's metadata reader, including its YAML parser.
    sys.path.insert(0, str(UPSTREAM / 'tools/packaging'))
    from parseTestRecord import parseTestRecord
    return parseTestRecord


def tests(paths, read):
    base = UPSTREAM / 'test'
    files = set()
    for name in paths:
        target = (base / name).resolve()
        if not target.is_relative_to(base) or not target.exists():
            raise SystemExit(f'No such upstream test path {name}')
        files.update(target.rglob('*.js') if target.is_dir() else [target])
    for path in sorted(files):
        if path.name.endswith('_FIXTURE.js'):
            continue
        name = str(path.relative_to(base))
        record = read(path.read_bytes().decode(), name)
        flags = set(record.get('flags', []))
        if 'module' in flags:
            modes = ('module',)
        elif 'raw' in flags:
            modes = ('raw',)
        elif 'onlyStrict' in flags:
            modes = ('strict',)
        elif 'noStrict' in flags:
            modes = ('sloppy',)
        else:
            modes = ('sloppy', 'strict')
        for mode in modes:
            yield dict(name=name, mode=mode, async_test='async' in flags,
                       can_block='CanBlockIsFalse' not in flags,
                       includes=record.get('includes', []), features=record.get('features', []),
                       negative=record.get('negative'))


def source(case, harness_only=False):
    original = (UPSTREAM / 'test' / case['name']).read_bytes()
    if case['mode'] == 'raw':
        return original
    parts = [b'"use strict";'] if case['mode'] == 'strict' and not harness_only else []
    harness = ['sta.js', 'assert.js', *case['includes']]
    # Test262 also exposes print to ordinary synchronous scripts.
    if case['async_test'] or b'print' in original:
        parts.append(b'function print(message) { console.log(message); }')
    if case['async_test']:
        harness.append('doneprintHandle.js')
    for helper in harness:
        parts.append((UPSTREAM / 'harness' / helper).read_bytes())
    if not harness_only:
        parts.append(original)
    return b'\n'.join(parts)


def original_source(case):
    source = (UPSTREAM / 'test' / case['name']).read_bytes()
    if case['mode'] != 'strict':
        return source
    # Preserve a leading hashbang, including its original line terminator.
    end = re.search(rb'\r\n|[\r\n]|\xe2\x80[\xa8\xa9]', source) if source.startswith(b'#!') else None
    if source.startswith(b'#!') and end is None:
        return source + b'\n"use strict";\n'
    offset = end.end() if end else 0
    return source[:offset] + b'"use strict";\n' + source[offset:]


def invoke(command, work, timeout, stress=False, rejections=None, source_url=None, tool_env=None,
           can_block=True):
    env = dict(tool_env or os.environ, SCHEME_JS_TEST262="1")
    env['SCHEME_JS_CAN_BLOCK'] = '1' if can_block else '0'
    if source_url:
        env['HOP_COIL_SOURCE_URL'] = source_url
    if rejections:
        env['SCHEME_JS_UNHANDLED_REJECTIONS'] = rejections
    if stress:
        env['SCHEME_GC_STRESS'] = '1'
    process = subprocess.Popen(command, cwd=work, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                               stderr=subprocess.PIPE, env=env, start_new_session=True)
    try:
        out, err = process.communicate(timeout=timeout)
    except subprocess.TimeoutExpired:
        try:
            os.killpg(process.pid, signal.SIGKILL)
        except ProcessLookupError:
            pass
        process.communicate()
        raise TimeoutError from None
    return process.returncode, out.decode(errors='replace'), err.decode(errors='replace')


def diagnostic(text):
    lines = text.strip().splitlines()
    return next((line for line in lines if line.startswith(('Uncaught ', 'Error:', 'TypeError:', 'RangeError:', 'ReferenceError:', 'SyntaxError:', '*** ERROR:', 'JavaScript:'))),
                lines[-1] if lines else '')[:320]


def check(case, options, folder):
    negative = case['negative'] or {}
    phase = negative.get('phase')
    if phase not in (None, 'parse', 'early', 'resolution', 'runtime'):
        return 'unsupported', 'negative phase ' + str(phase)
    with tempfile.TemporaryDirectory(dir=folder) as tmp:
        work = Path(tmp)
        if options.frontend_only:
            # Translate the actual source in its own syntactic context.
            # The harness is not executed, so adding it would only mask
            # directives and create extraneous declarations.
            (work / 'test.js').write_bytes(original_source(case))
            goal = '--module' if case['mode'] == 'module' else '--script'
            args = [goal, '--source-name', UPSTREAM / 'test' / case['name'], 'test.js']
        elif options.frontend == 'coil-js' and case['mode'] != 'raw':
            # Run the harness as a separate script. Concatenation changes
            # directive prologues, hashbang placement and the strictness of
            # harness functions. Use the original path for module resolution.
            (work / 'harness.js').write_bytes(source(case, harness_only=True))
            (work / 'test.js').write_bytes(original_source(case))
            goal = '--module' if case['mode'] == 'module' else '--script'
            args = [goal, '--prelude', 'harness.js', '--source-name',
                    UPSTREAM / 'test' / case['name'], 'test.js']
        elif case['mode'] == 'module':
            # The fixture graph may import the test itself. Keep the original
            # URL and initialize the harness in a separate global script.
            (work / 'harness.js').write_bytes(source(case, harness_only=True))
            args = ['--module', '--prelude', 'harness.js', UPSTREAM / 'test' / case['name']]
        else:
            (work / 'test.js').write_bytes(source(case))
            origin = ['--source-name', UPSTREAM / 'test' / case['name']] if options.frontend == 'coil-js' else []
            args = ['--script', *origin, 'test.js']
        try:
            if options.compact:
                args.insert(0, '--compact')
            command = ([folder/'toolchain/coil-js', *args] if options.frontend_only
                       else [js_toolchain.driver(options.tool_env, options.frontend), *args, '-o', 'program'])
            status, out, err = invoke(command,
                                      work, options.build_timeout,
                                      tool_env=options.tool_env,
                                      source_url=(UPSTREAM / 'test' / case['name']).as_uri())
        except TimeoutError:
            return 'build-timeout', ''
        if phase == 'resolution':
            prefix = r'^.*:\d+:\d+: ' if options.frontend == 'coil-js' else r'^hop-coil: '
            pattern = prefix + r'resolution ' + re.escape(negative['type']) + ':'
            if status == 1 and re.search(pattern, err, re.M):
                return 'pass', ''
            return 'negative-build', diagnostic(err) if status else 'expected resolution error'
        if phase in ('parse', 'early'):
            # A linker error, unsupported Scheme expression, or crash
            # must never count as a negative syntax test passing.
            if (status > 0 and negative.get('type') == 'SyntaxError' and
                    re.search(r'(?im)^(?:.*:\d+:\d+: SyntaxError:|hop-coil: SyntaxError:|\*\*\* ERROR:.*(?:SyntaxError|Parse error))', err)):
                return 'pass', ''
            return 'negative-build', diagnostic(err) if status else 'expected syntax error'
        if status:
            return 'build', f'{status} {diagnostic(err or out)}'
        if options.frontend_only:
            return 'translated', ''
        if not (work / 'program').is_file():
            return 'build', 'compiler returned success without writing an executable: ' + diagnostic(err or out)
        for stress in ([False, True] if options.stress else [False]):
            tag = 'stress' if stress else 'runtime'
            try:
                status, out, err = invoke(['./program'], work, options.timeout, stress, options.rejections,
                                          can_block=case['can_block'])
            except TimeoutError:
                return tag + '-timeout', ''
            warnings = err.splitlines().count('Unhandled promise rejection')
            if warnings:
                case.setdefault('unhandled_rejections', {})[tag] = warnings
            if phase == 'runtime':
                expected = negative['type']
                if status != 1 or not re.search(r'^Uncaught ' + re.escape(expected) + r'(?::|$)', err, re.M):
                    return tag, f'expected {expected}, got {status} {diagnostic(err)}'
            elif status:
                return tag, f'{status} {diagnostic(err or out)}'
            if case['async_test'] and (out.splitlines().count('Test262:AsyncTestComplete') != 1 or
                                       'Test262:AsyncTestFailure:' in out):
                return tag, 'missing or failed $DONE ' + diagnostic(out)
    return 'pass', ''


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--frontend', choices=js_toolchain.FRONTENDS, default='coil-js')
    parser.add_argument('--compact', action='store_true',
                        help='compile and run each coil-js script with compact Scheme AOT')
    parser.add_argument('--frontend-only', action='store_true',
                        help='translate individual scripts and test early errors, without compiling or executing Scheme')
    parser.add_argument('--retry', type=Path,
                        help='select unsuccessful variants in a previous report, optionally intersected with paths')
    parser.add_argument('paths', nargs='*', help='files and directories relative to Test262 test/')
    parser.add_argument('--jobs', type=int, default=3)
    parser.add_argument('--stress', action='store_true', help='also rerun every binary with GC stress')
    parser.add_argument('--rejections', choices=('warn', 'fatal'), default='warn',
                        help='host policy for unhandled Promise rejections (default: warn)')
    parser.add_argument('--timeout', type=float, default=15)
    parser.add_argument('--build-timeout', type=float, default=90)
    parser.add_argument('--json', type=Path)
    options = parser.parse_args()
    if min(options.jobs, options.timeout, options.build_timeout) <= 0:
        parser.error('jobs and timeouts must be positive')
    if options.frontend_only and (options.stress or options.frontend != 'coil-js'):
        parser.error('--frontend-only requires coil-js and cannot be combined with --stress')
    if options.compact and (options.frontend_only or options.frontend != 'coil-js'):
        parser.error('--compact requires a coil-js execution run')
    paths = options.paths or DEFAULT
    retry = None
    if options.retry:
        previous = json.loads(options.retry.read_text())
        if previous['revision'] != PIN:
            parser.error('--retry expects a report at the pinned revision')
        retry = {(row['name'], row['mode']) for row in previous['tests']
                 if row.get('status') not in ('pass', 'translated')}
        if not options.paths:
            paths = sorted({name for name, _ in retry})
    records = [r for r in tests(paths, checkout())
               if retry is None or (r['name'], r['mode']) in retry]
    if not records:
        parser.error('no test scripts selected')
    folder = Path(tempfile.mkdtemp(prefix='test262-', dir=OUT))
    options.tool_env, hashes = js_toolchain.prepare(folder, options.frontend, translate_only=options.frontend_only)
    result = options.json or (folder / 'results.json')
    result.parent.mkdir(parents=True, exist_ok=True)
    print(f'{len(records)} variants, report in {result}', flush=True)
    def save():
        tmp = result.with_suffix('.json.tmp')
        tmp.write_text(json.dumps(dict(revision=PIN, stress=options.stress, compact=options.compact,
                                       frontend=options.frontend, frontend_only=options.frontend_only, toolchain=hashes,
                                       rejections=options.rejections, tests=records), indent=2)+'\n')
        tmp.replace(result)
    started = time.monotonic()
    passed = translated = 0
    interval = max(25, len(records) // 40)
    pool = ThreadPoolExecutor(options.jobs)
    try:
        futures = {pool.submit(check, row, options, folder):row for row in records}
        for count, task in enumerate(as_completed(futures), 1):
            row = futures[task]
            try:
                status, why = task.result()
            except Exception as exc:
                # One infrastructure failure must not discard results from
                # other workers. Record it as a failure eligible for --retry.
                status, why = 'runner-error', f'{type(exc).__name__}: {exc}'
                traceback.print_exc()
            row.update(status=status, diagnostic=why)
            if status == 'pass':
                passed += 1
            elif status == 'translated':
                translated += 1
            else:
                print(status, row['name'], row['mode'], why, flush=True)
            if count % interval == 0:
                print(f'{passed+translated}/{count} successful, {len(records)-count} remaining', flush=True)
                save()
    finally:
        # If the report writer itself fails, do not silently finish hours
        # of queued work whose results nobody will collect.
        pool.shutdown(cancel_futures=True)
        save()
    warned = sum('unhandled_rejections' in row for row in records)
    if warned:
        print(f'{warned} variants reported unhandled Promise rejections (see report for counts)')
    if options.frontend_only:
        print(f'Frontend only, {translated} translated, {passed} expected errors, '
              f'{len(records)-passed-translated} failures, no programs executed')
    else:
        print(f'Passed {passed}/{len(records)} variants in {time.monotonic()-started:.2f}s')
    if options.json:
        shutil.rmtree(folder)
    return passed + translated != len(records)


if __name__ == '__main__':
    sys.exit(main())
