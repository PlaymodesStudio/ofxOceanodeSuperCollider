#!/usr/bin/env python3
"""Reaktor PolyComb presets -> PolyCombBox snapshot banks.

    import_ensemble.py ENSEMBLE.ens [--bank NAME ...]            every snapshot of the file's banks (or the banks named)
    import_ensemble.py ENSEMBLE.ens --state FILE.vstpreset       the live state of the plugin in a DAW project
                                    [--name NAME]                (REAPER: the track's Reaktor chunk as a .vstpreset)
    common:  --out DIR (default tools/polycomb/imported)  --suffix " v2"  --channels 2  --master 0.8
             --staging post|osc  --resonator-model classic|ensemble  --max-voices 24  --velocity 96  --bpm 80
             --set NAME=VALUE  --title NAME  --decode-cache DIR

Two steps, two modules:
  ensemble_played.py   what the ensemble PLAYS for a preset: Reaktor's fader quantisation, the neutral value of the
                       controls a snapshot does not store, and the laws of the version of the ensemble that made
                       the preset (PolyComb 1.7; 6; 7; 8 .. 10). The PolycombBetaBox converter's own code and tables
                       (tools/polycombbeta/convert, checked against Reaktor), so both importers agree.
  box_map.py           those values as PolyCombBox controls, law by law, with a list per preset of what this
                       instrument cannot express. Its resonator() is the one place the resonator is mapped.
Nothing is ever written over an existing file, and never into an application's data folder: the banks go to --out
under new names; installing them is a separate decision. import_check.py prints played values next to the written
controls and checks them against the PolycombBetaBox banks; import_render_check.py compares renders.

Files written to --out:
    <title> - <bank><suffix>.json      a bank of the node (128 slots at most; a snapshot keeps its place in the bank)
    native-controls.json               the node's controls as read from its source (what the slots hold)
    import-report<suffix>.json         per preset: era and source, played values, the voices' pitches, the level
                                       staging, clipped values, limits (what the Box cannot express), notes
"""
import argparse, json, math, pathlib, re, sys
ROOT = pathlib.Path(__file__).resolve().parents[2]
HERE = pathlib.Path(__file__).resolve().parent
OUT = HERE / 'imported'
if str(HERE) not in sys.path:
    sys.path.insert(0, str(HERE))


def write(path, value):
    """A new file: an existing one is never replaced (converted presets do not go over existing ones)."""
    path = pathlib.Path(path)
    if path.exists():
        raise SystemExit('%s exists: nothing is written over an existing file (choose another --out or --suffix)' % path)
    path.write_text(json.dumps(value, indent=2, ensure_ascii=False, allow_nan=False) + '\n')


def clamp(v, a, b):
    return max(a, min(b, v))


# ── the wave lists as the shared LFO's shapes (lfo_shapes_test.py renders them against the real LFO; box_map.to_box
#    writes the same shapes) ──
def lfo_shape(wave):
    """Native morph positions: triangle=0, cosine=.5, square=1."""
    return 1.0 if wave==3 else 0.0 if wave in (1,2,4) else .5

# the LFO waveform Lists' values: 0 saw up, 1 saw down, 2 pulse, 3 triangle,
# 4 sine, 5 stepped random, 6 smooth random (bRWN2), 7 jumps (mono only);
# a value past the List's end is its last entry
LFO_RANDOM={5:1,6:2,7:3}
def pulse_duty(width):
    """The original pulse: high from the cycle's start for 0.5 + W/2 of it (W -1..1).
    The shared LFO's square keeps its width only up to 2/3 (wider, it splits)."""
    return clamp(.5+width*.5,.01,.66)
def lfo_phase(wf,phase,width):
    """The shared LFO's square is centred on the cycle (high around 0.5): the
    original's pulse starts high, so it is read 0.5 - duty/2 later."""
    return (phase+(.5-pulse_duty(width)/2 if wf==2 else 0))%1
