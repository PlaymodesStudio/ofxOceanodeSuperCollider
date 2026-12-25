#!/bin/zsh
# Builds a ~synthCreator source the way the app's sync does (metadata def + the channel counts given), with the app's
# bundled sclang and a private HOME; also compiles the test SynthDefs (helpers.scd, rn_testdefs.scd) into <work>/helpers.
#   ./build_synthdef.sh <work folder> <outdir> <source.scd> "[[1,[]],[2,[]]]"
# e.g. ./build_synthdef.sh /tmp/x /tmp/x/mv ../../../synthdefs/Effect/Time/Reverb/metaVerb.scd "[[1,[]],[2,[]]]"
set -e
X=${1:?work folder}; OUT=${2:?outdir}; SRC=${3:A}; BUILDS=${4:-"[[1,[]],[2,[]]]"}
HERE=${0:A:h}; R=${HERE:h:h:h}
D=~/Documents/OF/of_playmodes/openFrameworks/apps/Playmodes/OceanAudio/bin/data
mkdir -p $X/home $X/helpers $OUT
cat > $X/conf.yaml <<EOT
includePaths:
    - $R/sclang/SCClassLibrary
    - $R/synthdefs/Oceanode
    - $R/ugens/OceanodePrimitives
    - $D/Supercollider/Extensions/OceanodeAnalog
excludePaths:
    []
postInlineWarnings: false
excludeDefaultPaths: true
EOT
cat > $X/run_build.scd <<EOS
"$R/synthdefs/Oceanode/mainDefinitions.scd".load;
d = "$OUT";
~useSyncSynthCreator.($BUILDS);
"$SRC".load;
"BUILD_DONE".postln;
0.exit;
EOS
sc() { (cd $X && HOME=$X/home $D/Supercollider/Sclang/osx/sclang -l $X/conf.yaml "$@" < /dev/null > $X/build_last.log 2>&1); grep -E "DONE|rror" $X/build_last.log | grep -v BufFFT || true; }
sc $X/run_build.scd
sc $HERE/helpers.scd $X/helpers
sc $HERE/rn_testdefs.scd $X/helpers
ls -R $OUT
