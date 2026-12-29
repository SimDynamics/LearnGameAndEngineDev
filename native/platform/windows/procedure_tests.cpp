// Data-driven Windows acceptance runner. The lesson, all trials and the
// private QA root are independent of the application and the user's profile.
#include "procedure_test_support.hpp"
#include "core/cpp_plan_source.hpp"

#include <charconv>
#include <map>
#include <set>

namespace {
using namespace lgaed::procedure_test;

void definition_feedback() {
    using namespace lgaed::curriculum;
    CppReferenceCheck ref;
    ref.kind="procedure";ref.preserve="none";ref.revision=1;
    auto& fn=ref.procedure.functions.emplace_back();
    fn.name="calcular";fn.return_type="int";
    const auto expect=[&](const CppProjectFiles& sources,std::string_view expected){
        cpp_plan::Program program;
        std::vector<cpp_plan::Edit> edits;
        std::string feedback;
        const bool accepted=cpp_plan::check_source(program,sources,ref,edits,&feedback);
        require(!accepted&&feedback==expected,"Expected "+std::string(expected)+" but got "+feedback);
    };
    expect({{"","int calcular(); int main(){}"}},
        "Falta la definición de la función calcular. Escribe su cuerpo para que el programa pueda llamarla.");
    expect({{"","int calcular(){return 1;} int calcular(){return 2;} int main(){}"}},
        "Hay varias definiciones de la función calcular. Conserva una sola definición.");
    fn.name="Datos::calcular";
    expect({{"","int calcular(){return 1;} int main(){}"}},
        "Falta la definición de la función Datos::calcular. Escribe su cuerpo en el espacio de nombres Datos para que el programa pueda llamarla.");
    fn.name="calcular";fn.file="datos.cpp";
    ref.procedure.source_files={"inicio.cpp","datos.cpp"};
    expect({{"inicio.cpp","int main(){}"},{"datos.cpp","int calcular();"}},
        "Falta la definición de la función calcular. Escribe su cuerpo en el archivo datos.cpp para que el programa pueda llamarla.");
    expect({{"inicio.cpp","int calcular(){return 1;} int main(){}"},{"datos.cpp","int calcular();"}},
        "La función calcular está definida en otro archivo. Mueve su definición a datos.cpp.");
}

struct Trial {
    std::string activity;
    Sample sample;
    std::string detected,hint;
    bool approved() const {return sample.kind=="referencia"||sample.kind=="valida";}
};

struct Options {
    fs::path folder,profile,historical;
    std::vector<fs::path> manifests;
    std::string only;
    bool reader=false;
    unsigned shard=1,parts=1;
};
unsigned positive(std::string_view text) {
    unsigned value=0;
    const auto end=text.data()+text.size();
    const auto [next,error]=std::from_chars(text.data(),end,value);
    require(error==std::errc{}&&next==end&&value>0,"Expected a positive integer");
    return value;
}
Options options(int argc,wchar_t** argv) {
    require(argc>=3,"Usage: lgaed_procedure_tests fixtures qaRoot [--manifest file.json]... "
        "[--only activityOrName] [--shard i/n] [--reader] [--historical lesson.json]");
    Options args;
    args.folder=argv[1];args.profile=argv[2];
    for(int i=3;i<argc;++i) {
        const std::wstring_view flag=argv[i];
        if(flag==L"--manifest"&&i+1<argc)args.manifests.emplace_back(argv[++i]);
        else if(flag==L"--only"&&i+1<argc)args.only=winrt::to_string(argv[++i]);
        else if(flag==L"--reader")args.reader=true;
        else if(flag==L"--historical"&&i+1<argc)args.historical=argv[++i];
        else if(flag==L"--shard"&&i+1<argc) {
            const auto split=winrt::to_string(argv[++i]);
            const auto slash=split.find('/');
            require(slash!=split.npos,"Expected --shard i/n");
            args.shard=positive(split.substr(0,slash));args.parts=positive(split.substr(slash+1));
            require(args.shard<=args.parts,"Shard out of bounds");
        } else throw std::runtime_error("Unknown or incomplete argument");
    }
    require(!args.reader||args.parts==1,"The reader needs a full pair of contrasting answers");
    require(args.historical.empty()||(!args.reader&&args.parts==1&&args.only.empty()),
        "Historical coverage must run the complete set of editors");
    if(args.manifests.empty())args.manifests.push_back(args.folder/"samples.json");
    return args;
}

// Project patches supply only edited files. Keep the author's path order
// and the exact source selection, even when it omits a definition.
Sample project_sample(const Lesson& lesson,const Block& editor,const JsonObject& patches,
        int page,const std::string& name,const std::string& kind) {
    Sample sample{page,name,kind,editor.initial_code,editor.project_files};
    for(const auto& field:patches) {
        const auto path=winrt::to_string(field.Key());
        const auto it=std::ranges::find(sample.files,path,&CppProjectFiles::value_type::first);
        require(it!=sample.files.end(),"Unknown file "+path+" in "+name);
        const auto value=field.Value();
        const auto text=value.ValueType()==winrt::Windows::Data::Json::JsonValueType::String
            ?winrt::to_string(value.GetString())
            :block_at(lesson,winrt::to_string(value.GetObject().GetNamedString(L"referenceBlock"))).code;
        require(!text.empty(),"Missing file content for "+path);
        it->second=cpp_input_normalize_newlines(text);
    }
    validate_cpp_project(sample.files,editor.source_files);
    const auto client=std::ranges::find(sample.files,"main.cpp",&CppProjectFiles::value_type::first);
    sample.source=(client==sample.files.end()?sample.files.front():*client).second;
    return sample;
}

std::vector<Trial> trials(const Options& args,const Lesson& lesson) {
    std::vector<Trial> rows;
    std::set<std::string> names;
    for(const auto& manifest:args.manifests) {
        const auto records=JsonObject::Parse(winrt::to_hstring(read_text(manifest)));
        require(records.Size()>0,"Empty trial manifest");
        for(const auto& entry:records) {
            const auto record=entry.Value().GetObject();
            const auto get=[&](const wchar_t* key){return winrt::to_string(record.GetNamedString(key,L""));};
            const auto name=winrt::to_string(entry.Key()),kind=get(L"kind"),id=get(L"activity");
            require(!name.empty()&&names.insert(name).second,"Duplicate sample "+name);
            require(kind=="referencia"||kind=="valida"||kind=="procedimiento"||kind=="salida"||kind=="insuficiente",
                "Unknown expected verdict "+name);
            const auto& block=block_at(lesson,id);
            require(block.type==BlockType::cpp_compiler&&block.output_check&&!block.output_check->cases.empty(),
                "Sample does not address an output editor "+id);
            const auto page=static_cast<int>(stable_block_position(lesson,id)->page+1);
            require(record.GetNamedNumber(L"page",page)==page,"Unexpected sample page "+name);
            auto source=get(L"source");
            if(record.HasKey(L"path")) {
                fs::path path(record.GetNamedString(L"path").c_str());
                require(source.empty()&&path.extension()==L".cpp","Expected a single C++ source "+name);
                if(path.is_relative())path=manifest.parent_path()/path;
                source=read_text(path);
                require(state::sha256(source)==get(L"sha256"),"Unexpected source digest "+name);
            }
            const auto detected=get(L"detectada");
            require(detected.empty()||(kind=="salida"?(detected=="obligatoria"||detected=="privada")
                :detected=="ninguna"),"Invalid expected detection phase "+name);
            if(!block.project_files.empty()) {
                require(source.empty()&&record.HasKey(L"files"),"Expected files for "+name);
                rows.push_back({id,project_sample(lesson,block,record.GetNamedObject(L"files"),page,name,kind),
                    detected,get(L"hint")});
            } else {
                require(!source.empty()&&!record.HasKey(L"files"),"Missing program "+name);
                rows.push_back({id,{page,name,kind,cpp_input_normalize_newlines(source)},detected,get(L"hint")});
            }
        }
    }
    // Do not rely on the order of an IMap when partitioning an external matrix.
    std::ranges::sort(rows,{},[](const Trial& trial){return trial.sample.name;});
    return rows;
}

void contracts(const Lesson& before,const Lesson& after,const Lesson& metadata,const fs::path& folder,
               const std::vector<Trial>& rows) {
    std::set<std::string> seen;
    std::size_t cases=0,probes=0,hints=0,explanations=0;
    for(const auto& row:rows) {
        if(!seen.insert(row.activity).second)continue;
        const auto& editor=block_at(after,row.activity);
        const auto& prior=block_at(before,row.activity);
        const auto& projected=block_at(metadata,row.activity);
        require(editor.input_check==projected.input_check&&editor.required_procedures==projected.required_procedures&&
            cpp_procedures_present(editor.required_procedures,editor.input_check),"Incomplete contract "+row.activity);
        require(prior.output_check&&editor.initial_code==prior.initial_code&&editor.standard_input==prior.standard_input&&
            prior.project_files==editor.project_files&&prior.source_files==editor.source_files&&
            prior.output_check->input_comparison==editor.output_check->input_comparison&&
            prior.output_check->cases.size()==editor.output_check->cases.size(),"Changed public editor "+row.activity);
        for(std::size_t i=0;i<editor.output_check->cases.size();++i) {
            const auto& old=prior.output_check->cases[i];
            const auto& item=editor.output_check->cases[i];
            require(same_output_case_requirements(old,item)&&old.explanation==item.explanation&&
                std::ranges::equal(old.review_feedback,item.review_feedback,[](const auto& a,const auto& b) {
                    return a.outputs==b.outputs&&a.text==b.text;
                }),"Changed case or feedback "+row.activity);
            CppRunRequest request;request.stdin_utf8=item.standard_input;
            require(compiler_input_is_optional(editor,request)==(i!=0),"Changed mandatory case "+row.activity);
            // Exercise the feedback selector independently. These synthetic
            // output samples never enter the runtime evidence or receipt path.
            FreshExecution sample;
            sample.compilation_succeeded=sample.execution_succeeded=sample.execution_completed=true;
            sample.exit_code=item.exit_code;sample.standard_input=item.standard_input;sample.executable=item.executable;
            for(const auto& rule:item.review_feedback)for(const auto& output:rule.outputs) {
                sample.standard_output=output;
                const auto feedback=evaluate_cpp_output_check(*editor.output_check,sample,sample.source_revision);
                require(feedback.verdict==OutputVerdict::incorrect&&feedback.feedback==rule.text,
                    "Output rule did not select its hint "+row.activity);
            }
            if(!item.explanation.empty())for(const auto& output:item.outputs) {
                sample.standard_output=output;
                const auto feedback=evaluate_cpp_output_check(*editor.output_check,sample,sample.source_revision);
                require(feedback.verdict==OutputVerdict::correct&&feedback.feedback==item.explanation,
                    "Output rule did not select its explanation "+row.activity);
            }
            ++cases;hints+=item.review_feedback.size();
            if(!item.explanation.empty())++explanations;
        }
        if(prior.input_check&&!prior.input_check->probes.empty())require(editor.input_check&&
            prior.input_check->probes==editor.input_check->probes,"Lost private cases "+row.activity);
        if(editor.input_check)probes+=editor.input_check->probes.size();
    }
    const auto invalid=folder/"invalid";
    if(fs::is_directory(invalid))for(const auto& file:fs::directory_iterator(invalid))
        if(file.path().extension()==L".json")reject_in_both_loaders(read_text(file.path()),file.path().filename().string());
    std::cout<<"CONTRACTS_OK editors="<<seen.size()<<" cases="<<cases<<" probes="<<probes
             <<" hints="<<hints<<" explanations="<<explanations<<std::endl;
}

// When two editors share a page, a successful second answer must not reveal
// its solution until both editors have been completed.
void check_access(const Lesson& lesson,const state::StateData& data) {
    const auto completed=[&](const Block& block){return compiler_puzzle_completed(data,lesson,block);};
    const auto proofs=compiler_completion_snapshot(lesson,completed);
    for(const auto& relation:lesson.reference_after)for(const auto& id:relation.blocks) {
        const auto pos=stable_block_position(lesson,id);
        require(pos.has_value(),"Missing reference "+id);
        const auto& page=lesson.pages.at(pos->page);
        bool allowed=proofs.at(relation.activity);
        for(std::size_t i=0;i<pos->block;++i)
            if(compiler_requires_completion(page.blocks[i])&&!completed(page.blocks[i]))allowed=false;
        require(compiler_reference_available(lesson,pos->page,page.blocks.at(pos->block),proofs,completed)==allowed,
            "Incorrect access to "+id);
    }
}
state::StateData reopen(const fs::path& root,const state::StateData& data) {
    {state::StateStore store(root);(void)store.load();store.save(data);}
    state::StateStore reader(root);
    auto reopened=reader.load();
    require(reopened==data,"Changed persisted responses, drafts, attempts or receipts");
    return reopened;
}
void public_run(const CppRunRequest& request,const CppRunResult& result) {
    if(result.private_file_busy||!result.error_utf8.empty()) {
        std::string detail=result.error_utf8;
        for(const auto& probe:result.input_reference_evidence)
            if(!probe.compilation.succeeded())detail+="\n"+probe.compilation.stdout_bytes+probe.compilation.stderr_bytes;
        throw std::runtime_error("Environment failure "+detail);
    }
    require(result.compilation.succeeded()&&result.execution.succeeded(),"Public run failed "+
        result.compilation.stdout_bytes+result.compilation.stderr_bytes+result.execution.stderr_bytes);
    if(request.project_files.empty()) {
        require(read_text(result.run_directory/"main.cpp")==request.source_utf8,"Public source not restored");
    } else {
        for(const auto& [path,code]:request.project_files) {
            const auto bytes=state::read_bytes(result.run_directory/"project"/winrt::to_hstring(path).c_str());
            require(std::string(bytes.begin(),bytes.end())==code,"Public project file changed: "+path);
        }
        const auto objects=result.run_directory/"objects";
        require(fs::is_regular_file(result.artifact),"Missing linked executable");
        for(std::size_t i=0;i<request.source_files.size();++i) {
            const auto object=objects/(std::to_string(i)+".obj");
            require(fs::is_regular_file(object),"Missing separate object for "+request.source_files[i]);
            require(read_text(object).find("lgref_")==std::string::npos,
                "Private observer in public object for "+request.source_files[i]);
        }
        require(!fs::exists(objects/(std::to_string(request.source_files.size())+".obj")),"Unexpected extra object");
        require(read_text(result.artifact).find("LGAED_FLOW_lgref_")==std::string::npos,
            "Private observer in public executable");
    }
    const auto stdin_bytes=state::read_bytes(result.run_directory/"stdin.bin");
    require(std::string(stdin_bytes.begin(),stdin_bytes.end())==request.stdin_utf8,"Standard input not restored");
    for(const auto& evidence:result.input_reference_evidence) {
        require(evidence.compilation.succeeded(),"Private compiler error masked the verdict "+
            evidence.compilation.stdout_bytes+evidence.compilation.stderr_bytes);
        require(evidence.execution.status==CppPhaseStatus::completed&&evidence.execution.exit_code.has_value(),
            "Incomplete private execution masked the verdict");
    }
}

struct Counts {
    unsigned references=0,valid=0,procedure=0,visible=0,hidden=0,insufficient=0;
    unsigned total() const {return references+valid+procedure+visible+hidden+insufficient;}
};

// Reuse the exact public controls and references from an earlier lesson.
// Only incomplete output projects require patches in the external JSON.
void historical(const WindowsEnvironment& env,const Options& args) {
    const auto lesson=parse_lesson_json(read_text(args.historical),"es");
    const auto metadata=parse_lesson_progress_metadata(lesson.raw_json,"es");
    const auto rows=trials(args,lesson);
    state::StateData data;
    state::prepare_lesson_state(data,lesson);
    unsigned outputs=0,diagnostics=0,cases=0,omitted=0;
    std::uint64_t sequence=100;
    for(const auto& page:lesson.pages)for(const auto& editor:page.blocks) {
        if(editor.type!=BlockType::cpp_compiler)continue;
        const auto& id=editor.stable_id;
        std::cout<<"RUN "<<id<<" sources=";
        for(const auto& path:editor.source_files)std::cout<<path<<",";
        std::cout<<std::endl;
        if(editor.compile_check) {
            CppRunRequest req;
            req.request_id=++sequence;req.revision=sequence;
            req.project_key=draft_key("programming",lesson,editor);
            req.projects_directory=env.paths.projects;
            req.source_utf8=editor.initial_code;
            req.project_files=editor.project_files;req.source_files=editor.source_files;
            req.diagnostic=prepare_cpp_diagnostic_request(editor,req);
            req.compile_timeout=std::chrono::seconds(60);
            const auto result=run_cpp(req);
            require(expected_compile_diagnostic(req,result)&&result.diagnostic&&
                record_compiler_diagnostic_case(data,lesson,editor,req,result,editor.compile_check->explanation),
                "Expected intentional diagnostic "+id+" "+result.error_utf8+result.compilation.stdout_bytes+
                result.compilation.stderr_bytes);
            for(const auto& [path,code]:req.project_files) {
                if(!is_cpp_source_file(path)||std::ranges::find(req.source_files,path)!=req.source_files.end())continue;
                require(std::ranges::none_of(result.diagnostic->candidate_units,
                    [&](const auto& unit){return unit.source==path;}),"Unexpected linked source "+path);
                ++omitted;
                std::cout<<"OMITTED "<<path<<std::endl;
            }
            ++diagnostics;
            std::cout<<"DIAGNOSTIC_OK "<<editor.compile_check->diagnostic<<" "
                     <<(req.diagnostic->project&&req.diagnostic->project->link?"link":"compile")<<std::endl;
        } else {
            const auto it=std::ranges::find(rows,id,&Trial::activity);
            require(it!=rows.end()&&it->approved()&&editor.output_check,"Missing reference for "+id);
            ++outputs;
            for(const auto& test:editor.output_check->cases) {
                auto req=request_for(env,lesson,editor,it->sample,++sequence);
                req.stdin_utf8=test.standard_input;
                const auto result=run_cpp(req);
                public_run(req,result);
                const auto proof=capture_cpp_execution(req,result);
                require(evaluate_cpp_output_check(*editor.output_check,proof,req.revision).verdict==OutputVerdict::correct,
                    "Unexpected result for "+id+" input "+test.standard_input+" output "+result.execution.stdout_bytes);
                if(&test==&editor.output_check->cases.front())
                    require(record_compiler_puzzle_case(data,lesson,editor,req,proof,"QA"),
                        "No credit for first public case "+id);
                ++cases;
            }
            std::cout<<"OUTPUT_OK "<<id<<" cases="<<editor.output_check->cases.size()<<std::endl;
        }
        data=reopen(env.paths.root,data);
        require(compiler_puzzle_completed(data,lesson,editor)&&
            compiler_puzzle_progress_completed(data,metadata,block_at(metadata,id)),"Lost completion "+id);
    }
    require(outputs==rows.size()&&outputs+diagnostics>0,"Incomplete historical coverage");
    std::cout<<"HISTORICAL_OK editors="<<outputs+diagnostics<<" outputs="<<outputs<<" cases="<<cases
             <<" diagnostics="<<diagnostics<<" omitted="<<omitted<<std::endl;
}

// Replacing one translation unit invalidates the old execution even when
// revision, client, standard input and public output coincide.
void project_recheck(const Lesson& lesson,const Block& editor,const CppRunRequest& request,
        const CppRunResult& original,const state::StateData& initial) {
    auto edited=request;
    const auto unit=std::ranges::find_if(edited.project_files,[&](const auto& file) {
        return file.first!="main.cpp"&&std::ranges::find(edited.source_files,file.first)!=edited.source_files.end();
    });
    if(unit==edited.project_files.end())return;
    unit->second+="\n// Another translation unit changed.\n";
    const auto old=capture_cpp_execution(request,original);
    auto data=initial;
    require(!record_compiler_puzzle_case(data,lesson,editor,edited,old,"QA")&&
        !compiler_puzzle_completed(data,lesson,editor),"Changed file reused old receipt");
    const auto stale=capture_cpp_execution(edited,original);
    require(!compiler_independent_checks_satisfied(editor,stale),"Changed file reused old evidence");
    auto result=run_cpp(edited);
    public_run(edited,result);
    const auto fresh=capture_cpp_execution(edited,result);
    require(compiler_independent_checks_satisfied(editor,fresh)&&
        record_compiler_puzzle_case(data,lesson,editor,edited,fresh,"QA"),"Rejected fresh attempt");
    result.input_reference_evidence=original.input_reference_evidence;
    const auto mixed=capture_cpp_execution(edited,result);
    require(!compiler_independent_checks_satisfied(editor,mixed),"Changed file borrowed private evidence");
    std::cout<<"PROJECT_RECHECK_OK "<<editor.stable_id<<" "<<unit->first<<std::endl;
}

std::string exercise(const WindowsEnvironment& env,const Lesson& lesson,const Lesson& metadata,
        const Trial& row,std::uint64_t sequence,state::StateData& data,Counts& counts) {
    const auto& editor=block_at(lesson,row.activity);
    const auto req=request_for(env,lesson,editor,row.sample,sequence);
    require(!compiler_puzzle_completed(data,lesson,editor),"Unexpected pre-existing credit "+row.activity);
    auto result=run_cpp(req);
    public_run(req,result);
    const auto proof=capture_cpp_execution(req,result);
    const auto output=evaluate_cpp_output_check(*editor.output_check,proof,req.revision);
    const bool matched=output.verdict==OutputVerdict::correct;
    // A public output with no custom hint only gets the reader's verdict.
    // A procedure violation must always carry its own specific guidance.
    const auto feedback=matched?proof.input_check_feedback:output.feedback.empty()?"Incorrecto":output.feedback;
    require(output.verdict!=OutputVerdict::unavailable,"Missing public verdict");
    if(row.sample.kind=="insuficiente"){
        require(matched&&proof.procedure_verdict==ProcedureVerdict::insufficient&&
                !compiler_independent_checks_satisfied(editor,proof)&&!feedback.empty()&&
                !record_compiler_puzzle_review(data,lesson,editor,req,proof,feedback)&&
                !record_compiler_puzzle_case(data,lesson,editor,req,proof,"QA")&&
                !compiler_puzzle_completed(data,lesson,editor),"Expected neutral uncredited observation "+feedback);
        ++counts.insufficient;
        return feedback;
    }
    if(row.sample.kind=="procedimiento")
        require(proof.procedure_verdict==ProcedureVerdict::contradicted,
            "Expected a proved contradiction, got "+proof.procedure_reason+" "+feedback);
    if(row.approved()&&editor.input_check&&std::ranges::any_of(editor.input_check->reference_checks,
            [](const auto& ref){return ref.kind=="procedure";}))
        require(proof.procedure_verdict==ProcedureVerdict::accredited,"Missing positive evidence "+proof.procedure_reason+" "+feedback);
    require((matched&&compiler_independent_checks_satisfied(editor,proof))==row.approved(),
        "Unexpected verdict "+feedback);
    require(matched||row.sample.kind=="salida","Unexpected public mismatch "+result.execution.stdout_bytes);
    if(matched&&editor.input_check) {
        const auto& probes=editor.input_check->probes;
        require(result.input_evidence.size()==probes.size(),"Missing private input executions");
        bool private_match=true;
        for(std::size_t i=0;i<probes.size();++i) {
            const auto& item=result.input_evidence[i];
            require(item.execution.succeeded()&&item.standard_input==probes[i].standard_input,
                "Failed private input execution");
            if(!cpp_input_expected_output(item.execution.stdout_bytes,probes[i]))private_match=false;
        }
        require(private_match==(row.sample.kind!="salida"),"Wrong private rejection phase");
    }
    if(row.sample.kind=="salida") {
        require(row.detected.empty()||row.detected==(matched?"privada":"obligatoria"),"Wrong output rejection phase");
        if(matched)++counts.hidden;else ++counts.visible;
    } else if(row.sample.kind=="procedimiento")++counts.procedure;
    else if(row.sample.kind=="referencia")++counts.references;
    else ++counts.valid;

    if(!row.approved()) {
        require(!feedback.empty()&&feedback.contains(row.hint)&&!feedback.contains("LGAED_")&&
            !feedback.contains("main.cpp")&&!feedback.contains("forceResult")&&
            !feedback.contains("no se completaron las comprobaciones"),"Unusable guidance "+feedback);
        require(record_compiler_puzzle_review(data,lesson,editor,req,proof,feedback)&&
            compiler_puzzle_review(data,lesson,editor,req)==feedback,"Missing stored hint "+feedback);
    }
    if(row.sample.kind=="referencia"&&editor.input_check&&!editor.input_check->reference_checks.empty()&&
       !editor.required_procedures.empty()) {
        if(!req.project_files.empty())project_recheck(lesson,editor,req,result,data);
        missing_evidence(lesson,editor,req,result,data);
    }
    require(record_compiler_puzzle_case(data,lesson,editor,req,proof,"QA")==row.approved()&&
        compiler_puzzle_completed(data,lesson,editor)==row.approved()&&
        compiler_puzzle_case_count(data,lesson,editor)==(row.approved()?1u:0u)&&
        compiler_puzzle_progress_completed(data,metadata,block_at(metadata,row.activity))==row.approved(),
        "Inconsistent execution receipt or progress");
    check_access(lesson,data);
    state::Draft draft;draft.source=req.source_utf8;draft.input=req.stdin_utf8;draft.selection_start=1;draft.selection_end=5;
    state::put_draft(data,req.project_key,draft);
    if(!row.approved()) {
        const auto saved=reopen(env.paths.root,data);
        require(compiler_puzzle_review(saved,lesson,editor,req)==feedback,"Lost hint on reopening");
    }
    return feedback;
}

void free_trial(const WindowsEnvironment& env,const Lesson& lesson,const Trial& row,const JsonObject& test,
                const state::StateData& initial,const state::StateData& approved) {
    const auto& editor=block_at(lesson,row.activity);
    auto request=request_for(env,lesson,editor,row.sample,8000);
    request.stdin_utf8=winrt::to_string(test.GetNamedString(L"standardInput"));
    CppInputProbe expected;expected.standard_input=request.stdin_utf8;
    for(const auto& item:test.GetNamedArray(L"outputs"))expected.outputs.push_back(winrt::to_string(item.GetString()));
    require(compiler_input_is_optional(editor,request)&&compiler_runtime_request_allowed(editor,request),
        "Unavailable free input "+row.activity);
    const auto result=run_cpp(request);
    public_run(request,result);
    const auto proof=capture_cpp_execution(request,result);
    require(cpp_input_expected_output(result.execution.stdout_bytes,expected)&&
        evaluate_cpp_output_check(*editor.output_check,proof,request.revision).verdict==OutputVerdict::unavailable,
        "Unexpected free output or grade "+row.activity);
    for(bool earned:{false,true}) {
        auto data=earned?approved:initial;
        require(!record_compiler_puzzle_case(data,lesson,editor,request,proof,"QA")&&
            compiler_puzzle_completed(data,lesson,editor)==earned,"Free input modified credit");
    }
    std::cout<<"FREE_OK "<<row.activity<<std::endl;
}

void changes(const WindowsEnvironment& env,const fs::path& folder,const Lesson& lesson,
        const std::vector<const Trial*>& refs,const state::StateData& receipts,const Block* question) {
    auto data=reopen(env.paths.root,receipts);
    const auto verify=[&](const Lesson& current,const std::string& changed) {
        state::prepare_lesson_state(data,current);
        const auto projection=parse_lesson_progress_metadata(current.raw_json,"es");
        if(question) {
            const auto saved=state::get_response(data,current,block_at(current,question->stable_id));
            require(saved&&saved->correct&&saved->answer==question->answers.front(),"Changed earlier response");
        }
        require(attempts::number(data,"reserve_programming",0)==3.5,"Lost attempt balance");
        for(const auto* row:refs) {
            const auto& id=row->activity;
            const auto& editor=block_at(current,id);
            const bool kept=id!=changed;
            require(compiler_puzzle_completed(data,current,editor)==kept&&
                compiler_puzzle_progress_completed(data,projection,block_at(projection,id))==kept&&
                compiler_puzzle_case_count(data,current,editor)==(kept?1u:0u),"Unexpected revalidation "+id);
            const auto draft=state::get_draft(data,draft_key("programming",current,editor),editor.initial_code);
            require(draft.has_saved&&draft.source==row->sample.source&&
                draft.input==editor.output_check->cases.front().standard_input&&
                draft.selection_start==1&&draft.selection_end==5,"Lost draft "+id);
        }
        check_access(current,data);
    };
    verify(lesson,{});
    if(fs::exists(folder/"edited.json"))verify(parse_lesson_json(read_text(folder/"edited.json"),"es"),{});
    if(!fs::exists(folder/"revised.json"))return;
    const auto revised=parse_lesson_json(read_text(folder/"revised.json"),"es");
    const Trial* changed=nullptr;
    for(const auto* row:refs) {
        const auto& old=block_at(lesson,row->activity);
        const auto& next=block_at(revised,row->activity);
        if(old.input_check==next.input_check&&old.required_procedures==next.required_procedures)continue;
        require(!changed,"Expected a single modified objective");
        changed=row;
    }
    require(changed,"No reference solution for the revised objective");
    verify(revised,changed->activity);
    Counts counts;
    exercise(env,revised,parse_lesson_progress_metadata(revised.raw_json,"es"),*changed,8100,data,counts);
    data=reopen(env.paths.root,data);
    verify(revised,{});
    std::cout<<"REVISION_OK changed="<<changed->activity<<" retained="<<(refs.size()-1)<<std::endl;
}

void reproduce(const WindowsEnvironment& env,const Lesson& before,const Lesson& after,const Trial& bad) {
    state::StateData data;
    state::prepare_lesson_state(data,before);
    const auto& old=block_at(before,bad.activity);
    const auto req=request_for(env,before,old,bad.sample,8500);
    const auto result=run_cpp(req);
    public_run(req,result);
    const auto proof=capture_cpp_execution(req,result);
    require(record_compiler_puzzle_case(data,before,old,req,proof,"QA")&&
        compiler_puzzle_completed(data,before,old),"Expected baseline false positive "+bad.sample.name);
    state::Draft draft;draft.source=req.source_utf8;draft.input=req.stdin_utf8;
    state::put_draft(data,req.project_key,draft);
    state::prepare_lesson_state(data,after);
    const auto& editor=block_at(after,bad.activity);
    const auto saved=state::get_draft(data,draft_key("programming",after,editor),editor.initial_code);
    require(!compiler_puzzle_completed(data,after,editor)&&saved.has_saved&&saved.source==draft.source&&
        saved.input==draft.input,"Legacy credit or draft migration failed");
    std::cout<<"BASELINE_OK approved_before="<<bad.sample.name<<" revalidation_required=1"<<std::endl;
}

void reader_trial(const WindowsEnvironment& env,const Options& args,const Lesson& after,const std::vector<Trial>& rows) {
    const auto filtered=[&](const Trial& row){return args.only.empty()||row.activity==args.only||row.sample.name==args.only;};
    const auto bad=std::ranges::find_if(rows,[&](const Trial& row){
        return filtered(row)&&row.sample.kind=="procedimiento";
    });
    require(bad!=rows.end(),"Expected a procedural contrast for the reader");
    const auto good=std::ranges::find_if(rows,[&](const Trial& row) {
        return row.activity==bad->activity&&row.approved();
    });
    require(good!=rows.end(),"Expected a valid retry for the same editor");
    const auto focused=args.folder/"reader.json";
    const auto model=fs::exists(focused)?parse_lesson_json(read_text(focused),"es"):after;
    const auto& editor=model.pages.at(0).blocks.at(0);
    const auto& actual=block_at(after,bad->activity);
    require(model.pages.size()>=2&&model.pages.front().blocks.size()==2&&editor.output_check&&
        editor.input_check==actual.input_check&&editor.required_procedures==actual.required_procedures&&
        editor.initial_code==actual.initial_code&&editor.project_files==actual.project_files&&
        editor.source_files==actual.source_files,"Expected focused editor and solution on page one");
    const auto& input=editor.output_check->cases.front().standard_input;
    INITCOMMONCONTROLSEX common{sizeof(common),ICC_STANDARD_CLASSES};
    require(InitCommonControlsEx(&common)!=FALSE,"Cannot initialize controls");
    HiddenReader reader(env,model);reader.reopen();
    require(!reader.find(1101)&&!reader.find(1105)&&!lesson_page_state(reader.view).can_next,
        "Reference visible before successful attempt");
    const auto balance=[](HWND view){
        const auto now=std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        return attempts::balance(read_lesson_state(view),"programming",now).available;
    };
    reader.check_incomplete(good->sample.source);
    for(const auto* row:{&*bad,&*good}) {
        auto req=request_for(env,model,editor,row->sample,8700);
        const auto result=run_cpp(req);
        public_run(req,result);
        const auto proof=capture_cpp_execution(req,result);
        require(evaluate_cpp_output_check(*editor.output_check,proof,req.revision).verdict==OutputVerdict::correct&&
            compiler_independent_checks_satisfied(editor,proof)==row->approved(),"Unexpected reader contrast");
        const auto specific=[&](const std::string& text) {
            const auto& explanation=editor.output_check->cases.front().explanation;
            if(!explanation.empty()&&text.contains(explanation)!=row->approved())return false;
            return row->approved()||(!proof.input_check_feedback.empty()&&text.contains(proof.input_check_feedback));
        };
        // Project samples in the hidden reader change the client only.
        for(const auto& [path,code]:row->sample.files)if(path!="main.cpp")
            require(std::ranges::find(editor.project_files,std::pair{path,code})!=editor.project_files.end(),
                "The hidden reader requires a client-only edit: "+path);
        reader.compile(row->sample.source);
        const auto feedback=reader.verify(row->approved(),row->sample.source,input,specific);
        const auto attempts_before=balance(reader.view);
        reader.reopen();
        require(reader.verify(row->approved(),row->sample.source,input,specific)==feedback&&
            balance(reader.view)==attempts_before,"Reopening altered hint or attempts");
        if(!row->sample.files.empty()) {
            const auto saved=state::string_value(read_lesson_state(reader.view),"cpp_lesson_drafts",req.project_key+"/project");
            const auto project=JsonObject::Parse(winrt::to_hstring(saved));
            CppProjectFiles files;std::vector<std::string> sources;
            for(const auto& value:project.GetNamedArray(L"files")) {
                const auto file=value.GetObject();
                files.emplace_back(winrt::to_string(file.GetNamedString(L"path")),winrt::to_string(file.GetNamedString(L"code")));
            }
            for(const auto& value:project.GetNamedArray(L"sources"))sources.push_back(winrt::to_string(value.GetString()));
            require(files==row->sample.files&&sources==editor.source_files&&
                project.GetNamedString(L"selected")==L"main.cpp","Project draft or active tab lost on reopen");
        }
        std::cout<<"READER "<<row->sample.name<<" "<<feedback<<std::endl;
    }
    reader.check_incomplete(good->sample.source);
    std::cout<<"PROCEDURE_READER_OK"<<std::endl;
}

void run(const Options& args) {
    definition_feedback();
    const auto env=private_environment(args.profile);
    if(!args.historical.empty())return historical(env,args);
    const auto lesson=parse_lesson_json(read_text(args.folder/"after.json"),"es");
    const auto metadata=parse_lesson_progress_metadata(lesson.raw_json,"es");
    const auto baseline=args.folder/"before.json";
    const auto before=fs::exists(baseline)?parse_lesson_json(read_text(baseline),"es"):lesson;
    const auto rows=trials(args,lesson);
    contracts(before,lesson,metadata,args.folder,rows);
    if(args.reader)return reader_trial(env,args,lesson,rows);

    state::StateData initial;
    state::prepare_lesson_state(initial,before);
    const Block* question=nullptr;
    for(const auto& page:before.pages)for(const auto& block:page.blocks)
        if(!question&&block.type==BlockType::output_prediction&&!block.answers.empty())question=&block;
    if(question) {
        state::Response answer;answer.correct=true;answer.answer=question->answers.front();
        state::put_response(initial,before,*question,answer);
    }
    initial.preferences["attempt_reserve_seconds_test"]["reserve_programming"]=3.5;
    state::prepare_lesson_state(initial,lesson);
    check_access(lesson,initial);
    const bool complete=args.only.empty()&&args.parts==1;
    const auto free_file=args.folder/"free.json";
    const auto free_cases=fs::exists(free_file)?JsonObject::Parse(winrt::to_hstring(read_text(free_file))):JsonObject{};
    auto accumulated=initial;
    std::vector<const Trial*> refs;
    unsigned failures=0,selected=0,free_checked=0;
    Counts counts;
    bool reproduced=false;
    for(const auto& row:rows) {
        if(!args.only.empty()&&row.activity!=args.only&&row.sample.name!=args.only)continue;
        if(++selected%args.parts!=args.shard%args.parts)continue;
        const auto& name=row.sample.name;
        std::cout<<"RUN "<<name<<std::endl;
        try {
            if(!reproduced&&fs::exists(baseline)&&row.sample.kind=="procedimiento"&&
                block_at(before,row.activity).required_procedures.empty()) {
                reproduced=true;
                reproduce(env,before,lesson,row);
            }
            const bool ref=row.sample.kind=="referencia";
            auto data=ref?accumulated:initial;
            const auto feedback=exercise(env,lesson,metadata,row,9000+selected,data,counts);
            if(ref) {
                refs.push_back(&row);
                accumulated=std::move(data);
                const auto key=winrt::to_hstring(row.activity);
                if(free_cases.HasKey(key)) {
                    free_trial(env,lesson,row,free_cases.GetNamedObject(key),initial,accumulated);
                    ++free_checked;
                }
            }
            std::cout<<name<<" "<<(row.approved()?"approved":row.sample.kind=="insuficiente"?"insufficient":"rejected")<<" "<<feedback<<std::endl;
        } catch(const winrt::hresult_error& e) {
            ++failures;std::cerr<<"FAIL "<<name<<" "<<winrt::to_string(e.message())<<std::endl;
        } catch(const std::exception& e) {
            ++failures;std::cerr<<"FAIL "<<name<<" "<<e.what()<<std::endl;
        }
    }
    require(failures==0,std::to_string(failures)+" failed trials");
    require(counts.total()>0,"No selected samples");
    if(complete&&!refs.empty()) {
        require(free_checked==free_cases.Size(),"Incomplete free-input coverage");
        changes(env,args.folder,lesson,refs,accumulated,question);
    }
    std::cout<<"PROCEDURE_MATRIX_OK shard="<<args.shard<<"/"<<args.parts<<" total="<<counts.total()
             <<" procedure="<<counts.procedure<<" visible="<<counts.visible<<" hidden="<<counts.hidden
             <<" valid="<<counts.valid<<" references="<<counts.references<<" free="<<free_checked
             <<" insufficient="<<counts.insufficient<<std::endl;
}
} // namespace

int wmain(int argc,wchar_t** argv) {
    if(FAILED(OleInitialize(nullptr)))return 2;
    int result=0;
    try {
        run(options(argc,argv));
    } catch(const winrt::hresult_error& error) {
        std::cerr<<winrt::to_string(error.message())<<std::endl;result=1;
    } catch(const std::exception& error) {
        std::cerr<<error.what()<<std::endl;result=1;
    }
    OleUninitialize();return result;
}
