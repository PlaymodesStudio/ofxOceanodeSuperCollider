#!/usr/bin/env python3
"""Load the generated timeline with production persistence and note evaluation."""
from pathlib import Path
import json,sys
ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT.parent/'ofxOceanodeTimeline/tests'))
import piano_random_regression as random_test
import timeline_regression as fixture
path=ROOT/'output/TRANSCENDANCE/Presets/TRANSCENDANCE/1--TRANSCENDANCE/timeline.json'
extra=r'''
    model.fromJson(ofLoadJson(INPUT));
    assert(model.getTracks().size() == 8);
    for(int i=2;i<8;++i) {
        const auto& wave=model.getTracks()[i];
        assert(wave.isWaveTrack && !wave.clips.empty());
        for(const auto& clip: wave.clips) assert(!clip.waveFilePath.empty() && clip.durationBeats>0);
    }
    const auto& pad=model.getTracks()[1];
    const auto& clip=pad.clips.at(0);
    const auto& padLane=clip.lanes.at(0);
    assert(padLane.pianoNotes.size()==42);
    assert(padLane.randomOctaveRange==2 && padLane.randomOctaveDirection==1);
    assert(std::abs(padLane.randomOctave-2.0f/3.0f)<1e-6f);
    for(int repeat=0;repeat<20;repeat++){
        std::vector<ofxOceanodeTimelinePianoNote> notes;
        assert(model.pianoRepeatNotes(pad.id,clip.id,padLane.id,repeat,notes));
        std::map<double,int> onsets;
        for(const auto& note:notes){
            assert(note.durationBeats==8.0);
            ++onsets[note.startBeat];
        }
        assert(onsets.size()==7);
        for(int i=0;i<7;i++) assert(onsets[i*8.0]==6);
    }
    std::cout << "PASS: one pad lane, seven two-bar chords over 20 repeats.\n";
'''.replace('INPUT',json.dumps(str(path)))
cases=random_test.CASES.replace('    std::cout << "Piano random deviation passed:',extra+'    std::cout << "Piano random deviation passed:')
if __name__=='__main__':fixture.main(cases=cases)
