#!/usr/bin/env python3
"""The polycombBetaBox node's controls, generated from its SynthDef.

    python3 tools/polycombbeta/gen_controls.py            # writes the header
    python3 tools/polycombbeta/gen_controls.py --check    # exit 1 if the header is stale

Reads synthdefs/Source/Special/polycombbetabox.scd and writes
src/nodes/boxSynths/polycombBetaBox/scPolycombBetaBoxData.h: one JSON string
(polycombBetaBoxData::controls) the node builds its window, snapshots and
SynthDef sends from. A control the .scd gains appears in the node after running
this again; no C++ changes.

What is read, in file order:
    f.(\\name, default, low, high)                              -> a slider
    OceanodeParameterDropdown.kr(\\name, default, 1, "A:B:C")   -> a dropdown
The note and routing controls (pitch, gate, out) are the node's own.

Per control: name (display name, unique: the node's parameter), key (the name
as the node saves it: spaces -> "_"), label (the short name inside its
section), sc (the SynthDef control), def, min, max, group, mode ("slider" |
"switch"), options (dropdowns), log / fmt / description (optional).

Names and groups: EXACT below (edit it freely), else the PREFIX rules, else a
title-cased name in the group "More". The groups appear in the window in the
order of GROUP_ORDER, then in the order the .scd first uses them.
"""
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
SCD = os.path.join(ROOT, "synthdefs", "Source", "Special", "polycombbetabox.scd")
OUT = os.path.join(ROOT, "src", "nodes", "boxSynths", "polycombBetaBox", "scPolycombBetaBoxData.h")

SKIP = {"pitch", "gate", "out"}

# The sections of the Sound tab, in this order (others after, as they come)
# (the window packs them, in this order, into up to five columns of even height)
GROUP_ORDER = ["Oscillator", "Pre filter", "Resonator", "Post filter", "Tremolo",
               "LFO 1", "LFO 2", "Mono LFO 1", "Mono LFO 2", "Global pitch", "Amp",
               "Osc pitch", "Osc mapping", "Osc sequence", "Comb pitch", "Comb mapping", "Comb sequence", "Sequencer",
               "Legacy"]

