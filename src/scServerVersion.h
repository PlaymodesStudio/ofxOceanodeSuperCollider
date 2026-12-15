//
//  scServerVersion.h
//  ofxOceanodeSuperCollider
//
//  The scsynth this addon is tested with: the 3.14.1 server loading the
//  server's own UGens as built for 3.13.0.
//
//  3.14 changed how many UGens start (EnvGen, the LF oscillators, Phasor,
//  Sweep, Trig, Delay1, Decay ...) and was built with another compiler, so the
//  SynthDefs do not give the same samples with its UGens. Both versions share
//  plugin API 3, and with 3.13's UGen files the 3.14.1 server renders the
//  library sample for sample as 3.13 did (tools/scsynth_version_test).
//
//  tools/install_scsynth.sh <app>/bin/data installs exactly this set into
//  data/Supercollider/Scsynth and writes both versions to Scsynth/VERSION;
//  keep its versions equal to these. scStart warns at launch when the server
//  it found is another one.
//

#ifndef scServerVersion_h
#define scServerVersion_h

#define OCEANODE_SCSYNTH_VERSION "3.14.1"
#define OCEANODE_SCSYNTH_UGENS "3.13.0"

#endif /* scServerVersion_h */
