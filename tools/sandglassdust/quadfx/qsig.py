import numpy as np,sys,os; sys.path.insert(0,os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__))); from wf import write
SR=44100; n=int(40*SR); x=np.zeros((n,4),np.float32)
for c in range(4): x[int((0.2+0.1*c)*SR),c]=0.5
# sine level steps from 6 s: each 0.8 s on, 0.4 s off; levels -66..0 dB in 6 dB steps
t=np.arange(int(0.8*SR))/SR
for k,db in enumerate(range(-66,1,6)):
    o=int((6+1.2*k)*SR)
    for c in range(4): x[o:o+len(t),c]=10**(db/20)*np.sin(2*np.pi*(500+100*c)*t)
# noise at -30 dB from 22 to 26 s on ch 0 only, then 28..32 on all
rng=np.random.default_rng(1)
x[22*SR:26*SR,0]=0.03*rng.standard_normal(4*SR); x[28*SR:32*SR]=0.03*rng.standard_normal((4*SR,4))
write(sys.argv[1],x,SR)
