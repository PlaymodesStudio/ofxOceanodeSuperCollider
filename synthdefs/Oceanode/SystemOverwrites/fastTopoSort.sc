// A faster UGen:initTopoSort, with the same result.
//
// A UGen made after a "width-first" one (FFT, IFFT, PackFFT, LocalBuf...) has
// to be sorted after it. The class library notes that by making every UGen
// depend on EVERY width-first UGen made before it: with W of them and N
// UGens that is W x N entries in two sets each, built twice per SynthDef.
// SpectralMorph for 16 channels (164236 UGens, some 100 width-first ones)
// spent nearly all of its 130 s there.
//
// It is enough to depend on the LAST one: that one already depends on the
// one before it, and so on. The sort gives the same order:
//   - a UGen becomes available when the last of its antecedents has been
//     scheduled, and of its width-first antecedents the last made is always
//     the last scheduled (it waits for the others);
//   - it is then pushed while that antecedent walks its descendants, in
//     their order, and those descendants are the same UGens either way.
// So the SynthDef written is the same, byte for byte
// (tools/synthdef_share/compiler_test.py builds every source with and
// without this file and compares the files).
//
// Only when the list is what SynthDef:addUGen made (all the width-first
// UGens so far, in order): one that something rewrote (PV_ChainUGen's copies
// in FFTUnpacking.sc) is taken whole, as before.
//
// In a folder called SystemOverwrites, where sclang expects a method of the
// class library to be replaced on purpose.
+ UGen {
	initTopoSort {
		var last, before;
		inputs.do({ arg input;
			if (input.isKindOf(UGen), {
				antecedents.add(input.source);
				input.source.descendants.add(this);
			});
		});

		if(widthFirstAntecedents.size > 1) {
			last = widthFirstAntecedents.last;
			before = last.widthFirstAntecedents;
			// `last` was made right after the others of this list: it waits for them
			if(before.size == (widthFirstAntecedents.size - 1)
				and: { before.last === widthFirstAntecedents[widthFirstAntecedents.size - 2] }) {
				antecedents.add(last);
				last.descendants.add(this);
				^this
			};
		};

		widthFirstAntecedents.do({ arg ugen;
			antecedents.add(ugen);
			ugen.descendants.add(this);
		})
	}
}
