#!/usr/bin/env python3
# tlbdump.py FILE.tlb: what a type library (the MSFT format MIDL writes) describes, as text: the library, every
# enumeration with its values, every interface with its identifier and its members in the order of the table of
# functions (kind, dispatch identifier, return type, parameters with their directions). Written to read the
# interfaces of a library that comes with no header (the firewall's, in XP SP3's hnetcfg.dll, taken out by
# tools/xptlb.pl), so that the port's own declarations can be checked against the real ones member by member.
import struct, sys, uuid
d = open(sys.argv[1], 'rb').read()
if d[:4] != b'MSFT': sys.exit('tlbdump: not an MSFT type library')
hdr = struct.unpack_from('<21i', d, 0)
varflags, version, ntypes, libname, posguid = hdr[5], hdr[6], hdr[8], hdr[14], hdr[2]
off = 0x54
tioffs = struct.unpack_from('<%di' % ntypes, d, off); off += 4 * ntypes
if varflags & 0x100: off += 4
seg = dict(zip(['typeinfo', 'impinfo', 'impfiles', 'reftab', 'guidhash', 'guid', 'namehash', 'name', 'string',
                'typdesc', 'arraydesc', 'custdata', 'cdguids', 'r0', 'r1'],
               [struct.unpack_from('<4i', d, off + 16 * i) for i in range(15)]))
def guid(o): return '{%s}' % str(uuid.UUID(bytes_le=d[seg['guid'][0] + o:seg['guid'][0] + o + 16])).upper() if o >= 0 else '-'
def name(o):
    if o < 0: return '-'
    p = seg['name'][0] + o; return d[p + 12:p + 12 + d[p + 8]].decode('latin-1')
VT = {0: 'void?', 2: 'short', 3: 'long', 4: 'float', 5: 'double', 8: 'BSTR', 9: 'IDispatch*', 11: 'VARIANT_BOOL',
      12: 'VARIANT', 13: 'IUnknown*', 16: 'char', 17: 'BYTE', 18: 'USHORT', 19: 'ULONG', 22: 'int', 23: 'UINT',
      24: 'void', 25: 'HRESULT', 26: 'PTR', 29: 'USERDEFINED'}
tinames = []
def typ(t):
    if t < 0: return VT.get(t & 0xFFF, 'vt%d' % (t & 0xFFF))
    p = seg['typdesc'][0] + t; a, b = struct.unpack_from('<ii', d, p); vt = a & 0xFFFF
    if vt == 26: return typ(b) + '*'
    if vt == 29:                                    # a type of this library (or an imported one)
        return tinames[b // 100] if b % 4 == 0 and b // 100 < len(tinames) and (b & 3) == 0 else 'ref%x' % b
    return VT.get(vt, 'vt%d' % vt)
infos = []
for o in tioffs:
    b = seg['typeinfo'][0] + o; f = struct.unpack_from('<25i', d, b); infos.append(f); tinames.append(name(f[13]))
print('library %s %s %d.%d' % (name(libname), guid(posguid), version & 0xFFFF, version >> 16))
kinds = {0: 'enum', 3: 'interface', 4: 'dispinterface', 5: 'coclass', 6: 'alias'}
inv = {1: 'method', 2: 'propget', 4: 'propput', 8: 'propputref'}
for f in infos:
    kind, mem, nf, nv = f[0] & 0xF, f[1], f[6] & 0xFFFF, f[6] >> 16
    print('\n%s %s %s%s' % (kinds.get(kind, kind), name(f[13]), guid(f[11]), ' (dual)' if f[0] & 0 else ''))
    if nf + nv == 0: continue
    size = struct.unpack_from('<i', d, mem)[0]; p = mem + 4; recs = []
    for i in range(nf + nv):
        rs = struct.unpack_from('<H', d, p)[0]; recs.append((p, rs)); p += rs
    ids = struct.unpack_from('<%di' % (nf + nv), d, mem + 4 + size)
    nms = struct.unpack_from('<%di' % (nf + nv), d, mem + 4 + size + 4 * (nf + nv))
    for i, (p, rs) in enumerate(recs):
        if i < nf:
            info, dt, flags, vto, fk, nargs, noargs = struct.unpack_from('<iiihxxihh', d, p)
            args = []
            for a in range(nargs):
                adt, aname, aflags = struct.unpack_from('<iii', d, p + rs - 12 * (nargs - a))
                args.append('[%s] %s %s' % (','.join(n for bit, n in ((1, 'in'), (2, 'out'), (8, 'retval')) if aflags & bit),
                                            typ(adt), name(aname)))
            print('  %3d %-8s id %-4d %s %s(%s)' % (vto // 4 if vto >= 0 else -1, inv.get((fk >> 3) & 0xF, '?'), ids[i], typ(dt),
                                               name(nms[i]), ', '.join(args)))
        else:
            info, dt, flags, vkind, vdesc, oval = struct.unpack_from('<iiihhi', d, p)
            if oval < 0: val = (oval & 0x3FFFFFF) if (oval >> 26) & 0x1F == 3 or True else oval
            else: val = struct.unpack_from('<i', d, seg['custdata'][0] + oval + 2)[0]
            print('  %s = %d' % (name(nms[i]), val))
