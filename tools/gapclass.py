#!/usr/bin/env python3
"""gapclass.py [--write]: say why each row of build/manifest/files.tsv that is only "gap:not built" is not built.

A row is classified from three things, none of them a guess about the file itself:
  - which INF of the XP CD installs the file (pixp-build/xpcd/files/*.inf) and that INF's device class;
  - whether a directory of the XP or Server 2003 source tree builds a file of that name
    (TARGETNAME of every "sources"; the index is made here, pixp-build/scratch/targets-index.json);
  - the owner's decisions on whole groups (deferred, excluded, skipped: the table DECIDED below).

The reason written starts with one of a few fixed phrases, so the rows can be counted by kind:
  printer data            description files of printers (ntprint.inf): data of the CD, not shipped yet
  cannot be attached      a driver for a card or bus these machines do not have
  out by decision         a group the owner excluded, deferred or skipped
  no source               nothing in XP's or Server 2003's tree builds the file
  source not in the list  a directory of a tree builds it and is not in build/xp-components.lst: open work

Without --write it prints the count of each kind and the rows that are open work. With --write the two
platform columns of those rows are replaced (a row only one platform lacks keeps the other's entry).
"""
import collections, glob, json, os, re, sys

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BUILD = os.environ.get('PIXP_BUILD', os.path.expanduser('~/pixp-build'))
TSV = os.path.join(REPO, 'build', 'manifest', 'files.tsv')

# device classes of INFs whose hardware is a card or a bus neither a Raspberry Pi nor the virtual machines have
NO_SUCH_BUS = {
    'display': 'display adapters on PCI or AGP', 'scsiadapter': 'SCSI and RAID adapters on PCI',
    'multiportserial': 'multiport serial cards', 'tapedrive': 'tape drives', 'mediumchanger': 'media changers',
    'pcmcia': 'PC Card controllers', 'hdc': 'IDE controllers', 'fdc': 'floppy controllers', 'floppydisk': 'floppy drives',
    'battery': 'ACPI batteries', 'system': 'PC system devices (ACPI, PCI bridges of PC chipsets)', 'processor': 'x86 processors',
    'mtd': 'PC Card memory', 'legacydriver': 'legacy PC devices', 'computer': 'PC HALs', 'ports': 'serial and parallel cards',
    'media': 'sound cards and tuners on PCI or ISA', 'net': 'network adapters on PCI, ISA or PC Card',
    'infrared': 'infrared ports of PCs', 'nettrans': None, 'netservice': None, 'netclient': None,
}
# classes the owner ruled out for good, or deferred
DECIDED_CLASS = {
    '1394': 'out by decision: IEEE 1394, no such hardware (owner, 2026-11-28)',
    '61883': 'out by decision: IEEE 1394, no such hardware (owner, 2026-11-28)',
    'avc': 'out by decision: IEEE 1394, no such hardware (owner, 2026-11-28)',
    'sbp2': 'out by decision: IEEE 1394, no such hardware (owner, 2026-11-28)',
    'cdrom': 'out by decision: optical drives, no such hardware (owner, 2026-11-28)',
    'bluetooth': 'out by decision: Bluetooth deferred (owner, 2026-11-28)',
}
# INFs of groups the owner decided on, by the start of the INF's name
DECIDED = [
    (('mdac', 'msjet', 'jet', 'odbc', 'sqlsrv', 'msdasc'), 'out by decision: MDAC, Jet and ODBC deferred (owner, 2026-11-18)'),
    (('wmp', 'mplayer2', 'moviemk', 'wmfsdk', 'wmtour', 'unregmp2', 'skins'), 'out by decision: Windows Media Player and Movie Maker deferred (owner, 2026-11-18)'),
    (('au.', 'wuau', 'wupd'), 'out by decision: Windows Update excluded (owner, 2026-11-22)'),
    (('icw', 'icwnt5'), 'out by decision: Internet Connection Wizard not built (owner, GUI setup components)'),
    (('communic',), 'out by decision: HyperTerminal, Phone Dialer and Chat skipped (owner, 2026-11-23)'),
    (('dvd.',), 'out by decision: optical drives, no such hardware (owner, 2026-11-28)'),
    (('bth', 'bluetooth'), 'out by decision: Bluetooth deferred (owner, 2026-11-28)'),
    (('netnwlnk', 'netnwcli', 'nwc', 'netware'), 'out by decision: no NetWare (owner, 2026-12-11)'),
]
SKIP_INF = {'layout.inf', 'txtsetup.sif', 'dosnet.inf', 'drvindex.inf', 'syssetup.inf', 'hivesys.inf', 'hivesft.inf', 'hivedef.inf', 'hivecls.inf', 'hiveusd.inf'}
DATA_EXT = {'gpd', 'ppd', 'icm', 'ini', 'cnt', 'hlp', 'chm', 'gif', 'pcd', 'cfg', 'dat', 'bin', 'out', 'tbl', 'wbf', 't4', 'set', 'htm', 'jpg', 'ico', 'wav', 'txt', 'bud', 'ntf', 'pfm', 'gpd', 'hex', 'osp', 'aio', 'cyz', 'xml'}