# sc name: (display name, group, label, extras)
#   extras: log (a logarithmic slider), fmt (printf format of the slider)
EXACT = {
    # Global Pitch (the ensemble's knobs, in their own 0..1 ranges)
    "transpose":    ("Transpose", "Global pitch", "Transpose", {"fmt": "%.2f st"}),
    "viba":         ("Vib A", "Global pitch", "Vib A", {}),
    "vibf":         ("Vib F", "Global pitch", "Vib F", {}),
    "fine":         ("Fine", "Global pitch", "Fine", {}),
    "bend":         ("Bend", "Global pitch", "Bend", {}),
    "detune":       ("Detune", "Global pitch", "Detune", {}),
    "gpitch":       ("Global Pitch Knob", "Global pitch", "Pitch", {"fmt": "%.0f st"}),
    "gtrans":       ("Global Trans", "Global pitch", "Trans", {"fmt": "%.0f deg"}),
    "glide":        ("Glide", "Global pitch", "Glide", {"log": True, "fmt": "%.4f s"}),
    "gatetrns":     ("Gate Trans", "Global pitch", "Gate Trans", {}),
    # Amp
    "level":        ("Level", "Amp", "Level", {}),
    "velocity":     ("Velocity", "Amp", "Velocity", {"fmt": "%.0f"}),
    "attack":       ("Attack", "Amp", "Attack", {"log": True, "fmt": "%.3f s"}),
    "decay":        ("Decay", "Amp", "Decay", {"log": True, "fmt": "%.3f s"}),
    "sustain":      ("Sustain", "Amp", "Sustain", {}),
    "release":      ("Release", "Amp", "Release", {"log": True, "fmt": "%.3f s"}),
    "ampcurve":     ("Amp Curve", "Amp", "Curve", {"fmt": "%.1f"}),
    "voices":       ("Voices", "Amp", "Voices", {"fmt": "%.0f"}),
    "stereo":       ("Stereo", "Amp", "Stereo", {}),
    "bpm":          ("Tempo", "Amp", "Tempo", {"fmt": "%.1f bpm"}),
    # Resonator
    "combtype":     ("Comb Type", "Resonator", "Type", {}),
    "combgain":     ("Comb Gain", "Resonator", "Gain", {"fmt": "%.4f"}),
    "combfb":       ("Comb Feedback", "Resonator", "Feedback", {}),
    "combshelf":    ("Comb Shelf", "Resonator", "Shelf", {"fmt": "%.2f dB"}),
    "color":        ("Comb Color", "Resonator", "Color", {"fmt": "%.1f"}),
    "combmix":      ("Comb Mix", "Resonator", "Mix", {}),
    "combsat":      ("Comb Saturation", "Resonator", "Saturation", {"fmt": "%.1f dB"}),
    "combmixlfo1":  ("Comb Mix LFO 1", "Resonator", "Mix LFO 1", {}),
    "combmixmod":   ("Comb Mix Mod", "Resonator", "Mix Mod", {}),
    "combkey":      ("Comb Key", "Resonator", "Key", {}),
    "mixlaw":       ("Comb Mix Law", "Resonator", "Mix Law", {}),
    # Oscillator
    "oscwave":      ("Osc Wave", "Oscillator", "Wave", {}),
    # (2026-12-26: two different shapers, labelled apart; their names and keys stay. Osc Shaper is the oscillator's own
    # power curve; Shaper (end of the chain, after POST-CUT) holds the ensemble's Saturator and PolycombBox's sine fold)
    "oscshape":     ("Osc Shaper", "Oscillator", "Shape (curve)", {"description":
                     "An oscillator characteristic (the ensemble's Osc Shaper): the raw oscillator through the power curve "
                     "sign(x) |x|^y, before the filters and the resonator; y from PW (below 0: 1 + PW, above: 1 + 15 PW). "
                     "Direct: the oscillator as it is. Not the Fold at the end of the chain."}),
    "oscpw":        ("Osc PW", "Oscillator", "PW", {}),
    "fmratio":      ("FM Ratio", "Oscillator", "Ratio", {"fmt": "%.0f st", "description":
                     "FM: the modulating sine, semitones from the voice's pitch (SawFM, Pulse, Triangle, Sine, SuperSaw)"}),
    "fmamp":        ("FM Depth", "Oscillator", "Classic Hz", {"fmt": "%.0f Hz", "description":
                     "FM, fixed depth (classic, the ensemble's): the same Hz on every voice, so low voices are modulated "
                     "harder than high ones. Added to Index's depth."}),
    "fmlfo2":       ("FM Depth LFO 2", "Oscillator", "FM LFO 2", {"fmt": "%.1f Hz"}),
    "osclfo1":      ("Osc LFO 1 Share", "Oscillator", "LFO 1 Share", {}),
    "osckey":       ("Osc Key", "Oscillator", "Key", {}),
    "osclevel":     ("Osc Level", "Oscillator", "Level", {}),
    # The two Pitch Sets (osc = oscillators, comb = resonators), their Mappings and their sequencers
    "oscmode":      ("Osc Tonal Mode", "Osc pitch", "Tonal Mode", {}),
    "osctrans":     ("Osc Trans", "Osc pitch", "Trans", {"fmt": "%.0f"}),
    "oscpitch":     ("Osc Pitch", "Osc pitch", "Pitch", {"fmt": "%.0f st"}),
    "oscoct8":      ("Osc Octave", "Osc pitch", "Octave", {"fmt": "%.0f"}),
    "oscfine":      ("Osc Fine", "Osc pitch", "Fine", {"fmt": "%.2f st"}),
    "osclfo2":      ("Osc Pitch LFO 2", "Osc pitch", "LFO 2", {"fmt": "%.2f st"}),
    "oscdet":       ("Osc Detune", "Osc pitch", "Detune", {"fmt": "%.2f st"}),
    "oscdetrnd":    ("Osc Detune Wide", "Osc pitch", "Detune Wide", {"fmt": "%.2f st"}),
    "oscdettick":   ("Osc Detune Tick", "Osc pitch", "Detune Tick", {}),
    "oscvib":       ("Osc Vibrato", "Osc pitch", "Vibrato", {}),
    "oscvibrate":   ("Osc Vibrato Rate", "Osc pitch", "Vib Rate", {"fmt": "%.3f Hz"}),
    # (the 1.7 pitch law: Tonal Mode "Manual 1.7" / "Scales 1.7" / "Harmonic 1.7"; it reads Trans, Map Wave, Map Step,
    # Map Bend, Scale and Harmonic Base. Pitch Quantize works in every mode)
    "oscbase":      ("Osc Harmonic Base", "Osc pitch", "Harmonic Base", {"fmt": "%.0f st"}),
    "oscquant":     ("Osc Pitch Quantize", "Osc pitch", "Quantize", {"fmt": "%.1f st"}),
    "oscmapbend":   ("Osc Map Bend", "Osc mapping", "Bend", {"fmt": "%.1f"}),
    "oscmapwave":   ("Osc Map Wave", "Osc mapping", "Wave", {}),
    "oscstep":      ("Osc Map Step", "Osc mapping", "Step", {"fmt": "%.2f"}),
    "oscrand":      ("Osc Map Random", "Osc mapping", "Random", {"fmt": "%.1f"}),
    "oscinv":       ("Osc Map Invert", "Osc mapping", "Invert", {}),
    "oscmaplen":    ("Osc Map Length", "Osc mapping", "Length", {"fmt": "%.1f"}),
    "oscmapq":      ("Osc Map Q", "Osc mapping", "Q", {"fmt": "%.1f"}),
    "oscrandtick":  ("Osc Map Random Tick", "Osc mapping", "Random Tick", {}),
    "oscscale":     ("Osc Scale", "Osc sequence", "Scale", {}),
    "oscscalekey":  ("Osc Scale Key", "Osc sequence", "Scale Key", {"fmt": "%.0f"}),
    "oscscaletrans":("Osc Scale Trans", "Osc sequence", "Scale Trans", {"fmt": "%.0f st"}),
    "oscoct":       ("Osc Seq Octave", "Osc sequence", "Octave", {"fmt": "%.0f"}),
    "oscoctrand":   ("Osc Seq Octave Random", "Osc sequence", "Oct Random", {"fmt": "%.0f"}),
    "oscoctstep":   ("Osc Seq Octave Step", "Osc sequence", "Oct Step", {}),
    "oscoctpoly":   ("Osc Seq Octave Poly", "Osc sequence", "Oct Poly", {}),
    "oscoctdraw":   ("Osc Seq Octave Draw", "Osc sequence", "Oct Draw", {"fmt": "%.0f"}),
    "osckeyrand":   ("Osc Seq Key Random", "Osc sequence", "Key Random", {"fmt": "%.0f"}),
    "osckeystep":   ("Osc Seq Key Step", "Osc sequence", "Key Step", {}),
    "osctrrand":    ("Osc Seq Transpose Random", "Osc sequence", "Transp Random", {"fmt": "%.0f st"}),
    "osctrq":       ("Osc Seq Transpose Q", "Osc sequence", "Transp Q", {"fmt": "%.0f st"}),
    "osctrstep":    ("Osc Seq Transpose Step", "Osc sequence", "Transp Step", {}),
    "oscgliss":     ("Osc Gliss", "Osc sequence", "Gliss", {"log": True, "fmt": "%.4f s"}),
    "osctick":      ("Osc Seq Tick", "Osc sequence", "Tick", {"log": True, "fmt": "%.3f beats"}),
    "combmode":     ("Comb Tonal Mode", "Comb pitch", "Tonal Mode", {}),
    "combtrans":    ("Comb Trans", "Comb pitch", "Trans", {"fmt": "%.0f"}),
    "combpitch":    ("Comb Pitch", "Comb pitch", "Pitch", {"fmt": "%.0f st"}),
    "comboct8":     ("Comb Octave", "Comb pitch", "Octave", {"fmt": "%.0f"}),
    "combfine":     ("Comb Fine", "Comb pitch", "Fine", {"fmt": "%.2f st"}),
    "comblfo2":     ("Comb Pitch LFO 2", "Comb pitch", "LFO 2", {"fmt": "%.2f st"}),
    "combdet":      ("Comb Detune", "Comb pitch", "Detune", {"fmt": "%.2f st"}),
    "combdetrnd":   ("Comb Detune Wide", "Comb pitch", "Detune Wide", {"fmt": "%.2f st"}),
    "combdettick":  ("Comb Detune Tick", "Comb pitch", "Detune Tick", {}),
    "combvib":      ("Comb Vibrato", "Comb pitch", "Vibrato", {}),
    "combvibrate":  ("Comb Vibrato Rate", "Comb pitch", "Vib Rate", {"fmt": "%.3f Hz"}),
    "combbase":     ("Comb Harmonic Base", "Comb pitch", "Harmonic Base", {"fmt": "%.0f st"}),
    "combquant":    ("Comb Pitch Quantize", "Comb pitch", "Quantize", {"fmt": "%.1f st"}),
    "combmapbend":  ("Comb Map Bend", "Comb mapping", "Bend", {"fmt": "%.1f"}),
    "combmapwave":  ("Comb Map Wave", "Comb mapping", "Wave", {}),
    "combstep":     ("Comb Map Step", "Comb mapping", "Step", {"fmt": "%.2f"}),
    "combrand":     ("Comb Map Random", "Comb mapping", "Random", {"fmt": "%.1f"}),
    "combinv":      ("Comb Map Invert", "Comb mapping", "Invert", {}),
    "combmaplen":   ("Comb Map Length", "Comb mapping", "Length", {"fmt": "%.1f"}),
    "combmapq":     ("Comb Map Q", "Comb mapping", "Q", {"fmt": "%.1f"}),
    "combrandtick": ("Comb Map Random Tick", "Comb mapping", "Random Tick", {}),
    "combscale":    ("Comb Scale", "Comb sequence", "Scale", {}),
    "combscalekey": ("Comb Scale Key", "Comb sequence", "Scale Key", {"fmt": "%.0f"}),
    "combscaletrans":("Comb Scale Trans", "Comb sequence", "Scale Trans", {"fmt": "%.0f st"}),
    "combscale2":   ("Comb Scale 2", "Comb sequence", "Scale 2", {}),
    "combscale2key":("Comb Scale 2 Key", "Comb sequence", "Scale 2 Key", {"fmt": "%.0f"}),
    "combscale2trans":("Comb Scale 2 Trans", "Comb sequence", "Scale 2 Trans", {"fmt": "%.0f st"}),
    "combslots":    ("Comb Seq Slots", "Comb sequence", "Slots", {"fmt": "%.0f"}),
    "comboct":      ("Comb Seq Octave", "Comb sequence", "Octave", {"fmt": "%.0f"}),
    "comboctrand":  ("Comb Seq Octave Random", "Comb sequence", "Oct Random", {"fmt": "%.0f"}),
    "comboctstep":  ("Comb Seq Octave Step", "Comb sequence", "Oct Step", {}),
    "comboctpoly":  ("Comb Seq Octave Poly", "Comb sequence", "Oct Poly", {}),
    "comboctdraw":  ("Comb Seq Octave Draw", "Comb sequence", "Oct Draw", {"fmt": "%.0f"}),
    "combkeyrand":  ("Comb Seq Key Random", "Comb sequence", "Key Random", {"fmt": "%.0f"}),
    "combkeydraw":  ("Comb Seq Key Draw", "Comb sequence", "Key Draw", {"fmt": "%.0f"}),
    "combgliss":    ("Comb Gliss", "Comb sequence", "Gliss", {"log": True, "fmt": "%.4f s"}),
    "combtick":     ("Comb Seq Tick", "Comb sequence", "Tick", {"log": True, "fmt": "%.3f beats"}),
    # Filters
    "pretype":      ("Pre Type", "Pre filter", "Type", {}),
    "precut":       ("Pre Cut", "Pre filter", "Cut", {"fmt": "%.1f st"}),
    "preres":       ("Pre Resonance", "Pre filter", "Resonance", {}),
    "premod1":      ("Pre Mod LFO 1", "Pre filter", "LFO 1", {"fmt": "%.1f st"}),
    "premod2":      ("Pre Mod LFO 2", "Pre filter", "LFO 2", {"fmt": "%.1f st"}),
    "posttype":     ("Post Type", "Post filter", "Type", {}),
    "postrnd":      ("Post Type Random", "Post filter", "Type Random", {}),
    "cut":          ("Cut", "Post filter", "Cut", {}),
    "postres":      ("Post Resonance", "Post filter", "Resonance", {}),
    "postmod1":     ("Post Mod LFO 1", "Post filter", "LFO 1", {"fmt": "%.1f st"}),
    "postmod2":     ("Post Mod LFO 2", "Post filter", "LFO 2", {"fmt": "%.1f st"}),
    "postenv":      ("Post Env", "Post filter", "Env", {"fmt": "%.1f st"}),
    "postenva":     ("Post Env Attack", "Post filter", "Env Attack", {"log": True, "fmt": "%.3f s"}),
    "postenvd":     ("Post Env Decay", "Post filter", "Env Decay", {"log": True, "fmt": "%.3f s"}),
    "postenvs":     ("Post Env Sustain", "Post filter", "Env Sustain", {}),
    "postenvr":     ("Post Env Release", "Post filter", "Env Release", {"log": True, "fmt": "%.3f s"}),
    # Tremolo
    "pretrem":      ("Pre Tremolo", "Tremolo", "Pre", {}),
    "pretremrate":  ("Pre Tremolo Rate", "Tremolo", "Pre Rate", {"fmt": "%.2f Hz"}),
    "pretremlfo1":  ("Pre Tremolo LFO 1", "Tremolo", "Pre LFO 1", {}),
    "posttrem":     ("Post Tremolo", "Tremolo", "Post", {}),
    "posttremrate": ("Post Tremolo Rate", "Tremolo", "Post Rate", {"fmt": "%.2f Hz"}),
    "posttremlfo1": ("Post Tremolo LFO 1", "Tremolo", "Post LFO 1", {}),
    # PolycombBox's engine (the node's Engine chip): each at the ensemble's behaviour by default
    "tremlaw":      ("Trem Law", "Tremolo", "Post Law", {}),
    "tremrand":     ("Trem Random", "Tremolo", "Rate Random", {}),
    "tremround":    ("Trem Roundness", "Tremolo", "Roundness", {}),
    "shaper":       ("Shaper", "Post filter", "End stage", {"description":
                     "The end of each voice's chain, after the post filter (an effect, not the oscillator's Shape (curve)): "
                     "the ensemble's Saturator (+-2 out at +-4 in), PolycombBox's sine shaper (the Fold: sin(x Drive), "
                     "Drive and Mix), or nothing"}),
    "drive":        ("Drive", "Post filter", "Drive", {"fmt": "%.2f", "description": "Fold (the sine shaper): sin(x x Drive)"}),
    "shapermix":    ("Shaper Mix", "Post filter", "Mix", {"description": "Fold (the sine shaper): dry / folded, equal power (as PolycombBox)"}),
    "fmindex":      ("FM Index", "Oscillator", "Index", {"fmt": "%.3f", "description":
                     "FM, PolycombBox's model (the default for new sounds): depth = 8 x Index x each voice's own frequency, "
                     "so the timbre stays alike up and down the voices. Added to Classic Hz."}),
    # Source 2 (2026-12-26): drawn by the window as its own row under the oscillator ("+ Source 2")
    "osc2on":       ("Source 2", "Oscillator", "Source 2", {}),
    # PolycombBox's amp, gates, resonator and sub (2026-12-26; each at the ensemble's behaviour by default)
    "amplaw":       ("Amp Law", "Amp", "Law", {"description":
                     "The amp envelope: the ensemble's (a straight attack, Decay / Release as time constants) or PolycombBox's "
                     "(Env.adsr: Attack / Decay / Release in seconds, with the three curves)"}),
    "ampca":        ("Amp Attack Curve", "Amp", "Attack Curve", {"fmt": "%.1f"}),
    "ampcd":        ("Amp Decay Curve", "Amp", "Decay Curve", {"fmt": "%.1f"}),
    "ampcr":        ("Amp Release Curve", "Amp", "Release Curve", {"fmt": "%.1f"}),
    "gatelevel":    ("Gate Level", "Amp", "Gate Level", {"description":
                     "PolycombBox: the gate's level sets the note's level (a gate rising to 0.2 plays at 0.2); off: Velocity alone"}),
    "voicegates":   ("Voice Gates", "Amp", "Voice Gates", {"description":
                     "PolycombBox: every voice its own gate and amp envelope (Incoming pitches: each voice plays its lane of "
                     "the Pitch / Gate vectors, as PolycombBox's voices do); off: one envelope for all voices"}),
    "combowndet":   ("Comb Own Detune", "Resonator", "Own Detune", {"fmt": "%.3f st", "description":
                     "PolycombBox's Comb Detune: each resonator voice a second random detune of its own, drawn once"}),
    "combdamp":     ("Comb Damp", "Resonator", "Damp", {"fmt": "%.3f", "description":
                     "PolycombBox's Comb Damp (Loop 1.7): a one-pole low-pass in the loop (0: none)"}),
    "sublaw":       ("Sub Law", "Legacy", "Sub Law", {"description":
                     "SubOSC: PolyComb 1.7's (a sine following each output's level) or PolycombBox's Sub (a sine at the "
                     "played note + Sub Transpose with its own envelope, Sub Level x Level)"}),
    "subtrans":     ("Sub Transpose", "Legacy", "Sub Transpose", {"fmt": "%.2f st"}),
    "subatk":       ("Sub Attack", "Legacy", "Sub Attack", {"log": True, "fmt": "%.3f s"}),
    "subdec":       ("Sub Decay", "Legacy", "Sub Decay", {"log": True, "fmt": "%.3f s"}),
    "subsus":       ("Sub Sustain", "Legacy", "Sub Sustain", {}),
    "subrel":       ("Sub Env Release", "Legacy", "Sub Env Release", {"log": True, "fmt": "%.3f s"}),
    "subca":        ("Sub Attack Curve", "Legacy", "Sub Attack Curve", {"fmt": "%.1f"}),
    "subcd":        ("Sub Decay Curve", "Legacy", "Sub Decay Curve", {"fmt": "%.1f"}),
    "subcr":        ("Sub Release Curve", "Legacy", "Sub Release Curve", {"fmt": "%.1f"}),
    "subvelsens":   ("Sub Vel Sens", "Legacy", "Sub Vel Sens", {}),
    "osc2wave":     ("Source 2 Wave", "Oscillator", "Wave 2", {}),
    "osc2mix":      ("Source Mix", "Oscillator", "Mix 1/2", {"fmt": "%.2f"}),
    "osc2pitch":    ("Source 2 Pitch", "Oscillator", "Pitch 2", {"fmt": "%+.2f st"}),
    # The ensemble's own modulators (not the Box's shared ones, which are "LFO1 ..."): POLY LFO 1 / 2 per voice,
    # MONO LFO 1 / 2 for all voices with one destination each
    "lfo1wave":     ("LFO 1 Wave", "LFO 1", "Wave", {}),
    "lfo1beats":    ("LFO 1 Beats", "LFO 1", "Beats", {"log": True, "fmt": "%.4f"}),
    "lfo1rnd":      ("LFO 1 Random Rate", "LFO 1", "Rnd Rate", {"fmt": "%.3f Hz"}),
    "lfo1phase":    ("LFO 1 Phase", "LFO 1", "Phase", {"fmt": "%.2f"}),
    "lfo1sync":     ("LFO 1 Note Sync", "LFO 1", "Note Sync", {}),
    "lfo1spread":   ("LFO 1 Spread", "LFO 1", "Spread", {"fmt": "%.3f"}),
    "lfo1phrand":   ("LFO 1 Phase Random", "LFO 1", "Phase Rnd", {"fmt": "%.1f"}),
    "lfo1symm":     ("LFO 1 Symmetry", "LFO 1", "Symmetry", {"fmt": "%.0f"}),
    "lfo1inv":      ("LFO 1 Invert", "LFO 1", "Invert", {}),
    "lfo1width":    ("LFO 1 Pulse Width", "LFO 1", "Pulse Width", {"fmt": "%.2f"}),
    "lfo1exp":      ("LFO 1 Exp", "LFO 1", "Exp", {"fmt": "%.3f"}),
    "lfo1steps":    ("LFO 1 Steps", "LFO 1", "Steps", {"fmt": "%.0f"}),
    "lfo1scale":    ("LFO 1 Scale", "LFO 1", "Scale", {"fmt": "%.2f"}),
    "lfo1offset":   ("LFO 1 Offset", "LFO 1", "Offset", {"fmt": "%.2f"}),
    "lfo1smooth":   ("LFO 1 Smooth", "LFO 1", "Smooth", {"log": True, "fmt": "%.3f s"}),
    "lfo1gated":    ("LFO 1 Gated", "LFO 1", "Gated", {}),
    "lfo1gthresh":  ("LFO 1 Gated Threshold", "LFO 1", "Gated Thresh", {"fmt": "%.2f"}),
    "lfo1gdec":     ("LFO 1 Gated Decay", "LFO 1", "Gated Decay", {"log": True, "fmt": "%.3f s"}),
    "lfo1grel":     ("LFO 1 Gated Release", "LFO 1", "Gated Release", {"log": True, "fmt": "%.3f s"}),
    "lfo2wave":     ("LFO 2 Wave", "LFO 2", "Wave", {}),
    "lfo2beats":    ("LFO 2 Beats", "LFO 2", "Beats", {"log": True, "fmt": "%.4f"}),
    "lfo2rnd":      ("LFO 2 Random Rate", "LFO 2", "Rnd Rate", {"fmt": "%.3f Hz"}),
    "lfo2phase":    ("LFO 2 Phase", "LFO 2", "Phase", {"fmt": "%.2f"}),
    "lfo2sync":     ("LFO 2 Note Sync", "LFO 2", "Note Sync", {}),
    "lfo2spread":   ("LFO 2 Spread", "LFO 2", "Spread", {"fmt": "%.3f"}),
    "lfo2phrand":   ("LFO 2 Phase Random", "LFO 2", "Phase Rnd", {"fmt": "%.1f"}),
    "lfo2symm":     ("LFO 2 Symmetry", "LFO 2", "Symmetry", {"fmt": "%.0f"}),
    "lfo2wrap":     ("LFO 2 Wrap", "LFO 2", "Wrap", {"fmt": "%.0f"}),
    "lfo2inv":      ("LFO 2 Invert", "LFO 2", "Invert", {}),
    "lfo2width":    ("LFO 2 Pulse Width", "LFO 2", "Pulse Width", {"fmt": "%.2f"}),
    "lfo2exp":      ("LFO 2 Exp", "LFO 2", "Exp", {"fmt": "%.3f"}),
    "lfo2steps":    ("LFO 2 Steps", "LFO 2", "Steps", {"fmt": "%.0f"}),
    "lfo2scale":    ("LFO 2 Scale", "LFO 2", "Scale", {"fmt": "%.2f"}),
    "lfo2offset":   ("LFO 2 Offset", "LFO 2", "Offset", {"fmt": "%.2f"}),
    "lfo2smooth":   ("LFO 2 Smooth", "LFO 2", "Smooth", {"log": True, "fmt": "%.3f s"}),
    "mono1wave":    ("Mono LFO 1 Wave", "Mono LFO 1", "Wave", {}),
    "mono1beats":   ("Mono LFO 1 Beats", "Mono LFO 1", "Beats", {"log": True, "fmt": "%.4f"}),
    "mono1width":   ("Mono LFO 1 Width", "Mono LFO 1", "Width", {"fmt": "%.2f"}),
    "mono1steps":   ("Mono LFO 1 Steps", "Mono LFO 1", "Steps", {"fmt": "%.0f"}),
    "mono1ease":    ("Mono LFO 1 Easing", "Mono LFO 1", "Easing", {"fmt": "%.2f"}),
    "mono1gate":    ("Mono LFO 1 Note Restart", "Mono LFO 1", "Note Restart", {}),
    "mono1amt":     ("Mono LFO 1 Amount", "Mono LFO 1", "Amount", {"fmt": "%.2f"}),
    "mono1dest":    ("Mono LFO 1 Destination", "Mono LFO 1", "Destination", {}),
    "mono2wave":    ("Mono LFO 2 Wave", "Mono LFO 2", "Wave", {}),
    "mono2beats":   ("Mono LFO 2 Beats", "Mono LFO 2", "Beats", {"log": True, "fmt": "%.4f"}),
    "mono2width":   ("Mono LFO 2 Width", "Mono LFO 2", "Width", {"fmt": "%.2f"}),
    "mono2steps":   ("Mono LFO 2 Steps", "Mono LFO 2", "Steps", {"fmt": "%.0f"}),
    "mono2ease":    ("Mono LFO 2 Easing", "Mono LFO 2", "Easing", {"fmt": "%.2f"}),
    "mono2gate":    ("Mono LFO 2 Note Restart", "Mono LFO 2", "Note Restart", {}),
    "mono2amt":     ("Mono LFO 2 Amount", "Mono LFO 2", "Amount", {"fmt": "%.2f"}),
    "mono2dest":    ("Mono LFO 2 Destination", "Mono LFO 2", "Destination", {}),
    # Legacy: what the older ensembles (PolyComb 1.7, 6, 7) had and today's has not; all off by default.
    # Comb Type "Loop 1.7" (Resonator) and Osc Wave "2 Saws" (Oscillator) are entries of those dropdowns.
    "combpostsat":  ("Comb Post Saturator", "Legacy", "Comb Post Sat", {}),
    "combextra":    ("Comb Extra Samples", "Legacy", "Comb Extra Samples", {"fmt": "%.0f"}),
    "combdc":       ("Comb Loop DC Block", "Legacy", "Comb DC Block", {"fmt": "%.1f Hz"}),
    "presatlfo1":   ("Pre Saturator LFO 1", "Legacy", "Pre Sat LFO 1", {}),
    "ringamt":      ("Ring Mod", "Legacy", "Ring Mod", {}),
    "ringratio":    ("Ring Mod Ratio", "Legacy", "Ring Ratio", {"fmt": "%.2f"}),
    "ringshape":    ("Ring Mod Shape", "Legacy", "Ring Shape", {"fmt": "%.2f"}),
    "ringdet":      ("Ring Mod Detune", "Legacy", "Ring Detune", {"fmt": "%.2f st"}),
    "oscsinevib":   ("Osc Sine Vibrato", "Legacy", "Osc Sine Vibrato", {"fmt": "%.2f st"}),
    "oscsinevibrate": ("Osc Sine Vibrato Rate", "Legacy", "Osc Sine Vib Rate", {"fmt": "%.4f Hz"}),
    "sublevel":     ("Sub Level", "Legacy", "Sub Level", {}),
    "suboct":       ("Sub Octave", "Legacy", "Sub Octave", {"fmt": "%.0f"}),
    "subsemi":      ("Sub Semitones", "Legacy", "Sub Semitones", {"fmt": "%.0f st"}),
    "panlaw":       ("Pan Law", "Legacy", "Pan Law", {}),
    "lfo1index":    ("LFO 1 Voice Count", "Legacy", "LFO 1 Voice Count", {}),
    "lfo1rndlp":    ("LFO 1 Random Low Pass", "Legacy", "LFO 1 Rnd Low Pass", {"fmt": "%.1f"}),
    "lfo2rndlp":    ("LFO 2 Random Low Pass", "Legacy", "LFO 2 Rnd Low Pass", {"fmt": "%.1f"}),
    "lfo1am":       ("LFO 1 AM", "Legacy", "LFO 1 AM", {"fmt": "%.2f"}),
    "lfo1amwave":   ("LFO 1 AM Wave", "Legacy", "LFO 1 AM Wave", {}),
    "lfo1amlen":    ("LFO 1 AM Length", "Legacy", "LFO 1 AM Length", {"fmt": "%.1f"}),
    "lfo1amphase":  ("LFO 1 AM Phase", "Legacy", "LFO 1 AM Phase", {"fmt": "%.3f"}),
    "lfo1ampow":    ("LFO 1 AM Power", "Legacy", "LFO 1 AM Power", {"fmt": "%.1f"}),
    "lfo1aminv":    ("LFO 1 AM Invert", "Legacy", "LFO 1 AM Invert", {}),
    "lfo2am":       ("LFO 2 AM", "Legacy", "LFO 2 AM", {"fmt": "%.2f"}),
    "lfo2amwave":   ("LFO 2 AM Wave", "Legacy", "LFO 2 AM Wave", {}),
    "lfo2amlen":    ("LFO 2 AM Length", "Legacy", "LFO 2 AM Length", {"fmt": "%.1f"}),
    "lfo2amphase":  ("LFO 2 AM Phase", "Legacy", "LFO 2 AM Phase", {"fmt": "%.3f"}),
    "lfo2ampow":    ("LFO 2 AM Power", "Legacy", "LFO 2 AM Power", {"fmt": "%.1f"}),
    "lfo2aminv":    ("LFO 2 AM Invert", "Legacy", "LFO 2 AM Invert", {}),
    "deltalfo1":    ("Delta LFO 1", "Legacy", "Delta LFO 1", {"fmt": "%.2f"}),
    "deltalfo2":    ("Delta LFO 2", "Legacy", "Delta LFO 2", {"fmt": "%.2f"}),
    "deltatime":    ("Delta Time", "Legacy", "Delta Time", {"fmt": "%.2f s"}),
    "deltagain":    ("Delta Gain", "Legacy", "Delta Gain", {"fmt": "%.2f"}),
    "postdelta":    ("Post Cutoff Delta", "Legacy", "Delta Post Cutoff", {"fmt": "%.2f st"}),
    "oscdelta":     ("Osc Pitch Delta", "Legacy", "Delta Osc Pitch", {"fmt": "%.2f st"}),
    "combdelta":    ("Comb Pitch Delta", "Legacy", "Delta Comb Pitch", {"fmt": "%.2f st"}),
    # PolyComb 6 / 7 / 8 (spec era_bc.md)
    "deltapow":     ("Delta Power", "Legacy", "Delta Power", {"fmt": "%.2f"}),
    "deltalp":      ("Delta Low Pass", "Legacy", "Delta Low Pass", {"fmt": "%.2f Hz"}),
    "comblfo1to":   ("Comb LFO 1 To", "Legacy", "Comb LFO 1 To", {}),
    "subrelease":   ("Sub Release", "Legacy", "Sub Release", {"log": True, "fmt": "%.3f s"}),
    "outgain":      ("Output Gain", "Legacy", "Output Gain", {"fmt": "%.1f dB"}),
    "maplaw":       ("Legacy Index Law", "Legacy", "Index Law", {}),
    "oscmaprept":   ("Osc Map Repeat", "Legacy", "Osc Index Repeat", {"fmt": "%.0f"}),
    "oscslots":     ("Osc Slots", "Legacy", "Osc Slots", {"fmt": "%.0f"}),
    "oscscale2trans": ("Osc Scale 2 Trans", "Legacy", "Osc Scale 2 Trans", {"fmt": "%.0f st"}),
    "seqscale3":    ("Seq Scale 3", "Legacy", "Seq Scale 3", {}),
    "seqscale3key": ("Seq Scale 3 Key", "Legacy", "Seq Scale 3 Key", {"fmt": "%.0f"}),
    "seqscale3trans": ("Seq Scale 3 Trans", "Legacy", "Seq Scale 3 Trans", {"fmt": "%.0f st"}),
    "seqscale4":    ("Seq Scale 4", "Legacy", "Seq Scale 4", {}),
    "seqscale4key": ("Seq Scale 4 Key", "Legacy", "Seq Scale 4 Key", {"fmt": "%.0f"}),
    "seqscale4trans": ("Seq Scale 4 Trans", "Legacy", "Seq Scale 4 Trans", {"fmt": "%.0f st"}),
    "oscseqsub":    ("Osc Seq Sub", "Legacy", "Osc Seq Sub", {"fmt": "%.0f"}),
    "combseqsub":   ("Comb Seq Sub", "Legacy", "Comb Seq Sub", {"fmt": "%.0f"}),
    "seqnotedraw":  ("Seq Note Draw", "Legacy", "Seq Note Draw", {}),
}

