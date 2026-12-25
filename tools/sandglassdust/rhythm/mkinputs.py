# inputs for the REAPER render: the Reaktor pre-compressor signal (4 ch as REAPER's pins give it) and a compressor test signal
import numpy as np,struct
SR=44100
def wavwrite(path,x):
    x=np.asarray(x,np.float32); n,ch=x.shape
    open(path,'wb').write(b'RIFF'+struct.pack('<I',36+x.nbytes)+b'WAVEfmt '+struct.pack('<IHHIIHH',16,3,ch,SR,SR*ch*4,ch*4,32)+b'data'+struct.pack('<I',x.nbytes)+x.tobytes())
x=np.load('chsong.npy')            # 0-1 TRK-01, 2-3 blackholes out1/out2, 4-5 LiveBuffer
wavwrite('rp/precomp.wav',np.stack([x[:,4],x[:,5],x[:,3],x[:,3]],1))
# test signal, 40 s
t=np.arange(int(40*SR))/SR; s=np.zeros_like(t)
# A 0-14 s: 250 Hz bursts 300 ms on / 300 ms off, levels -48..0 dBFS step 4 dB (static curve + attack/release)
k=0
for i,L in enumerate(range(-48,1,4)):
    a=i*0.6+0.5; m=(t>=a)&(t<a+0.3); s[m]=10**(L/20)*np.sin(2*np.pi*250*(t[m]-a))
# B 9-25 s: kick-like pulses on the 8th grid at 80 bpm (0.375 s), 55 Hz body + click, levels cycling -24..0
a0=9.0; n=0
while a0<25.0:
    L=[-24,-12,-6,0,-18,-3][n%6]; m=(t>=a0)&(t<a0+0.3); tt=t[m]-a0
    s[m]+=10**(L/20)*(np.exp(-tt/0.08)*np.sin(2*np.pi*(55+120*np.exp(-tt/0.01))*tt)+0.3*np.exp(-tt/0.002)*np.sin(2*np.pi*3000*tt))
    a0+=0.375; n+=1
# C 26-38 s: white noise steps (attack/release of the detector on broadband), 1 s blocks -30/-6/-18/0/-24/-12 dB
rng=np.random.default_rng(1)
for i,L in enumerate([-30,-6,-18,0,-24,-12,-36,-3,-15,-9,-27,-1]):
    a=26.0+i; m=(t>=a)&(t<a+1.0); s[m]+=10**(L/20)*0.5*rng.standard_normal(m.sum())
wavwrite('rp/tsig.wav',np.stack([s,s,s,s],1)); np.save('tsig.npy',s.astype(np.float32))
print('ok',np.abs(s).max())

# the app's sampled bar looped from song 60 s (the wave clip), and LiveBuffer test inputs
from rlib import read
b,_=read('rp/trk01_bar.wav'); b=b[:,0]; n=int(156*SR); np.save('src_bar.npy',np.tile(b,n//len(b)+1)[:n].astype(np.float32))
np.save('src_lb.npy',x[:,4])
rng=np.random.default_rng(3); nz=np.zeros(int(20*SR),np.float32); nz[:int(8*SR)]=0.1*rng.standard_normal(int(8*SR))
for k in range(8): nz[int((9+k)*SR)]=0.5
nz[int(17*SR):]=0.5*np.sin(2*np.pi*100*np.arange(len(nz)-int(17*SR))/SR); np.save('tnoise.npy',nz)
tt=np.arange(SR)/SR; np.save('tsweep.npy',np.concatenate([np.r_[10**(L/20)*np.sin(2*np.pi*200*tt),np.zeros(SR//2)] for L in (-40,-30,-20,-12,-6,-3,0,3)]).astype(np.float32))
