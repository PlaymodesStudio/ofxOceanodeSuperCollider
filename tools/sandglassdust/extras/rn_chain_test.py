# (b), (c): the NOISE chain with RegisterNoise against the exact model of the track (noise/REPORT.md 3.1: the model that
# nulled against REAPER's stem to 96.7 dB; the stem itself is gone).
#   python3.14 rn_chain_test.py <SynthDef folder: RegisterNoise1, EventADSR1, CompensatedSVF1, Noise1@type4, xPlay1>
#                               <plugin folder with the new OceanodePrimitives.scx>
# Chain = the installed SynthDef builds as the app runs them: EventADSR1 -> RegisterNoise1 Levels (audio cable) ->
# CompensatedSVF1 HP -> CompensatedSVF1 LP, RegisterNoise1 with Sync To Transport on (anchors as scSynthdef sends them).
# (b) REAPER-exact drive: gate / trigger / peak / cutoffs as audio signals on their exact samples, the transport anchor on a
#     block boundary (no early landing): residual against the model.
# (c) the app's drive: kr sets landing on 64-sample blocks (gate and trigger at the note, ending one block early; peak and
#     cutoffs 40 ms ahead), the anchor at a play start that lands up to 63 samples early; 8 "playbacks" with other block
#     phases and start points (seeks), with drift-correction anchors every 0.5 s. Residual against the model, and each
#     note's level per band across playbacks, against the same drive with the Noise node (Type Clip, fresh draws).
import os, sys, numpy as np
from xlib import *
import rnmodel as M
DEFS, PLUG = sys.argv[1], sys.argv[2]
W = SCRATCH + '/rnchain'; os.makedirs(W, exist_ok=True)
plugins = [SC + '/Scsynth/bin/plugins', PLUG]
S = 100 * 64                      # render sample where the song (beat 0) starts in (b)
END = int(81.5 * SR)              # song samples compared: 0 .. 81.5 s (the last note ends at 80.6 s)
NOTES = M.note_samples()
RATE = 80.0 / 60.0

if os.path.exists(W + '/model.npy'): ref = np.load(W + '/model.npy')
else: ref = M.chain(END, NOTES); np.save(W + '/model.npy', ref)
FADER = M.FADER


def anchor(t, beat, hard, aid, playing=True):
    return (t, msg('/n_set', 1002, 'tsync', 1.0, 'tbpm', 80.0, 'trate', RATE if playing else 0.0, 'tposhi', 0.0,
                   'tposlo', float(beat), 'thard', float(hard), 'tanchor', float(aid)))


def graph(noise='RegisterNoise1'):
    ev = [(0.0, msg('/s_new', 'EventADSR1', 1001, 1, 0, 'out', 30, 'trigger', 0.0, 'gate', 0.0, 'attack', M.ATT, 'decay', M.DEC,
                    'sustain', M.SUS, 'release', M.REL, 'peak', 0.5)),
          (0.0, msg('/s_new', noise, 1002, 1, 0, 'out', 31, 'levels_sel', 1.0, 'type', 4.0)),
          (0.0, msg('/n_mapa', 1002, 'levels_ar', 30)),
          (0.0, msg('/s_new', 'CompensatedSVF1', 1003, 1, 0, 'in', 31, 'out', 32, 'cutp', 0.004, 'res', M.RES, 'type', 0.0)),
          (0.0, msg('/s_new', 'CompensatedSVF1', 1004, 1, 0, 'in', 32, 'out', 0, 'cutp', 61.5458, 'res', M.RES, 'type', 2.0))]
    return ev


def per_note(y, song0):
    """residual below each note (dB) and the whole passage, y = render, song sample 0 at render index song0"""
    out = []
    for s0, s1, p, v in NOTES:
        a, b = s0, s1 + int(0.15 * SR); r = ref[a:b]
        if song0 + a < 0: out.append(np.nan); continue
        x = y[song0 + a:song0 + b]; out.append(db(x - r, r))
    return out


def bands(x):
    X = np.abs(np.fft.rfft(x * np.hanning(len(x)))) ** 2; f = np.fft.rfftfreq(len(x), 1 / SR)
    edges = [20, 60, 120, 250, 500, 1000, 2000, 4000, 8000, 16000]
    return [10 * np.log10(X.sum() + 1e-30)] + [10 * np.log10(X[(f >= lo) & (f < hi)].sum() + 1e-30) for lo, hi in zip(edges[:-1], edges[1:])]


# ---------------- (b) exact drive
trig, gate, pk, hp, lp = M.drive(END, NOTES)
for i, a in enumerate((trig, gate, pk, hp, lp)): wav_write(W + '/d%d.wav' % i, a)
ev = graph()
t0 = (S + 16) / SR                # inside the block starting at S: everything lands on sample S
for i, bus in enumerate((20, 21, 22, 23, 24)):
    ev.append((0.0, msg('/b_allocRead', i, W + '/d%d.wav' % i, 0, 0)))
    ev.append((t0, msg('/s_new', 'xPlay1', 900 + i, 0, 0, 'buf', i, 'out', bus)))
