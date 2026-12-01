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
void preserve_history(const state::StateData& before,const state::StateData& after,const Lesson& lesson) {
    const auto base="lesson_"+lesson.id;
    for(const auto& [domain,entries]:before.preferences)for(const auto& [key,value]:entries) {
        // Only page/coverage bookkeeping and the appended addition registry
        // are allowed to change. Every response, attempt, draft and receipt
        // (including the real compiler's independent proofs) stays byte exact.
        if(domain=="native_windows"&&key.starts_with("scroll/"+lesson.id+"/"))continue;
        if(domain=="learning_progress"&&(key==base+"_page"||key==base+"_completed"||
                key==base+"_read_blocks_v2_es"||key==base+"_state_additions_v2_es"))continue;
        const auto current=state::find(after,domain,key);
        require(current&&*current==value,"Navigation rewrote historical responses, attempts, drafts or preferences: "+domain+"/"+key);
    }
    const auto old_blocks=coverage(before,lesson,"blocks"),new_blocks=coverage(after,lesson,"blocks");
    for(const auto& id:old_blocks)require(std::ranges::find(new_blocks,id)!=new_blocks.end(),
        "Replacing a note discarded its historical block coverage");
}

struct HiddenView {
    WindowsEnvironment environment;
    Lesson lesson;
    HWND host=nullptr,view=nullptr;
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
        LessonViewHooks hooks;hooks.lesson_completed=[](HWND){};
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
void traverse_new_profile(HiddenView& reader) {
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
            if(block.type==BlockType::cpp_compiler) {reader.solve_compiler(index);++compiler_count;}
            else {reader.solve_ordinary(index,block.type==BlockType::multiple_choice&&page==0);++ordinary_count;}
        }
        require(lesson_page_state(reader.view).can_next,"A fully solved page did not admit its successor");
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
        const auto before_json=read(directory/"before.json"),after_json=read(directory/"after.json");
        const auto before=windows::parse_lesson_json(before_json,"es");
        const auto after=windows::parse_lesson_json(after_json,"es");
        const auto metadata=windows::parse_lesson_progress_metadata(after_json,"es");
        require(before.id==after.id&&before.pages.size()==6&&after.pages.size()==6,
            "The navigation fixture lost its authentic six-page owner");
        // Real compiler runs append private probe directories. Keep QA at
        // the authorized short root instead of nesting it under build fixtures.
        const std::filesystem::path profile_root(L"C:/LGAED-QA");
        HiddenView original(profile_root,L"original",before);
        traverse_new_profile(original);
        const auto historical=original.saved();original.close();
        for(const auto* model:{&after,&metadata}) {
            auto restored=state::decode(state::encode(historical));state::prepare_lesson_state(restored,*model);
            pending_revision(restored,*model);preserve_history(historical,restored,*model);
        }
        original.lesson=after;verify_revised_reader(original,historical);original.close();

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
        traverse_new_profile(fresh);
        std::cout<<"PASS authentic U3L5: six-page real-control traversal, MSVC prerequisite, added paragraphs on pages 2/5, "
            "retired notes, full/progress loading, exact historical responses/attempts/drafts/compiler receipts, reopen and full native restore; "
            "verified Android XML navigation import without inventing Windows execution proofs; "
            "historical pages accessible while new reading stays pending, fresh sequence and every puzzle gate retained; no audio claim\n";
    }catch(const std::exception& error) {
        std::cerr<<"FAIL page reach revision: "<<error.what()<<'\n';outcome=1;
    }
    OleUninitialize();return outcome;
}