def lfo_wave(put,L,row,count,width,smooth):
    # snapshots store the List's row from 1 (5: Sin); its value is the row - 1
    # (0 Saw, 1 SawI, 2 Pls, 3 Tri, 4 Sin, 5 Rnd, 6 bRWN2, 7 jumps); past the end: the last row
    wf=min(max(int(row)-1,0),count-1)
    put(L+'Random_Type',LFO_RANDOM.get(wf,0));put(L+'Random_Smooth',smooth if wf==5 else 0.0)
    put(L+'Noise',False);put(L+'S&H_Glide',0.0)
    put(L+'Round',{2:1.0,3:0.0,0:0.0,1:0.0}.get(wf,.5))
    put(L+'Skew',-1 if wf==0 else 1 if wf==1 else 0)
    put(L+'Width',pulse_duty(width) if wf==2 else .5);put(L+'Centered',True)
    return wf


def lfo_span(gain, offset):
    """Middle and half-swing of clip(gain x unipolar + offset, 0, 1) (the first importer's bipolar routes)."""
    lo = clamp(offset, 0, 1); hi = clamp(offset + gain, 0, 1)
    return (lo + hi) * .5, (hi - lo) * .5


def controls_from_source():
    """Literal defaults/ranges from the current production sources, no app execution."""
    cpp=(ROOT/'src/nodes/boxSynths/polyComb/scPolyComb.cpp').read_text();header=(ROOT/'src/nodes/boxSynths/polyComb/scPolyComb.h').read_text()
    types={}
    for typ,names in re.findall(r'ofParameter<([^<>]+)>\s+([^;]+);',header):
        for name in names.split(','):
            name=name.strip().split('[')[0];types[name]=typ
    out={}
    def number(s):return float(s.rstrip('fF'))
    for var,name,d,lo,hi in re.findall(r'(\w+)\.set\("([^"]+)",\s*([-\d.]+f?),\s*([-\d.]+f?),\s*([-\d.]+f?)\)',cpp):
        if var not in types or name in ('Voices','Channels','Master'):continue
        typ=types[var]
        if typ not in ('float','int'):continue
        out[name.replace(' ','_')]=dict(name=name,default=int(number(d)) if typ=='int' else number(d),min=number(lo),max=number(hi),type=typ)
    for var,name,val in re.findall(r'(\w+)\.set\("([^"]+)",\s*(true|false)\)',cpp):
        if var in types and name not in ('Show','Scramble'):out[name.replace(' ','_')]=dict(name=name,default=val=='true',type='bool')
    out['Ring_Pitch_Source']=dict(name='Ring Pitch Source',default=1,min=0,max=2,type='int')
    out['Scramble']=dict(name='Scramble',default=False,type='bool')
    for var,name,d,lo,hi in re.findall(r'vec\((\w+),\s*"([^"]+)",\s*([-\d.]+f?),\s*([-\d.]+f?),\s*([-\d.]+f?)\)',cpp):
        out[name.replace(' ','_')]=dict(name=name,default=[number(d)],min=number(lo),max=number(hi),type='vector')
    out['Comb_Pitch']=dict(name='Comb Pitch',default=[0.0],min=-48,max=127,type='vector')
    # Pitch & Harmony maps and Delta: set in loops / with named limits in the source
    for pre in ('Osc_Map_','Comb_Map_'):
        for k,(d,lo,hi,typ) in dict(Shape=(0,0,2,'int'),First=(1.0,0,32,'float'),Interval=(3.0,-24,24,'float'),Transpose=(0.0,-72,72,'float'),
                Bend=(1.0,1,6,'float'),Mode=(0,0,3,'int'),Quantize=(0,0,2,'int'),Root=(0.0,0,11,'float'),Harmonic_Base=(36.0,0,127,'float'),
                Fine_Tune=(0.0,-1,1,'float'),Span=(0.0,0,48,'float')).items():out[pre+k]=dict(name=(pre+k).replace('_',' '),default=d,min=lo,max=hi,type=typ)
        out[pre+'Tones']=dict(name=pre.replace('_',' ')+'Tones',default=[0.0,2,4,5,7,9,11],min=0,max=24,type='vector')
        for k,d,lo,hi,typ in [('New_Seed_On_Gate',False,0,1,'bool'),('Cycle_Shift',0,-31,31,'int'),('Scale',0,0,1024,'int'),('Skew',-1.,-1,1,'float'),('Roundness',0.,0,1,'float'),('PW',.5,.001,1,'float'),('Pow',0.,-1,1,'float'),('Octave_Jump',1.0,0,4,'float'),('Num_Waves',1.0,0,16,'float'),('Version',2,2,2,'int'),('Degree_Offset',0.,-256,256,'float'),('Invert',False,0,1,'bool'),('Symmetry',0,0,32,'int'),('Comb',0.,0,1,'float'),('Index_Quantize',0.,0,16,'float'),('Index_Random',0.,0,16,'float'),('Seed',0,0,9999,'int')]:
            out[pre+k]=dict(name=(pre+k).replace('_',' '),default=d,min=lo,max=hi,type=typ)
        out[pre+'Table']=dict(name=pre.replace('_',' ')+'Table',default=[float(i) for i in range(12)],min=0,max=11,type='vector')
    for k,d in (('Delta_LFO_A',0),('Delta_LFO_B',1)):out[k]=dict(name=k.replace('_',' '),default=d,min=0,max=7,type='int')
    out['Pan']=dict(name='Pan',default=[.5],min=0,max=1,type='vector')
    for b,f in zip(('Low','Lo_Mid','Mid','Hi_Mid','High'),(80,250,1000,4000,12000)):
        for suffix,d,lo,hi in (('',0,-24,24),('_Freq',f,20,20000),('_Slope' if b in ('Low','High') else '_Q',1,.1,4 if b in ('Low','High') else 20)):
            key='EQ_'+b+suffix;out[key]=dict(name=key.replace('_',' '),default=float(d),min=lo,max=hi,type='float')
    mod=(ROOT/'src/nodes/boxSynths/shared/scModulation.cpp').read_text()
    # Defaults are the shared source setup's literal values, repeated per source.
    vectors={'Beats':(1,.125,512),'Hz':(1,0,50),'S&H':(0,0,32),'Detune':(0,0,8),'Round':(.5,0,1),'Skew':(0,-1,1),'Width':(.5,0,1),'Gain':(1,1,16),'Pow':(0,-1,1),'BiPow':(0,-1,1)}
    scalars={'Phase':(0,0,1),'S&H_Glide':(0,0,10),'Noise_Scale':(1,0,10),'Spread':(1,0,16),'Invert':(0,0,1),'Shuffle':(0,0,1),'Random':(0,0,1),'Offset':(0,-8,8),'Combination':(0,0,1)}
    for i in range(1,9):
        for suffix,(d,lo,hi) in vectors.items():
            if suffix=='Beats':d=2**min(i-1,4)
            out[f'LFO{i}_{suffix}']=dict(default=[float(d)],min=lo,max=hi,type='vector')
        for suffix,(d,lo,hi) in scalars.items():out[f'LFO{i}_{suffix}']=dict(default=float(d),min=lo,max=hi,type='float')
        for suffix,d in [('Sync',True),('Centered',True),('Noise',False),('Normalize',False)]:out[f'LFO{i}_{suffix}']=dict(default=d,type='bool')
        for suffix,d,hi in [('Symmetry',0,8),('Quantize',32,32),('Modulo',32,32),('Random_Type',0,3),('Steps',0,32)]:out[f'LFO{i}_{suffix}']=dict(default=d,min=0 if suffix in ('Symmetry','Random_Type','Steps') else 1,max=hi,type='int')
        out[f'LFO{i}_Model']=dict(default=1,min=0,max=3,type='int')
        out[f'LFO{i}_Value']=dict(default=0.0,min=0,max=1,type='float')
        out[f'LFO{i}_Random_Smooth']=dict(default=0.0,min=0,max=10,type='float')
        out[f'LFO{i}_Smooth']=dict(default=0.0,min=0,max=4,type='float')   # a one-pole low-pass on the LFO's output, cutoff 1 / T Hz
    for e in range(1,5):
        for suffix,d,lo,hi in [('Attack',.01,.001,10),('Decay',.5,.001,10),('Sustain',0,0,1),('Release',.5,.001,20),('Attack_Curve',-4,-12,12),('Decay_Curve',-4,-12,12),('Release_Curve',-4,-12,12),('Vel',0,0,1)]:
            out[f'Env{e}_{suffix}']=dict(default=float(d),min=lo,max=hi,type='float')
    return out


