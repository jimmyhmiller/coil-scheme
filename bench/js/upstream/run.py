#!/usr/bin/env python3
"""Build the pinned upstream cases, validate against Node, then time serially."""
import argparse
from concurrent.futures import ThreadPoolExecutor, as_completed
from contextlib import ExitStack
from dataclasses import dataclass
from hashlib import sha256
import json
import math
import os
from pathlib import Path
import platform
import re
import resource
import shutil
import signal
from statistics import median
import subprocess
import sys
import tempfile
import time

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path.insert(0, str(ROOT/'tools'))
import js_toolchain
OUT = ROOT / 'out/js'
DEPS = OUT / 'competitors/node_modules'
SOURCES = OUT / 'upstream'
PINS = json.loads((HERE / 'suites.json').read_text())
NODE = shutil.which('node')
NODE_FLAGS = ['--disable-warning=MODULE_TYPELESS_PACKAGE_JSON']


class Failure(Exception):
    """One failed stage. Failures stay in both the matrix and the exit status."""


@dataclass
class Run:
    ms: float
    stdout: bytes
    stderr: bytes
    client: bytes = b''

    def streams(self):
        return {'stdout': self.stdout, 'stderr': self.stderr, 'client': self.client}

    def digest(self):
        return {k: sha256(v).hexdigest() for k, v in self.streams().items()}

    def compare(self, oracle):
        for key, expected in oracle.streams().items():
            actual = self.streams()[key]
            if actual != expected:
                pos = next((i for i, (x, y) in enumerate(zip(actual, expected)) if x != y),
                           min(len(expected), len(actual)))
                raise Failure(f'{key} mismatch at byte {pos}, expected {expected[pos:pos+60]!r}, '
                              f'got {actual[pos:pos+60]!r}')


def invoke(cmd, cwd, env, timeout, tag, *, repeated=False):
    stdout_path = cwd / (tag + '.out')
    stderr_path = cwd / (tag + '.err')
    # Repeated, synchronous trials can outrun a pipe's event loop and
    # lose buffered writes. Use regular files for both engines in this
    # mode. Durations come from the markers inside the program.
    with ExitStack() as files:
        out = err = subprocess.PIPE
        if repeated:
            out = files.enter_context(stdout_path.open('wb'))
            err = files.enter_context(stderr_path.open('wb'))
        # Never use wait(timeout) to measure short launches. Its polling sleep
        # rounds sub-millisecond differences up to the next polling interval.
        started = time.perf_counter_ns()
        proc = subprocess.Popen(cmd, cwd=cwd, env=env, start_new_session=True, stdin=subprocess.DEVNULL,
                                stdout=out, stderr=err)
        expired = False
        try:
            stdout, stderr = proc.communicate(timeout=timeout)
        except (subprocess.TimeoutExpired, KeyboardInterrupt) as exc:
            try:
                os.killpg(proc.pid, signal.SIGKILL)
            except ProcessLookupError:
                pass
            stdout, stderr = proc.communicate()
            if isinstance(exc, KeyboardInterrupt):
                raise
            expired = True
        ms = (time.perf_counter_ns() - started) / 1e6
    if repeated:
        stdout, stderr = stdout_path.read_bytes(), stderr_path.read_bytes()
    else:
        stdout_path.write_bytes(stdout)
        stderr_path.write_bytes(stderr)
    if expired:
        raise Failure(f'{tag} timeout after {timeout:g}s')
    if proc.returncode != 0:
        lines = (stderr or stdout).decode(errors='replace').strip().splitlines()
        msg = next((s for s in lines if s.startswith(('Error:', '*** ERROR:', 'Uncaught', '✘'))),
                   lines[0] if lines else '')
        raise Failure(f'{tag} exit {proc.returncode} {msg[:240]}')
    return Run(ms, stdout, stderr)


def checkout(name):
    src = SOURCES / name
    def git(*args):
        return subprocess.check_output(['git', '-C', src, *args], text=True).strip()
    if not (src / '.git').exists() or git('rev-parse', 'HEAD') != PINS[name]['revision'] or git('status', '--porcelain'):
        raise SystemExit(f'Expected clean {name} at {PINS[name]["revision"]}. See {HERE}/setup.sh')
    return src


