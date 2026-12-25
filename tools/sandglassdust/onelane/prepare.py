#!/usr/bin/env python3.14
# Fills the work folder: copies of the SynthDef builds installed in OceanAudio that the three graphs use, the rig's helper defs
# (written by sdwrite.py), and the REAPER notes of tracks 3-5.   ONELANE_WORK=<folder> python3.14 prepare.py
import os, sys, shutil, glob
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
from rig import WORK, SC, notes_of
import sdwrite
os.makedirs(WORK + '/defs', exist_ok=True)
for n in ('EventADSR1 EventADSR2 Noise1 CompensatedSVF1 ChannelDuplicator2 SinReset2 ParabolicSaturator2 ChannelMapper2 Mapper1 Mapper2 '
          'Arithmetic1 Arithmetic2 Sig2 SampleAndHold1 SampleAndHold2 LogicOps1 LogicOps2 RegisterNoise1').split():
    f = glob.glob(SC + '/Synthdefs/**/%s.scsyndef' % n, recursive=True)
    shutil.copy(f[0], WORK + '/defs/'); print('installed build', f[0].replace(SC + '/', ''))
sdwrite.write_all(WORK + '/defs')
for i in (3, 4, 5): print('track', i, len(notes_of(i)), 'notes')
