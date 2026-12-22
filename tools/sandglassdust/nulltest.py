#!/usr/bin/env python3.14
# Null test for a PolyCombBox DSP change: renders factory presets that use the comb and saves the audio under a tag;
#   nulltest.py render <tag> [ugen dir] [PCCombR defs dir]   |   nulltest.py diff <tagA> <tagB>
import sys,os,pathlib,shutil,numpy as np,pcrender
S=pathlib.Path('/private/tmp/claude-501/s/082639364471/scratchpad/sgd/pc')
def render(tag,ugens=None,defs=None):
    src=(pcrender.HERE/'pcrender_base.py').read_text()
    ns=None
    orig=pcrender.load
    def load():
        s=(pcrender.HERE/'pcrender_base.py').read_text().replace("ROOT=pathlib.Path(__file__).resolve().parents[2]","ROOT=pathlib.Path(%r)"%str(pcrender.A))
        if ugens: s=s.replace("str(ROOT/'ugens/OceanodeAnalog')","%r"%ugens)
        if defs: s=s.replace("[pc/f'{s}{n}.scsyndef' for s in names]","[(pathlib.Path(%r) if s=='PCCombR' else pc)/f'{s}{n}.scsyndef' for s in names]"%defs)
        g={'__name__':'pcrender_base','__file__':str(pcrender.A/'tools/polycomb/validate_banks.py')}
        sys.path.insert(0,str(pcrender.A/'tools/aliasingbox')); exec(compile(s,'pcrender_base.py','exec'),g); return g
    g=load(); import json,glob
    B=os.path.expanduser('~/Documents/OF/of_playmodes/openFrameworks/apps/Playmodes/OceanAudio/bin/data/nodeSnapshots/PolyComb/banks/')
    slots=[]
    for f in ('Reaktor PolyComb 1.7 - 001-128.json','Reaktor PolyComb 2018 - 2018.json','SANTI_1.json'):
        slots+=[s for s in json.load(open(B+f))['slots'] if s.get('controls',{}).get('Comb_On')][:12]
    out=S/('null_'+tag); g['render'](slots,n=16,duration=3.0,output=str(out)); print(len(slots),'slots ->',out)
def diff(a,b):
    from wavio import read
    x,_=read(str(S/('null_'+a)/'bank.wav')); y,_=read(str(S/('null_'+b)/'bank.wav'))
    d=np.abs(x-y).max(); print('peak',np.abs(x).max(),'max abs difference',d,'(%.1f dB)'%(20*np.log10(d+1e-300)))
if __name__=='__main__':
    (render if sys.argv[1]=='render' else diff)(*sys.argv[2:])
