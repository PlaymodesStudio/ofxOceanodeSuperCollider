#!/usr/bin/env python3
"""Fits PolyCombBox's "Reaktor" filter model (ReaktorMulti4: a 4-pole ladder with mixed outputs) to the ensembles'
PRE-CUT / POST-CUT (Reaktor's Multi/LP 4-Pole: PolycombBetaBox's ReaktorSVF4, which is that filter exactly).

    filter_calibration.py <scratch folder>        writes filter_fit.json beside this file

One voice of white noise through both instruments, offline (box_render.py); the Box's resonance, cutoff and level
that give the ensemble filter's response are searched on a grid:
  (the source at 0.05 so that neither instrument's saturator works)
  A  cutoff pitch 70, each of the six outputs (hp2 bp2 lp2 bp4 bl4 lp4) x six resonances: the Box Resonance (12
     values) with the nearest shape in 1/6-octave bands 40 Hz .. 4 kHz (down to 36 dB under the top), and the level
     left over
  B  both filters low-pass, res 0, at high cutoffs (pitch 96 .. 120): the Box cutoff that gives the same response
     up to 16 kHz (the ensemble's filter is not pre-warped: near the top it is brighter than its pitch says)
filter_fit.json: {"types": {"0".."5": [[res, box_res, cutoff_offset_st, gain_dB, misfit_dB] ...]},
                  "warp": {"2": [[pitch, box_pitch] ...], "5": [...]}}; box_map.filter_fit() interpolates it.
"""
import copy
import json
import pathlib
import sys

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import box_map            # noqa: E402
import box_render as br   # noqa: E402
import import_ensemble    # noqa: E402

RES = [0.0, 0.2, 0.4, 0.6, 0.8, 0.95]
BOX_RES = [0.0, 0.05, 0.1, 0.15, 0.2, 0.3, 0.4, 0.5, 0.6, 0.7, 0.8, 0.9]
OFFSETS = [0]          # (a cutoff offset is not told apart from a level by this fit: -2 st fitted as well as 0 and cost 1.5 dB of level)
HIGH = [96, 100, 104, 108, 112, 116, 120]
DUR, HOLD = 3.0, 2.4
LEVEL = 0.05


def played(**over):
    """A plain PolyComb 1.7 voice in the played vocabulary: every control at its neutral value (conv_legacy17 on an
    empty snapshot), one voice of noise, no resonator, no modulation; then `over`."""
    import ensemble_played      # (puts tools/polycombbeta/convert on the path)
    import conv_legacy17
    P = conv_legacy17.convert({}, None, None)
    P.update(lfo1scale=0.0, lfo1offset=1.0, lfo2scale=0.0, lfo2offset=0.0, oscwave=5, oscshape=0, oscpw=0.0, voices=1, stereo=0.0,
             oscmode=3, combmode=3, oscscale=8, combscale=8, oscstep=0.0, combstep=0.0, osctrans=0.0, combtrans=0.0, combmix=0.0,
             combfb=0.0, combsat=48.0, precut=120.0, preres=0.0, pretype=2, cut=1.0, postres=0.0, posttype=2, postmod2=0.0, postenv=0.0,
             presatlfo1=0.0, level=1.0, ampcurve=1.0, attack=0.001, decay=0.001, sustain=1.0, release=0.02, glide=0.0005, gpitch=0.0, fine=0.5,
             viba=0.0, oscsinevib=0.0, oscdet=0.0, combdet=0.0, osclfo2=0.0, comblfo2=0.0, mono1amt=0.0, mono2amt=0.0, sublevel=0.0,
             osclevel=LEVEL)      # far below the saturators of both instruments
    P.update(over)
    return dict(name='cal', params=P, fx={}, gain_dB=0.0, era='A', source='calibration', notes=[])