ev += [(0.0, msg('/n_set', 1001, 'trigger_sel', 1.0, 'gate_sel', 1.0, 'peak_sel', 1.0)),
       (0.0, msg('/n_mapa', 1001, 'trigger_ar', 20, 'gate_ar', 21, 'peak_ar', 22)),
       (0.0, msg('/n_set', 1003, 'cutp_sel', 1.0)), (0.0, msg('/n_mapa', 1003, 'cutp_ar', 23)),
       (0.0, msg('/n_set', 1004, 'cutp_sel', 1.0)), (0.0, msg('/n_mapa', 1004, 'cutp_ar', 24)),
       anchor(t0, 0.0, 1, 1)]
y = render(ev, W + '/b.wav', (S + END) / SR + 0.2, DEFS, nch=1, plugins=plugins)[:, 0]
yb = y[S:S + END]
print('(b) REAPER-exact drive, RegisterNoise synced at beat 0: passage residual %.1f dB below the model (x fader: same ratio); '
      'per note %s dB' % (db(yb - ref, ref), np.round(per_note(y, S), 1)), flush=True)
os.remove(W + '/b.wav')

# ---------------- (c) the app's drive, several playbacks
rng = np.random.default_rng(20261225)


def app_events(song0, start_beat, hard, noise):
    """song0: render index (may be negative) of song sample 0; playback starts at start_beat"""
    ev = graph(noise)
    tp = (song0 + start_beat * M.SPB) / SR          # the play-start instant
    ev.append(anchor(tp, start_beat, hard, hard * 1000))
    for m in range(1, 200):                          # drift corrections every 0.5 s (land on blocks too: < 64 samples off)
        tb = tp + 0.5 * m
        ev.append((tb, msg('/n_set', 1002, 'tposlo', float(start_beat + 0.5 * m * RATE), 'tanchor', float(hard * 1000 + m))))
    for s0, s1, p, v in NOTES:
        if s0 < start_beat * M.SPB: continue
        on = (song0 + s0) / SR; off = (song0 + s1) / SR - 64.0 / SR
        ev.append((on - 0.040, msg('/n_set', 1001, 'peak', M.peak(p, v))))
        ev.append((on - 0.040, msg('/n_set', 1003, 'cutp', M.CUT[p][0])))
        ev.append((on - 0.040, msg('/n_set', 1004, 'cutp', M.CUT[p][1])))
        ev.append((on, msg('/n_set', 1001, 'gate', 1.0, 'trigger', 1.0)))
        ev.append((off, msg('/n_set', 1001, 'gate', 0.0, 'trigger', 0.0)))
    return [e for e in ev if e[0] >= 0.0]


starts = [0.0, 0.0, 0.0, 22.5, 22.5, 47.0, 0.0, 30.0]
runs = {}
for noise in ('RegisterNoise1', 'Noise1@type4'):
    runs[noise] = []
    for j, sb in enumerate(starts):
        k = 0 if j == 0 else int(rng.integers(1, 64))           # play start k samples into a block (j = 0: on a block start)
        song0 = S + k - int(round(sb * M.SPB))
        y = render(app_events(song0, sb, j + 1, noise), W + '/c.wav', (song0 + END) / SR + 0.2, DEFS, nch=1, plugins=plugins)[:, 0]
        keep = [i for i, (s0, s1, p, v) in enumerate(NOTES) if s0 >= sb * M.SPB]
        res = per_note(y, song0)
        lv = {i: bands(y[song0 + NOTES[i][0]:song0 + NOTES[i][1] + int(0.05 * SR)]) for i in keep}
        runs[noise].append(lv)
        ov = np.concatenate([y[song0 + NOTES[i][0]:song0 + NOTES[i][1] + int(0.15 * SR)] for i in keep])
        rv = np.concatenate([ref[NOTES[i][0]:NOTES[i][1] + int(0.15 * SR)] for i in keep])
        print('(c) %-14s playback %d: start beat %5.1f, %2d samples into a block: notes residual %6.1f dB; per note %s'
              % (noise, j, sb, k, db(ov - rv, rv), np.round([res[i] for i in keep], 1)), flush=True)
        os.remove(W + '/c.wav')

# spread of each note's band levels across the playbacks that played it
for noise in runs:
    sds = []
    for i in range(len(NOTES)):
        L = np.array([r[i] for r in runs[noise] if i in r])
        if len(L) > 2: sds.append(L.std(0, ddof=1))
    sds = np.array(sds)
    print('(c) %-14s level sd across playbacks, dB, mean over notes: overall %.2f | bands 20-60 .. 8k-16k %s'
          % (noise, sds[:, 0].mean(), np.round(sds[:, 1:].mean(0), 2)))
lvR = runs['RegisterNoise1']; refl = {i: bands(ref[s0:s1 + int(0.05 * SR)]) for i, (s0, s1, p, v) in enumerate(NOTES)}
d = np.array([np.array(r[i]) - np.array(refl[i]) for r in lvR for i in r])
print('(c) RegisterNoise1 - model (REAPER), per note and band, dB: mean |diff| overall %.2f, bands %s, largest %.2f'
      % (np.abs(d[:, 0]).mean(), np.round(np.abs(d[:, 1:]).mean(0), 2), np.abs(d[:, 1:]).max()))
dN = np.array([np.array(r[i]) - np.array(refl[i]) for r in runs['Noise1@type4'] for i in r])
print('(c) Noise1@type4   - model (REAPER), per note and band, dB: mean |diff| overall %.2f, bands %s, largest %.2f'
      % (np.abs(dN[:, 0]).mean(), np.round(np.abs(dN[:, 1:]).mean(0), 2), np.abs(dN[:, 1:]).max()))
