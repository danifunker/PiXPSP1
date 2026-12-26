#!/usr/bin/env python3
"""scriptmap.py [--check]: write build/README.md and tools/README.md, the map of the scripts of the build.

For every script of build/ and tools/: which group it belongs to and what it is for (the first sentence of the
comment at its head). The group is worked out from who runs whom, comments left out:
  stage        run by build/pixp.sh or build/make-card.sh, directly or through a script they run
  by hand      part of making the system, run by no stage: a step of a build from nothing, a package, a fetch
  NT 4.0       the build of the NT 4.0 port this one grew from (build-nt.sh, build-update.sh, ...): still what
               makes the host tools of the build (pe2img, mc, the MIDL preprocessor)
  aid          for the person porting: scans, comparisons, test builds
With --check nothing is written: status 1 if a README is not what would be written (run it before a commit
that adds or removes a script).
"""
import os, re, subprocess, sys
REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
os.chdir(REPO)
files = [f for f in subprocess.run(['git', 'ls-files', '-co', '--exclude-standard'], capture_output=True, text=True).stdout.split('\n') if f and os.path.exists(f)]
SCRIPT = re.compile(r'\.(sh|pl|py|pm|conf|gdb)$')
code, head = {}, {}
for f in files:
    if SCRIPT.search(f) and f.split('/')[0] in ('build', 'scripts', 'tools', 'apps', 'sdk', 'sign', 'sdcard'):
        t = open(f, errors='replace').read()
        code[f] = '\n'.join(l for l in t.split('\n') if not l.lstrip().startswith('#'))
        c = []
        for l in t.split('\n')[1:60]:
            s = l.strip()
            if s.startswith('#!') or s in ('', '"""', "'''") or re.match(r'^(set |use |import |cd |\. )', s):
                if c: break
                continue
            if s.startswith('#') or (c and not re.match(r'^[A-Za-z_]+\s*[=(]', s)) or s.startswith('"""'):
                c.append(s.lstrip('#').strip().strip('"'))
            elif c: break
            else: break
        text = ' '.join(x for x in c if x)
        text = re.sub(r'^\S+\.(sh|pl|py)\b[^:]{0,60}:\s*', '', text)
        m = re.match(r'(.{20,220}?[.:;])(\s|$)', text)
        head[f] = (m.group(1) if m else text[:200]).rstrip(':;').replace('|', '/')
by = {}
for f in code: by.setdefault(os.path.basename(f), []).append(f)
def refs(f):
    out = set()
    for b, ps in by.items():
        if re.search(r'(?<![A-Za-z0-9_\-])' + re.escape(b) + r'(?![A-Za-z0-9_])', code[f]):
            out.update(p for p in ps if p != f)
    return out
R = {f: refs(f) for f in code}
def closure(roots):
    seen, todo = set(), [r for r in roots if r in code]
    while todo:
        f = todo.pop()
        if f not in seen:
            seen.add(f); todo += list(R[f] - seen)
    return seen
STAGE = closure(['build/pixp.sh', 'build/make-card.sh'] + [f for f in code if f.startswith('build/platforms/')] + ['tools/manifest.py', 'scripts/common.sh'])
NT4 = closure(['build/build-nt.sh', 'build/build-all.sh', 'build/build-update.sh', 'build/build-extras.sh', 'build/build-sdktools.sh', 'build/make-sdk.sh']) - STAGE
AID = closure([f for f in code if f.startswith('scripts/')] + ['build/xpscan.sh', 'build/build-xpdeps.sh', 'build/build-xporder.sh', 'build/xp-check.sh', 'build/run.sh']) - STAGE - NT4
def group(f):
    return 'stage' if f in STAGE else 'NT 4.0' if f in NT4 else 'aid' if f in AID else 'by hand'
ORDER = ['stage', 'by hand', 'NT 4.0', 'aid']
TITLE = {'stage': 'Run by a stage of `build/pixp.sh` (or by `build/make-card.sh`)',
         'by hand': 'Run by hand: steps of a build from nothing, packages, fetches',
         'NT 4.0': 'The NT 4.0 build this port grew from (it still makes the host tools)',
         'aid': 'Aids for porting and testing'}
def page(d, intro):
    rows = sorted(f for f in code if f.startswith(d + '/') and not f.startswith('build/platforms/'))
    o = ['# ' + d + '/', '', intro, '',
         'This file is written by `tools/scriptmap.py` from the scripts themselves: who runs whom, and the first',
         'sentence of each script\'s own comment. Do not edit it; run the tool after adding or removing a script.', '',
         '| Group | Scripts |', '|---|---|'] + ['| %s | %d |' % (TITLE[g], sum(1 for f in rows if group(f) == g)) for g in ORDER] + ['']
    for g in ORDER:
        sel = [f for f in rows if group(f) == g]
        if not sel: continue
        o += ['## ' + TITLE[g], '', '| Script | What it is for |', '|---|---|']
        o += ['| `%s` | %s |' % (f[len(d) + 1:], head.get(f, '') or '(no comment at its head)') for f in sel] + ['']
    return '\n'.join(o)
PAGES = {
    'build/README.md': page('build', 'The scripts that make the system and its cards. The way in is `build/pixp.sh --platform arm|arm64 STAGE...`\n(its head lists the stages) and `build/make-card.sh` for a card; a platform is a file of `build/platforms/`,\nwhat it ships is `build/manifest/files.tsv`. The scripts run in a build tree, a copy of this repository that\n`pixp.sh` brings up to date before each run.'),
    'tools/README.md': page('tools', 'Programs the build scripts call, and ones run by hand: readers and writers of the formats of the build\n(edit scripts, INFs, catalogs, images), makers of update packages, checks.'),
}
bad = 0
for path, text in PAGES.items():
    old = open(path).read() if os.path.exists(path) else ''
    if old != text + '\n':
        bad += 1
        if '--check' in sys.argv: print('scriptmap: %s is not current' % path)
        else: open(path, 'w').write(text + '\n'); print('scriptmap: wrote %s' % path)
sys.exit(1 if bad and '--check' in sys.argv else 0)
