import struct,re
from fxstate import *
def classid(e):
    m=re.search(r'\{([0-9A-Fa-f]{32})\}',' '.join(e.args)); return m.group(1).upper() if m else None
def vstpreset(cid,comp,ctrl=b''):
    data=comp+ctrl
    hdr=b'VST3'+struct.pack('<i',1)+cid.encode('ascii')+struct.pack('<q',48+len(data))
    entries=[(b'Comp',48,len(comp))]
    if ctrl: entries.append((b'Cont',48+len(comp),len(ctrl)))
    lst=b'List'+struct.pack('<i',len(entries))+b''.join(i+struct.pack('<qq',o,s) for i,o,s in entries)
    return hdr+data+lst
def export(outdir):
    import os; os.makedirs(outdir,exist_ok=True); res=[]
    cnt={}
    for tn,(e,byp) in allfx:
        if e.name!='VST': continue
        key=tn.split(' ')[0]; cnt[key]=cnt.get(key,0)+1
        s=split(e); name='%s_fx%d'%(key,cnt[key])
        if 'VST3' in e.args[0]:
            c,k,_=vst3parts(s['state']); p=os.path.join(outdir,name+'.vstpreset')
            open(p,'wb').write(vstpreset(classid(e),c,k)); res.append((tn,e.args[0],byp,p))
    return res
if __name__=='__main__':
    for r in export('presets'): print(r)
