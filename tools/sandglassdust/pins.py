import numpy as np
def pinmats(fx,instrument):
    I=np.zeros((4,4)); O=np.zeros((4,4)); T=np.zeros((4,4))
    for p,m in enumerate(fx['ins'][:4]):
        for c in range(4):
            if m>>c&1: I[p,c]=1
    written=[False]*4
    for o,m in enumerate(fx['outs'][:4]):
        for c in range(4):
            if m>>c&1: O[c,o]=1; written[c]=True
    for o,m in enumerate(fx['outs'][4:]):   # outputs beyond 4 still "write" channels they map to
        for c in range(4):
            if m>>c&1: written[c]=True
    for c in range(4):
        if instrument or not written[c]: T[c,c]=1
    return I,O,T
def is_inst(fx): return 'VST3i' in fx['name']
def flat_matrix(fx):
    """ReaEQ-like 2in plugin with unity response: channel matrix"""
    I,O,T=pinmats(fx,False)
    # plugin: out[k]=in[k] for k<2 (2-channel processor), other outs silent
    P=np.zeros((4,4)); P[0,0]=1; P[1,1]=1
    return O@P@I+T
