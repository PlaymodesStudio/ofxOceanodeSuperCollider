"""Slide notes in the timeline piano roll: glide of pitch and note handles, no new voice."""
from pathlib import Path
import sys
root=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(root.parent/'ofxOceanodeTimeline/tests'))
import piano_random_regression as random_test
import timeline_regression as fixture
cases=random_test.CASES.split('    auto heardOver')[0]+r'''
    ofParameter<std::vector<float>> values("Color", {0.f,0.f}, {-512.f}, {512.f});
    ofxOceanodeParameter<std::vector<float>> color;
    color.bindParameter(values);
    owner.targets[color.getEscapedName()]=&color;
    auto id=model.addBinding(t,color);
    lane=model.getLane(t,c,l);
    lane->expressionIds={id};lane->bindingIds.push_back(id);
    ofxOceanodeTimelinePianoNote held{0, 3, 60, .8f, 1}, slide{1, 1, 64, .8f, 1};
    held.expression[id]=.25f;
    slide.expression[id]=.75f; slide.slide=true;
    lane->pianoNotes={held,slide};
    auto saved=model.toJson();
    model.fromJson(saved);
    lane=model.getLane(t,c,l);
    assert(lane && lane->pianoNotes.size()==2 && lane->pianoNotes[1].slide && !lane->pianoNotes[0].slide);
    owner.transport->play();
    struct Expect { double beat, pitch, handle; bool open; };
    for(const Expect e : {Expect{.5,60,-256,true}, {1.0,60,-256,true}, {1.25,61,-128,true}, {1.5,62,0,true},
                          {2.0,64,256,true}, {2.9,64,256,true}, {3.5,64,256,false}}) {
        playAt(e.beat);
        std::cerr<<"beat "<<e.beat<<" pitch "<<pitches.get()<<" gate "<<gates.get()<<" handle "<<values.get()[0]<<"\n";
        near(pitches.get(), e.pitch);
        near(values.get()[0], e.handle);
        assert((gates.get()>0)==e.open);
    }
    // A slide alone opens nothing, and a note after it starts from its own values.
    ofxOceanodeTimelinePianoNote next{3.5, .5, 55, .8f, 1};
    next.expression[id]=.5f;
    lane=model.getLane(t,c,l);
    lane->pianoNotes.push_back(next);
    lane->pianoNotes[0].durationBeats=.5;      // ends before the slide starts
    model.fromJson(model.toJson());
    playAt(1.5);
    std::cerr<<"slide alone: gate "<<gates.get()<<" pitch "<<pitches.get()<<"\n";
    assert(gates.get()==0);
    near(pitches.get(), 60);
    playAt(3.75);
    near(pitches.get(), 55);
    near(values.get()[0], 0);
    assert(gates.get()>0);
    std::cout<<"Slide notes passed.\n";
}
'''
fixture.main(cases=cases)
