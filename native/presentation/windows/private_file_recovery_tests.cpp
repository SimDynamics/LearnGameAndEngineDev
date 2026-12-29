#include "platform/windows/compiler_completion.hpp"
#include "platform/windows/content_loader.hpp"
#include "platform/windows/environment.hpp"
#include "platform/windows/state_store.hpp"
#include "presentation/windows/lesson_view.hpp"
#include "presentation/windows/rich_text.hpp"

#include <commctrl.h>
#include <ole2.h>
#include <richedit.h>
#include <winrt/base.h>
#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
#include <set>
#include <stdexcept>

namespace {
using namespace lgaed;
using namespace lgaed::presentation;
using namespace std::chrono_literals;
namespace fs=std::filesystem;
using Clock=std::chrono::steady_clock;

void check(bool condition,const char* message) { if(!condition)throw std::runtime_error(message); }
void pump(){
    MSG msg{};
    while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE))
        if(msg.message!=WM_QUIT){TranslateMessage(&msg);DispatchMessageW(&msg);}
}
struct Handle {
    HANDLE value=nullptr;
    void reset(){if(value&&value!=INVALID_HANDLE_VALUE)CloseHandle(value);value=nullptr;}
    ~Handle(){reset();}
};
std::string bytes(const fs::path& file){
    std::ifstream input(file,std::ios::binary);
    check(input.good(),"Missing public artifact");
    return {std::istreambuf_iterator<char>(input),{}};
}

