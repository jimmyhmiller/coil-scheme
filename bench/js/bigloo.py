#!/usr/bin/env python3
"""Time Hopc's native Bigloo target on the existing JavaScript and npm suites."""
import argparse
from concurrent.futures import ThreadPoolExecutor, as_completed
from hashlib import sha256
import json
import math
import os
from pathlib import Path
import platform
import re
from statistics import median
import subprocess
import tempfile
import time

from apps import run as apps
from upstream import run as upstream
from upstream.run import Failure, NODE, NODE_FLAGS, invoke

OUT = upstream.OUT
CLOCK = """function __aotHarnessNow() {
  const t = process.hrtime();
  return t[0] * 1000 + t[1] / 1000000;
}
"""


def environment(hop):
    lib = str(hop / 'lib/hop/3.7.0')
    return dict(os.environ, DYLD_LIBRARY_PATH=lib,
                LIBRARY_PATH=lib + ':/opt/homebrew/lib:/opt/homebrew/opt/libuv/lib:/opt/homebrew/opt/openssl@4/lib',
                CPATH='/opt/homebrew/opt/libuv/include:/opt/homebrew/include')


def clocked(source):
    # Hop has libuv hrtime but no performance global. Change only the two
    # driver timestamps, leaving every benchmark operation intact.
    positions = [m.start() for m in re.finditer(r'performance\.now\(\)', source)]
    if len(positions) < 2 or '__aotHarnessNow' in source:
        raise Failure('unexpected timing harness')
    first = positions[-2]
    return source[:first] + source[first:].replace('performance.now()', '__aotHarnessNow()') + '\n' + CLOCK


def digest(path):
    return sha256(path.read_bytes()).hexdigest()


def programs(suite, work, only, excluded, scale):
    if suite in ('libraries', 'all'):
        for name, count in {**apps.LIBRARIES, 'nbody': 4000}.items():
            if not only or name in only:
                yield dict(suite='libraries', name=name, args=[str(count * scale)])
    if suite != 'libraries':
        yield from upstream.workloads(suite, set(), work, 'js', True, excluded)


def app_source(name):
    if name in apps.LIBRARIES:
        return (apps.WORK / apps.source_name(name)).read_text()
    text = (apps.SUITE / 'shootout/n-body.js').read_text()
    body, sep, _ = text.rpartition('const N =')
    if not sep or 'function main(' not in body:
        raise Failure('unrecognized jsbench launch code')
    return body + '\nfunction batch(n) { return main(n); }\n' + (Path(apps.__file__).parent / 'measure.js').read_text()


