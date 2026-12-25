// DoubleBass's voice (synthdefs/Source/PhysicalModelling/doublebass.scd): see OceanodeBass.cpp.
// gate is a level (rising: the finger plucks; up: the bow draws; falling: the finger mutes).
BassVoice : UGen {
    *ar { arg freq = 55, gate = 0, pluck = 1, bow = 0, ppos = 0.42, pwidth = 3.5, bforce = 0.5, bspeed = 0.5,
            bpos = 0.13, rosin = 0.3, t60lo = 8, t60hi = 3.5, buzz = 0.2, body = 0.7, bodysize = 1, damp = 0.25,
            pol = 1.5, thump = 0.3, snap = 0.5, glide = 20, glidet = 0.08, hiloss = 0.18;
        ^this.multiNew('audio', freq, gate, pluck, bow, ppos, pwidth, bforce, bspeed, bpos, rosin,
            t60lo, t60hi, buzz, body, bodysize, damp, pol, thump, snap, glide, glidet, hiloss)
    }
}
