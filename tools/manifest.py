#!/usr/bin/env python3
"""The file manifest of the port: build/manifest/files.tsv, one row for every file a card is to hold.

    name <TAB> where <TAB> one column for each platform of build/platforms/*.conf <TAB> note

where:   the directory text setup copies the file to (the names of [WinntDirectories] of layout.inf), "source" for
         a file that stays in the setup source, or "card:/DIR" for what is beside it on the card.
column:  where the file comes from on that platform, or why it is not there:
         comp:PATH      a component of build/xp-components.lst (obj/xp/cache/owner)
         wine:MODULE    a module of third_party/wine/MODULES
         driver:NAME    a driver of the port (drivers/NAME)
         cd             a data file of the XP CD (pixp-build/xpcd/files)
         ws03cd         a data file of the Server 2003 CD (pixp-build/xpcd/extra, build/make-ws03help.sh); a build without
                        that CD goes without it
         port:PATH      a file of the repository put on the card as it is (drivers/inf/...)
         card           made by the card stage (catalogs, the lists of setup, loaders, firmware)
         tree           a directory of the card taken whole (the note says of what)
         gap:REASON     the platform is to have it and has not: "unresolved", "not built", or words of a person
         -              not a file of this platform (the note says why)
note:    words of a person. "unresolved-ok: REASON" in it lets the file ship though its image links with names
         unresolved (check passes it).

Commands (PLATFORM: a name of build/platforms; every path comes from its .conf):
    manifest.py seed  [--card PLATFORM=IMAGE ...]    write the manifest from what the cards and trees hold now;
                                                     columns a person has set ("-", "gap:" with words) are kept
    manifest.py column PLATFORM like=OTHER [layout=FILE]   the column of one platform that has no card yet, from its
                                                     lists; the other columns stay
    manifest.py check PLATFORM                       before a card: every row of the platform is there to be put
                                                     on it (its image built and linked whole, its data file there)
    manifest.py verify PLATFORM IMAGE                a card against the manifest: files the manifest wants that
                                                     the card lacks, files on the card the manifest does not know
    manifest.py diff PLATFORM PLATFORM               what one platform ships that the other does not
    manifest.py stats
check and verify end with status 1 when they find something. Logs: $PIXP_LOGS/manifest-*.log
"""
import os, re, subprocess, sys, time

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MANIFEST = os.path.join(REPO, 'build', 'manifest', 'files.tsv')
CODE = ('.dll', '.exe', '.sys', '.ocx', '.cpl', '.ax', '.drv', '.ime', '.scr', '.tsp', '.acm', '.com', '.ds')


def _setting(name):
    """A setting of the build: the environment's, or the one build/local.conf gives it (NAME=value)."""
    if os.environ.get(name): return os.environ[name]
    try:
        for line in open(os.path.join(REPO, 'build', 'local.conf')):
            m = re.match(r'\s*(?:export\s+)?' + name + r'=(.*)$', line)
            if m: return os.path.expandvars(os.path.expanduser(m.group(1).strip().strip('"').strip("'")))
    except OSError:
        pass
    return ''


def platforms():
    """The platforms, in the order of their files' names: {name: {KEY: value}} of build/platforms/NAME.conf."""
    d = os.path.join(REPO, 'build', 'platforms'); out = {}
    for f in sorted(os.listdir(d)):
        if not f.endswith('.conf'): continue
        c = {}
        for line in open(os.path.join(d, f)):
            m = re.match(r'\s*([A-Z_0-9]+)=(.*)$', line)
            if not m: continue
            # (${NAME:-default}, as the shell reads it: the build directory is PIXP_BUILD of the environment or
            # of build/local.conf, and the scripts and this program have to mean the same place by it)
            v = re.sub(r'\$\{([A-Z_0-9]+):-([^}]*)\}', lambda g: _setting(g.group(1)) or g.group(2), m.group(2).strip().strip('"'))
            c[m.group(1)] = os.path.expandvars(os.path.expanduser(v))
        out[f[:-5]] = c
    return out


