#!/usr/bin/env python3
"""The opening of an NRT capture: the graph and the transport's first anchor.

A capture writes the whole graph (/s_new) at score time 0. scsynth builds a
synth's UGens on its first computed block, so a control set before that block
is no change to Changed.kr: a beat-0 anchor at the same score time never fires
its step (Render Audio lost the first hits, 2026-12-16). The controller now
starts the transport nrtStartLeadSeconds() (two blocks) into the score.

Asserts both: at time 0 the step is lost (if this starts passing, scsynth
changed and the lead may go), two blocks in it plays, on time.

Then the parameter gates (SampleBox pads, the Boxes' note gates; 2026-12-21:
every beat-0 note of a timeline Render Audio was lost, the anchor lead did not
help them). The capture used to write the patch's state at time zero AFTER the
first frame had evaluated beat 0, so a gate opening on beat 0 was already open
when its synth was built and the frame's own note-on, a frame later, was no
change. Render Audio now stops the transport while arming and writes that state
before the first frame (nrtStateBeforeFirstFrame): the gate is closed at zero
and opens one frame in. Both score shapes are rendered: the old one must stay
silent (else scsynth changed), the new one must play on the frame.
"""
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools/aliasingbox'))
from render_test import message, bundle, read_wav

RATE, BLOCK = 48000, 64
SCSYNTH = '/Applications/SuperCollider.app/Contents/Resources/scsynth'

