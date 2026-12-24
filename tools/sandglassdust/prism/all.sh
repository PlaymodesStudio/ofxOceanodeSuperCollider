#!/bin/zsh
# Everything on the model side again, after a change of pmodel.py / graph.py (Prism's renders are not redone)
cd ${0:A:h}; PY=/opt/homebrew/bin/python3.14
$PY export.py
$PY m_strikes.py > /dev/null 2>&1
($PY fitpart.py m 59 61 62 63 64 > tab/mlog_a.txt 2>&1 &); ($PY fitpart.py m 66 67 68 69 71 > tab/mlog_b.txt 2>&1 &); $PY fitpart.py m 73 74 75 76 > tab/mlog_c.txt 2>&1
sleep 25
$PY cmp_tab.py m > cmp_tab.txt 2>&1
$PY onset.py 59 66 73 > onset.txt 2>&1
$PY filt_scan.py 0.8,6 2>&1 | grep -v Warn > filt_scan.txt
$PY m_runs.py A8 B8 A9 B9 > /dev/null 2>&1
$PY cmp_runs.py 2>&1 | grep -v Warn > cmp_runs.txt
$PY steal_fit.py 2>&1 | grep -v Warn > steal_fit.txt
$PY cmp_pass.py pseudo 2>&1 | grep -v Warn > cmp_pass_pseudo.txt
$PY cmp_pass.py 0.085 2>&1 | grep -v Warn > cmp_pass_0.085.txt
echo ALLDONE
