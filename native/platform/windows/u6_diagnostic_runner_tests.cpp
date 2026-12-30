#include "core/u6_diagnostic_test_fixture.hpp"
#include "platform/windows/compiler_completion.hpp"
#include "platform/windows/environment.hpp"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
using namespace lgaed;using namespace lgaed::windows;using namespace lgaed::curriculum;
using namespace std::chrono_literals;
void require(bool value,std::string_view message){if(!value)throw std::runtime_error(std::string(message));}
std::string read(const std::filesystem::path& file){std::ifstream input(file,std::ios::binary);require(bool(input),"Missing captured U6 artifact");return {std::istreambuf_iterator<char>(input),{}};}
const Block& editor(const Lesson& lesson,std::string_view identity){const auto at=stable_block_position(lesson,identity);require(at.has_value(),"Missing diagnostic owner");return lesson.pages[at->page].blocks[at->block];}
void no_execution(const CppRunResult& result){require(result.execution==CppPhaseResult{}&&result.configuration==CppPhaseResult{}&&
    result.artifact.empty()&&!result.executable&&result.target_type.empty(),"A diagnostic-only project was exposed or executed");}
std::string without_code(std::string_view stream,std::string_view code){
    std::string result;
    while(!stream.empty()){
        const auto end=stream.find('\n');const auto length=end==stream.npos?stream.size():end+1;
        const auto line=stream.substr(0,length);
        if(line.find(std::string(" ")+std::string(code)+':')==line.npos)result+=line;
        stream.remove_prefix(length);
    }
    return result;
}

// The same driver accepts both in-tree counterexamples and lessons authored
// after this executable was built. Neither mode launches the student binary.
struct ProjectTrials {
    const WindowsEnvironment& env;
    std::uint64_t sequence=0;

    CppRunRequest request_for(const Block& block,const CppProjectFiles& files,
                              const std::vector<std::string>& selected) {
        CppRunRequest request;
        request.request_id=++sequence;
        request.revision=100+sequence;
        request.project_files=files;
        request.source_files=selected;
        request.source_utf8=block.initial_code;
        for(const auto& [name,source]:files)if(name=="main.cpp")request.source_utf8=source;
        request.projects_directory=env.paths.projects/L"project diagnostics";
        request.compile_timeout=60s;
        request.execution_timeout=2s;
        request.diagnostic=prepare_cpp_diagnostic_request(block,request);
        require(request.diagnostic->project.has_value(),"No project diagnostic control");
        return request;
    }

    static CppRunResult observe(const CppRunRequest& request) {
        auto result=run_cpp(request);
        no_execution(result);
        require(result.error_utf8.empty()&&result.diagnostic.has_value(),"Diagnostic tool failure "+result.error_utf8);
        return result;
    }