class Trial:
    def __init__(self, w, options, work):
        self.work = work / w['suite'] / w['name']
        self.work.mkdir(parents=True)
        self.w = w
        self.options = options
        self.app = w['suite'] == 'libraries'
        self.warmup, self.rounds = (3, 5) if self.app else (4, 7)
        self.batches = options.batches or (5 if self.app else 2)
        self.input = self.work / 'main.js'
        # Hopc writes large ASTs to a shared temporary directory by basename.
        self.driver = self.work / (work.name + '-' + w['name'] + '.js')
        self.binary = self.work / 'native'
        self.env = environment(options.hop)
        self.node = [NODE, *NODE_FLAGS]
        self.row = dict(suite=w['suite'], name=w['name'], args=w['args'], warmup=self.warmup,
                        rounds=self.rounds, batches=self.batches)

    def call(self, cmd, label, native=False, build=False):
        return invoke(cmd, self.work, self.env if native else os.environ,
                      self.options.build_timeout if build else self.options.timeout,
                      label, repeated=not build)

    def construct(self):
        if self.app:
            self.input.write_text(app_source(self.w['name']))
            source = self.input.read_text()
        else:
            self.call([upstream.DEPS / '.bin/esbuild', self.w['entry'], '--bundle', '--platform=node',
                       '--format=esm', '--target=esnext', '--supported:import-meta=true', '--outfile=main.js'],
                      'bundle', build=True)
            if re.search(r'''(?m)^import\s+.*?['"]node:''', self.input.read_text()):
                raise Failure('unexpected Node built-in import in JS-only profile')
            self.call([*self.node, upstream.HERE / 'warm.mjs', self.input, self.driver,
                       str(self.warmup + self.rounds)], 'wrap', build=True)
            source = self.driver.read_text()
        self.driver.write_text(clocked(source))
        if self.options.es5_with:
            # This is a separate compatibility experiment. The reference
            # remains the original program. Both timings use the same ES5.
            self.call([*self.node, '-e', """
const fs = require('node:fs');
const ts = require(process.argv[1]);
const path = process.argv[2];
const result = ts.transpileModule(fs.readFileSync(path, 'utf8'), {
  reportDiagnostics: true,
  compilerOptions: {target: ts.ScriptTarget.ES5, module: ts.ModuleKind.ESNext,
                    downlevelIteration: true, removeComments: true}
});
if (result.diagnostics.length) throw Error(JSON.stringify(result.diagnostics.map(d => d.code)));
fs.writeFileSync(path, result.outputText);
""", self.options.es5_with, self.driver], 'es5', build=True)
        self.row.update(bundle_sha256=digest(self.input), driver_sha256=digest(self.driver))
        build = self.call([self.options.hop / 'bin/hopc', *self.options.flags,
                           self.driver.name, '-o', 'native'], 'compile', native=True, build=True)
        self.row.update(build_ms=round(build.ms, 3), executable_bytes=self.binary.stat().st_size)

    def parse_app(self, trial):
        count = 0 if self.w['name'] == 'nbody' else 256
        lines = trial.stdout.splitlines(keepends=True)
        if len(lines) != count + self.warmup + self.rounds or trial.stderr:
            raise Failure(f'unexpected {len(lines)} output lines or stderr {trial.stderr[:150]!r}')
        audit = lines[:count]
        if any(not line.startswith(b'check ') for line in audit):
            raise Failure('incomplete output audit')
        times = []
        answers = []
        for line in lines[count:]:
            match = re.fullmatch(rb'sample ([0-9.eE+-]+) (.+)\n', line)
            if not match:
                raise Failure(f'unexpected sample {line[:80]!r}')
            try:
                elapsed = float(match[1])
            except ValueError as exc:
                raise Failure(f'invalid sample duration {match[1]!r}') from exc
            if not math.isfinite(elapsed) or elapsed <= 0:
                raise Failure('invalid sample duration')
            times.append(elapsed)
            answers.append(match[2])
        if len(set(answers)) != 1:
            raise Failure('batch output changed within process')
        return times, upstream.Run(0, b''.join(audit) + answers[0] + b'\n', b'')

    def reference(self):
        args = self.w['args']
        if self.app:
            original = self.call([*self.node, self.input, *args], 'node-original')
            _, self.oracle = self.parse_app(original)
        else:
            self.oracle = self.call([*self.node, self.w['entry'], *args], 'node-original')
            if not self.oracle.stdout:
                raise Failure('empty output from original program')
            self.call([*self.node, self.input, *args], 'node-bundle').compare(self.oracle)
            # Some workloads deliberately exercise console.error. unpack_warm
            # requires the entire original stderr once per iteration too.
            self.row['reference_stderr_sha256'] = self.oracle.digest()['stderr']
        self.row['reference_sha256'] = self.oracle.digest()['stdout']

    def measure_one(self, engine, index, position):
        native = engine == 'bigloo'
        cmd = [self.binary] if native else self.node
        before = upstream.child_cpu_ms()
        load = os.getloadavg()[0]
        run = self.call([*cmd, self.driver.name, *self.w['args']], f'{engine}-{index}', native=native)
        cpu = upstream.child_cpu_ms() - before
        if self.app:
            times, actual = self.parse_app(run)
            actual.compare(self.oracle)
        else:
            times = upstream.unpack_warm(run, self.oracle, self.warmup + self.rounds)
        return dict(position=position, load1=load, wall_ms=run.ms, cpu_ms=cpu,
                    warmup_ms=times[:self.warmup], samples_ms=times[self.warmup:])

    def measure(self, order):
        results = self.row['results'] = {'node': [], 'bigloo': []}
        for index in range(self.batches):
            engines = list(results)
            if (index + order) % 2:
                engines.reverse()
            for position, engine in enumerate(engines, 1):
                try:
                    sample = self.measure_one(engine, index + 1, position)
                except Failure as e:
                    # A location alone obscures the actual runtime exception.
                    log = self.work / f'{engine}-{index+1}.err'
                    if log.is_file():
                        with log.open(errors='replace') as f:
                            self.row['diagnostic'] = f.read(600).strip()
                    raise Failure(f'{engine} batch {index+1} {e}') from e
                results[engine].append(sample)
        ts = {name: median(v for b in batches for v in b['samples_ms'])
              for name, batches in results.items()}
        self.row.update(node_ms=ts['node'], bigloo_ms=ts['bigloo'],
                        speedup_vs_node=ts['node']/ts['bigloo'])


def failure_detail(t, message):
    log = t.work / 'compile.err'
    if message.startswith('compile ') and log.is_file():
        lines = log.read_text(errors='replace').splitlines()
        for i, s in enumerate(lines):
            if s.startswith(('*** ERROR', '*** INTERNAL ERROR')):
                return ' '.join([message, *lines[i+1:i+3]]).strip()[:460]
    return message


def prepare(t):
    try:
        t.construct()
        t.reference()
    except Failure as e:
        t.row['error'] = failure_detail(t, str(e))


