#!/bin/sh
# Builds and runs the MidiFile Player engine tests (no openFrameworks needed).
# Optional argument: a folder of .mid files to list and summarise as well.
set -e
here="$(cd "$(dirname "$0")" && pwd)"
out="${TMPDIR:-/tmp}/midifile_test"
clang++ -std=c++17 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -Wall -Wextra -Wno-unused-parameter "$here/test.cpp" -o "$out"
"$out" "$@"