def refuse_app_data(path):
    """Converted presets are never written into an application's data folder (bin/data)."""
    parts = pathlib.Path(path).resolve().parts
    if any(a == 'bin' and b == 'data' for a, b in zip(parts, parts[1:])):
        raise SystemExit('%s is inside an application\'s bin/data: the importer does not write there (install is a separate step)' % path)


def note_of(preset, report):
    place = ('%s %d' % (preset['bank'], preset['slot'] + 1)) if preset.get('bank') is not None else 'live state'
    text = '%s, %s; pitches: %s' % (preset['source'], place, report['pitch_mode'])
    if report['limits']:
        text += '; not as the ensemble: ' + ', '.join(sorted(report['limits']))
    return text


def convert(presets, schema, args):
    """[(slot, entry of the report)] for a list of played presets."""
    import box_map
    out = []
    forced = {k.strip(): float(v) for k, v in (x.split('=', 1) for x in args.set)}
    for p in presets:
        if forced:
            p['params'] = dict(p['params'], **forced)
            p['source'] += ' (set: %s)' % ', '.join('%s %g' % kv for kv in sorted(forced.items()))
        slot, rep = box_map.to_box(p, schema, channels=args.channels, master=args.master, staging=args.staging,
                                   resonator_model=args.resonator_model, max_voices=args.max_voices, velocity=args.velocity)
        slot['importNote'] = note_of(p, rep)
        entry = dict(name=p['name'], bank=p.get('bank'), slot=p.get('slot'), era=p['era'], source=p['source'],
                     neutral=p.get('neutral', []), ensemble_notes=p.get('notes', []), played=p['params'], fx=p.get('fx', {}),
                     fx_gain_dB=p.get('gain_dB', 0.0))
        entry.update(rep)
        out.append((slot, entry))
    return out