def log(name, lines):
    d = os.environ.get('PIXP_LOGS', os.path.expanduser('~/pixp-build/logs')); os.makedirs(d, exist_ok=True)
    p = os.path.join(d, 'manifest-%s-%s.log' % (name, time.strftime('%Y%m%d-%H%M%S')))
    open(p, 'w').write('\n'.join(lines) + '\n'); return p


def read_layout(path):
    """layout.inf: {name: directory} of its [SourceDisksFiles] sections (those of other machines left out)."""
    dirs, files, sect, own = {}, {}, None, os.path.basename(os.path.dirname(os.path.dirname(path)))
    raw = open(path, 'rb').read()
    text = raw.decode('utf-16') if raw[:2] in (b'\xff\xfe', b'\xfe\xff') else raw.decode('latin-1')
    for line in text.splitlines():
        line = line.split(';')[0].strip()
        if not line: continue
        m = re.match(r'\[(.*)\]$', line)
        if m: sect = m.group(1).lower(); continue
        if '=' not in line: continue
        k, v = [x.strip() for x in line.split('=', 1)]
        if sect == 'winntdirectories': dirs[k] = v.strip('"')
        elif sect and sect.startswith('sourcedisksfiles') and sect not in ('sourcedisksfiles.x86', 'sourcedisksfiles.ia64', 'sourcedisksfiles.amd64'):
            f = v.split(',')
            files[k.lower()] = f[7].strip() if len(f) > 7 else ''
    return {n: (dirs.get(c, 'source') if c else 'source') for n, c in files.items()}


EMPTY = set()        # the files of a card that rb-cli lists with no bytes: (path, name)


def rb_ls(image, path):
    r = subprocess.run(['rb-cli', 'ls', image, path], capture_output=True, text=True)
    # (a card that cannot be read is an error, not a card without files: "seed" made a gap of every row from it)
    if r.returncode != 0:
        sys.exit('manifest: rb-cli ls %s %s failed: %s' % (image, path, (r.stderr or r.stdout).strip()[:200]))
    out = []
    for line in r.stdout.splitlines():
        p = line.split(None, 2)
        if len(p) == 3 and p[0] == 'FILE' and p[1] == '0': EMPTY.add((path, p[2].strip().lower()))
        if len(p) == 3 and p[0] in ('FILE', 'DIR'): out.append((p[0], p[2].strip()))
        elif len(p) == 2 and p[0] == 'DIR': out.append(('DIR', p[1].strip()))
    return out


def card_files(image, srcdir):
    """What a card holds: {(where, name)}: the setup source (and its system32), the files of the root, and each
    other directory as one entry."""
    img = image + '@1'; out = set()
    for kind, n in rb_ls(img, '/'):
        if kind == 'FILE': out.add(('card:/', n.lower()))
        elif n.lower() != srcdir.lower(): out.add(('card:/', n.lower() + '/'))
    for kind, n in rb_ls(img, '/' + srcdir):
        if kind == 'FILE': out.add(('source', n.lower()))
        elif n.lower() == 'system32':
            for k2, n2 in rb_ls(img, '/' + srcdir + '/' + n):
                if k2 == 'FILE': out.add(('source', 'system32/' + n2.lower()))
        else: out.add(('source', n.lower() + '/'))
    return out


