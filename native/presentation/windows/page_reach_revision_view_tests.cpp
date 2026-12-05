#include "presentation/windows/lesson_view.hpp"
#include "presentation/windows/catalog_view.hpp"
#include "presentation/windows/ui_language.hpp"
#include "platform/windows/catalog_loader.hpp"
#include "presentation/windows/rich_text.hpp"
#include "platform/windows/android_import.hpp"
#include "platform/windows/compiler_completion.hpp"
#include "platform/windows/content_loader.hpp"
#include "platform/windows/state_store.hpp"
#include "core/lesson.hpp"

#include <windows.h>
#include <commctrl.h>
#include <ole2.h>
#include <richedit.h>
#include <winrt/base.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace {
using namespace lgaed;
using namespace lgaed::curriculum;
using namespace lgaed::presentation;
constexpr std::string_view added_second="qa_added_paragraph_page_2";
constexpr std::string_view added_fifth="qa_added_paragraph_page_5";
constexpr std::string_view added_headings[]{
    "qa_added_heading_page_2_start", "qa_added_heading_page_2_middle", "qa_added_heading_page_3_start"};

void require(bool condition,std::string_view message) {
    if(!condition)throw std::runtime_error(std::string(message));
}
std::string read(const std::filesystem::path& path) {
    std::ifstream stream(path,std::ios::binary);
    require(static_cast<bool>(stream),"Cannot read the authenticated navigation fixture");
    return {std::istreambuf_iterator<char>(stream),std::istreambuf_iterator<char>()};
}
void pump() {
    MSG message{};
    while(PeekMessageW(&message,nullptr,0,0,PM_REMOVE)) {
        TranslateMessage(&message);DispatchMessageW(&message);
    }
}
HWND descendant(HWND parent,int id) {
    if(const auto result=GetDlgItem(parent,id))return result;
    for(auto child=GetWindow(parent,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT))
        if(const auto result=descendant(child,id))return result;
    return nullptr;
}
std::string text(HWND window) {
    return edit_text(window);
}
std::vector<std::string> coverage(const state::StateData& data,const Lesson& lesson,std::string_view kind) {
    const auto key="lesson_"+lesson.id+"_read_"+std::string(kind)+"_v2_es";
    const auto value=state::find(data,"learning_progress",key);
    require(value&&std::holds_alternative<std::vector<std::string>>(*value),"Missing authenticated reading coverage");
    return std::get<std::vector<std::string>>(*value);
}
bool covered(const state::StateData& data,const Lesson& lesson,std::string_view id) {
    const auto ids=coverage(data,lesson,"blocks");
    return std::ranges::find(ids,id)!=ids.end();
}
void preserve_history(const state::StateData& before,const state::StateData& after,const Lesson& lesson,
        bool allow_new_arrivals=false) {
    const auto base="lesson_"+lesson.id;
    for(const auto& [domain,entries]:before.preferences)for(const auto& [key,value]:entries) {
        // Only page/coverage bookkeeping and the appended addition registry
        // are allowed to change. Every response, attempt, draft and receipt
        // (including the real compiler's independent proofs) stays byte exact.
        if(domain=="native_windows"&&key.starts_with("scroll/"+lesson.id+"/"))continue;
        if(domain=="learning_progress"&&(key==base+"_page"||key==base+"_completed"||
                key==base+"_read_blocks_v2_es"||key==base+"_state_additions_v2_es"||
                (allow_new_arrivals&&key==base+"_read_pages_v2_es")))continue;
        const auto current=state::find(after,domain,key);
        require(current&&*current==value,"Navigation rewrote historical responses, attempts, drafts or preferences: "+domain+"/"+key);
    }
    if(allow_new_arrivals) {
        const auto old_pages=coverage(before,lesson,"pages"),new_pages=coverage(after,lesson,"pages");
        for(const auto& id:old_pages)require(std::ranges::find(new_pages,id)!=new_pages.end(),
            "Advancing after headings discarded a historical page arrival");
    }
    const auto old_blocks=coverage(before,lesson,"blocks"),new_blocks=coverage(after,lesson,"blocks");
    for(const auto& id:old_blocks)require(std::ranges::find(new_blocks,id)!=new_blocks.end(),
        "Replacing a note discarded its historical block coverage");
}