# For names not in EXACT: (regex on the sc name, group, the words the display
# name starts with). The first match wins; the rest of the name is split into
# the WORDS below. "{1}" in group / words is the regex's first group.
PREFIX = [
    (r"^(?:pre|post)trem", None, None),              # see TREMOLO below
    (r"^comb",       "Resonator",    "Comb"),
    (r"^color",      "Resonator",    "Comb Color"),
    (r"^osc",        "Oscillator",   "Osc"),
    (r"^noise",      "Oscillator",   "Noise"),
    (r"^lfo(\d)",    "LFO {1}",      "LFO {1}"),
    (r"^mono(\d)",   "Mono LFO {1}", "Mono LFO {1}"),
    (r"^mono",       "Mono LFO 1",   "Mono LFO"),
    (r"^seq(\d?)",   "Sequencer",    "Seq {1}"),
    (r"^pre",        "Pre filter",   "Pre"),
    (r"^post",       "Post filter",  "Post"),
    (r"^(?:viba|vibf|fine|bend|detune|transpose|glide|porta)", "Global pitch", ""),
    (r"^(?:level|attack|decay|sustain|release|amp|vel)",       "Amp",          ""),
]

# The rest of a run-together name, split greedily into these (longest first)
WORDS = {
    "vibrate": "Vibrato Rate", "tremrate": "Tremolo Rate", "mixmod": "Mix Mod",
    "transpose": "Transpose", "resonance": "Resonance", "feedback": "Feedback",
    "attack": "Attack", "decay": "Decay", "sustain": "Sustain", "release": "Release",
    "detune": "Detune", "spread": "Spread", "smooth": "Smooth", "random": "Random",
    "length": "Length", "source": "Source", "shape": "Shape", "phase": "Phase",
    "level": "Level", "pitch": "Pitch", "glide": "Glide", "porta": "Glide",
    "shelf": "Shelf", "steps": "Steps", "beats": "Beats", "color": "Color", "noise": "Noise",
    "width": "Width", "depth": "Depth", "amount": "Amount", "speed": "Speed",
    "wave": "Wave", "type": "Type", "mode": "Mode", "rate": "Rate", "gain": "Gain", "base": "Base",
    "step": "Step", "rand": "Random", "trem": "Tremolo", "mono": "Mono", "sync": "Sync",
    "fine": "Fine", "bend": "Bend", "time": "Time", "slew": "Slew", "sub": "Sub", "pan": "Pan",
    "mix": "Mix", "mod": "Mod", "key": "Key", "law": "Law", "map": "Map", "cut": "Cut", "res": "Resonance",
    "rnd": "Random", "det": "Detune", "vib": "Vibrato", "exp": "Exp", "oct": "Octave", "pw": "PW",
    "damp": "Damp", "dest": "Dest", "len": "Length", "env": "Env", "lfo": "LFO",
    "fb": "Feedback", "fm": "FM", "am": "AM", "hp": "HP", "lp": "LP", "bp": "BP", "on": "On", "to": "To",
}

