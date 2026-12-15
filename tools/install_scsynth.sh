#!/bin/bash
# install_scsynth.sh — put the scsynth this addon is tested with into an app.
#
#   tools/install_scsynth.sh <app>/bin/data [--native-ugens] [--force]
#
# Installs, from the official SuperCollider releases (downloaded once, sha256
# checked):
#
#   <data>/Supercollider/Scsynth/bin/scsynth         the 3.14.1 server
#   <data>/Supercollider/Scsynth/bin/plugins/        the server's own UGens, from 3.13.0
#   <data>/Supercollider/Scsynth/Frameworks/         the library the server links
#   <data>/Supercollider/Scsynth/ugens_3.14.1/       3.14.1's own UGens, not loaded
#   <data>/Supercollider/Scsynth/VERSION             "3.14.1" and "ugens 3.13.0"
#
# which is where scStart.h looks first. The IDE, sclang, Qt and the help files
# are left out (about 30 MB instead of 700).
#
# Why 3.13's UGens: 3.14 changed how many UGens start (EnvGen, the LF
# oscillators, Phasor, Sweep, Trig, Delay1, Decay ...) and was built with
# another compiler, so SynthDefs do not give the same samples. Both versions
# share one plugin API (version 3), and with 3.13's UGen files the 3.14.1
# server renders the library sample for sample as 3.13 did
# (tools/scsynth_version_test). DiskIO_UGens is the exception: it is 3.14.1's,
# because it hands sound files to the server's own libsndfile.
#
#   --native-ugens   install 3.14.1's own UGens instead (ugens_3.13.0/ then
#                    holds the others). Presets can sound different.
#   --force          install again even when this set is already there.
#
# A Scsynth folder that is another server is kept beside as Scsynth_<version>.
# The downloads are kept in ~/Library/Caches/ofxOceanodeSuperCollider.
# Keep the versions below equal to src/scServerVersion.h (the app warns at
# launch when the installed server differs). macOS only.
set -euo pipefail

SC_VERSION="3.14.1"
SC_DMG_URL="https://github.com/supercollider/supercollider/releases/download/Version-3.14.1/SuperCollider-3.14.1-macOS-universal.dmg"
SC_DMG_SHA256="ed264b32752d27fc86e506dd0a7eb36de7c19ebce73c3fdf2ed5514f8c73f02e"

UGENS_VERSION="3.13.0"
UGENS_DMG_URL="https://github.com/supercollider/supercollider/releases/download/Version-3.13.0/SuperCollider-3.13.0-macOS-universal.dmg"
UGENS_DMG_SHA256="fae71509475d66d47bb7b8d204a57a0d6cd4bcb3d9e77c5f2670b916b7160868"
# UGen files that always come with the server (see above)
SERVER_OWN_UGENS="DiskIO_UGens.scx DiskIO_UGens_supernova.scx"

DATA=""; FORCE=0; NATIVE=0
for arg in "$@"; do
    case "$arg" in
        --force) FORCE=1 ;;
        --native-ugens) NATIVE=1 ;;
        -*) echo "unknown option $arg"; exit 1 ;;
        *) DATA="$arg" ;;
    esac
done
[ -n "$DATA" ] || { echo "usage: $0 <app>/bin/data [--native-ugens] [--force]"; exit 1; }
[ "$(uname)" = "Darwin" ] || { echo "macOS only"; exit 1; }
[ -d "$DATA" ] || { echo "No such folder: $DATA"; exit 1; }
SC="$DATA/Supercollider"
DEST="$SC/Scsynth"
mkdir -p "$SC"
if [ "$NATIVE" = 1 ]; then WANT_UGENS="$SC_VERSION"; else WANT_UGENS="$UGENS_VERSION"; fi
STAMP="$(printf '%s\nugens %s\n' "$SC_VERSION" "$WANT_UGENS")"

if [ "$FORCE" = 0 ] && [ -f "$DEST/VERSION" ] && [ "$(cat "$DEST/VERSION")" = "$STAMP" ] && [ -x "$DEST/bin/scsynth" ]; then
    echo "scsynth $SC_VERSION with the UGens of $WANT_UGENS is already in $DEST"
    exit 0
fi

CACHE="$HOME/Library/Caches/ofxOceanodeSuperCollider"
mkdir -p "$CACHE"
sha_of() { shasum -a 256 "$1" | cut -d' ' -f1; }
MOUNTS=()
STAGE="$(mktemp -d)"
cleanup() {
    for m in "${MOUNTS[@]:-}"; do [ -n "$m" ] && { hdiutil detach "$m" -quiet 2>/dev/null || true; rmdir "$m" 2>/dev/null || true; }; done
    rm -rf "$STAGE"
}
trap cleanup EXIT

