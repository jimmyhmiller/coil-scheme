#!/usr/bin/env python3
"""Compare steady-state times with each engine warmed in its own process."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import json
import math
from pathlib import Path
import statistics
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT/'tools'))
import js_toolchain
WORK = ROOT / 'out/js/apps'
SUITE = ROOT / 'out/js/jsbench'
# Size batches to keep the clock resolution small relative to the work.
LIBRARIES = {
    'changes': 8192, 'decimal': 32768, 'equal': 131072, 'group': 32768,
    'markdown': 4096, 'orders': 8192, 'routes': 131072, 'stable': 32768,
    'versions': 32768, 'yaml': 8192,
}


def run(cmd, count, *, raw=False):
    output = subprocess.check_output([*cmd, str(count)], cwd=WORK, text=True, timeout=600)
    samples = [line.split(maxsplit=2) for line in output.splitlines() if line.startswith('sample ')]
    if len(samples) != 8:
        raise RuntimeError(f'{cmd}: expected 8 samples, got {output}')
    times = [float(s[1]) for s in samples]
    if any(not math.isfinite(t) or t <= 0 for t in times):
        raise RuntimeError(f'{cmd} returned invalid sample durations {times}')
    checks = [line[6:] if raw else json.loads(line[6:]) for line in output.splitlines() if line.startswith('check ')]
    return [s[2] for s in samples], times, checks


def build(name, frontend, env, folder):
    binary = folder / ('native-coil-' + name)
    log = binary.with_suffix('.build')
    source = source_name(name)
    with log.open('w') as f:
        subprocess.run([js_toolchain.driver(env, frontend), source, '-o', binary], cwd=WORK, env=env,
                       stdout=f, stderr=f, check=True, timeout=300)
    return binary


def source_name(name):
    return name + ('-bundle.js' if name in LIBRARIES else '.js')


def compare(name, binary, count, rounds=1):
    print(f'{name}, {count} per batch', flush=True)
    engines = [('Node', ['node', source_name(name)]), ('Coil AOT', [binary, '-'])]
    samples = {label: [] for label, _ in engines}
    expected = None
    audit = None
    for index in range(rounds):
        for label, cmd in (engines if index % 2 == 0 else reversed(engines)):
            results, times, checks = run(cmd, count, raw=True)
            if name in LIBRARIES and len(checks) != 256:
                raise RuntimeError(f'{label} returned {len(checks)} audit records')
            if audit is None:
                audit = checks
            for i, (got, want) in enumerate(zip(checks, audit, strict=True)):
                if got != want:
                    raise RuntimeError(f'{label} record {i} expected {want}, got {got}')
            if expected is None:
                expected = results[0]
            if any(r != expected for r in results):
                raise RuntimeError(f'{label} expected {expected}, got {results}')
            samples[label].extend(times[3:])
    medians = []
    for label, values in samples.items():
        median = statistics.median(values)
        medians.append(median)
        print(f'  {label:<11} median {median:.3f} ms, samples {[round(v, 3) for v in values]}, result {expected}')
    print(f'  Node time / Coil time {medians[0] / medians[1]:.3f}x', flush=True)
    return medians[1] < medians[0]


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--frontend', choices=js_toolchain.FRONTENDS, default='coil-js')
    parser.add_argument('program', choices=[*LIBRARIES, 'libraries', 'nbody', 'all'],
                        nargs='?', default='all')
    parser.add_argument('--rounds', type=int, default=1, help='fresh processes per engine, alternating order')
    parser.add_argument('--scale', type=int, default=1, help='multiply the batch sizes for both engines')
    args = parser.parse_args()
    if args.rounds < 1 or args.scale < 1:
        parser.error('rounds and scale must be positive')
    print('Node', subprocess.check_output(['node', '--version'], text=True).strip(),
          f'and Coil AOT ({args.frontend}), {args.rounds} round(s) with 3 warmups and 5 measurements per process', flush=True)
    # Finish the shared compiler and runtime before parallel per-app builds.
    WORK.mkdir(exist_ok=True, parents=True)
    folder = Path(tempfile.mkdtemp(prefix='bench-', dir=WORK))
    env, hashes = js_toolchain.prepare(folder, args.frontend)
    (folder/'toolchain.json').write_text(json.dumps(hashes, indent=2) + '\n')
    def compile_app(name):
        return build(name, args.frontend, env, folder)
    if args.program != 'nbody':
        subprocess.run([Path(__file__).with_name('setup.sh').resolve()], check=True)
        names = list(LIBRARIES) if args.program in ('all', 'libraries') else [args.program]
        # Parallelize compilation only. No builds overlap measurements.
        with ThreadPoolExecutor(max_workers=4) as pool:
            binaries = dict(zip(names, pool.map(compile_app, names), strict=True))
        wins = sum(compare(name, binaries[name], LIBRARIES[name] * args.scale, args.rounds) for name in names)
        print(f'Coil AOT faster than Node on {wins}/{len(names)} libraries')
    if args.program in ('nbody','all'):
        if not (WORK / 'node_modules/acorn').exists():
            subprocess.run([Path(__file__).with_name('setup.sh').resolve()], check=True)
        source = (SUITE / 'shootout/n-body.js').read_text()
        # Replace the CLI launch only. Keep the upstream main and all simulation code.
        prefix, sep, _ = source.rpartition('const N =')
        if not sep or 'function main(' not in prefix:
            raise RuntimeError('Unrecognized jsbench launch code')
        (WORK / 'nbody.js').write_text(prefix + '\nfunction batch(n) { return main(n); }\n' +
                                      Path(__file__).with_name('measure.js').read_text())
        compare('nbody', compile_app('nbody'), 4000 * args.scale, args.rounds)
