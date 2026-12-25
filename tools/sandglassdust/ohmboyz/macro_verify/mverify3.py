import numpy as np,sys
sys.argv=['x','--skip']
src=open('mverify.py').read().split("impulses('p_imp3.wav',3.0,40.0)")[0].replace("print(","(lambda *a,**k: None)(")
exec(src)
Pf,_,_=P_macro(time=0.5,fb=0.7,lo=19000.0,hi=19000.0,q=0.7071,lfo=16.0)
y=run('p_imp3.wav',Pf,'ch_imp3dry',dry=True); s=y[:,0]+y[:,1]
D=0.5*60000/80*SR/1000
for m in (3,6,9):
    k0=int(round((1.0+3.0*m)*SR)); a=k0-300; w=s[a:a+600]; dry=a+(np.arange(600)*w**2).sum()/(w**2).sum()
    e=[]
    for n in (1,2,3):
        b=int(round(dry+n*D))-300; w=s[b:b+600]; e.append(b+(np.arange(600)*w**2).sum()/(w**2).sum()-dry)
    print('impulse %d: dry at %+.2f samples from the input; echoes after the dry %s (expected %s)'%(m,dry-k0,np.round(e,2),np.round([D,2*D,3*D],2)))
