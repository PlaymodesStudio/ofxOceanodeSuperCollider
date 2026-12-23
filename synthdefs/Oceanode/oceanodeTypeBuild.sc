// A synth that computes every one of its types and selects one (a multimode
// filter: eight filters per channel, one heard) pays for all of them. This is
// that Select with the branches given as functions, so that a build can hold
// one branch only:
//
//     filtered = OceanodeTypeBuild.ar(filterType, [
//         { RLPF.ar(input, freq, res) },
//         { RHPF.ar(input, freq, res) }, ...
//     ]);
//
// The ordinary build is the Select.ar it replaces, UGen for UGen. A
// single-type build (compileExact.scd with a last argument "@type3": control
// name and type number; its name ends the same way, MultimodeFilter12@type3)
// builds branch 3 alone. The control stays, unread. The node plays that build
// while its Type is one plain value, and the ordinary one when Type differs
// per channel or has a cable (scSynthdef::typeBuildSuffix). What the selected
// branch gives is the same samples either way; a noise source starts from
// another random seed.
//
// One per SynthDef. Builds: tools/synthdef_type_builds/build.py.
OceanodeTypeBuild {
	classvar <>fixed;   // nil, or the one type this build holds

	// type: the control's signal, or a function giving it. As a function it is
	// made after the branches, where a source had its control after them (the
	// order of a SynthDef's controls is part of its bytes).
	*ar { arg type, branches;
		^if(fixed.isNil) {
			var signals = if(type.isFunction) { branches.collect(_.value) };
			var which = type.value;
			Select.ar(which, signals ?? { branches.collect(_.value) })
		} {
			var signal = if(type.isFunction) { branches[fixed.asInteger.clip(0, branches.size - 1)].value };
			type.value;
			signal ?? { branches[fixed.asInteger.clip(0, branches.size - 1)].value }
		}
	}

	// For a synth that combines its branches some other way than a Select (a
	// crossfade between two filters): the ordinary build is
	// combine.(all the branches), a single-type build is that branch alone.
	//
	//     filtered = OceanodeTypeBuild.pick([{ lpf chain }, { hpf chain }],
	//         { |all| XFade2.ar(all[0], all[1], type * 2 - 1) });
	*pick { arg branches, combine;
		^if(fixed.isNil) {
			combine.value(branches.collect(_.value))
		} {
			branches[fixed.asInteger.clip(0, branches.size - 1)].value
		}
	}
}
