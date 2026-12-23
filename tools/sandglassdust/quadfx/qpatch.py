# qpatch.py <src.vstpreset> <dst> id=value ...   (ints for switches, floats 0..1 for faders/buttons)
import sys,os,struct; sys.path.insert(0,os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0,"/Users/santiagovilanova/Documents/OF/of_playmodes/openFrameworks/addons/ofxOceanodeSuperCollider/tools/sandglassdust"); import rkstate
b=bytearray(open(sys.argv[1],'rb').read()); r=rkstate.records(b)
for a in sys.argv[3:]:
    i,v=a.split('='); o=r[int(i)]; tc=struct.unpack_from('<I',b,o+8)[0]
    struct.pack_into('<f' if tc==2 else '<i',b,o+24,float(v) if tc==2 else int(v))
open(sys.argv[2],'wb').write(b)
