"""Stage-by-stage A/B of WaspBox against Wasp_Eng.dll (through Wine).

Each case is the growl state (n15) with a few controls overridden, played as
one-second notes. Prints, per note, the level and the harmonic spectrum error
of the steady part, and the level over time. Needs output/FL11/wasp_ref.exe.
"""
import os,struct,subprocess,sys
from pathlib import Path
import numpy as np
import compare_wasp as c
sr=44100
WINE=os.path.expanduser('~/Library/Application Support/com.isaacmarovitz.Whisky/Libraries/Wine/bin/wine64')
PREFIX=os.environ.get('WINEPREFIX','/tmp/waspwine.qHOK2Y')
NOTES=(29,41,53)
def write(name,over,base='n15',notes=NOTES,on=1.0,gap=1.0,vel=.78125):
    b=bytearray((c.ref/(base+'.bin')).read_bytes())
    for i,v in over.items():b[4+i*4:8+i*4]=struct.pack('<i',v)
    (c.ref/(name+'.bin')).write_bytes(b)
    step=int((on+gap)*sr);L=[f'{sr} 175 {step*len(notes)}']
    for i,k in enumerate(notes):L+=[f'{i*step} {k} {vel}',f'{i*step+int(on*sr)} {k} 0']
    (c.ref/(name+'.txt')).write_text('\n'.join(L)+'\n')
    return step
def original(names):
    r=subprocess.run([WINE,'wasp_ref.exe',*names],cwd=c.ref,env={**os.environ,'WINEPREFIX':PREFIX,'WINEDEBUG':'-all'},capture_output=True,text=True)
    assert r.returncode==0,r.stderr[-400:]
    return {n:np.fromfile(c.ref/(n+'.f32'),'<f4')[::2] for n in names}
def spectrum(x,f0,n=32768):
    x=x[:n];a=np.abs(np.fft.rfft(x*np.hanning(len(x))))/len(x)*4
    f=np.fft.rfftfreq(len(x),1/sr);out=[]
    for h in range(1,int(min(16000,sr/2-200)/f0)+1):
        m=(f>f0*(h-.45))&(f<f0*(h+.45));out.append(np.sqrt((a[m]**2).sum()))
    return np.array(out)
def db(x):return 20*np.log10(np.maximum(x,1e-9))
def thirds(h,f0):
    # harmonic energy summed in octave bands from 40 Hz
    fr=f0*np.arange(1,len(h)+1);e=[]
    for lo in 40*2.**np.arange(0,9):
        m=(fr>=lo)&(fr<lo*2);e.append(np.sqrt((h[m]**2).sum()) if m.any() else 0)
    return db(np.array(e))
def compare(cases,base='n15'):
    steps={n:write(n,o,base) for n,o in cases.items()}
    orig=original(list(cases))
    for n in cases:
        box=c.render(n,mono=True)[0];o=orig[n];step=steps[n]
        print(f'== {n} {cases[n]}')
        for i,k in enumerate(NOTES):
            f0=440*2**((k-69)/12)
            a=o[i*step:(i+1)*step];b=box[i*step:(i+1)*step]
            ea=[db(np.sqrt((a[j:j+2205]**2).mean())) for j in range(0,sr+8820,4410)]
            eb=[db(np.sqrt((b[j:j+2205]**2).mean())) for j in range(0,sr+8820,4410)]
            sa=thirds(spectrum(a[8820:],f0),f0);sb=thirds(spectrum(b[8820:],f0),f0)
            print(f' note {k} level o/b {db(a[:sr].std()):.1f} {db(b[:sr].std()):.1f}')
            print('  oct  o',' '.join('%5.0f'%v for v in sa));print('  oct  b',' '.join('%5.0f'%v for v in sb))
            print('  env  o',' '.join('%4.0f'%v for v in ea));print('  env  b',' '.join('%4.0f'%v for v in eb))
if __name__=='__main__':
    P=dict(shape1=0,shape2=3,sub=7,mix=8,pw=9,fat=16,fdec=17,fsus=18,frel=19,ftype=21,cut=22,res=23,env=24,l1amt=27,dist=37,drive=38,tone=39,dual=40)
    clean={P['l1amt']:0,P['dist']:0,P['dual']:0,P['env']:0,P['cut']:512,P['sub']:0}
    cases={
     'ab_saw':{**clean,P['mix']:0},
     'ab_noise':{**clean,P['mix']:128},
     'ab_sub':{**clean,P['mix']:0,P['sub']:128},
     'ab_cut198':{**clean,P['mix']:0,P['cut']:198},
     'ab_cut300':{**clean,P['mix']:0,P['cut']:300},
     'ab_env':{**clean,P['mix']:0,P['cut']:198,P['env']:42},
     'ab_dist':{**clean,P['mix']:0,P['dist']:1},
     'ab_dual':{**clean,P['mix']:0,P['dual']:1},
     'ab_static':{P['l1amt']:0,P['dual']:0,P['dist']:0},
     'ab_nolfo':{P['l1amt']:0},
    }
    want=sys.argv[1:]
    compare({k:v for k,v in cases.items() if not want or k in want})
