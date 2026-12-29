#pragma once

// Shared Win32 test harness. Each run owns an isolated profile and hidden reader.
#include "core/attempts.hpp"
#include "core/compiler_flow.hpp"
#include "core/cpp_function_flow.hpp"
#include "core/cpp_input_probe.hpp"
#include "platform/windows/compiler_completion.hpp"
#include "platform/windows/content_loader.hpp"
#include "platform/windows/cpp_runner.hpp"
#include "platform/windows/environment.hpp"
#include "platform/windows/state_store.hpp"
#include "presentation/windows/lesson_view.hpp"
#include "presentation/windows/rich_text.hpp"

#include <windows.h>
#include <commctrl.h>
#include <ole2.h>
#include <richedit.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace lgaed::procedure_test {
using namespace lgaed;
using namespace lgaed::curriculum;
using namespace lgaed::windows;
using namespace lgaed::presentation;
using winrt::Windows::Data::Json::JsonObject;
namespace fs=std::filesystem;

inline void require(bool condition,std::string_view why) {
    if(!condition)throw std::runtime_error(std::string(why));
}
inline std::string read_text(const fs::path& path) {
    const auto bytes=state::read_bytes(path);
    require(!bytes.empty(),"Missing or empty QA fixture "+path.string());
    return std::string(bytes.begin(),bytes.end());
}
inline WindowsEnvironment private_environment(const fs::path& root) {
    require(root.is_absolute(),"Provide an absolute QA directory");
    const auto instance=L"seq-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64());
    auto env=resolve_windows_environment({ProfileId::Codex,instance,false});
    env.paths=make_profile_paths(root,root,ProfileId::Codex,instance);
    require(!fs::exists(env.paths.root),"Expected a new private QA profile");
    initialize_profile_directories(env.paths);
    return env;
}
inline const Block& block_at(const Lesson& lesson,std::string_view id) {
    const auto at=stable_block_position(lesson,id);
    require(at.has_value(),"Missing block "+std::string(id));
    return lesson.pages.at(at->page).blocks.at(at->block);
}
inline void reject_in_both_loaders(std::string_view raw,std::string_view name) {
    for(bool progress:{false,true}) {
        try {
            if(progress)(void)parse_lesson_progress_metadata(raw,"es");
            else (void)parse_lesson_json(raw,"es");
        } catch(const std::exception&) {continue;}
        throw std::runtime_error(std::string(name)+(progress?" passed progress loader":" passed lesson loader"));
    }
}
struct Sample {
    int page;
    std::string name,kind,source;
    CppProjectFiles files{};
};
inline CppRunRequest request_for(const WindowsEnvironment& env,const Lesson& lesson,const Block& editor,
        const Sample& sample,std::uint64_t sequence) {
    CppRunRequest req;req.request_id=sequence;req.revision=sequence+100;
    req.project_key=draft_key("programming",lesson,editor);req.projects_directory=env.paths.projects;
    req.source_utf8=sample.source;req.stdin_utf8=editor.output_check->cases.front().standard_input;
    req.project_files=sample.files;req.source_files=editor.source_files;
    req.input_check=editor.input_check;req.local_int_check=editor.local_int_check;
    req.compile_timeout=std::chrono::seconds(60);req.execution_timeout=std::chrono::seconds(8);
    require(compiler_runtime_request_allowed(editor,req)&&!compiler_input_is_optional(editor,req),
        "Rejected the required request");
    return req;
}
inline void missing_evidence(const Lesson& lesson,const Block& editor,const CppRunRequest& req,
        CppRunResult& result,const state::StateData& initial) {
    const auto complete=capture_cpp_execution(req,result);
    auto undeclared=editor;
    undeclared.required_procedures.pop_back();
    require(!compiler_runtime_request_allowed(undeclared,req)&&
        !compiler_independent_checks_satisfied(undeclared,complete),"Allowed partially declared sequence");
    undeclared.required_procedures.clear();
    require(!compiler_runtime_request_allowed(undeclared,req)&&
        !compiler_independent_checks_satisfied(undeclared,complete),"Allowed undeclared sequence");
    auto partial=req;
    if(partial.input_check->reference_checks.size()>1) {
        partial.input_check->reference_checks.pop_back();
        auto incomplete=editor;incomplete.input_check=partial.input_check;
        require(!compiler_runtime_request_allowed(incomplete,partial)&&
            !compiler_independent_checks_satisfied(incomplete,complete),
            "One contract incorrectly substituted for another required contract");
    }
    partial.input_check->reference_checks.clear();
    require(!compiler_runtime_request_allowed(editor,partial),"Allowed request without required sequence");
    auto stripped=editor;stripped.input_check.reset();partial.input_check.reset();
    require(!compiler_runtime_request_allowed(stripped,partial)&&
        !compiler_independent_checks_satisfied(stripped,complete),
        "Allowed bare stdout despite requirements");
    require(!result.input_reference_evidence.empty(),"No real procedure evidence");
    const bool procedural=editor.input_check&&editor.input_check->observes_procedures();
    if(procedural) {
        require(complete.procedure_verdict==ProcedureVerdict::accredited,"No positive procedure observation");
        auto damaged=result;
        auto& last=damaged.input_reference_evidence.back();
        last.driver_sha256.clear();
        const auto stale=capture_cpp_execution(req,damaged);
        require(stale.procedure_verdict==ProcedureVerdict::insufficient&&!stale.input_check_correct,
            "Detached private capture classified as a learner error or credit");
        damaged=result;
        damaged.input_reference_evidence.back().execution.status=CppPhaseStatus::timed_out;
        const auto timeout=capture_cpp_execution(req,damaged);
        require(timeout.procedure_verdict==ProcedureVerdict::insufficient&&!timeout.input_check_correct,
            "A timeout carried an authenticated verdict");
        auto retained=initial;
        require(record_compiler_puzzle_case(retained,lesson,editor,req,complete,"QA")&&
            record_compiler_pending_observation(retained,lesson,editor,req,timeout,timeout.input_check_feedback)&&
            compiler_puzzle_completed(retained,lesson,editor)&&
            compiler_pending_observation(retained,lesson,editor,req)==timeout.input_check_feedback,
            "A pending observation erased a compatible achievement");
        auto changed=req;
        changed.stdin_utf8+="different input";
        require(compiler_pending_observation(retained,lesson,editor,changed).empty(),
            "A neutral message leaked to a different input");
    }
    result.input_reference_evidence.pop_back();
    const auto incomplete=capture_cpp_execution(req,result);
    auto data=initial;
    require(!incomplete.input_check_correct&&!compiler_independent_checks_satisfied(editor,incomplete)&&
        !record_compiler_puzzle_case(data,lesson,editor,req,incomplete,"QA")&&
        !compiler_puzzle_completed(data,lesson,editor),"Incomplete evidence earned credit");
    if(procedural)require(incomplete.procedure_verdict==ProcedureVerdict::insufficient&&
        !record_compiler_puzzle_review(data,lesson,editor,req,incomplete,"QA")&&
        compiler_puzzle_review(data,lesson,editor,req).empty(),
        "Missing proof became a stored rejection");
}

