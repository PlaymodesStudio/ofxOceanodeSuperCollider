import sys, time, pathlib, subprocess, os
sys.path.insert(0, 'tools/polycomb')
import preset_null_test as P
B = pathlib.Path('/private/tmp/claude-501/s/082639364471/scratchpad/santi1/bench')
beta = next((P.SC / 'Synthdefs').rglob('PolycombBetaBox2.scsyndef'))
defs = {n: (B / (n + '.scsyndef')) for n in ['bnull', 'bsaw1', 'bssaw', 'blp', 'bm4', 'bsvf', 'bnoise', 'bshape']}
defs['PolycombBetaBox2'] = beta
DUR = 60.0
def run(name, path):
    osc = B / (name + '.osc'); out = B / (name + '.wav')
    msgs = [(0.0, [P.msg('/d_recv', path.read_bytes())]), (0.01, [P.msg('/s_new', name, 1000, 0, 0, 'gate', 1.0)]), (DUR, [P.msg('/g_freeAll', 0)]), (DUR + 0.01, [P.msg('/c_set', 0, 0.0)])]
    with open(osc, 'wb') as f:
        for t, m in msgs:
            b = P.bundle(t, m); f.write(P.struct.pack('>i', len(b)) + b)
    cmd = [str(P.SC / 'Scsynth/bin/scsynth'), '-N', str(osc), '_', str(out), '44100', 'WAV', 'float', '-o', '2', '-i', '0', '-U', P.plugin_path(), '-m', '262144']
    best = 1e9
    for _ in range(3):
        t = time.time(); r = subprocess.run(cmd, capture_output=True, text=True); best = min(best, time.time() - t)
    os.remove(out); os.remove(osc)
    return best, r.returncode
base = None
for n, p in defs.items():
    t, rc = run(n, p)
    if n == 'bnull': base = t
    print('%-18s %.2f s for %g s audio  -> %.2f %% of one core (minus null %.2f %%) rc %d' % (n, t, DUR, 100 * t / DUR, 100 * (t - base) / DUR, rc))
