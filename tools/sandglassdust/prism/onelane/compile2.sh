#!/bin/zsh
# compile2.sh <source.scd relative to synthdefs/> <numChannels> [variable values...] [@typeN]  -> scdefs/
W=/private/tmp/claude-501/s/082639364471/scratchpad/macros/prism; SC=/Users/santiagovilanova/Documents/OF/of_playmodes/openFrameworks/apps/Playmodes/OceanAudio/bin/data/Supercollider; R=/Users/santiagovilanova/Documents/OF/of_playmodes/openFrameworks/addons/ofxOceanodeSuperCollider
src=$1; shift
mkdir -p $W/build2; rm -rf $W/build2/*
(cd $W && HOME=$W/home $SC/Sclang/osx/sclang -l $W/conf2.yaml $R/synthdefs/Oceanode/compileExact.scd $W/build2 $R/synthdefs/$src "$@" < /dev/null > $W/build2.log 2>&1 & pid=$!; for i in $(seq 300); do sleep 1; kill -0 $pid 2>/dev/null || break; done; kill $pid 2>/dev/null)
grep -h "COMPILE_EXACT\|ERROR" $W/build2.log | head -5
find $W/build2 -name "*.scsyndef" | while read f; do cp "$f" $W/scdefs/; echo "  -> $(basename $f)"; done
