# REAPER copies of the ORIGINAL track 9 (real TRK-01, its MIDI item), cut after each stage, mute envelope removed:
#   o_trk (TRK-01 only), o_bh (+blackholes), o_lb (+LiveBuffer), o_lbbyp (LiveBuffer bypassed), o_full (whole chain, no mute), o_orig (as in the project)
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
T9=L[4044:7627]          # the whole track block, 1-based 4045..7627
def seg(a,b): return L[a-1:b]
FX={1:(4104,7188),2:(7189,7234),3:(7235,7424),4:(7425,7434),5:(7435,7444),6:(7445,7586)}
def track(name,slots,bypass=(),mute=True):
    tid=g(); head=seg(4045,4103); t=[]; skip=False
    for l in head:
        st=l.strip()
        if l.startswith('  <TRACK'): l='  <TRACK %s'%tid
        elif st.startswith('NAME '): l='    NAME %s'%name
        elif st.startswith('TRACKID'): l='    TRACKID %s'%tid
        elif st.startswith('EGUID'): l='      EGUID %s'%g()
        elif st=='SEL 0': l='    SEL 1'
        elif st.startswith('VOLPAN'): l='    VOLPAN 1 0 -1 -1 1'
        if not mute:
            if st=='<MUTEENV': skip=True; continue
            if skip:
                if st=='>': skip=False
                continue
        t.append(l)
    for s_ in slots:
        f=[('      FXID %s'%g() if x.strip().startswith('FXID') else x) for x in seg(*FX[s_])]
        if s_ in bypass: f[0]='      BYPASS 1 0 0'
        t+=f
    t+=['    >']
    t+=[('      IGUID %s'%g() if x.strip().startswith('IGUID') else '      GUID %s'%g() if x.strip().startswith('GUID') else x) for x in seg(7588,7626)]
    t+=['  >']
    return t
out+=track('o_orig',[1,2,3,4,5,6])
out+=track('o_full',[1,2,3,4,5,6],mute=False)
out+=track('o_trk',[1],mute=False)
out+=track('o_bh',[1,2],mute=False)
out+=track('o_lb',[1,2,3],mute=False)
out+=track('o_lbbyp',[1,2,3],bypass=(3,),mute=False)
out+=['>','']
open('rp/render_orig.RPP','w').write('\n'.join(out)); print(len(out))
