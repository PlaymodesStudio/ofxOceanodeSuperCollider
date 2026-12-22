# Per-voice pitches of a converted PolyComb slot: the node's pitch maps (tools/polycomb/pitchmap.py, twin of the C++), for a played note.
import sys,os,json
sys.path.insert(0,os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','polycomb'))
import pitchmap
def mapdict(c,pre):
    g=lambda k,d=0: c.get(pre+k,d)
    return dict(mode=g('Mode'),first=g('First'),interval=g('Interval'),transpose=g('Transpose'),bend=g('Bend',1),offset=g('Fine_Tune'),shape=g('Shape'),
        waves=g('Num_Waves',1),roundness=g('Roundness'),skew=g('Skew',-1),pulse_width=g('PW',.5),cycle_shift=g('Cycle_Shift'),invert=g('Invert',False),
        symmetry=g('Symmetry'),comb=g('Comb'),index_quantize=g('Index_Quantize'),index_random=g('Index_Random'),seed=g('Seed'),pow=g('Pow'),span=g('Span'),
        tones=g('Tones',[0]),table=g('Table',[0]),root=g('Root'),quantize=g('Quantize'),harmonic_base=g('Harmonic_Base',36),degree_offset=g('Degree_Offset'),
        octave_jump=g('Octave_Jump',1),morph_geometry=g('Version',1)>=2)
def pitches(c,note,n):
    o=[p-60+note for p in pitchmap.generate(mapdict(c,'Osc_Map_'),n)]; k=[p-60+note for p in pitchmap.generate(mapdict(c,'Comb_Map_'),n)]
    return o,k
if __name__=='__main__':
    s=json.load(open(sys.argv[1]))['slots'][0]; n=int(sys.argv[3]) if len(sys.argv)>3 else s['voices']
    o,k=pitches(s['controls'],float(sys.argv[2]),n); print('osc ',[round(x,2) for x in o]); print('comb',[round(x,2) for x in k])