    // The authored repair is also submitted as an independent edit. A
    // successful build is useful feedback, never proof of the requested fault.
    void verify(const Block& block,const Lesson* lesson=nullptr) {
        const auto& check=*block.compile_check;
        const auto& goal=*check.project;
        const auto label=block.stable_id+" "+check.diagnostic;
        std::cout<<"CASE "<<label<<std::endl;
        const auto request=request_for(block,block.project_files,block.source_files);
        const auto& plan=*request.diagnostic->project;
        const bool link=check.diagnostic=="project-unselected-definition"||check.diagnostic=="project-duplicate-definition";
        require(plan.link==link&&!plan.error_codes.empty(),"Wrong diagnostic phase for "+label);
        const auto result=observe(request);
        const auto& evidence=*result.diagnostic;
        require(evidence.control.succeeded()&&evidence.control_link.succeeded()&&
                evidence.control_units.size()==plan.control_sources.size(),
                "Repair did not build and link "+label+"\n"+evidence.control.stdout_bytes+evidence.control.stderr_bytes);
        require(expected_compile_diagnostic(request,result)&&!accepted_compile_diagnostic(request,result)&&
                !different_project_diagnostic(request,result),"Unexpected evidence for "+label+"\n"+
                result.compilation.stdout_bytes+result.compilation.stderr_bytes);
        const auto has=[&](std::string_view code) {
            return std::ranges::any_of(evidence.errors,[&](const auto& item){return item.code==code;});
        };
        if(link) {
            const bool omitted=check.diagnostic=="project-unselected-definition";
            require(evidence.candidate_units.size()==request.source_files.size()&&
                    std::ranges::all_of(evidence.candidate_units,[](const auto& unit){return unit.phase.succeeded();})&&
                    evidence.candidate_link.status==CppPhaseStatus::completed&&!evidence.candidate_link.succeeded()&&
                    has(omitted?"LNK2019":"LNK2005")&&has(omitted?"LNK1120":"LNK1169"),
                    "Wrong linker failure for "+label);
            if(goal.symbols.size()>1) {
                require(plan.symbols.size()==goal.symbols.size(),"A requested symbol was lost during preparation");
                auto partial=request;
                partial.diagnostic->project->symbols.pop_back();
                require(!expected_compile_diagnostic(partial,result),"An extra unresolved symbol earned credit");
            }
        } else {
            require(!evidence.candidate_units.empty()&&evidence.candidate_units.back().source==goal.source&&
                    !evidence.candidate_units.back().phase.succeeded()&&evidence.candidate_link==CppPhaseResult{},
                    "Failed compilation was associated with another unit or reached the linker");
            if(check.diagnostic=="project-missing-header")require(has("C1083"),"Missing file did not raise C1083");
            else if(check.diagnostic!="project-conflicting-return")require(has("C3861"),"Missing name did not raise C3861");
        }
        auto invalid=result;
        ++invalid.revision;
        require(!expected_compile_diagnostic(request,invalid),"A stale capture earned credit");
        invalid=result;
        invalid.diagnostic->control_link.exit_code=1;
        require(!expected_compile_diagnostic(request,invalid)&&!different_project_diagnostic(request,invalid),
                "A failed control link was graded");

        const auto fixed=request_for(block,plan.control_files,plan.control_sources);
        const auto accepted=observe(fixed);
        require(accepted_compile_diagnostic(fixed,accepted)&&!expected_compile_diagnostic(fixed,accepted)&&
                !different_project_diagnostic(fixed,accepted)&&!expected_compile_diagnostic(fixed,result),
                "A corrected submission was not recognized or reused an old fault for "+label);
        if(lesson) {
            state::StateData data;
            state::prepare_lesson_state(data,*lesson);
            const auto before=data;
            require(!record_compiler_diagnostic_case(data,*lesson,block,fixed,accepted,"Incorrecto")&&data==before,
                    "A repaired submission earned the diagnostic receipt");
            require(record_compiler_diagnostic_case(data,*lesson,block,request,result,"Correcto")&&
                    compiler_puzzle_completed(data,*lesson,block),"Missing lesson diagnostic proof");
            const auto metadata=parse_lesson_progress_metadata(lesson->raw_json,"es");
            require(compiler_puzzle_completed(data,metadata,editor(metadata,block.stable_id)),
                    "Catalog disagrees with lesson diagnostic proof");
        }
        std::cout<<"PASS "<<label<<" / repair accepted without diagnostic credit"<<std::endl;
    }

    void different(const Block& block,const CppProjectFiles& edit,std::string_view code) {
        const auto request=request_for(block,edit,block.source_files);
        const auto result=observe(request);
        require(!expected_compile_diagnostic(request,result)&&!accepted_compile_diagnostic(request,result)&&
                different_project_diagnostic(request,result)&&
                std::ranges::any_of(result.diagnostic->errors,[&](const auto& error){return error.code==code;}),
                "An unrelated error was misclassified for "+block.stable_id+"\n"+
                result.compilation.stdout_bytes+result.compilation.stderr_bytes);
        std::cout<<"PASS unrelated "<<block.stable_id<<" "<<code<<std::endl;
    }
};