def timed(cases, save):
    for i, t in enumerate(cases):
        r = t.row
        if 'error' not in r:
            try:
                t.measure(i)
            except Failure as e:
                r['error'] = str(e)
        summary = r.get('error')
        if not summary:
            summary = f"Node {r['node_ms']:.3f} Bigloo {r['bigloo_ms']:.3f} speedup {r['speedup_vs_node']:.3f}x"
        print(f"{i+1}/{len(cases)} {r['name']} {summary}", flush=True)
        save()
    groups = {}
    for t in cases:
        suite = 'jsbench' if t.w['name'] == 'nbody' else t.w['suite']
        groups.setdefault(suite, []).append(t.row)
    for suite, group in groups.items():
        ratios = [r['speedup_vs_node'] for r in group if 'speedup_vs_node' in r]
        print(f'{suite} verified {len(ratios)}/{len(group)}', end=' ')
        if ratios:
            print(f'Bigloo faster {sum(x>1 for x in ratios)}/{len(ratios)}, median speedup {median(ratios):.3f}x')
        else:
            print()
    return int(any('error' in t.row for t in cases))


def metadata(opts, excluded, cases):
    def version(cmd):
        return subprocess.check_output(cmd, text=True, env=environment(opts.hop),
                                       stderr=subprocess.STDOUT).strip()
    transpiler = version([NODE, '-p', 'require(process.argv[1]).version', opts.es5_with]) if opts.es5_with else None
    return dict(time=time.strftime('%Y-%m-%dT%H:%M:%SZ', time.gmtime()), platform=platform.platform(),
                hop=version([opts.hop / 'bin/hopc', '--version']), bigloo=version(['bigloo', '-version']),
                node=version([NODE, '-v']), flags=opts.flags, timer='process.hrtime',
                es5_typescript=transpiler,
                hopc_sha256=digest(opts.hop / 'bin/hopc'), pins={s:p['revision'] for s,p in upstream.PINS.items()},
                apps_lock=digest(Path(apps.__file__).parent / 'package-lock.json'),
                excluded=excluded, cases=[t.row for t in cases])


def save_report(path, report):
    temp = path.with_name(path.name + '.tmp')
    temp.write_text(json.dumps(report, indent=2) + '\n')
    temp.replace(path)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('suite', choices=['all','libraries',*upstream.PINS], default='all', nargs='?')
    p.add_argument('--only', default='', help='comma-separated workload names')
    p.add_argument('--hop', type=Path, default=OUT/'bigloo-study/stock/hop')
    p.add_argument('--es5-with', type=Path, metavar='TYPESCRIPT',
                   help='separate ES5 compatibility run with the given TypeScript package')
    p.add_argument('--opt', default='-Ox', choices=['-Ox','-O3','-O2','-O1','-O0'])
    p.add_argument('--default-libs', action='store_true',
                   help="let Hopc choose runtime libraries (omit this project's --safe flag)")
    p.add_argument('--jobs', type=int, default=4)
    p.add_argument('--scale', type=int, default=2, help='library batch multiplier')
    p.add_argument('--batches', type=int, help='fresh processes per engine, default 5 for libraries and 2 elsewhere')
    p.add_argument('--timeout', type=float, default=420)
    p.add_argument('--build-timeout', type=float, default=360)
    p.add_argument('--json', type=Path)
    opts = p.parse_args()
    opts.flags = [opts.opt] if opts.default_libs else [opts.opt, '--safe']
    limits = [opts.jobs, opts.scale, opts.timeout, opts.build_timeout]
    if opts.batches is not None:
        limits.append(opts.batches)
    if not all(math.isfinite(v) and v > 0 for v in limits):
        p.error('counts and timeouts must be positive')
    opts.hop = opts.hop.resolve()
    if opts.es5_with:
        opts.es5_with = opts.es5_with.resolve(strict=True)
    if not (opts.hop / 'bin/hopc').is_file():
        p.error('provide the Hop build directory with --hop')
    only = set(filter(None, opts.only.split(',')))
    excluded = []
    base = OUT / 'measurements'
    base.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix='bigloo-',dir=base))
    cases = [Trial(w,opts,work) for w in programs(opts.suite, work, only, excluded, opts.scale)
             if not only or w['name'] in only]
    missing = only - {t.w['name'] for t in cases}
    if not cases or missing:
        p.error(f'no applicable cases or unknown workloads {sorted(missing)}')
    report = metadata(opts,excluded,cases)
    output = opts.json or (work/'results.json')
    output.parent.mkdir(parents=True,exist_ok=True)
    print(f'{len(cases)} cases in {work}, results in {output}',flush=True)
    with ThreadPoolExecutor(opts.jobs) as pool:
        pending = {pool.submit(prepare,t): t for t in cases}
        for done in as_completed(pending):
            done.result()
            t = pending[done]
            print(t.w['name'],t.row.get('error','prepared'),flush=True)
    save_report(output, report)
    return timed(cases, lambda: save_report(output,report))


if __name__ == '__main__':
    raise SystemExit(main())
