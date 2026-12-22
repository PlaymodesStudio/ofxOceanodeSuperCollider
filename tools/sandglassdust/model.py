# Full event model of the project, times in project seconds
import math,os,json
from fxstate import *
from vstpreset import classid, vstpreset
BASE="/Users/santiagovilanova/Dropbox (Personal)/SANDGLASSDUST/"
SPQ=60.0/80.0
T0,T1=60.0,216.0
def midi_events(it):
    src=it.kid('SOURCE')
    ppq=int(src.val('HASDATA')[1]); t=0; on={}; notes=[]
    for c in src.ch:
        if isinstance(c,list) and c[0] in('E','e','Em','em'):
            t+=int(c[1]); st=int(c[2],16); a=int(c[3],16); b=int(c[4],16)
            k=st&0xf0
            if k==0x90 and b>0: on[a]=(t,b)
            elif k==0x80 or k==0x90:
                if a in on: t0,v=on.pop(a); notes.append((t0/ppq*SPQ,t/ppq*SPQ,a,v))
        elif isinstance(c,list) and c[0] in('X','x'): t+=int(c[1])
    srclen=t/ppq*SPQ
    pos=float(it.val('POSITION')[0]); ln=float(it.val('LENGTH')[0]); rate=float(it.val('PLAYRATE')[0])
    soffs=float(it.val('SOFFS')[0]); loop=int(it.val('LOOP')[0])
    out=[]
    # item time tau in [0,ln): source time = soffs + tau*rate ; loops with period srclen
    k0=int(math.floor(soffs/srclen)) if loop else 0
    k=k0
    while True:
        base=k*srclen
        if (base-soffs)/rate>=ln: break
        for (a,b,p,v) in notes:
            ta=(base+a-soffs)/rate; tb=(base+min(b,srclen)-soffs)/rate
            if ta>=ln or ta<-1e-9: 
                continue
            tb=min(tb,ln)
            if tb-ta>1e-6: out.append((pos+max(ta,0),pos+tb,p,v))
        if not loop: break
        k+=1
    return out
def audio_item(it):
    src=it.kid('SOURCE'); sec=None; sub=src
    if src.args[0]=='SECTION':
        sec=dict(length=float(src.val('LENGTH')[0]),start=float(src.val('STARTPOS')[0]),mode=int(src.val('MODE')[0]) if src.val('MODE') else 0, overlap=float(src.val('OVERLAP')[0]) if src.val('OVERLAP') else 0)
        sub=src.kid('SOURCE')
    f=sub.val('FILE')[0]
    if not f.startswith('/'): f=BASE+f
    vp=it.val('VOLPAN'); fi=it.val('FADEIN'); fo=it.val('FADEOUT')
    return dict(pos=float(it.val('POSITION')[0]),len=float(it.val('LENGTH')[0]),file=f,soffs=float(it.val('SOFFS')[0]),
        rate=float(it.val('PLAYRATE')[0]),loop=int(it.val('LOOP')[0]),gain=float(vp[0])*float(vp[2]),pan=float(vp[1]),
        fadein=(int(float(fi[0])),float(fi[1]),fi[2:]),fadeout=(int(float(fo[0])),float(fo[1]),fo[2:]),section=sec,
        chanmode=it.val('CHANMODE'),mute=int(it.val('MUTE')[0]))
def build(presetdir='presets'):
    os.makedirs(presetdir,exist_ok=True)
    tracks=[]
    def fxchain(node,key):
        out=[];byp=0;cur=None;n=0
        for e in node.ch:
            if isinstance(e,list) and e[0]=='BYPASS': byp=int(e[1])
            elif isinstance(e,N) and e.name in('VST','JS'):
                n+=1; cur=dict(kind=e.name,name=e.args[0],bypass=byp,env=[],slot=n)
                if e.name=='VST':
                    s=split(e); cur.update(ins=list(s['ins']),outs=list(s['outs']))
                    if 'VST3' in e.args[0]:
                        c,k,_=vst3parts(s['state']); p=os.path.abspath(os.path.join(presetdir,'%s_fx%d.vstpreset'%(key,n)))
                        open(p,'wb').write(vstpreset(classid(e),c,k)); cur['preset']=p
                        cur['key']='Reaktor 6 FX.vst3' if 'Reaktor 6 FX' in e.args[0] else 'Reaktor 6.vst3' if 'Reaktor' in e.args[0] else '/Library/Audio/Plug-Ins/VST3/OhmBoyz Infinity.vst3'
                        import re
                        m=re.search(rb'/[\x20-\x7e]*?\.(ens|rkplr)',c); cur['ens']=m.group(0).decode() if m else None
                    else: cur['state']=s['state']
                else: cur['sliders']=e.ch[0]
                out.append(cur)
            elif isinstance(e,N) and e.name=='PARMENV':
                cur['env'].append(dict(param=int(e.args[0].split(':')[1]),name=e.args[4]))
            elif isinstance(e,list) and e[0]=='WET': cur['wet']=e[1:]
        return out
    master=dict(name='MASTER',fx=fxchain(r.kid('MASTERFXLIST'),'MASTER'))
    for ti,t in enumerate(r.kids('TRACK')):
        vp=t.val('VOLPAN'); d=dict(idx=ti+1,name=t.val('NAME')[0],vol=float(vp[0]),pan=float(vp[1]),mute=int(t.val('MUTESOLO')[0]),
            recv=[dict(src=int(a[1])+1,mode=int(a[2]),vol=float(a[3]),srcch=int(a[8]),dstch=int(a[9])) for a in t.vals('AUXRECV')],
            fx=fxchain(t.kid('FXCHAIN'),str(ti+1)) if t.kid('FXCHAIN') else [],notes=[],audio=[],
            envs=[e.name for e in t.ch if isinstance(e,N) and 'ENV' in e.name])
        for it in t.kids('ITEM'):
            pos=float(it.val('POSITION')[0]); ln=float(it.val('LENGTH')[0])
            if int(it.val('MUTE')[0]): continue
            src=it.kid('SOURCE')
            if src.args[0]=='MIDI': d['notes']+= [n for n in midi_events(it)]
            else: d['audio'].append(audio_item(it))
        d['notes'].sort()
        tracks.append(d)
    return master,tracks
if __name__=='__main__':
    m,ts=build()
    for t in ts:
        ns=[n for n in t['notes'] if n[1]>T0-30 and n[0]<T1]
        print(t['idx'],t['name'],'vol %.3f'%t['vol'],'recv',t['recv'],'notes',len(ns),'audio',len([a for a in t['audio'] if a['pos']+a['len']>T0 and a['pos']<T1]))
        for f in t['fx']: print('    fx',f['slot'],f['name'][:28],'byp',f['bypass'],f.get('ens'),'env',[e['param'] for e in f['env']],f.get('wet'))
        if t['idx'] in (4,3,6,15): print('    notes',[(round(a,4),round(b,4),p,v) for a,b,p,v in ns][:14])
    print([ (f['name'],f['bypass'],f.get('ens')) for f in m['fx']])