# Names the node, its snapshots and the shared modulation already use
RESERVED = {"Show", "Channels", "Gate", "Pitch", "Master", "Reset", "Out", "On",
            "Snapshot", "Morph", "Morph A", "Morph B", "Morph Time", "Morph Beats", "Morph Glide",
            "Morph Curve", "Morph Switch", "Tempo Sync"}
RESERVED_PATTERN = re.compile(r"^(LFO|Env|Ext)\d| to ")   # scModulation's "LFO1 Sync", its cells "LFO 1 to Cut"


def segment(run):
    """A run of letters as known words: whole if it splits exactly, else its
    known start / end (3 letters or more) and the rest as it is."""
    keys = sorted(WORDS, key=len, reverse=True)
    memo = {}

    def exact(s):
        if s == "":
            return []
        if s not in memo:
            memo[s] = None
            for k in keys:
                if s.startswith(k):
                    tail = exact(s[len(k):])
                    if tail is not None:
                        memo[s] = [WORDS[k]] + tail
                        break
        return memo[s]

    whole = exact(run)
    if whole is not None:
        return whole
    for k in keys:
        if len(k) >= 3 and run.startswith(k) and len(run) > len(k):
            return [WORDS[k]] + segment(run[len(k):])
    for k in keys:
        if len(k) >= 3 and run.endswith(k) and len(run) > len(k):
            return segment(run[:-len(k)]) + [WORDS[k]]
    return [run.title()]


