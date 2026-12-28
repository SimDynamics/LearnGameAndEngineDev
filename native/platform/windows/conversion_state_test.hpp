// Isolated native Windows regression for U6L10.
void run_u6l10_conversion_state(const std::filesystem::path& directory,bool valid_only=false,bool adversaries=false) {
    const auto before=parse_lesson_json(file_bytes_as_string(directory/"before.json"),"es");
    const auto after=parse_lesson_json(file_bytes_as_string(directory/"after.json"),"es");
    const auto metadata=parse_lesson_progress_metadata(after.raw_json,"es");
    const auto env=input_qa_environment(LaunchOptions{ProfileId::Codex,
        L"u6l10-conversion-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()),false});
    initialize_profile_directories(env.paths);
    state::StateData data;state::prepare_lesson_state(data,before);
    std::uint64_t sequence=1000;
    const auto sources=std::filesystem::path(L"C:/LGAED-QA/610lector/contrastes");
    const auto new_sources=std::filesystem::path(L"C:/LGAED-QA/610lector/nuevos");
    const auto editorial=std::filesystem::path(L"C:/LGAED-QA/editorial610-cpp");
    auto run=[&](const Lesson& lesson,const Block& editor,std::string name,std::string src,bool expected,bool public_match=true) {
        CppRunRequest req;req.request_id=++sequence;req.revision=sequence+100;
        req.project_key=draft_key("programming",lesson,editor);req.projects_directory=env.paths.projects;
        req.source_utf8=cpp_input_normalize_newlines(src);req.stdin_utf8=editor.output_check->cases.front().standard_input;
        req.input_check=editor.input_check;req.local_int_check=editor.local_int_check;
        req.compile_timeout=std::chrono::seconds(60);req.execution_timeout=std::chrono::seconds(8);
        require(compiler_runtime_request_allowed(editor,req),name+": runner denied contract");
        auto result=run_cpp(req);auto proof=capture_cpp_execution(req,result);
        require(result.error_utf8.empty()&&result.compilation.succeeded()&&result.execution.succeeded(),
            name+": public phase failed: "+result.error_utf8+result.compilation.stdout_bytes+result.compilation.stderr_bytes);
        const auto& c=editor.output_check->cases.front();
        if(public_match)require(cpp_input_expected_output(result.execution.stdout_bytes,{c.standard_input,c.outputs}),name+": public output changed");
        require(file_bytes_as_string(result.run_directory/L"main.cpp")==req.source_utf8&&
            file_bytes_as_string(result.run_directory/L"stdin.bin")==req.stdin_utf8,name+": public source/input lost");
        if(expected&&editor.input_check&&!proof.input_check_correct)
            for(const auto& v:result.input_reference_evidence)
                std::cout<<"QA private compile="<<v.compilation.succeeded()<<" execution="<<v.execution.succeeded()<<" "<<
                    v.compilation.stdout_bytes<<" "<<v.compilation.stderr_bytes<<" "<<v.execution.stderr_bytes<<" stdout="<<v.execution.stdout_bytes<<"\n";
        if(public_match&&editor.input_check)require(proof.input_check_correct==expected,name+": unexpected private verdict: "+proof.input_check_feedback);
        if(!expected&&public_match){
            require(!proof.input_check_feedback.empty(),name+": missing review");
            if(name=="p8_borra_destino")require(proof.input_check_feedback.find("despu")!=proof.input_check_feedback.npos&&
                proof.input_check_feedback.find("destino")!=proof.input_check_feedback.npos,name+": destination diagnosis missing");
            if(name.ends_with("sin_vector"))require(proof.input_check_feedback.find("vector<int>")!=proof.input_check_feedback.npos,name+": vector diagnosis missing");
            if(name=="p10_ignora_respuesta")require(proof.input_check_feedback.find("Usa la respuesta")!=proof.input_check_feedback.npos,name+": ignored response diagnostic missing");
            if(name=="p11_ignora_destino")require(proof.input_check_feedback.find("entero que guarda")!=proof.input_check_feedback.npos,name+": ignored destination diagnostic missing");
            require(record_compiler_puzzle_review(data,lesson,editor,req,proof,proof.input_check_feedback),name+": review lost");
        }
        require(record_compiler_puzzle_case(data,lesson,editor,req,proof,"QA")==expected,name+": receipt disagrees");
        std::cout<<name<<" "<<(expected?"approved":"rejected")<<" "<<proof.input_check_feedback<<"\n"<<std::flush;return req;
    };
    if(adversaries){
        state::prepare_lesson_state(data,after);
        auto alter=[&](std::string file,std::string_view from,std::string_view to) {
            auto src=cpp_input_normalize_newlines(file_bytes_as_string(directory/file));const auto i=src.find(from);
            require(i!=src.npos,"Adversary fixture not found");src.replace(i,from.size(),to);return src;
        };
        auto p10=alter("p10_correcta.cpp","const bool aceptado{convertirEntero(cambio, destino)};",
            "convertirEntero(cambio, destino); const bool aceptado{std::isfinite(cambio) && cambio >= -100 && cambio <= 100 && std::trunc(cambio)==cambio};");
        run(after,block_at(after,"block_0009_0012"),"p10_ignora_respuesta",p10,false);
        auto p11=alter("p11_correcta.cpp","enteros.push_back(destino);","enteros.push_back(static_cast<int>(cambio));");
        run(after,block_at(after,"block_0010_0016"),"p11_ignora_destino",p11,false);
        auto p12=alter("p12_correcta.cpp","<< conservados;","<< true;");
        run(after,block_at(after,"block_0011_0013"),"p12_ignora_comparacion",p12,false);
        auto p8=alter("p8_correcta.cpp","if (vuelta != origen) {","if (vuelta != origen) {\n        const int guardado{destino};\n        destino = candidato;\n        destino = guardado;");
        run(after,block_at(after,"block_0007_0014"),"p8_escribe_y_disimula",p8,false);
        std::cout<<"CONVERSION_ADVERSARIES_OK\n"<<std::flush;return;
    }
    const auto& old=block_at(before,"block_0005_0012");
    if(!valid_only){
        const auto legacy=run(before,old,"p6_legacy_fixed",file_bytes_as_string(sources/"p6_fijo.cpp"),true);
        state::Draft draft;draft.source=legacy.source_utf8;draft.input=legacy.stdin_utf8;
        draft.selection_start=1;draft.selection_end=5;state::put_draft(data,draft_key("programming",before,old),draft);
        require(compiler_puzzle_completed(data,before,old),"Legacy output credit not established");state::prepare_lesson_state(data,after);
        const auto& updated=block_at(after,"block_0005_0012");
        require(!compiler_puzzle_completed(data,after,updated),"Old stdout credit bypassed conversion");
        const auto saved=state::get_draft(data,draft_key("programming",after,updated),old.initial_code);
        require(saved.has_saved&&saved.source==draft.source&&saved.input==draft.input,"Migration erased draft");
    }else state::prepare_lesson_state(data,after);
    const std::array<std::pair<std::string,std::string>,5> owners{{
        {"block_0005_0012","p6"},{"block_0007_0014","p8"},{"block_0009_0012","p10"},
        {"block_0010_0016","p11"},{"block_0011_0013","p12"}}};
    for(const auto& [owner,prefix]:owners){
        const auto& e=block_at(after,owner);const auto& former=block_at(before,owner);
        require(e.input_check&&e.input_check==block_at(metadata,owner).input_check&&e.input_check->reference_checks.size()==1&&
            same_public_cases(*former.output_check,*e.output_check)&&
            (former.input_check?e.input_check->probes==former.input_check->probes:e.input_check->probes.empty()),"Authored cases changed");
        if(!valid_only){
            const auto variants=prefix=="p8"?std::vector<std::string>{"sin_funcion","sin_llamada","borra_destino"}:
                prefix=="p11"||prefix=="p12"?std::vector<std::string>{"sin_funcion","sin_llamada","sin_copia","sin_vector"}:
                std::vector<std::string>{"fijo"};
            for(const auto& name:variants){
                run(after,e,prefix+"_"+name,file_bytes_as_string(sources/(prefix+"_"+name+".cpp")),false);
                require(!compiler_puzzle_completed(data,after,e),prefix+": wrong solution credited");
            }
        }
        run(after,e,prefix+"_correcta",file_bytes_as_string(directory/(prefix+"_correcta.cpp")),true);
        if(prefix=="p8"||prefix=="p11"||prefix=="p12")
            run(after,e,prefix+"_alternativa",file_bytes_as_string(editorial/(prefix+"_alternativa.cpp")),true);
        require(compiler_puzzle_completed(data,after,e)&&compiler_puzzle_case_count(data,after,e)==1&&
            compiler_puzzle_progress_completed(data,metadata,block_at(metadata,owner)),prefix+": one mandatory case not credited");
    }
    if(!valid_only){
        // The nine pre-existing rejections are replayed with exactly the authored probe sets.
        const std::array<std::tuple<std::string,std::string,bool>,9> old_rejections{{
            {"block_0003_0012","p4_tolerancia",false},{"block_0006_0014","p7_tolerancia",true},
            {"block_0006_0014","p7_limite_3",true},{"block_0007_0014","p8_tolerancia",true},
            {"block_0007_0014","p8_limite_2",true},{"block_0010_0016","p11_tolerancia",true},
            {"block_0010_0016","p11_limite_2",true},{"block_0010_0016","p11_limite_3",true},
            {"block_0011_0013","p12_tolerancia",false}}};
        for(const auto& [owner,name,newer]:old_rejections)
            run(after,block_at(after,owner),name,file_bytes_as_string((newer?new_sources:sources)/(name+".cpp")),false,false);
        const auto& p12=block_at(after,"block_0011_0013");
        const auto req=run(after,p12,"p12_sin_vector",file_bytes_as_string(sources/"p12_sin_vector.cpp"),false);
        const auto review=compiler_puzzle_review(data,after,p12,req);require(review.find("vector<int>")!=review.npos,"Missing report review");
        state::Draft draft;draft.source=req.source_utf8;draft.input=req.stdin_utf8;draft.selection_start=1;draft.selection_end=5;
        state::put_draft(data,draft_key("programming",after,p12),draft);
        const auto saved_data=data;
        {state::StateStore store(env.paths.root);(void)store.load();store.save(data);}
        state::StateStore reopened(env.paths.root);data=reopened.load();
        require(data==saved_data,"Reopening changed attempts or progress");
        state::prepare_lesson_state(data,after);require(compiler_puzzle_review(data,after,p12,req)==review,"Report review lost on reopening");
        const auto saved=state::get_draft(data,draft_key("programming",after,p12),p12.initial_code);
        require(saved.has_saved&&saved.source==draft.source&&saved.input==draft.input&&saved.selection_end==5,"Draft or selection lost");
    }
    const auto revised=parse_lesson_json(file_bytes_as_string(directory/"text.json"),"es");state::prepare_lesson_state(data,revised);
    for(const auto& [owner,prefix]:owners)require(compiler_puzzle_completed(data,revised,block_at(revised,owner)),prefix+": credit lost by text-only revision");
    std::cout<<"CONVERSION_STATE_OK\n"<<std::flush;
}
