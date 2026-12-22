#!/usr/bin/env python3.14
# Renders a PolyCombBox preset (slot JSON) offline with the addon's own bank renderer, at a given note and tempo.
import sys,os,json,pathlib,importlib.util
A=pathlib.Path(os.path.expanduser('~/Documents/OF/of_playmodes/openFrameworks/addons/ofxOceanodeSuperCollider'))
HERE=pathlib.Path(__file__).resolve().parent
def load():
    src=(HERE/'pcrender_base.py').read_text().replace("ROOT=pathlib.Path(__file__).resolve().parents[2]","ROOT=pathlib.Path(%r)"%str(A))
    sys.path.insert(0,str(A/'tools/polycomb'))
    for p in A.glob('tools/*'):
        if (p/'render_test.py').exists(): sys.path.insert(0,str(p))
    ns={'__name__':'pcrender_base','__file__':str(A/'tools/polycomb/validate_banks.py')}
    exec(compile(src,'pcrender_base.py','exec'),ns); return ns
def render(slot,pitch,bpm,n,duration,out,master=0.8):
    ns=load(); ns['PITCH']=float(pitch); ns['BPM']=float(bpm)
    r=ns['render']([slot],n=n,duration=duration,output=out,master=master); return pathlib.Path(out)/'bank.wav'
if __name__=='__main__':
    bank=json.load(open(sys.argv[1])); slot=bank['slots'][0]
    print(render(slot,float(sys.argv[2]),float(sys.argv[3]),int(sys.argv[4]),float(sys.argv[5]),sys.argv[6]))