int matrix(const WindowsEnvironment& env,const std::filesystem::path& path) {
    ProjectTrials trials{env};
    const auto lesson=parse_lesson_json(read(path),"es");
    std::size_t passed=0,failed=0;
    for(const auto& page:lesson.pages)for(const auto& block:page.blocks) {
        if(block.type!=BlockType::cpp_compiler)continue;
        require(block.compile_check&&block.compile_check->project,"Expected a declarative project diagnostic");
        try {trials.verify(block,&lesson);++passed;}
        catch(const std::exception& error){++failed;std::cerr<<"FAIL "<<block.stable_id<<": "<<error.what()<<'\n';}
    }
    require(passed+failed>0,"No project diagnostic editors in the provided lesson");
    std::cout<<"Project diagnostics and repairs: "<<passed<<" passed, "<<failed<<" failed\n";
    return failed?1:0;
}

Block example(std::string id,std::string kind,ProjectDiagnosticGoal goal,CppProjectFiles files,
              std::vector<std::string> selected) {
    Block block;
    block.type=BlockType::cpp_compiler;
    block.stable_id=std::move(id);
    block.compile_check=CompileCheck{std::move(kind),"Identifica el diagnóstico del proyecto.",std::move(goal)};
    for(const auto& [name,text]:files)if(name=="main.cpp")block.initial_code=text;
    block.project_files=std::move(files);
    block.source_files=std::move(selected);
    return block;
}

