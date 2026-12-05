#include "platform/windows/content_loader.hpp"
#include "platform/windows/environment.hpp"
#include "platform/windows/state_store.hpp"
#include "core/lesson.hpp"
#include "core/lesson_state.hpp"
#include "core/narration_state.hpp"

#include <windows.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.h>
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace {
using namespace lgaed;
using namespace lgaed::curriculum;
using namespace lgaed::windows;
using namespace winrt::Windows::Data::Json;

void require(bool valid,std::string_view message) {
    if(!valid)throw std::runtime_error(std::string(message));
}
std::string read_file(const std::filesystem::path& path) {
    std::ifstream stream(path,std::ios::binary);
    require(stream.good(),"The generated general-choice fixture was not found");
    return {std::istreambuf_iterator<char>(stream),std::istreambuf_iterator<char>()};
}
void rejected_change(std::string_view original,
        const std::function<void(JsonObject)>& change,std::string_view reason) {
    auto root=JsonObject::Parse(winrt::to_hstring(original));
    change(root);
    const auto bytes=winrt::to_string(root.Stringify());
    bool rejected_full=false,rejected_progress=false;
    try { (void)parse_lesson_json(bytes,"es"); }
    catch(const std::exception&) {rejected_full=true;}
    try { (void)parse_lesson_progress_metadata(bytes,"es"); }
    catch(const std::exception&) {rejected_progress=true;}
    require(rejected_full&&rejected_progress,reason);
}

std::vector<JsonObject> historical_choice_blocks(const JsonObject& root,
        std::string_view identity) {
    std::vector<JsonObject> result;
    for(const auto& item:root.GetNamedObject(L"stateLayout")
            .GetNamedArray(L"retirementHistory")) {
        const auto snapshot=item.GetObject();
        const auto ownership=snapshot.GetNamedArray(L"current");
        const auto pages=snapshot.GetNamedArray(L"pages");
        for(unsigned p=0;p<ownership.Size();++p) {
            const auto names=ownership.GetObjectAt(p).GetNamedArray(L"blocks");
            const auto blocks=pages.GetObjectAt(p).GetNamedArray(L"blocks");
            for(unsigned b=0;b<names.Size();++b)
                if(winrt::to_string(names.GetStringAt(b))==identity)
                    result.push_back(blocks.GetObjectAt(b));
        }
    }
    return result;
}

void verify_retirement_choice_pair(const std::filesystem::path& directory,
        std::string_view fixture) {
    const auto before_bytes=read_file(directory/(std::string(fixture)+"-before.json"));
    const auto after_bytes=read_file(directory/(std::string(fixture)+"-after.json"));
    const auto original=parse_lesson_json(before_bytes,"es");
    const auto revised=parse_lesson_json(after_bytes,"es");
    const auto progress=parse_lesson_progress_metadata(after_bytes,"es");
    const auto before_json=JsonObject::Parse(winrt::to_hstring(before_bytes));
    const auto after_json=JsonObject::Parse(winrt::to_hstring(after_bytes));
    const auto before_layout=before_json.GetNamedObject(L"stateLayout");
    const auto after_layout=after_json.GetNamedObject(L"stateLayout");
    std::set<std::string> previous_revisions;
    if(before_layout.HasKey(L"choiceRevisions"))
        for(const auto& value:before_layout.GetNamedArray(L"choiceRevisions"))
            previous_revisions.insert(winrt::to_string(value.GetObject().GetNamedString(L"id")));
    std::optional<JsonObject> added;
    for(const auto& value:after_layout.GetNamedArray(L"choiceRevisions")) {
        const auto record=value.GetObject();
        if(previous_revisions.contains(winrt::to_string(record.GetNamedString(L"id"))))continue;
        require(!added,"The retirement fixture must introduce one reviewed choice");
        added=record;
    }
    require(added.has_value(),"The retirement fixture has no new reviewed choice");
    const auto identity=winrt::to_string(added->GetNamedString(L"id"));
    const auto option=static_cast<std::size_t>(added->GetNamedNumber(L"optionIndex"));
    require(before_layout.GetNamedArray(L"retirementHistory").Stringify()==
            after_layout.GetNamedArray(L"retirementHistory").Stringify(),
        "Authoring rewrote an already published retirement snapshot");

    const auto old_position=stable_block_position(original,identity);
    const auto position=stable_block_position(revised,identity);
    require(old_position&&position&&*old_position==*position,
        "Historical prose support moved the reviewed activity");
    const auto& before=original.pages[position->page].blocks[position->block];
    const auto& after=revised.pages[position->page].blocks[position->block];
    const auto& metadata=progress.pages[position->page].blocks[position->block];
    require(after.choice_revision&&metadata.choice_revision&&
            after.choice_revision->general_option_index==option&&
            metadata.choice_revision->general_option_index==option&&
            after.options==metadata.options&&after.correct_index==before.correct_index&&
            after.question==before.question&&after.explanation==before.explanation&&
            after.review_feedback_options==before.review_feedback_options&&
            after.options.size()==before.options.size()&&
            after.options.at(option)!=before.options.at(option),
        "The full/progress loaders lost the current authenticated choice contract");
    for(std::size_t index=0;index<before.options.size();++index)
        if(index!=option)require(after.options[index]==before.options[index],
            "The reviewed choice changed an unrelated answer");

    require(!original.state_layout.retirement_history.empty()&&
            original.state_layout.retirement_history.size()==revised.state_layout.retirement_history.size(),
        "The real earlier reading snapshots are missing");
    bool older_prose=false;
    for(std::size_t h=0;h<original.state_layout.retirement_history.size();++h) {
        const auto& old=original.state_layout.retirement_history[h];
        const auto& current=revised.state_layout.retirement_history[h];
        require(old.sha256==current.sha256&&old.text_semantics==current.text_semantics,
            "Loading a reviewed option rewrote its archived reading representation");
        for(std::size_t p=0;p<old.current.size();++p)
            for(std::size_t b=0;b<old.current[p].blocks.size();++b) {
                if(old.current[p].blocks[b]!=identity)continue;
                const auto& old_block=old.pages[p].blocks[b];
                const auto& new_block=current.pages[p].blocks[b];
                older_prose=older_prose||old_block.question!=before.question||
                    old_block.explanation!=before.explanation;
                require(old_block.question==new_block.question&&
                        old_block.explanation==new_block.explanation&&
                        old_block.review_feedback_options==new_block.review_feedback_options&&
                        old_block.text_semantics==new_block.text_semantics&&
                        old_block.options==new_block.options&&
                        old_block.correct_index==new_block.correct_index,
                    "A snapshot borrowed later question, explanation or option text");
            }
    }
    require(older_prose,
        "The regression no longer includes prose older than the choice archive");

    state::StateData saved;
    state::prepare_lesson_state(saved,original);
    state::Response response;
    require(before.correct_index.has_value(),"The original choice has no correct answer");
    response.selected=static_cast<std::int64_t>(*before.correct_index);response.correct=true;
    response.raw_json=R"({"incorrectAttempts":3,"opaque":{"caret":11}})";
    const auto address=exercise_key(original,before);
    state::put_response(saved,address,response);
    const auto old_receipt=state::string_value(saved,"learning_progress",address);
    auto reopened=saved;
    state::prepare_lesson_state(reopened,revised);
    const auto restored=state::get_response(reopened,revised,after);
    require(state::response_storage_key(revised,after)==address&&restored&&
            restored->correct&&restored->selected==static_cast<std::int64_t>(*before.correct_index)&&
            !restored->historical_choice&&
            state::string_value(reopened,"learning_progress",address)==old_receipt,
        "Historical prose support lost an existing answer, retry count or storage owner");

    rejected_change(after_bytes,[&](JsonObject root) {
        auto blocks=historical_choice_blocks(root,identity);
        require(!blocks.empty(),"There is no archived choice to corrupt");
        blocks.front().Insert(L"question",JsonValue::CreateStringValue(L"Invented historical wording"));
    },"Unpublished prose was accepted as an earlier reading snapshot");
    rejected_change(after_bytes,[&](JsonObject root) {
        auto blocks=historical_choice_blocks(root,identity);
        require(!blocks.empty(),"There is no archived answer to corrupt");
        blocks.front().Insert(L"correctIndex",JsonValue::CreateNumberValue(
            static_cast<double>((*before.correct_index+1)%before.options.size())));
    },"A changed historical correct answer was accepted");
    rejected_change(after_bytes,[&](JsonObject root) {
        root.GetNamedArray(L"pages").GetObjectAt(static_cast<unsigned>(position->page))
            .GetNamedArray(L"blocks").GetObjectAt(static_cast<unsigned>(position->block))
            .Insert(L"question",JsonValue::CreateStringValue(L"Unreviewed active question"));
    },"Historical snapshot permission leaked into the active choice projection");
    std::cout<<"PASS retirement choice "<<fixture
        <<": original archived prose, full/progress loaders, unchanged answers and response state\n";
}

constexpr std::string_view prose_owner="block_0006_0002";
const Block& prose_block(const Lesson& lesson) {
    const auto at=stable_block_position(lesson,prose_owner);
    require(at&&at->page==6&&at->block==2,
        "The U2L10 prose fixture changed the original choice address");
    return lesson.pages.at(at->page).blocks.at(at->block);
}

narration::SemanticPlanProof prose_reading_proof(const Block& block) {
    // This is stored reading provenance, not a simulated audio execution.
    // Its exact old sources must remain old after the lesson is reopened.
    narration::SemanticPlanProof result;
    for(const auto path:{"/question","/explanation"}) {
        const auto found=block.text_semantics.find(path);
        require(found!=block.text_semantics.end(),"The choice prose lost its authored reading field");
        result.regions.push_back({std::string(prose_owner)+path,
            found->second.source,"auto","text",found->second});
    }
    return result;
}

void verify_prose_saved_state(const std::vector<Lesson>& lessons,
        const std::vector<Lesson>& metadata,std::int64_t selected) {
    const auto& original=lessons.front();
    const auto& before=prose_block(original);
    const auto environment=resolve_windows_environment({ProfileId::Codex,
        L"choice-prose-"+std::to_wstring(selected)+L"-"+
        std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()),false});
    require(environment.options.qa_instance&&!environment.options.qa_instance->empty()&&
            !std::filesystem::exists(environment.paths.root),
        "Choice prose QA would open an existing or personal profile");
    initialize_profile_directories(environment.paths);
    state::StateData saved;
    {
        state::StateStore initial(environment.paths.root);
        saved=initial.load();
        require(saved.preferences.empty(),"The isolated choice profile is not empty");
    }
    state::prepare_lesson_state(saved,original);
    state::Response response;
    response.selected=selected;response.correct=selected==0;
    response.raw_json=R"({"incorrectAttempts":5,"opaque":{"caret":11,"draft":"keep"}})";
    if(!response.correct)state::mark_response_reviewed(response,before);
    state::put_response(saved,original,before,response);
    const auto receipt_key=state::response_storage_key(original,before);
    const auto receipt=state::string_value(saved,"learning_progress",receipt_key);
    saved.preferences["native_windows"]["qa_unrelated_reader_preference"]=std::string("keep");
    saved.preferences["learning_progress"]["qa_other_course_progress"]=std::int64_t{37};

    const auto compiler_at=stable_block_position(original,"block_0004_0002");
    require(compiler_at.has_value(),"The unchanged U2L10 compiler draft owner is missing");
    const auto& compiler=original.pages.at(compiler_at->page).blocks.at(compiler_at->block);
    const auto compiler_key=draft_key("programming",original,compiler);
    state::Draft draft;
    draft.source=compiler.initial_code+"\n// Borrador QA conservado\n";
    draft.input="entrada guardada";draft.selection_start=2;draft.selection_end=7;draft.has_saved=true;
    state::put_draft(saved,compiler_key,draft);

    narration::Position position;
    position.segment=0;position.milliseconds=250;position.heard_through=0;
    auto history=narration::begin({},"choice-prose-authentic-before","qa-choice-reader",position,
        original.id+"/es/page_0006",original.id+"/es/page_0006");
    history.entries.front().semantic_plan=prose_reading_proof(before);
    narration::write_history(saved,history);
    const auto original_history=narration::read_history(saved);
    const auto encoded=state::encode(saved);
    {
        state::StateStore writer(environment.paths.root);
        (void)writer.load();writer.save(saved);
    }

    for(std::size_t stage=1;stage<lessons.size();++stage) {
        state::StateStore reopened(environment.paths.root);
        auto current=reopened.load();
        require(state::encode(current)==encoded,
            "Physical reopening changed the published choice receipt or unrelated state");
        for(const auto* lesson:{&lessons[stage],&metadata[stage]}) {
            const bool full=lesson==&lessons[stage];
            const auto context="U2L10 choice prose stage "+std::to_string(stage)+
                (full?" full":" metadata")+" selection "+std::to_string(selected)+": ";
            const auto check=[&](bool valid,std::string_view field) {
                require(valid,context+std::string(field));
            };
            const auto& after=prose_block(*lesson);
            try {
                state::validate_lesson_state(current,*lesson);
                state::prepare_lesson_state(current,*lesson);
            }catch(const std::exception& error){throw std::runtime_error(context+error.what());}
            const auto retained=state::get_response(current,*lesson,after);
            check(retained.has_value(),"saved response missing");
            check(retained->selected==selected,"saved selected index changed");
            check(retained->correct==(selected==0),"saved correctness changed");
            check(!retained->historical_choice,"compatible response became historical-only");
            check(state::response_storage_key(*lesson,after)==receipt_key,"response address changed");
            check(state::string_value(current,"learning_progress",receipt_key)==receipt,
                "serialized receipt or attempts changed");
            check(state::selected_choice_text(*retained,after)==before.options.at(static_cast<std::size_t>(selected)),
                "selected option text changed");
            if(!retained->correct)
                check(state::response_reviewed(*retained,after),"reviewed incorrect attempt was lost");
            // The compact progress model deliberately omits explanation and
            // reviewFeedback. It authenticates their raw source and semantic
            // markers, but visible feedback belongs to the full reader model.
            if(full) {
                if(retained->correct)
                    check(state::choice_correct_feedback(*retained,after)==after.explanation,
                        "visible success explanation belongs to another publication");
                else check(state::choice_incorrect_feedback(*retained,after)==
                        incorrect_feedback(before,static_cast<std::size_t>(selected)),
                    "visible incorrect guide changed");
            }else{
                check(after.explanation.empty(),"metadata unexpectedly materialized explanation");
                check(after.review_feedback.empty(),"metadata unexpectedly materialized scalar feedback");
                check(after.review_feedback_options.empty(),"metadata unexpectedly materialized indexed feedback");
                check(after.raw_json==prose_block(lessons[stage]).raw_json,
                    "metadata lost exact authored prose in raw_json");
            }
            const auto retained_draft=state::get_draft(current,compiler_key,compiler.initial_code);
            check(retained_draft.source==draft.source,"unrelated draft source changed");
            check(retained_draft.input==draft.input,"unrelated draft input changed");
            check(retained_draft.selection_start==draft.selection_start,"draft selection start changed");
            check(retained_draft.selection_end==draft.selection_end,"draft selection end changed");
            check(narration::read_history(current)==original_history,"historical reading bookmark changed");
            check(original_history.entries.front().semantic_plan!=prose_reading_proof(after),
                "current prose reused the old semantic reading plan");
            check(state::encode(current)==encoded,"historical or unrelated preference bytes changed");
        }
        reopened.save(current);
    }
    // Import uses the exact same historical bytes, not a rebuilt response.
    auto imported=state::decode(encoded);
    state::prepare_lesson_state(imported,lessons.back());
    state::validate_lesson_state(imported,metadata.back());
    require(state::encode(imported)==encoded,
        "Importing the earlier publication into the final prose changed its historical data");
    std::cout<<"PASS U2L10 choice prose state selection "<<selected
        <<": real StateStore reopen, exact attempts/draft/preferences, original reading plan and import\n";
}

