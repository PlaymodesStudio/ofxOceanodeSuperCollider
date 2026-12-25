# A COPY of the project for a headless REAPER render: master without FX, track 9 as it is (selected = stem),
# plus tracks playing my files through track 9's own ReaComp / MSMAX chunks. Never touches the original.
import uuid,sys,os
SRC="/Users/santiagovilanova/Dropbox (Personal)/SANDGLASSDUST/sandglassdust_recreate.RPP"
W=os.path.abspath('rp'); L=open(SRC,encoding='utf-8',errors='replace').read().split('\n')
g=lambda: '{%s}'%str(uuid.uuid4()).upper()
def seg(a,b): return L[a-1:b]      # 1-based inclusive
# master fx block
m0=[i for i,l in enumerate(L) if l.strip()=='<MASTERFXLIST'][0]
m1=next(i for i in range(m0,len(L)) if L[i]=='  >')
head=L[:m0]+L[m1+1:353]
out=[]
for l in head:
    s=l.strip()
    if s.startswith('RENDER_FILE'): l='  RENDER_FILE "%s"'%W; out+= [l,'  RENDER_PATTERN $track']; continue
    if s.startswith('RENDER_FMT'): l='  RENDER_FMT 0 4 44100'
    if s.startswith('RENDER_RANGE'): l='  RENDER_RANGE 2 0 0 0 1000'
    if s.startswith('RENDER_STEMS'): l='  RENDER_STEMS 1'
    if s.startswith('MASTER_FX '): l='  MASTER_FX 0'
    out.append(l)
cfg=[i for i,l in enumerate(out) if l.strip()=='<RENDER_CFG'][0]; out[cfg+1]='    ZXZhdyABAA=='
t9=seg(4045,7627)
t9=[('    SEL 1' if l=='    SEL 0' else l) for l in t9]
out+=t9
def fx(a,b):
    s=seg(a,b); return [('      FXID %s'%g() if l.strip().startswith('FXID') else l) for l in s]
COMP=fx(7425,7434); MSM=fx(7445,7586)
def track(name,fxs,wav,length):
    tid=g()
    t=['  <TRACK %s'%tid,'    NAME %s'%name,'    PEAKCOL 16576','    BEAT -1','    AUTOMODE 0','    VOLPAN 1 0 -1 -1 1','    MUTESOLO 0 0 0','    IPHASE 0',
       '    PLAYOFFS 0 1','    ISBUS 0 0','    BUSCOMP 0 0 0 0 0','    SHOWINMIX 1 0.6667 0.5 1 0.5 0 0 0','    SEL 1','    REC 0 5088 1 0 0 0 0 0','    VU 2',
       '    TRACKHEIGHT 0 0 0 0 0 0 0','    INQ 0 0 0 0.5 100 0 0 100','    NCHAN 4','    FX 1','    TRACKID %s'%tid,'    PERF 0','    MIDIOUT -1','    MAINSEND 1 0',
       '    <FXCHAIN','      SHOW 0','      LASTSEL 0','      DOCKED 0']
    for f in fxs: t+=f
    t+=['    >','    <ITEM','      POSITION 60','      SNAPOFFS 0','      LENGTH %g'%length,'      LOOP 0','      ALLTAKES 0','      FADEIN 1 0 0 1 0 0 0','      FADEOUT 1 0 0 1 0 0 0',
        '      MUTE 0 0','      SEL 0','      IGUID %s'%g(),'      IID %d'%(900+len(name)),'      NAME %s'%name,'      VOLPAN 1 0 1 -1','      SOFFS 0','      PLAYRATE 1 1 0 -1 0 0.0025',
        '      CHANMODE 0','      GUID %s'%g(),'      <SOURCE WAVE','        FILE "%s"'%os.path.join(W,wav),'      >','    >','  >']
    return t
out+=track('rk_comp_msmax',[COMP,MSM],'precomp.wav',156)
out+=track('rk_comp',[COMP],'precomp.wav',156)
out+=track('rk_comp_tsig',[COMP],'tsig.wav',40)
out+=track('rk_msmax_tsig',[MSM],'tsig.wav',40)
out+=['>','']
open('rp/render9.RPP','w').write('\n'.join(out)); print(len(out),'lines')