def targets_index():
    path = os.path.join(BUILD, 'scratch', 'targets-index.json')
    if os.path.exists(path) and '--reindex' not in sys.argv:
        return json.load(open(path))
    ext = {'DYNLINK': 'dll', 'PROGRAM': 'exe', 'PROGLIB': 'exe', 'DRIVER': 'sys', 'EXPORT_DRIVER': 'sys', 'MINIPORT': 'sys', 'GDI_DRIVER': 'dll', 'HAL': 'dll', 'UMAPPL_NOLIB': 'exe'}
    idx = collections.defaultdict(set)
    for tree, root in (('xp', os.path.realpath(os.path.join(BUILD, 'XPSP1'))), ('ws03', os.path.realpath(os.path.join(BUILD, 'ws03')))):
        for d, _, fn in os.walk(root):
            for f in fn:
                if f.lower() not in ('sources', 'sources.inc'):
                    continue
                try:
                    t = open(os.path.join(d, f), errors='replace').read()
                except OSError:
                    continue
                m = re.search(r'^\s*TARGETNAME\s*=\s*(\S+)', t, re.M | re.I)
                if not m or '$' in m.group(1):
                    continue
                ty = re.search(r'^\s*TARGETTYPE\s*=\s*(\S+)', t, re.M | re.I)
                te = re.search(r'^\s*TARGETEXT\s*=\s*(\S+)', t, re.M | re.I)
                e = te.group(1).lower() if te else ext.get(ty.group(1).upper() if ty else '')
                if e:
                    idx[m.group(1).lower() + '.' + e].add(tree + ':' + os.path.relpath(d, root).replace(os.sep, '/'))
    idx = {k: sorted(v) for k, v in idx.items()}
    json.dump(idx, open(path, 'w'))
    return idx


def inf_index(names):
    idx, cls = collections.defaultdict(set), {}
    for f in glob.glob(os.path.join(BUILD, 'xpcd', 'files', '*.inf')):
        b = open(f, 'rb').read()
        t = b.decode('utf-16', 'replace') if b[:2] in (b'\xff\xfe', b'\xfe\xff') else b.decode('latin-1')
        n = os.path.basename(f).lower()
        m = re.search(r'^\s*Class\s*=\s*"?([^"\s;]+)', t, re.I | re.M)
        cls[n] = m.group(1).lower() if m else ''
        for w in set(re.findall(r'[A-Za-z0-9_\-\$~!#@%&\(\)]+\.[A-Za-z0-9_]{1,4}', t)):
            if w.lower() in names:
                idx[w.lower()].add(n)
    return idx, cls