void verify_prose_history(const std::filesystem::path& directory) {
    winrt::init_apartment();
    constexpr std::string_view published_sha256=
        "e0d2ec13f6a72e0f1548017e9f4a175a04a0cbad50021a42eafc0f18eef18aa0";
    const auto manifest=JsonObject::Parse(winrt::to_hstring(read_file(directory/"manifest.json")));
    require(manifest.GetNamedString(L"identity")==winrt::to_hstring(prose_owner),
        "The prose fixture belongs to another activity");
    for(const auto& entry:manifest.GetNamedObject(L"sha256"))
        require(state::sha256(read_file(directory/winrt::to_string(entry.Key())))==
                winrt::to_string(entry.Value().GetString()),
            "A generated prose fixture differs from its exported bytes");
    const auto published_bytes=read_file(directory/"published.json");
    require(state::sha256(published_bytes)==published_sha256,
        "U2L10 prose QA does not start from the exact authentic main publication");
    std::vector<Lesson> lessons,metadata;
    std::vector<JsonObject> documents;
    for(const auto name:{"published.json","question.json","explanation.json"}) {
        const auto bytes=read_file(directory/name);
        lessons.push_back(parse_lesson_json(bytes,"es"));
        metadata.push_back(parse_lesson_progress_metadata(bytes,"es"));
        documents.push_back(JsonObject::Parse(winrt::to_hstring(bytes)));
    }
    const auto& before=prose_block(lessons.front());
    const auto original_layout=documents.front().GetNamedObject(L"stateLayout");
    require(before.choice_revision&&before.choice_revision->general_option_index==0&&
            before.correct_index==0&&before.options.size()==3,
        "The authentic publication lost its existing generic option correction");
    for(std::size_t stage=0;stage<lessons.size();++stage) {
        const auto& current=prose_block(lessons[stage]);
        const auto& meta=prose_block(metadata[stage]);
        const auto layout=documents[stage].GetNamedObject(L"stateLayout");
        const auto context="U2L10 choice prose stage "+std::to_string(stage)+": ";
        const auto check=[&](bool valid,std::string_view field) {
            require(valid,context+std::string(field));
        };
        check(current.choice_revision.has_value(),"full choice archive missing");
        check(meta.choice_revision.has_value(),"metadata choice archive missing");
        check(current.options==before.options,"full options differ from publication");
        check(meta.options==before.options,"metadata options differ from publication");
        check(current.correct_index==before.correct_index,"full correct index changed");
        check(meta.correct_index==before.correct_index,"metadata correct index changed");
        check(current.question==meta.question,"full/metadata question differs");
        check(current.raw_json==meta.raw_json,"metadata raw_json differs from exact authored block");
        const auto authored=JsonObject::Parse(winrt::to_hstring(meta.raw_json));
        check(current.explanation==winrt::to_string(authored.GetNamedString(L"explanation")),
            "full explanation differs from authenticated raw source");
        // parse_lesson_progress_metadata intentionally projects these visible
        // fields out before read_block; raw_json and textSemantics stay exact.
        check(meta.explanation.empty(),"metadata unexpectedly materialized explanation");
        check(meta.review_feedback.empty(),"metadata unexpectedly materialized scalar feedback");
        check(meta.review_feedback_options.empty(),"metadata unexpectedly materialized indexed feedback");
        check(current.review_feedback==before.review_feedback,"full scalar guide changed");
        check(current.review_feedback_options==before.review_feedback_options,"full indexed guides changed");
        check(current.text_semantics==meta.text_semantics,"full/metadata authored semantics differ");
        check(current.choice_revision->raw_json==before.choice_revision->raw_json,
            "full original choice archive changed");
        check(meta.choice_revision->raw_json==before.choice_revision->raw_json,
            "metadata original choice archive changed");
        check(current.choice_revision->representation_signature==before.choice_revision->representation_signature,
            "full answer representation signature changed");
        check(meta.choice_revision->representation_signature==before.choice_revision->representation_signature,
            "metadata answer representation signature changed");
        for(const auto field:{L"origin",L"current",L"family",L"additions",L"retired",
                L"retirementHistory",L"sourceFormatRevisions",L"choiceRevisions"}) {
            require(layout.HasKey(field)==original_layout.HasKey(field),
                "A prose revision added or removed original state metadata");
            if(layout.HasKey(field))require(layout.GetNamedValue(field).Stringify()==
                    original_layout.GetNamedValue(field).Stringify(),
                "A prose revision rewrote original identities, archives or reading snapshots");
        }
        require(current.choice_revision->original_question==before.choice_revision->original_question&&
                current.choice_revision->original_explanation==before.choice_revision->original_explanation,
            "A current passage was projected backward into the choice archive");
        for(const auto path:{"/question","/explanation"}) {
            const auto& semantics=current.text_semantics.at(path);
            const auto& source=std::string_view(path)=="/question"?current.question:current.explanation;
            require(semantics.source==source,"A current reading descriptor is bound to another passage");
            if(stage>0&&std::string_view(path)=="/question")
                require(source!=before.question&&!semantics.spans.empty(),
                    "The revised question did not acquire its own authored reading source");
            if(stage==2&&std::string_view(path)=="/explanation")
                require(source!=before.explanation&&!semantics.spans.empty(),
                    "The revised explanation did not acquire its own authored reading source");
        }
    }
    require(prose_block(lessons[1]).explanation==before.explanation&&
            prose_block(lessons[2]).question==prose_block(lessons[1]).question,
        "The two independent prose publications were collapsed or reordered");
    std::cout<<"PASS U2L10 choice prose: authentic option, later question and explanation, full/progress loaders and original reading archives\n";
    for(const auto selected:{std::int64_t{0},std::int64_t{1},std::int64_t{2}})
        verify_prose_saved_state(lessons,metadata,selected);
    const auto rejected=manifest.GetNamedArray(L"rejected");
    require(rejected.Size()==13,"The prose fixture lost its protected-contract counterexamples");
    for(const auto& entry:rejected) {
        const auto row=entry.GetObject();
        const auto bytes=read_file(directory/winrt::to_string(row.GetNamedString(L"file")));
        const auto reason=winrt::to_string(row.GetNamedString(L"reason"));
        const auto expected=winrt::to_string(row.GetNamedString(L"diagnostic"));
        for(const bool progress:{false,true}) {
            std::string diagnostic;
            try {
                if(progress)(void)parse_lesson_progress_metadata(bytes,"es");
                else (void)parse_lesson_json(bytes,"es");
            }catch(const std::exception& error){diagnostic=error.what();}
            require(!diagnostic.empty(),"A forged choice prose publication was accepted: "+reason);
            if(!expected.empty())require(diagnostic.find(expected)!=std::string::npos,
                "A different failure masked the intended choice-history rejection: "+reason+" / "+diagnostic);
        }
    }
    std::cout<<"PASS U2L10 choice prose: "<<rejected.Size()
        <<" answer/history/projection/semantic counterexamples rejected by both native loaders\n";
}

