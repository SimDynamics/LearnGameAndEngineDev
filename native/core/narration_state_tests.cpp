#include "core/narration_state.hpp"
#include "core/publication_reading_resume.hpp"
#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <utility>
using namespace lgaed::narration;
void check(bool value,const char* what){if(!value)throw std::runtime_error(what);}
namespace {
void published_page_bookmarks(){
    struct Route {
        std::size_t revision;
        std::string owner_prefix,target_prefix;
        std::vector<std::string> block_ids,retained_blocks;
        bool retain_title=false;
    };
    struct Passage {std::string owner,text,admission;bool feedback=false;};
    using Plan=publication::Plan<Route,Passage>;
    const std::string prefix="fixture/es/",old=prefix+"original/",left=prefix+"left/",right=prefix+"right/",joined=prefix+"joined/";
    const std::string intro="intro/part/0",cell="table/simulation/table/red/count",next="table/simulation/table/blue/count",added="new/part/0";
    const std::string admission(64,'a'),moved_admission(64,'b');
    const Passage original_intro{old+intro,"Antes."},original_cell{old+cell,"Cantidad · 1",admission,true},original_next{old+next,"Cantidad · 2"};
    const Route split_intro{0,old,left,{"intro","table"},{"intro"}},split_table{0,old,right,{"intro","table"},{"table"}};
    const auto checkpoint_key=std::string(64,'c');
    const auto certificate=HeardPrefix{std::string(64,'d'),1312000,3000000,std::string(passage_binding)};
    History v1=begin({},checkpoint_key,"owner",{},"","old-layout");
    v1=checkpoint(v1,checkpoint_key,"owner",{1,1650,0,false,certificate,{admission}});
    const auto positions=[](const History& history,const std::vector<Plan>& plans,const std::vector<Passage>& page){
        return publication::resume(history,plans,page,[](const Passage& p)->const auto&{return p.owner;},
            [](const Passage& a,const Passage& b){return a.text==b.text;},[](const Passage& p){return p.feedback;},
            [](const Passage& p)->const auto&{return p.admission;});
    };
    const std::vector<Passage> original{original_intro,original_cell,original_next};
    const std::vector<Passage> page_left{{left+intro,"Antes."}};
    const std::vector<Passage> page_right{{right+cell,"Cantidad · 1",moved_admission,true},{right+next,"Cantidad · 2"}};
    const auto a=positions(v1,{{split_intro,checkpoint_key,original}},page_left);
    const auto b=positions(v1,{{split_table,checkpoint_key,original}},page_right);
    check(a&&a->finished&&a->segment==0,"split lost the earlier completed introduction");
    check(b&&b->segment==0&&b->milliseconds==1650&&!b->finished&&b->heard_prefix==certificate&&b->heard_through==0&&
        b->feedback_admissions==std::vector<std::string>{moved_admission},"split table lost the exact pause or created credit");
    auto data=lgaed::state::StateData{};write_history(data,v1);const auto reopened=read_history(data);
    check(positions(reopened,{{split_table,checkpoint_key,original}},page_right)==b,"second opening consumed the shared split source");
    check(!publication::owns_proof(split_table,SemanticPlanProof{"windows-semantic-v2",{{old+"foreign/part/0","X","auto","auto",{}}}})&&
        publication::owns_proof(split_table,SemanticPlanProof{"windows-semantic-v2",{{old+intro,"X","auto","auto",{}}}}),
        "foreign source owner was accepted or a real split sibling was removed before authentication");

    const Route direct{0,old,joined,{"intro","table"},{"intro","table"}},
        merge_left{1,left,joined,{"intro"},{"intro"}},merge_right{1,right,joined,{"table"},{"table"}};
    const std::vector<Passage> merged{{joined+intro,"Antes."},{joined+cell,"Cantidad · 1",moved_admission,true},{joined+next,"Cantidad · 2"}};
    const auto direct_position=positions(v1,{{direct,checkpoint_key,original}},merged);
    auto v2=begin({},"left-key","reader",{},"","left-layout");
    v2=checkpoint(v2,"left-key","reader",*a);v2=begin(v2,"right-key","reader",{},"","right-layout");
    v2=checkpoint(v2,"right-key","reader",*b);
    const std::vector<Plan> prior{{merge_left,"left-key",page_left},{merge_right,"right-key",page_right}};
    const auto through_v2=positions(v2,prior,merged);
    check(through_v2==direct_position&&direct_position&&direct_position->segment==1&&direct_position->milliseconds==1650,
        "direct publication skip differed from split then merge");
    auto revised=merged;revised[1].text="Cantidad · 10";
    check(positions(v2,prior,revised)==Position{1,0,0,false},"edited table cell inherited another value's pause or admission");
    revised=merged;revised.insert(revised.begin(),{joined+added,"Primera lectura."});
    const auto new_position=positions(v2,prior,revised);
    check(new_position&&new_position->segment==0&&!new_position->finished&&!new_position->milliseconds&&!new_position->heard_prefix,
        "new material inserted before a table pause was marked read");
    auto two_generations=v1;two_generations.entries.insert(two_generations.entries.begin(),v2.entries.begin(),v2.entries.end());
    auto plans=prior;plans.push_back({direct,checkpoint_key,original});
    auto latest=two_generations;latest.entries.front().position={0,400,0,false};
    check(positions(latest,plans,merged)->milliseconds==400,"an older publication overrode a newer exact pause");
}
}
int main(){try{
    published_page_bookmarks();
    {
        auto cards=begin({},"ordered","owner",{},{},"page");
        Position paused{6,350,2,false};paused.drag_progress="101001";
        cards=checkpoint(std::move(cards),"ordered","owner",paused);
        lgaed::state::StateData stored;write_history(stored,cards);
        check(restore(read_history(stored),"ordered",9)==paused,"Moved rows lost their noncontiguous traversal");
        check(seek(paused,4,0).drag_progress.empty()&&seek(paused,4,0).heard_through==2,
            "A generic segment change copied drag marks or changed listening evidence");
        for(const auto& field:{"key_0","page_0","segment_0","drag_progress_v1_0"}){
            auto changed=stored;auto& fields=changed.preferences[resume_domain];
            if(std::string_view(field)=="segment_0")fields[field]=std::int64_t{5};
            else if(std::string_view(field)=="drag_progress_v1_0")
                fields[field]=std::vector<std::string>{"ordered","page","6","10X001"};
            else fields[field]=std::string("foreign");
            const auto slot=read_history(changed).entries.front().position;
            check(slot.drag_progress.empty()&&slot.milliseconds==350&&slot.heard_through==2,
                "Mismatched drag metadata changed the pause or leaked to a different cursor");
        }
        for(int i=0;i<3;++i)cards=begin(std::move(cards),"other"+std::to_string(i),"owner",{});
        write_history(stored,cards);
        for(int i=0;i<3;++i)check(!lgaed::state::find(stored,resume_domain,"drag_progress_v1_"+std::to_string(i)),
            "Evicted drag progress survived the bounded history");
        std::cout<<"Narration: exact drag marks, malformed and foreign slots, seek and eviction passed\n";
    }
    History history;history=begin(history,"A","ownerA",{0,0,0,false});
    history=checkpoint(history,"A","ownerA",{4,6123,3,true});check(history.entries.front().position.finished,"finish not retained");
    check(history.active_owner.empty(),"finish retains owner");check(restore(history,"A",5)==Position{4,6123,3,true},"finish resume position");
    for(int pause=0;pause<8;++pause){history=begin(history,"B","ownerB",{1,1234,0,false});history=checkpoint(history,"B","ownerB",{1,1500+pause,0,false});}
    check(history.entries.size()==2,"pauses consumed slots");check(restore(history,"A",5)->finished,"A lost when B paused");
    history=begin(history,"C","ownerC",{});history=checkpoint(history,"C","ownerC",{2,4000,2,true});check(history.entries.size()==3,"C not bounded");
    history=begin(history,"D","ownerD",{0,2000,0,false});check(!restore(history,"A",5),"fourth page did not evict oldest");
    check(restore(history,"B",3).has_value()&&restore(history,"C",3)->finished,"unrelated positions lost");
    const auto before=history;history=checkpoint(history,"B","ownerB",{1,0,0,false});check(history==before,"stale callback overwrote newer page");
    lgaed::state::StateData data;data.preferences[resume_domain]["external_metadata"]=std::string("untouched");write_history(data,history);
    check(read_history(data)==history,"Android slots did not roundtrip");check(lgaed::state::string_value(data,resume_domain,"external_metadata")=="untouched","unknown metadata lost");
    auto value=seek({3,3000,2,false},1,500);check(value.segment==1&&value.milliseconds==500&&value.heard_through==2,"rewind changed listened evidence");
    value=seek(value,9,5000);check(value.heard_through==2,"manual forward credited feedback");
    check(!restore(history,"D",0),"invalid empty script resumed");
    History voices;const std::string stable=R"({"version":1,"scope":"route/lesson/lineage","configuration":"unchanged-original-json","parts":[]})";
    voices=begin(voices,"voice-es-pageA","es-owner",{},stable,"pageA");
    voices=checkpoint(voices,"voice-es-pageA","es-owner",{1,3456,0,true});
    voices=begin(voices,"voice-fr-pageA","fr-owner",{},"","pageA");
    check(voices.entries.size()==1&&voices.entries.front().key=="voice-fr-pageA","voice change consumed a second page slot");
    check(voices.entries.front().position.milliseconds==0&&!voices.entries.front().position.finished,"new recording inherited an incompatible offset/finished flag");
    voices=begin(voices,"pageB","B",{},stable,"pageB");voices=begin(voices,"pageC","C",{},stable,"pageC");
    voices=begin(voices,"voice-gb-pageA","gb",{},stable,"pageA");check(voices.entries.size()==3,"same page voice change evicted another page");
    check(std::ranges::any_of(voices.entries,[](const auto& item){return item.page=="pageB";})&&std::ranges::any_of(voices.entries,[](const auto& item){return item.page=="pageC";}),"voice change removed unrelated page");
    voices=begin(voices,"voice-gb-pageA","gb2",{});check(voices.entries.front().stable==stable&&voices.entries.front().page=="pageA","exact-key resumption deleted existing provenance");
    lgaed::state::StateData provenance;write_history(provenance,voices);check(read_history(provenance)==voices,"page metadata or original stable JSON did not roundtrip");
    History legacy;legacy=begin(legacy,"legacyA","old",{});legacy=begin(legacy,"newA","new",{},"","pageA");check(legacy.entries.size()==2,"unknown legacy page identity was guessed");
    {
        const HeardPrefix certificate{std::string(64,'a'),123456,1000000};
        Position listened{1,800,0,false,certificate};
        History proofs=begin({},"recording-A","owner-A",{},"","proof-page");
        proofs=checkpoint(proofs,"recording-A","owner-A",listened);
        lgaed::state::StateData evidence;evidence.preferences[resume_domain]["external_metadata"]=std::string("preserved");
        write_history(evidence,proofs);check(read_history(evidence)==proofs,"real prefix did not roundtrip in its existing bookmark slot");
        for(const auto& binding:{std::string(64,'b'),std::string(passage_binding)}){
            auto revised=proofs;
            revised.entries.front().position.heard_prefix->recording_binding=binding;
            auto reopened=evidence;write_history(reopened,revised);
            check(read_history(reopened)==revised,"Reopening lost the origin or identity of the partially heard recording");
        }
        check(heard_prefix_matches(listened,std::string(64,'a'),1000000),"matching audio proof was rejected");
        check(!heard_prefix_matches(listened,std::string(64,'b'),1000000)
            &&!heard_prefix_matches(listened,std::string(64,'a'),1000001),"wrong recording or duration inherited listening credit");
        const auto preview=seek(listened,1,9000);
        check(preview.heard_prefix==listened.heard_prefix&&preview.heard_through==listened.heard_through,
            "manual forward enlarged a real prefix or coarse listening evidence");
        check(!seek(preview,2,300).heard_prefix,"a seek to a different segment retained the old segment's certificate");
        Position zero{1,900,0,false,HeardPrefix{std::string(64,'a'),0,1000000}};
        check(heard_prefix_matches(zero,std::string(64,'a'),1000000)&&zero.heard_prefix->microseconds==0,
            "known zero-credit preview is indistinguishable from legacy data");
        auto stale=begin(proofs,"recording-A","new-owner",listened,"","proof-page");
        const auto current=stale;stale=checkpoint(stale,"recording-A","owner-A",zero);
        check(stale==current,"a stale owner overwrote real prefix evidence");
        const auto other_voice=begin(proofs,"recording-new-voice","voice-owner",listened,"","proof-page");
        check(other_voice.entries.size()==1&&!other_voice.entries[0].position.heard_prefix,
            "a different voice/key inherited an old recording certificate");
        const std::vector<lgaed::state::Value> malformed{
            std::string("wrong type"),std::vector<std::string>{},
            std::vector<std::string>{std::string(64,'a'),"-1","1000000"},
            std::vector<std::string>{std::string(64,'a'),"1000001","1000000"},
            std::vector<std::string>{std::string(64,'a'),"0","0"},
            std::vector<std::string>{std::string(64,'a'),"NaN","1000000"},
            std::vector<std::string>{std::string(64,'a'),"1e6","1000000"},
            std::vector<std::string>{std::string(64,'a'),"9223372036854775808","1000000"},
            std::vector<std::string>{std::string(63,'a'),"100","1000000"},
            std::vector<std::string>{std::string(64,'Z'),"100","1000000"},
            std::vector<std::string>{std::string(64,'a'),"01","1000000"},
            std::vector<std::string>{std::string(64,'a'),"100","1000000","unknown-binding"}
        };
        for(const auto& bad:malformed){auto corrupt=evidence;corrupt.preferences[resume_domain]["heard_prefix_v1_0"]=bad;
            const auto restored=restore(read_history(corrupt),"recording-A",3);
            check(restored&&!restored->heard_prefix&&restored->segment==listened.segment
                &&restored->milliseconds==listened.milliseconds&&restored->heard_through==listened.heard_through,
                "corrupt optional evidence changed the exact legacy bookmark or granted a prefix");}
        auto old=evidence;old.preferences[resume_domain].erase("heard_prefix_v1_0");
        check(restore(read_history(old),"recording-A",3)&&!restore(read_history(old),"recording-A",3)->heard_prefix,
            "legacy offsets without a certificate became listening evidence");
        for(const auto* key:{"B","C","D"})proofs=begin(std::move(proofs),key,key,{});
        write_history(evidence,proofs);check(read_history(evidence)==proofs&&proofs.entries.size()==3,
            "prefix metadata created a fourth history slot or survived its eviction");
        check(!lgaed::state::find(evidence,resume_domain,"heard_prefix_v1_0")
            &&!lgaed::state::find(evidence,resume_domain,"heard_prefix_v1_1")
            &&!lgaed::state::find(evidence,resume_domain,"heard_prefix_v1_2")
            &&lgaed::state::string_value(evidence,resume_domain,"external_metadata")=="preserved",
            "evicting certificates removed external data or kept orphaned slot metadata");
        std::cout<<"Narration: exact bounded prefix certificates, zero-credit preview, malformed/mismatched/legacy data, voice keys, stale owners and seeks passed\n";
    }
    {
        const auto first=std::string(64,'a'),second=std::string(64,'b');
        Position preview{5,6690,4,false,HeardPrefix{first,1689854,9575000},{first,second}};
        History admitted=begin({},"admission-key","owner",{},"","admission-page");
        admitted=checkpoint(admitted,"admission-key","owner",preview);
        lgaed::state::StateData stored;stored.preferences[resume_domain]["external_metadata"]=std::string("untouched");
        write_history(stored,admitted);check(read_history(stored)==admitted,"Feedback admissions failed the existing-slot round trip");
        const auto restored=restore(read_history(stored),"admission-key",8);
        check(restored&&restored->heard_prefix==preview.heard_prefix&&restored->heard_through==preview.heard_through,
            "Navigation admission manufactured contiguous listening evidence");
        check(has_forward_preview_gap(preview,first,9575000),"The validated legacy five-second preview gap was lost");
        check(!has_forward_preview_gap(preview,second,9575000)&&!has_forward_preview_gap(preview,first,9575001),
            "Another actual recording or duration inherited a legacy preview");
        auto missing=preview;missing.heard_prefix.reset();check(!has_forward_preview_gap(missing,first,9575000),"An absent certificate granted a legacy preview");
        auto rounded=preview;rounded.milliseconds=1690;check(!has_forward_preview_gap(rounded,first,9575000),"Clock rounding was mistaken for a manual seek");
        auto clock_gap=preview;clock_gap.heard_prefix->microseconds=1000000;clock_gap.milliseconds=1040;
        check(!has_forward_preview_gap(clock_gap,first,9575000),"A short legacy pause clock delay granted forward admission");
        clock_gap.milliseconds=1250;check(has_forward_preview_gap(clock_gap,first,9575000),"The conservative legacy preview threshold was not inclusive");
        auto outside=preview;outside.milliseconds=9576;check(!has_forward_preview_gap(outside,first,9575000),"A position beyond the actual recording granted a preview");
        auto zero=preview;zero.heard_prefix->microseconds=0;check(has_forward_preview_gap(zero,first,9575000),"A verified zero-credit explicit preview could not resume");
        check(seek(preview,6,4000).feedback_admissions==preview.feedback_admissions&&seek(preview,6,4000).heard_through==4,
            "A visual seek changed navigation permissions or fabricated hearing");
        const std::vector<lgaed::state::Value> malformed{
            std::string("wrong type"),std::vector<std::string>{},
            std::vector<std::string>{"other-key","admission-page",first},
            std::vector<std::string>{"admission-key","other-page",first},
            std::vector<std::string>{"admission-key","admission-page",first,first},
            std::vector<std::string>{"admission-key","admission-page",std::string(64,'Z')},
            std::vector<std::string>{"admission-key","admission-page",std::string(63,'a')},
            std::vector<std::string>(1027,first)};
        for(const auto& value:malformed){auto corrupt=stored;corrupt.preferences[resume_domain]["feedback_admissions_v1_0"]=value;
            const auto recovered=restore(read_history(corrupt),"admission-key",8);
            check(recovered&&recovered->feedback_admissions.empty()&&recovered->segment==preview.segment&&recovered->milliseconds==preview.milliseconds&&
                recovered->heard_prefix==preview.heard_prefix&&recovered->heard_through==preview.heard_through,
                "Malformed or foreign optional admissions granted passage or moved a real bookmark");}
        auto old=stored;old.preferences[resume_domain].erase("feedback_admissions_v1_0");
        check(restore(read_history(old),"admission-key",8)->feedback_admissions.empty(),"An old slot acquired invented admissions");
        const auto changed=begin(admitted,"another-voice-key","next",preview,"","admission-page");
        check(changed.entries.size()==1&&changed.entries.front().position.feedback_admissions.empty(),"An unknown recording key inherited another voice's admissions");
        auto invalid=admitted;invalid.entries.front().position.feedback_admissions.push_back(first);
        bool rejected=false;try{auto target=stored;write_history(target,invalid);}catch(const std::invalid_argument&){rejected=true;}
        check(rejected,"The persister accepted duplicate admissions");
        invalid=admitted;invalid.entries.front().page.clear();rejected=false;
        try{auto target=stored;write_history(target,invalid);}catch(const std::invalid_argument&){rejected=true;}
        check(rejected,"The persister accepted orphaned admissions");
        invalid=admitted;auto& limit=invalid.entries.front().position.feedback_admissions;limit.clear();
        for(unsigned index=0;index<1024;++index){std::string digest(64,'a');
            for(unsigned digit=0;digit<4;++digit)digest[63-digit]="0123456789abcdef"[(index>>(digit*4))&15];limit.push_back(std::move(digest));}
        auto bounded=stored;write_history(bounded,invalid);check(read_history(bounded)==invalid,"The exact bounded admission capacity failed its round trip");
        limit.push_back(std::string(64,'f'));rejected=false;
        try{auto target=stored;write_history(target,invalid);}catch(const std::invalid_argument&){rejected=true;}
        check(rejected,"An admission list exceeded its bounded slot");
        for(const auto* key:{"next-B","next-C","next-D"})admitted=begin(std::move(admitted),key,key,{});
        write_history(stored,admitted);check(read_history(stored)==admitted&&admitted.entries.size()==3,
            "Navigation admissions created parallel/fourth history slots");
        for(int index=0;index<3;++index)check(!lgaed::state::find(stored,resume_domain,"feedback_admissions_v1_"+std::to_string(index)),
            "Evicted admissions survived in another page's slot");
        check(lgaed::state::string_value(stored,resume_domain,"external_metadata")=="untouched","Admission eviction removed unrelated data");
        std::cout<<"Narration: bounded source admissions, separate genuine heard evidence, strict owners, legacy preview gaps and eviction passed\n";
    }
    std::cout<<"Narration: bounded completed pages, exact offsets, stale owners and independent seeks passed\n";return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
