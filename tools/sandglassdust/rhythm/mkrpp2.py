# REAPER reference fed with the app's sampled bar: wave item (loop) -> track 9's own blackholes / LiveBuffer / ReaComp / MSMAX chunks,
# its MIDI item (note 3 at 72 s) and its mute envelope. Three copies (independent blackholes rolls) + one stopping after LiveBuffer.
import uuid,os
SRC="/Users/santiagovilanova/Dropbox (Personal)/SANDGLASSDUST/sandglassdust_recreate.RPP"
W=os.path.abspath('rp'); L=open(SRC,encoding='utf-8',errors='replace').read().split('\n')
g=lambda: '{%s}'%str(uuid.uuid4()).upper()
m0=[i for i,l in enumerate(L) if l.strip()=='<MASTERFXLIST'][0]; m1=next(i for i in range(m0,len(L)) if L[i]=='  >')
out=[]
for l in L[:m0]+L[m1+1:353]:
    s=l.strip()
    if s.startswith('RENDER_FILE'): out+=['  RENDER_FILE "%s"'%W,'  RENDER_PATTERN $track']; continue
    if s.startswith('RENDER_FMT'): l='  RENDER_FMT 0 4 44100'
    if s.startswith('RENDER_RANGE'): l='  RENDER_RANGE 2 0 0 0 1000'
    if s.startswith('RENDER_STEMS'): l='  RENDER_STEMS 1'
    if s.startswith('MASTER_FX '): l='  MASTER_FX 0'
    out.append(l)
cfg=[i for i,l in enumerate(out) if l.strip()=='<RENDER_CFG'][0]; out[cfg+1]='    ZXZhdyABAA=='
seg=lambda a,b: L[a-1:b]
def fx(a,b): return [('      FXID %s'%g() if l.strip().startswith('FXID') else l) for l in seg(a,b)]
head=seg(4045,4103)          # track 9 up to "<FXCHAIN" + window lines (mute envelope inside)
item=seg(7588,7626)          # the MIDI item
# the same item with note 82 (Filter Ramps preset 7) pressed together with note 3: Filter Ramps latches on
item82=[]
for l in item:
    item82.append(l)
    if l.strip()=='e 0 90 03 7f': item82.append(l.replace('e 0 90 03 7f','e 0 90 52 7f'))
    if l.strip()=='e 720 80 03 00': item82.append(l.replace('e 720 80 03 00','e 0 80 52 00'))
assert len(item82)==len(item)+2
def track(name,fxs,it=None,wav='trk01_bar.wav',loop=1,length=156,midi=True,mute=True):
    tid=g(); t=[]
    for l in head:
        if l.startswith('  <TRACK'): l='  <TRACK %s'%tid
        elif l.strip().startswith('NAME '): l='    NAME %s'%name
        elif l.strip().startswith('TRACKID'): l='    TRACKID %s'%tid
        elif l.strip().startswith('EGUID'): l='      EGUID %s'%g()
        elif l.strip()=='SEL 0': l='    SEL 1'
        elif l.strip().startswith('VOLPAN'): l='    VOLPAN 1 0 -1 -1 1'
        t.append(l)
    for f in fxs: t+=fx(*f)
    t+=['    >']
    if midi: t+=[('      IGUID %s'%g() if l.strip().startswith('IGUID') else '      GUID %s'%g() if l.strip().startswith('GUID') else l) for l in (it or item)]
    t+=['    <ITEM','      POSITION 60','      SNAPOFFS 0','      LENGTH %g'%length,'      LOOP %d'%loop,'      ALLTAKES 0','      FADEIN 1 0 0 1 0 0 0','      FADEOUT 1 0 0 1 0 0 0',
        '      MUTE 0 0','      SEL 0','      IGUID %s'%g(),'      IID 9%d'%len(name),'      NAME bar','      VOLPAN 1 0 1 -1','      SOFFS 0','      PLAYRATE 1 1 0 -1 0 0.0025',
        '      CHANMODE 0','      GUID %s'%g(),'      <SOURCE WAVE','        FILE "%s"'%os.path.join(W,wav),'      >','    >','  >']
    return t
BH=(7189,7234); LB=(7235,7424); COMP=(7425,7434); MSM=(7445,7586)
import sys
if len(sys.argv)>1 and sys.argv[1]=='82':
    for k in (1,2,3): out+=track('f82_full_%d'%k,[BH,LB,COMP,MSM],it=item82)
    out+=track('f82_bh_lb',[BH,LB],it=item82)
    out+=track('f82_comp',[COMP],wav='precomp82.wav',loop=0,midi=False)
    out+=track('f82_comp_msmax',[COMP,MSM],wav='precomp82.wav',loop=0,midi=False)
else:
    for k in (1,2,3): out+=track('bar_full_%d'%k,[BH,LB,COMP,MSM])
    out+=track('bar_bh_lb',[BH,LB])
    out+=track('bar_bh',[BH])
out+=['>','']
open('rp/render_bar%s.RPP'%(sys.argv[1] if len(sys.argv)>1 else ''),'w').write('\n'.join(out)); print(len(out))
