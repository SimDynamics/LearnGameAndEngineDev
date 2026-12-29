// Native acceptance of procedural objectives. All sources, snapshots and the
// private profile root are explicit arguments, never a published lesson/profile.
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

namespace {
using namespace lgaed;
using namespace lgaed::curriculum;
using namespace lgaed::windows;
using namespace lgaed::presentation;
using winrt::Windows::Data::Json::JsonObject;
namespace fs=std::filesystem;

void require(bool condition,std::string_view why) {
    if(!condition)throw std::runtime_error(std::string(why));
}
std::string read_text(const fs::path& path) {
    const auto bytes=state::read_bytes(path);
    require(!bytes.empty(),"Missing or empty QA fixture "+path.string());
    return std::string(bytes.begin(),bytes.end());
}
WindowsEnvironment private_environment(const fs::path& root) {
    require(root.is_absolute(),"Provide an absolute QA directory");
    const auto instance=L"seq-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64());
    auto env=resolve_windows_environment({ProfileId::Codex,instance,false});
    env.paths=make_profile_paths(root,root,ProfileId::Codex,instance);
    require(!fs::exists(env.paths.root),"Expected a new private QA profile");
    initialize_profile_directories(env.paths);
    return env;
}
struct Owner { int page;std::string_view editor,reference; };
constexpr std::array<Owner,7> owners{{
    {3,"block_0002_0014","block_0002_0025"},
    {5,"block_0004_0012","block_0004_0014"},
    {6,"block_0005_0011","block_0005_0012"},
    {7,"block_0006_0022","block_0006_0032"},
    {11,"block_0010_0014","block_0010_0016"},
    {12,"block_0011_0015","block_0011_0027"},
    {13,"block_0012_0013","block_0012_0023"}
}};
const Block& block_at(const Lesson& lesson,std::string_view id) {
    const auto at=stable_block_position(lesson,id);
    require(at.has_value(),"Missing block "+std::string(id));
    return lesson.pages.at(at->page).blocks.at(at->block);
}
bool unlocked(const state::StateData& data,const Lesson& lesson,const Owner& owner) {
    const auto completed=[&](const Block& b){return compiler_puzzle_completed(data,lesson,b);};
    const auto proofs=compiler_completion_snapshot(lesson,completed);
    return compiler_reference_available(lesson,static_cast<std::size_t>(owner.page-1),
        block_at(lesson,owner.reference),proofs,completed);
}
void reject_in_both_loaders(std::string_view raw,std::string_view name) {
    for(bool progress:{false,true}) {
        try {
            if(progress)(void)parse_lesson_progress_metadata(raw,"es");
            else (void)parse_lesson_json(raw,"es");
        } catch(const std::exception&) {continue;}
        throw std::runtime_error(std::string(name)+(progress?" passed progress loader":" passed lesson loader"));
    }
}
void contracts(const Lesson& before,const Lesson& after,const Lesson& metadata,const fs::path& directory) {
    std::size_t cases=0,probes=0;
    for(const auto& owner:owners) {
        const auto& old=block_at(before,owner.editor);
        const auto& block=block_at(after,owner.editor);
        const auto& projection=block_at(metadata,owner.editor);
        require(block.input_check&&block.input_check==projection.input_check&&
            block.required_procedures==projection.required_procedures,"Full and progress contracts differ");
        const auto& checks=block.input_check->reference_checks;
        if(owner.page==6)require(old.input_check==block.input_check,"Changed control editor");
        else require(checks.size()==1&&checks.front().kind=="operationSequence"&&!block.required_procedures.empty(),
            "Missing active operation sequence");
        require(old.output_check&&block.output_check&&old.output_check->cases.size()==block.output_check->cases.size()&&
            old.output_check->input_comparison==block.output_check->input_comparison,"Public cases changed");
        for(std::size_t i=0;i<old.output_check->cases.size();++i)
            require(same_output_case_requirements(old.output_check->cases[i],block.output_check->cases[i]),
                "A public case changed");
        require(old.input_check?old.input_check->probes==block.input_check->probes:block.input_check->probes.empty(),
            "Existing private probes changed");
        cases+=block.output_check->cases.size();probes+=block.input_check->probes.size();
    }
    require(cases==33&&probes==100,"Expected 33 public and 100 previous private cases");
    reject_in_both_loaders(read_text(directory/"missing.json"),"Missing referenceChecks");
    reject_in_both_loaders(read_text(directory/"incomplete.json"),"Missing operation");
    auto undeclared=JsonObject::Parse(winrt::to_hstring(after.raw_json));
    undeclared.Remove(L"compilerProcedureRequirements");
    reject_in_both_loaders(winrt::to_string(undeclared.Stringify()),"Missing independent declaration");
    std::cout<<"CONTRACTS_OK cases="<<cases<<" probes="<<probes<<std::endl;
}

void replace_one(std::string& source,std::string_view before,std::string_view after) {
    const auto at=source.find(before);
    require(at!=source.npos,"Reference changed at "+std::string(before));
    source.replace(at,before.size(),after);
}
std::string hidden_mutation(std::string source) {
    replace_one(source,"return false;","destino = 0; return false;");
    replace_one(source,"const bool aceptada{","const int anterior{marca}; const bool aceptada{");
    replace_one(source,"<< marca;","<< (aceptada ? marca : anterior);");
    return source;
}
struct Sample { int page; std::string name,kind,source; };
std::vector<Sample> contrasts(const fs::path& manifest) {
    const auto records=JsonObject::Parse(winrt::to_hstring(read_text(manifest)));
    std::vector<Sample> tests;
    int correct=0,procedure=0,output=0;
    for(const auto& entry:records) {
        const auto record=entry.Value().GetObject();
        const auto name=winrt::to_string(entry.Key()),kind=winrt::to_string(record.GetNamedString(L"kind"));
        const auto page=static_cast<int>(record.GetNamedNumber(L"page"));
        require(name.starts_with("p"+std::to_string(page)+"_")&&
            std::any_of(owners.begin(),owners.end(),[page](const auto& owner){return owner.page==page;}),
            "Unexpected contrast "+name);
        const fs::path path(record.GetNamedString(L"path").c_str());
        require(path.extension()==L".cpp"&&path.is_absolute(),"Expected an absolute .cpp fixture path");
        const auto bytes=read_text(path);
        require(state::sha256(bytes)==winrt::to_string(record.GetNamedString(L"sha256")),"Changed source "+name);
        tests.push_back({page,name,kind,cpp_input_normalize_newlines(bytes)});
        if(kind=="valida")++correct;
        if(kind=="procedimiento")++procedure;
        if(kind=="salida")++output;
    }
    require(tests.size()==44&&correct==8&&procedure==21&&output==15,"Incomplete contrast matrix");
    return tests;
}
std::string reference(const fs::path& dir,int page) {
    return cpp_input_normalize_newlines(read_text(dir/("p"+std::to_string(page)+"_correcta.cpp")));
}
std::vector<Sample> portable_cases(const fs::path& dir) {
    auto rounding=reference(dir,3),report=reference(dir,13);
    replace_one(rounding,"std::round(posicion)","static_cast<double>(std::lround(posicion))");
    replace_one(report,"posiciones == copia","true");
    return {{3,"p3_lround","procedimiento",rounding},
            {7,"p7_borra_destino","procedimiento",hidden_mutation(reference(dir,7))},
            {13,"p13_finge_copia","procedimiento",report}};
}

void check_persistence(const fs::path& root,state::StateData& data,const Lesson& edited,
        const Owner& owner,const CppRunRequest& req,bool correct,std::string_view feedback) {
    state::Draft draft;draft.source=req.source_utf8;draft.input=req.stdin_utf8;
    draft.selection_start=1;draft.selection_end=5;
    state::put_draft(data,req.project_key,draft);
    {state::StateStore writer(root);(void)writer.load();writer.save(data);}
    state::StateStore reader(root);auto reopened=reader.load();
    require(reopened==data,"Changed progress or review on reopening");
    state::prepare_lesson_state(reopened,edited);
    const auto& editor=block_at(edited,owner.editor);
    const auto saved=state::get_draft(reopened,draft_key("programming",edited,editor),editor.initial_code);
    require(saved.has_saved&&saved.source==draft.source&&saved.input==draft.input&&
        saved.selection_start==1&&saved.selection_end==5,"Lost draft or selection after editorial revision");
    require(compiler_puzzle_completed(reopened,edited,editor)==correct&&unlocked(reopened,edited,owner)==correct,
        "Changed credit or reference access on editorial revision");
    if(!correct)require(compiler_puzzle_review(reopened,edited,editor,req)==feedback,
        "Lost review on editorial revision");
}
CppRunRequest request_for(const WindowsEnvironment& env,const Lesson& lesson,const Block& editor,
        const Sample& sample,std::uint64_t sequence) {
    CppRunRequest req;req.request_id=sequence;req.revision=sequence+100;
    req.project_key=draft_key("programming",lesson,editor);req.projects_directory=env.paths.projects;
    req.source_utf8=sample.source;req.stdin_utf8=editor.output_check->cases.front().standard_input;
    req.input_check=editor.input_check;req.local_int_check=editor.local_int_check;
    req.compile_timeout=std::chrono::seconds(60);req.execution_timeout=std::chrono::seconds(8);
    require(compiler_runtime_request_allowed(editor,req)&&!compiler_input_is_optional(editor,req),
        "Rejected the required request");
    return req;
}
void missing_evidence(const Lesson& lesson,const Block& editor,const CppRunRequest& req,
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
    result.input_reference_evidence.pop_back();
    const auto incomplete=capture_cpp_execution(req,result);
    auto data=initial;
    require(!incomplete.input_check_correct&&!compiler_independent_checks_satisfied(editor,incomplete)&&
        !record_compiler_puzzle_case(data,lesson,editor,req,incomplete,"QA")&&
        !compiler_puzzle_completed(data,lesson,editor),"Incomplete evidence earned credit");
}
std::string run_sample(const WindowsEnvironment& env,const Lesson& after,const Lesson& metadata,const Lesson& edited,
        const state::StateData& initial,const Owner& owner,const Sample& sample,std::uint64_t sequence,
        state::StateData* accumulated=nullptr) {
    const bool solution=sample.kind=="referencia"||sample.name.ends_with("_reference");
    const bool correct=sample.kind=="valida"||solution;
    const auto& editor=block_at(after,owner.editor);
    auto data=initial;
    require(!unlocked(data,after,owner),"Reference already open");
    const auto req=request_for(env,after,editor,sample,sequence);
    auto result=run_cpp(req);
    require(result.error_utf8.empty()&&result.compilation.succeeded()&&result.execution.succeeded(),
        "Run failed "+result.error_utf8+result.compilation.stdout_bytes+result.compilation.stderr_bytes);
    require(read_text(result.run_directory/"main.cpp")==req.source_utf8,"Lost public source");
    const auto input=state::read_bytes(result.run_directory/"stdin.bin");
    require(std::string(input.begin(),input.end())==req.stdin_utf8,"Lost public input");
    const auto proof=capture_cpp_execution(req,result);
    const auto output=evaluate_cpp_output_check(*editor.output_check,proof,req.revision);
    const bool public_match=output.verdict==OutputVerdict::correct;
    const auto& feedback=public_match?proof.input_check_feedback:output.feedback;
    const bool levels=editor.input_check&&std::ranges::any_of(editor.input_check->reference_checks,cpp_level_flow);
    if(levels||(editor.input_check&&std::ranges::any_of(editor.input_check->reference_checks,cpp_digit_flow)))
        require(std::ranges::all_of(result.input_reference_evidence,[](const auto& item) {
            return item.compilation.succeeded();
        }),"A private compiler error masked the procedure check");
    require(output.verdict!=OutputVerdict::unavailable,"Missing public verdict");
    require(public_match||sample.kind=="salida","Expected a matching public answer, got "+result.execution.stdout_bytes);
    require((public_match&&(!editor.input_check||proof.input_check_correct))==correct,"Unexpected verdict "+feedback);
    if(sample.name.starts_with("p13_entero_")) {
        require(!result.input_reference_evidence.empty() &&
            std::ranges::all_of(result.input_reference_evidence,[](const auto& item) {
                return item.compilation.succeeded();
            }),"A private compiler error masked the origin check");
        if(!correct)require(feedback.contains("selección"),"Missing selection feedback: "+feedback);
    }
    if(!correct&&public_match) {
        require(!feedback.empty(),"Missing procedural feedback");
        if(sample.name=="p7_borra_destino")require(feedback.find("destino")!=feedback.npos,
            "Hidden overwrite did not identify destination "+feedback);
        if(!levels&&sample.name.ends_with("_sin_llamada"))require(feedback.find("redondearEntero")!=feedback.npos,
            "Missing conversion call not identified "+feedback);
        if(sample.name.ends_with("_sin_busqueda")||sample.name.ends_with("_busca_rechazo"))
            require(feedback.find("contiene")!=feedback.npos,"Missing lookup guidance "+feedback);
        if(sample.name=="p13_omite_vacia")
            require(feedback.contains("total")&&feedback.contains("vacía"),"Missing empty selection guidance "+feedback);
        if(sample.name.ends_with("_media_deducida")||sample.name.ends_with("_media_explicita"))
            require(feedback.contains("media"),"Missing mean return guidance "+feedback);
        if(sample.name.ends_with("_mayor_explicito")||sample.name.ends_with("_mayor_deducido"))
            require(feedback.contains("mayor"),"Missing maximum return guidance "+feedback);
        require(record_compiler_puzzle_review(data,after,editor,req,proof,feedback)&&
            compiler_puzzle_review(data,after,editor,req)==feedback,"Rejected attempt lost its review");
    }
    require(record_compiler_puzzle_case(data,after,editor,req,proof,"QA")==correct&&
        compiler_puzzle_completed(data,after,editor)==correct&&
        compiler_puzzle_case_count(data,after,editor)==(correct?1u:0u)&&
        compiler_puzzle_progress_completed(data,metadata,block_at(metadata,owner.editor))==correct&&
        unlocked(data,after,owner)==correct,"Receipt, progress or solution visibility differs");
    if(solution||sample.kind=="procedimiento")
        check_persistence(env.paths.root,data,edited,owner,req,correct,feedback);
    if(solution&&!editor.required_procedures.empty())missing_evidence(after,editor,req,result,initial);
    if(accumulated)*accumulated=std::move(data);
    std::cout<<sample.name<<" "<<(correct?"approved":"rejected")<<" "<<(correct?"":feedback)<<std::endl;
    return feedback;
}
void legacy_case(const WindowsEnvironment& env,const Lesson& before,const Lesson& after,
        const Owner& owner,const Sample& sample) {
    state::StateData data;state::prepare_lesson_state(data,before);
    const auto& old=block_at(before,owner.editor);
    const auto req=request_for(env,before,old,sample,1);
    const auto result=run_cpp(req);
    const auto proof=capture_cpp_execution(req,result);
    require(result.error_utf8.empty()&&record_compiler_puzzle_case(data,before,old,req,proof,"QA")&&
        compiler_puzzle_completed(data,before,old),"Legacy receipt not established "+result.error_utf8);
    state::Draft draft;draft.source=req.source_utf8;draft.input=req.stdin_utf8;
    state::put_draft(data,req.project_key,draft);
    state::prepare_lesson_state(data,after);
    const auto& updated=block_at(after,owner.editor);
    const auto saved=state::get_draft(data,draft_key("programming",after,updated),updated.initial_code);
    require(saved.has_saved&&saved.source==draft.source&&saved.input==draft.input&&
        !compiler_puzzle_completed(data,after,updated)&&!unlocked(data,after,owner),
        "Prior credit bypassed the procedure, or adoption lost the draft");
    std::cout<<"MIGRATION_OK"<<std::endl;
}
// A second domain uses the same evaluator without rounding, collection or lesson metadata.
void reusable_writer(const WindowsEnvironment& env) {
    CppReferenceCheck spec;
    spec.kind="operationSequence";spec.minimum=-4;spec.maximum=9;
    spec.operations={"finite","closedInterval","toInt","writeOnSuccess"};
    spec.signatures={{"medirNivel","bool",{"doubleValue","intRef"}}};
    const auto witness=[&](std::string mode,std::string output,int forced=0){
        CppReferenceCase item;
        item.standard_input="3.75";item.expected_areas={"3.75"};item.initial_destination=8;
        item.mode=mode;item.expected_outputs={output};item.forced_value=forced;
        spec.cases.push_back(item);
    };
    witness("ordinary","1/3");witness("forceInteger","1/6",6);witness("forceRejected","0/8");
    CppInputCheck check;check.reference_checks.push_back(spec);
    require(cpp_input_check_valid(check),"Rejected standalone truncation contract");
    const std::string source=R"CPP(#include <cmath>
#include <iostream>
bool medirNivel(double valor, int& nivel) {
    if (!std::isfinite(valor) || valor < -4.0 || valor > 9.0) return false;
    nivel = static_cast<int>(valor);
    return true;
}
int main() {
    double lectura{};
    int nivel{8};
    std::cin >> lectura;
    const bool valido{medirNivel(lectura, nivel)};
    std::cout << valido << "/" << nivel;
}
)CPP";
    for(bool correct:{true,false}) {
        CppRunRequest req;
        req.request_id=correct?300:301;req.revision=req.request_id;
        req.project_key="qa-truncate";req.projects_directory=env.paths.projects;
        req.input_check=check;req.source_utf8=source;req.stdin_utf8="3.75";
        if(!correct)replace_one(req.source_utf8,"if (!std::isfinite","nivel = 0; if (!std::isfinite");
        const auto result=run_cpp(req);
        const auto proof=capture_cpp_execution(req,result);
        require(result.error_utf8.empty()&&result.compilation.succeeded()&&result.execution.succeeded()&&
            result.execution.stdout_bytes=="1/3","Standalone execution failed "+result.error_utf8);
        require(proof.input_check_correct==correct&&(correct||!proof.input_check_feedback.empty()),
            "Standalone truncation verdict incorrect "+proof.input_check_feedback);
    }
    std::cout<<"REUSABLE_WRITER_OK"<<std::endl;
}
void run_matrix(const WindowsEnvironment& env,const fs::path& dir,const fs::path& manifest,
        const std::string& only,bool contrasts_only) {
    if(manifest.empty()&&(only.empty()||only=="reuse")) {
        reusable_writer(env);
        if(only=="reuse")return;
    }
    const auto before=parse_lesson_json(read_text(dir/"before.json"),"es");
    const auto after=parse_lesson_json(read_text(dir/"after.json"),"es");
    const auto edited=parse_lesson_json(read_text(dir/"edited.json"),"es");
    const auto metadata=parse_lesson_progress_metadata(after.raw_json,"es");
    contracts(before,after,metadata,dir);
    state::StateData initial;state::prepare_lesson_state(initial,before);state::prepare_lesson_state(initial,after);
    auto tests=manifest.empty()?portable_cases(dir):contrasts(manifest);
    if(!contrasts_only)for(const auto& owner:owners) {
        const auto name="p"+std::to_string(owner.page)+"_reference";
        tests.push_back({owner.page,name,"valida",owner.page==6?
            cpp_input_normalize_newlines(block_at(after,owner.editor).initial_code):reference(dir,owner.page)});
    }
    unsigned count=0;
    std::vector<std::string> failures;
    for(const auto& sample:tests) {
        if(!only.empty()&&only!=std::to_string(sample.page)&&only!=sample.name)continue;
        const auto& owner=*std::find_if(owners.begin(),owners.end(),[&](const auto& item){return item.page==sample.page;});
        std::cout<<"RUN "<<sample.name<<std::endl;
        try {
            if(sample.name=="p3_lround"&&!contrasts_only)legacy_case(env,before,after,owner,sample);
            run_sample(env,after,metadata,edited,initial,owner,sample,++count+1000);
        } catch(const std::exception& error) {
            failures.push_back(sample.name);
            std::cerr<<"FAIL "<<sample.name<<" "<<error.what()<<std::endl;
        }
    }
    require(failures.empty(),std::to_string(failures.size())+" failed variants");
    require(count>0,"No matching sample");
    std::cout<<"OPERATION_SEQUENCE_OK "<<count<<std::endl;
}