enum class Lock { none, brief, persistent };
struct Fixture {
    const std::string key="private-file-"+std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64());
    WindowsEnvironment env=resolve_windows_environment({ProfileId::Codex,winrt::to_hstring(key).c_str(),false});
    curriculum::Lesson lesson=windows::parse_lesson_json(R"json({
        "id":"qa_private_files","title":"Archivos privados","compilerPuzzlesRequired":true,
        "pages":[{"blocks":[{"id":"run","type":"cpp_compiler","initialCode":"int main(){}","initialStandardInput":"5",
        "outputCheck":{"cases":[{"standardInput":"5","outputs":["6"],"explanation":"Resultado verificado."}]}}]},
        {"blocks":[{"type":"paragraph","text":"Fin."}]}]})json");
    HWND host=nullptr,view=nullptr;
    int feedback_count=0;
    explicit Fixture(const fs::path& root,bool project=false){
        env.paths=make_profile_paths(root,root,ProfileId::Codex,*env.options.qa_instance);
        check(!fs::exists(env.paths.root),"Test profile must be isolated");
        initialize_profile_directories(env.paths);
        state::StateStore store(env.paths.root);
        auto data=store.load();data.preferences["native_windows"]["ui_language"]=std::string("es");store.save(data);
        auto& editor=lesson.pages[0].blocks[0];
        editor.input_check=curriculum::CppInputCheck{{{"11",{"12"}},{"17",{"18"}}}};
        if(project){
            editor.project_files={{"main.cpp",editor.initial_code},{"otro.cpp","int siguiente(int x){return x+1;}"}};
            editor.source_files={"otro.cpp","main.cpp"};
            curriculum::CppReferenceCheck ref;
            ref.kind="procedure";ref.preserve="none";ref.revision=1;
            auto& plan=ref.procedure;
            plan.source_files=editor.source_files;plan.id="prueba";
            auto& fn=plan.functions.emplace_back();
            fn.name="siguiente";fn.return_type="int";fn.parameters={"intValue"};fn.file="otro.cpp";
            auto& trial=plan.cases.emplace_back();
            trial.standard_input="5";trial.outputs={"6"};
            auto& call=trial.calls.emplace_back();
            call.caller="main";call.function=fn.name;call.arguments={5};call.returns=6;
            editor.input_check->reference_checks.push_back(ref);
            editor.required_procedures={"referenceChecks"};
            for(const auto& id:curriculum::cpp_plan_requirements(plan,ref.preserve))
                editor.required_procedures.push_back(id);
        }
        host=CreateWindowExW(WS_EX_NOACTIVATE,L"STATIC",L"Private evaluation QA",WS_OVERLAPPEDWINDOW,
            0,0,1100,850,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
        check(host!=nullptr,"Cannot create hidden host");open();
    }
    ~Fixture(){if(view)DestroyWindow(view);if(host)DestroyWindow(host);}
    void open(){
        if(view){check(flush_lesson_view(view),"Could not save lesson");DestroyWindow(view);}
        view=create_lesson_view(host,env,lesson);
        check(view!=nullptr,"Cannot open lesson");
        LessonViewHooks hooks;hooks.feedback_changed=[this](HWND,std::size_t,bool){++feedback_count;};
        set_lesson_view_hooks(view,std::move(hooks));MoveWindow(view,0,0,1100,850,TRUE);pump();
    }
    HWND control(int part) const {
        struct Search { int id; HWND found; } search{1000+part,nullptr};
        EnumChildWindows(view,[](HWND item,LPARAM data)->BOOL{
            auto& s=*reinterpret_cast<Search*>(data);if(GetDlgCtrlID(item)!=s.id)return TRUE;
            s.found=item;return FALSE;
        },reinterpret_cast<LPARAM>(&search));
        check(search.found!=nullptr,"Editor control missing");return search.found;
    }
    state::StateData saved(){check(flush_lesson_view(view),"Could not flush state");return read_lesson_state(view);}
    void credit(bool expected){
        check(windows::compiler_puzzle_completed(saved(),lesson,lesson.pages[0].blocks[0])==expected,
            "Unexpected academic credit");
        check(lesson_page_state(view).can_next==expected,"Page access differs from saved credit");
    }
    // The first private process signals the test, then waits for a real deny-delete
    // handle. No production test hook, guessed compilation duration or user input.
    void edit(bool correct){
        const std::string source="#include <windows.h>\n#include <iostream>\n"
            "int siguiente(int);\nint main(){int x;std::cin>>x;if(x==11){HANDLE ready=OpenEventA(EVENT_MODIFY_STATE,FALSE,\""+key+
            "-ready\");if(ready){HANDLE go=OpenEventA(SYNCHRONIZE,FALSE,\""+key+
            "-go\");SetEvent(ready);WaitForSingleObject(go,3000);CloseHandle(go);CloseHandle(ready);}}std::cout<<"+
            (correct?(lesson.pages[0].blocks[0].project_files.empty()?"(x+1)":"siguiente(x)"):"6")+";}";
        CHARRANGE all{0,-1};const auto editor=control(10);
        SendMessageW(editor,EM_EXSETSEL,0,reinterpret_cast<LPARAM>(&all));
        SendMessageW(editor,EM_REPLACESEL,TRUE,reinterpret_cast<LPARAM>(winrt::to_hstring(source).c_str()));pump();
        check(edit_text(editor)==source,"Editor lost the test program");
    }
    fs::path run(Lock lock){
        const auto source=edit_text(control(10)),input=edit_text(control(15));
        const auto before=saved();const auto feedback=feedback_count;
        const auto runs=env.paths.projects/L"cpp-runs";
        std::set<fs::path> prior;
        if(fs::exists(runs))for(const auto& entry:fs::directory_iterator(runs))prior.insert(entry.path());
        const auto fresh=[&]{
            fs::path path;
            for(const auto& entry:fs::directory_iterator(runs))if(!prior.contains(entry.path())){
                check(path.empty(),"Recovery relaunched the request");path=entry.path();
            }
            check(!path.empty(),"Old execution reused");return path;
        };
        Handle ready,go,busy;
        if(lock!=Lock::none){
            ready.value=CreateEventA(nullptr,TRUE,FALSE,(key+"-ready").c_str());
            go.value=CreateEventA(nullptr,TRUE,FALSE,(key+"-go").c_str());
            check(ready.value&&go.value,"Cannot create synchronization events");
        }
        auto button=control(11);
        check(IsWindowEnabled(button),"Retry is unavailable");
        SendMessageW(button,BM_CLICK,0,0);
        const auto deadline=Clock::now()+75s;
        Clock::time_point locked{};
        while(!IsWindowEnabled(button)&&Clock::now()<deadline){
            MsgWaitForMultipleObjects(0,nullptr,FALSE,5,QS_ALLINPUT);pump();
            if(ready.value&&locked==Clock::time_point{}&&WaitForSingleObject(ready.value,0)==WAIT_OBJECT_0){
                busy.value=CreateFileW((fresh()/L"program.exe").c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,
                    nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
                SetEvent(go.value);check(busy.value!=INVALID_HANDLE_VALUE,"Cannot lock private executable");
                locked=Clock::now();
            }
            if(lock==Lock::brief&&busy.value&&Clock::now()-locked>=180ms)busy.reset();
        }
        check(!IsWindowVisible(host)&&IsWindowEnabled(button),"Hidden run stalled or became visible");
        if(lock!=Lock::none)check(locked!=Clock::time_point{},"Private process never signaled");
        const auto path=fresh();
        check(bytes(path/L"stdin.bin")==input&&bytes(path/L"execution-stdout.bin")=="6","Public artifacts not restored");
        const auto status=edit_text(control(34));
        const auto regions=lesson_reading_regions(view);
        // Only the multi-file fixture carries a procedure obligation. Check
        // the complete message in both channels, including its neutral verdict.
        const auto expected=std::string(lesson.pages[0].blocks[0].project_files.empty()?
            "":"Evidencia insuficiente. ")+
            "Windows mantiene ocupado un archivo de la ejecución. Vuelve a ejecutar el programa para completar la comprobación.";
        const bool spoken=std::ranges::any_of(regions,[&](const auto& item){
            return item.source_text==expected&&!item.feedback&&!item.required_compiler&&!item.is_exercise;
        });
        if(lock==Lock::persistent){
            check(Clock::now()-locked<5s,"File retry budget exceeded");
            check(status==expected&&
                status==edit_text(control(14))&&spoken,"Missing visible and narrable environment notice");
            check(feedback==feedback_count&&saved()==before,"Environment failure changed academic state or attempts");
            check(edit_text(control(10))==source&&edit_text(control(15))==input,"Retry lost source or stdin");
        }else check(!spoken&&status.find("Windows mantiene ocupado")==std::string::npos&&
            std::ranges::none_of(regions,[](const auto& item){
                return item.source_text.find("Windows mantiene ocupado")!=std::string::npos;
            }),"Stale busy-file notice");
        return path;
    }
};

void verify(const fs::path& root){
    Fixture qa(root);
    qa.edit(false);
    const auto first=qa.run(Lock::persistent);qa.credit(false);
    const auto source=edit_text(qa.control(10));qa.open();qa.credit(false);
    check(edit_text(qa.control(10))==source&&edit_text(qa.control(15))=="5","Reopen lost draft");
    qa.run(Lock::none);qa.credit(false);
    check(!fs::exists(first/L"program.exe"),"Previously occupied private executable was retained");
    qa.edit(true);
    const auto valid=qa.run(Lock::persistent);qa.credit(false);
    qa.run(Lock::brief);qa.credit(true);
    check(!fs::exists(valid/L"program.exe"),"Valid retry did not release the prior executable");
    const auto second=qa.run(Lock::persistent);qa.credit(true);
    fs::rename(second/L"program.exe",second/L"moved.exe");
    std::ofstream(second/L"program.exe",std::ios::binary)<<"replacement";
    qa.run(Lock::none);qa.credit(true);
    check(bytes(second/L"program.exe")=="replacement","Cleanup removed a different file");
    qa.open();qa.credit(true);

    Fixture project(root,true);
    project.edit(true);
    const auto blocked=project.run(Lock::persistent);
    project.credit(false);
    project.open();
    project.credit(false);
    project.run(Lock::brief);
    project.credit(true);
    check(!fs::exists(blocked/L"program.exe"),"Private project executable was retained");
    project.open();project.credit(true);
}
} // namespace

int wmain(int argc,wchar_t** argv){
    if(argc!=2)return 2;
    if(FAILED(OleInitialize(nullptr)))return 2;
    INITCOMMONCONTROLSEX common{sizeof(common),ICC_STANDARD_CLASSES};InitCommonControlsEx(&common);
    int result=0;
    try{verify(argv[1]);
        std::cout<<"Private file recovery, preserved state and isolated retry passed.\n";}
    catch(const winrt::hresult_error& error){std::cerr<<winrt::to_string(error.message())<<'\n';result=1;}
    catch(const std::exception& error){std::cerr<<error.what()<<'\n';result=1;}
    OleUninitialize();return result;
}