def split_words(rest):
    """'vibrate2' -> 'Vibrato Rate 2' (unknown runs kept, title-cased)."""
    out = []
    for part in re.findall(r"[A-Za-z]+|\d+", rest):
        out.extend([part] if part.isdigit() else segment(part.lower()))
    return " ".join(out)


def name_of(sc):
    """(display name, group, label, extras) of a SynthDef control."""
    if sc in EXACT:
        return EXACT[sc]
    m = re.match(r"^(pre|post)trem(.*)$", sc)
    if m:
        rest = split_words(m.group(2))
        side = m.group(1).title()
        return ((side + " Tremolo " + rest).strip(), "Tremolo", (side + " " + rest).strip(), {})
    for pattern, group, words in PREFIX:
        if group is None:
            continue
        m = re.match(pattern, sc)
        if not m:
            continue
        first = m.group(1) if m.groups() and m.group(1) else ""
        group = group.replace("{1}", first).strip()
        words = " ".join(words.replace("{1}", first).split())
        rest = split_words(sc[m.end():]) if words else split_words(sc)
        label = rest or words or sc.title()
        return ((words + " " + rest).strip() or sc.title(), group, label, {})
    return (split_words(sc) or sc.title(), "More", split_words(sc) or sc.title(), {})


def key_of_name(name):
    return name.replace(" ", "_")