constexpr std::string_view composition_owner="block_0005_0003";
constexpr std::array<std::string_view,8> composition_paragraphs{
    "block_0000_0004","block_0002_0004","block_0005_0001","block_0006_0001",
    "block_0007_0002","block_0008_0002","block_0009_0004","block_0010_0002"};
const Block& composition_block(const Lesson& lesson,std::string_view owner) {
    const auto position=stable_block_position(lesson,owner);
    require(position.has_value(),"The semantic composition lost an original stable owner");
    return lesson.pages.at(position->page).blocks.at(position->block);
}
using SemanticFields=std::map<std::pair<std::string,std::string>,TextSemantics>;
SemanticFields composition_fields(const Lesson& lesson) {
    SemanticFields result;
    for(const auto& page:lesson.pages)for(const auto& block:page.blocks)
        for(const auto& [path,descriptor]:block.text_semantics)
            require(result.emplace(std::make_pair(block.stable_id,path),descriptor).second,
                "The semantic composition duplicated an authored owner/path");
    return result;
}
narration::SemanticPlanProof composition_reading_proof(const Lesson& lesson) {
    // Persisted source provenance only. This test does not execute speech or
    // claim that a changed source acquired actual listening credit.
    narration::SemanticPlanProof result;
    const auto append=[&](std::string_view owner,std::string_view path) {
        const auto& semantics=composition_block(lesson,owner).text_semantics.at(std::string(path));
        result.regions.push_back({std::string(owner)+std::string(path),
            semantics.source,"auto","text",semantics});
    };
    // The stored bookmark is one actual page: the option's preceding prose
    // and its own public fields. Other pages are checked by the semantic map.
    append("block_0005_0001","/text");
    for(const auto path:{"/question","/explanation","/options/1"})
        append(composition_owner,path);
    return result;
}
void verify_composition_saved_state(const std::vector<Lesson>& lessons,
        const std::vector<Lesson>& metadata,std::size_t origin,std::int64_t selected) {
    const auto& original=lessons.at(origin);
    const auto& before=composition_block(original,composition_owner);
    const auto environment=resolve_windows_environment({ProfileId::Codex,
        L"choice-composition-"+std::to_wstring(origin)+L"-"+std::to_wstring(selected)+L"-"+
        std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()),false});
    require(environment.options.qa_instance&&!environment.options.qa_instance->empty()&&
            !std::filesystem::exists(environment.paths.root),
        "Choice composition QA would open an existing or personal profile");
    initialize_profile_directories(environment.paths);
    state::StateData saved;
    {
        state::StateStore initial(environment.paths.root);
        saved=initial.load();
        require(saved.preferences.empty(),"The isolated composition profile is not empty");
    }
    state::prepare_lesson_state(saved,original);
    state::Response response;response.selected=selected;
    response.correct=evaluate_choice(before,static_cast<std::size_t>(selected)).correct;
    require(response.correct==(selected==1),"The authentic U2L9 answer contract changed");
    response.raw_json=R"({"incorrectAttempts":4,"opaque":{"caret":13,"draft":"keep"}})";
    if(!response.correct)state::mark_response_reviewed(response,before);
    state::put_response(saved,original,before,response);
    const auto receipt_key=state::response_storage_key(original,before);
    const auto receipt=state::string_value(saved,"learning_progress",receipt_key);
    saved.preferences["native_windows"]["qa_other_reader_preference"]=std::string("keep");
    saved.preferences["learning_progress"]["qa_other_course_progress"]=std::int64_t{41};
    const auto& compiler=composition_block(original,"block_0009_0003");
    require(compiler.type==BlockType::cpp_compiler,"The preserved U2L9 draft owner is not an editor");
    const auto compiler_key=draft_key("programming",original,compiler);
    state::Draft draft;draft.source=compiler.initial_code+"\n// Borrador QA conservado\n";
    draft.input="Iris 4 2";draft.selection_start=3;draft.selection_end=8;draft.has_saved=true;
    state::put_draft(saved,compiler_key,draft);
    narration::Position position;position.segment=0;position.milliseconds=275;position.heard_through=0;
    auto history=narration::begin({},"choice-composition-old-qa","qa-composition-reader",position,
        original.id+"/es/page_0005",original.id+"/es/page_0005");
    history.entries.front().semantic_plan=composition_reading_proof(original);
    narration::write_history(saved,history);
    const auto original_history=narration::read_history(saved);
    const auto encoded=state::encode(saved);
    // Introducing the first option revision records its authenticated
    // provenance. This is the only allowed write: every pre-existing value,
    // including unrelated state and the historical receipt, stays exact.
    const auto provenance_key="lesson_"+original.id+"_state_choice_revisions_v1_"+original.locale;
    require(!saved.preferences.at("learning_progress").contains(provenance_key),
        "The original composition state already contains an option revision");
    const auto expected_state=[&](const Lesson& lesson) {
        auto expected=saved;
        if(!lesson.state_layout.choice_revisions.empty()) {
            require(lesson.state_layout.choice_revisions.size()==1,
                "The composition introduced an unrelated option revision");
            const auto& revision=lesson.state_layout.choice_revisions.front();
            require(revision.id==composition_owner&&revision.general_option_index==1,
                "The saved provenance belongs to another authored option");
            JsonArray row,provenance;
            for(const auto* value:{&revision.id,&revision.sha256,&revision.representation_signature})
                row.Append(JsonValue::CreateStringValue(winrt::to_hstring(*value)));
            provenance.Append(row);
            expected.preferences["learning_progress"][provenance_key]=winrt::to_string(provenance.Stringify());
        }
        return state::encode(expected);
    };
    auto disk_state=encoded;
    {
        state::StateStore writer(environment.paths.root);
        (void)writer.load();writer.save(saved);
    }
    for(std::size_t stage=origin+1;stage<lessons.size();++stage) {
        state::StateStore reopened(environment.paths.root);auto current=reopened.load();
        require(state::encode(current)==disk_state,"Reopening changed the saved composition profile");
        const auto expected=expected_state(lessons[stage]);
        for(const auto* lesson:{&lessons[stage],&metadata[stage]}) {
            const bool full=lesson==&lessons[stage];
            const auto context="U2L9 composition origin "+std::to_string(origin)+" stage "+
                std::to_string(stage)+(full?" full":" metadata")+" selection "+std::to_string(selected)+": ";
            const auto check=[&](bool valid,std::string_view field){require(valid,context+std::string(field));};
            const auto& after=composition_block(*lesson,composition_owner);
            state::validate_lesson_state(current,*lesson);state::prepare_lesson_state(current,*lesson);
            const auto retained=state::get_response(current,*lesson,after);
            check(retained.has_value(),"response missing");
            check(retained->selected==selected&&retained->correct==(selected==1),"selection or credit changed");
            check(!retained->historical_choice,"compatible selection became historical-only");
            check(state::response_storage_key(*lesson,after)==receipt_key,"storage owner changed");
            check(state::string_value(current,"learning_progress",receipt_key)==receipt,"receipt or attempts changed");
            check(state::selected_choice_text(*retained,after)==after.options.at(static_cast<std::size_t>(selected)),
                "the saved selection did not display its current authored option");
            if(!retained->correct)check(state::response_reviewed(*retained,after),"incorrect-attempt review lost");
            if(full) {
                if(retained->correct)check(state::choice_correct_feedback(*retained,after)==after.explanation,
                    "success explanation belongs to another publication");
                else check(state::choice_incorrect_feedback(*retained,after)==
                    incorrect_feedback(before,static_cast<std::size_t>(selected)),"incorrect guide changed");
            }else check(after.explanation.empty()&&after.review_feedback.empty()&&
                after.review_feedback_options.empty()&&
                after.raw_json==composition_block(lessons[stage],composition_owner).raw_json,
                "metadata lost its exact source or materialized presentation-only feedback");
            const auto retained_draft=state::get_draft(current,compiler_key,compiler.initial_code);
            check(retained_draft.source==draft.source&&retained_draft.input==draft.input&&
                retained_draft.selection_start==draft.selection_start&&
                retained_draft.selection_end==draft.selection_end&&retained_draft.has_saved,
                "editor draft, input or cursor changed");
            check(narration::read_history(current)==original_history,"old reading provenance was rewritten");
            check(original_history.entries.front().semantic_plan!=composition_reading_proof(*lesson),
                "new wording inherited the old semantic reading proof");
            check(state::encode(current)==expected,
                "state changed beyond the authenticated option provenance");
        }
        reopened.save(current);
        disk_state=expected;
    }
    {
        state::StateStore final_reopen(environment.paths.root);
        auto current=final_reopen.load();
        require(state::encode(current)==disk_state,
            "Reopening the composed edition changed its saved provenance or previous state");
        state::prepare_lesson_state(current,metadata.back());
        require(state::encode(current)==disk_state,
            "Reopening metadata repeated adoption or rewrote preserved state");
    }
    // Also import the original saved bytes directly into the final composed
    // edition, without passing through the intervening prose publication.
    auto imported=state::decode(encoded);
    state::prepare_lesson_state(imported,lessons.back());
    state::validate_lesson_state(imported,metadata.back());
    require(state::encode(imported)==expected_state(lessons.back()),
        "Direct composed import changed state beyond authenticated option provenance");
    std::cout<<"PASS U2L9 semantic composition state origin "<<origin<<" selection "<<selected
        <<": physical reopen, unchanged receipt/draft/preferences, prior reading proof and direct import\n";
}
void verify_semantic_composition(const std::filesystem::path& directory) {
    winrt::init_apartment();
    const auto manifest=JsonObject::Parse(winrt::to_hstring(read_file(directory/"manifest.json")));
    require(manifest.GetNamedString(L"identity")==winrt::to_hstring(composition_owner)&&
            manifest.GetNamedNumber(L"optionIndex")==1,
        "The composition fixture belongs to a different option");
    const auto stages=manifest.GetNamedArray(L"stages");
    const std::array<std::string,3> names{"before.json","published.json","reviewed.json"};
    require(stages.Size()==names.size(),"The composition fixture lost a complete publication");
    for(std::size_t i=0;i<names.size();++i)
        require(winrt::to_string(stages.GetStringAt(static_cast<unsigned>(i)))==names[i],
            "The composition fixture changed publication order");
    for(const auto& entry:manifest.GetNamedObject(L"sha256"))
        require(state::sha256(read_file(directory/winrt::to_string(entry.Key())))==
            winrt::to_string(entry.Value().GetString()),"Composition fixture bytes differ from their manifest");
    require(state::sha256(read_file(directory/names[0]))==
            "37b473d7e9b66ab8232812e4e2c9a25e0aaa207bcfc92059fcd6fc675401d94f"&&
            state::sha256(read_file(directory/names[1]))==
            "7a5eaa190463976dc686e288abe5f61eed0574849ca51e33a0bc5a762c569208",
        "Composition QA must use both complete authentic U2L9 publications");
    std::vector<Lesson> lessons,metadata;std::vector<JsonObject> documents;
    for(const auto& name:names) {
        const auto bytes=read_file(directory/name);
        lessons.push_back(parse_lesson_json(bytes,"es"));
        metadata.push_back(parse_lesson_progress_metadata(bytes,"es"));
        documents.push_back(JsonObject::Parse(winrt::to_hstring(bytes)));
    }
    const auto& before=composition_block(lessons[0],composition_owner);
    const auto& published=composition_block(lessons[1],composition_owner);
    const auto& reviewed=composition_block(lessons[2],composition_owner);
    require(!before.choice_revision&&!published.choice_revision&&reviewed.choice_revision&&
            before.correct_index==1&&published.correct_index==1&&reviewed.correct_index==1&&
            before.options.size()==3&&published.options==before.options&&
            reviewed.options.size()==3&&reviewed.options[0]==before.options[0]&&
            reviewed.options[2]==before.options[2]&&reviewed.options[1]!=before.options[1]&&
            reviewed.question==published.question&&reviewed.explanation==published.explanation&&
            published.question!=before.question&&published.explanation!=before.explanation,
        "The composed choice lost the independent prose and single-option contracts");
    require(reviewed.choice_revision->general_option_index==1&&
            reviewed.choice_revision->original_options==published.options&&
            reviewed.choice_revision->original_correct_index==published.correct_index&&
            reviewed.choice_revision->original_question==published.question&&
            reviewed.choice_revision->original_explanation==published.explanation&&
            JsonObject::Parse(winrt::to_hstring(reviewed.choice_revision->raw_json)).Stringify()==
                JsonObject::Parse(winrt::to_hstring(published.raw_json)).Stringify()&&
            reviewed.choice_revision->original_option_text_semantics==published.text_semantics.at("/options/1"),
        "The option archive borrowed an earlier or later prose/semantic representation");
    const auto original_fields=composition_fields(lessons[0]);
    std::set<std::pair<std::string,std::string>> expected_changes;
    for(const auto owner:composition_paragraphs)expected_changes.emplace(owner,"/text");
    expected_changes.emplace(composition_owner,"/question");
    expected_changes.emplace(composition_owner,"/explanation");
    for(std::size_t stage=0;stage<lessons.size();++stage) {
        const auto& active=lessons[stage];const auto fields=composition_fields(active);
        require(fields==composition_fields(metadata[stage])&&fields.size()==original_fields.size(),
            "Full/progress loaders changed the authored semantic surface set");
        std::set<std::pair<std::string,std::string>> changed;
        for(const auto& [owner,descriptor]:fields) {
            require(original_fields.contains(owner),"An unrelated semantic surface was introduced");
            if(descriptor!=original_fields.at(owner))changed.insert(owner);
        }
        auto expected=stage==0?std::set<std::pair<std::string,std::string>>{}:expected_changes;
        if(stage==2)expected.emplace(composition_owner,"/options/1");
        require(changed==expected,"Composition changed unexpected semantic owners or lost an independent revision");
        const auto& choice=composition_block(active,composition_owner);
        const auto& compact=composition_block(metadata[stage],composition_owner);
        require(choice.options==compact.options&&choice.correct_index==compact.correct_index&&
                choice.raw_json==compact.raw_json&&choice.review_feedback_options==before.review_feedback_options,
            "Composition full/progress contracts or original guides differ");
        for(std::size_t selected=0;selected<3;++selected)
            require(evaluate_choice(choice,selected).correct==(selected==1)&&
                    evaluate_choice(compact,selected).correct==(selected==1),
                "Composition changed a full/progress choice evaluation");
        for(const auto field:{L"origin",L"family",L"additions",L"retired",L"retirementHistory"})
            require(documents[stage].GetNamedObject(L"stateLayout").GetNamedValue(field).Stringify()==
                documents[0].GetNamedObject(L"stateLayout").GetNamedValue(field).Stringify(),
                "Composition rewrote original storage, ownership or archived reading snapshots");
        if(stage==2)for(const auto field:{L"current",L"sourceFormatRevisions"})
            require(documents[stage].GetNamedObject(L"stateLayout").GetNamedValue(field).Stringify()==
                documents[1].GetNamedObject(L"stateLayout").GetNamedValue(field).Stringify(),
                "The option correction rewrote published ordering or source-format provenance");
        // The authentic prose publication also moves visible blocks. Resolve
        // their identities and compare storage addresses, never display slots.
        for(const auto& page:active.pages)for(const auto& block:page.blocks) {
            const auto& old=composition_block(lessons[0],block.stable_id);
            const auto& meta=composition_block(metadata[stage],block.stable_id);
            const auto same_address=[&](const StateAddress& other) {
                return other.page==old.address.page&&other.block==old.address.block&&
                    other.addition_namespace==old.address.addition_namespace&&
                    other.progress_page==old.address.progress_page;
            };
            require(same_address(block.address)&&same_address(meta.address)&&block.raw_json==meta.raw_json,
                "A reordered owner changed its persistent address or exact full/progress source");
        }
        for(const auto owner:composition_paragraphs) {
            const auto& block=composition_block(active,owner);
            require(block.type==BlockType::paragraph&&block.text_semantics.at("/text").source==block.text,
                "A paragraph marker belongs to different prose");
            if(stage==2)require(block.text_semantics==composition_block(lessons[1],owner).text_semantics,
                "The option correction rewrote another paragraph's own semantic revision");
        }
    }
    const auto& marked=reviewed.text_semantics.at("/options/1");
    require(marked.source==reviewed.options[1]&&marked.spans.size()==2&&
            marked.spans[0].text=="std::cin >> cajas;"&&marked.spans[1].text=="cajas += 3;",
        "The corrected QA option lost its two exact technical selections");
    for(const auto& span:marked.spans)
        require(span.role==SemanticRole::cpp&&span.reading==SemanticReading::technical,
            "A corrected option's authored C++ selection changed meaning");
    for(const auto origin:{std::size_t{0},std::size_t{1}})
        for(const auto selected:{std::int64_t{0},std::int64_t{1},std::int64_t{2}})
            verify_composition_saved_state(lessons,metadata,origin,selected);
    const auto rejected=manifest.GetNamedArray(L"rejected");
    const std::set<std::string> expected_rejections{
        "answer-index","another-option","unarchived-replacement","wrong-archive-owner",
        "old-option-source","new-option-source","option-range","paragraph-source",
        "missing-option-edge","paragraph-chain"};
    require(rejected.Size()==expected_rejections.size(),
        "The composition fixture lost native protected-contract counterexamples");
    std::set<std::string> seen_rejections;
    for(const auto& entry:rejected) {
        const auto row=entry.GetObject();const auto bytes=read_file(directory/winrt::to_string(row.GetNamedString(L"file")));
        const auto reason=winrt::to_string(row.GetNamedString(L"reason"));
        require(expected_rejections.contains(reason)&&seen_rejections.insert(reason).second,
            "The composition fixture replaced or duplicated a native protected-contract counterexample");
        const auto expected=row.HasKey(L"diagnostic")?winrt::to_string(row.GetNamedString(L"diagnostic")):std::string{};
        for(const bool progress:{false,true}) {
            std::string diagnostic;
            try {if(progress)(void)parse_lesson_progress_metadata(bytes,"es");else (void)parse_lesson_json(bytes,"es");}
            catch(const std::exception& error){diagnostic=error.what();}
            require(!diagnostic.empty(),"A forged composition was accepted: "+reason);
            if(!expected.empty())require(diagnostic.find(expected)!=std::string::npos,
                "Another failure masked the intended composition rejection: "+reason+" / "+diagnostic);
        }
    }
    std::cout<<"PASS U2L9 semantic composition: three publications, ten independent prose fields, one option, both loaders and "
        <<rejected.Size()<<" rejected forgeries\n";
}
void verify_published_answers(){
    Lesson lesson;lesson.id="editable_answers";lesson.locale="es";
    Block first;first.type=BlockType::output_prediction;first.answers={"rojo","azul"};first.address={0,0,{},"p"};
    auto second=first;second.answers={"azul","verde"};
    second.previous_assessments.push_back(std::make_shared<const Block>(first));
    auto third=first;third.answers={"azul","amarillo"};
    auto middle=second;middle.previous_assessments.clear();
    third.previous_assessments={std::make_shared<const Block>(first),std::make_shared<const Block>(middle)};
    for(const auto& [answer,correct,reviewed,earned]:std::vector<std::tuple<std::string,bool,bool,bool>>{
            {"rojo",true,false,false},{"azul",true,false,true},{"amarillo",false,true,true},{"amarillo",false,false,false}}){
        state::StateData data;
        state::Response evidence;evidence.answer=answer;evidence.correct=correct;
        evidence.raw_json=R"({"incorrectAttempts":4,"unknownField":"guardado"})";
        if(reviewed)state::mark_response_reviewed(evidence,first);
        state::put_response(data,lesson,first,evidence);
        state::Draft draft;draft.source="borrador";draft.has_saved=true;
        state::put_draft(data,"prueba",draft);
        const auto untouched=state::encode(data);
        const auto direct=state::get_response(data,lesson,third);
        require(direct&&direct->correct==earned&&direct->answer==answer,"Direct upgrade misgraded the saved answer");
        auto staged=state::decode(untouched);
        (void)state::get_response(staged,lesson,second);
        auto reopened=state::decode(state::encode(staged));
        for(int i=0;i<2;++i){
            const auto restored=state::get_response(reopened,lesson,third);
            require(restored&&restored->correct==earned&&restored->answer==answer,"Staged upgrade or reopen changed the verdict");
        }
        require(state::encode(data)==untouched&&state::encode(reopened)==untouched,"Automatic checking changed the stored attempt or draft");
        state::Response retry;retry.answer="verde";retry.correct=true;
        state::put_response(staged,lesson,second,retry);
        const auto latest=state::get_response(staged,lesson,third);
        require(latest&&latest->answer=="verde"&&!latest->correct,"An intermediate attempt was replaced by older evidence");
        require(state::get_response(staged,lesson,first)->answer==answer,"An explicit new attempt overwrote the original receipt");
    }
    Block a;a.type=BlockType::multiple_choice;a.options={"norte","sur","este"};a.correct_index=1;
    auto b=a;b.options={"este","norte","sur"};b.correct_index=2;b.previous_assessments.push_back(std::make_shared<const Block>(a));
    state::StateData selection_state;state::Response choice;choice.selected=1;choice.correct=true;
    state::put_response(selection_state,lesson,a,choice);auto moved=state::get_response(selection_state,lesson,b);
    require(moved&&moved->selected==2&&moved->correct,"The selected option did not follow its content");
    b.correct_index=0;
    moved=state::get_response(selection_state,lesson,b);
    require(moved&&moved->selected==2&&!moved->correct,"An incompatible choice kept the historical verdict");
    b.options={"blanco","negro","rojo"};b.correct_index=1;
    moved=state::get_response(selection_state,lesson,b);
    require(moved&&moved->selected==-1&&!moved->correct,"Unrelated choices reused an ambiguous old index");

    const auto restored=[&](Block old,Block current,const state::Response& saved,bool accepted){
        state::StateData data;state::put_response(data,lesson,old,saved);
        const auto bytes=state::encode(data);
        current.previous_assessments.push_back(std::make_shared<const Block>(std::move(old)));
        const auto checked=state::get_response(data,lesson,current);
        require(checked&&checked->correct==accepted&&state::encode(data)==bytes,
            "A revised exercise changed historical data or ignored its current criterion");
        return *checked;
    };
    Block fill;fill.type=BlockType::fill_code;fill.answers={"1","uno"};fill.code="___";
    auto narrowed=fill;narrowed.answers={"uno"};
    state::Response text;text.correct=true;text.answer="1";
    restored(fill,narrowed,text,false);text.answer="uno";restored(fill,narrowed,text,true);
    Block order;order.type=BlockType::order_code;order.fragments={"A","B","C"};order.correct_order={1,2,0};
    auto reordered=order;reordered.fragments={"C","A","B"};reordered.correct_order={2,0,1};
    state::Response pieces;pieces.correct=true;pieces.order={1,2,0};
    require(restored(order,reordered,pieces,true).order==std::vector<std::int64_t>({2,0,1}),"Moved order fragments lost their identities");
    reordered.correct_order={1,2,0};restored(order,reordered,pieces,false);
    Block holes;holes.type=BlockType::inline_fill_code;holes.code_template="[] + []";holes.answers={"1","2"};
    auto revised_holes=holes;revised_holes.answer_alternatives={{"1","uno"},{"2","dos"}};
    state::Response inputs;inputs.correct=true;inputs.raw_json=R"({"answers":["1","2"]})";
    restored(holes,revised_holes,inputs,true);
    revised_holes.answers[1]="3";revised_holes.answer_alternatives[1]={"3","tres"};
    restored(holes,revised_holes,inputs,false);
    Block drag;drag.type=BlockType::drag_fill_code;drag.choices={"A","B","C"};drag.correct_order={2,0};
    auto moved_tiles=drag;moved_tiles.choices={"B","C","A"};moved_tiles.correct_order={1,2};
    state::Response slots;slots.correct=true;slots.raw_json=R"({"slots":[2,0]})";
    restored(drag,moved_tiles,slots,true);moved_tiles.correct_order={0,1};restored(drag,moved_tiles,slots,false);
}
}

