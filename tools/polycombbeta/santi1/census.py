#!/usr/bin/env python3
"""Which PolycombBox engine features the app's PolycombBox sounds use (SANTI_1, the library snapshot_N.json, Presets/).

    python3.14 tools/polycombbeta/santi1/census.py [--list] [--library]

Counts per feature, so the additions to polycombBetaBox can be ranked by how many PolycombBox sounds they serve
beyond SANTI_1. A feature counts when it is audible (the part is on and its level / amount is not neutral).
"""
import json, os, pathlib, re, sys
from collections import Counter, defaultdict

DATA = pathlib.Path(os.environ.get('OCEANAUDIO_DATA', os.path.expanduser(
    '~/Documents/OF/of_playmodes/openFrameworks/apps/Playmodes/OceanAudio/bin/data'))) / 'nodeSnapshots/PolyComb'
TARGETS = ["Pitch", "FM Amt", "FM Ratio", "Cutoff", "Reso", "Comb Pitch", "Comb Fb", "Comb Mix", "Ring Mix", "Post Cut",
           "Drive", "PW", "Amp", "Pan"]
SOURCES = ['LFO%d' % i for i in range(1, 9)] + ['Env%d' % i for i in range(1, 5)] + ['Velocity', 'Random'] + \
          ['Ext%d' % i for i in range(1, 9)] + ['Voice', 'Delta']
OSCS = ['Saw', 'Tri', 'Pulse', 'Sine', 'SuperSaw', 'White', 'Pink', 'Dust', 'Impulse']


def snaps():
    out = []
    for f in sorted((DATA / 'banks').glob('*.json')):
        for s in json.loads(f.read_text()).get('slots', []):
            if isinstance(s, dict) and isinstance(s.get('controls'), dict): out.append(('%s/%s' % (f.stem, s.get('name')), s))
    # the library snapshot_N.json files hold the imported Reaktor PolyComb 1.7 bank (library.json), which
    # polycombBetaBox already plays from the ensemble itself: counted only with --library
    for f in (sorted(DATA.glob('snapshot_*.json'), key=lambda p: int(re.findall(r'\d+', p.stem)[0])) if '--library' in sys.argv else []):
        s = json.loads(f.read_text())
        if isinstance(s, dict) and isinstance(s.get('controls'), dict): out.append(('library/%s %s' % (f.stem, s.get('name', '')), s))
    for f in sorted((DATA / 'Presets').glob('*.json')):
        s = json.loads(f.read_text())
        if isinstance(s, dict) and isinstance(s.get('controls'), dict): out.append(('Presets/' + f.stem, s))
    # PolycombBox nodes saved inside the app's patches (the node's presetSave: polyComb = controls, polyCombLfos ...)
    for f in sorted((DATA.parents[1] / 'Presets').rglob('SC_polycombBox_*.json')):
        try: d = json.loads(f.read_text())
        except Exception: continue
        if not isinstance(d.get('polyComb'), dict): continue
        s = {'controls': d['polyComb'], 'voices': int(v0(d.get('Voices', 4), 4)), 'lfos': d.get('polyCombLfos', 2),
             'envs': d.get('polyCombEnvs', 1), 'exts': d.get('polyCombExts', 2), 'matrix': d.get('polyCombMatrix', []),
             'params': d.get('polyCombParams', [])}
        out.append(('patch/' + str(f.relative_to(DATA.parents[1] / 'Presets')), s))
    return out


def v0(x, d):
    if isinstance(x, list): return float(x[0]) if x else d
    if isinstance(x, bool): return float(x)
    return float(x) if isinstance(x, (int, float)) else d