def auto_fmt(lo, hi):
    span = abs(hi - lo)
    return "%.1f" if span >= 100 else "%.2f" if span >= 8 else "%.3f"


NUMBER = r"([-+]?(?:\d+\.?\d*|\.\d+)(?:[eE][-+]?\d+)?)"
SLIDER = re.compile(r"\bf\.\(\s*\\(\w+)\s*,\s*" + NUMBER + r"\s*,\s*" + NUMBER + r"\s*,\s*" + NUMBER + r"\s*\)")
DROPDOWN = re.compile(r"OceanodeParameterDropdown\.kr\(\s*\\(\w+)\s*,\s*" + NUMBER + r"\s*,\s*1\s*,\s*\"([^\"]*)\"\s*\)")
# anything that declares a control: checked against what was parsed
DECLARED = re.compile(r"(?:\bf\.\(\s*\\(\w+)|OceanodeParameter\w*\.(?:kr|ar)\(\s*\\(\w+)|\\(\w+)\.(?:kr|ar|tr)\b"
                      r"|NamedControl\.(?:kr|ar)\(\s*\\(\w+))")
# the node's own: note and routing, and the modulation inputs (mIn.(\mcut) ..., read from the .scd)
OWN = {"pitch", "gate", "out", "modon", "pgeo", "pset", "pseq", "ptab", "ext", "probebuf"}
# The pitch map's older controls (Tonal Mode, Mapping, Sequence, the legacy sequencer ...): no longer SynthDef controls
# since 2026-12-25 (the node packs its pitch map into \pgeo \pset \pseq \ptab: scPolycombBetaPitch.h). Their rows as
# they were generated, frozen, go into the header as `legacyPitch`: what an older sound's keys mean and their defaults,
# for the node's migration (scPolycombBetaPitch.h migrate()). Not controls of the node any more.
NODE_ROWS = os.path.join(HERE, "pitchdesign", "legacy_pitch_controls.json")
# SynthDef controls the node writes itself (not controls of its own): Global Pitch "Pitch" is folded into Transpose
# (its older value migrates there; the node sends 0). Their rows join `legacyPitch`.
NODE_WRITTEN = {"gpitch"}
# The ensemble's own LFOs (POLY LFO 1 / 2, MONO LFO 1 / 2) and their amounts: no longer SynthDef controls since
# 2026-12-25 (the node's shared modulation plays them: scModulation LFOs and matrix routes). Their rows as they were
# generated, frozen, go into the header as `legacyLfo`: what an older sound's keys mean and their defaults, for the
# node's migration (scPolycombBetaBox.h migrateLfos, tools/polycombbeta/lfobanks.py). Not controls of the node any more.
LFO_ROWS = os.path.join(HERE, "legacy_lfo_controls.json")
MOD_INPUT = re.compile(r"\bmIn\.\(\s*\\(\w+)\s*\)")


