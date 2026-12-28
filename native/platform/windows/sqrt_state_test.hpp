// Included in the isolated Windows input-dependency QA executable.
void run_u6l9_sqrt_state(const std::filesystem::path& directory,bool valid_only=false,bool adversaries=false) {
    const auto before=parse_lesson_json(file_bytes_as_string(directory/"before.json"),"es");
    const auto after=parse_lesson_json(file_bytes_as_string(directory/"after.json"),"es");
    const auto metadata=parse_lesson_progress_metadata(after.raw_json,"es");
    const auto env=input_qa_environment(LaunchOptions{ProfileId::Codex,
        L"u6l9-sqrt-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()),false});
    initialize_profile_directories(env.paths);
    state::StateData data;state::prepare_lesson_state(data,before);
    std::uint64_t sequence=900;
    const auto sources=std::filesystem::path(L"C:/LGAED-QA/609lector/contrastes");
    const auto editorial=std::filesystem::path(L"C:/LGAED-QA/editorial609-cpp");
    auto run=[&](const Lesson& lesson,const Block& editor,std::string name,std::string src,bool expected){
        CppRunRequest req;req.request_id=++sequence;req.revision=sequence+100;
        req.project_key=draft_key("programming",lesson,editor);
        req.projects_directory=env.paths.projects;req.source_utf8=cpp_input_normalize_newlines(src);
        req.stdin_utf8=editor.output_check->cases.front().standard_input;req.input_check=editor.input_check;
        req.local_int_check=editor.local_int_check;
        req.compile_timeout=std::chrono::seconds(60);req.execution_timeout=std::chrono::seconds(8);
        require(compiler_runtime_request_allowed(editor,req),name+": runner denied contract");
        auto result=run_cpp(req);auto proof=capture_cpp_execution(req,result);
        require(result.error_utf8.empty()&&result.compilation.succeeded()&&result.execution.succeeded(),
            name+": public phase failed: "+result.error_utf8+result.compilation.stderr_bytes);
        const auto& c=editor.output_check->cases.front();
        require(cpp_input_expected_output(result.execution.stdout_bytes,{c.standard_input,c.outputs}),
            name+": public output changed");
        require(file_bytes_as_string(result.run_directory/L"main.cpp")==req.source_utf8&&
            file_bytes_as_string(result.run_directory/L"stdin.bin")==req.stdin_utf8,name+": public source/input lost");
        if(editor.input_check&&proof.input_check_correct!=expected) {
            for(const auto& v:result.input_reference_evidence)
                std::cout<<"QA private phase compile="<<v.compilation.succeeded()<<" execution="<<v.execution.succeeded()<<" "<<v.compilation.stdout_bytes<<" "<<v.compilation.stderr_bytes<<" "<<v.execution.stderr_bytes<<" stdout="<<v.execution.stdout_bytes<<"\n";
        }
        require(!editor.input_check||proof.input_check_correct==expected,name+": unexpected verdict: "+proof.input_check_feedback);
        if(!expected){
            require(!proof.input_check_feedback.empty(),name+": missing review");
            require(record_compiler_puzzle_review(data,lesson,editor,req,proof,proof.input_check_feedback),name+": review lost");
        }
        require(record_compiler_puzzle_case(data,lesson,editor,req,proof,"QA")==expected,name+": receipt disagrees");
        std::cout<<name<<" "<<(expected?"approved":"rejected")<<" "<<proof.input_check_feedback<<"\n"<<std::flush;
        return req;
    };
    if(adversaries){
        state::prepare_lesson_state(data,after);
        auto alter=[&](std::string file,std::string_view from,std::string_view to) {
            auto src=cpp_input_normalize_newlines(file_bytes_as_string(directory/file));
            const auto i=src.find(from);require(i!=src.npos,"Adversary fixture not found");
            src.replace(i,from.size(),to);return src;
        };
        auto p5=alter("p5_correcta.cpp","return false;","destino = 5.0; return false;");
        run(after,block_at(after,"block_0004_0022"),"p5_rechazo_escribe_5",p5,false);
        auto p7=alter("p7_correcta.cpp","const bool aceptada{calcularLado(area, lado)};",
            "calcularLado(area, lado); const bool aceptada{true};");
        run(after,block_at(after,"block_0006_0004"),"p7_ignora_respuesta",p7,false);
        auto p10=alter("p10_correcta.cpp","const bool aceptada{calcularLado(area, lado)};",
            "calcularLado(area, lado); const bool aceptada{std::isfinite(area) && area >= 0 && area <= 100};");
        run(after,block_at(after,"block_0009_0010"),"p10_ignora_respuesta",p10,false);
        auto p12=alter("p12_correcta.cpp","aceptada && lado <= 2.5","aceptada && std::sqrt(area) <= 2.5");
        run(after,block_at(after,"block_0011_0009"),"p12_ignora_longitud",p12,false);
        auto comparison=alter("p10_correcta.cpp","<< conservados;","<< true;");
        run(after,block_at(after,"block_0009_0010"),"p10_ignora_comparacion",comparison,false);
        std::cout<<"SQRT_ADVERSARIES_OK\\n"<<std::flush;
        return;
    }
    const auto& old=block_at(before,"block_0004_0022");
    if(!valid_only){
        const auto legacy=run(before,old,"p5_legacy_fixed",file_bytes_as_string(sources/"p5_fijo.cpp"),true);
        state::Draft draft;draft.source=legacy.source_utf8;draft.input=legacy.stdin_utf8;
        draft.selection_start=1;draft.selection_end=5;state::put_draft(data,draft_key("programming",before,old),draft);
        require(compiler_puzzle_completed(data,before,old),"Legacy output credit not established");
        state::prepare_lesson_state(data,after);
        const auto& updated=block_at(after,"block_0004_0022");
        require(!compiler_puzzle_completed(data,after,updated),"Old stdout credit bypassed new sqrt check");
        const auto saved=state::get_draft(data,draft_key("programming",after,updated),old.initial_code);
        require(saved.has_saved&&saved.source==draft.source&&saved.input==draft.input,"Migration erased draft");
    }else state::prepare_lesson_state(data,after);
    const std::array<std::pair<std::string,std::string>,5> owners{{
        {"block_0004_0022","p5"},{"block_0006_0004","p7"},{"block_0009_0010","p10"},
        {"block_0010_0014","p11"},{"block_0011_0009","p12"}}};
    for(const auto& [owner,prefix]:owners){
        const auto& e=block_at(after,owner);const auto& former=block_at(before,owner);
        require(e.input_check&&e.input_check==block_at(metadata,owner).input_check&&
            e.input_check->reference_checks.size()==1&&same_public_cases(*former.output_check,*e.output_check)&&
            (former.input_check?e.input_check->probes==former.input_check->probes:e.input_check->probes.empty()),"Authoring cases not conserved");
        if(!valid_only){
            const auto variants=prefix=="p11"||prefix=="p12"?
                std::vector<std::string>{"sin_funciones","sin_llamada","sin_copia","calculo_anticipado","area_directa"}:
                std::vector<std::string>{"fijo"};
            for(const auto& name:variants){
                run(after,e,prefix+"_"+name,file_bytes_as_string(sources/(prefix+"_"+name+".cpp")),false);
                require(!compiler_puzzle_completed(data,after,e),prefix+": wrong solution credited");
            }
        }
        run(after,e,prefix+"_correcta",file_bytes_as_string(directory/(prefix+"_correcta.cpp")),true);
        if(prefix=="p11"||prefix=="p12")
            run(after,e,prefix+"_alternativa",file_bytes_as_string(editorial/(prefix+"_alternativa.cpp")),true);
        require(compiler_puzzle_completed(data,after,e)&&compiler_puzzle_case_count(data,after,e)==1&&
            compiler_puzzle_progress_completed(data,metadata,block_at(metadata,owner)),prefix+": one mandatory case not credited");
    }
    const auto& p12=block_at(after,"block_0011_0009");
    if(!valid_only){
        const auto req=run(after,p12,"p12_sin_copia_reopen",file_bytes_as_string(sources/"p12_sin_copia.cpp"),false);
        const auto review=compiler_puzzle_review(data,after,p12,req);
        require(review.find("copia")!=review.npos,"Copy diagnosis missing");
        state::Draft draft;draft.source=req.source_utf8;draft.input=req.stdin_utf8;
        state::put_draft(data,draft_key("programming",after,p12),draft);
        {state::StateStore store(env.paths.root);(void)store.load();store.save(data);}
        state::StateStore reopened(env.paths.root);data=reopened.load();state::prepare_lesson_state(data,after);
        require(compiler_puzzle_review(data,after,p12,req)==review,"Copy diagnosis lost after reopening");
        const auto saved=state::get_draft(data,draft_key("programming",after,p12),p12.initial_code);
        require(saved.has_saved&&saved.source==draft.source&&saved.input==draft.input,"Wrong draft lost after reopening");
    }
    const auto revised=parse_lesson_json(file_bytes_as_string(directory/"text.json"),"es");state::prepare_lesson_state(data,revised);
    for(const auto& [owner,prefix]:owners)require(compiler_puzzle_completed(data,revised,block_at(revised,owner)),prefix+": credit lost by text-only revision");
    std::cout<<"SQRT_STATE_OK\n"<<std::flush;
}
