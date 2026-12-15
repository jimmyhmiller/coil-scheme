"""Build once and pin a matching frontend, Scheme assembler and runtime for a run."""
from hashlib import sha256
import os
from pathlib import Path
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]
FRONTENDS = ('coil-js', 'hop-coil')


def driver(env, name):
    if name == 'hop-coil':
        return ROOT / name
    return Path(env['SCHEME_AOT_BUILD']) / 'drivers' / name


def prepare(work, frontend='coil-js', *, compiler=None, translate_only=False):
    env = os.environ.copy()
    if frontend == 'hop-coil':
        subprocess.run(['make', '-s', '-C', ROOT, '-j3', 'js-aot'], check=True)
        return env, {}
    if frontend != 'coil-js':
        raise ValueError(f'unknown frontend {frontend!r}')
    if not compiler and 'SCHEME_AOT_BUILD' not in env:
        target = 'build/coil-js' if translate_only else 'coil-js'
        subprocess.run(['make', '-s', '-C', ROOT, '-j3', target], check=True)
    tools = Path(env.get('SCHEME_AOT_BUILD', ROOT/'build'))
    snapshot = work/'toolchain'
    snapshot.mkdir()
    files = {'coil-js': compiler or tools/'coil-js'}
    if not translate_only:
        # Pin the wrappers as well. Editing a shell script while a worker
        # is executing it can change the rest of that process's input.
        (snapshot/'drivers').mkdir()
        files.update({'drivers/coil-js': ROOT/'coil-js', 'drivers/scheme-aot': ROOT/'scheme-aot'})
        env.setdefault('SCHEME_AOT_FORMAT', 'object')
        override = env.pop('COIL_JS_RUNTIME', None)
        files.update({'scheme-asm': tools/'scheme-asm', 'js-runtime.a': tools/'js-runtime.a',
                      'js-scheme-runtime.a': override or tools/'js-scheme-runtime.a'})
        # The ABI header also advertises linker capabilities. Pin it
        # alongside the two runtimes to measure the production link path.
        if (tools/'scheme-abi.h').is_file():
            files['scheme-abi.h'] = tools/'scheme-abi.h'
        if not override and (tools/'scheme-runtime.a').is_file():
            files['scheme-runtime.a'] = tools/'scheme-runtime.a'
    hashes = {}
    for name, src in files.items():
        dst = snapshot/name
        shutil.copy2(src, dst)
        hashes[name] = sha256(dst.read_bytes()).hexdigest()
    env['SCHEME_AOT_BUILD'] = str(snapshot.resolve())
    return env, hashes
