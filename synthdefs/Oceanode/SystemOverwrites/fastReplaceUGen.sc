// A faster SynthDef:replaceUGen, with the same result.
//
// sclang rewrites a SynthDef once it is built: a * b + c becomes one MulAdd,
// sums of three or four one Sum3 / Sum4, and so on. Each of those calls
// replaceUGen(old, new), and the class library's version then walks every
// UGen of the SynthDef to find the ones that read `old`. A SynthDef with
// many such rewrites takes time that grows with the square of its size:
// MetalResonator for 16 channels (21029 UGens, some 2000 rewrites) spent
// 11.5 of its 13 s there.
//
// This version keeps, per SynthDef, who reads what (OceanodeReplaceIndex) and
// only visits those. The SynthDef that is written is the same, byte for
// byte: tools/synthdef_share/compiler_test.py builds every source with and
// without this folder and compares the files, and with
// OceanodeReplaceIndex.verify = true each call also does the class library's
// walk and posts OCEANODE_REPLACE_MISSED if the index had missed a reader.
//
// Why the index stays exact: a UGen is only ever replaced while it is the
// one being optimized (or the replacement just put in its place), so what
// reads it was built reading it or was put there by replaceUGen itself.
// The few places of the class library that set an input directly
// (BinaryOpUGen:constantFolding) give a UGen inputs that are older than it
// and have already had their turn: nothing replaces those afterwards.
//
// In a folder called SystemOverwrites, where sclang expects a method of the
// class library to be replaced on purpose.
OceanodeReplaceIndex {
	classvar children, readers, <>verify = false;

	// Who reads each UGen of `kids`, built when a SynthDef's first rewrite asks
	*of { |kids|
		if(children !== kids) {
			children = kids;
			readers = IdentityDictionary.new;
			kids.do { |item|
				if(item.notNil) { item.inputs.do { |input| this.add(input, item) } };
			};
		};
		^readers
	}

	*add { |input, item|
		var set;
		if(input.isKindOf(UGen)) {
			set = readers[input];
			if(set.isNil) { set = IdentitySet.new; readers[input] = set };
			set.add(item);
		};
	}
}

+ SynthDef {
	replaceUGen { arg a, b;
		var readers, mine;
		if (b.isKindOf(UGen).not) {
			Error("replaceUGen assumes a UGen").throw;
		};

		b.widthFirstAntecedents = a.widthFirstAntecedents;
		b.descendants = a.descendants;
		b.synthIndex = a.synthIndex;

		readers = OceanodeReplaceIndex.of(children);
		children[a.synthIndex] = b;

		// a is no longer one of the children, b is
		a.inputs.do { |input|
			var set = readers[input];
			if(set.notNil) { set.remove(a) };
		};
		b.inputs.do { |input| OceanodeReplaceIndex.add(input, b) };

		// what read a reads b
		mine = readers.removeAt(a);
		if(mine.notNil) {
			mine.do { |item|
				item.inputs.do { |input, j|
					if (input === a) { item.inputs[j] = b };
				};
				OceanodeReplaceIndex.add(b, item);
			};
		};

		if(OceanodeReplaceIndex.verify) {
			// the class library's walk: it must find nothing left to do
			children.do { arg item, i;
				if (item.notNil) {
					item.inputs.do { arg input, j;
						if (input === a) {
							item.inputs[j] = b;
							("OCEANODE_REPLACE_MISSED in " ++ name ++ ": " ++ item).postln;
						};
					};
				};
			};
		};
	}
}