def workloads(suite, only, work, profile, warm, excluded):
    cases = []
    for name in PINS:
        if suite not in ('all', name):
            continue
        src = checkout(name)
        def include(case):
            if only and case not in only:
                return False
            modules = PINS[name]['imports'].get(case)
            if profile == 'js' and modules:
                excluded.append(dict(suite=name, name=case, reason=', '.join(modules)))
                return False
            if warm and case in PINS[name]['async']:
                excluded.append(dict(suite=name, name=case, reason='asynchronous completion'))
                return False
            return True
        if name == 'scriptc':
            manifests = list((src / 'benchmarks/runtime/workloads').glob('*.json'))
            selected = [p.stem for p in manifests if include(p.stem)]
            rows = [] if not selected else json.loads(subprocess.check_output(
                [NODE, HERE / 'scriptc.mjs', 'prepare', work, *selected]))
        else:
            manifests = sorted((src / 'benches').glob('*.ts'))
            rows = [dict(name=p.stem, entry=str(p), category='program', args=[])
                    for p in manifests if include(p.stem)]
        if len(manifests) != PINS[name]['cases']:
            raise SystemExit(f'Unexpected {name} workload count {len(manifests)}')
        for case in rows:
            if warm and case['category'] in ('server', 'startup'):
                excluded.append(dict(suite=name, name=case['name'], reason=case['category']))
            else:
                cases.append(dict(suite=name, **case))
    unknown = only.difference(w['name'] for w in cases)
    if unknown:
        reasons = {w['name']:w['reason'] for w in excluded}
        raise SystemExit('Unavailable workload(s) ' + ', '.join(
            f"{n} ({reasons.get(n, 'unknown')})" for n in sorted(unknown)))
    return cases


def unpack_warm(result, oracle, count):
    # The program may write arbitrary bytes, including partial lines. Use
    # the oracle length and contents, never a search for a checksum line.
    cursor = 0
    times = []
    for index in range(count):
        if not result.stdout.startswith(oracle.stdout, cursor):
            raise Failure(f'warm trial {index+1} did not finish with the expected synchronous output')
        cursor += len(oracle.stdout)
        match = re.compile(rb'__aotHarnessTime ([0-9.eE+-]+)\n').match(result.stdout, cursor)
        if not match:
            raise Failure(f'warm trial {index+1} invalid timer or extra output')
        try:
            elapsed = float(match[1])
        except ValueError as error:
            raise Failure(f'warm trial {index+1} invalid timer') from error
        if not math.isfinite(elapsed) or elapsed <= 0:
            raise Failure(f'warm trial {index+1} invalid duration {elapsed}')
        times.append(elapsed)
        cursor = match.end()
    if cursor != len(result.stdout) or result.stderr != oracle.stderr * count:
        raise Failure('warm run had trailing output or different stderr')
    return times


def child_cpu_ms():
    # Only sampled after all parallel builds and checks have finished.
    usage = resource.getrusage(resource.RUSAGE_CHILDREN)
    return 1000 * (usage.ru_utime + usage.ru_stime)


