#include "presentation/windows/lesson_view.hpp"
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