def source_of(name, conf):
    """Where a file on a card of this platform comes from."""
    obj = conf['OBJ']; base = os.path.basename(name)
    o = os.path.join(obj, 'xp', 'cache', 'owner', base)
    img = os.path.join(obj, 'xp', 'image')
    stem = base.rsplit('.', 1)[0]
    names = conf.setdefault('_images', {n.lower(): n for n in os.listdir(img)} if os.path.isdir(img) else {})
    # (a module of Wine by the list of the files it was built of, unless a component has made the image since:
    # msvcp60.dll, Wine's until XP's own library built, kept its list, and read as Wine's on 2026-12-24)
    oc = open(o).read().strip() if os.path.isfile(o) else ''
    if stem + '.wine-files' in names and base.endswith(CODE) and (not oc or oc.startswith('wine:')):
        mods = conf.setdefault('_wine', {os.path.basename(l.split()[0]).replace('.ocx', ''): l.split()[0]
                                         for l in open(os.path.join(REPO, 'third_party/wine/MODULES')) if l.strip() and not l.startswith('#')})
        return 'wine:' + mods.get(stem, 'dlls/' + stem + ' (not in MODULES)')
    if os.path.isfile(o):
        c = open(o).read().strip()
        if c.startswith('drivers/raspi/'): return 'driver:' + c[len('drivers/raspi/'):]
        return ('wine:' + c[5:]) if c.startswith('wine:') else 'comp:' + c
    for d in ('drivers/inf', 'drivers/inf/' + conf.get('INFDIR', '')):
        if os.path.isfile(os.path.join(REPO, d, base)): return 'port:' + d.rstrip('/') + '/' + base
    if base in names and base.endswith(CODE): return 'comp:? (image with no owner recorded)'
    cd = conf.setdefault('_cd', {n.lower() for n in os.listdir(conf['XPCD'])} if os.path.isdir(conf.get('XPCD', '')) else set())
    if base in cd: return 'cd'
    if base in names: return 'comp:? (image with no owner recorded)'
    return 'card'


def gap_of(name, conf):
    img = os.path.join(conf['OBJ'], 'xp', 'image'); names = conf.get('_images') or {}
    stem = name.rsplit('.', 1)[0]
    u = names.get(stem + '.unresolved')
    if name in names and u and os.path.getsize(os.path.join(img, u)) > 0: return 'gap:unresolved'
    if name in names: return 'gap:built, not put on the card'
    return 'gap:not built'


def load():
    rows, head = {}, None
    if not os.path.isfile(MANIFEST): return None, rows
    for line in open(MANIFEST, encoding='utf-8'):
        if line.startswith('#') or not line.strip(): continue
        f = line.rstrip('\n').split('\t')
        if head is None: head = f; continue
        rows[f[0]] = dict(zip(head, f))
    return head, rows


def save(plats, rows):
    os.makedirs(os.path.dirname(MANIFEST), exist_ok=True)
    head = ['name', 'where'] + list(plats) + ['note']
    with open(MANIFEST + '.new', 'w', encoding='utf-8') as o:
        o.write('# The files of the port, by platform: tools/manifest.py (its head says what the columns hold).\n')
        o.write('# Seeded by "manifest.py seed"; a column set to "-" or to "gap:" with a reason in words is kept by it.\n')
        o.write('\t'.join(head) + '\n')
        for k in sorted(rows):
            r = rows[k]; o.write('\t'.join(r.get(h, '') for h in head) + '\n')
    os.replace(MANIFEST + '.new', MANIFEST)


def kept(v):
    """A column a person has set: not for this platform, or a gap with a reason other than the seeded ones."""
    return v == '-' or (v.startswith('gap:') and v not in ('gap:unresolved', 'gap:not built', 'gap:built, not put on the card', 'gap:not in the lists of this platform'))


def seed(args):
    plats = platforms(); cards = dict(a.split('=', 1) for a in args if '=' in a)
    _, old = load(); rows = {}
    for p, conf in plats.items():
        lay = read_layout(os.path.join(conf['OBJ'], 'xp', 'setup', 'layout.inf'))
        have = card_files(cards[p], conf['SRCDIR']) if p in cards else set()
        onc = {n: w for w, n in have}
        for n, where in lay.items():
            r = rows.setdefault(n, {'name': n, 'where': where, 'note': ''})
            if r['where'].startswith(('source', 'card:')) and where != 'source': r['where'] = where
            r[p] = source_of(n, conf) if (n in onc or p not in cards) else gap_of(n, conf)
        for w, n in have:
            if n in lay: continue
            r = rows.setdefault(n, {'name': n, 'where': w, 'note': ''})
            r[p] = 'tree' if n.endswith('/') else source_of(n, conf)
    rules = []
    nf = os.path.join(os.path.dirname(MANIFEST), 'not-for.tsv')
    if os.path.isfile(nf):
        for line in open(nf):
            f = line.rstrip('\n').split('\t')
            if len(f) == 3 and not line.startswith('#'): rules.append((re.compile(f[0]), f[1], f[2]))
    for k, r in rows.items():
        for rx, p, why in rules:
            if rx.search(k) and p in plats: r[p] = '-'; r['note'] = r['note'] or why
        o = old.get(k, {})
        if o.get('note'): r['note'] = o['note']
        for p in plats:
            if kept(o.get(p, '')): r[p] = o[p]
            # (in the lists of one platform alone: for the other it is a gap until a person says it is not its file)
            if r.get(p) != '-': r.setdefault(p, 'gap:not in the lists of this platform')
    save(plats, rows); stats([])


