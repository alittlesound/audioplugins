#!/usr/bin/env python3
"""Builds N private copies of the ported LXR firmware engine for the FMDrum81 plugin.

The firmware keeps its state in global variables, so one copy can only serve one plugin instance.
The sources are compiled once (per architecture); each copy is then pre-linked with `ld -r` together
with its own fmd_api.c (exporting fmd_api_<k>), and every other symbol is made local to that copy.
Result: one object file per copy plus fmd_engines.c, a table of the copies, all under --out.

Windows has no `ld -r`. There the sources are compiled once with clang-cl, and each copy gets its own
renamed set of object files (llvm-objcopy --redefine-syms: every symbol the engine defines becomes
fmd<k>__<name>), so the copies share no state. All copies go into one library, fmd_engines_win.lib.

Usage: build_engines.py --out DIR --instances 16 [--cc clang] [--arch arm64 --arch x86_64]
"""
import argparse, os, subprocess, sys, platform, hashlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

def run(cmd):
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        sys.stderr.write(' '.join(cmd) + '\n' + r.stdout + r.stderr)
        sys.exit(1)

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--out', required=True)
    ap.add_argument('--instances', type=int, default=16)
    ap.add_argument('--cc', default=os.environ.get('CC', 'clang'))
    ap.add_argument('--arch', action='append', default=[])
    ap.add_argument('--opt', default='-O2')
    ap.add_argument('--objcopy', default='llvm-objcopy')
    ap.add_argument('--nm', default='llvm-nm')
    ap.add_argument('--lib', default='llvm-lib')
    ap.add_argument('--windows', action='store_true', help='Windows build (automatic on Windows)')
    a = ap.parse_args()
    if os.name == 'nt' or a.windows:
        return build_windows(a)
    mac = platform.system() == 'Darwin'
    archs = a.arch or ([platform.machine()] if mac else [None])
    srcs = [l.strip() for l in open(os.path.join(ROOT, 'port', 'sources.txt')) if l.strip()]
    srcs += ['port/src/fmd_engine.c', 'port/src/fmd_ff.c', 'port/src/fmd_hw.c', 'port/src/fmd_stubs.c', 'port/src/fmd_fxbuses.c']
    # -fno-common: uninitialised globals must not become "common" symbols, which the linker merges
    # across files - that would make all engine copies share one state
    flags = ['-std=gnu11', '-DFMD_DESKTOP', a.opt, '-w', '-fno-strict-aliasing', '-fwrapv', '-fPIC', '-fno-common',
             '-fvisibility=hidden', '-I' + os.path.join(ROOT, 'port', 'include'), '-I' + os.path.join(ROOT, 'firmware', 'Inc')]
    if mac: flags += ['-mmacosx-version-min=' + os.environ.get('MACOSX_DEPLOYMENT_TARGET', '10.13')]
    os.makedirs(a.out, exist_ok=True)
    finals = []
    for k in range(a.instances):
        finals.append(os.path.join(a.out, f'fmd_engine_{k}.o'))
    for arch in archs:
        tag = arch or 'host'
        odir = os.path.join(a.out, 'obj_' + tag); os.makedirs(odir, exist_ok=True)
        af = ['-arch', arch] if (mac and arch) else []
        objs = []
        for s in srcs:
            o = os.path.join(odir, s.replace('/', '_')[:-2] + '.o')
            src = os.path.join(ROOT, s)
            if not os.path.exists(o) or os.path.getmtime(o) < os.path.getmtime(src) or True:
                run([a.cc] + af + flags + ['-c', src, '-o', o])
            objs.append(o)
        for k in range(a.instances):
            api_o = os.path.join(odir, f'fmd_api_{k}.o')
            run([a.cc] + af + flags + [f'-DFMD_API_NAME=fmd_api_{k}', '-c', os.path.join(ROOT, 'port/src/fmd_api.c'), '-o', api_o])
            out = os.path.join(odir, f'fmd_engine_{k}.o')
            if mac:
                # export only this copy's table (everything else becomes local to the copy)
                run(['ld', '-r', '-arch', arch, '-exported_symbol', f'_fmd_api_{k}', '-o', out, api_o] + objs)
            else:
                run(['ld', '-r', '-o', out, api_o] + objs)
                run(['objcopy', '--localize-hidden', out])
    # every copy must define exactly one global symbol, its table; anything else would be shared
    for arch in archs:
        for k in range(a.instances):
            o = os.path.join(a.out, 'obj_' + (arch or 'host'), f'fmd_engine_{k}.o')
            cmd = ['nm', '-gU', o] if mac else ['nm', '-g', '--defined-only', o]
            syms = [l.split()[-1] for l in subprocess.run(cmd, capture_output=True, text=True).stdout.splitlines() if l.strip()]
            expect = (f'_fmd_api_{k}' if mac else f'fmd_api_{k}')
            if syms != [expect]:
                sys.stderr.write(f'engine copy {k} ({arch}) exports {len(syms)} symbols, expected only {expect}: {syms[:10]}\n')
                sys.exit(1)
    for k in range(a.instances):
        parts = [os.path.join(a.out, 'obj_' + (arch or 'host'), f'fmd_engine_{k}.o') for arch in archs]
        if mac and len(parts) > 1:
            run(['lipo', '-create'] + parts + ['-output', finals[k]])
        else:
            run(['cp', parts[0], finals[k]])
    with open(os.path.join(a.out, 'fmd_engines.c'), 'w') as f:
        f.write('/* generated by build_engines.py */\n#include "fmd_api.h"\n')
        for k in range(a.instances): f.write(f'extern const FmdApi fmd_api_{k};\n')
        f.write(f'const int fmd_engine_count = {a.instances};\nconst FmdApi* const fmd_engines[{a.instances}] = {{\n')
        f.write(',\n'.join(f'  &fmd_api_{k}' for k in range(a.instances)) + '\n};\n')
    print('built', a.instances, 'engine copies for', ','.join(t or 'host' for t in archs))