def source_of(name, targets, listed):
    dirs = targets.get(name, [])
    if not dirs:
        return None
    xp = [d for d in dirs if d.startswith('xp:')]
    pick = (xp or dirs)[0]
    return pick, any(d.split(':', 1)[1] in listed for d in dirs)


def classify(name, where, infs, cls, targets, listed):
    e = name.rsplit('.', 1)[-1] if '.' in name else ''
    infs = sorted(set(infs) - SKIP_INF)
    inf = infs[0] if infs else ''
    c = cls.get(inf, '')
    src = source_of(name, targets, listed)
    srcnote = ('source %s' % src[0]) if src else "no source in XP's or Server 2003's tree"
    for starts, why in DECIDED:
        if any(i.startswith(starts) for i in infs):
            return why
    if c in DECIDED_CLASS:
        return DECIDED_CLASS[c]
    if inf == 'ntprint.inf' or c == 'printer':
        if e in DATA_EXT or not src:
            kind = 'description data' if e in DATA_EXT else 'a maker\'s driver file, an x86 binary'
            return 'printer data: %s of the CD\'s inbox printers (ntprint.inf); no inbox printers are shipped yet (GAPS.md)' % kind
    if c in NO_SUCH_BUS and NO_SUCH_BUS[c]:
        return 'cannot be attached: %s (%s); %s' % (NO_SUCH_BUS[c], inf, srcnote)
    if c and c not in ('nettrans', 'netservice', 'netclient'):
        # a device class that USB can carry (scanners, cameras, smart card readers, modems, HID)
        if src and not src[1]:
            return 'source not in the list: driver of class %s (%s), %s' % (c, inf, src[0])
        if not src:
            return 'no source: a maker\'s driver of class %s (%s), an x86 binary of the CD' % (c, inf) if e not in DATA_EXT else \
                   'no source: data of a maker\'s driver of class %s (%s) that has none' % (c, inf)
    if src and not src[1]:
        return 'source not in the list: %s%s' % (src[0], (' (installed by %s)' % inf) if inf else '')
    if src and src[1]:
        return 'source not in the list: %s is listed but makes no such image (another target of the directory, or a failed build)%s' % (src[0], (' (installed by %s)' % inf) if inf else '')
    if e in DATA_EXT:
        return 'no source: a data file%s the CD has only inside a cabinet or not at all' % ((' of %s' % inf) if inf else '')
    return 'no source: nothing in XP\'s or Server 2003\'s tree builds it%s' % ((' (installed by %s)' % inf) if inf else '')


def main():
    lines = open(TSV).read().split('\n')
    rows = [l.split('\t') for l in lines]
    todo = {r[0].lower() for r in rows if len(r) > 3 and not r[0].startswith('#') and 'gap:not built' in (r[2], r[3])}
    listed = {l.strip() for l in open(os.path.join(REPO, 'build', 'xp-components.lst')) if l.strip() and not l.startswith('#')}
    targets = targets_index()
    infs, cls = inf_index(todo)
    kinds, open_work = collections.Counter(), []
    for r in rows:
        if len(r) <= 3 or r[0].startswith('#') or 'gap:not built' not in (r[2], r[3]):
            continue
        why = classify(r[0].lower(), r[1], infs.get(r[0].lower(), ()), cls, targets, listed)
        kind = why.split(':', 1)[0]
        kinds[kind] += 1
        if kind == 'source not in the list':
            open_work.append((r[0], why))
        for i in (2, 3):
            if r[i] == 'gap:not built':
                r[i] = 'gap:' + why
    for k, v in kinds.most_common():
        print('%5d  %s' % (v, k))
    print('%5d  rows classified' % sum(kinds.values()))
    if '--list' in sys.argv:
        for n, w in sorted(open_work):
            print('   %-22s %s' % (n, w))
    if '--write' in sys.argv:
        open(TSV, 'w').write('\n'.join('\t'.join(r) for r in rows))
        print('written: %s' % TSV)


if __name__ == '__main__':
    main()