def column(args):
    """column P like=Q [layout=FILE]: the column of platform P alone, the others untouched: a platform that has lists
    of setup and no card yet. What its lists name comes from where the build has it, or is a gap; what is beside the
    lists on a card (loaders, catalogs, trees) is taken to be as on Q; not-for.tsv says what is not its file."""
    p = args[0]; o = dict(a.split('=', 1) for a in args[1:]); q = o['like']; plats = platforms(); conf = plats[p]; _, rows = load()
    lay = read_layout(o.get('layout') or os.path.join(conf['OBJ'], 'xp', 'setup', 'layout.inf'))
    rules = [f for f in (l.rstrip('\n').split('\t') for l in open(os.path.join(os.path.dirname(MANIFEST), 'not-for.tsv')) if not l.startswith('#')) if len(f) == 3]
    for n, where in lay.items():
        if n not in rows: rows[n] = {'name': n, 'where': where, 'note': '', **{x: 'gap:not in the lists of this platform' for x in plats if x != p}}
    for n, r in rows.items():
        as_q = r.get(q, '-')
        if any(f[1] == p and re.search(f[0], n) for f in rules): r[p] = '-'
        elif kept(r.get(p, '')): pass
        elif n in lay:
            s = source_of(n, conf)
            r[p] = gap_of(n, conf) if s == 'card' and as_q != 'card' else s
        else: r[p] = as_q if as_q.split(':')[0] in ('-', 'card', 'tree', 'port', 'cd', 'ws03cd') else 'gap:not in the lists of this platform'
        for f in rules:
            if re.search(f[0], n) and f[1] in plats: r[f[1]] = '-'; r['note'] = r.get('note') or f[2]
    save(plats, rows); stats([])


def stats(args):
    head, rows = load(); plats = platforms()
    for p in plats:
        c = {}
        for r in rows.values():
            k = r.get(p, '').split(':')[0]; c[k] = c.get(k, 0) + 1
        print('%-6s %5d rows: %s' % (p, len(rows), ', '.join('%s %d' % (k, c[k]) for k in sorted(c))))


def wanted(rows, p):
    extra = os.path.join(os.path.dirname(platforms()[p].get('XPCD', '')), 'extra'); out = {}; without = []
    for k, r in rows.items():
        s = r.get(p, '-')
        if s == '-' or s.startswith('gap:'): continue
        if s == 'ws03cd' and not os.path.isfile(os.path.join(extra, k)): without.append(k); continue
        out[k] = r
    if without and not wanted.__dict__.setdefault('told', False):
        wanted.told = True; print('%s: without a Server 2003 CD, left out: %s' % (p, ' '.join(sorted(without))))
    return out


def check(args):
    p = args[0]; conf = platforms()[p]; _, rows = load(); bad = []
    img = os.path.join(conf['OBJ'], 'xp', 'image'); names = {n.lower(): n for n in os.listdir(img)}
    cd = {n.lower() for n in os.listdir(conf['XPCD'])} if os.path.isdir(conf.get('XPCD', '')) else set()
    for n, r in sorted(wanted(rows, p).items()):
        s = r[p]; base = os.path.basename(n); stem = base.rsplit('.', 1)[0]
        if s.startswith(('comp:', 'wine:', 'driver:')):
            if base not in names: bad.append('%s\tno image (%s)' % (n, s)); continue
            u = names.get(stem + '.unresolved')
            if u and os.path.getsize(os.path.join(img, u)) > 0 and 'unresolved-ok' not in r.get('note', ''): bad.append('%s\tunresolved names (%s)' % (n, s))
        elif s == 'cd':
            if base not in cd and base not in names: bad.append('%s\tno data file of the CD' % n)
        elif s.startswith('port:'):
            if not os.path.isfile(os.path.join(REPO, s[5:])): bad.append('%s\tno %s' % (n, s[5:]))
    gaps = sum(1 for r in rows.values() if r.get(p, '').startswith('gap:'))
    path = log('check-' + p, bad)
    print('%s: %d rows to ship, %d not ready, %d gaps on record (%s)' % (p, len(wanted(rows, p)), len(bad), gaps, path))
    for b in bad[:40]: print('   ' + b)
    return 1 if bad else 0