def srcs_list():
    srcs = [l.strip() for l in open(os.path.join(ROOT, 'port', 'sources.txt')) if l.strip()]
    return srcs + ['port/src/fmd_engine.c', 'port/src/fmd_ff.c', 'port/src/fmd_hw.c', 'port/src/fmd_stubs.c', 'port/src/fmd_fxbuses.c']

def write_table(out, n):
    with open(os.path.join(out, 'fmd_engines.c'), 'w') as f:
        f.write('/* generated by build_engines.py */\n#include "fmd_api.h"\n')
        for k in range(n): f.write(f'extern const FmdApi fmd_api_{k};\n')
        f.write(f'const int fmd_engine_count = {n};\nconst FmdApi* const fmd_engines[{n}] = {{\n')
        f.write(',\n'.join(f'  &fmd_api_{k}' for k in range(n)) + '\n};\n')

def defined_symbols(nm, objs):
    r = subprocess.run([nm, '--extern-only', '--defined-only', '--format=just-symbols'] + objs, capture_output=True, text=True)
    if r.returncode != 0:
        sys.stderr.write(r.stderr); sys.exit(1)
    return [l.strip() for l in r.stdout.splitlines() if l.strip() and not l.endswith(':')]

def build_windows(a):
    """clang-cl objects, one renamed set per copy, all in fmd_engines_win.lib (x64, static CRT /MT)."""
    from concurrent.futures import ThreadPoolExecutor
    cc = a.cc if 'clang-cl' in os.path.basename(a.cc).lower() else 'clang-cl'
    opt = '/O2' if a.opt == '-O2' else a.opt
    flags = ['/nologo', '/c', '/MT', opt, '/w', '/DFMD_DESKTOP', '/D_USE_MATH_DEFINES', '/clang:-std=gnu11', '/clang:-fwrapv',
             '/clang:-fno-strict-aliasing', '/clang:-fno-common',
             '-I' + os.path.join(ROOT, 'port', 'include'), '-I' + os.path.join(ROOT, 'firmware', 'Inc')]
    os.makedirs(a.out, exist_ok=True)
    odir = os.path.join(a.out, 'obj_win'); os.makedirs(odir, exist_ok=True)
    srcs = srcs_list() + ['port/src/fmd_hostfs_win.c']
    jobs = os.cpu_count() or 4
    def compile_one(args):
        src, obj, extra = args
        run([cc] + flags + extra + [os.path.join(ROOT, src), '/Fo' + obj])
        return obj
    work = [(s, os.path.join(odir, s.replace('/', '_')[:-2] + '.obj'), []) for s in srcs]
    work += [('port/src/fmd_api.c', os.path.join(odir, f'fmd_api_{k}.obj'), [f'/DFMD_API_NAME=fmd_api_{k}'])
             for k in range(a.instances)]
    with ThreadPoolExecutor(jobs) as ex:
        list(ex.map(compile_one, work))
    objs = [w[1] for w in work[:len(srcs)]]
    # every symbol the engine defines gets a per-copy name; library functions it only uses keep theirs
    syms = set(defined_symbols(a.nm, objs))
    if any(x.startswith('fmd_api_') for x in syms):
        sys.stderr.write('an engine source defines an fmd_api_ symbol\n'); sys.exit(1)
    # plus what the table files define besides the table itself (string constants and the like)
    syms |= {x for x in defined_symbols(a.nm, [w[1] for w in work[len(srcs):]]) if not x.startswith('fmd_api_')}
    syms = sorted(syms)
    renamed = []
    def make_copy(k):
        cdir = os.path.join(odir, f'copy{k}'); os.makedirs(cdir, exist_ok=True)
        mp = os.path.join(cdir, 'rename.txt')
        with open(mp, 'w') as f:
            for x in syms: f.write(f'{x} fmd{k}__{x}\n')
        outs = []
        for o in objs + [os.path.join(odir, f'fmd_api_{k}.obj')]:
            out = os.path.join(cdir, f'c{k}_' + os.path.basename(o))
            run([a.objcopy, '--redefine-syms=' + mp, o, out]); outs.append(out)
        # this copy may define only its own renamed symbols plus its table
        for x in defined_symbols(a.nm, outs):
            if not (x.startswith(f'fmd{k}__') or x == f'fmd_api_{k}'):
                sys.stderr.write(f'engine copy {k} defines a shared symbol: {x}\n'); sys.exit(1)
        return outs
    with ThreadPoolExecutor(jobs) as ex:
        for outs in ex.map(make_copy, range(a.instances)): renamed += outs
    # the reverb keeps its buffers as half floats; on x64 clang converts them with compiler-rt helpers
    # (__extendhfsf2, __truncsfhf2), which the MSVC runtime lacks, so LLVM's builtins go into the library
    import glob
    rdir = subprocess.run([cc, '/clang:-print-resource-dir'], capture_output=True, text=True).stdout.strip()
    rt = (glob.glob(os.path.join(rdir, 'lib', 'windows', 'clang_rt.builtins-x86_64.lib')) +
          glob.glob(os.path.join(rdir, 'lib', 'x86_64-pc-windows-msvc', 'clang_rt.builtins.lib')))
    if not rt:
        sys.stderr.write('clang_rt.builtins for x64 not found under ' + rdir + '\n'); sys.exit(1)
    renamed.append(rt[0])
    lib = os.path.join(a.out, 'fmd_engines_win.lib')
    rsp = os.path.join(a.out, 'lib_inputs.rsp')
    with open(rsp, 'w') as f: f.write('\n'.join('"' + o + '"' for o in renamed))
    if os.path.exists(lib): os.remove(lib)
    run([a.lib, '/nologo', '/out:' + lib, '@' + rsp])
    write_table(a.out, a.instances)
    print('built', a.instances, 'engine copies for Windows x64 (' + str(len(syms)) + ' symbols renamed per copy)')

if __name__ == '__main__':
    main()