void pump() {
    MSG message{};
    while(PeekMessageW(&message,nullptr,0,0,PM_REMOVE))
        if(message.message!=WM_QUIT){TranslateMessage(&message);DispatchMessageW(&message);}
}
enum class ProcedureSuite { sequence, flow, digits, levels };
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
    std::string verify(bool passed,const std::string& source,const std::string& input,ProcedureSuite suite) const {
        const auto specific=[&](const std::string& text){
            if(passed)return true;
            if(suite==ProcedureSuite::levels)return text.contains("original");
            if(suite==ProcedureSuite::digits)return text.contains("retornos");
            if(suite==ProcedureSuite::flow)return text.contains("total")&&text.contains("vacía");
            return text.contains("destino");
        };
        require(flush_lesson_view(view),"Cannot persist reader state");
        const auto data=read_lesson_state(view);
        const auto& editor=model.pages.front().blocks.front();
        const auto feedback=edit_text(control(1004));
        require(!feedback.empty()&&specific(feedback),"Unexpected feedback "+feedback);
        require(edit_text(control(1010))==source&&edit_text(control(1015))==input,"Changed source or stdin");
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
std::string omit_empty_sum(std::string program) {
    replace_one(program,"<< total(elegidos)","<< (elegidos.empty() ? 0 : total(elegidos))");
    return program;
}
void test_reader(const WindowsEnvironment& env,const fs::path& dir,ProcedureSuite suite) {
    const auto lesson=parse_lesson_json(read_text(dir/"reader.json"),"es");
    require(lesson.pages.size()==2&&lesson.pages.front().blocks.size()==2,"Expected focused two-page reader");
    HiddenReader reader(env,lesson);reader.reopen();
    require(!reader.find(1101)&&!reader.find(1105)&&!lesson_page_state(reader.view).can_next,
        "Visible reference or open page before first attempt");
    const auto input=edit_text(reader.control(1015));
    const bool flow=suite==ProcedureSuite::flow,digits=suite==ProcedureSuite::digits;
    const bool levels=suite==ProcedureSuite::levels;
    if(flow)require(input=="0 4","Reader did not open the required empty selection");
    if(digits)require(input=="2 7","Expected both original digit inputs");
    if(levels)require(input=="4 -10 0 6 10","Expected the first level editor input");
    const auto source=levels?cpp_input_normalize_newlines(read_text(dir/"p15_referencia.cpp")):
        digits?cpp_input_normalize_newlines(read_text(dir/"p8_referencia.cpp")):
        flow?cpp_input_normalize_newlines(read_text(dir/"p13_referencia.cpp")):reference(dir,7);
    auto invalid=source;
    if(levels)replace_one(invalid,"ajustarNiveles(niveles);","auto copia=niveles; ajustarNiveles(copia); niveles=copia;");
    else if(digits)replace_one(invalid,"sumar(deIzquierda, deDerecha)","sumar(izquierda, derecha)");
    else invalid=flow?omit_empty_sum(source):hidden_mutation(source);
    for(bool correct:{false,true}) {
        const auto& program=correct?source:invalid;
        reader.compile(program);
        const auto feedback=reader.verify(correct,program,input,suite);
        const auto balance=[](HWND view){
            const auto now=std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::system_clock::now().time_since_epoch()).count();
            return attempts::balance(read_lesson_state(view),"programming",now).available;
        };
        const auto attempts_before=balance(reader.view);
        reader.reopen();
        require(reader.verify(correct,program,input,suite)==feedback&&balance(reader.view)==attempts_before,
            "Reopening altered feedback or attempts");
    }
    std::cout<<(levels?"LEVEL_FLOW_READER_OK":digits?"DIGIT_FLOW_READER_OK":flow?"FLOW_READER_OK":"OPERATION_READER_OK")<<std::endl;
}

