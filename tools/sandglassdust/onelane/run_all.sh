#!/bin/bash
# Every proof of REPORT.md, from scratch (about 10 minutes). Renders go to $ONELANE_WORK (default: the session scratch folder).
set -e
cd "$(dirname "$0")"
export ONELANE_WORK=${ONELANE_WORK:-/private/tmp/claude-501/s/082639364471/scratchpad/onelane/work}
mkdir -p results
python3.14 prepare.py              > results/prepare.txt
python3.14 snippet_dryrun.py "$ONELANE_WORK" > results/snippet_dryrun.txt
python3.14 snippet_render.py       > results/snippet_render.txt
python3.14 sinus_report.py 4       > results/sinus_A.txt
python3.14 sinus_report.py 5       > results/sinus_B.txt
python3.14 noise_report.py det     > results/noise_det.txt
python3.14 noise_report.py reg     > results/noise_register.txt
python3.14 noise_law_check.py      > results/noise_law.txt
python3.14 latency_variant.py      > results/latency_variant.txt
python3.14 noise_report.py stat 100 > results/noise_stat.txt
rm -rf "$ONELANE_WORK/tmp"
