import struct,glob,os,sys,bisect,re
img=os.path.join(os.environ.get('PIXP_BUILD', os.path.expanduser('~/pixp-build')), 'work64/RASPI/obj/xp/image/')
mods=[]
for f in glob.glob(img+'*'):
    if not f.lower().endswith(('.dll','.exe','.ocx','.cpl')): continue
    try:
        b=open(f,'rb').read(1024); pe=struct.unpack_from('<I',b,0x3c)[0]
        if b[pe:pe+4]!=b'PE\0\0' or struct.unpack_from('<H',b,pe+24)[0]!=0x20b: continue
        mods.append((struct.unpack_from('<Q',b,pe+48)[0],struct.unpack_from('<I',b,pe+80)[0],os.path.basename(f)))
    except Exception: pass
want=set(a.lower() for a in sys.argv[2:])
maps={}
def sym(n,rva):
    if n not in maps:
        t=[]; base=None
        try:
            mp=img+os.path.splitext(n)[0]+'.map'
            if not os.path.exists(mp):
                c=[f for f in os.listdir(img) if f.lower()==os.path.basename(mp).lower()]
                if c: mp=img+c[0]
            for l in open(mp,errors='replace'):
                m=re.search(r'Preferred load address is ([0-9a-fA-F]+)',l)
                if m: base=int(m.group(1),16)
                p=l.split()
                if base is not None and len(p)>=3 and re.fullmatch(r'[0-9a-f]{16}',p[2]): t.append((int(p[2],16)-base,p[1]))
        except Exception: pass
        t.sort(); maps[n]=t
    t=maps[n]; i=bisect.bisect_right(t,(rva,'~'))-1
    return "%s+%x"%(t[i][1][:70],rva-t[i][0]) if i>=0 else "?"
pm=None
for l in open(sys.argv[1]):
    if l.startswith('process'): pm=[]; print(l.rstrip()); continue
    if l.startswith('  mod'):
        _,b_,sz_,n_=l.split(None,3); pm.append((int(b_,16),int(sz_,16),n_.strip())); continue
    if l.startswith('  stk'):
        o,v=l.split()[1:]; v=int(v,16)
        for b,sz,n in (pm if pm else mods):
            if b<=v<b+sz:
                if not want or n.lower() in want: print("  %s %s!%s"%(o,n,sym(n.lower() if os.path.exists(img+n.lower()) else n,v-b)))
                break
    elif l.startswith('thread'): print(l.rstrip()[:120])