def features(s):
    c = s['controls']; g = lambda k, d: v0(c.get(k, d), d); on = lambda k, d=False: bool(c.get(k, d))
    f = set()
    levels = {o: max([v0([x], 0) for x in (c.get(o, [1.0 if o == 'Saw' else 0.0]) if isinstance(c.get(o), list) else [c.get(o, 1.0 if o == 'Saw' else 0.0)])] or [0]) for o in OSCS}
    used = [o for o in OSCS if levels[o] > 1e-4]
    f.add('sources=' + '+'.join(used))
    if len(used) > 1: f.add('several sources mixed')
    for o in used: f.add('source ' + o)
    if on('FM_On'): f.add('FM'); f.add('FM feedback') if g('FM_Feedback', 0) > 0 else None
    if on('Filter_On', True): f.add('pre filter %s type %d' % (['Classic', '1.7'][int(g('Filter_Model', 0))], int(g('Filter_Type', 0))))
    else: f.add('pre filter off')
    if g('Key_Track', 0) > 0 and on('Filter_On', True): f.add('pre key track')
    if on('Comb_On'):
        f.add('comb %s' % ['Classic', 'Comb2', 'Color'][int(g('Resonator_Model', 0))])
        if g('Comb_Damp', 0) > 0: f.add('comb damp')
        if g('Comb_Glide', 0) > 0: f.add('comb glide')
        if g('Comb_Vib_Amount', 0) > 0: f.add('comb vibrato')
        if g('Comb_Detune', 0) > 0: f.add('comb own detune')
        if not on('Pitch_External', True) and on('Comb_Map_On'): f.add('comb own map')
        if on('Pitch_External', True) and int(g('Comb_Mode', 0)) == 1: f.add('comb fixed note')
        if g('Comb_Mix', 1) < 0.999: f.add('comb mix < 1')
    else: f.add('comb off')
    if on('Ring_On') and g('Ring_Mix', 1) > 0: f.add('ring')
    if on('Post_Filter_On'): f.add('post filter %s type %d' % (['Classic', '1.7'][int(g('Post_Filter_Model', 0))], int(g('Post_Type', 0))))
    if on('Shaper_On'): f.add('shaper')
    if on('Sub_On') and g('Sub_Level', 0.25) > 0: f.add('sub')
    drone = on('Drone') or int(g('Env_Mode', g('Gate_Mode', 0))) == 2
    f.add('drone' if drone else 'gated')
    if g('Trem_Depth', 0) > 0: f.add('tremolo')
    if g('Trem_Roundness', 1) < 1 and g('Trem_Depth', 0) > 0: f.add('tremolo roundness')
    if g('Vib_Amount', 0) > 0: f.add('vibrato')
    if g('Glide', 0) > 0: f.add('glide')
    if any(v0([x], 0) > 0 for x in (c.get('Detune', [0]) if isinstance(c.get('Detune'), list) else [c.get('Detune', 0)])): f.add('detune')
    f.add('pitch external' if on('Pitch_External', True) else 'pitch map mode %d' % int(g('Osc_Map_Mode', 0)))
    if on('Expand_Pitches'): f.add('expand pitches')
    if on('Extra_Voices'): f.add('extra voices pool')
    p = int(g('Placement', 0)); f.add('placement %s' % ['Spread', 'Channels', 'Manual'][p])
    for k in ('Comp_On', 'EQ_On', 'Blur_On', 'Echo_On', 'Reverb_On'):
        if on(k): f.add(k.replace('_On', '').lower() + (' model %d' % int(g('Echo_Model', 0)) if k == 'Echo_On' else ''))
    nl = int(s.get('lfos', 2))
    for li in range(nl):
        f.add('LFO model %s' % ['Off', 'Classic', 'Noise', 'Random'][int(g('LFO%d_Model' % (li + 1), 1))])
    m = [float(x) for x in s.get('matrix', [])]
    for i, a in enumerate(m):
        if abs(a) > 1e-4:
            src, t = divmod(i, 14)
            if src < len(SOURCES) and t < 14:
                f.add('route ->%s' % TARGETS[t]); f.add('route %s->' % SOURCES[src].rstrip('0123456789'))
    for prm in s.get('params') or []:
        if isinstance(prm, dict) and not str(prm.get('key', '')).startswith('@') and any(abs(float(v)) > 1e-4 for v in (prm.get('amounts') or {}).values()):
            f.add('modulate with: ' + prm['key'])
    f.add('voices %d' % int(s.get('voices', 16)))
    return f


def main():
    all_ = snaps()
    cnt = Counter(); who = defaultdict(list)
    for name, s in all_:
        for x in features(s):
            cnt[x] += 1; who[x].append(name)
    print('%d PolycombBox sounds (%s)' % (len(all_), ', '.join(sorted({n.split('/')[0] for n, _ in all_}))))
    for k, v in sorted(cnt.items(), key=lambda kv: (-kv[1], kv[0])):
        print('%4d  %s%s' % (v, k, ('   ' + '; '.join(who[k][:4])) if '--list' in sys.argv else ''))


if __name__ == '__main__':
    main()