def migrated(slots):
    """The node's own migration of saved controls (scPolyCombMigration.h, as on recall): whole / fine tunings split,
    older fields filled. Skipped with a warning where the helper cannot be built (the node does it on recall)."""
    try:
        from migration import migrate
        for slot, controls in zip(slots, migrate([s['controls'] for s in slots])):
            slot['controls'] = controls
    except Exception as e:      # no compiler / no OF checkout
        print('note: the node\'s control migration was not run here (%s); the node runs it on recall' % str(e).split('\n')[0][:120])
    return slots


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('ensemble', type=pathlib.Path)
    ap.add_argument('--bank', action='append', help='import only this bank of the file (repeatable)')
    ap.add_argument('--state', type=pathlib.Path, help='a live plugin state of this ensemble (.vstpreset / VST chunk)')
    ap.add_argument('--name', help='--state: the snapshot\'s name (default: the state file\'s name)')
    ap.add_argument('--out', type=pathlib.Path, default=OUT)
    ap.add_argument('--suffix', default=' v2', help='appended to every file name (default " v2")')
    ap.add_argument('--title', help='the banks\' common name (default: Reaktor PolyComb 1.7 / Reaktor PolyComb 10 / Reaktor <file name>)')
    ap.add_argument('--channels', type=int, default=2, help='the node\'s Channels the levels are set for (its spreader\'s level depends on it)')
    ap.add_argument('--master', type=float, default=0.8, help='the node\'s Master the levels are set for')
    ap.add_argument('--staging', choices=('post', 'osc'), default='post',
                    help='post: Osc Amp keeps the saturators where the ensemble\'s are, the rest of the level in a gain stage after the voice; osc: everything in Osc Amp')
    ap.add_argument('--resonator-model', choices=('classic', 'ensemble'), default='classic',
                    help='classic: the comb the node always had, for every preset (plays in every build); ensemble: the node\'s Resonator Model Comb2 / Color for the presets made with those loops (box_map.resonator)')
    ap.add_argument('--velocity', type=float, default=96.0, help='the velocity at which a preset with an Amp curve other than 1 has the ensemble\'s level (the Box\'s velocity response is linear)')
    ap.add_argument('--max-voices', type=int, default=24, help='the ensemble\'s voice count at Voices 1 (24; PolyComb_16osc: 16)')
    ap.add_argument('--bpm', type=float, default=80.0, help='the tempo the 1.7 delay\'s synced time is resolved for')
    ap.add_argument('--era-d', choices=('rule', 'today'), default='rule', help='today-structure presets as the version they were saved with played them, or as today\'s file does')
    ap.add_argument('--set', action='append', default=[], metavar='NAME=VALUE',
                    help='a played value for every preset of this run, in the ensemble\'s vocabulary (repeatable): e.g. combkeydraw=0, '
                         'comboctdraw=0, oscoctdraw=0: the random key / octaves an ensemble drew when it was loaded (see README)')
    ap.add_argument('--decode-cache', type=pathlib.Path, help='folder for the decoded ensemble (the decoder takes a few seconds)')
    args = ap.parse_args()
    refuse_app_data(args.out)
    import ensemble_played
    ens = ensemble_played.Ensemble(args.ensemble, cache=args.decode_cache)
    schema = controls_from_source()
    stem = args.ensemble.stem
    title = args.title or ('Reaktor PolyComb 1.7' if ens.structure == '1.7' else 'Reaktor PolyComb 10' if stem.startswith('PolyComb_10') else 'Reaktor ' + stem.replace('_', ' '))
    args.out.mkdir(parents=True, exist_ok=True)
    report, written = {}, []
    if not (args.out / 'native-controls.json').exists():
        write(args.out / 'native-controls.json', schema)      # the node's controls as read from its source (types, ranges)
    if args.state:
        name = args.name or args.state.stem
        preset = ens.state_preset(args.state, name, bpm=args.bpm, max_voices=args.max_voices)
        (slot, entry), = convert([preset], schema, args)
        entry['state'] = {k: v for k, v in preset['state'].items() if k != 'tables'}
        migrated([slot])
        path = args.out / (re.sub(r'[/\\:]', '_', '%s - %s%s' % (title, name, args.suffix)) + '.json')
        write(path, dict(snapshotBank=1, active=0, source=args.ensemble.name, slots=[slot]))
        report[name] = [entry]
        written.append(path)
    else:
        banks = args.bank or [b for b in ens.banks() if b is not None]
        missing = [b for b in banks if b not in ens.banks()]
        if missing:
            raise SystemExit('no bank %s in %s (it has: %s)' % (missing, args.ensemble.name, ', '.join(str(b) for b in ens.banks())))
        for bank in banks:
            presets = ens.bank_presets(bank, bpm=args.bpm, era_d=args.era_d)
            pairs = convert(presets, schema, args)
            migrated([slot for slot, _ in pairs])
            slots = [None] * 128
            for (slot, entry), p in zip(pairs, presets):
                place = p['slot'] if p['slot'] is not None and 0 <= p['slot'] < 128 and slots[p['slot']] is None else slots.index(None)
                slots[place] = slot
            while slots and slots[-1] is None:
                slots.pop()
            path = args.out / (re.sub(r'[/\\:]', '_', '%s - %s%s' % (title, bank, args.suffix)) + '.json')
            write(path, dict(snapshotBank=1, active=-1, source=args.ensemble.name, sourceBank=bank, slots=slots))
            report[bank] = [entry for _, entry in pairs]
            written.append(path)
    path = args.out / ('import-report%s%s.json' % (args.suffix, '' if not args.state else ' ' + (args.name or args.state.stem)))
    write(path, dict(ensemble=args.ensemble.name, structure=ens.structure, channels=args.channels, master=args.master,
                     staging=args.staging, resonator_model=args.resonator_model, limits=__import__('box_map').LIMITS, banks=report))
    summary(report, written, path)


def summary(report, written, path):
    import box_map
    entries = [e for rows in report.values() for e in rows]
    eras, modes, limits = {}, {}, {}
    for e in entries:
        eras[e['era']] = eras.get(e['era'], 0) + 1
        modes[e['pitch_mode']] = modes.get(e['pitch_mode'], 0) + 1
        for code in e['limits']:
            limits[code] = limits.get(code, 0) + 1
    for p in written:
        print('wrote', p)
    print('report', path)
    print('%d presets; eras: %s; pitches: %s' % (len(entries), ', '.join('%s %d' % x for x in sorted(eras.items())), ', '.join('%s %d' % x for x in sorted(modes.items()))))
    print('values that did not fit a control: %d in %d presets; level correction not placed: %d presets'
          % (sum(len(e['clipped']) for e in entries), sum(1 for e in entries if e['clipped']), sum(1 for e in entries if e['gain_unplaced_dB'])))
    print('what the Box cannot express, by presets touched:')
    for code, count in sorted(limits.items(), key=lambda x: -x[1]):
        print('  %3d  %-24s %s' % (count, code, box_map.LIMITS[code][:110]))


if __name__ == '__main__':
    main()
