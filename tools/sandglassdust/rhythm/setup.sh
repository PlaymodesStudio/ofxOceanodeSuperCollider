#!/bin/bash
# Makes a work folder for the rhythm measurements:  setup.sh <new empty folder>   then cd there and run the steps in REPORT.md ("Re-running").
# Host SynthDefs for VSTPlugin (Reaktor), copies of the app's installed SynthDef builds the chain uses, the scripts.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"; R="$(cd "$HERE/../../.." && pwd)"; W="$1"
SCD="$HOME/Documents/OF/of_playmodes/openFrameworks/apps/Playmodes/OceanAudio/bin/data/Supercollider"
mkdir -p "$W/nrt/defs" "$W/nrt/emptydefs" "$W/home" "$W/gdefs" "$W/presets" "$W/rp"
cp "$HERE"/*.py "$HERE"/*.json "$W/"
cat > "$W/conf.yaml" <<Y
includePaths:
    - $R/sclang/SCClassLibrary
    - $R/synthdefs/Oceanode
    - $SCD/Extensions/VSTPlugin/classes
excludePaths:
    []
postInlineWarnings: false
excludeDefaultPaths: true
Y
cat > "$W/hostdefs.scd" <<Y
var d="$W/nrt/defs";
SynthDef(\\rkF22,{|in=0,out=0| Out.ar(out,VSTPlugin.ar(In.ar(in,2),2))}).writeDefFile(d);
SynthDef(\\rkF22m,{|in=0,out=0| Out.ar(out,VSTPlugin.ar(In.ar(in,1).dup,2))}).writeDefFile(d);
SynthDef(\\rkI2,{|in=0,out=0| Out.ar(out,VSTPlugin.ar(nil,2))}).writeDefFile(d);
SynthDef(\\play1,{|out=0,buf=0| Out.ar(out,PlayBuf.ar(1,buf,1,doneAction:2))}).writeDefFile(d);
SynthDef(\\play2,{|out=0,buf=0| Out.ar(out,PlayBuf.ar(2,buf,1,doneAction:2))}).writeDefFile(d);
"HOSTDEFS DONE".postln; 0.exit;
Y
( HOME="$W/home" "$SCD/Sclang/osx/sclang" -l "$W/conf.yaml" "$W/hostdefs.scd" < /dev/null > "$W/sclang.log" 2>&1 & pid=$!
  for i in $(seq 1 120); do kill -0 $pid 2>/dev/null || break; sleep 1; done; kill -9 $pid 2>/dev/null || true )
grep -q "HOSTDEFS DONE" "$W/sclang.log" || { echo "host defs failed: $W/sclang.log"; exit 1; }
S="$SCD/Synthdefs"
for f in Modulation/Trigger/TransportPulse/TransportPulse1 Modulation/Random/RandomValues/RandomValues1 Routing/ChannelDuplicator/ChannelDuplicator2 \
         Utilities/Math/LogicOps/LogicOps2 Effect/Filter/BandpassFilter/BandpassFilter2 Effect/Dynamics/CompressorPro/CompressorPro2 \
         Effect/Dynamics/MSMax/MSMax2 Effect/Time/Delay/Delay/Delay2 Effect/Filter/CompensatedSVF/CompensatedSVF2 \
         Effect/Filter/Filter4Pole/Filter4Pole2 Effect/Distortion/SoftSaturator/SoftSaturator2 Modulation/Random/CongruentialRandom/CongruentialRandom1 Utilities/Math/Mapper/Mapper2; do cp "$S/$f.scsyndef" "$W/gdefs/"; done
cp "$SCD/../Presets/GENERATIVE_MUSIC/206--SANDGLASSDUST_ALLNATIVE/samples/trk01_bar.wav" "$W/rp/"
echo "ready: cd $W   (see REPORT.md, Re-running)"