release_app() {   # <url> <sha256>: downloads, checks, mounts; sets APP to the SuperCollider.app inside
    local url="$1" sha="$2" dmg="$CACHE/$(basename "$1")" mount
    if [ ! -f "$dmg" ] || [ "$(sha_of "$dmg")" != "$sha" ]; then
        echo "Downloading $(basename "$url") ..."
        curl -L --fail --progress-bar -o "$dmg.part" "$url"
        mv "$dmg.part" "$dmg"
    fi
    [ "$(sha_of "$dmg")" = "$sha" ] || { echo "Checksum mismatch: $dmg"; exit 1; }
    mount="$(mktemp -d)"; MOUNTS+=("$mount")
    hdiutil attach "$dmg" -nobrowse -readonly -quiet -mountpoint "$mount"
    APP="$mount/SuperCollider.app"
    [ -d "$APP" ] || { echo "No SuperCollider.app in $(basename "$dmg")"; exit 1; }
}

release_app "$SC_DMG_URL" "$SC_DMG_SHA256"; SERVER_APP="$APP"
release_app "$UGENS_DMG_URL" "$UGENS_DMG_SHA256"; UGENS_APP="$APP"

mkdir -p "$STAGE/bin" "$STAGE/Frameworks"
cp "$SERVER_APP/Contents/Resources/scsynth" "$STAGE/bin/scsynth"
cp -R "$SERVER_APP/Contents/Resources/plugins" "$STAGE/ugens_$SC_VERSION"
cp -R "$UGENS_APP/Contents/Resources/plugins" "$STAGE/ugens_$UGENS_VERSION"
for f in $SERVER_OWN_UGENS; do   # the same in both sets
    [ -f "$STAGE/ugens_$SC_VERSION/$f" ] && cp "$STAGE/ugens_$SC_VERSION/$f" "$STAGE/ugens_$UGENS_VERSION/$f"
done
mv "$STAGE/ugens_$WANT_UGENS" "$STAGE/bin/plugins"

# The libraries scsynth and the loaded UGens take from the app's Frameworks
# folder, and the ones those load in turn. bin/ and Frameworks/ sit as
# Resources/ and Frameworks/ do in the app, so @loader_path stays valid.
needed() {   # names of the Frameworks libraries the file $1 links
    otool -L "$1" | awk 'NR>1 {print $1}' | grep -E '^@(loader_path|rpath|executable_path)/' \
        | sed 's|.*/||' || true
}
queue="$( { needed "$STAGE/bin/scsynth"; for p in "$STAGE"/bin/plugins/*.scx; do needed "$p"; done; } | sort -u)"
while [ -n "$queue" ]; do
    next=""
    for lib in $queue; do
        [ -e "$STAGE/Frameworks/$lib" ] && continue
        [ -e "$SERVER_APP/Contents/Frameworks/$lib" ] || { echo "Missing library in the $SC_VERSION release: $lib"; exit 1; }
        cp -L "$SERVER_APP/Contents/Frameworks/$lib" "$STAGE/Frameworks/$lib"
        next="$next $(needed "$STAGE/Frameworks/$lib")"
    done
    queue="$(echo $next | tr ' ' '\n' | sort -u | grep -v '^$' || true)"
done

xattr -cr "$STAGE"
BAD="$(find "$STAGE" -type f \( -name scsynth -o -name '*.scx' -o -name '*.dylib' \) -print0 | xargs -0 -n 20 codesign -v 2>&1 || true)"
[ -z "$BAD" ] || { echo "A file of the releases has no valid signature:"; echo "$BAD"; exit 1; }
GOT="$("$STAGE/bin/scsynth" -v 2>/dev/null | sed -n 's/^scsynth \([0-9.]*\).*/\1/p' | head -1)"
[ "$GOT" = "$SC_VERSION" ] || { echo "The release holds scsynth '$GOT', not $SC_VERSION"; exit 1; }
printf '%s\n' "$STAMP" > "$STAGE/VERSION"

if [ -e "$DEST" ]; then
    HAVE="$( [ -x "$DEST/bin/scsynth" ] && "$DEST/bin/scsynth" -v 2>/dev/null | sed -n 's/^scsynth \([0-9.]*\).*/\1/p' | head -1 || true)"
    if [ -f "$DEST/VERSION" ] && [ "$HAVE" = "$SC_VERSION" ]; then
        rm -rf "$DEST"                     # an earlier install of this script: nothing of the user's
    else
        KEEP="$SC/Scsynth_${HAVE:-old}"
        n=1; while [ -e "$KEEP" ]; do n=$((n + 1)); KEEP="$SC/Scsynth_${HAVE:-old}_$n"; done
        mv "$DEST" "$KEEP"
        echo "The previous server is kept in $KEEP"
    fi
fi
mkdir -p "$DEST"
cp -R "$STAGE"/. "$DEST/"

echo "scsynth $SC_VERSION with the UGens of $WANT_UGENS installed in $DEST ($(du -sh "$DEST" | cut -f1 | tr -d ' '))"
