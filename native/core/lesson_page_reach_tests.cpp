#include "core/lesson_page_reach.hpp"
#include "core/lesson.hpp"
#include "platform/windows/state_store.hpp"

#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <string>
#include <winrt/Windows.Data.Json.h>
#include <winrt/base.h>

namespace {
using namespace lgaed;
using namespace lgaed::state;
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
template<class Fn>void rejects(Fn fn){bool failed=false;try{fn();}catch(const std::exception&){failed=true;}check(failed,"Malformed reachability was accepted");}
curriculum::Lesson lesson(bool mapped=false,int version=2,unsigned page_count=3){
    curriculum::Lesson result;result.id="qa_theory_sequence";result.locale="es";
    for(unsigned index=0;index<page_count;++index){curriculum::Page page;page.stable_id="page_000"+std::to_string(index);
        curriculum::Block block;block.stable_id="block_000"+std::to_string(index)+"_0000";
        block.type=index==2?curriculum::BlockType::multiple_choice:curriculum::BlockType::paragraph;
        block.address.page=index;page.blocks.push_back(block);result.pages.push_back(page);}
    if(mapped){auto& layout=result.state_layout;layout.version=version;layout.locale=version==2?"es":"";
        for(const auto& page:result.pages)layout.origin.push_back({page.stable_id,{page.blocks.front().stable_id}});
        layout.current=layout.origin;layout.lineage=version==2?"qa-v2-lineage":"qa-v1-lineage";layout.legacy_lineage="qa-v1-lineage";
        layout.family["es"].origin=layout.origin;layout.family["es"].sha256=std::string(64,'a');
        for(const auto& page:layout.origin)for(const auto& id:page.blocks)layout.signatures[id]=std::string(64,'b');}
    return result;
}
void unchanged(const StateData& before,const StateData& after){
    for(const auto& [domain,values]:before.preferences)for(const auto& [key,value]:values)
        check(find(after,domain,key)&&*find(after,domain,key)==value,"Reach bookkeeping rewrote unrelated or historical data");
}
void sequence(bool mapped,int version=2){
    const auto model=lesson(mapped,version);StateData data;
    if(mapped)prepare_lesson_state(data,model);
    const auto initial=data;
    check(can_reach_page(data,model,0)&&!can_reach_page(data,model,1)&&!can_reach_page(data,model,2),"Fresh theory pages could be skipped");
    check(page_reachability(data,model).first_unvisited==0&&clamp_reachable_page(data,model,99)==0&&!all_pages_reached(data,model)&&!all_pages_visited(data,model)&&data==initial,"Reading reachability mutated data or inferred completion");
    check(mark_page_reached(data,model,0),"First theory arrival was not recorded");
    check(page_reachability(data,model).first_unvisited==1&&can_reach_page(data,model,1)&&!can_reach_page(data,model,2),"Theory-to-theory arrival admitted the puzzle too early");
    check(mark_page_reached(data,model,1),"Second theory arrival was not recorded");
    check(can_reach_page(data,model,2)&&!all_pages_reached(data,model)&&!all_pages_visited(data,model),"Unvisited puzzle was credited as a reached page");
    check(mark_page_reached(data,model,2)&&all_pages_reached(data,model)&&all_pages_visited(data,model),"Admitted puzzle page remained unreachable");
    const auto complete=page_reachability(data,model);
    check(complete.first_unvisited==model.pages.size()&&complete.visited==complete.reached&&std::ranges::all_of(complete.visited,[](bool value){return value;}),
        "Arrival and current coverage diverged without a content change");
    check(!mark_page_reached(data,model,0)&&can_reach_page(data,model,2),"Backward review reduced the frontier");
    check(!can_reach_page(data,model,3),"Out-of-range page was admitted");
    const auto reopened=decode(encode(data));check(reopened==data&&all_pages_reached(reopened,model)&&all_pages_visited(reopened,model),"Reached pages changed across state persistence");
    check(!find(data,"learning_progress","lesson_"+model.id+"_completed")&&!find(data,"lesson_narration_resume_bounded_v1","pages"),
        "Arrival invented an achievement or audio history");
}
void legacy_migration(){
    const auto original=lesson();StateData data;data.preferences["opaque"]["keep"]=std::string(" \tprevious\r\n");
    save_current_page(data,original,2);save_current_page(data,original,0);
    check(current_page(data,original)==0&&all_pages_reached(data,original),"Legacy backward review lost the maximum reached page");
    const auto historical=data;auto mapped=lesson(true);std::swap(mapped.pages[0],mapped.pages[2]);std::swap(mapped.state_layout.current[0],mapped.state_layout.current[2]);
    prepare_lesson_state(data,mapped);unchanged(historical,data);
    check(current_page(data,mapped)==2&&all_pages_reached(data,mapped),"First v2 adoption lost a historical bookmark or legacy frontier");
    auto imported=decode(encode(data));prepare_lesson_state(imported,mapped);
    check(imported==data&&all_pages_reached(imported,mapped),"Mapped imported state lost its navigation coverage");
    // Old exports have no new sidecar. A valid positional bookmark remains
    // compatible without requiring a solved response, started flag or audio.
    StateData old_export;old_export.preferences["learning_progress"]["lesson_"+original.id+"_page"]=std::int64_t{1};
    const auto untouched=old_export;check(can_reach_page(old_export,original,2),"A valid legacy export lost its reached prefix");
    prepare_lesson_state(old_export,mapped);unchanged(untouched,old_export);
    const auto reach=page_reachability(old_export,mapped);
    check(!reach.reached[0]&&reach.reached[1]&&reach.reached[2]&&!all_pages_reached(old_export,mapped),"Legacy origin pages were projected by visible order instead of stable identity");
}
void mapped_holes_and_new_content(){
    auto original=lesson(true);StateData data;prepare_lesson_state(data,original);mark_page_reached(data,original,2);
    const auto saved=data;
    check(page_reachability(data,original).first_unvisited==0&&can_reach_page(data,original,2)&&can_reach_page(data,original,0)&&!can_reach_page(data,original,1)&&!all_pages_reached(data,original)&&!all_pages_visited(data,original),
        "An old isolated visit either unlocked its unseen gap or lost its review destination");
    auto reordered=original;std::swap(reordered.pages[0],reordered.pages[2]);std::swap(reordered.state_layout.current[0],reordered.state_layout.current[2]);
    prepare_lesson_state(data,reordered);unchanged(saved,data);
    check(page_reachability(data,reordered).first_unvisited==1&&can_reach_page(data,reordered,0)&&can_reach_page(data,reordered,1)&&!can_reach_page(data,reordered,2),"Reordered stable arrivals used positional indexes");
    mark_page_reached(data,reordered,1);mark_page_reached(data,reordered,2);check(all_pages_reached(data,reordered),"Filling historical gaps did not restore the complete reached set");
    auto revised=reordered;curriculum::Block added;added.type=curriculum::BlockType::paragraph;added.stable_id="new_theory";
    revised.pages[0].blocks.push_back(added);revised.state_layout.current[0].blocks.push_back(added.stable_id);
    revised.state_layout.additions.push_back({added.stable_id,std::string(64,'c'),{0,1},revised.state_layout.current[0].id});
    prepare_lesson_state(data,revised);const auto before=data;
    check(page_reachability(data,revised).visited[0]&&!page_reachability(data,revised).reached[0]
        &&can_reach_page(data,revised,0)&&!all_pages_reached(data,revised)&&data==before,
        "A new theoretical block either borrowed coverage or revoked the historical visit");
    mark_page_reached(data,revised,0);check(all_pages_reached(data,revised),"Revisiting a revised page did not record its new visible block");
}
void historical_visit_with_pending_blocks(int version){
    auto original=lesson(true,version);StateData data;prepare_lesson_state(data,original);
    save_current_page(data,original,2);const auto historical=data;
    // A legal reflow can move unseen theory into an already visited page.
    // Page arrival survives; that block's own coverage remains pending.
    auto revised=original;
    std::swap(revised.pages[0].blocks,revised.pages[2].blocks);
    std::swap(revised.state_layout.current[0].blocks,revised.state_layout.current[2].blocks);
    prepare_lesson_state(data,revised);
    const auto reach=page_reachability(data,revised);
    check(reach.visited==std::vector<bool>({false,false,true})&&!reach.reached[2]&&reach.first_unreached==0,
        "A reflow lost sparse arrivals or fabricated coverage of an unseen block");
    check(can_reach_page(data,revised,2)&&clamp_reachable_page(data,revised,2)==2
        &&current_page(data,revised)==2&&!can_reach_page(data,revised,1)&&!all_pages_reached(data,revised),
        "Sparse historical review lost its bookmark or unlocked a never-visited gap");
    check(data==historical,"A reflow or reachability query rewrote historical state");
    auto reopened=decode(encode(data));prepare_lesson_state(reopened,revised);
    check(reopened==data&&can_reach_page(reopened,revised,2)&&!can_reach_page(reopened,revised,1),
        "Sparse historical access changed across reopen/import");
}
void append_reading(curriculum::Lesson& model,std::size_t page,const std::string& identity) {
    curriculum::Block block;
    block.type=curriculum::BlockType::paragraph;
    block.stable_id=identity;
    block.address.page=page;
    block.address.block=model.pages[page].blocks.size();
    model.pages[page].blocks.push_back(block);
    model.state_layout.current[page].blocks.push_back(identity);
    model.state_layout.additions.push_back({identity,std::string(64,'c'),
        {block.address.page,block.address.block},model.pages[page].stable_id});
}
void multiple_reading_additions(){
    const auto original=lesson(true,2,6);StateData data;prepare_lesson_state(data,original);
    data.preferences["opaque"]["keep"]=std::string(" \tprevious\r\n");
    for(std::size_t page=0;page<original.pages.size();++page)save_current_page(data,original,page);
    const auto historical=data;
    const auto base="lesson_"+original.id;
    const auto pages_key=base+"_read_pages_v2_es",blocks_key=base+"_read_blocks_v2_es";
    const auto old_pages=*find(historical,"learning_progress",pages_key);
    const auto old_blocks=*find(historical,"learning_progress",blocks_key);
    auto revised=original;append_reading(revised,1,"new_reading_page_2");append_reading(revised,4,"new_reading_page_5");
    prepare_lesson_state(data,revised);
    const auto verify=[&](const StateData& candidate){
        const auto before=candidate;
        const auto reach=page_reachability(candidate,revised);
        check(reach.visited==std::vector<bool>(6,true)
            &&reach.reached==std::vector<bool>({true,false,true,true,false,true})&&reach.first_unreached==1,
            "New reading replaced historical arrivals with current-block coverage");
        for(std::size_t page=0;page<revised.pages.size();++page)
            check(can_reach_page(candidate,revised,page),"A previously visited page became inaccessible after two reading additions");
        check(current_page(candidate,revised)==5&&clamp_reachable_page(candidate,revised,5)==5,
            "A reading addition moved the sixth-page bookmark");
        check(all_pages_visited(candidate,revised)&&!all_pages_reached(candidate,revised)
            &&*find(candidate,"learning_progress",pages_key)==old_pages
            &&*find(candidate,"learning_progress",blocks_key)==old_blocks,
            "Access to a historical page invented coverage of new reading");
        check(candidate==before&&*find(candidate,"opaque","keep")==*find(historical,"opaque","keep"),
            "A reachability query modified stored data");
    };
    verify(data);
    // Reopen the revised state and import an export made before the additions.
    for(const bool import_previous:{false,true}){
        auto restored=decode(encode(import_previous?historical:data));prepare_lesson_state(restored,revised);
        verify(restored);check(restored==data,"Reopen/import changed the preserved sixth-page profile");
    }
    auto bookmarked_revision=revised;append_reading(bookmarked_revision,5,"new_reading_at_bookmark");
    auto bookmarked=data;prepare_lesson_state(bookmarked,bookmarked_revision);const auto bookmark_before=bookmarked;
    check(page_reachability(bookmarked,bookmarked_revision).visited[5]
        &&!page_reachability(bookmarked,bookmarked_revision).reached[5]
        &&can_reach_page(bookmarked,bookmarked_revision,5)
        &&clamp_reachable_page(bookmarked,bookmarked_revision,5)==5
        &&current_page(bookmarked,bookmarked_revision)==5&&bookmarked==bookmark_before,
        "New reading on the bookmarked page revoked its historical destination");
    mark_page_reached(data,revised,1);
    check(page_reachability(data,revised).reached[1]&&!page_reachability(data,revised).reached[4]
        &&!all_pages_reached(data,revised),"Revisiting one changed page credited another page's new reading");
    mark_page_reached(data,revised,4);
    check(all_pages_reached(data,revised),"Visiting both changed pages did not record their current coverage");

    StateData fresh;prepare_lesson_state(fresh,revised);
    for(std::size_t next=0;next<revised.pages.size();++next){
        const auto before=fresh;
        for(std::size_t requested=0;requested<revised.pages.size();++requested)
            check(can_reach_page(fresh,revised,requested)==(requested<=next),"Fresh profile bypassed the sequential arrival frontier");
        check(!all_pages_reached(fresh,revised)&&fresh==before,"Fresh navigation inferred completion or rewrote state");
        mark_page_reached(fresh,revised,next);
    }
    check(all_pages_reached(fresh,revised),"Fresh sequential arrival did not cover all six pages");
}

void headings_behind_partial_arrival(){
    const auto original=lesson(true,2,6);StateData data;prepare_lesson_state(data,original);
    data.preferences["opaque"]["keep"]=std::string(" \tprevious\r\n");
    data.preferences["lesson_narration_resume_bounded_v1"]["opaque_pause"]=std::string("preserve");
    for(std::size_t page=0;page<4;++page)save_current_page(data,original,page);
    const auto historical=data;
    auto revised=original;
    const std::vector<std::string> headings{"qa_heading_page_2_first","qa_heading_page_2_second","qa_heading_page_3"};
    for(std::size_t index=0;index<headings.size();++index){
        const auto page=index<2?std::size_t{1}:std::size_t{2};
        curriculum::Block block;block.type=curriculum::BlockType::heading;block.stable_id=headings[index];
        block.text="Título de prueba QA "+std::to_string(index+1);
        block.address.page=page;block.address.block=revised.pages[page].blocks.size();
        revised.pages[page].blocks.push_back(block);revised.state_layout.current[page].blocks.push_back(block.stable_id);
        revised.state_layout.additions.push_back({block.stable_id,std::string(64,'c'),
            {block.address.page,block.address.block},revised.pages[page].stable_id});
    }
    const auto base="lesson_"+original.id;
    const auto pages_key=base+"_read_pages_v2_es",blocks_key=base+"_read_blocks_v2_es";
    const auto pending=[&](const StateData& candidate){
        const auto* value=find(candidate,"learning_progress",blocks_key);
        const auto* blocks=value?std::get_if<std::vector<std::string>>(value):nullptr;
        check(blocks,"The heading regression lost its current block-coverage set");
        for(const auto& heading:headings)
            check(std::ranges::find(*blocks,heading)==blocks->end(),"Navigation credited an unseen added heading");
        check(!all_pages_reached(candidate,revised),"New headings silently completed current reading coverage");
    };
    const auto additions_key=base+"_state_additions_v2_es";
    check(string_value(historical,"learning_progress",additions_key)=="[]",
        "The historical heading fixture unexpectedly already contained added blocks");
    // Adoption must append these exact identities and storage owners. Everything
    // else, including historical page/block coverage, remains byte-for-byte intact.
    const auto expected_additions=winrt::to_string(winrt::Windows::Data::Json::JsonArray::Parse(
        LR"([["qa_heading_page_2_first","cccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccc",1,1,"page_0001"],
             ["qa_heading_page_2_second","cccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccc",1,2,"page_0001"],
             ["qa_heading_page_3","cccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccc",2,1,"page_0002"]])").Stringify());
    auto expected_revision=historical;
    expected_revision.preferences["learning_progress"][additions_key]=expected_additions;
    prepare_lesson_state(data,revised);
    check(data==expected_revision,
        "Heading adoption changed more than the exact three-row addition registry");
    const auto verify_partial=[&](const StateData& candidate){
        check(string_value(candidate,"learning_progress",additions_key)==expected_additions,
            "Reopen/import lost or changed the exact heading addition registry");
        const auto untouched=candidate;const auto reach=page_reachability(candidate,revised);
        check(reach.visited==std::vector<bool>({true,true,true,true,false,false})&&
            reach.reached==std::vector<bool>({true,false,false,true,false,false})&&
            reach.first_unvisited==4&&reach.first_unreached==1,
            "Added headings moved the historical arrival frontier or acquired reading coverage");
        check(current_page(candidate,revised)==3&&clamp_reachable_page(candidate,revised,3)==3&&
            can_reach_page(candidate,revised,4)&&!can_reach_page(candidate,revised,5)&&
            clamp_reachable_page(candidate,revised,5)==4,
            "Three headings behind a four-page visit prefix blocked its next page or allowed a jump");
        check(*find(candidate,"learning_progress",pages_key)==*find(historical,"learning_progress",pages_key)&&
            *find(candidate,"learning_progress",blocks_key)==*find(historical,"learning_progress",blocks_key),
            "Reading the next-page frontier modified prior page/block coverage");
        pending(candidate);check(!all_pages_visited(candidate,revised)&&candidate==untouched,
            "A partial-frontier query inferred all pages visited or rewrote saved data");
    };
    verify_partial(data);
    for(const bool import_previous:{false,true}){
        auto restored=decode(encode(import_previous?historical:data));prepare_lesson_state(restored,revised);
        verify_partial(restored);check(restored==data,"Reopen/import changed the partial historical frontier");
    }
    StateData legacy;const auto positional=lesson(false,2,6);save_current_page(legacy,positional,3);
    const auto legacy_before=legacy;prepare_lesson_state(legacy,revised);unchanged(legacy_before,legacy);
    verify_partial(legacy);
    auto reordered=revised;std::swap(reordered.pages[1],reordered.pages[4]);
    std::swap(reordered.state_layout.current[1],reordered.state_layout.current[4]);
    auto reordered_state=data;prepare_lesson_state(reordered_state,reordered);
    check(page_reachability(reordered_state,reordered).first_unvisited==1&&
        can_reach_page(reordered_state,reordered,1)&&can_reach_page(reordered_state,reordered,4)&&
        !can_reach_page(reordered_state,reordered,5)&&clamp_reachable_page(reordered_state,reordered,5)==1,
        "Reordering used the furthest historical visit instead of the first never-visited gap");
    check(reordered_state==data,"A stable page reorder rewrote historical navigation state");
    save_current_page(data,revised,4);
    check(page_reachability(data,revised).first_unvisited==5&&can_reach_page(data,revised,5),
        "Visiting page five did not admit page six while earlier headings remain pending");
    pending(data);
    save_current_page(data,revised,5);
    check(page_reachability(data,revised).first_unvisited==6&&
        page_reachability(data,revised).first_unreached==1&&current_page(data,revised)==5&&all_pages_visited(data,revised),
        "Finishing the historical arrival sequence erased its pending earlier reading");
    pending(data);
    check(!find(data,"learning_progress",base+"_completed")&&
        *find(data,"opaque","keep")==*find(historical,"opaque","keep")&&
        *find(data,"lesson_narration_resume_bounded_v1","opaque_pause")==
            *find(historical,"lesson_narration_resume_bounded_v1","opaque_pause"),
        "Continuing after headings fabricated completion or changed unrelated state/audio");
    mark_page_reached(data,revised,1);
    check(page_reachability(data,revised).reached[1]&&!page_reachability(data,revised).reached[2]&&
        !all_pages_reached(data,revised),"Visiting page two credited the unseen page-three heading");
    mark_page_reached(data,revised,2);
    check(all_pages_reached(data,revised),"Visiting both revised pages did not complete current block coverage");
    StateData fresh;prepare_lesson_state(fresh,revised);
    for(std::size_t next=0;next<6;++next){
        const auto before=fresh;const auto reach=page_reachability(fresh,revised);
        check(!all_pages_visited(fresh,revised),"A fresh heading profile completed its page-arrival requirement early");
        check(reach.first_unvisited==next&&reach.first_unreached==next,
            "Fresh arrival and current coverage diverged without an intervening edition");
        for(std::size_t requested=0;requested<6;++requested)
            check(can_reach_page(fresh,revised,requested)==(requested<=next),
                "A fresh profile skipped an unvisited page in the heading edition");
        check(fresh==before,"Querying fresh navigation mutated the heading edition's profile");
        mark_page_reached(fresh,revised,next);
    }
    check(all_pages_reached(fresh,revised)&&all_pages_visited(fresh,revised),
        "Fresh sequential visits left current heading coverage or page arrivals incomplete");
}

void v1_adoption_and_locale(){
    const auto v1=lesson(true,1);auto v2=lesson(true);StateData data;prepare_lesson_state(data,v1);
    save_current_page(data,v1,2);const auto old=data;prepare_lesson_state(data,v2);unchanged(old,data);
    const auto reached=page_reachability(data,v2);
    check(!reached.reached[0]&&!reached.reached[1]&&reached.reached[2],"v1-to-v2 migration fabricated a prefix from a mapped bookmark");
    const auto legacy=lesson();StateData localized;mark_page_reached(localized,legacy,2);auto french=legacy;french.locale="fr";
    check(!all_pages_reached(localized,french)&&!all_pages_visited(localized,french)&&clamp_reachable_page(localized,french,2)==0,"A new legacy frontier leaked into another locale");
    StateData mapped;prepare_lesson_state(mapped,v2);mark_page_reached(mapped,v2,0);auto translated=v2;translated.locale="fr";
    translated.state_layout.locale="fr";translated.state_layout.lineage="qa-v2-french";translated.state_layout.family["fr"]=translated.state_layout.family.at("es");
    prepare_lesson_state(mapped,translated);check(!page_reachability(mapped,translated).reached[0],"Mapped coverage leaked across locale lineage pins");
    // A proven OTHER locale's retained v1 pin is not adoption of this locale.
    auto old_language=v1;std::string origin_frame;
    for(const auto& page:old_language.state_layout.origin){if(!origin_frame.empty())origin_frame+='|';origin_frame+=page.id+':';
        for(std::size_t i=0;i<page.blocks.size();++i){if(i)origin_frame+=',';origin_frame+=page.blocks[i];}}
    old_language.state_layout.lineage=sha256(origin_frame);StateData languages;prepare_lesson_state(languages,old_language);
    save_current_page(languages,old_language,2);languages.preferences["learning_progress"]["lesson_"+v1.id+"_started"]=true;
    auto spanish=v2;spanish.state_layout.legacy_lineage=old_language.state_layout.lineage;prepare_lesson_state(languages,spanish);
    check(!page_reachability(languages,spanish).reached[0],"Same-locale adoption expanded sparse v1 coverage");
    translated.state_layout.legacy_lineage=std::string(64,'d');translated.state_layout.family["es"].origin=old_language.state_layout.origin;
    const auto previous_languages=languages;prepare_lesson_state(languages,translated);unchanged(previous_languages,languages);
    check(all_pages_reached(languages,translated),"A proven foreign v1 pin suppressed the translated family's historical prefix");
}
void recover_unmapped_reading_coverage() {
    auto original=lesson(true);
    append_reading(original,0,"published_paragraph");
    auto revised=original;
    append_reading(revised,1,"next_paragraph");

    StateData profile;
    prepare_lesson_state(profile,original);
    save_current_page(profile,original,0);
    save_current_page(profile,original,1);
    profile.preferences["opaque"]["draft"]=std::string("draft retained");
    const auto base="lesson_"+original.id;
    const auto blocks_key=base+"_read_blocks_v2_es";
    const auto unmapped_key=base+"_unmapped_read_blocks_v2_es";
    const auto& first=original.pages[0].blocks.front().stable_id;
    const auto& second=original.pages[1].blocks.front().stable_id;
    const std::vector<std::string> compatible{second,"published_paragraph",first};
    profile.preferences["learning_progress"][blocks_key]=compatible;
    auto expected=profile;
    prepare_lesson_state(expected,revised);

    // The old receipt mentions both an unavailable text and a name that
    // Work assigned to a new paragraph after this receipt was written.
    auto mixed=profile;
    mixed.preferences["learning_progress"][blocks_key]=std::vector<std::string>{
        second,"unavailable_text","published_paragraph","next_paragraph",first};
    auto recovered=mixed;
    prepare_lesson_state(recovered,revised);
    const auto& archived=std::get<std::vector<std::string>>(
        recovered.preferences.at("learning_progress").at(unmapped_key));
    check(archived.size()==2 && std::ranges::find(archived,"unavailable_text")!=archived.end() &&
        std::ranges::find(archived,"next_paragraph")!=archived.end(),
        "Recovery lost an unmapped reading receipt");
    expected.preferences["learning_progress"][unmapped_key]=archived;
    check(recovered==expected,"Recovering unmapped reading altered compatible work, order or the bookmark");
    const auto reach=page_reachability(recovered,revised);
    check(reach.visited[1]&&!reach.reached[1]&&current_page(recovered,revised)==1,
        "An old reading receipt credited a new paragraph or revoked the previous visit");
    auto reopened=decode(encode(recovered));
    prepare_lesson_state(reopened,revised);
    check(reopened==recovered,"Reopening duplicated or restored an unmapped receipt");
    check(mark_page_reached(reopened,revised,1)&&page_reachability(reopened,revised).reached[1],
        "Visiting the revised page could not earn its new reading");

    const auto refusal=[&](const std::string& key,Value invalid){
        auto data=mixed;
        data.preferences["learning_progress"][base+key]=std::move(invalid);
        const auto before=data;
        rejects([&]{prepare_lesson_state(data,revised);});
        check(data==before,"Refusing incompatible saved ownership partially changed the student's data");
    };
    refusal("_state_lineage_v2_es",std::string("another_lineage"));
    refusal("_read_pages_v2_es",std::vector<std::string>{"unknown_page"});
    refusal("_read_blocks_v2_es",std::int64_t{7});
    refusal("_unmapped_read_blocks_v2_es",true);
    refusal("_state_additions_v2_es",std::string(R"([["foreign_row"]])"));
}
void malformed_and_no_invented_learning(){
    const auto legacy=lesson();const auto base="lesson_"+legacy.id;const auto frontier=base+"_reached_page_v1_es";
    for(const auto& bad:std::vector<Value>{std::string("2"),std::int64_t{-1},std::int64_t{3},true}){
        StateData data;data.preferences["learning_progress"][frontier]=bad;const auto before=data;
        rejects([&]{(void)can_reach_page(data,legacy,0);});rejects([&]{(void)mark_page_reached(data,legacy,0);});check(data==before,"Rejecting malformed legacy reach modified data");}
    StateData achievements;achievements.preferences["learning_progress"][base+"_completed"]=true;
    achievements.preferences["learning_progress"]["exercise_"+legacy.id+"_page_2_block_0"]=std::string("{\"correct\":true}");
    achievements.preferences["lesson_narration_resume_bounded_v1"]["opaque_pause"]=std::string("preserve");
    const auto untouched=achievements;check(!can_reach_page(achievements,legacy,2)&&achievements==untouched,"Answers/completion/audio fabricated visited theory pages");
    const auto mapped=lesson(true);StateData prepared;prepare_lesson_state(prepared,mapped);
    for(unsigned mode=0;mode<6;++mode){auto data=prepared;auto& prefs=data.preferences["learning_progress"];
        if(mode==0)prefs[base+"_state_lineage_v2_es"]=std::string("foreign");
        if(mode==1)prefs[base+"_read_pages_v2_es"]=std::string("wrong type");
        if(mode==2)prefs[base+"_read_pages_v2_es"]=std::vector<std::string>{"foreign"};
        if(mode==3)prefs[base+"_read_blocks_v2_es"]=std::vector<std::string>{"foreign"};
        if(mode==4)prefs.erase(base+"_read_blocks_v2_es");
        if(mode==5)prefs[base+"_state_lineage_v2_es"]=true;
        const auto before=data;rejects([&]{(void)page_reachability(data,mapped);});rejects([&]{(void)mark_page_reached(data,mapped,0);});
        check(data==before,"Rejecting malformed mapped coverage modified data");}
    StateData invalid_saved;invalid_saved.preferences["learning_progress"][base+"_page"]=std::string("2");const auto before=invalid_saved;
    rejects([&]{save_current_page(invalid_saved,legacy,0);});check(invalid_saved==before,"A refused frontier rewrote the old current bookmark");
}
}
int main()try{
    sequence(false);sequence(true,1);sequence(true);legacy_migration();mapped_holes_and_new_content();
    historical_visit_with_pending_blocks(1);historical_visit_with_pending_blocks(2);multiple_reading_additions();
    headings_behind_partial_arrival();v1_adoption_and_locale();recover_unmapped_reading_coverage();malformed_and_no_invented_learning();
    std::cout<<"PASS reached-page sequence, historical review with pending reading, six-page additions/bookmark/reopen/import, partial-frontier heading additions without borrowed coverage, v1/v2/legacy adoption, reorder, locale and state roundtrip; no UI/audio or student data.\n";return 0;
}catch(const std::exception& error){std::cerr<<"FAIL page reach: "<<error.what()<<'\n';return 1;}
