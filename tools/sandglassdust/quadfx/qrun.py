# Renders a 4-channel wav through the project's quad_fx (Reaktor, a track's saved state) offline
import sys,os; sys.path.insert(0,os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
from tracks import *
def run(inp,out,trk=13,preset=None):
    tr=[t for t in TS if t['idx']==trk][0]; fx=tr['fx'][-1]; d='sgdF44' if trk!=10 else 'sgdI44'
    sc=Score(); loaddefs(sc); x,_=read(inp); dur=len(x)/SR
    sc.vst(1000,d,fx['key'],preset or fx['preset'],inbus=16,outbus=0,t=0.0); transport(sc,1000,d,0.0)
    sc.add(0.0,'/b_allocRead',0,inp,0,0)
    sc.add(LEAD,'/s_new','sgdPlay4',900,0,0,'out',16,'buf',0)
    r=sc.render(out,dur+LEAD,nch=4)
    bad=[l for l in r.stdout.split('\n') if 'FAIL' in l or 'rror' in l]
    if bad: print(bad[:5])
if __name__=='__main__': run(sys.argv[1],sys.argv[2],int(sys.argv[3]) if len(sys.argv)>3 else 13,sys.argv[4] if len(sys.argv)>4 else None)