def number(text):
    v = float(text)
    return int(v) if v == int(v) and "e" not in text.lower() and "." not in text else v


def parse(text):
    found = []
    for line_no, line in enumerate(text.split("\n"), 1):
        code, _, comment = line.partition("//")
        here = []
        for m in SLIDER.finditer(code):
            here.append((m.start(), {"sc": m.group(1), "def": number(m.group(2)), "min": number(m.group(3)),
                                     "max": number(m.group(4)), "mode": "slider"}))
        for m in DROPDOWN.finditer(code):
            options = m.group(3).split(":")
            here.append((m.start(), {"sc": m.group(1), "def": int(float(m.group(2))), "min": 0,
                                     "max": len(options) - 1, "mode": "switch", "options": options}))
        here.sort(key=lambda x: x[0])
        for _, c in here:
            if len(here) == 1 and comment.strip():
                c["description"] = " ".join(comment.split())
            c["line"] = line_no
            found.append(c)
    controls, seen = [], set()
    for c in found:
        if c["sc"] in SKIP or c["sc"] in seen:
            continue
        seen.add(c["sc"])
        controls.append(c)
    # what looks like a control but was not read (a new form in the .scd)
    # (comments stripped, lines joined: a call split over two lines is still seen)
    code = " ".join(line.partition("//")[0] for line in text.split("\n"))
    declared = {next(g for g in m.groups() if g) for m in DECLARED.finditer(code)}
    own = OWN | {m.group(1) for m in MOD_INPUT.finditer(code)}
    missed = sorted(n for n in declared if n not in seen and n not in own)
    return controls, missed