int configurable_cases(const WindowsEnvironment& env) {
    ProjectTrials trials{env};
    const std::string api="#pragma once\nint subir(int);\nint bajar(int);\n";
    const std::string include="#include \"nivel.h\"\n";
    const std::string body=include+"int subir(int x){return x+1;}\nint bajar(int x){return x-1;}\n";
    const auto omitted=[&](std::string id,std::string expression,ProjectDiagnosticGoal goal) {
        return example(std::move(id),"project-unselected-definition",std::move(goal),
            {{"nivel.h",api},{"nivel.cpp",body},{"main.cpp",include+"int main(){return "+expression+";}\n"}},
            {"main.cpp"});
    };
    trials.verify(omitted("one","subir(4)",{.source="nivel.cpp",.symbol="subir"}));
    trials.verify(omitted("twice","subir(4)+subir(5)",{.source="nivel.cpp",.symbols={"subir"}}));
    trials.verify(omitted("both","subir(4)+bajar(5)",{.source="nivel.cpp",.symbols={"bajar","subir"}}));
    // These are original authored projects, not edits that lose their goal
    // before compilation. Even though adding nivel.cpp fixes the entire link,
    // the set of missing functions differs from the one being assessed.
    for(const auto& mismatch:{
            omitted("extra","subir(4)+bajar(5)",{.source="nivel.cpp",.symbol="subir"}),
            omitted("absent","subir(4)",{.source="nivel.cpp",.symbols={"subir","bajar"}})}) {
        trials.different(mismatch,mismatch.project_files,"LNK2019");
    }

    const auto client=example("other_source","project-missing-include",
        {.source="cliente.cpp",.header="nivel.h",.symbols={"subir","bajar"}},
        {{"nivel.h",api},{"nivel.cpp",body},{"main.cpp","int leer();\nint main(){return leer();}\n"},
         {"cliente.cpp","int leer(){\n int a=subir(3);\n return bajar(a);\n}\n"}},
        {"nivel.cpp","cliente.cpp","main.cpp"});
    trials.verify(client);
    auto edit=client.project_files;
    edit.back().second.insert(0,"#include \"inexistente.h\"\n");
    trials.different(client,edit,"C1083");
    edit=client.project_files;
    edit.back().second=include+edit.back().second;
    edit[2].second="int main(){return subir(3);}\n";
    trials.different(client,edit,"C3861");
    const auto missing=example("missing_declaration","project-missing-declaration",
        {.source="main.cpp",.symbol="subir",.header="nivel.h",.declaration="int subir(int x);"},
        {{"nivel.h","#pragma once\nint bajar(int);\n"},{"nivel.cpp",body},
         {"main.cpp",include+"int main(){return subir(1);}\n"}},{"nivel.cpp","main.cpp"});
    trials.verify(missing);

    // A prototype can repair compilation when the implementation still
    // doesn't exist. This is a broken assessment, not a student mistake.
    auto broken=missing;
    broken.project_files[1].second=include+"int bajar(int x){return x-1;}\n";
    const auto request=trials.request_for(broken,broken.project_files,broken.source_files);
    const auto result=trials.observe(request);
    require(result.diagnostic->control_link.status==CppPhaseStatus::completed&&
            !result.diagnostic->control_link.succeeded()&&!expected_compile_diagnostic(request,result)&&
            !accepted_compile_diagnostic(request,result)&&!different_project_diagnostic(request,result),
            "A reference with a missing definition was graded");
    std::cout<<"PASS failed control link ungraded"<<std::endl;

    const auto typo=example("repeat_typo","project-unknown-call",
        {.source="main.cpp",.actual="suibr",.expected="subir"},
        {{"nivel.h",api},{"nivel.cpp",body},{"main.cpp",include+
            "int main(){\n int x=suibr(1);\n return suibr(x);\n}\n"}},{"main.cpp","nivel.cpp"});
    trials.verify(typo);
    edit=typo.project_files;
    edit.back().second=include+"int main(){\n int x=bajra(1);\n return bajra(x);\n}\n";
    trials.different(typo,edit,"C3861");
    trials.verify(example("missing_file","project-missing-header",
        {.source="main.cpp",.actual="errata.h",.expected="nivel.h"},
        {{"nivel.h",api},{"nivel.cpp",body},{"main.cpp","#include \"errata.h\"\nint main(){return bajar(3);}\n"}},
        {"main.cpp","nivel.cpp"}));
    trials.verify(example("return_type","project-conflicting-return",
        {.source="nivel.cpp",.symbol="subir",.actual="double",.expected="int"},
        {{"nivel.h",api},{"nivel.cpp",include+"double subir(int x){return x+1;}\n"},
         {"main.cpp",include+"int main(){return subir(3);}\n"}},{"nivel.cpp","main.cpp"}));
    const auto duplicate=example("duplicate","project-duplicate-definition",
        {.symbol="subir",.header="nivel.h"},
        {{"nivel.h","#pragma once\nint subir(int x){return x+1;}\n"},{"otro.cpp",include+"int nivel(){return 1;}\n"},
         {"main.cpp",include+"int main(){return subir(3);}\n"}},{"main.cpp","otro.cpp"});
    trials.verify(duplicate);
    edit=duplicate.project_files;
    edit.front().second=api;
    trials.different(duplicate,edit,"LNK2019");
    std::cout<<"Configurable project diagnostics: "<<trials.sequence<<" MSVC evaluations, no execution.\n";
    return 0;
}
}
int main(int argc,char** argv) try {
    const std::string filter=argc>1?argv[1]:"all";
    const LaunchOptions options{ProfileId::Codex,L"u6-diagnostics-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()),false};
    auto environment=resolve_windows_environment(options);
    if(filter=="--matrix")require(argc==4,"Use --matrix lesson.json absolute-qa-directory");
    if(filter=="--generic")require(argc==2||argc==3,"Use --generic [absolute-qa-directory]");
    if(filter=="--matrix"||(filter=="--generic"&&argc==3)) {
        const std::filesystem::path root(argv[argc-1]);
        require(root.is_absolute(),"An absolute QA root is required");
        environment.paths=make_profile_paths(root,root,ProfileId::Codex,*options.qa_instance);
        require(!std::filesystem::exists(environment.paths.root),"Expected a new private QA profile");
    }
    initialize_profile_directories(environment.paths);
    if(filter=="--generic")return configurable_cases(environment);
    if(filter=="--matrix")return matrix(environment,argv[2]);
    state::StateStore store(environment.paths.root);(void)store.load();std::size_t passed=0,failed=0;std::uint64_t sequence=0;
    for(const auto& spec:test::u6_diagnostic_cases){
        if(filter!="all"&&filter!=(spec.link?"link":"compile")&&filter!=spec.diagnostic)continue;
        try {
            const auto before=test::load_pre_u6_diagnostic_lesson(spec.file);const auto lesson=test::with_u6_diagnostic(before,spec);
            const auto metadata=parse_lesson_progress_metadata(lesson.raw_json);const auto& block=editor(lesson,spec.identity);
            const auto& old=editor(before,spec.identity);const auto& projected=editor(metadata,spec.identity);
            require(block.initial_code==old.initial_code&&block.project_files==old.project_files&&block.source_files==old.source_files&&
                exercise_key(lesson,block)==exercise_key(before,old)&&draft_key("programming",lesson,block)==draft_key("programming",before,old),
                "Diagnostic adoption changed sources or saved ownership");
            state::StateData data;state::prepare_lesson_state(data,before);
            state::put_response(data,before,old,state::Response{"opaque pre-adoption flag",true});
            state::Draft draft;draft.source=block.initial_code;draft.selection_start=2;draft.selection_end=5;
            state::put_draft(data,draft_key("programming",lesson,block),draft);
            data.preferences["u6-qa-unrelated"]["retained"]=std::string(" exact\r\n保存 ");
            data.preferences["native_windows"]["u6-qa/unrelated"]=std::string("configuration preserved");
            const auto preserved=data;state::prepare_lesson_state(data,lesson);
            using namespace winrt::Windows::Data::Json;
            JsonArray rows,row;row.Append(JsonValue::CreateStringValue(winrt::to_hstring(spec.identity)));
            row.Append(JsonValue::CreateStringValue(winrt::to_hstring(spec.diagnostic)));
            row.Append(JsonValue::CreateStringValue(winrt::to_hstring(state::sha256(block.initial_code))));rows.Append(row);
            auto expected=preserved;
            expected.preferences["learning_progress"]["lesson_"+lesson.id+"_state_compile_checks_v1_es"]=winrt::to_string(rows.Stringify());
            require(data==expected&&!compiler_puzzle_completed(data,lesson,block),"Adoption changed prior data, omitted its anti-removal pin, or granted an unexecuted goal");
            const auto adopted=data;
            CppRunRequest request;request.request_id=++sequence;request.revision=100+sequence;
            request.source_utf8=block.initial_code;request.project_files=block.project_files;request.source_files=block.source_files;
            request.projects_directory=environment.paths.projects/L"Código & (diagnóstico U6)";
            request.compile_timeout=45s;request.execution_timeout=2s;request.diagnostic=prepare_cpp_diagnostic_request(block,request);
            require(request.diagnostic->project&&request.diagnostic->project->link==spec.link&&!request.diagnostic->project->error_codes.empty(),
                "A prepared U6 editor did not produce its exact phase/source objective");
            const auto result=run_cpp(request);no_execution(result);
            std::cout<<"CASE "<<spec.diagnostic<<" control="<<(result.diagnostic&&result.diagnostic->control.succeeded())<<'\n';
            require(result.error_utf8.empty()&&expected_compile_diagnostic(request,result),
                "Expected U6 rejection was not authenticated: "+result.error_utf8+result.compilation.stdout_bytes+result.compilation.stderr_bytes);
            for(const auto& [path,text]:request.project_files)require(read(result.run_directory/L"candidate/project"/path)==text,"The adapter rewrote candidate files");
            for(const auto& [path,text]:request.diagnostic->project->control_files)require(read(result.run_directory/L"control/project"/path)==text,"The adapter rewrote the minimum control");
            require(result.diagnostic->control_units.size()==request.diagnostic->project->control_sources.size(),"A fresh control translation unit was omitted");
            if(spec.link)require(result.diagnostic->candidate_units.size()==request.source_files.size()&&
                result.diagnostic->control_link.succeeded()&&result.diagnostic->candidate_link.status==CppPhaseStatus::completed,
                "A link rejection borrowed an unsuccessful compilation phase");
            else require(result.diagnostic->control_link==CppPhaseResult{}&&result.diagnostic->candidate_link==CppPhaseResult{},
                "A compilation-only objective reached the linker");
            // Reparse raw phase evidence: no old request, summary boolean,
            // altered project, missing object phase or forged error grants credit.
            auto changed=result;changed.diagnostic->expected_rejection=false;
            require(expected_compile_diagnostic(request,changed),"A summary boolean overrode captured evidence");
            changed=result;++changed.revision;require(!expected_compile_diagnostic(request,changed),"A stale capture granted credit");
            changed=result;changed.diagnostic->control_units.front().phase.exit_code=1;
            require(!expected_compile_diagnostic(request,changed)&&!different_project_diagnostic(request,changed),
                "A failed control translation unit was graded as a student result");
            changed=result;changed.diagnostic->candidate_units.front().source="other.cpp";
            require(!expected_compile_diagnostic(request,changed),"An unrelated translation unit borrowed the rejection");
            changed=result;changed.compilation.status=CppPhaseStatus::output_limit;
            require(!expected_compile_diagnostic(request,changed)&&!different_project_diagnostic(request,changed),
                "Truncated technical output was graded as a student result");
            if(std::ranges::find(request.diagnostic->project->error_codes,"C2593")!=request.diagnostic->project->error_codes.end()){
                changed=result;
                auto& last=changed.diagnostic->candidate_units.back().phase;
                last.stdout_bytes=without_code(last.stdout_bytes,"C3861");last.stderr_bytes=without_code(last.stderr_bytes,"C3861");
                changed.compilation.stdout_bytes=without_code(changed.compilation.stdout_bytes,"C3861");
                changed.compilation.stderr_bytes=without_code(changed.compilation.stderr_bytes,"C3861");
                std::erase_if(changed.diagnostic->errors,[](const auto& error){return error.code=="C3861";});
                require(!expected_compile_diagnostic(request,changed),"An ambiguous stream insertion alone replaced the required unknown-name diagnostic");
            }
            auto another=request;another.project_files.front().second+="\n// changed captured bytes";
            require(!expected_compile_diagnostic(another,result),"Different project bytes borrowed old diagnostics");
            another=request;another.diagnostic->project->link=!spec.link;
            require(!expected_compile_diagnostic(another,result),"A different phase borrowed the rejection");
            auto unearned=data;
            require(!record_compiler_diagnostic_case(unearned,lesson,block,another,result,"false")&&unearned==data,
                "A changed diagnostic plan manufactured an achievement");
            require(record_compiler_diagnostic_case(data,lesson,block,request,result,"Correcto\nDiagnóstico comprobado.")&&
                compiler_puzzle_completed(data,lesson,block)&&compiler_puzzle_completed(data,metadata,projected),
                "The fresh correct diagnostic could not earn its own lesson/catalog proof");
            for(const auto& [domain,values]:adopted.preferences)for(const auto& [key,value]:values)
                require(state::find(data,domain,key)&&*state::find(data,domain,key)==value,"Grading altered a draft, answer or unrelated preference");
            store.save(data);state::StateStore reopen(store.root().parent_path());
            require(reopen.root()==store.root()&&reopen.load()==data&&compiler_puzzle_completed(reopen.load(),lesson,block),"Diagnostic state did not reopen in its exact profile");
            auto restored=reopen.load();reset_compiler_puzzle(restored,lesson,block);
            require(!compiler_puzzle_completed(restored,lesson,block)&&restored==adopted,"Explicit diagnostic reset changed historical answers, drafts or the anti-removal pin");
            // Adding one other authored file to the model changes objective
            // ownership independently of the active draft and capture.
            auto other_lesson=lesson;auto at=stable_block_position(other_lesson,spec.identity);
            auto& other=other_lesson.pages[at->page].blocks[at->block];other.project_files.front().second+=' ';
            require(reference_objective_frame(other_lesson,other)!=reference_objective_frame(lesson,block),"A changed authored project retained the old objective identity");
            ++passed;std::cout<<"PASS "<<spec.diagnostic<<"; no execution; exact reopen/reset\n";
        }catch(const std::exception& error){++failed;std::cerr<<"FAIL "<<spec.diagnostic<<": "<<error.what()<<'\n';}
    }
    require(passed+failed>0,"Unknown U6 diagnostic selection");
    std::cout<<"U6 closed diagnostic projects: "<<passed<<" passed, "<<failed<<" failed; no GUI/audio.\n";return failed?1:0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