def spectrum(x, lo, hi):
    import numpy as np
    n = 1 << 13
    m = x[int(0.4 * br.SR):int((0.15 + HOLD - 0.1) * br.SR)].sum(1).astype('float64')
    spec = np.zeros(n // 2 + 1)
    for i in range(0, len(m) - n, n // 4):
        spec += np.abs(np.fft.rfft(m[i:i + n] * np.hanning(n))) ** 2
    f = np.fft.rfftfreq(n, 1 / br.SR)
    out, a = [], lo
    while a < hi:
        b = a * 2 ** (1 / 6.0)
        sel = (f >= a) & (f < b)
        out.append(10 * np.log10(spec[sel].sum() / max(1, sel.sum()) + 1e-30))
        a = b
    return np.array(out)


def main():
    import numpy as np
    work = pathlib.Path(sys.argv[1])
    schema = import_ensemble.controls_from_source()
    base = box_map.to_box(played(), schema, calibrate_filters=False, staging='osc')[0]
    base['controls']['Osc_Amp'] = [LEVEL]

    def box_slot(pre=None, post=None):
        s = copy.deepcopy(base)
        c = s['controls']
        for prefix, keys, setting in ((0, ('Filter_Type', 'Cutoff', 'Resonance'), pre), (1, ('Post_Type', 'Post_Cutoff', 'Post_Resonance'), post)):
            if setting:
                c[keys[0]] = box_map.FILTER_TYPES[setting[0]]
                c[keys[1]] = [float(setting[1])]
                c[keys[2]] = [float(setting[2])]
        return s
    fit = dict(types={}, warp={})
    # ── A ──
    beta, box, index = [], [], {}
    for t in range(6):
        for r in RES:
            beta.append(dict(params=played(posttype=t, cut=0.5, postres=min(r, 0.98))['params'], fx={}))
        for r in BOX_RES:
            for o in OFFSETS:
                index[(t, r, o)] = len(box)
                box.append(box_slot(post=(t, 70 + o, r)))
    ys = br.render_beta(beta, work, dur=DUR, hold=HOLD, name='cal_beta_a')
    xs = br.render_box(box, work, dur=DUR, hold=HOLD, name='cal_box_a')
    sb = [spectrum(y, 40, 4000) for y in ys]
    sx = [spectrum(x, 40, 4000) for x in xs]
    ref = None
    for t in (2, 0, 1, 3, 4, 5):
        rows = []
        for k, r in enumerate(RES):
            target = sb[t * len(RES) + k]
            best = None
            for rb in BOX_RES:
                for o in OFFSETS:
                    d = sx[index[(t, rb, o)]] - target
                    d = d[target > target.max() - 36.0]      # (deeper down the two renders' floors differ)
                    err = float(np.sqrt(((d - d.mean()) ** 2).mean()))
                    if best is None or err < best[0]:
                        best = (err, rb, o, float(d.mean()))
            if ref is None:
                ref = best[3]              # low-pass 2, res 0: the passband of both is 1
            rows.append([r, best[1], best[2], round(ref - best[3], 2), round(best[0], 2)])
        fit['types'][str(t)] = rows
        print('type', t, rows, flush=True)
    # ── B ──
    for t in (2, 5):
        beta = [dict(params=played(pretype=t, posttype=t, precut=float(p), cut=(p - 20) / 100.0)['params'], fx={}) for p in HIGH]
        grid = list(range(92, 136))
        box = [box_slot(pre=(t, p, 0.0), post=(t, p, 0.0)) for p in grid]
        ys = br.render_beta(beta, work, dur=DUR, hold=HOLD, name='cal_beta_b')
        xs = br.render_box(box, work, dur=DUR, hold=HOLD, name='cal_box_b')
        sx = [spectrum(x, 500, 16000) for x in xs]
        rows = []
        for p, y in zip(HIGH, ys):
            target = spectrum(y, 500, 16000)
            errs = []
            for q, s in zip(grid, sx):
                d = s - target
                d = d - d[:6].mean()           # the levels agree in the octave 500 Hz .. 1 kHz (the passband)
                heard = target > target.max() - 36.0      # (deeper down the two renders' floors differ)
                errs.append((float(np.sqrt((d[heard] ** 2).mean())), q))
            rows.append([p, min(errs)[1], round(min(errs)[0], 2)])
        fit['warp'][str(t)] = rows
        print('warp', t, rows, flush=True)
    (HERE / 'filter_fit.json').write_text(json.dumps(fit, indent=1) + '\n')
    print('wrote', HERE / 'filter_fit.json')


if __name__ == '__main__':
    main()
