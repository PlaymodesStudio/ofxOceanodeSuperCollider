//
//  ofxOceanodeSuperColliderNodesSequencers.cpp
//
//  Sequencers: transport-locked boxes and pitch helpers. Part of ofxOceanodeSuperCollider::registerModels, in its own file
//  so the node headers compile in parallel and an edited node header rebuilds
//  only its group. The registry keeps no order, so the grouping is free.
//

#include "../ofxOceanodeSuperColliderConfig.h"
#include "ofxOceanode.h"
#include "../ofxOceanodeSuperColliderController.h"
#include "../nodes/sequencing/scTonal.h"
#include "../nodes/sequencing/scVoiceAllocator.h"
#include "../nodes/boxSynths/metroBox/scMetroBox.h"
#include "../nodes/boxSynths/euclideanBox/scEuclideanBox.h"
#include "../nodes/boxSynths/arpeggiatorBox/scArpeggiatorBox.h"
#include "../nodes/boxSynths/chordBox/scChordBox.h"
#include "../nodes/boxSynths/harmonyBox/scHarmonyBox.h"
#include "../nodes/boxSynths/rhythmBox/scRhythmBox.h"
#include "../nodes/boxSynths/dataBox/scDataBox.h"
#include "../nodes/boxSynths/midiFilePlayer/scMidiFilePlayer.h"
#include "../ui/scPianoRollArpeggiator.h"
#include "../ui/scPianoRollEuclidean.h"
#include "../ui/scDrumGridMetro.h"

namespace ofxOceanodeSuperCollider{

void registerSequencerNodes(ofxOceanode &o){
    auto controller = o.getController<ofxOceanodeSuperColliderController>();

	o.registerModel<scPitch>("SuperCollider/Sequencing");
	o.registerModel<scChord>("SuperCollider/Sequencing");
	o.registerModel<scMetroBox>("SuperCollider/boxSynths", ofxOceanodeNodeRegistrationFlags::NoNodeSnapshots);
	o.registerModel<scEuclideanBox>("SuperCollider/boxSynths", ofxOceanodeNodeRegistrationFlags::NoNodeSnapshots);
	o.registerModel<scArpeggiatorBox>("SuperCollider/boxSynths", ofxOceanodeNodeRegistrationFlags::NoNodeSnapshots);
	o.registerModel<scChordBox>("SuperCollider/boxSynths", ofxOceanodeNodeRegistrationFlags::NoNodeSnapshots);
	o.registerModel<scHarmonyBox>("SuperCollider/boxSynths", ofxOceanodeNodeRegistrationFlags::NoNodeSnapshots);
	o.registerModel<scRhythmBox>("SuperCollider/boxSynths", ofxOceanodeNodeRegistrationFlags::NoNodeSnapshots, controller->getServers());
	o.registerModel<scDataBox>("SuperCollider/boxSynths", controller->getServers());
	o.registerModel<scMidiFilePlayer>("SuperCollider/Sequencing");
	o.registerModel<scVoiceAllocator>("SuperCollider/Sequencing");

	// The timeline piano roll's Arpeggiator tool (the ArpeggiatorBox engine as a note writer)
	scPianoRollArpeggiator::registerTool();
	// ...and its Euclidean generator (one EuclideanBox track as a note writer)
	scPianoRollEuclidean::registerTool();
	// The Drum Grid's MetroBox generator (rows written by MetroBox lanes)
	scDrumGridMetro::registerTool();
}

}
