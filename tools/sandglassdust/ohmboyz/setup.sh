#!/bin/bash
# Makes a working copy of this folder that can render: setup.sh <new empty scratch folder>
# (host SynthDefs for VSTPlugin, copies of the app's installed builds the graph uses, the plugin states and two patched ones)
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"; R="$(cd "$HERE/../../.." && pwd)"; W="$1"
SCD="$HOME/Documents/OF/of_playmodes/openFrameworks/apps/Playmodes/OceanAudio/bin/data/Supercollider"
PY=${PY:-/opt/homebrew/bin/python3.13}      # needs numpy
mkdir -p "$W/nrt/defs" "$W/nrt/emptydefs" "$W/home" "$W/presets" "$W/gdefs"
cp "$HERE"/*.py "$HERE"/*.json "$W/"; cp "$HERE/../presets/11_fx1.vstpreset" "$HERE/../presets/11_fx2.vstpreset" "$W/presets/"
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
SynthDef(\\sgdF22,{|in=0,out=0| Out.ar(out,VSTPlugin.ar(In.ar(in,2),2))}).writeDefFile(d);
SynthDef(\\sgdI2,{|in=0,out=0| Out.ar(out,VSTPlugin.ar(nil,2))}).writeDefFile(d);
SynthDef(\\sgdPlay2,{|out=0,buf=0| Out.ar(out,PlayBuf.ar(2,buf,1,doneAction:2))}).writeDefFile(d);
"HOSTDEFS DONE".postln; 0.exit;
Y
( HOME="$W/home" "$SCD/Sclang/osx/sclang" -l "$W/conf.yaml" "$W/hostdefs.scd" < /dev/null > "$W/sclang.log" 2>&1 & pid=$!
  for i in $(seq 1 120); do kill -0 $pid 2>/dev/null || break; grep -q "ERROR" "$W/sclang.log" && { kill -9 $pid; echo "sclang error: see $W/sclang.log"; break; }; sleep 1; done; kill -9 $pid 2>/dev/null || true )
ls "$W/nrt/defs"
S="$SCD/Synthdefs"
for f in Effect/Time/Delay/FilteredFeedbackDelay/FilteredFeedbackDelay2 Effect/Filter/CompensatedSVF/CompensatedSVF2 Modulation/LFO/OceanodeLFO/OceanodeLFO2 \
         Modulation/LFO/LFO/LFO2 Effect/Dynamics/LinearGain/LinearGain2 Routing/ChannelMapper/ChannelMapper2 Routing/ChannelDuplicator/ChannelDuplicator2 \
         Mixing/AudioMerge/AudioMerge2_2 Effect/Time/Delay/Delay/Delay2 Utilities/Math/Mapper/Mapper2 Utilities/Math/Arithmetic/Arithmetic2 \
         Modulation/Ramps/Phasor/Phasor2 Utilities/Math/UnaryOps/UnaryOps2 Effect/Dynamics/CompressorPro/CompressorPro2 Utilities/Feedback/FeedbackNode/FeedbackNode2; do
  cp "$S/$f.scsyndef" "$W/gdefs/"; done
cp "$W/nrt/defs/sgdPlay2.scsyndef" "$W/gdefs/"
cd "$W" && $PY -c "
import ob
ob.patch('presets/dryonly.vstpreset',[(180,0.0)])     # Delay 1 Volume 0: only the dry signal
ob.patch('presets/fb0.vstpreset',[(176,0.0)])         # Delay 1 Fdbk 0: a single echo
print('presets patched')"
echo "ready: cd $W; $PY sigs.py; $PY prism.py; $PY plugin_renders.py; $PY proof.py B"
