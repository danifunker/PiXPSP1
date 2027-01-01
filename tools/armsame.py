#!/usr/bin/env python3
"""armsame.py: what the ARM64 and the 32-bit ARM compiler see of every changed file of the working tree, against the
last commit: the conditions of the preprocessor evaluated, comments left out. For a port to another processor, whose
changes to shared files are to leave the others alone. Prints the lines that differ; sources files and conditions it
cannot evaluate are shown as they are. New files are not looked at. Seconds; no build."""
import subprocess,sys,os,re,tempfile
def sh(*a,**k): return subprocess.run(a,capture_output=True,**k)
T=tempfile.mkdtemp(); N=os.path.expanduser('~/pixp-build/ntroot')
files=[l[3:] for l in sh('git','status','--porcelain').stdout.decode().splitlines() if l[:2].strip()=='M']
def ev(e,d):
    e=re.sub(r'/\*.*?\*/','',e); e=e.split('//')[0]
    toks=set(re.findall(r'defined\s*\(?\s*(\w+)\s*\)?',e))
    if re.sub(r'defined\s*\(?\s*\w+\s*\)?|[\s()|&!]','',e): return None
    if not toks<=set(d): return None
    p=re.sub(r'defined\s*\(?\s*(\w+)\s*\)?',lambda m:str(d[m.group(1)]),e).replace('||',' or ').replace('&&',' and ').replace('!',' not ')
    return bool(eval(p))
def red(t,d):
    out=[]; st=[]   # [kind, live, taken]
    for l in re.sub(r'\\\r?\n',' ',t).split('\n'):
        l=l.rstrip('\r'); m=re.match(r'\s*#\s*(if|ifdef|ifndef|elif|else|endif)\b(.*)',l); live=all(x[1] for x in st)
        if m:
            k,e=m.groups()
            if k in('ifdef','ifndef'): e='defined(%s)'%e.split()[0]; e=('!' if k=='ifndef' else '')+e; k='if'
            if k=='if':
                v=ev(e,d) if live else None
                if v is None: st.append([0,True,False]); 
                else: st.append([1,v,v]); continue
            elif k=='elif':
                x=st[-1]
                if x[0]:
                    v=ev(e,d)
                    if x[2]: x[1]=False; continue
                    if v is not None: x[1]=v; x[2]=v; continue
                    x[1]=True; x[2]=True; l='#elif-open '+e
            elif k=='else':
                x=st[-1]
                if x[0]: x[1]=not x[2]; x[2]=True; continue
            else:
                x=st.pop()
                if x[0]: continue
            if live: out.append(re.sub(r'\s+',' ',l))
        elif live:
            s=re.sub(r'//.*','',l); s=re.sub(r'/\*.*?\*/','',s).strip()
            if s: out.append(s)
    return out
base={k:0 for k in '_ARM64_ _ARM_ _RISCV64_ _X86_ _IA64_ _AMD64_ __clang__ _ALPHA_ _AXP64_ _MIPS_ _PPC_ ARM64 ARM RISCV64'.split()}
bad=0
for f in files:
    if not re.search(r'\.(c|h|w|cpp|cxx|inc|src|s|asm)(\.ntdiff)?$',f): continue
    old=sh('git','show','HEAD:'+f).stdout
    if f.endswith('.ntdiff'):
        g=f[:-7]; p=os.path.join(T,'x',g); os.makedirs(os.path.dirname(p),exist_ok=True); open(p+'.ntdiff','wb').write(old)
        r=sh('perl',os.path.abspath('tools/ntdiff.pl'),'apply',N,p+'.ntdiff'); a=open(p,encoding='latin-1',newline='').read(); b=open(g,encoding='latin-1',newline='').read()
    else: a=old.decode('latin-1'); b=open(f,encoding='latin-1',newline='').read()
    for cpu in ('_ARM64_','_ARM_'):
        if 'riscv64/' in f or '/arm64/' in f and cpu=='_ARM_': continue
        d=dict(base); d[cpu]=1; x,y=red(a,d),red(b,d)
        if x!=y:
            bad+=1; print('DIFF',cpu,f)
            import difflib
            for l in list(difflib.unified_diff(x,y,lineterm='',n=0))[2:14]: print('    ',l[:150])
print('files',len(files),'different',bad)