with tempfile.TemporaryDirectory(prefix='rhythmbox-start-') as directory:
    out = Path(directory)
    classes = out / 'classes'; classes.mkdir()
    (classes / 'oceanodeParameter.sc').write_bytes((ROOT / 'synthdefs/Oceanode/oceanodeParameter.sc').read_bytes())
    config = out / 'config.yaml'
    config.write_text(f'includePaths:\n    - {ROOT}/sclang/SCClassLibrary\n    - {classes}\nexcludePaths: []\npostInlineWarnings: false\nexcludeDefaultPaths: true\n')
    source = out / 'tracks.scd'
    source.write_bytes((ROOT / 'synthdefs/Defaults/RhythmBox/scRhythmBoxTracks.scd').read_bytes())
    script = out / 'compile.scd'
    # A gate as SampleBox's pads read theirs: an edge of a control (samplebox.scd, fireTrig)
    probe = ('SynthDef(\\gateProbe, { Out.ar(0, K2A.ar(Trig1.kr(Changed.kr(\\fire.kr(0)), 0.05))) })'
             f'.writeDefFile("{out}");\n')
    script.write_text(f'Archive.archiveDir="{out}";\n"{source}".load;\n{probe}0.exit;\n')
    home = out / 'home'; home.mkdir()
    result = subprocess.run([str(ROOT / 'sclang/osx/sclang'), '-l', str(config), str(script)], capture_output=True,
                            text=True, timeout=120, stdin=subprocess.DEVNULL, env={'HOME': str(home)})
    assert 'RhythmBox typed dry sources written' in result.stdout, result.stdout + result.stderr
    synthdef = (out / 'CompiledSynthdefs/RhythmBox/RhythmBoxClickTrack.scsyndef').read_bytes()
    probedef = (out / 'gateProbe.scsyndef').read_bytes()

    def render(events, name):
        osc, wav = out / f'{name}.osc', out / f'{name}.wav'
        osc.write_bytes(b''.join(bundle(t, [c]) for t, c in sorted(events, key=lambda e: e[0])))
        result = subprocess.run([SCSYNTH, '-N', str(osc), '_', str(wav), str(RATE), 'WAV', 'float', '-U',
                                 '/Applications/SuperCollider.app/Contents/Resources/plugins', '-o', '2', '-i', '0',
                                 '-a', '1024', '-c', '512', '-m', '65536', '-w', '4096', '-z', str(BLOCK), '-D', '0'],
                                capture_output=True, text=True, timeout=30)
        assert result.returncode == 0, result.stdout + result.stderr
        samples, channels, rate = read_wav(wav)
        for i in range(int(0.4 * rate)):
            if samples[i * channels] > .1:
                return i / rate
        return None

    def first_onset(anchor_time):
        events = [(0., message('/d_recv', synthdef)), (0., message('/g_new', 1, 0, 0)),
                  (0., message('/s_new', 'RhythmBoxClickTrack', 1000, 1, 1, 'sync', 1., 'run', 0., 'play', 0.,
                               'out', 0, 'mixOut', 128, 'stepBus', 0, 'gateBus', 1, 'stepsPerBeat', 1.,
                               'numSteps', 16., 'bpm', 120., 'anchorHard', 0., 'anchorId', 0.)),
                  (0., message('/n_setn', 1000, 'stepOn', 64, *([1.] * 64))),
                  # The beat-0 anchor as scTransportSync sends it at a start: hard, fire.
                  (anchor_time, message('/n_set', 1000, 'sync', 1., 'bpm', 120., 'run', 1., 'anchorPos', 0.,
                                        'anchorFire', 1., 'anchorHard', 5., 'anchorId', 9.)),
                  (0.8, message('/g_freeAll', 1)), (0.81, message('/c_set', 0, 0.))]
        osc, wav = out / 'score.osc', out / 'render.wav'
        osc.write_bytes(b''.join(bundle(t, [c]) for t, c in sorted(events, key=lambda e: e[0])))
        result = subprocess.run([SCSYNTH, '-N', str(osc), '_', str(wav), str(RATE), 'WAV', 'float', '-U',
                                 '/Applications/SuperCollider.app/Contents/Resources/plugins', '-o', '2', '-i', '0',
                                 '-a', '1024', '-c', '512', '-m', '65536', '-w', '4096', '-z', str(BLOCK), '-D', '0'], capture_output=True, text=True, timeout=30)
        assert result.returncode == 0, result.stdout + result.stderr
        samples, channels, rate = read_wav(wav)
        # Beat 1 is at 0.5 s (120 BPM, one step a beat): look before it.
        for i in range(int(0.4 * rate)):
            if samples[i * channels] > .1:
                return i / rate
        return None

    lost = first_onset(0.0)
    assert lost is None, f'scsynth now fires an anchor set before the first block (onset {lost}): the lead may go'
    print('PASS: anchor at score time 0, with the graph: beat 0 lost (the bug)')
    lead = 2 * BLOCK / RATE
    onset = first_onset(lead)
    assert onset is not None, 'a two-block lead did not bring beat 0 back'
    # Control-rate: within one block after the transport's zero, as every
    # later step is after its beat.
    assert lead - 1e-9 <= onset <= lead + BLOCK / RATE + 1e-9, (onset, lead)
    print(f'PASS: anchor two blocks in: beat 0 at {onset * 1000:.2f} ms (lead {lead * 1000:.2f} ms)')

    # The gates. The score as a capture writes it: the graph at zero, the
    # patch's state at zero, the first frame's changes at lead + one frame.
    lead, frame = 2 * BLOCK / RATE, 1 / 60

    def gate_onset(state_at_zero, opens_at=lead + frame):
        return render([(0., message('/d_recv', probedef)), (0., message('/g_new', 1, 0, 0)),
                       (0., message('/s_new', 'gateProbe', 1001, 1, 1, 'fire', 0.)),
                       (0., message('/n_set', 1001, 'fire', state_at_zero)),
                       (opens_at, message('/n_set', 1001, 'fire', 1.)),
                       (0.8, message('/g_freeAll', 1)), (0.81, message('/c_set', 0, 0.))], 'gate')

    lost = gate_onset(1.)
    assert lost is None, f'a gate open at zero now fires (onset {lost}): scsynth changed'
    print('PASS: state written after the first frame (gate already open at zero): beat-0 note lost (the bug)')
    onset = gate_onset(0.)
    assert onset is not None, 'a gate closed at zero and opened a frame in did not play'
    # A set lands on the start of its block
    assert lead + frame - BLOCK / RATE - 1e-9 <= onset <= lead + frame + 1e-9, (onset, lead + frame)
    print(f'PASS: state written before the first frame: beat-0 note at {onset * 1000:.2f} ms')

    # A timeline note set on a frame is back-dated to where inside the frame it
    # began (ofxOceanodeScheduling::ScopedFrameBackdate): beat 0's lands exactly
    # on the lead (the capture's time floor). Two blocks in, it must still play.
    onset = gate_onset(0., lead)
    assert onset is not None, 'a gate opening exactly at the lead did not play'
    assert lead - BLOCK / RATE - 1e-9 <= onset <= lead + 1e-9, (onset, lead)
    print(f'PASS: back-dated beat-0 note, opening at the lead: at {onset * 1000:.2f} ms')
