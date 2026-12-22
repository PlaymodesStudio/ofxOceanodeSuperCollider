# Reference for the PolyComb A/B fit: the Reaktor instrument alone (before the quad effect and the fader) over the song,
# with the track's notes and its six automated parameters. -> nrt/c<track>song.wav (4 channels, starts at 96 s)
import sys
from chain import *
t=int(sys.argv[1]); AUTO=[(338,'Global Pitch:VibA / Reaktor 6'),(81,'Comb_oscillator:POST-CUT:Cut / Reaktor 6'),(342,'Global Pitch:fine / Reaktor 6'),
      (339,'Global Pitch:VibF / Reaktor 6'),(429,'Global Pitch:bend / Reaktor 6'),(433,'Global Pitch:Detune / Reaktor 6')]
x=run(t,[(1,np.eye(4),np.eye(4),np.zeros((4,4)))],96.0,216.0,auto=[(1,e,p) for p,e in AUTO],name='c%dsong'%t)
print(t,x.shape,np.round(20*np.log10(np.sqrt((x**2).mean(0))+1e-9),1))
