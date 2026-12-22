# Reads EVERY line of results\ in the given runs (3 processes, about 12 M lines/min) and groups them by event, fields and status.
# Prints: 1 example per type (all lines when the type has 3 or fewer), min..max of each numeric field, and notes (frames going back,
# unreadable characters, variable data length). Binaries are skipped and listed. Read-only. Not a replacement for assertions: an oddity
# with normal format, normal values and normal order is not visible here. Standard log-reading method since 2026-12-22 (user, CLAUDE.md).
# --brief: still reads every line, prints only what stands out: suspicious types with context, rare types, time gaps, file endings.
# --baseline run-X[,run-Y] (good runs of the same cases): also prints types that are new or missing and numeric ranges outside the baseline.
# Usage (Python 3, from harness-runs): python -I -X utf8 read_all_logs.py [--brief] [--baseline run-X] run-A run-B > report.txt
import sys,os,re,collections,time
from multiprocessing import Pool
RARE=3
num=re.compile(r'0x[0-9A-Fa-f]+|(?<![A-Za-z_])[-+]?\d[0-9A-Fa-f]{5,}\b|[-+]?\d+(?:\.\d+)?(?:[eE][-+]?\d+)?')
kv=re.compile(r'([A-Za-z_]\w*)=([^\s,;\]\)]+)'); ev=re.compile(r'event=(\w+)'); data=re.compile(r'\bdata=([0-9A-Za-z]+)')
WORDFIELDS=('status','result','reason','hr','stage','mode','type','level')
BAD=re.compile(r'(?i)error|fail|exception|crash|fatal|timed? ?out|inconsistent|leak|invalid|mismatch|missing|truncated|dropped|NEEDS_FULL_READ|\bwarn')
OKFIELD=re.compile(r'\b[\w.]+=(?:0(?:\.0+)?|none|ok|0x0+)(?![\w.])')
CTX=4; GAP=5.0
IGNORE=('pid','tid','qpc','handle','frame','ts','timestamp')
MEASURE=re.compile(r'\b\w*(?:max_error|tolerance|_control|missing_key)\w*=\S+')   # measured values and controls, judged by the harness
def suspicious(l): return BAD.search(MEASURE.sub('',OKFIELD.sub('',l))) is not None
def clock(l):
    m=re.match(r'\[?(?:\d{4}-\d\d-\d\d[ T])?(\d\d):(\d\d):(\d\d)[.:](\d{3})',l)
    return int(m[1])*3600+int(m[2])*60+int(m[3])+int(m[4])/1000 if m else None
def key(l):
    m=ev.search(l)
    if m:
        f=kv.findall(l); w=[]
        for a,v in f:
            if a in WORDFIELDS and not re.fullmatch(r'[-+\d.xXA-F]+',v): w.append(a+'='+num.sub('#',v))
        return 'E:'+m[1]+'|'+','.join(a for a,_ in f if a!='event')+'|'+' '.join(w)
    l=re.sub(r'^\d\d:\d\d:\d\d:\d{3} \[ *\d+\]','<t>',l)   # ReShade.log time + padded thread id
    return 'T:'+num.sub('#',re.sub(r'\b[0-9A-F]{8,16}\b','#',l))
def one(a):
    run,p=a; case=run[-6:]+'/'+os.path.basename(os.path.dirname(p)); fn=os.path.basename(p); kind=re.sub(r'[_-]?\d[\d_-]*','',fn)
    raw=open(p,'rb').read(65536); u16=raw[:2] in(b'\xff\xfe',b'\xfe\xff')
    if fn.endswith(('.addon64','.dll','.exe')) or (b'\0' in raw and not u16): return (run,p,-1,{},[],{},None)
    T={}; n=0; pf={}; back=0; bad=0; dl={}; prev=collections.deque(maxlen=CTX); follow=[]; ctx={}; last=None; gap=(0,0); tail=''
    for l in open(p,encoding='utf-16' if u16 else 'utf-8',errors='replace'):
        n+=1; l=l.rstrip('\r\n')
        if l: tail=l
        c=clock(l)
        if c is not None:
            if last is not None and c-last>gap[0]: gap=(c-last,n)
            last=c
        if '\ufffd' in l: bad+=1
        d=data.search(l)
        if d: e=ev.search(l); dl.setdefault(e[1] if e else '?',collections.Counter())[len(d[1])]+=1; l=l[:d.start(1)]+f'<{len(d[1])}>'
        m=re.search(r'\bframe=(\d+)',l)
        if m and ev.search(l):
            k=ev.search(l)[1]; x=int(m[1])
            if x<pf.get(k,0): back+=1
            pf[k]=x
        k=key(l); e=T.get(k)
        for x in follow: x.append(f'{n}: {l[:300]}')
        follow=[x for x in follow if len(x)<2*CTX+1]
        if e is None and not fn.endswith('.ini') and suspicious(l): ctx[k]=x=list(prev)+[f'{n}> {l[:300]}']; x[:0]=['']*(CTX+1-len(x)); follow.append(x)
        prev.append(f'{n}: {l[:300]}')
        if e is None: e=T[k]=[0,[],{},{}]
        e[0]+=1; e[3][case]=e[3].get(case,0)+1
        if len(e[1])<=RARE: e[1].append((case,n,l))
        for a_,v in kv.findall(l):
            try:x=float(v)
            except ValueError: continue
            if x!=x or abs(x)==float('inf'): a_+='!nonfinite'; x=0
            q=e[2].setdefault(a_,[x,x]); q[0]=min(q[0],x); q[1]=max(q[1],x)
    notes=[]
    if back: notes.append(f'frame_retrocede={back}')
    if bad: notes.append(f'caracteres_ilegibles={bad}')
    for k,c in dl.items():
        if len(c)>1: notes.append(f'largo_data_variable {k}={dict(c)}')
    if gap[0]>=GAP: notes.append(f'hueco_de_tiempo={gap[0]:.1f}s antes_de_linea={gap[1]}')
    return (run,p,n,{(kind,k):v for k,v in T.items()},notes,{(kind,k):(case,v) for k,v in ctx.items()},(kind,key(tail[:400]),tail[:300]))
