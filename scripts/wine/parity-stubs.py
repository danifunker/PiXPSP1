#!/usr/bin/env python3
# parity-stubs.py: step 2c of the Wine parity plan (WINE-PARITY.md): the functions of a Wine module that do
# nothing but say FIXME and fail (E_NOTIMPL, E_FAIL, a FALSE/0/NULL return), and whether XP's source trees
# call them. A stub is found by its body: short (at most MAXLINES lines), with a FIXME, and a return of one of
# those values. Its method name is the part of the C name after the last "_" (Wine names a COM method
# Object_Method) or the whole name for an export.
#   parity-stubs.py MODULEDIR... [-t TREE...]     a TSV: module, function, method, file:line, callers found
#     -t TREE...   directories searched for "->METHOD(", ".METHOD(" (C++ and script) and "METHOD(" of an
#                  export; the count of files and the first three are printed (none: "-")
import os, re, subprocess, sys

MAXLINES = 12
FAIL = re.compile(r'return\s+(E_NOTIMPL|E_FAIL|FALSE|0|NULL|S_FALSE|DISP_E_MEMBERNOTFOUND|CO_E_NOTINITIALIZED)\s*;')
HEAD = re.compile(r'^(?:static\s+)?(?:HRESULT|BOOL|ULONG|LONG|DWORD|INT|int|void\s*\*|LPVOID|UINT|HANDLE)\s+(?:WINAPI\s+|CDECL\s+|__cdecl\s+)?([A-Za-z_][A-Za-z0-9_]*)\s*\(')

def stubs(path):
    lines = open(path, encoding='latin-1').read().split('\n')
    i = 0
    while i < len(lines):
        m = HEAD.match(lines[i])
        if not m:
            i += 1
            continue
        name, start = m.group(1), i
        j = i
        while j < len(lines) and '{' not in lines[j] and ';' not in lines[j]:
            j += 1
        if j >= len(lines) or ';' in lines[j] and '{' not in lines[j]:
            i = j + 1
            continue
        depth, k = 0, j
        while k < len(lines):
            depth += lines[k].count('{') - lines[k].count('}')
            if depth <= 0 and k > j or depth <= 0 and lines[k].count('}'):
                break
            k += 1
        body = '\n'.join(lines[j:k + 1])
        if k - j <= MAXLINES and 'FIXME' in body and FAIL.search(body):
            yield name, start + 1
        i = k + 1

def callers(method, trees, export):
    if not trees or len(method) < 4:
        return []
    def grep(pat, incs):
        cmd = ['grep', '-rlE'] + ['--include=' + i for i in incs] + [pat] + trees
        return subprocess.run(cmd, capture_output=True, text=True).stdout.split()
    m = re.escape(method)
    scripts = grep(r'\.%s\b' % m, ['*.js', '*.vbs', '*.htm', '*.html', '*.hta', '*.wsc', '*.wsf', '*.inc'])
    code = grep((r'(->|\.|\b)%s\s*\(' if export else r'(->|\.)%s\s*\(') % m, ['*.c', '*.cpp', '*.cxx', '*.h', '*.hxx'])
    return scripts + code

def main():
    args, trees = sys.argv[1:], []
    if '-t' in args:
        k = args.index('-t'); trees = args[k + 1:]; args = args[:k]
    print('module\tfunction\tmethod\twhere\tcallers')
    for d in args:
        mod = os.path.basename(d.rstrip('/'))
        for f in sorted(os.listdir(d)):
            if not f.endswith('.c'):
                continue
            for name, line in stubs(os.path.join(d, f)):
                export = '_' not in name
                method = name.rsplit('_', 1)[-1] if not export else name
                found = callers(method, trees, export)
                shown = ' '.join(os.path.relpath(p, os.path.commonpath(trees)) for p in found[:3]) if found else '-'
                print('%s\t%s\t%s\t%s:%d\t%s%s' % (mod, name, method, f, line, ('%d: ' % len(found)) if found else '', shown))

if __name__ == '__main__':
    main()