#include "function_flow_matrix.hpp"
#include "digit_flow_matrix.hpp"
#include "level_flow_matrix.hpp"
} // namespace

int wmain(int argc,wchar_t** argv) {
    if(argc<3) {
        std::cerr<<"Usage: lgaed_operation_sequence_tests fixtures qaRoot [--flow | --digits | --levels] [--reader | "
            "[--manifest manifest.json] [--only pageOrSample] [--contrasts-only]]\n";
        return 2;
    }
    if(FAILED(OleInitialize(nullptr)))return 2;
    int result=0;
    try {
        fs::path manifest;
        std::string only;
        bool reader=false,contrasts_only=false;
        auto suite=ProcedureSuite::sequence;
        for(int i=3;i<argc;++i){
            const std::wstring_view flag=argv[i];
            if(flag==L"--reader")reader=true;
            else if(flag==L"--flow"||flag==L"--digits"||flag==L"--levels"){
                require(suite==ProcedureSuite::sequence,"Specify only one procedure suite");
                suite=flag==L"--levels"?ProcedureSuite::levels:flag==L"--flow"?ProcedureSuite::flow:ProcedureSuite::digits;
            }
            else if(flag==L"--contrasts-only")contrasts_only=true;
            else if(flag==L"--manifest"&&i+1<argc)manifest=argv[++i];
            else if(flag==L"--only"&&i+1<argc)only=winrt::to_string(argv[++i]);
            else throw std::runtime_error("Unknown or incomplete argument");
        }
        const fs::path directory=argv[1];
        const auto env=private_environment(argv[2]);
        if(reader){
            require(manifest.empty()&&only.empty()&&!contrasts_only,"Run --reader separately");
            INITCOMMONCONTROLSEX common{sizeof(common),ICC_STANDARD_CLASSES};
            require(InitCommonControlsEx(&common)!=FALSE,"Failed to initialize controls");
            test_reader(env,directory,suite);
        } else if(suite==ProcedureSuite::levels) {
            require(!contrasts_only,"Run level contrasts with --manifest");
            level_matrix::run(env,directory,manifest,only);
        } else if(suite==ProcedureSuite::digits) {
            require(!contrasts_only,"Run digit contrasts with --manifest");
            digit_matrix::run(env,directory,manifest,only);
        } else if(suite==ProcedureSuite::flow) {
            require(!contrasts_only,"A flow manifest already includes its reference programs");
            run_flow_matrix(env,directory,manifest,only);
        } else run_matrix(env,directory,manifest,only,contrasts_only);
    } catch(const winrt::hresult_error& error) {
        std::cerr<<winrt::to_string(error.message())<<std::endl;result=1;
    } catch(const std::exception& error) {
        std::cerr<<error.what()<<std::endl;result=1;
    }
    OleUninitialize();return result;
}