int main(int argc,char** argv) {
    try {
        if(argc==3&&std::string_view(argv[1])=="--semantic-composition") {
            verify_semantic_composition(std::filesystem::path(argv[2]));
            return 0;
        }
        if(argc==3&&std::string_view(argv[1])=="--prose-history") {
            verify_prose_history(std::filesystem::path(argv[2]));
            return 0;
        }
        if(argc==3&&std::string_view(argv[1])=="--retirement-history") {
            const std::filesystem::path directory(argv[2]);
            verify_retirement_choice_pair(directory,"synthetic");
            verify_retirement_choice_pair(directory,"published");
            const auto manifest=JsonObject::Parse(winrt::to_hstring(
                read_file(directory/"manifest.json")));
            const auto rejected=manifest.GetNamedArray(L"rejected");
            require(rejected.Size()>0,"The retirement fixture has no protected-contract counterexamples");
            for(const auto& value:rejected) {
                const auto record=value.GetObject();
                const auto source=read_file(directory/winrt::to_string(record.GetNamedString(L"file")));
                const auto reason=winrt::to_string(record.GetNamedString(L"reason"));
                rejected_change(source,[](JsonObject) {},reason);
            }
            std::cout<<"PASS retirement choice: "<<rejected.Size()
                <<" authenticated-history counterexamples rejected by both Windows loaders\n";
            return 0;
        }
        require(argc==4,"Expected original, reviewed and synthetic unmarked-predecessor choice JSON paths");
        verify_published_answers();
        const auto original=load_lesson(std::filesystem::path(argv[1]),"es");
        const auto revised=load_lesson(std::filesystem::path(argv[2]),"es");
        require(original.id==revised.id&&original.locale=="es"&&
            revised.state_layout.version==2,
            "A generic editorial choice was attached to another lesson");
        constexpr std::string_view identity="block_0007_0002";
        const auto old_position=stable_block_position(original,identity);
        const auto position=stable_block_position(revised,identity);
        require(old_position&&position&&*position==*old_position&&
            position->page==7&&position->block==2,
            "The general review changed the original activity coordinates");
        const auto& before=original.pages[position->page].blocks[position->block];
        const auto& after=revised.pages[position->page].blocks[position->block];
        require(before.type==BlockType::multiple_choice&&
            after.type==BlockType::multiple_choice&&
            !before.choice_revision&&after.choice_revision&&
            after.correct_index==before.correct_index&&
            after.options.size()==before.options.size()&&
            after.options.at(0)!=before.options.at(0)&&
            after.options.at(1)==before.options.at(1)&&
            after.options.at(2)==before.options.at(2)&&
            after.question==before.question&&
            after.explanation==before.explanation&&
            after.review_feedback_options==before.review_feedback_options,
            "A general choice changed protected answers, feedback or ownership");
        require(after.choice_revision->original_options==before.options&&
            after.choice_revision->general_option_index==0&&
            after.choice_revision->original_correct_index==before.correct_index&&
            after.choice_revision->original_question==before.question&&
            evaluate_choice(after,0).correct&&!evaluate_choice(after,1).correct,
            "The reviewed option lost its original archived answer contract");
        const auto before_marker=before.text_semantics.find("/options/0");
        const auto after_marker=after.text_semantics.find("/options/0");
        require(before_marker!=before.text_semantics.end()&&
            after_marker!=after.text_semantics.end()&&
            before_marker->second.source==before.options.front()&&
            after_marker->second.source==after.options.front()&&
            before_marker->second.spans==after_marker->second.spans,
            "The editor lost its exact revised semantic source or inherited an old marker");
        // The same slot is retained. Historical data are not deleted or
        // overwritten by opening the new editorial representation.
        state::StateData saved;
        state::prepare_lesson_state(saved,original);
        state::Response response;
        response.selected=0;
        response.correct=true;
        response.raw_json=R"({"incorrectAttempts":3,"opaque":{"cursor":11}})";
        const auto legacy=exercise_key(original,before);
        state::put_response(saved,legacy,response);
        const auto old_state=state::encode(saved);
        const auto reopened=state::decode(old_state);
        require(state::encode(reopened)==old_state,
            "The general choice review erased a historical response on roundtrip");
        auto imported=reopened;
        state::prepare_lesson_state(imported,revised);
        require(state::string_value(imported,"learning_progress",legacy)==
                    state::string_value(saved,"learning_progress",legacy),
            "Importing the old response into the revised lesson erased its historical receipt");
        const auto revised_key=state::response_storage_key(revised,after);
        require(revised_key==legacy,
            "A wording-only revision moved the choice into a different storage slot");
        const auto preserved=state::get_response(imported,revised,after);
        require(preserved&&preserved->correct&&preserved->selected==0&&
            !preserved->historical_choice&&
            state::selected_choice_text(*preserved,after)==after.options[0]&&
            state::choice_correct_feedback(*preserved,after)==after.explanation,
            "A valid historical success was lost or displayed as an ungraded old answer");
        // The identical receipt can be reused only while the authenticated
        // current option representation is intact. A post-load mutation
        // must never borrow the valid earlier result.
        for(int mutation=0;mutation<2;++mutation) {
            auto altered=after;
            if(mutation==0)altered.options[0]+=" Falso";
            else altered.correct_index=1;
            bool refused=false;
            try {(void)state::get_response(imported,revised,altered);}
            catch(const std::runtime_error&) {refused=true;}
            require(refused,
                "An unauthenticated option change reused historical success");
        }
        require(state::string_value(imported,"learning_progress",legacy)==
                state::string_value(saved,"learning_progress",legacy),
            "Reading the revised answer rewrote the historical selection or attempts");

        // A reviewed incorrect choice is also compatible: its position and
        // feedback are unchanged. Preserve its original retry/review receipt.
        auto wrong=imported;
        state::Response incorrect;
        incorrect.selected=1;incorrect.correct=false;
        incorrect.raw_json=R"({"incorrectAttempts":4,"opaque":{"caret":7}})";
        state::mark_response_reviewed(incorrect,before);
        state::put_response(wrong,legacy,incorrect);
        const auto wrong_raw=state::string_value(wrong,"learning_progress",legacy);
        const auto restored_wrong=state::get_response(wrong,revised,after);
        require(restored_wrong&&!restored_wrong->correct&&
            restored_wrong->selected==1&&!restored_wrong->historical_choice&&
            state::response_reviewed(*restored_wrong,after)&&
            state::choice_incorrect_feedback(*restored_wrong,after)==
                incorrect_feedback(after,1)&&
            state::string_value(wrong,"learning_progress",legacy)==wrong_raw,
            "An editorial correction erased prior incorrect attempts or review");

        // The eight existing closed revisions must still distinguish old
        // answers from genuinely new response representations.
        auto closed=after;
        closed.choice_revision->general_option_index.reset();
        require(state::response_storage_key(revised,closed)!=legacy,
            "A response-changing closed revision incorrectly borrowed the old receipt");
        const auto closed_history=state::get_response(imported,revised,closed);
        require(closed_history&&closed_history->correct&&
            closed_history->historical_choice&&
            state::selected_choice_text(*closed_history,closed)==before.options[0],
            "An established response-changing revision lost its separate historical selection");

        const auto reviewed_file=read_file(std::filesystem::path(argv[2]));
        // The Python authoring helper refuses whitespace-only replacements.
        // Both Windows loaders must reject the same Unicode cases at the
        // option contract, not merely as an unrelated stale semantic hash.
        for(const wchar_t* blank : {L"\u00a0",L"\u0085",L"\u2003",L"\u202f",L"\u3000",L"\u00a0\t\u2003"}) {
            auto candidate=JsonObject::Parse(winrt::to_hstring(reviewed_file));
            candidate.GetNamedObject(L"stateLayout").GetNamedArray(L"choiceRevisions")
                .GetObjectAt(0).Insert(L"replacement",JsonValue::CreateStringValue(blank));
            // Keep the legacy authored marker internally consistent with the
            // forged replacement; otherwise an earlier SHA mismatch would
            // mask the nonblank-contract regression we intend to exercise.
            const auto digest=state::sha256(winrt::to_string(winrt::hstring(blank)));
            bool marker_updated=false;
            for(const auto& entry:candidate.GetNamedObject(L"textSemantics").GetNamedArray(L"fields")) {
                const auto field=entry.GetObject();
                if(field.GetNamedString(L"block")!=L"block_0007_0002"||
                        field.GetNamedString(L"path")!=L"/options/0")continue;
                require(!marker_updated,"The choice has duplicate authored option markers");
                field.Insert(L"sourceSha256",
                    JsonValue::CreateStringValue(winrt::to_hstring(digest)));
                marker_updated=true;
            }
            require(marker_updated,"The reviewed choice lost its authored option marker");
            const auto authored=winrt::to_string(candidate.Stringify());
            for(const bool progress : {false,true}) {
                std::string diagnostic;
                try {
                    if(progress) (void)parse_lesson_progress_metadata(authored,"es");
                    else (void)parse_lesson_json(authored,"es");
                } catch(const std::exception& error) { diagnostic=error.what(); }
                require(diagnostic.find("one nonblank option")!=std::string::npos,
                    "A Unicode-blank choice was accepted or rejected for an unrelated reason");
            }
        }
        // Exercise the NEW authoring contract against the actual Windows
        // full and metadata loaders. The existing published fixture remains
        // unchanged and retains its legacy five-field archive.
        auto explicit_root=JsonObject::Parse(winrt::to_hstring(reviewed_file));
        const auto revision=explicit_root.GetNamedObject(L"stateLayout")
            .GetNamedArray(L"choiceRevisions").GetObjectAt(0);
        const auto revised_text=revision.GetNamedString(L"replacement");
        const std::wstring_view revised_words(revised_text.c_str());
        constexpr std::wstring_view selected_words=L"condición";
        const auto start=revised_words.find(selected_words);
        require(start!=std::wstring_view::npos,
            "The real revised option lost its exact UTF-16 semantic selection");
        JsonObject semantic_span;
        semantic_span.Insert(L"start",JsonValue::CreateNumberValue(static_cast<double>(start)));
        semantic_span.Insert(L"end",JsonValue::CreateNumberValue(
            static_cast<double>(start+selected_words.size())));
        semantic_span.Insert(L"text",JsonValue::CreateStringValue(L"condición"));
        semantic_span.Insert(L"role",JsonValue::CreateStringValue(L"prose"));
        semantic_span.Insert(L"reading",JsonValue::CreateStringValue(L"natural"));
        auto fields=explicit_root.GetNamedObject(L"textSemantics").GetNamedArray(L"fields");
        bool updated=false;
        for(unsigned i=0;i<fields.Size();++i) {
            const auto field=fields.GetObjectAt(i);
            if(field.GetNamedString(L"block")!=L"block_0007_0002"||
                    field.GetNamedString(L"path")!=L"/options/0")continue;
            require(!updated&&field.GetNamedArray(L"spans").Size()==0,
                "The published legacy fixture unexpectedly has authored option spans");
            field.GetNamedArray(L"spans").Append(semantic_span);
            revision.Insert(L"semanticAfter",field);
            revision.Insert(L"semanticRootBefore",JsonValue::CreateBooleanValue(true));
            updated=true;
        }
        require(updated,"The real choice has no existing semantic owner");
        const auto explicit_bytes=winrt::to_string(explicit_root.Stringify());
        const auto explicitly_marked=parse_lesson_json(explicit_bytes,"es");
        const auto explicitly_metadata=parse_lesson_progress_metadata(explicit_bytes,"es");
        const auto marked_position=stable_block_position(explicitly_marked,identity);
        require(marked_position&&*marked_position==*position,
            "Explicit option semantics changed the published state address");
        const auto& marked=explicitly_marked.pages[position->page].blocks[position->block];
        const auto& marked_meta=explicitly_metadata.pages[position->page].blocks[position->block];
        const auto mark=marked.text_semantics.find("/options/0");
        require(mark!=marked.text_semantics.end()&&mark->second.spans.size()==1&&
                mark->second.source==marked.options.front()&&
                marked_meta.text_semantics==marked.text_semantics,
            "Windows lost explicit authored option text or its new UTF-16 range");
        auto marked_state=imported;
        state::prepare_lesson_state(marked_state,explicitly_marked);
        const auto marked_receipt=state::get_response(marked_state,explicitly_marked,marked);
        require(state::response_storage_key(explicitly_marked,marked)==legacy&&
                marked_receipt&&marked_receipt->correct&&marked_receipt->selected==0,
            "An explicitly revised text marker erased a valid historical answer");
        // A previously unmarked option may acquire a new technical/prose
        // descriptor. Its old reading must remain unmarked, while its proven
        // correct answer and visible new selection survive both loaders.
        // The fixture generator removed the predecessor marker BEFORE
        // authoring this synthetic variant, and validated its transition.
        // Never invent missing historical authoring by editing an archive
        // directly inside the Windows loader test.
        const auto unmarked_bytes=read_file(std::filesystem::path(argv[3]));
        const auto unmarked_lesson=parse_lesson_json(unmarked_bytes,"es");
        const auto unmarked_progress=parse_lesson_progress_metadata(unmarked_bytes,"es");
        const auto& unmarked_block=unmarked_lesson.pages[position->page].blocks[position->block];
        const auto& unmarked_meta=unmarked_progress.pages[position->page].blocks[position->block];
        const auto unmarked_marker=unmarked_block.text_semantics.find("/options/0");
        const auto unmarked_progress_marker=unmarked_meta.text_semantics.find("/options/0");
        require(unmarked_block.choice_revision&&
                unmarked_block.choice_revision->general_option_index==0&&
                !unmarked_block.choice_revision->original_option_text_semantics&&
                unmarked_marker!=unmarked_block.text_semantics.end()&&
                unmarked_marker->second.source==unmarked_block.options.front()&&
                unmarked_marker->second.spans.size()==1&&
                unmarked_marker->second.spans.front().text=="condición para aceptar la transición"&&
                unmarked_progress_marker!=unmarked_meta.text_semantics.end()&&
                unmarked_progress_marker->second==unmarked_marker->second&&
                unmarked_meta.choice_revision&&
                !unmarked_meta.choice_revision->original_option_text_semantics,
            "An originally unmarked option borrowed previous highlights or lost its own new selection");
        // The two independently authored variants intentionally select
        // different ranges. Comparing their entire maps would reject valid
        // data despite correct source ownership and read-only progress.
        require(mark->second.spans.front().text!=unmarked_marker->second.spans.front().text,
            "The independent QA cases no longer exercise distinct current UTF-16 selections");
        auto unmarked_state=imported;
        state::prepare_lesson_state(unmarked_state,unmarked_lesson);
        const auto unmarked_receipt=state::get_response(
            unmarked_state,unmarked_lesson,unmarked_block);
        require(state::response_storage_key(unmarked_lesson,unmarked_block)==legacy&&
                unmarked_receipt&&unmarked_receipt->correct&&
                unmarked_receipt->selected==0,
            "Adding semantic marks to an unmarked option invalidated old response credit");

        rejected_change(unmarked_bytes,[](JsonObject root) {
            root.GetNamedObject(L"stateLayout").GetNamedArray(L"choiceRevisions")
                .GetObjectAt(0).Remove(L"semanticRootBefore");
        },"An originally unmarked revision omitted its required root provenance");
        rejected_change(unmarked_bytes,[](JsonObject root) {
            root.GetNamedObject(L"stateLayout").GetNamedArray(L"choiceRevisions")
                .GetObjectAt(0).GetNamedObject(L"semanticAfter")
                .GetNamedArray(L"spans").Clear();
        },"A newly marked option silently changed its authenticated UTF-16 ranges");

        rejected_change(explicit_bytes,[](JsonObject root) {
            root.GetNamedObject(L"stateLayout").GetNamedArray(L"choiceRevisions")
                .GetObjectAt(0).GetNamedObject(L"semanticAfter")
                .Insert(L"sourceSha256",JsonValue::CreateStringValue(
                    L"0000000000000000000000000000000000000000000000000000000000000000"));
        },"A forged new semantic archive was accepted");
        rejected_change(explicit_bytes,[](JsonObject root) {
            root.GetNamedObject(L"stateLayout").GetNamedArray(L"choiceRevisions")
                .GetObjectAt(0).Insert(L"semanticRootBefore",
                    JsonValue::CreateBooleanValue(false));
        },"A false original semantic-root claim bypassed the previous marker");
        rejected_change(explicit_bytes,[](JsonObject root) {
            auto spans=root.GetNamedObject(L"textSemantics").GetNamedArray(L"fields");
            for(unsigned i=0;i<spans.Size();++i) {
                const auto field=spans.GetObjectAt(i);
                if(field.GetNamedString(L"block")==L"block_0007_0002"&&
                   field.GetNamedString(L"path")==L"/options/0")
                    field.GetNamedArray(L"spans").Clear();
            }
        },"An active option silently lost its archived new emphasis");
        rejected_change(reviewed_file,[](JsonObject root) {
            root.GetNamedArray(L"pages").GetObjectAt(7)
                .GetNamedArray(L"blocks").GetObjectAt(2)
                .GetNamedArray(L"options").SetAt(1,
                    JsonValue::CreateStringValue(L"Alternativa falsificada"));
        },"An unrelated option changed without review");
        rejected_change(reviewed_file,[](JsonObject root) {
            root.GetNamedArray(L"pages").GetObjectAt(7)
                .GetNamedArray(L"blocks").GetObjectAt(2).Insert(
                    L"correctIndex",JsonValue::CreateNumberValue(1));
        },"The correct choice index was changed");
        rejected_change(reviewed_file,[](JsonObject root) {
            root.GetNamedObject(L"stateLayout")
                .GetNamedArray(L"choiceRevisions").GetObjectAt(0).Insert(
                    L"replacement",JsonValue::CreateStringValue(L"Otro contrato"));
        },"A forged replacement option gained credit");
        rejected_change(reviewed_file,[](JsonObject root) {
            root.GetNamedObject(L"stateLayout")
                .GetNamedArray(L"choiceRevisions").GetObjectAt(0)
                .GetNamedObject(L"block").GetNamedArray(L"options").SetAt(
                    0,JsonValue::CreateStringValue(L"Origen falso"));
        },"A forged full previous block bypassed the response signature");
        rejected_change(reviewed_file,[](JsonObject root) {
            root.GetNamedObject(L"stateLayout")
                .GetNamedArray(L"choiceRevisions").GetObjectAt(0)
                .GetNamedObject(L"semanticBefore").Insert(L"sourceSha256",
                    JsonValue::CreateStringValue(L"0000000000000000000000000000000000000000000000000000000000000000"));
        },"A forged previous semantic SHA was accepted");
        rejected_change(reviewed_file,[](JsonObject root) {
            root.GetNamedObject(L"stateLayout")
                .GetNamedArray(L"choiceRevisions").GetObjectAt(0)
                .GetNamedObject(L"semanticBefore").GetNamedArray(L"spans")
                .Append(JsonObject::Parse(L"{\"start\":0,\"end\":2,\"text\":\"La\",\"role\":\"prose\"}"));
        },"A rewritten previous text span was accepted");
        rejected_change(reviewed_file,[](JsonObject root) {
            root.GetNamedObject(L"stateLayout")
                .GetNamedArray(L"choiceRevisions").GetObjectAt(0)
                .Remove(L"semanticBefore");
        },"The prior semantic archive was deleted");
        rejected_change(reviewed_file,[](JsonObject root) {
            root.GetNamedObject(L"stateLayout")
                .GetNamedArray(L"choiceRevisions").Clear();
        },"A reviewed option lost its previous history archive");
        rejected_change(reviewed_file,[](JsonObject root) {
            const auto descriptors=root.GetNamedObject(L"textSemantics")
                .GetNamedArray(L"fields");
            for(unsigned i=0;i<descriptors.Size();++i) {
                const auto descriptor=descriptors.GetObjectAt(i);
                if(descriptor.GetNamedString(L"block")==L"block_0007_0002"&&
                   descriptor.GetNamedString(L"path")==L"/options/0") {
                    descriptor.Insert(L"sourceSha256",
                        JsonValue::CreateStringValue(
                            L"3b045ec5f155cd6fbfb0fb089cbe0165ec05ad5cea96b07a6336ee4ccf23c8f0"));
                    break;
                }
            }
        },"A stale pre-review voice/text digest was accepted");
        std::cout<<"PASS general U9 choice review: unchanged addresses, answers, archive and rejected tampering\n";
        return 0;
    }catch(const std::exception& e) {
        std::cerr<<"FAIL general choice editorial: "<<e.what()<<'\n';
        return 1;
    }
}
