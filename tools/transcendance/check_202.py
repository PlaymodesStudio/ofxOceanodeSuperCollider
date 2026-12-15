"""Load a merged preset's timeline.json through the timeline addon's own model."""
from pathlib import Path
import sys,json
root=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(root.parent/'ofxOceanodeTimeline/tests'))
import piano_random_regression as random_test
import timeline_regression as fixture
cases=random_test.CASES.split('    auto heardOver')[0]+r'''
    model.fromJson(ofLoadJson(INPUT));
    const auto& tracks=model.getTracks();
    std::cerr<<"tracks "<<tracks.size()<<"\n";
    int found=0;
    for(const auto& t:tracks){
        if(t.name.rfind("WASP",0)!=0)continue;
        ++found;
        const auto& lanes=t.clips.at(0).lanes;
        std::cerr<<t.name<<" lanes "<<lanes.size()<<" notes "<<lanes.at(0).pianoNotes.size()<<" points "<<lanes.at(0).curvePoints.size()
                 <<" handles "<<lanes.at(0).expressionIds.size()<<" mono "<<lanes.at(0).pianoMonophonic<<"\n";
        if(t.name=="WASP growl"){assert(lanes.at(0).pianoNotes.size()==48 && lanes.at(0).expressionIds.size()==2 && lanes.at(0).pianoMonophonic);
            for(const auto& n:lanes.at(0).pianoNotes)assert(n.expression.size()==2);}
        if(t.name=="WASP #3"){
            // 11 notes, and the FLP's 7 slide notes once slides_202.py has run
            int slides=0; for(const auto& n:lanes.at(0).pianoNotes)slides+=n.slide;
            std::cerr<<"  slides "<<slides<<"\n";
            assert(lanes.at(0).pianoNotes.size()-slides==11 && (slides==0 || slides==7) && lanes.at(0).pianoMonophonic && lanes.at(0).expressionIds.size()==2);
        }
        if(t.name=="WASP #4")assert(lanes.at(0).pianoNotes.size()==8 && lanes.at(0).pianoMonophonic);
        if(t.name=="WASP FM bass")assert(lanes.at(0).pianoNotes.size()==75 && lanes.at(0).expressionIds.empty());
        assert(t.name.find("Bass FX")==std::string::npos);
    }
    assert(found==3 || found==4);   // with WASP #3 once add_wasp3_202.py has run
    std::cout<<"Merged preset timeline passed.\n";
}
'''.replace('INPUT',json.dumps(sys.argv[1]))
fixture.main(cases=cases)
