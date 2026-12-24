# The OhmBoyz replacement graph, node by node as gen_snippet.py builds it, rendered offline with the installed builds
import numpy as np
from scg import *
import design
BEAT0=80.0                      # REAPER's beat at the timeline's beat 0 (project 60 s at 80 BPM)
D_MS=562.5                      # 0.75 beat at 80 BPM
LIM_T=1.067                     # the plugin's limiter: a sine's peak is held at 1.067 (+0.56 dB)
FIT=dict(p0=69.98575,pd=43.597,q=2.18325,fb=0.499,dph1=-0.0001416)      # gfit.py against the plugin (pink noise, full state)
def params(level=2,p0=FIT['p0'],pd=FIT['pd'],q=FIT['q'],fb=FIT['fb'],gwet=0.446,panp=0.5041,b1=32.02856688318077,b2=12.0,dt_ms=D_MS,dph1=FIT['dph1'],dph2=0.0,
           mode='A',lim=True,blk=BLK,sr=SR,lim_att=0.1,lim_rel=5.0):
    """mode 'A': FilteredFeedbackDelay (its own one-sample loop) + the limiter after it (outside the loop);
       mode 'B': the loop made of nodes (Delay -> CompensatedSVF -> CompressorPro -> FeedbackNode), the limiter inside it, one server block of loop delay.
       level 0: Cutp linear in the triangle, Res constant; 1: Res follows; 2: Res and the Cutp correction follow"""
    f=design.fits(p0,pd,q); smp=1000.0/sr
    P=dict(level=level,fb=float(fb),mode=mode,lim=bool(lim))
    if mode=='A': P['predelay']=smp; P['time']=dt_ms-smp                 # the UGen's loop is its delay + 1 sample: delay one sample less, one sample before it
    else: P['predelay']=blk*smp; P['time']=dt_ms-blk*smp                 # the node loop is its delay + one block: the same, with a block
    P['phasor']=dict(beats=b1,bpm=BPM,min=-1.0,max=1.0,phoff=2*((BEAT0/b1+dph1)%1.0))       # ramp r = 2 frac(beat/B) - 1
    if level>=2: P['cut']=(float(f['cut'][0]+f['cut'][1]),float(f['cut'][0])); P['cutcorr']=float(f['cut'][2])   # Cutp = a + b u + c (1-u)^2
    else: P['cut']=(float(f['cut_lin'][0]+f['cut_lin'][1]),float(f['cut_lin'][0])); P['cutcorr']=0.0
    P['res']=(float(f['res'][0]),float(f['res'][0]+f['res'][1])) if level>=1 else (float(f['res_const']),)*2
    k=LIM_T if lim else 1.0                                              # the audio runs divided by LIM_T through the limiter (its threshold tops at 0 dB)
    P['pregain']=1.0/k
    g2=gwet/2*k
    P['pan']=dict(hz=BPM/60.0/b2,roundness=0.5,offset=[(BEAT0/b2-0.25+dph2)%1.0,(BEAT0/b2+0.25+dph2)%1.0],min=g2*(1-panp),max=g2*(1+panp))
    P['comp']=dict(threshold=0.0,ratio=100.0,knee=0.0,attack=lim_att,release=lim_rel,range=40.0,makeup=0.0,automakeup=0,link=1.0,rms=1.0,schpf=20.0,keysource=0,rmswindow=0.0,sclpf=20000.0,lookahead=0,mix=1.0)
    return P
def build(g,src,P,out=0,dry=True,taps=None):
    """src: name of the node (or bus) with the stereo input. returns the last node"""
    ins=lambda s: {'in':s}
    lv=P['level']
    # modulation
    g.node('ramp','Phasor2',P['phasor'],sync=True)
    g.node('u','UnaryOps2',dict(operation=0),ins('ramp'))                                         # u = |r| : 1 at the lowest cutoff
    g.node('cutlin','Mapper2',dict(mininput=0,maxinput=1,minoutput=P['cut'][1],maxoutput=P['cut'][0],iquantize=0),ins('u'))
    cut='cutlin'
    if lv>=1:
        g.node('v','UnaryOps2',dict(operation=2),ins('u'))                                        # 1 - u
        g.node('s','UnaryOps2',dict(operation=3),ins('v'))                                        # (1 - u)^2
        g.node('resm','Mapper2',dict(mininput=0,maxinput=1,minoutput=P['res'][0],maxoutput=P['res'][1],iquantize=0),ins('s'))
    if lv>=2:
        g.node('cutcorr','Mapper2',dict(mininput=0,maxinput=1,minoutput=0.0,maxoutput=P['cutcorr'],iquantize=0),ins('s'))
        g.node('cutsum','Arithmetic2',dict(operation=0),{'in1':'cutlin','in2':'cutcorr'}); cut='cutsum'
    g.node('pan','OceanodeLFO2',P['pan'],sync=True)
    def mod(n):
        g.cable(cut,n,'cutp')
        if lv>=1: g.cable('resm',n,'res')
    # audio
    g.node('mono','ChannelMapper2',dict(mapping=[1,1],gaincomp=[0,0]),ins(src)); last='mono'     # L + R on channel 1
    if P['lim']: g.node('pre','LinearGain2',dict(gain=P['pregain']),ins(last)); last='pre'
    g.node('one','Delay2',dict(delayms=P['predelay'],mix=1.0),ins(last)); last='one'
    spare=g.newbus()
    if P['mode']=='A':
        g.node('ffd','FilteredFeedbackDelay2',dict(time=P['time'],feedback=P['fb'],cutp=100.0,res=P['res'][0],type=2,mix=1.0),ins(last))
        g.node('svf','CompensatedSVF2',dict(cutp=100.0,res=P['res'][0],type=2),ins('ffd')); mod('ffd'); mod('svf'); last='svf'
        if P['lim']: g.node('comp','CompressorPro2',dict(P['comp'],grout=spare),ins(last)); last='comp'
    else:
        fbbus=g.newbus()                                            # where the loop's end writes; the FeedbackNode reads it one block later
        g.node('fbn','FeedbackNode2',dict(gain=P['fb']),{'in':fbbus})
        g.node('loopin','AudioMerge2_2',None,{'in1':last,'in2':'fbn'})
        g.node('dly','Delay2',dict(delayms=P['time'],mix=1.0),ins('loopin'))
        g.node('svf','CompensatedSVF2',dict(cutp=100.0,res=P['res'][0],type=2),ins('dly')); mod('svf'); last='svf'
        if P['lim']: g.node('comp','CompressorPro2',dict(P['comp'],grout=spare),ins(last),out=fbbus); last='comp'
        else: g.node('thru','AudioMerge2_2',None,{'in1':last},out=fbbus); last='thru'
    g.node('dup','ChannelDuplicator2',dict(idx=[0,0]),ins(last))
    g.node('wet','LinearGain2',dict(gain=0.0),ins('dup')); g.cable('pan','wet','gain')
    g.node('sum','AudioMerge2_2',None,{'in1':src,'in2':'wet'} if dry else {'in2':'wet'},out=None if taps else out)
    if taps: g.node('mon','AudioMerge2_2',None,{'in1':taps},out=out)      # a modulation signal on the outputs instead (tests)
    return 'sum'
def run(inp,out,P=None,dry=True,dur=None,modout=False):
    P=P or params(); g=G(); src=g.newbus()
    x,_=read(inp); dur=dur or len(x)/SR
    build(g,src,P,dry=dry,taps=modout)
    g.play(inp,src); r=g.render(out,dur+LEAD); return r
if __name__=='__main__':
    import sys; run(sys.argv[1],sys.argv[2])
