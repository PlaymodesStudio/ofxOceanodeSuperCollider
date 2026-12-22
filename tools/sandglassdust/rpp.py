import shlex,sys,re
def tok(line):
    # reaper quoting: "..", '..', `..`
    out=[];i=0;n=len(line)
    while i<n:
        c=line[i]
        if c.isspace(): i+=1; continue
        if c in '"\'`':
            j=line.find(c,i+1)
            if j<0: j=n
            out.append(line[i+1:j]); i=j+1
        else:
            j=i
            while j<n and not line[j].isspace(): j+=1
            out.append(line[i:j]); i=j
    return out
class N:
    def __init__(s,name,args,line): s.name=name;s.args=args;s.ch=[];s.line=line;s.raw=[]
    def kids(s,name): return [c for c in s.ch if isinstance(c,N) and c.name==name]
    def kid(s,name):
        k=s.kids(name); return k[0] if k else None
    def vals(s,key): return [c for c in s.ch if isinstance(c,list) and c and c[0]==key]
    def val(s,key):
        v=s.vals(key); return v[0][1:] if v else None
def parse(path):
    root=None;stack=[]
    for ln,line in enumerate(open(path,encoding='utf-8',errors='replace'),1):
        s=line.strip()
        if not s: continue
        if s.startswith('<'):
            t=tok(s[1:]); n=N(t[0] if t else '',t[1:],ln)
            if stack: stack[-1].ch.append(n)
            else: root=n
            stack.append(n)
        elif s=='>': stack.pop()
        else:
            p=stack[-1]
            if p.name in('VST','JS_SER','VIDEO_EFFECT') or (p.name=='SOURCE' and False):
                p.raw.append(s)
            else:
                p.ch.append(tok(s))
    return root
PATH="/Users/santiagovilanova/Dropbox (Personal)/SANDGLASSDUST/sandglassdust_recreate.RPP"
if __name__=='__main__':
    r=parse(PATH)
    for k in ('TEMPO','SAMPLERATE','LOOP','SELECTION','MASTER_VOLUME','MASTER_NCH','MASTERMUTESOLO','RENDER_RANGE','RENDER_FILE'):
        print(k,r.val(k))
    te=r.kid('TEMPOENVEX'); print('TEMPOENV',[c for c in te.ch if isinstance(c,list) and c[0]=='PT'])
    for m in r.vals('MARKER'): print('MARKER',m)
    for ti,t in enumerate(r.kids('TRACK')):
        print('\n== TRACK',ti+1,t.val('NAME'),'VOLPAN',t.val('VOLPAN'),'MUTESOLO',t.val('MUTESOLO'),'NCHAN',t.val('NCHAN'),'MAINSEND',t.val('MAINSEND'),'ISBUS',t.val('ISBUS'),'line',t.line)
        for a in t.vals('AUXRECV'): print('   AUXRECV',a[1:])
        for e in t.ch:
            if isinstance(e,N) and e.name.endswith('ENV') or isinstance(e,N) and e.name.endswith('ENV2'):
                pts=e.vals('PT'); print('   ENV',e.name,'ACT',e.val('ACT'),'npts',len(pts),[(p[1],p[2]) for p in pts][:12])
        fx=t.kid('FXCHAIN')
        if fx:
            byp=None
            for e in fx.ch:
                if isinstance(e,list) and e[0]=='BYPASS': byp=e[1:]
                if isinstance(e,list) and e[0]=='PRESETNAME': print('        preset',e[1:])
                if isinstance(e,list) and e[0]=='WET': print('        WET',e[1:])
                if isinstance(e,N) and e.name in('VST','JS','AU'):
                    print('   FX',e.name,e.args[0],'BYPASS',byp,'statebytes~',sum(len(x) for x in e.raw)*3//4,'line',e.line)
                if isinstance(e,N) and e.name=='PARMENV':
                    pts=e.vals('PT'); print('        PARMENV',e.args,'npts',len(pts),[(float(p[1]),float(p[2])) for p in pts if 50<float(p[1])<225][:40])
        items=t.kids('ITEM')
        for it in items:
            pos=float(it.val('POSITION')[0]);ln=float(it.val('LENGTH')[0])
            src=it.kid('SOURCE')
            sub=src
            sec=None
            if src and src.args and src.args[0]=='SECTION':
                sec=(src.val('LENGTH'),src.val('STARTPOS'),src.val('MODE')); sub=src.kid('SOURCE')
            f=sub.val('FILE') if sub else None
            flag='' if pos+ln>60 and pos<216 else ' (out)'
            print('   ITEM %.4f +%.4f'%(pos,ln),src.args[0] if src else None,'MUTE',it.val('MUTE'),'VOLPAN',it.val('VOLPAN'),'SOFFS',it.val('SOFFS'),'PLAYRATE',it.val('PLAYRATE'),'FADEIN',(it.val('FADEIN') or [])[:2],'FADEOUT',(it.val('FADEOUT') or [])[:2],'LOOP',it.val('LOOP'),'sec',sec,f,flag)