def build(text):
    controls, missed = parse(text)
    names, problems = set(), []
    for c in controls:
        name, group, label, extras = name_of(c["sc"])
        name = " ".join(re.sub(r"[^A-Za-z0-9 ]", " ", name).split())
        # a name the node already has, or twice: made unique with the control's own
        if not name or name in names or name in RESERVED or RESERVED_PATTERN.search(name):
            fixed = (name + " " + c["sc"].title()).strip()
            fixed = " ".join(re.sub(r"[^A-Za-z0-9 ]", " ", fixed).split())
            problems.append("%s: name '%s' is taken or reserved -> '%s'" % (c["sc"], name, fixed))
            name = fixed
        if name in names or name in RESERVED or RESERVED_PATTERN.search(name):
            raise SystemExit("gen_controls: no usable name for \\%s ('%s'): add it to EXACT" % (c["sc"], name))
        names.add(name)
        label = label or name
        if any(o.get("group") == group and o.get("label") == label for o in controls if o is not c):
            label = name   # twice in one section: the whole name
        c["name"], c["key"], c["group"], c["label"] = name, key_of_name(name), group, label
        if c["mode"] == "slider":
            if extras.get("log") and c["min"] > 0:
                c["log"] = True
            c["fmt"] = extras.get("fmt", auto_fmt(c["min"], c["max"]))
        if extras.get("description"):          # (a tooltip of its own instead of the .scd's comment)
            c["description"] = extras["description"]
            if not (c["min"] <= c["def"] <= c["max"]):
                problems.append("%s: default %s outside %s .. %s" % (c["sc"], c["def"], c["min"], c["max"]))
        del c["line"]
    legacy = [c for c in controls if c["sc"] in NODE_WRITTEN]
    controls = [c for c in controls if c["sc"] not in NODE_WRITTEN]
    if os.path.exists(NODE_ROWS):
        with open(NODE_ROWS) as f:
            for row in json.load(f):
                if row["sc"] in {c["sc"] for c in controls}:
                    raise SystemExit("gen_controls: %s is a SynthDef control again: take it out of %s" % (row["sc"], NODE_ROWS))
                legacy.append(row)
    build.legacy = legacy
    build.legacyLfo = []
    if os.path.exists(LFO_ROWS):
        with open(LFO_ROWS) as f:
            for row in json.load(f):
                if row["sc"] in {c["sc"] for c in controls}:
                    raise SystemExit("gen_controls: %s is a SynthDef control again: take it out of %s" % (row["sc"], LFO_ROWS))
                build.legacyLfo.append(row)
    order = {g: i for i, g in enumerate(GROUP_ORDER)}
    groups = []
    for c in controls:
        if c["group"] not in groups:
            groups.append(c["group"])
    groups.sort(key=lambda g: (order.get(g, len(order)), ))   # stable: unknown groups keep the .scd's order
    return controls, groups, missed, problems


def scales(text):
    """The scale / chord tables of the PITCH block ([name, [semitones]] rows of `tabs`), for the window's note display."""
    block = text[text.index("tabs = ["):]
    block = block[:block.index("];")]
    block = "\n".join(line.split("//")[0] for line in block.split("\n"))
    rows = []
    for m in re.finditer(r'\["([^"]+)",\s*(\[[^\]]*\]|\(0 \.\. 11\))\]', block):
        values = list(range(12)) if m.group(2).startswith("(") else [float(v) for v in m.group(2)[1:-1].split(",")]
        rows.append([float(v) for v in values])
    return rows


def header(controls, groups, tables, legacy=(), legacyLfo=()):
    fields = ["name", "key", "label", "sc", "group", "mode", "def", "min", "max", "options", "log", "fmt", "description", "node"]
    rows = [json.dumps({k: c[k] for k in fields if k in c}, separators=(",", ":"), ensure_ascii=True) for c in controls]
    body = "[\n" + ",\n".join(rows) + "\n]"
    lrows = [json.dumps({k: c[k] for k in fields if k in c}, separators=(",", ":"), ensure_ascii=True) for c in legacy]
    lbody = "[\n" + ",\n".join(lrows) + "\n]"
    frows = [json.dumps({k: c[k] for k in fields if k in c}, separators=(",", ":"), ensure_ascii=True) for c in legacyLfo]
    fbody = "[\n" + ",\n".join(frows) + "\n]"
    names = next((c.get("options") for c in legacy if c["sc"] == "oscscale"), [])
    if len(names) != len(tables):
        raise SystemExit("gen_controls: %d scale names for %d tables" % (len(names), len(tables)))
    if ")PCBETA\"" in body:
        raise SystemExit("gen_controls: a description holds the raw-string delimiter")
    return ("// Generated by tools/polycombbeta/gen_controls.py from synthdefs/Source/Special/polycombbetabox.scd.\n"
            "// Do not edit: change the .scd (or the generator's name table) and run it again.\n"
            "#pragma once\n"
            "namespace polycombBetaBoxData {\n"
            "// the Sound tab's sections, in order\n"
            "inline constexpr const char* groups = R\"PCBETA(" + json.dumps(groups) + ")PCBETA\";\n"
            "// one object per SynthDef control, in the .scd's order\n"
            "inline constexpr const char* controls = R\"PCBETA(" + body + ")PCBETA\";\n"
            "// the pitch library's tables (semitones): the SynthDef's constant tables, in this order\n"
            "inline constexpr const char* scales = R\"PCBETA(" + json.dumps(tables, separators=(",", ":")) + ")PCBETA\";\n"
            "// their names\n"
            "inline constexpr const char* scaleNames = R\"PCBETA(" + json.dumps(names, ensure_ascii=True) + ")PCBETA\";\n"
            "// what the older pitch controls were (an older sound's keys and their defaults): the node migrates them\n"
            "inline constexpr const char* legacyPitch = R\"PCBETA(" + lbody + ")PCBETA\";\n"
            "// what the ensemble's own LFOs and their amounts were (an older sound's keys and their defaults): the node migrates them\n"
            "inline constexpr const char* legacyLfo = R\"PCBETA(" + fbody + ")PCBETA\";\n"
            "}\n")


def main():
    with open(SCD) as f:
        text = f.read()
    controls, groups, missed, problems = build(text)
    out = header(controls, groups, scales(text), build.legacy, build.legacyLfo)
    if "--check" in sys.argv:
        current = open(OUT).read() if os.path.exists(OUT) else ""
        if current != out:
            print("stale: run tools/polycombbeta/gen_controls.py")
            sys.exit(1)
        print("up to date: %d controls" % len(controls))
        return
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, "w") as f:
        f.write(out)
    print("%d controls in %d groups -> %s" % (len(controls), len(groups), os.path.relpath(OUT, ROOT)))
    for g in groups:
        print("  %-14s %s" % (g, ", ".join(c["label"] for c in controls if c["group"] == g)))
    fallback = [c["sc"] for c in controls if c["sc"] not in EXACT]
    if fallback:
        print("named by rule (add to EXACT for a better name):")
        for c in controls:
            if c["sc"] in fallback:
                print("  \\%-14s -> '%s' in '%s'" % (c["sc"], c["name"], c["group"]))
    for p in problems:
        print("warning:", p)
    if missed:
        print("warning: declared in the .scd but not read as controls (not f.() nor a Dropdown):", ", ".join(missed))


if __name__ == "__main__":
    main()