struct HiddenView {
    WindowsEnvironment environment;
    Lesson lesson;
    HWND host=nullptr,view=nullptr;
    unsigned finished=0;
    HiddenView(const std::filesystem::path& root,std::wstring_view variant,Lesson model)
        :environment(resolve_windows_environment({ProfileId::Codex,
            L"page-reach-"+std::to_wstring(GetCurrentProcessId())+L"-"+
                std::to_wstring(GetTickCount64())+L"-"+std::wstring(variant),false})),
         lesson(std::move(model)) {
        environment.paths=make_profile_paths(root,ProfileId::Codex,*environment.options.qa_instance);
        require(!std::filesystem::exists(environment.paths.root),"Navigation QA profile unexpectedly exists");
        initialize_profile_directories(environment.paths);
        host=CreateWindowExW(WS_EX_CONTROLPARENT|WS_EX_NOACTIVATE,L"STATIC",L"Hidden navigation revision QA",
            WS_OVERLAPPEDWINDOW,0,0,1100,850,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
        require(host!=nullptr,"Cannot create hidden navigation test host");
    }
    ~HiddenView() {
        if(view){(void)flush_lesson_view(view);DestroyWindow(view);}
        if(host)DestroyWindow(host);
    }
    void seed() {
        state::StateStore store(environment.paths.root);auto data=store.load();
        require(data.preferences.empty(),"A new navigation profile was not empty");
        data.preferences["native_windows"]["ui_language"]=std::string("es");
        data.preferences["qa_navigation_preserved"]["opaque"]=std::string("keep <&> \"bytes\"\n");
        store.save(data);
    }
    void open() {
        require(!view,"Navigation reader already open");
        LessonViewHooks hooks;hooks.lesson_completed=[this](HWND owner){
            require(owner==view,"The finish callback lost its owning reader");++finished;
        };
        view=create_lesson_view(host,environment,lesson,std::move(hooks));
        require(view!=nullptr,"Cannot create the authentic U3L5 reader");
        MoveWindow(view,0,0,1100,850,TRUE);pump();
        require(!IsWindowVisible(host),"Hidden navigation test activated a desktop window");
    }
    void close() {
        require(view&&flush_lesson_view(view),"Cannot save the navigation test profile");
        DestroyWindow(view);view=nullptr;pump();
    }
    void reopen() {close();open();}
    std::size_t page() const {return lesson_page_state(view).index;}
    HWND control(std::size_t block,int part) const {
        const auto result=descendant(view,1000+static_cast<int>(block)*100+part);
        require(result!=nullptr,"Missing real lesson control: "+std::to_string(block)+"/"+std::to_string(part));
        return result;
    }
    void click(std::size_t block,int part) {
        const auto item=control(block,part);require(IsWindowEnabled(item),"The required puzzle control is disabled");
        SendMessageW(item,BM_CLICK,0,0);pump();
    }
    void replace(HWND field,std::string_view value) {
        require(field&&IsWindowEnabled(field),"The required answer field is unavailable");
        const auto wide=winrt::to_hstring(value);CHARRANGE range{0,-1};
        SendMessageW(field,EM_EXSETSEL,0,reinterpret_cast<LPARAM>(&range));
        SendMessageW(field,EM_REPLACESEL,TRUE,reinterpret_cast<LPARAM>(wide.c_str()));pump();
        require(text(field)==value,"The real editor changed the supplied QA answer");
    }
    void solve_ordinary(std::size_t index,bool wrong_first) {
        const auto& block=lesson.pages.at(page()).blocks.at(index);
        if(block.type==BlockType::multiple_choice) {
            require(block.correct_index&&block.options.size()>1,"Missing U3L5 canonical choice");
            if(wrong_first) {
                click(index,20+static_cast<int>((*block.correct_index+1)%block.options.size())*2);click(index,3);
                const auto response=state::get_response(read_lesson_state(view),lesson,block);
                require(response&&!response->correct&&!lesson_page_state(view).can_next,
                    "An incorrect choice unlocked the next page");
            }
            click(index,20+static_cast<int>(*block.correct_index)*2);
        }else if(block.type==BlockType::inline_fill_code) {
            const auto editor=control(index,5);
            for(std::size_t hole=0;hole<block.answers.size();++hole)
                replace(GetDlgItem(editor,100+static_cast<int>(hole)),block.answers[hole]);
        }else {
            require((block.type==BlockType::fill_code||block.type==BlockType::output_prediction)&&!block.answers.empty(),
                "The authenticated U3L5 fixture acquired an unsupported puzzle");
            replace(control(index,2),block.answers.front());
        }
        const auto previous=page();click(index,3);
        const auto response=state::get_response(read_lesson_state(view),lesson,block);
        require(response&&response->correct&&page()==previous,
            "Solving the real U3L5 control failed or changed page unexpectedly: "+block.stable_id);
    }
    void solve_compiler(std::size_t index) {
        const auto& block=lesson.pages.at(page()).blocks.at(index);
        require(block.stable_id=="block_0003_0002"&&block.output_check&&block.output_check->cases.size()==1,
            "The required U3L5 compiler prerequisite changed");
        auto source=block.initial_code;
        constexpr std::string_view wrong="tiene_pase || tiene_invitacion && sala_abierta";
        const auto position=source.find(wrong);
        require(position!=std::string::npos&&source.find(wrong,position+wrong.size())==std::string::npos,
            "The pinned precedence-repair program changed");
        source.replace(position,wrong.size(),"(tiene_pase || tiene_invitacion) && sala_abierta");
        run_compiler(index,source);
    }
    void run_compiler(std::size_t index,std::string_view source) {
        const auto& block=lesson.pages.at(page()).blocks.at(index);
        require(block.type==BlockType::cpp_compiler&&block.output_check&&!block.output_check->cases.empty(),
            "The authentic compiler lost its required first case");
        replace(control(index,10),source);
        click(index,11);
        const auto deadline=GetTickCount64()+180000;
        do {
            pump();
            if(windows::compiler_puzzle_completed(read_lesson_state(view),lesson,block))break;
            if(IsWindowEnabled(control(index,11))&&text(control(index,14))!="Compilando…")break;
            MsgWaitForMultipleObjects(0,nullptr,FALSE,10,QS_ALLINPUT);
        }while(GetTickCount64()<deadline);
        require(windows::compiler_puzzle_completed(read_lesson_state(view),lesson,block),
            "The real MSVC first-case prerequisite failed: "+text(control(index,14)));
        require(windows::compiler_puzzle_case_count(read_lesson_state(view),lesson,block)==1,
            "The first required execution did not retain its own completion receipt");
    }
    state::StateData saved() {
        require(flush_lesson_view(view),"Cannot flush the navigation profile");
        state::StateStore reader(environment.paths.root);return reader.load();
    }
    void go(std::size_t destination) {
        require(navigate_lesson_view(view,destination),"A previously admitted page is unavailable: "+std::to_string(destination+1));
        pump();require(page()==destination,"Navigation opened a different page");
    }
};

bool ordinary(BlockType type) {
    return type==BlockType::multiple_choice||type==BlockType::output_prediction||
        type==BlockType::fill_code||type==BlockType::inline_fill_code;
}
struct HistoricalPrefix {
    state::StateData ready, pending_choice;
};
void traverse_new_profile(HiddenView& reader,HistoricalPrefix* prefix=nullptr) {
    reader.seed();reader.open();
    require(reader.lesson.pages.size()==6&&reader.page()==0,"A fresh profile did not start at page one");
    std::size_t ordinary_count=0,compiler_count=0;
    for(std::size_t page=0;page<5;++page) {
        require(reader.page()==page&&!navigate_lesson_view(reader.view,5)&&reader.page()==page,
            "A fresh profile skipped an unresolved page");
        for(std::size_t index=0;index<reader.lesson.pages[page].blocks.size();++index) {
            const auto& block=reader.lesson.pages[page].blocks[index];
            if(!ordinary(block.type)&&block.type!=BlockType::cpp_compiler)continue;
            require(!lesson_page_state(reader.view).can_next&&
                    !navigate_lesson_view(reader.view,page+1)&&reader.page()==page,
                "An unanswered ordinary/compiler puzzle stopped gating the next page");
            if(prefix&&page==3&&block.stable_id=="block_0003_0007") {
                require(block.type==BlockType::multiple_choice,"The partial-prefix gate lost its real choice");
                prefix->pending_choice=reader.saved();
                const auto response=state::get_response(prefix->pending_choice,reader.lesson,block);
                require(!response||!response->correct,"The negative prefix already solved its required choice");
            }
            if(block.type==BlockType::cpp_compiler) {reader.solve_compiler(index);++compiler_count;}
            else {reader.solve_ordinary(index,block.type==BlockType::multiple_choice&&page==0);++ordinary_count;}
        }
        require(lesson_page_state(reader.view).can_next,"A fully solved page did not admit its successor");
        if(prefix&&page==3)prefix->ready=reader.saved();
        const auto options=lesson_options_snapshot(reader.view);
        for(const auto available:options.available_pages)
            require(available<=page+1,"A fresh profile skipped unvisited theory after solving a puzzle");
        reader.go(page+1);
    }
    require(ordinary_count==10&&compiler_count==1,"The authentic U3L5 prerequisite inventory changed");
    const auto options=lesson_options_snapshot(reader.view);
    require(options.available_pages==std::vector<std::size_t>({0,1,2,3,4,5})&&
            options.finish_visible&&!options.finish_enabled,
        "The final page lost historical access or its unanswered puzzles no longer prevent finishing");
    const auto saved=reader.saved();
    require(state::current_page(saved,reader.lesson)==5&&state::all_pages_reached(saved,reader.lesson),
        "The authentic six-page traversal did not retain its final bookmark and arrivals");
}

void pending_revision(const state::StateData& data,const Lesson& lesson) {
    const auto snapshot=data;
    require(state::current_page(data,lesson)==5&&state::clamp_reachable_page(data,lesson,5)==5,
        "The revised lesson lost the sixth-page bookmark");
    for(std::size_t page=0;page<6;++page)
        require(state::can_reach_page(data,lesson,page),"Adding text locked a previously visited page");
    require(!covered(data,lesson,added_second)&&!covered(data,lesson,added_fifth)&&
            !state::all_pages_reached(data,lesson),
        "The added paragraphs borrowed old reading coverage");
    require(data==snapshot,"Querying historical access marked new text as read");
}
void verify_revised_reader(HiddenView& reader,const state::StateData& historical) {
    reader.open();
    for(int reopen=0;reopen<2;++reopen) {
        require(reader.page()==5&&lesson_options_snapshot(reader.view).available_pages==
                std::vector<std::size_t>({0,1,2,3,4,5}),
            "The real reader hid an earlier visited page after adding paragraphs");
        const auto current=reader.saved();pending_revision(current,reader.lesson);
        preserve_history(historical,current,reader.lesson);
        require(coverage(current,reader.lesson,"blocks")==coverage(historical,reader.lesson,"blocks"),
            "Reopening at page six credited unseen paragraphs");
        if(!reopen)reader.reopen();
    }
    reader.go(4);
    auto current_data=read_lesson_state(reader.view);
    require(covered(current_data,reader.lesson,added_fifth)&&!covered(current_data,reader.lesson,added_second),
        "Reviewing page five marked another page's new paragraph as read");
    const auto new_position=stable_block_position(reader.lesson,added_fifth);
    require(new_position.has_value(),"The new page-five paragraph is absent");
    const auto regions=lesson_reading_regions(reader.view);
    const auto& paragraph=reader.lesson.pages[new_position->page].blocks[new_position->block];
    require(std::ranges::any_of(regions,[&](const auto& region){
        return region.block_index==new_position->block&&region.source_text==paragraph.text&&region.target;
    }),"The newly accessible paragraph is missing from the actual reader");
    reader.go(1);
    current_data=read_lesson_state(reader.view);
    require(covered(current_data,reader.lesson,added_second)&&covered(current_data,reader.lesson,added_fifth)&&
            state::all_pages_reached(current_data,reader.lesson),
        "Revisiting both edited pages did not fill their actual reading coverage");
    reader.go(5);const auto saved=reader.saved();preserve_history(historical,saved,reader.lesson);
    reader.reopen();require(reader.page()==5,"Reopening after review lost the final bookmark");
}

void headings_pending(const state::StateData& data,const Lesson& lesson) {
    for(const auto identity:added_headings) {
        const auto position=stable_block_position(lesson,identity);
        require(position&&lesson.pages[position->page].blocks[position->block].type==BlockType::heading,
            "The three QA additions are not original new heading blocks");
        require(!covered(data,lesson,identity),"Unseen headings borrowed earlier page coverage");
    }
    require(!state::all_pages_reached(data,lesson),"A heading addition was silently credited as presented");
}
void verify_heading_prefix(const state::StateData& data,const Lesson& lesson) {
    const auto snapshot=data;
    const auto reach=state::page_reachability(data,lesson);
    require(reach.visited==std::vector<bool>({true,true,true,true,false,false})&&
            reach.reached==std::vector<bool>({true,false,false,true,false,false}),
        "The QA headings rewrote the authentic four-page arrival prefix or current coverage");
    require(state::current_page(data,lesson)==3&&state::clamp_reachable_page(data,lesson,3)==3&&
            state::can_reach_page(data,lesson,4)&&!state::can_reach_page(data,lesson,5),
        "Earlier headings blocked the first unvisited page or admitted a later unseen page");
    headings_pending(data,lesson);
    require(data==snapshot,"Inspecting pending headings changed persisted state");
}
void restore_native_profile(HiddenView& reader,const state::StateData& original) {
    const auto restored=state::decode(state::encode(original));
    require(restored==original,"Native restore changed the complete partial-prefix export");
    state::StateStore destination(reader.environment.paths.root);
    require(destination.load().preferences.empty(),"The heading restore target was not empty");
    destination.save(restored);
}
void heading_prefix_revision(const std::filesystem::path& profile_root,const Lesson& lesson,
        const Lesson& metadata,const HistoricalPrefix& prefix) {
    require(!prefix.ready.preferences.empty()&&!prefix.pending_choice.preferences.empty(),
        "The real initial traversal omitted its completed or unresolved four-page checkpoint");
    for(const auto* model:{&lesson,&metadata}) {
        auto restored=state::decode(state::encode(prefix.ready));state::prepare_lesson_state(restored,*model);
        verify_heading_prefix(restored,*model);preserve_history(prefix.ready,restored,*model);
    }
    // The unresolved state was captured through the actual page-four controls
    // after MSVC completed and before its final choice. No receipt is fabricated.
    HiddenView unresolved(profile_root,L"headings-pending-choice",lesson);
    restore_native_profile(unresolved,prefix.pending_choice);unresolved.open();
    for(int reopen=0;reopen<2;++reopen) {
        const auto current=unresolved.saved();verify_heading_prefix(current,lesson);
        preserve_history(prefix.pending_choice,current,lesson);
        require(unresolved.page()==3&&!lesson_page_state(unresolved.view).can_next&&
                !navigate_lesson_view(unresolved.view,4)&&unresolved.page()==3,
            "Allowing earlier headings bypassed the genuinely unanswered page-four puzzle");
        if(!reopen)unresolved.reopen();
    }
    unresolved.close();

    HiddenView reader(profile_root,L"headings-complete-prefix",lesson);
    restore_native_profile(reader,prefix.ready);reader.open();
    for(int reopen=0;reopen<2;++reopen) {
        const auto current=reader.saved();verify_heading_prefix(current,lesson);
        preserve_history(prefix.ready,current,lesson);
        require(reader.page()==3&&lesson_page_state(reader.view).can_next&&
                lesson_options_snapshot(reader.view).available_pages==std::vector<std::size_t>({0,1,2,3,4}),
            "The real reader could not continue from its completed historical prefix after new headings");
        if(!reopen)reader.reopen();
    }
    reader.go(4);
    require(state::page_reachability(read_lesson_state(reader.view),lesson).visited==
            std::vector<bool>({true,true,true,true,true,false}),
        "Opening page five credited an unvisited sixth page");
    headings_pending(read_lesson_state(reader.view),lesson);
    std::size_t solved=0;
    for(std::size_t index=0;index<lesson.pages[4].blocks.size();++index) {
        const auto& block=lesson.pages[4].blocks[index];
        require(block.type!=BlockType::cpp_compiler,"The pinned page-five fixture acquired a new compiler");
        if(!ordinary(block.type))continue;
        require(!lesson_page_state(reader.view).can_next&&!navigate_lesson_view(reader.view,5)&&reader.page()==4,
            "The newly admitted fifth page stopped requiring its own puzzles");
        reader.solve_ordinary(index,false);++solved;
    }
    require(solved==2&&lesson_page_state(reader.view).can_next,
        "Solving the two real page-five puzzles failed to admit page six");
    reader.go(5);
    const auto advanced=reader.saved();headings_pending(advanced,lesson);
    require(state::page_reachability(advanced,lesson).visited==std::vector<bool>(6,true)&&
            state::current_page(advanced,lesson)==5,
        "Forward navigation after headings failed to retain all six legitimate arrivals");
    preserve_history(prefix.ready,advanced,lesson,true);
    const auto options=lesson_options_snapshot(reader.view);
    require(options.finish_visible&&!options.finish_enabled,
        "Finalization stopped requiring the remaining real final-page puzzles");
    reader.close();

    HiddenView restored(profile_root,L"headings-native-restored",lesson);
    restore_native_profile(restored,advanced);restored.open();
    require(restored.page()==5&&lesson_options_snapshot(restored.view).available_pages==
            std::vector<std::size_t>({0,1,2,3,4,5}),
        "Native restore lost the new destination or an earlier historical page");
    const auto restored_data=restored.saved();headings_pending(restored_data,lesson);
    preserve_history(advanced,restored_data,lesson);
    require(coverage(restored_data,lesson,"blocks")==coverage(advanced,lesson,"blocks"),
        "Restoring at page six credited unseen page-two/page-three headings");
    restored.reopen();headings_pending(restored.saved(),lesson);
    restored.go(1);
    auto reviewed=read_lesson_state(restored.view);
    require(covered(reviewed,lesson,added_headings[0])&&covered(reviewed,lesson,added_headings[1])&&
            !covered(reviewed,lesson,added_headings[2])&&!state::all_pages_reached(reviewed,lesson),
        "Opening page two credited an unrelated heading on page three");
    for(const auto identity:{added_headings[0],added_headings[1]}) {
        const auto position=stable_block_position(lesson,identity);
        const auto regions=lesson_reading_regions(restored.view);
        require(position&&std::ranges::any_of(regions,[&](const auto& region){
            return region.block_index==position->block&&region.target&&
                region.source_text==lesson.pages[position->page].blocks[position->block].text;
        }),"An added QA heading is missing from the actual Windows reading regions");
    }
    restored.go(2);reviewed=read_lesson_state(restored.view);
    require(std::ranges::all_of(added_headings,[&](auto identity){return covered(reviewed,lesson,identity);})&&
            state::all_pages_reached(reviewed,lesson),
        "Reviewing pages two and three did not record exactly their current heading coverage");
    restored.go(5);const auto after_review=restored.saved();preserve_history(advanced,after_review,lesson);
    require(!lesson_options_snapshot(restored.view).finish_enabled,
        "Reviewing new headings incorrectly solved the outstanding final-page puzzles");
    restored.reopen();
    require(restored.page()==5&&state::all_pages_reached(restored.saved(),lesson)&&
            !lesson_options_snapshot(restored.view).finish_enabled,
        "Reopening after heading review lost coverage or bypassed final-page requirements");
    restored.close();
}

bool completed(const state::StateData& data,const Lesson& lesson) {
    const auto value=state::find(data,"learning_progress","lesson_"+lesson.id+"_completed");
    return value&&std::holds_alternative<bool>(*value)&&std::get<bool>(*value);
}
void require_finish_action(HiddenView& reader,bool expected) {
    const auto before=reader.saved();const auto callbacks=reader.finished;
    const auto options=lesson_options_snapshot(reader.view);
    require(options.finish_enabled==expected,"The Finish option disagrees with mandatory completion");
    if(reader.page()+1==reader.lesson.pages.size()) {
        const auto footer=descendant(reader.view,117);
        require(options.finish_visible&&footer&&(IsWindowEnabled(footer)!=FALSE)==expected,
            "The last-page Finish button disagrees with its real action");
    }
    require(invoke_lesson_option(reader.view,LessonOptionAction::finish)==expected,
        "The real Finish action accepted an incomplete lesson or rejected an eligible one");
    pump();const auto after=reader.saved();
    require(reader.finished==callbacks+(expected?1u:0u)&&completed(after,reader.lesson)==expected,
        "Finish lost its callback or persisted the wrong completed achievement");
    if(expected) {
        preserve_history(before,after,reader.lesson);
        require(coverage(before,reader.lesson,"blocks")==coverage(after,reader.lesson,"blocks"),
            "Finishing a lesson credited text that was never presented");
    }else require(after==before,"A rejected Finish action changed saved learning state");
}
void pending_finish_headings(const state::StateData& data,const Lesson& lesson,std::size_t expected_count) {
    std::size_t count=0;
    for(const auto& page:lesson.pages)for(const auto& block:page.blocks)
        if(block.stable_id.starts_with("qa_finish_heading_")) {
            ++count;require(block.type==BlockType::heading&&!covered(data,lesson,block.stable_id),
                "A new finish-regression heading borrowed historical reading coverage");
        }
    require(count==expected_count&&!state::all_pages_reached(data,lesson),
        "The finish regression lost its distinct pending reading");
}
struct FinishHistory {
    state::StateData complete,partial,pending_compiler,pending_choice;
};
FinishHistory traverse_u3l6(HiddenView& reader) {
    FinishHistory history;reader.seed();reader.open();
    require(reader.lesson.pages.size()==7&&reader.lesson.compiler_puzzles_required&&reader.page()==0,
        "The authenticated U3L6 finish fixture lost its original entry or required compilers");
    std::size_t puzzles=0,compilers=0;
    for(std::size_t page=0;page<reader.lesson.pages.size();++page) {
        require(reader.page()==page,"The real U3L6 traversal skipped a page");
        for(std::size_t index=0;index<reader.lesson.pages[page].blocks.size();++index) {
            const auto& block=reader.lesson.pages[page].blocks[index];
            if(block.type==BlockType::cpp_compiler) {
                if(page==6)history.pending_compiler=reader.saved();
                require(!lesson_options_snapshot(reader.view).finish_enabled,
                    "An unresolved authentic compiler enabled Finish");
                const auto reference=stable_block_position(reader.lesson,
                    page==3?"block_0003_0005":"block_0006_0006");
                require((page==3||page==6)&&reference&&reference->page==page&&
                        reader.lesson.pages[page].blocks[reference->block].type==BlockType::code,
                    "The U3L6 compiler lost its published solution reference");
                // Execute the exact published program through its own real
                // editor. Completion receipts are never synthesized.
                reader.run_compiler(index,reader.lesson.pages[page].blocks[reference->block].code);
                ++compilers;
            }else if(ordinary(block.type)) {
                reader.solve_ordinary(index,page==0);++puzzles;
            }
        }
        if(page==3)history.partial=reader.saved();
        if(page+1<reader.lesson.pages.size()) {
            require(lesson_page_state(reader.view).can_next,"Solved U3L6 activities did not admit the next page");
            reader.go(page+1);
        }
    }
    require(puzzles==11&&compilers==2&&state::all_pages_visited(reader.saved(),reader.lesson),
        "The authentic completion did not traverse all seven pages and eleven puzzles/two editors");
    require_finish_action(reader,true);history.complete=reader.saved();
    require(!history.partial.preferences.empty()&&!history.pending_compiler.preferences.empty(),
        "The authentic U3L6 traversal omitted a required negative checkpoint");
    // Invalidate one ordinary answer through its real Reset control after all
    // seven arrivals. This isolates the all-page exercise gate from page visits.
    reader.go(3);const auto choice=stable_block_position(reader.lesson,"block_0003_0007");
    require(choice&&choice->page==3,"The U3L6 reset checkpoint lost its ordinary puzzle");
    reader.click(choice->block,12);history.pending_choice=reader.saved();
    const auto answer=state::get_response(history.pending_choice,reader.lesson,
        reader.lesson.pages[choice->page].blocks[choice->block]);
    require(answer&&!answer->correct&&state::all_pages_visited(history.pending_choice,reader.lesson)&&
            !completed(history.pending_choice,reader.lesson),
        "Resetting an earlier real puzzle did not revoke mandatory completion");
    require_finish_action(reader,false);reader.close();return history;
}
std::filesystem::path mount_finish_source(const std::filesystem::path& profile_root,
        const std::filesystem::path& fixtures,std::wstring_view variant) {
    const auto root=profile_root/"page-reach-content"/
        (L"finish-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64())+L"-"+std::wstring(variant));
    require(!std::filesystem::exists(root),"The disposable finish content directory already exists");
    const auto course=root/"es/programming/cpp_fundamentals";
    const auto unit=course/"edition_es_1__expresiones_y_decisiones";
    std::filesystem::create_directories(unit);
    std::filesystem::copy_file(fixtures/"u3l6-course.json",course/"course_cpp_fundamentals.json");
    std::filesystem::copy_file(fixtures/"u3l6-unit.json",unit/"unit_edition_es_1__expresiones_y_decisiones.json");
    const auto path=unit/"lesson_validez_y_cortocircuito.json";
    std::filesystem::copy_file(fixtures/"u3l6-before.json",path);return path;
}
void verify_finish_revision(HiddenView& reader,const state::StateData& historical,
        std::size_t headings,bool eligible) {
    const auto current=reader.saved();
    require(reader.page()==6&&state::all_pages_visited(current,reader.lesson)&&
            completed(current,reader.lesson)==eligible,
        "A reading-only revision moved the final bookmark or changed mandatory completion");
    pending_finish_headings(current,reader.lesson,headings);preserve_history(historical,current,reader.lesson);
    require(coverage(current,reader.lesson,"blocks")==coverage(historical,reader.lesson,"blocks")&&
            coverage(current,reader.lesson,"pages")==coverage(historical,reader.lesson,"pages"),
        "Reload/reopen/restore changed authentic page arrivals or credited unseen headings");
    require_finish_action(reader,eligible);
    pending_finish_headings(reader.saved(),reader.lesson,headings);
}
void live_finish_revision(const std::filesystem::path& profile_root,const std::filesystem::path& fixtures,
        std::wstring_view name,std::string_view candidate,const state::StateData& historical,
        std::size_t headings,bool eligible) {
    const auto path=mount_finish_source(profile_root,fixtures,name);
    HiddenView reader(profile_root,name,windows::load_lesson(path));
    restore_native_profile(reader,historical);reader.open();
    require(reader.page()==6&&lesson_options_snapshot(reader.view).finish_enabled==eligible,
        "The authentic pre-revision bookmark or Finish state was not restored");
    const auto revision=lesson_page_state(reader.view).content_revision;
    std::filesystem::copy_file(fixtures/std::string(candidate),path,std::filesystem::copy_options::overwrite_existing);
    // Let the existing source timer observe a real changed file. No reload
    // message, private callback or replacement model is injected into the view.
    const auto deadline=GetTickCount64()+10000;
    while(lesson_page_state(reader.view).content_revision==revision&&GetTickCount64()<deadline) {
        pump();MsgWaitForMultipleObjects(0,nullptr,FALSE,10,QS_ALLINPUT);
    }
    require(lesson_page_state(reader.view).content_revision==revision+1,
        "The real source timer did not adopt the valid QA heading revision");
    reader.lesson=windows::load_lesson(path);
    verify_finish_revision(reader,historical,headings,eligible);
    reader.reopen();verify_finish_revision(reader,historical,headings,eligible);
    const auto revised=reader.saved();reader.close();
    HiddenView restored(profile_root,std::wstring(name)+L"-native",windows::load_lesson(path));
    restore_native_profile(restored,revised);restored.open();
    verify_finish_revision(restored,historical,headings,eligible);restored.close();
}
void finish_negative_profiles(const std::filesystem::path& profile_root,const Lesson& revised,
        const FinishHistory& history) {
    HiddenView ordinary_pending(profile_root,L"finish-ordinary-pending",revised);
    restore_native_profile(ordinary_pending,history.pending_choice);ordinary_pending.open();
    for(int reopen=0;reopen<2;++reopen) {
        const auto saved=ordinary_pending.saved();
        require(ordinary_pending.page()==3&&state::all_pages_visited(saved,revised)&&
                !lesson_page_state(ordinary_pending.view).can_next&&
                !navigate_lesson_view(ordinary_pending.view,6)&&ordinary_pending.page()==3,
            "Historical visits bypassed the reset earlier ordinary puzzle");
        pending_finish_headings(saved,revised,3);preserve_history(history.pending_choice,saved,revised);
        require_finish_action(ordinary_pending,false);
        if(!reopen)ordinary_pending.reopen();
    }
    ordinary_pending.close();
    HiddenView partial(profile_root,L"finish-partial-prefix",revised);
    restore_native_profile(partial,history.partial);partial.open();
    require(partial.page()==3&&!state::all_pages_visited(partial.saved(),revised)&&
            lesson_options_snapshot(partial.view).available_pages==std::vector<std::size_t>({0,1,2,3,4}),
        "A heading revision admitted unseen pages beyond the real four-page prefix");
    require_finish_action(partial,false);partial.go(4);
    require(!navigate_lesson_view(partial.view,6)&&partial.page()==4,
        "A partial U3L6 profile skipped the fifth page's unanswered puzzles");
    const auto advanced=partial.saved();pending_finish_headings(advanced,revised,3);
    preserve_history(history.partial,advanced,revised,true);
    partial.reopen();require(partial.page()==4&&!state::all_pages_visited(partial.saved(),revised),
        "Reopening a partial U3L6 profile invented final-page arrival");
    require_finish_action(partial,false);partial.close();
    HiddenView fresh(profile_root,L"finish-fresh",revised);fresh.seed();fresh.open();
    require(fresh.page()==0&&!navigate_lesson_view(fresh.view,6)&&fresh.page()==0&&
            !state::all_pages_visited(fresh.saved(),revised),
        "Fresh arrival after heading additions skipped mandatory pages");
    require_finish_action(fresh,false);fresh.close();
}
void reading_only_finish_revision(const std::filesystem::path& profile_root,const std::filesystem::path& fixtures) {
    HiddenView reader(profile_root,L"finish-reading-only",
        windows::parse_lesson_json(read(fixtures/"finish-theory-before.json"),"es"));
    reader.seed();reader.open();reader.go(1);require_finish_action(reader,true);
    const auto historical=reader.saved();reader.close();
    reader.lesson=windows::parse_lesson_json(read(fixtures/"finish-theory-after.json"),"es");reader.open();
    for(int reopen=0;reopen<2;++reopen) {
        const auto saved=reader.saved();
        require(reader.page()==1&&state::all_pages_visited(saved,reader.lesson)&&completed(saved,reader.lesson),
            "Flushing a reading-only lesson revoked its existing completed achievement");
        pending_finish_headings(saved,reader.lesson,1);preserve_history(historical,saved,reader.lesson);
        require(coverage(saved,reader.lesson,"blocks")==coverage(historical,reader.lesson,"blocks"),
            "Reading-only finalization fabricated coverage of a new heading");
        require_finish_action(reader,true);
        if(!reopen)reader.reopen();
    }
    reader.close();
}
void u3l6_finish_revision(const std::filesystem::path& profile_root,const std::filesystem::path& fixtures) {
    const auto original=windows::parse_lesson_json(read(fixtures/"u3l6-before.json"),"es");
    HiddenView reader(profile_root,L"finish-authentic",original);const auto history=traverse_u3l6(reader);
    live_finish_revision(profile_root,fixtures,L"finish-headings-23","u3l6-headings-23.json",history.complete,3,true);
    live_finish_revision(profile_root,fixtures,L"finish-heading-6","u3l6-heading-6.json",history.complete,1,true);
    live_finish_revision(profile_root,fixtures,L"finish-editor-pending","u3l6-headings-23.json",history.pending_compiler,3,false);
    finish_negative_profiles(profile_root,
        windows::parse_lesson_json(read(fixtures/"u3l6-headings-23.json"),"es"),history);
    reading_only_finish_revision(profile_root,fixtures);
}

constexpr std::string_view recovery_lesson_id =
    "cpp_fundamentals__edition_es_1__expresiones_y_decisiones__construir_decisiones_desde_un_problema";
const CatalogLocation recovery_unit{"es", "programming", "cpp_fundamentals",
    "cpp_fundamentals__edition_es_1__expresiones_y_decisiones"};

CatalogEntry recovery_entry(const std::filesystem::path& content) {
    const auto entry = windows::active_catalog_lesson(content, recovery_unit, recovery_lesson_id);
    require(entry && entry->number == 8, "The recovery fixture does not publish U3L8 at its original catalog location");
    return *entry;
}

void open_lesson_card(HiddenView& reader, const std::filesystem::path& content,
        const CatalogLocation& unit, const CatalogEntry& entry, const CatalogProgress& expected) {
    const auto catalog = create_catalog_view(reader.host, reader.environment, content,
        [&](const std::filesystem::path& path) {
            require(path == entry.asset, "The catalog action opened a different lesson");
            reader.lesson = windows::load_published_lesson(content, path, entry.asset_locale);
            reader.open();
        });
    MoveWindow(catalog, 0, 0, 1100, 850, TRUE);
    navigate_catalog(catalog, unit);
    const auto list = GetDlgItem(catalog, 4105);
    const auto row = static_cast<WPARAM>(entry.number - 1);
    const auto length = SendMessageW(list, LB_GETTEXTLEN, row, 0);
    require(list && length != LB_ERR, "Cannot read the published lesson card");
    std::wstring caption(static_cast<std::size_t>(length) + 1, L'\0');
    require(SendMessageW(list, LB_GETTEXT, row, reinterpret_cast<LPARAM>(caption.data())) != LB_ERR,
        "Cannot read published catalog progress");
    // An empty hosted profile uses the Windows interface language, even
    // though the selected course content is Spanish.
    const auto ui = interface_language(state::StateStore(reader.environment.paths.root).load());
    const auto separator = ui == "fr" ? L" sur " : (ui == "en" ? L" of " : L" de ");
    const bool single = expected.total == 1;
    const auto noun = ui == "fr" ? (single ? L" page terminée" : L" pages terminées") :
        (ui == "en" ? (single ? L" page completed" : L" pages completed") :
                      (single ? L" página completada" : L" páginas completadas"));
    const auto metric = std::to_wstring(expected.completed) + separator + std::to_wstring(expected.total) + noun;
    require(caption.find(metric) != std::wstring::npos,
        "The lesson card lost its completed-page count: " + winrt::to_string(caption.c_str()));
    require(SendMessageW(list, LB_SETCURSEL, row, 0) == static_cast<LRESULT>(row),
        "Cannot select the indexed lesson");
    SendMessageW(list, WM_KEYDOWN, VK_RETURN, 1);
    pump();
    DestroyWindow(catalog);
    require(reader.view && lesson_page_state(reader.view).lesson_id == entry.id,
        "Activating the actual catalog card did not open the recovered lesson");
}

void open_recovery_from_catalog(HiddenView& reader, const std::filesystem::path& content,
        std::size_t completed_pages) {
    open_lesson_card(reader, content, recovery_unit, recovery_entry(content), {completed_pages, 6});
}

void reopen_published_lesson(const std::filesystem::path& archive, const std::filesystem::path& content) {
    const auto previous = windows::parse_lesson_json(read(archive), "es");
    const std::string retired_table = "u4l2_tabla_de_paneles";
    const auto table = stable_block_position(previous, retired_table);
    require(table && table->page > 0, "The archived table is missing from its published page");
    HiddenView reader(L"C:/LGAED-QA", L"catalog-reopen", previous);
    reader.seed();
    reader.open();
    const Block* answered = nullptr;
    for (std::size_t page = 0; page < table->page; ++page) {
        const auto& blocks = previous.pages.at(page).blocks;
        for (std::size_t i = 0; i < blocks.size(); ++i) {
            if (!ordinary(blocks[i].type)) continue;
            reader.solve_ordinary(i, false);
            if (!answered) answered = &blocks[i];
        }
        reader.go(page + 1);
    }
    const auto historical = reader.saved();
    require(answered && covered(historical, previous, retired_table),
        "The published predecessor did not save a learner answer and the now retired table");
    const auto receipt = state::get_response(historical, previous, *answered);
    require(receipt && receipt->correct, "The archived lesson did not persist its actual answer");
    reader.close();

    // Follow publication identities, so changing a title, table, or ordinal cannot select another card.
    const CatalogLocation saved{"es", "programming", "cpp_fundamentals",
        "cpp_fundamentals__edition_es_1__repeticion_y_terminacion", previous.id};
    const auto destination = windows::authored_lesson_destination(content, saved, historical).value_or(saved);
    const auto unit = windows::recover_catalog_location(content, catalog_parent(destination));
    const auto entry = windows::active_catalog_lesson(content, unit, destination.lesson);
    require(entry.has_value(), "The catalog did not resolve the saved active lesson");
    const auto current = windows::load_published_lesson(content, entry->asset, entry->asset_locale);
    const auto new_block = std::ranges::find_if(current.state_layout.additions, [&](const auto& addition) {
        const auto& prior = previous.state_layout.additions;
        return std::ranges::none_of(prior, [&](const auto& older) { return older.id == addition.id; }) &&
            stable_block_position(current, addition.id).has_value();
    });
    require(new_block != current.state_layout.additions.end(), "The active publication has no new live block");
    const std::string unknown = "qa_unmapped_historical_reading";
    const auto base = "lesson_" + previous.id;
    const auto archived_key = base + "_unmapped_read_blocks_v2_es";
    const auto historic_reads = coverage(historical, previous, "blocks");
    const auto check_recovery = [&](const state::StateData& data, const std::string& phase) {
        const auto* value = state::find(data, "learning_progress", archived_key);
        const auto* ids = value ? std::get_if<std::vector<std::string>>(value) : nullptr;
        require(ids && std::ranges::count(*ids, unknown) == 1 && std::ranges::count(*ids, new_block->id) == 1,
            phase + ": missing or duplicate unmapped reading evidence");
        const auto active = coverage(data, current, "blocks");
        require(std::ranges::find(active, unknown) == active.end(), phase + ": foreign block received reading credit");
        for (const auto& id : historic_reads)
            require(std::ranges::find(active, id) != active.end(), phase + ": lost historical reading of " + id);
        const auto restored = state::get_response(data, previous, *answered);
        require(restored && restored->correct && restored->answer == receipt->answer &&
                restored->selected == receipt->selected && restored->raw_json == receipt->raw_json,
            phase + ": changed a previously earned answer");
    };
    {
        // Emulate orphaned read IDs in a real old profile. The addition manifest,
        // answers, page visits and historical retirement receipts remain authentic.
        state::StateStore store(reader.environment.paths.root);
        auto mixed = store.load();
        auto& blocks = std::get<std::vector<std::string>>(
            mixed.preferences.at("learning_progress").at(base + "_read_blocks_v2_es"));
        blocks.push_back(unknown);
        blocks.push_back(new_block->id);
        auto projected = mixed;
        state::prepare_lesson_state(projected, current);
        check_recovery(projected, "State preparation before opening the catalog");
        require(!covered(projected, current, new_block->id),
            "The catalog projection credited the new block before the student visited it");
        auto foreign = mixed;
        auto& manifest = foreign.preferences.at("learning_progress").at(base + "_state_additions_v2_es");
        using namespace winrt::Windows::Data::Json;
        auto rows = JsonArray::Parse(winrt::to_hstring(std::get<std::string>(manifest)));
        rows.GetAt(0).GetArray().SetAt(1, JsonValue::CreateStringValue(std::wstring(64, L'0')));
        manifest = winrt::to_string(rows.Stringify());
        const auto before_rejection = foreign;
        bool rejected = false;
        try { state::prepare_lesson_state(foreign, current); }
        catch (const std::exception&) { rejected = true; }
        require(rejected && foreign == before_rejection, "A foreign addition manifest was accepted or partially migrated");
        store.save(mixed);
    }
    for (unsigned reopening = 0; reopening < 2; ++reopening) {
        state::StateStore store(reader.environment.paths.root);
        const auto before = store.load();
        const auto progress = windows::catalog_entry_progress(content, unit, *entry, before);
        require(progress.total == current.pages.size() && progress.total > 0 && progress.completed > 0,
            "The catalog cannot measure the active lesson with historical reading evidence");
        require(store.load() == before, "Calculating the lesson card rewrote the saved profile");
        open_lesson_card(reader, content, unit, *entry, progress);
        require(lesson_page_state(reader.view).page_id == previous.pages.at(table->page).stable_id,
            "Opening the active lesson lost the saved page containing the retired table");
        const auto pass = std::to_string(reopening + 1);
        check_recovery(read_lesson_state(reader.view), "Mounted lesson, open " + pass);
        reader.close();
        check_recovery(store.load(), "Profile on disk after closing without edits, open " + pass);
    }
    // Reproduce the exact 71-row manifest from the student's Work diagnostic,
    // over a genuine historical learner profile. The provisional local
    // heading is not in the published JSON or in Git history.
    {
        using namespace winrt::Windows::Data::Json;
        constexpr unsigned collision = 70;
        const std::string previous_id = "u4l2_salida_segun_el_ultimo_panel";
        const std::string replacement_id = "u4l2_comparacion_de_paneles";
        const auto manifest_key = base + "_state_additions_v2_es";
        const auto reads_key = base + "_read_blocks_v2_es";
        auto expected = historical;
        state::prepare_lesson_state(expected, current);
        const auto accepted_manifest = state::string_value(expected, "learning_progress", manifest_key);
        const auto rows = JsonArray::Parse(winrt::to_hstring(accepted_manifest));
        require(rows.Size() > collision &&
                rows.GetArrayAt(collision).GetStringAt(0) == winrt::to_hstring(replacement_id),
            "The historical replacement contract is absent from the current lesson");
        JsonArray old_rows;
        for (unsigned i = 0; i <= collision; ++i) old_rows.Append(rows.GetAt(i));
        auto old_row = JsonArray::Parse(rows.GetAt(collision).Stringify());
        old_row.SetAt(0, JsonValue::CreateStringValue(winrt::to_hstring(previous_id)));
        old_row.SetAt(1, JsonValue::CreateStringValue(L"a30d0555835b703d0dd5a90aabb0134813afd11904b5364f69f03b01695f6d7a"));
        old_rows.SetAt(collision, old_row);
        auto conflicting = historical;
        auto& prefs = conflicting.preferences.at("learning_progress");
        prefs[manifest_key] = winrt::to_string(old_rows.Stringify());
        auto& read_ids = std::get<std::vector<std::string>>(prefs.at(reads_key));
        read_ids.push_back(previous_id);
        // Even a stray receipt naming the new ID is not proof that the
        // locally authored predecessor actually contained that new block.
        read_ids.push_back(replacement_id);
        auto& expected_prefs = expected.preferences.at("learning_progress");
        if (!expected_prefs.contains(archived_key))
            expected_prefs[archived_key] = std::vector<std::string>{};
        auto& expected_archive = std::get<std::vector<std::string>>(expected_prefs.at(archived_key));
        for (const auto& id : {previous_id, replacement_id})
            if (std::ranges::find(expected_archive, id) == expected_archive.end()) expected_archive.push_back(id);
        const auto metadata = windows::load_lesson_progress_metadata(entry->asset, entry->asset_locale);
        for (const auto* model : {&current, &metadata}) {
            auto projected = state::decode(state::encode(conflicting));
            state::prepare_lesson_state(projected, *model);
            require(projected == expected && !covered(projected, *model, replacement_id),
                "Replacing the provisional heading lost unrelated state or granted the new table reading credit");
            state::prepare_lesson_state(projected, *model);
            require(projected == expected, "A second preparation changed the recovered profile");
            // Independently alter the old ID, digest, both coordinates,
            // progress owner, or any earlier row. None is an approved repair.
            for (unsigned mutation = 0; mutation < 6; ++mutation) {
                auto invalid_rows = JsonArray::Parse(winrt::to_hstring(
                    state::string_value(conflicting, "learning_progress", manifest_key)));
                auto row = invalid_rows.GetArrayAt(mutation == 5 ? 0 : collision);
                switch (mutation) {
                    case 0: row.SetAt(0, JsonValue::CreateStringValue(L"qa_foreign_heading")); break;
                    case 1: row.SetAt(1, JsonValue::CreateStringValue(std::wstring(64, L'0'))); break;
                    case 2: row.SetAt(2, JsonValue::CreateNumberValue(99)); break;
                    case 3: row.SetAt(3, JsonValue::CreateNumberValue(99)); break;
                    case 4: row.SetAt(4, JsonValue::CreateStringValue(L"page_0001")); break;
                    case 5: row.SetAt(1, JsonValue::CreateStringValue(std::wstring(64, L'0'))); break;
                }
                auto invalid = conflicting;
                invalid.preferences.at("learning_progress")[manifest_key] = winrt::to_string(invalid_rows.Stringify());
                const auto snapshot = invalid;
                bool rejected = false;
                try { state::prepare_lesson_state(invalid, *model); }
                catch (const std::exception& error) {
                    rejected = std::string_view(error.what()).find("Cambio la propiedad de una actividad nueva") != std::string_view::npos;
                }
                require(rejected && invalid == snapshot, "An unapproved replacement was accepted or mutated state");
            }
        }
        HiddenView recovered(L"C:/LGAED-QA", L"local-reading-replacement", current);
        restore_native_profile(recovered, conflicting);
        state::StateStore disk(recovered.environment.paths.root);
        for (unsigned reopening = 0; reopening < 2; ++reopening) {
            const auto before = disk.load();
            const auto progress = windows::catalog_entry_progress(content, unit, *entry, before);
            require(disk.load() == before && progress.total == current.pages.size() && progress.completed > 0,
                "The catalog cannot project the approved local reading replacement without modifying the file");
            open_lesson_card(recovered, content, unit, *entry, progress);
            require(lesson_page_state(recovered.view).page_id == previous.pages.at(table->page).stable_id,
                "Recovering the local replacement lost the previously selected page");
            recovered.close();
            const auto after = disk.load();
            require(state::string_value(after, "learning_progress", manifest_key) == accepted_manifest,
                "Closing without edits failed to save the accepted same-length manifest");
            preserve_history(expected, after, current, true);
            require(!covered(after, current, previous_id),
                "The superseded local heading became active reading evidence");
        }
        std::cout << "PASS U4L2 local heading replacement: exact reported conflict, six rejected mutations, "
                     "metadata and full loader, preserved state and two catalog reopens.\n";
    }
    HiddenView untouched(L"C:/LGAED-QA", L"catalog-untouched", current);
    state::StateStore unused_profile(untouched.environment.paths.root);
    auto navigation = unused_profile.load();
    navigation.preferences["native_windows"]["navigation/lesson"] = current.id;
    require(state::can_import_android_profile(navigation), "The untouched QA profile must be eligible for import");
    unused_profile.save(navigation);
    untouched.open();
    untouched.close();
    const auto after = unused_profile.load();
    require(after == navigation && state::can_import_android_profile(after),
        "Opening and closing a first lesson without edits changed an importable profile");
    std::cout << "PASS published catalog: retired table read in the previous lesson; "
                 "card progress, Enter, saved page and answer on two opens.\n";
}

state::StateData complete_recovery_source(const std::filesystem::path& root, const Lesson& published) {
    HiddenView reader(root, L"code-recovery-source", published);
    reader.seed();
    {
        state::StateStore store(reader.environment.paths.root);
        auto data = store.load();
        constexpr std::string_view other_course_lesson =
            "cpp_language_memory_oop__almacenamiento_dinamico_y_propiedad__crear_y_liberar_arrays_dinamicos";
        state::set_saved_page(data, other_course_lesson, 2);
        data.preferences["learning_progress"]["lesson_" + std::string(other_course_lesson) + "_started"] = true;
        store.save(data);
    }
    reader.open();
    std::size_t ordinary_solved = 0, compilers_solved = 0;
    for (std::size_t page = 0; page < reader.lesson.pages.size(); ++page) {
        require(reader.page() == page, "The published U3L8 reader skipped a page");
        const auto& blocks = reader.lesson.pages[page].blocks;
        for (std::size_t i = 0; i < blocks.size(); ++i) {
            const auto& block = blocks[i];
            if (ordinary(block.type)) {
                reader.solve_ordinary(i, ordinary_solved == 0);
                ++ordinary_solved;
            } else if (block.type == BlockType::cpp_compiler) {
                const auto ref = stable_block_position(reader.lesson, page == 2 ? "block_0002_0006" : "block_0005_0010");
                require((page == 2 || page == 5) && ref && ref->page == page &&
                        blocks[ref->block].type == BlockType::code,
                    "A U3L8 editor lost its authentic reference solution");
                reader.run_compiler(i, blocks[ref->block].code);
                ++compilers_solved;
            }
        }
        if (page + 1 < reader.lesson.pages.size()) reader.go(page + 1);
    }
    require(ordinary_solved == 11 && compilers_solved == 2, "The published U3L8 prerequisites changed");
    require_finish_action(reader, true);
    // Leave an unsubmitted draft after earning its own completion. Both the
    // distinct draft and the original receipt must survive manifest recovery.
    const auto editor = stable_block_position(reader.lesson, "block_0005_0002");
    require(editor && editor->page == 5, "Cannot locate the final U3L8 editor");
    const auto& block = reader.lesson.pages[5].blocks[editor->block];
    const std::string draft = block.initial_code + "// Borrador guardado de la prueba.\n";
    reader.replace(reader.control(editor->block, 10), draft);
    reader.go(4);
    const auto result = reader.saved();
    const auto saved_draft = state::get_draft(result, draft_key("programming", reader.lesson, block),
        block.initial_code, block.standard_input.value_or(""));
    require(saved_draft.has_saved && saved_draft.source == draft &&
            windows::compiler_puzzle_completed(result, reader.lesson, block) && completed(result, reader.lesson) &&
            state::all_pages_reached(result, reader.lesson) && state::current_page(result, reader.lesson) == 4,
        "The source profile needs six completed pages, both a distinct draft and an earned receipt, and page five selected");
    reader.close();
    return result;
}

std::string initial_additions(const Lesson& lesson) {
    state::StateData fresh;
    state::prepare_lesson_state(fresh, lesson);
    return state::string_value(fresh, "learning_progress", "lesson_" + lesson.id + "_state_additions_v2_es");
}

void check_recovery_preservation(const state::StateData& original, const state::StateData& current, const Lesson& lesson) {
    preserve_history(original, current, lesson);
    const auto key = "lesson_" + lesson.id + "_state_additions_v2_es";
    require(state::string_value(original, "learning_progress", key) == state::string_value(current, "learning_progress", key) &&
            coverage(original, lesson, "pages") == coverage(current, lesson, "pages") &&
            coverage(original, lesson, "blocks") == coverage(current, lesson, "blocks") && completed(current, lesson),
        "Recovering U3L8 rewrote its saved manifest, page/block coverage or achievement");
}

void run_recovered_profile(const std::filesystem::path& root, const std::filesystem::path& content,
        const Lesson& repaired, const Lesson& metadata, const state::StateData& historical,
        std::wstring_view variant) {
    for (const auto* model : {&repaired, &metadata}) {
        auto copy = state::decode(state::encode(historical));
        state::prepare_lesson_state(copy, *model);
        require(copy == historical, "Inspecting a valid U3L8 manifest changed persisted student data");
    }
    const auto entry = recovery_entry(content);
    const auto progress = windows::catalog_entry_progress(content, recovery_unit, entry, historical);
    require(progress.completed == 6 && progress.total == 6 && !progress.pending_validation,
        "The recovered catalog cannot calculate all six completed U3L8 pages");
    HiddenView reader(root, variant, repaired);
    restore_native_profile(reader, historical);
    open_recovery_from_catalog(reader, content, 6);
    const std::vector<std::size_t> all_pages{0, 1, 2, 3, 4, 5};
    require(reader.page() == 4 && lesson_options_snapshot(reader.view).available_pages == all_pages,
        "Opening the recovered lesson lost page five or one of the six prior visits");
    for (const auto page : all_pages) reader.go(page);
    require(lesson_options_snapshot(reader.view).finish_enabled, "The recovered achievements no longer admit Finalizar");
    reader.close();

    state::StateStore disk(reader.environment.paths.root);
    const auto advanced = disk.load();
    require(state::current_page(advanced, reader.lesson) == 5, "The recovered reader did not save the new sixth-page bookmark");
    check_recovery_preservation(historical, advanced, reader.lesson);
    open_recovery_from_catalog(reader, content, 6);
    require(reader.page() == 5 && lesson_options_snapshot(reader.view).available_pages == all_pages &&
            lesson_options_snapshot(reader.view).finish_enabled, "Reopening from the catalog lost the new bookmark or completion");
    check_recovery_preservation(historical, reader.saved(), reader.lesson);
    reader.close();
}

void reading_code_recovery(const std::filesystem::path& fixtures) {
    const std::filesystem::path root(L"C:/LGAED-QA");
    const auto published = windows::load_lesson(recovery_entry(fixtures / "published").asset);
    const auto original = windows::load_lesson(recovery_entry(fixtures / "original").asset);
    const auto fixed_root = fixtures / "repaired";
    const auto fixed_entry = recovery_entry(fixed_root);
    const auto repaired = windows::load_lesson(fixed_entry.asset);
    const auto metadata = windows::load_lesson_progress_metadata(fixed_entry.asset);
    require(published.id == original.id && original.id == repaired.id && metadata.id == repaired.id &&
            repaired.pages.size() == 6 && published.state_layout.additions.size() == 43,
        "The recovered course edition lost the authentic U3L8 owner, six pages or 43 additions");

    const auto current_manifest = initial_additions(published), old_manifest = initial_additions(original);
    require(current_manifest != old_manifest && initial_additions(repaired) == old_manifest,
        "The repaired active code does not use the independently reconstructed manifest");
    const auto key = "lesson_" + repaired.id + "_state_additions_v2_es";
    const auto published_state = complete_recovery_source(root, published);
    require(state::string_value(published_state, "learning_progress", key) == current_manifest,
        "The real Windows traversal failed to retain the published manifest");
    auto original_state = published_state;
    original_state.preferences["learning_progress"][key] = old_manifest;

    const auto rejected = [](auto action, std::string_view message,
            std::string_view reason = "Cambio la propiedad de una actividad nueva") {
        try {
            action();
        } catch (const std::exception& error) {
            require(std::string_view(error.what()).find(reason) != std::string_view::npos,
                std::string("Unexpected failure during recovery QA: ") + error.what());
            return;
        }
        throw std::runtime_error(std::string(message));
    };
    // Mutate only the supplied proof in the exact physical asset. Every
    // other JSON byte, including its many unrelated historical proofs, stays
    // intact. The same invalid evidence must fail both loading paths.
    const auto valid_bytes = read(fixed_entry.asset);
    const auto proof = valid_bytes.find("\"readingCodeRecoveries\"");
    const auto published_block = valid_bytes.find("\"publishedBlock\"", proof);
    const auto instruction = valid_bytes.find("return 0;", published_block);
    require(proof != std::string::npos && published_block != std::string::npos &&
            instruction != std::string::npos, "Cannot locate the physical U3L8 recovery evidence");
    auto wrong_proof = valid_bytes;
    wrong_proof.replace(instruction, sizeof("return 0;") - 1, "return 1;");
    rejected([&] { (void)windows::parse_lesson_json(wrong_proof, "es"); },
        "The full loader accepted altered historical code", "both exact versions of the reading example");
    rejected([&] { (void)windows::parse_lesson_progress_metadata(wrong_proof, "es"); },
        "The progress loader accepted altered historical code", "both exact versions of the reading example");
    const auto published_entry = recovery_entry(fixtures / "published");
    const auto baseline = windows::catalog_entry_progress(fixtures / "published", recovery_unit, published_entry, published_state);
    require(baseline.completed == 6, "The published catalog should accept its own completed profile");
    rejected([&] { (void)windows::catalog_entry_progress(fixtures / "published", recovery_unit, published_entry, original_state); },
        "The unmodified catalog failed to reproduce the historical manifest conflict");
    run_recovered_profile(root, fixed_root, repaired, metadata, original_state, L"code-recovery-original");
    run_recovered_profile(root, fixed_root, repaired, metadata, published_state, L"code-recovery-published");

    // Each negative keeps every response and receipt from the earned profile.
    // Reject a mix of generations, a changed storage coordinate, or a forged
    // unrelated digest even when the other 42 identities match.
    using namespace winrt::Windows::Data::Json;
    for (int mutation = 0; mutation < 3; ++mutation) {
        auto corrupt = JsonArray::Parse(winrt::to_hstring(old_manifest));
        require(corrupt.Size() == 43, "The negative fixtures require the full U3L8 addition registry");
        if (mutation == 0) {
            const auto published_rows = JsonArray::Parse(winrt::to_hstring(current_manifest));
            corrupt.SetAt(35, published_rows.GetAt(35));
        } else if (mutation == 1) {
            corrupt.GetAt(37).GetArray().SetAt(3, JsonValue::CreateNumberValue(99));
        } else {
            corrupt.GetAt(0).GetArray().SetAt(1, JsonValue::CreateStringValue(std::wstring(64, L'0')));
        }
        auto bad = original_state;
        bad.preferences["learning_progress"][key] = winrt::to_string(corrupt.Stringify());
        for (const auto* model : {&repaired, &metadata}) {
            const auto snapshot = bad;
            rejected([&] { state::prepare_lesson_state(bad, *model); }, "A corrupt U3L8 manifest was accepted");
            require(bad == snapshot, "Rejected manifest recovery partially changed progress");
        }
        rejected([&] { (void)windows::catalog_entry_progress(fixed_root, recovery_unit, fixed_entry, bad); },
            "The catalog credited a mixed or forged manifest");
    }
    HiddenView empty(root, L"code-recovery-fresh", repaired);
    open_recovery_from_catalog(empty, fixed_root, 0);
    require(empty.page() == 0 && !lesson_page_state(empty.view).can_next &&
            !navigate_lesson_view(empty.view, 5) && !completed(empty.saved(), empty.lesson),
        "A fresh profile gained historical pages or lesson completion");
    empty.close();
    std::cout << "PASS U3L8 code-reading recovery: both saved manifests, catalog card, six reached pages, "
        "real MSVC receipts and draft, forward navigation and disk reopen; fresh and corrupt profiles checked\n";
}

std::string xml(std::string_view value) {
    std::string result;
    for(const char ch:value)switch(ch) {
        case '&':result+="&amp;";break;case '<':result+="&lt;";break;case '>':result+="&gt;";break;
        case '"':result+="&quot;";break;case '\r':result+="&#13;";break;
        case '\n':result+="&#10;";break;case '\t':result+="&#9;";break;
        default:result+=ch;
    }
    return result;
}
void write_android_export(const state::StateData& data,const std::filesystem::path& destination) {
    require(!std::filesystem::exists(destination),"Synthetic export path unexpectedly exists");
    std::filesystem::create_directories(destination/"shared_prefs");
    for(const auto& [domain,preferences]:data.preferences) {
        std::ofstream file(destination/"shared_prefs"/(domain+".xml"),std::ios::binary);
        require(static_cast<bool>(file),"Cannot write the isolated synthetic export");
        file<<"<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<map>\n";
        for(const auto& [key,value]:preferences)std::visit([&](const auto& item) {
            using T=std::decay_t<decltype(item)>;
            const auto name=xml(key);
            if constexpr(std::is_same_v<T,std::string>)file<<"<string name=\""<<name<<"\">"<<xml(item)<<"</string>\n";
            else if constexpr(std::is_same_v<T,std::vector<std::string>>) {
                file<<"<set name=\""<<name<<"\">";
                for(const auto& entry:item)file<<"<string>"<<xml(entry)<<"</string>";
                file<<"</set>\n";
            }else if constexpr(std::is_same_v<T,bool>)file<<"<boolean name=\""<<name<<"\" value=\""<<(item?"true":"false")<<"\"/>\n";
            else if constexpr(std::is_same_v<T,std::int64_t>)file<<"<long name=\""<<name<<"\" value=\""<<item<<"\"/>\n";
            else throw std::runtime_error("The navigation export acquired a non-exact Android float");
        },value);
        file<<"</map>\n";file.close();require(static_cast<bool>(file),"Cannot complete the synthetic export");
    }
}
}

int main(int argc,char** argv) {
    const auto apartment=OleInitialize(nullptr);if(FAILED(apartment))return 2;
    INITCOMMONCONTROLSEX controls{sizeof(controls),ICC_STANDARD_CLASSES};InitCommonControlsEx(&controls);
    int outcome=0;
    try {
        if (argc == 4 && std::string_view(argv[1]) == "--catalog-lesson-reopen") {
            reopen_published_lesson(std::filesystem::path(argv[2]), std::filesystem::path(argv[3]));
            OleUninitialize();
            return 0;
        }
        if (argc == 3 && std::string_view(argv[1]) == "--code-reading-recovery") {
            reading_code_recovery(std::filesystem::path(argv[2]));
            OleUninitialize();
            return 0;
        }
        require(argc==2,"Expected the pinned U3L5 navigation fixture directory");
        const std::filesystem::path directory(argv[1]);
        const auto before_json=read(directory/"before.json"),after_json=read(directory/"after.json"),
            headings_json=read(directory/"headings.json");
        const auto before=windows::parse_lesson_json(before_json,"es");
        const auto after=windows::parse_lesson_json(after_json,"es");
        const auto metadata=windows::parse_lesson_progress_metadata(after_json,"es");
        const auto headings=windows::parse_lesson_json(headings_json,"es");
        const auto heading_metadata=windows::parse_lesson_progress_metadata(headings_json,"es");
        require(before.id==after.id&&before.id==headings.id&&before.pages.size()==6&&
                after.pages.size()==6&&headings.pages.size()==6,
            "The navigation fixture lost its authentic six-page owner");
        // Real compiler runs append private probe directories. Keep QA at
        // the authorized short root instead of nesting it under build fixtures.
        const std::filesystem::path profile_root(L"C:/LGAED-QA");
        HiddenView original(profile_root,L"original",before);
        HistoricalPrefix prefix;traverse_new_profile(original,&prefix);
        const auto historical=original.saved();original.close();
        for(const auto* model:{&after,&metadata}) {
            auto restored=state::decode(state::encode(historical));state::prepare_lesson_state(restored,*model);
            pending_revision(restored,*model);preserve_history(historical,restored,*model);
        }
        original.lesson=after;verify_revised_reader(original,historical);original.close();
        heading_prefix_revision(profile_root,headings,heading_metadata,prefix);

        // Restore the entire native export into another isolated profile.
        // This retains the real Windows compiler proofs as well as the old
        // page map; it is not an Android export with fabricated MSVC receipts.
        HiddenView restored(profile_root,L"native-restored",after);
        {
            const auto bytes=state::encode(historical);
            const auto restored_data=state::decode(bytes);
            require(restored_data==historical,"Native import changed the complete historical state");
            state::StateStore destination(restored.environment.paths.root);
            require(destination.load().preferences.empty(),"Native restore target was not empty");
            destination.save(restored_data);
        }
        verify_revised_reader(restored,historical);restored.close();

        // Exercise the real verified import transaction, not just the native
        // binary codec. Android page history also retains access and its
        // bookmark, but cannot carry Windows-only compiler accreditation.
        auto exported=historical;exported.preferences.erase("native_windows");
        const auto export_path=profile_root/"page-reach-exports"/
            ("historical-"+std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64()));
        write_android_export(exported,export_path);
        const auto preview=state::inspect_android_export(export_path);
        require(preview.data==exported,"Import inspection changed historical preference values");
        HiddenView imported(profile_root,L"imported",after);
        state::commit_android_import(preview,imported.environment.paths.root);
        {
            state::StateStore imported_store(imported.environment.paths.root);auto data=imported_store.load();
            require(data==exported,"The import transaction changed the untouched historical export");
            for(const auto* model:{&after,&metadata}) {
                auto prepared=data;state::prepare_lesson_state(prepared,*model);
                pending_revision(prepared,*model);preserve_history(exported,prepared,*model);
            }
            const auto prerequisite=stable_block_position(after,"block_0003_0002");
            require(prerequisite&&!windows::compiler_puzzle_progress_completed(data,after,
                    after.pages[prerequisite->page].blocks[prerequisite->block]),
                "Android arrival history fabricated a Windows compiler execution proof");
        }
        require(state::inspect_android_export(export_path).data==exported,"Opening the imported profile modified its export source");

        HiddenView fresh(profile_root,L"fresh-revision",after);
        traverse_new_profile(fresh);fresh.close();
        u3l6_finish_revision(profile_root,directory);
        std::cout<<"PASS authentic U3L5: six-page real-control traversal, MSVC prerequisite, added paragraphs on pages 2/5, "
            "retired notes, full/progress loading, exact historical responses/attempts/drafts/compiler receipts, reopen and full native restore; "
            "verified Android XML navigation import without inventing Windows execution proofs; "
            "historical pages accessible while new reading stays pending; actual four-page prefix continues through pages 5/6 "
            "after three QA headings on pages 2/3, reopened/native-restored states and pending choice/final-puzzle gates; "
            "authentic U3L6 seven-page traversal with eleven puzzles/two real MSVC first cases, live source reload, reopen/native restore, "
            "Finish callback/achievement preserved after headings on pages 2/3 or 6 with exact pending coverage; "
            "earlier ordinary reset, unresolved compiler, partial/fresh and reading-only controls retained; no audio claim\n";
    }catch(const std::exception& error) {
        std::cerr<<"FAIL page reach revision: "<<error.what()<<'\n';outcome=1;
    }
    OleUninitialize();return outcome;
}