def verify(args):
    p, image = args[0], args[1]; conf = platforms()[p]; _, rows = load()
    have = card_files(image, conf['SRCDIR']); onc = {n for w, n in have}
    want = set(wanted(rows, p)); known = set(rows)
    missing = sorted(want - onc); unknown = sorted(onc - known)
    gapped = sorted(n for n, r in rows.items() if r.get(p, '').startswith('gap:') and n in onc)
    path = log('verify-' + p, ['MISSING ' + n for n in missing] + ['UNKNOWN ' + n for n in unknown] + ['GAP-BUT-THERE ' + n for n in gapped])
    print('%s: %d files on the card; %d the manifest wants are missing, %d are not in the manifest, %d recorded as gaps are there (%s)'
          % (p, len(onc), len(missing), len(unknown), len(gapped), path))
    for t, l in (('missing', missing), ('unknown', unknown)):
        if l: print('   %s: %s' % (t, ' '.join(l[:60]) + (' ...' if len(l) > 60 else '')))
    # (a name is not a file: one of the setup source that has no bytes and is code, an INF or a catalog was cut
    # when the card was put together. Tag files and a few data files of the CD are empty by right.)
    src = '/' + conf['SRCDIR']
    cut = sorted(n for d, n in EMPTY if d.lower().startswith(src.lower()) and n.endswith(CODE + ('.inf', '.cat', '.hiv', '.nls', '.sif')))
    if cut: print('   EMPTY on the card (%d): %s' % (len(cut), ' '.join(cut[:40])))
    return 1 if missing or unknown or cut else 0


def diff(args):
    a, b = args[0], args[1]; _, rows = load()
    for x, y in ((a, b), (b, a)):
        l = sorted(n for n, r in rows.items() if r.get(x, '-') not in ('-',) and not r.get(x, '').startswith('gap:')
                   and r.get(y, '').startswith('gap:'))
        print('%s ships and %s has as a gap: %d' % (x, y, len(l)))
        by = {}
        ls = set(l)
        for n, r in rows.items():
            if n in ls: by.setdefault(r[y], []).append(n)
        for k in sorted(by): print('   %s (%d): %s' % (k, len(by[k]), ' '.join(sorted(by[k])[:25]) + (' ...' if len(by[k]) > 25 else '')))
    # (and a file both ship from different kinds of source: the CD's data on one, the build's own on the other.
    # luna.mst was such a file on 2026-12-24: the 32-bit card had the CD's, which the port's uxtheme refuses)
    kind = lambda v: v.split(':')[0]
    odd = sorted(n for n, r in rows.items() if kind(r.get(a, '-')) in ('cd', 'comp', 'wine', 'driver', 'port')
                 and kind(r.get(b, '-')) in ('cd', 'comp', 'wine', 'driver', 'port') and kind(r[a]) != kind(r[b]) and 'source-differs-ok' not in r.get('note', ''))
    print('shipped by both from different kinds of source: %d' % len(odd))
    for n in odd[:60]: print('   %-22s %s: %s | %s: %s' % (n, a, rows[n][a][:50], b, rows[n][b][:50]))
    return 0


if __name__ == '__main__':
    cmds = {'seed': seed, 'column': column, 'check': check, 'verify': verify, 'diff': diff, 'stats': stats}
    if len(sys.argv) < 2 or sys.argv[1] not in cmds: sys.exit(__doc__)
    a = [x for x in sys.argv[2:] if x != '--card']
    sys.exit(cmds[sys.argv[1]](a) or 0)
