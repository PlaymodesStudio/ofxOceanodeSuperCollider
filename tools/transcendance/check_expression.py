"""Per-note controls must hold the pitch's voice, including on preset recall."""
from pathlib import Path
import sys,json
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
    lane->pianoNotes={{0, 3, 60, .8f,1},{.5,2,63,.7f,1}};
    lane->pianoNotes[0].expression[id]=.25f;
    lane->pianoNotes[1].expression[id]=.75f;
    auto saved=model.toJson();
    model.fromJson(saved);
    lane=model.getLane(t,c,l);
    assert(lane && lane->expressionIds.size()==1 && lane->pianoNotes[1].expression.at(lane->expressionIds.front())==.75f);
    owner.transport->play();
    playAt(1.);
    for(auto x:values.get())std::cerr<<"color "<<x<<"\n";
    assert(values.get().size()>=2);
    assert(values.get()[0]==-256 && values.get()[1]==256);
    std::cout<<"Per-note routing and persistence passed.\n";
}
'''
if len(sys.argv)>1:
    cases=cases.rsplit('}',1)[0]+r'''
    model.fromJson(ofLoadJson(INPUT));
    const auto& tracks=model.getTracks();
    assert(tracks.size()==14);
    for(int i:{2,3,5,6}){
        auto& t=tracks.at(i);
        auto& l=t.clips.at(0).lanes.at(0);
        std::cerr<<t.name<<" "<<l.expressionIds.size()<<" "<<l.pianoNotes.size()<<"\n";
        assert(l.pianoNotes.size()==(i==2 ? 48 : i==3 ? 75 : i==5 ? 11 : 8));
        assert(l.expressionIds.size()==2 && l.pianoVelocityBindingId.empty());
        for(const auto& note:l.pianoNotes)assert(note.expression.size()==2);
    }
    auto& fx=tracks.at(4).clips.at(0).lanes;
    assert(fx.size()==7 && fx.at(0).curvePoints.size()>750);
    std::cout<<"WaspBox preset curves and expression passed.\n";
}
'''.replace('INPUT',json.dumps(sys.argv[1]))
fixture.main(cases=cases)