def merge(runs,quiet=False):
    jobs=[(r,os.path.join(d,f)) for r in runs for d,_,fs in os.walk(os.path.join(r,'results')) for f in fs]
    if not jobs: sys.exit('ERROR no files under results for '+' '.join(runs))
    jobs.sort(key=lambda j:-os.path.getsize(j[1])); T={}; tl=0; tb=0; sk=0; C={}; ends={}
    with Pool(3) as po:
        for run,p,n,t,notes,ctx,end in po.imap_unordered(one,jobs):
            if n<0:
                sk+=1
                if not quiet: print('BINARIO omitido',p)
                continue
            tl+=n; tb+=os.path.getsize(p)
            for k,v in ctx.items(): C.setdefault(k,v)
            ends.setdefault(end[:2],[0,end[2]])[0]+=1
            if not quiet:
                for x in notes: print('NOTA',p,x)
            for k,v in t.items():
                e=T.get(k)
                if e is None: T[k]=v; continue
                e[0]+=v[0]; e[1]=(e[1]+v[1])[:RARE+1]
                for c,m in v[3].items(): e[3][c]=e[3].get(c,0)+m
                for a,q in v[2].items():
                    o=e[2].setdefault(a,list(q)); o[0]=min(o[0],q[0]); o[1]=max(o[1],q[1])
    return T,C,ends,len(jobs),sk,tl,tb
if __name__=='__main__':
    t0=time.time(); av=sys.argv[1:]; brief='--brief' in av; base=[]
    if '--baseline' in av: i=av.index('--baseline'); base=av[i+1].split(','); av=av[:i]+av[i+2:]
    runs=[a for a in av if a!='--brief']
    if [a for a in runs if a.startswith('--')] or not runs: sys.exit('ERROR usage: [--brief] [--baseline run-X[,run-Y]] run-A [run-B]')
    T,C,ends,files,sk,tl,tb=merge(runs)
    print(f'TOTAL runs={len(runs)} files={files} binarios={sk} lines={tl} bytes={tb} tipos={len(T)} raros={sum(v[0]<=RARE for v in T.values())} s={time.time()-t0:.0f}')
    shown=set(); B=merge(base,True)[0] if base else {}
    if brief:
        print('\n== SOSPECHOSOS (primer caso con contexto; en una linea si la referencia tambien los tiene)')
        for k,(case,x) in sorted(C.items()):
            shown.add(k)
            if k in B: print(f'[{k[0]}] n={T[k][0]} n_base={B[k][0]} TAMBIEN EN REFERENCIA {T[k][1][0][2][:200]}'); continue
            print(f'[{k[0]}] n={T[k][0]} casos={len(T[k][3])} {case}'); print('\n'.join('  '+l for l in x if l))
        print('\n== FINALES DE ARCHIVO')
        for (kind,_),(c,l) in sorted(ends.items()): print(f'[{kind}] archivos={c} {l}')
    if base:
        print(f"\n== FRENTE A {','.join(base)}")
        for k in sorted(set(T)-set(B)-shown): shown.add(k); e=T[k]; print(f'NUEVO [{k[0]}] n={e[0]} {e[1][0][0]}:{e[1][0][1]}: {e[1][0][2][:300]}')
        for k in sorted(set(B)-set(T)): e=B[k]; print(f'AUSENTE [{k[0]}] n_base={e[0]} {e[1][0][2][:200]}')
        for k in sorted(set(T)&set(B)):
            o=[f'{a}[{m[0]:g}..{m[1]:g}] base[{B[k][2][a][0]:g}..{B[k][2][a][1]:g}]' for a,m in T[k][2].items() if a not in IGNORE and a in B[k][2] and (m[0]<B[k][2][a][0] or m[1]>B[k][2][a][1])]
            if o: print(f'RANGO [{k[0]}] {k[1][:90]} :: '+' '.join(o)[:400])
    if brief:
        rare=[k for k in sorted(T) if T[k][0]<=RARE and k not in shown and not (base and k in B)]
        print(f'\n== RAROS no mostrados arriba: {len(rare)}')
        for k in rare: e=T[k]; print(f'[{k[0]}] n={e[0]} {e[1][0][0]}:{e[1][0][1]}: {e[1][0][2][:260]}')
        print(f'\n== RESTO: {len(T)-len(shown)-len(rare)} tipos leidos y no mostrados (usar sin --brief para verlos)'); sys.exit()
    for (k,t),(c,ex,f,cs) in sorted(T.items(),key=lambda x:(x[0][0],-x[1][0])):
        print(f'\n[{k}] n={c} casos={len(cs)}')
        for e in (ex if c<=RARE else ex[:1]): print(f'  {e[0]}:{e[1]}: {e[2][:520]}')
        r=[f'{a}[{m[0]:g}..{m[1]:g}]' for a,m in f.items() if m[0]!=m[1] and a not in('pid','tid','qpc','handle')]
        if r and c>1: print('  rango:',' '.join(r)[:700])
