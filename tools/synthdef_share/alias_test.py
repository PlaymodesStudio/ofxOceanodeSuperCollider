#!/usr/bin/env python3
"""Which UGens change their output when scsynth gives it the wire buffer of one of their inputs?

alias_test.scd builds, for every class of OceanodeShare's list (and a few others), one SynthDef per input
slot the output shares a buffer with, and one where it shares none. All are rendered in one scsynth -N run
and compared sample for sample. A class listed as ALIAS-SENSITIVE must not be in Oceanode/oceanodeShare.sc
(EnvGen is here as the known positive, the B* filters were found by this test).
"""
import pathlib,subprocess,struct,collections,re,shutil,array
import equivalence as eq
import nulltest as nt
eq.prepare()
S=eq.S; (S/'alias').mkdir(parents=True,exist_ok=True); d=S/'alias/defs'; shutil.rmtree(d,ignore_errors=True); d.mkdir(parents=True)
log=eq.sclang([str(pathlib.Path(__file__).with_name('alias_test.scd')),str(d)],'new',timeout=240); assert 'AL_DONE' in log, log[-3000:]
print(sorted(set(l[:60] for l in log.split(chr(10)) if l.startswith('AL_SKIP'))))
defs=sorted(d.glob('AL_*.scsyndef')); print(len(defs),'defs')
info={}
for p in defs:
    name,consts,P,ug=eq.parse(p)[0]
    m=re.match(r'AL_(.+)_(\d+)$',name); cls,slot=m.group(1),int(m.group(2))
    pats=eq.alias_patterns(ug)
    outs=[i for i,u in enumerate(ug) if u[0]=='Out']; tgt=ug[outs[-1]][3][-1][0]
    info[name]=(cls,slot,ug[tgt][0],pats[tgt])
names=sorted(info); msgs=[nt.message('/d_recv',(d/(n+'.scsyndef')).read_bytes()) for n in names]
score=b''
for k in range(0,len(msgs),20): score+=nt.bundle(0,msgs[k:k+20])
score+=nt.bundle(0.1,[nt.message('/s_new',n,2000+i,1,0,'out',float(i)) for i,n in enumerate(names)])
score+=nt.bundle(0.6,[nt.message('/c_set',0,0.0)])
(S/'alias/s.osc').write_bytes(score); wav=S/'alias/o.wav'; wav.unlink(missing_ok=True)
r=subprocess.run([str(nt.SCSYNTH),'-N',str(S/'alias/s.osc'),'_',str(wav),'48000','WAV','float','-o',str(len(names)),'-i','0','-z','64','-D','0','-w','4096','-m','262144','-a','8192','-n','4096','-U',str(eq.OA/'Scsynth/bin/plugins')],capture_output=True,text=True,timeout=300)
b=wav.read_bytes(); da=b[b.index(b'data')+8:]; nch=len(names); fr=len(da)//4//nch
a=array.array('f'); a.frombytes(da[:fr*nch*4]); print('frames',fr)
chan={n:a[i::nch] for i,n in enumerate(names)}
bycls=collections.defaultdict(list)
for n in names: bycls[info[n][0]].append(n)
bad=[]; notes=[]
for cls,ns in bycls.items():
    ref=max(ns,key=lambda n:info[n][1])
    if info[ref][3]!=(): notes.append(f'{cls}: reference still shares {info[ref][3]}')
    if max(abs(x) for x in chan[ref])==0: notes.append(cls+': SILENT')
    got=set()
    for n in ns:
        if n==ref: continue
        got.add(info[n][3])
        if chan[n].tobytes()!=chan[ref].tobytes(): bad.append((cls,info[n][3]))
    want={(s,) for s in range(len(ns)-1)}
    if got!=want: notes.append(f'{cls}: got {sorted(got)} wanted {sorted(want)}')
print('classes',len(bycls)); print('ALIAS-SENSITIVE:',bad); print('notes:',notes)
print([l for l in r.stdout.split('\n') if 'FAIL' in l or 'not found' in l][:5])