class Case:
    def __init__(self, w, options, work):
        self.w = w
        self.opt = options
        self.dir = work / w['suite'] / w['name']
        self.dir.mkdir(parents=True)
        self.ts = Path(w['entry'])
        self.bundle = self.dir / 'main.js'
        self.engine = {}
        self.report = dict(w, results=self.engine)
        self.commands = {'node': [NODE, *NODE_FLAGS, self.ts]}
        self.env = dict(os.environ, XDG_CACHE_HOME=str(self.dir / 'cache'))
        self.oracle = None

    def build(self, tag, cmd, env=None):
        out = invoke(cmd, self.dir, env or self.env, self.opt.build_timeout, tag)
        return round(out.ms, 3)

    def build_all(self):
        opt = self.opt
        if 'coil' in opt.engines:
            try:
                self.report['bundle_ms'] = self.build('bundle', [
                    DEPS / '.bin/esbuild', self.ts, '--bundle', '--platform=node', '--format=esm',
                    '--target='+opt.target, '--supported:import-meta=true', '--outfile=main.js'])
                self.report['bundle_sha256'] = sha256(self.bundle.read_bytes()).hexdigest()
                self.commands['node-js'] = [NODE, *NODE_FLAGS, self.bundle]
                self.engine['node-js'] = {}
                if opt.profile=='js' and re.search(r'''(?m)^import\s+.*?['"]node:''', self.bundle.read_text()):
                    raise Failure('unexpected Node built-in import in JavaScript profile')
                entry = self.bundle
                if opt.warmup:
                    if self.w['category'] in ('server', 'startup'):
                        raise Failure('warm mode requires a repeatable synchronous program')
                    entry = self.dir / 'warm.js'
                    self.build('wrap', [NODE, HERE / 'warm.mjs', self.bundle, entry, str(opt.warmup + opt.rounds)])
                    self.commands['node-warm'] = [NODE, *NODE_FLAGS, entry]
                binary = self.dir / 'coil'
                ms = self.build('compile-coil', [js_toolchain.driver(opt.tool_env, opt.frontend), entry, '-o', binary],
                                env={**self.env, **opt.tool_env})
                self.engine['coil'] = dict(build_ms=ms, bytes=binary.stat().st_size)
                # Scheme's command-line includes the executable as argv[0].
                self.commands['coil'] = [binary, entry]
            except Failure as err:
                self.engine['coil'] = dict(error=str(err))
        if 'scriptc' in opt.engines:
            env = self.env.copy()
            env.update(SCRIPTC_LINKER='/usr/bin/clang', PATH='/usr/bin:/bin:' + env['PATH'],
                       SCRIPTC_CACHE_DIR=str(self.dir.parent / 'scriptc-cache'))
            if 'libnode' in self.w.get('requires', []):
                env['SCRIPTC_LIBNODE'] = str(DEPS / '@scriptc/libnode-darwin-arm64')
            binary = self.dir / 'scriptc'
            try:
                ms = self.build('compile-scriptc', [DEPS / '.bin/scriptc', 'build', self.ts,
                                '--optimization=speed', '--no-keep-llvm', '-o', binary], env)
                self.engine['scriptc'] = dict(build_ms=ms, bytes=binary.stat().st_size)
                self.commands['scriptc'] = [binary]
            except Failure as err:
                self.engine['scriptc'] = dict(error=str(err))

    def run(self, engine, tag):
        cmd = [*self.commands[engine], *self.w['args']]
        timeout = self.opt.timeout
        env = self.env.copy()
        if engine == 'scriptc' and 'libnode' in self.w.get('requires', []):
            env['SCRIPTC_LIBNODE'] = str(DEPS / '@scriptc/libnode-darwin-arm64')
        if self.w['category'] == 'server':
            result = invoke([NODE, HERE / 'scriptc.mjs', 'server', self.dir, self.w['name'],
                             str(int(timeout*1000)), *cmd], self.dir, env, timeout+10, tag)
            s = json.loads(result.stdout)
            if s['failure'] or s['status'] != 0 or s['clientStderr']:
                raise Failure(f'{tag} server exit {s["status"]} {s["failure"]} {s["stderr"][:200]} {s["clientStderr"][:100]}')
            return Run(s['bench']['measured_ms'], s['stdout'].encode(), s['stderr'].encode(), s['clientStdout'].encode())
        if self.w.get('cache') == 'cold':
            with tempfile.TemporaryDirectory(dir=self.dir) as cold:
                return invoke(cmd, self.dir, dict(env, XDG_CACHE_HOME=cold), timeout, tag)
        return invoke(cmd, self.dir, env, timeout, tag,
                      repeated=self.opt.warmup and engine in ('coil', 'node-warm'))

    def prepare(self):
        self.build_all()
        try:
            self.oracle = self.run('node', 'node')
            if not self.oracle.stdout and not self.oracle.client:
                raise Failure('empty Node oracle')
            self.engine['node'] = dict(verified=True, digest=self.oracle.digest())
        except Failure as err:
            self.engine['node'] = dict(error=str(err))
            return
        for engine in ('node-js', 'coil', 'scriptc'):
            if engine not in self.commands or (engine == 'coil' and self.opt.warmup):
                continue
            row = self.engine[engine]
            try:
                trial = self.run(engine, engine)
                row['digest'] = trial.digest()
                trial.compare(self.oracle)
                row['verified'] = True
            except Failure as err:
                row['error'] = str(err)
        if 'node-js' in self.engine and not self.engine['node-js'].get('verified'):
            self.engine['coil'].setdefault('error','transpiled JS failed its Node equivalence check')

    def measure(self, order):
        if self.oracle is None:
            return
        if self.opt.warmup:
            if self.engine['coil'].get('error'):
                return
            engines = ['node-warm', 'coil']
            n = self.opt.warmup
            for batch in range(self.opt.batches):
                sequence = engines[::-1] if (order+batch)%2 else engines
                for position, engine in enumerate(sequence, 1):
                    row = self.engine.setdefault(engine, {})
                    if 'error' in row:
                        continue
                    tag = engine if not batch else f'{engine}-{batch+1}'
                    try:
                        load = os.getloadavg()[0]
                        before = child_cpu_ms()
                        trial = self.run(engine, tag)
                        cpu = child_cpu_ms() - before
                        times = unpack_warm(trial, self.oracle, n+self.opt.rounds)
                        row.setdefault('batches', []).append(dict(
                            number=batch+1, position=position, load1=load,
                            process_cpu_ms=cpu, process_ms=trial.ms,
                            warmup_ms=times[:n], samples_ms=times[n:], median_ms=median(times[n:])))
                        row.setdefault('warmup_ms', []).extend(times[:n])
                        row.setdefault('samples_ms', []).extend(times[n:])
                    except Failure as err:
                        row['error'] = f'batch {batch+1}: {err}'
            for engine in engines:
                row = self.engine[engine]
                if 'error' not in row:
                    row.update(verified=True, median_ms=median(row['samples_ms']))
            reference = 'node-warm'
        else:
            engines = [k for k in self.commands if self.engine[k].get('verified') and 'error' not in self.engine[k]]
            for i in range(self.opt.rounds):
                shift = (order+i)%len(engines)
                for engine in engines[shift:]+engines[:shift]:
                    row = self.engine[engine]
                    if 'error' in row:
                        continue
                    try:
                        launches = []
                        for _ in range(self.w.get('launches',1)):
                            trial = self.run(engine, 'timed-'+engine)
                            trial.compare(self.oracle)
                            launches.append(trial.ms)
                        row.setdefault('launches_ms',[]).append(launches)
                        row.setdefault('samples_ms',[]).append(median(launches))
                    except Failure as err:
                        row['error'] = str(err)
            for engine in engines:
                row = self.engine[engine]
                if 'error' not in row:
                    row['median_ms'] = median(row['samples_ms'])
            reference = 'node'
        ref = self.engine.get(reference,{}).get('median_ms')
        if ref:
            for k,row in self.engine.items():
                if k != reference and 'median_ms' in row:
                    row['speedup_vs_node'] = ref / row['median_ms']
            js = self.engine.get('node-js',{}).get('median_ms')
            native = self.engine.get('coil',{}).get('median_ms')
            if native and js:
                self.engine['coil']['speedup_vs_node_js'] = js/native

    def show(self):
        def cell(name):
            row = self.engine[name]
            if 'error' in row:
                return name+' '+row['error'][:100].replace('\n',' ')
            if 'median_ms' in row:
                return f'{name} {row["median_ms"]:.3f}ms'
            return name+(' ok' if row.get('verified') else ' unchecked')
        items = [cell(k) for k in self.engine if k!='node' or self.engine[k].get('error') or 'median_ms' in self.engine[k]]
        print(f'{self.w["name"]:<26}  ' + ' | '.join(items), flush=True)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('suite', choices=[*PINS,'all'], nargs='?', default='scriptc')
    p.add_argument('--profile', choices=('js','all'), default='js',
                   help='js excludes programs importing Node built-ins, all retains every upstream workload')
    p.add_argument('--target', choices=('esnext','es2017'), default='esnext',
                   help='esbuild target for the identical JS bundle run on Node and Coil')
    p.add_argument('--only', default='', help='comma-separated exact workload names')
    p.add_argument('--frontend', choices=js_toolchain.FRONTENDS, default='coil-js')
    p.add_argument('--engines', help='coil,scriptc by default, coil alone in warm mode')
    p.add_argument('--jobs', type=int, default=3, help='parallel builds and checks, never timed concurrently')
    p.add_argument('--rounds', type=int, default=0, help='timed samples per engine, 0 for correctness only')
    p.add_argument('--warmup', type=int, default=0, help='in-process warmup rounds for synchronous workloads')
    p.add_argument('--batches', type=int, default=1, help='fresh processes per engine in warm mode, alternating order')
    p.add_argument('--timeout', type=float, default=240, help='seconds per process, including any warmup')
    p.add_argument('--build-timeout', type=float, default=180)
    p.add_argument('--json', type=Path)
    opt = p.parse_args()
    opt.engines = (opt.engines or ('coil' if opt.warmup else 'coil,scriptc')).split(',')
    if not set(opt.engines)<=set(['coil','scriptc']) or opt.jobs<1 or min(opt.rounds,opt.warmup)<0 or min(opt.timeout,opt.build_timeout)<=0:
        p.error('invalid engine, jobs, rounds or timeout')
    if opt.warmup and (opt.engines!=['coil'] or not opt.rounds):
        p.error('warm mode requires --rounds > 0 and --engines coil')
    if opt.batches < 1 or (not opt.warmup and opt.batches != 1):
        p.error('--batches must be positive and requires warm mode for multiple batches')
    if not NODE or not (DEPS / '.bin/scriptc').exists():
        p.error('install prerequisites with bench/js/upstream/setup.sh')
    output = OUT / 'measurements'
    output.mkdir(exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix=opt.suite+'-',dir=output))
    opt.tool_env, hashes = js_toolchain.prepare(work, opt.frontend) if 'coil' in opt.engines else ({}, {})
    only = set(filter(None,opt.only.split(',')))
    excluded = []
    cases = [Case(w,opt,work) for w in workloads(opt.suite,only,work,opt.profile,opt.warmup,excluded)]
    if not cases:
        p.error('no applicable workloads')
    if excluded:
        print(f'{len(excluded)} excluded by profile or timing mode. See excluded in the JSON report.')
    report = dict(profile=opt.profile, target=opt.target, excluded=excluded, pins=PINS,
                  frontend=opt.frontend, toolchain=hashes,
                  node=subprocess.check_output([NODE,'--version'],text=True).strip(),
                  scriptc=subprocess.check_output([DEPS / '.bin/scriptc','--version'],text=True).strip(),
                  machine=platform.platform(), directory=str(work), rounds=opt.rounds, warmup=opt.warmup, batches=opt.batches,
                  mode='warm' if opt.warmup else 'launch' if opt.rounds else 'check', engines=opt.engines,
                  cases=[c.report for c in cases])
    target = opt.json or (work/'results.json')
    target.parent.mkdir(parents=True,exist_ok=True)
    def save():
        tmp = target.with_suffix('.json.tmp')
        tmp.write_text(json.dumps(report,indent=2)+'\n')
        tmp.replace(target)
    print(f'{len(cases)} cases, results in {target}',flush=True)
    with ThreadPoolExecutor(max_workers=opt.jobs) as pool:
        pending = {pool.submit(c.prepare):c for c in cases}
        for done in as_completed(pending):
            done.result()
            pending[done].show()
    save()
    if opt.rounds:
        print('Timing serially',flush=True)
        for index,c in enumerate(cases):
            c.measure(index)
            c.show()
            save()
    ok = True
    for suite in PINS:
        rows = [c for c in cases if c.w['suite']==suite]
        if not rows:
            continue
        for engine in ['node',*(['node-js'] if 'coil' in opt.engines else []),*(['node-warm'] if opt.warmup else []),*opt.engines]:
            results = [c.engine.get(engine,{}) for c in rows]
            count = sum(bool(r.get('verified')) and 'error' not in r for r in results)
            print(f'{suite} {engine} {count}/{len(rows)} verified')
            ok &= count==len(rows)
        if opt.rounds and 'coil' in opt.engines:
            reference = 'node-warm' if opt.warmup else 'node-js'
            pairs = [c.engine[reference]['median_ms']/c.engine['coil']['median_ms']
                     for c in rows if all('median_ms' in c.engine.get(k,{}) and not c.engine[k].get('error')
                                          for k in ('coil',reference))]
            if pairs:
                print(f'{suite} Coil faster than {reference} in {sum(x>1 for x in pairs)}/{len(pairs)} comparable cases, '
                      f'median speed ratio {median(pairs):.2f}x')
    return 0 if ok else 1


if __name__=='__main__':
    sys.exit(main())