inline void pump() {
    MSG message{};
    while(PeekMessageW(&message,nullptr,0,0,PM_REMOVE))
        if(message.message!=WM_QUIT){TranslateMessage(&message);DispatchMessageW(&message);}
}
struct HiddenReader {
    const WindowsEnvironment& env;
    const Lesson& model;
    HWND host=nullptr,view=nullptr;
    HiddenReader(const WindowsEnvironment& environment,const Lesson& lesson):env(environment),model(lesson) {
        state::StateData data;
        state::prepare_lesson_state(data,model);
        data.preferences["native_windows"]["ui_language"]=std::string("es");
        {state::StateStore store(env.paths.root);(void)store.load();store.save(data);}
        host=CreateWindowExW(WS_EX_CONTROLPARENT|WS_EX_NOACTIVATE,L"STATIC",L"Sequence QA",WS_OVERLAPPEDWINDOW,
            0,0,1100,850,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
        require(host!=nullptr,"Failed to create private reader host");
    }
    ~HiddenReader() {if(host)DestroyWindow(host);}
    void reopen() {
        if(view){require(flush_lesson_view(view),"Cannot flush reader");DestroyWindow(view);}
        view=create_lesson_view(host,env,model);
        require(view!=nullptr,"Failed to create reader");
        MoveWindow(view,0,0,1100,850,TRUE);pump();
        require(!IsWindowVisible(host),"QA exposed a desktop window");
    }
    HWND find(int id) const {
        struct Search {int id;HWND found=nullptr;} search{id};
        EnumChildWindows(view,[](HWND item,LPARAM raw)->BOOL{
            auto& query=*reinterpret_cast<Search*>(raw);
            if(GetDlgCtrlID(item)!=query.id)return TRUE;
            // File tabs reuse 1000+i under the project strip. Even a five-file
            // project would otherwise hide the lesson feedback (1004).
            if(GetDlgCtrlID(GetParent(GetParent(item)))==1005)return TRUE;
            query.found=item;return FALSE;
        },reinterpret_cast<LPARAM>(&search));
        return search.found;
    }
    HWND control(int id) const {
        const auto item=find(id);require(item!=nullptr,"Missing reader control "+std::to_string(id));return item;
    }
    void compile(const std::string& source) {
        const auto editor=control(1010);
        require(IsWindowEnabled(editor),"Unexpectedly locked editor");
        CHARRANGE all{0,-1};
        SendMessageW(editor,EM_EXSETSEL,0,reinterpret_cast<LPARAM>(&all));
        const auto wide=winrt::to_hstring(source);
        SendMessageW(editor,EM_REPLACESEL,TRUE,reinterpret_cast<LPARAM>(wide.c_str()));pump();
        require(edit_text(editor)==source,"Unexpected source transformation");
        const auto button=control(1011);
        require(IsWindowEnabled(button),"Run action unavailable");
        SendMessageW(button,BM_CLICK,0,0);pump();
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(150);
        while(!IsWindowEnabled(button)&&std::chrono::steady_clock::now()<deadline){
            MsgWaitForMultipleObjects(0,nullptr,FALSE,10,QS_ALLINPUT);pump();
        }
        require(IsWindowEnabled(button)&&!IsWindowVisible(host),"Reader compile did not finish in isolation");
    }
    // Exercise a real observer budget interruption without fault injection
    // into the runner. The public program and authored samples are untouched.
    void check_incomplete(const std::string& valid_source) {
        const auto& editor=model.pages.front().blocks.front();
        if(!editor.input_check||!editor.project_files.empty()||editor.input_check->reference_checks.size()!=1)return;
        const auto& ref=editor.input_check->reference_checks.front();
        if(ref.kind!="procedure"||ref.preserve!="none"||
           std::ranges::none_of(ref.procedure.cases,[](const auto& ex){
               return std::ranges::any_of(ex.calls,[](const auto& call){
                   return call.caller=="main"&&!call.loop_group.empty();
               });
           }))return;
        auto source=valid_source;
        const auto main_pos=source.find("int main(");
        if(main_pos==source.npos)return;
        const auto brace=source.find('{',main_pos);
        require(brace!=source.npos,"Missing client body");
        source.insert(brace+1,"\n    for (int qaStep{}; qaStep < 262145; ++qaStep) {}\n");
        const auto balance=[&]{
            const auto now=std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::system_clock::now().time_since_epoch()).count();
            return attempts::balance(read_lesson_state(view),"programming",now).available;
        };
        const auto previous=balance();
        const bool earned=compiler_puzzle_completed(read_lesson_state(view),model,editor);
        const auto stdin_text=editor.standard_input?edit_text(control(1015)):std::string{};
        const auto check=[&]{
            require(flush_lesson_view(view),"Cannot flush pending observation");
            const auto notice=edit_text(control(1034));
            require(notice.contains("Evidencia insuficiente")&&notice.contains("límite")&&
                notice.contains("Salida correcta")&&notice.contains("una ejecución anterior")==earned&&
                !notice.contains("Procedimiento acreditado")&&edit_text(control(1004)).empty(),
                "Incomplete observation did not yield neutral guidance "+notice);
            require(edit_text(control(1010))==source&&
                (!editor.standard_input||edit_text(control(1015))==stdin_text)&&
                IsWindowEnabled(control(1011))&&balance()==previous,
                "Pending observation lost a draft, input, retry or attempt");
            require(compiler_puzzle_completed(read_lesson_state(view),model,editor)==earned&&
                    lesson_page_state(view).can_next==earned&&((find(1101)!=nullptr||find(1105)!=nullptr)==earned),
                    "Pending observation changed earned progress or solution visibility");
            const auto regions=lesson_reading_regions(view);
            require(std::ranges::none_of(regions,[](const auto& region){
                return region.block_index==0&&region.feedback;
            }),"A previous verdict was narrated as the current result");
            require(std::ranges::any_of(regions,[&](const auto& region){
                return region.block_index==0&&!region.feedback&&!region.required_compiler&&region.source_text==notice;
            }),"Missing neutral narration");
            return notice;
        };
        compile(source);
        const auto notice=check();
        reopen();
        require(check()==notice,"Pending guidance changed on reopen");
        std::cout<<(earned?"INSUFFICIENT_EARNED_OK":"INSUFFICIENT_RETRY_OK")<<std::endl;
    }
    template<class MatchFeedback>
    std::string verify(bool passed,const std::string& source,const std::string& input,MatchFeedback specific) const {
        require(flush_lesson_view(view),"Cannot persist reader state");
        const auto data=read_lesson_state(view);
        const auto& editor=model.pages.front().blocks.front();
        const auto feedback=edit_text(control(1004));
        require(!feedback.empty()&&specific(feedback),"Unexpected feedback "+feedback);
        require(edit_text(control(1010))==source&&(editor.standard_input?edit_text(control(1015))==input:input.empty()),
            "Changed source or stdin");
        require(compiler_puzzle_completed(data,model,editor)==passed&&
            lesson_page_state(view).can_next==passed&&((find(1101)!=nullptr||find(1105)!=nullptr)==passed),
            "Inconsistent reader progress or solution visibility");
        bool narrated=false;
        for(const auto& region:lesson_reading_regions(view))
            if(region.block_index==0&&region.feedback&&region.correct==passed&&region.required_compiler&&
                specific(region.source_text))narrated=true;
        require(narrated,"Missing or stale reader narration");
        return feedback;
    }
};
} // namespace lgaed::procedure_test
