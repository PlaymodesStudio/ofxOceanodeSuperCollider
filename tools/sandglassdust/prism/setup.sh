#!/bin/zsh
# Rebuilds the working folder for these scripts somewhere disposable (renders are large: ~4 GB):
#     ./setup.sh /path/to/scratch/prism      then      cd there; python3.14 r_notes.py ...
# Copies the scripts and the saved Prism state, compiles the VSTPlugin host SynthDefs and the SynthDef builds the graph uses
# with the app's bundled sclang, and copies the installed builds. Nothing is written in the addon or in the app's data.
set -e
SRC=${0:A:h}; R=${SRC:h:h:h}; W=${1:?target folder}
SC=~/Documents/OF/of_playmodes/openFrameworks/apps/Playmodes/OceanAudio/bin/data/Supercollider
mkdir -p $W/nrt/defs $W/nrt/emptydefs $W/presets $W/home $W/scdefs $W/tab $W/build $W/scan $W/listen
cp $SRC/*.py $SRC/*.json $SRC/*.scd $SRC/*.sh $W/; cp $SRC/tab/*.json $W/tab/; cp $SRC/../presets/11_fx1.vstpreset $W/presets/
cat > $W/conf.yaml <<EOT
includePaths:
    - $R/sclang/SCClassLibrary
    - $R/synthdefs/Oceanode
    - $SC/Extensions/VSTPlugin/classes
excludePaths:
    []
postInlineWarnings: false
excludeDefaultPaths: true
EOT
cat > $W/conf2.yaml <<EOT
includePaths:
    - $R/sclang/SCClassLibrary
    - $R/synthdefs/Oceanode
    - $SC/Extensions/OceanodePrimitives
    - $SC/Extensions/OceanodeAnalog
excludePaths:
    []
postInlineWarnings: false
excludeDefaultPaths: true
EOT
run() { (cd $W && HOME=$W/home $SC/Sclang/osx/sclang -l $1 $2 "${@:3}" < /dev/null > $W/build/last.log 2>&1 & pid=$!; for i in $(seq 120); do sleep 1; kill -0 $pid 2>/dev/null || break; done; kill $pid 2>/dev/null || true) }
sed -e "s#var d=\"[^\"]*\"#var d=\"$W/nrt/defs\"#" $SRC/hostdefs.scd > $W/hostdefs.scd; run conf.yaml hostdefs.scd; rm -f $W/nrt/defs/*.txarcmeta
sed -e "s#var d=\"[^\"]*\"#var d=\"$W/scdefs\"#" $SRC/mydefs.scd > $W/mydefs.scd; run conf.yaml mydefs.scd
one() { run conf2.yaml $R/synthdefs/Oceanode/compileExact.scd $W/build $R/synthdefs/$1 "${@:2}"; grep -h COMPILE_EXACT $W/build/last.log; }
one Modulation/Envelope/eventADSR.scd 15; one Source/Noise/noise.scd 15 @type0; one Effect/Dynamics/lineargain.scd 15; one Effect/Dynamics/lineargain.scd 2
one Mixing/audioMerge.scd 15 2; one Effect/Filter/HPF.scd 15; one Effect/Filter/LPF.scd 15; one Effect/Resonators/customresonatorfreqs_partials.scd 15 18
one Routing/channelmapper.scd 15; one Routing/channelduplicator.scd 2; one Utilities/Math/clipminmax.scd 2; one Utilities/Math/unaryop.scd 2; one Utilities/Math/arithmetics.scd 2 @operation1
find $W/build -name "*.scsyndef" -exec cp {} $W/scdefs/ \;
cp $SC/Synthdefs/Effect/Time/Reverb/MetaVerb/MetaVerb2.scsyndef $W/scdefs/
ls $W/nrt/defs $W/scdefs
