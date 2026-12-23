#!/usr/bin/env python3
"""Single-type builds (synthdefs/Oceanode/oceanodeTypeBuild.sc) for an app.

For every ordinary build of a family installed in the app's data folder
(MultimodeFilter12.scsyndef), compiles one build per type next to it
(MultimodeFilter12@type0 ... @type7). A node plays one of them while its type
control is a plain value; without them it plays the ordinary build, so this is
only ever a saving. Run it again after a family's source changed (the Sync
removes the old ones) or when a new channel count is in use.

    python3 tools/synthdef_type_builds/build.py <app>/bin/data [--only Noise] [--jobs 6]
"""
import argparse, concurrent.futures, os, pathlib, re, shutil, subprocess, tempfile

ROOT = pathlib.Path(__file__).resolve().parents[2]
# name: (source under synthdefs/, control, number of types)
FAMILIES = {
    "AmpMod": ("Effect/Modulation/ampmod.scd", "type", 5),
    "Analog": ("Source/Analog/analog.scd", "type", 5),
    "Arithmetic": ("Utilities/Math/arithmetics.scd", "operation", 8),
    "AutoWah": ("Effect/Filter/autowah.scd", "filtertype", 4),
    "Blit": ("Source/Analog/blit.scd", "type", 4),
    "BloobsNoise": ("Projects/Bloobs/bloobsNoise.scd", "type", 4),
    "Chaotic": ("Source/Chaotic/chaotic.scd", "type", 6),
    "Conversions": ("Utilities/Conversion/conversions.scd", "conversion", 12),
    "Crossover": ("Routing/crossover.scd", "slope", 4),
    "Distort": ("Effect/Distortion/distort.scd", "type", 6),
    "EchoHold": ("Effect/Time/Delay/echoHold.scd", "filtertype", 4),
    "FM2op": ("Source/FM/FM2op.scd", "mwave", 4),
    "Filter4Pole": ("Effect/Filter/filter4pole.scd", "type", 2),
    "HarmonicExciter": ("Effect/Distortion/harmonicExciter.scd", "type", 2),
    "KickDrum": ("Source/Percussion/kickdrum.scd", "wavetype", 2),
    "LadderFilter": ("Effect/Filter/ladderfilter.scd", "type", 6),
    "Membrane": ("Source/PhysicalModelling/membrane.scd", "behavior", 2),
    "MoogVCF": ("Effect/Filter/moogvcf.scd", "type", 4),
    "MultimodeFilter": ("Effect/Filter/filter_multimode.scd", "type", 8),
    "Noise": ("Source/Noise/noise.scd", "type", 8),
    "Notch": ("Effect/Filter/notch.scd", "type", 2),
    "PingPongEcho": ("Effect/Time/Delay/pingpongecho.scd", "filtertype", 4),
    "PitchDelay": ("Effect/Time/Delay/pitchdelay.scd", "filtertype", 4),
    "Sidechain": ("Effect/Dynamics/sidechain.scd", "mode", 2),
    "Trigonometry": ("Utilities/Math/trigonometry.scd", "operation", 9),
    "VadimFilter": ("Effect/Filter/vadimfilter.scd", "type", 6),
    "ZeroClipping": ("Effect/Distortion/zeroclipping.scd", "mode", 2),
}

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("data", type=pathlib.Path)
    p.add_argument("--only", nargs="*")
    p.add_argument("--jobs", type=int, default=6)
    a = p.parse_args()
    sc = a.data / "Supercollider"
    sclang = sc / "Sclang/osx/sclang"
    work = pathlib.Path(tempfile.mkdtemp(prefix="typebuilds-"))
    (work / "home").mkdir()
    # The app's own class library config, with the addon's prelude
    conf = (sc / "tmp/synthdefCompiler/sclang_conf.yaml").read_text()
    conf = conf.replace(str(sc / "SynthdefSources/Oceanode"), str(ROOT / "synthdefs/Oceanode"))
    (work / "conf.yaml").write_text(conf)
    jobs = []
    for name, (source, control, count) in FAMILIES.items():
        if a.only and name not in a.only: continue
        folders = [f for f in (sc / "Synthdefs").rglob(name) if f.is_dir() and (f / (name + ".txarcmeta")).exists()]
        if not folders: print(name, ": not installed"); continue
        build = re.compile(re.escape(name) + r"(\d+)((?:_\d+)*)\.scsyndef$")
        for f in sorted(folders[0].iterdir()):
            m = build.match(f.name)
            if not m: continue
            variables = [v for v in m.group(2).split("_") if v]
            for k in range(count):
                jobs.append((name, source, folders[0], m.group(1), variables, "@%s%d" % (control, k)))
    def run(job):
        name, source, dest, n, variables, suffix = job
        out = work / ("%s_%s_%s" % (name, n, suffix[1:]))
        r = subprocess.run([str(sclang), "-l", str(work / "conf.yaml"), str(ROOT / "synthdefs/Oceanode/compileExact.scd"),
                            str(out), str(ROOT / "synthdefs" / source), n, *variables, suffix],
                           env=dict(os.environ, HOME=str(work / "home")), stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=600)
        made = list(out.rglob("*.scsyndef"))
        if "COMPILE_EXACT_OK" not in r.stdout or len(made) != 1: return job, False
        shutil.copy(made[0], dest / made[0].name)
        return job, True
    failed = 0
    with concurrent.futures.ThreadPoolExecutor(a.jobs) as pool:
        for job, ok in pool.map(run, jobs):
            if not ok: failed += 1; print("FAILED", job[0], job[3], job[5])
    shutil.rmtree(work, ignore_errors=True)
    print("%d single-type builds installed, %d failed" % (len(jobs) - failed, failed))

if __name__ == "__main__":
    main()
