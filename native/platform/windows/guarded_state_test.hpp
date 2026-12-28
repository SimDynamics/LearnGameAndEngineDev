// Included from input_dependency_state_tests.cpp inside its QA namespace.
void run_u6l7_guarded_state(const std::filesystem::path& directory,bool review_only=false) {
    const auto before=parse_lesson_json(file_bytes_as_string(directory/"before.json"),"es");
    const auto after=parse_lesson_json(file_bytes_as_string(directory/"after.json"),"es");
    const auto metadata=parse_lesson_progress_metadata(after.raw_json,"es");
    const auto env=input_qa_environment(LaunchOptions{ProfileId::Codex,
        L"u6l7-guarded-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()),false});
    initialize_profile_directories(env.paths);
    state::StateData data;state::prepare_lesson_state(data,before);
    std::uint64_t sequence=600;
    const auto run=[&](const Lesson& lesson,const Block& editor,const std::string& program,bool expected,
            std::string input={},std::string wanted={}) {
        CppRunRequest request;
        request.request_id=++sequence;request.revision=sequence+100;
        request.project_key=draft_key("programming",lesson,editor);
        request.projects_directory=env.paths.projects;
        request.source_utf8=program;request.stdin_utf8=input.empty()?editor.standard_input.value_or(""):input;
        request.input_check=editor.input_check;request.local_int_check=editor.local_int_check;
        request.compile_timeout=std::chrono::seconds(60);request.execution_timeout=std::chrono::seconds(8);
        require(compiler_runtime_request_allowed(editor,request),"Guarded runner denied contract");
        const auto result=run_cpp(request);
        const auto proof=capture_cpp_execution(request,result);
        require(result.error_utf8.empty()&&result.compilation.succeeded()&&result.execution.succeeded(),
            "Ordinary guarded program failed: "+result.error_utf8+result.compilation.stderr_bytes);
        const auto found=std::ranges::find_if(editor.output_check->cases,[&](const auto& c){return c.standard_input==request.stdin_utf8;});
        require(found!=editor.output_check->cases.end(),"Guarded witness not visible");
        const auto& c=*found;
        require(cpp_input_expected_output(result.execution.stdout_bytes,{c.standard_input,c.outputs}),
            "Guarded variant changed public output");
        require(result.input_evidence.size()==request.input_check->probes.size(),"Incomplete public-private evidence");
        for(std::size_t i=0;i<result.input_evidence.size();++i)
            require(result.input_evidence[i].execution.succeeded()&&cpp_input_expected_output(
                result.input_evidence[i].execution.stdout_bytes,request.input_check->probes[i]),"Guarded variant changed private output");
        require(proof.input_check_correct==expected,"Guarded verdict disagrees: "+proof.input_check_feedback);
        if(!expected) {
            require(!proof.input_check_feedback.empty(),"Guarded rejection lacked feedback");
            if(!wanted.empty())require(proof.input_check_feedback.find(wanted)!=std::string::npos,"Unexpected specific feedback: "+proof.input_check_feedback);
            std::cout<<"Guarded diagnostic: "<<proof.input_check_feedback<<"\n"<<std::flush;
        }
        require(file_bytes_as_string(result.run_directory/L"main.cpp")==request.source_utf8&&
            file_bytes_as_string(result.run_directory/L"stdin.bin")==request.stdin_utf8&&
            file_bytes_as_string(result.run_directory/L"execution-stdout.bin")==result.execution.stdout_bytes,
            "Guarded phase replaced original evidence");
        require(record_compiler_puzzle_case(data,lesson,editor,request,proof,"QA")==expected,
            "Guarded completion differs from proof");
        if(!expected) require(record_compiler_puzzle_review(data,lesson,editor,request,proof,proof.input_check_feedback),
            "Guarded review could not persist");
        return request;
    };
    const auto source_root=std::filesystem::path(L"C:/LGAED-QA/607lector/contrastes");
    auto src=[&](const std::string& p){return cpp_input_normalize_newlines(file_bytes_as_string(source_root/(p+".cpp")));};
    if(!review_only) {
        const auto& old=block_at(before,"block_0007_0006");
        const auto legacy=run(before,old,src("p8_sin_llamadas"),true);
        state::Draft draft;draft.source=legacy.source_utf8;draft.input=legacy.stdin_utf8;
        draft.selection_start=1;draft.selection_end=5;
        state::put_draft(data,draft_key("programming",before,old),draft);
        require(compiler_puzzle_completed(data,before,old),"Former credit was not earned");
        state::prepare_lesson_state(data,after);
        require(!compiler_puzzle_completed(data,after,block_at(after,"block_0007_0006")),"Old receipt skipped new required procedure");
        const auto stored=state::get_draft(data,draft_key("programming",after,block_at(after,"block_0007_0006")),old.initial_code);
        require(stored.has_saved&&stored.source==draft.source&&stored.input==draft.input,"Guarded migration erased draft");
        for(const auto& [owner,prefix]:std::array<std::pair<std::string,std::string>,2>{{
            {"block_0007_0006","p8"},{"block_0009_0011","p10"}}}) {
            const auto& editor=block_at(after,owner);
            require(editor.input_check&&editor.input_check==block_at(metadata,owner).input_check&&
                editor.input_check->reference_checks.size()==1&&
                editor.input_check->probes==block_at(before,owner).input_check->probes&&
                editor.input_check->function_cases==block_at(before,owner).input_check->function_cases&&
                same_public_cases(*block_at(before,owner).output_check,*editor.output_check),"Loader/metadata lost guarded contract");
            for(const auto& variant:(prefix=="p8"?std::vector<std::string>{"sin_llamadas","antes","resto_antes"}:
                    std::vector<std::string>{"sin_llamadas","antes","omite_informe"})) {
                run(after,editor,src(prefix+"_"+variant),false);
                std::cout<<prefix<<" "<<variant<<" rejected\n"<<std::flush;
            }
            run(after,editor,src(prefix+"_correcta"),true);
            require(compiler_puzzle_completed(data,after,editor)&&compiler_puzzle_case_count(data,after,editor)==1&&
                compiler_puzzle_progress_completed(data,metadata,block_at(metadata,owner)),
                "Correct guarded solution did not complete or changed required case count");
            std::cout<<prefix<<" approved\n"<<std::flush;
        }
    } else state::prepare_lesson_state(data,after);
    // Exercise the actual reader capture path with the authored optional input
    // and the distinct missing-definition, missing-call and unused-result cases.
    const auto extra=std::filesystem::path(L"C:/LGAED-QA/editorial608-integra");
    const auto& p8=block_at(after,"block_0007_0006");
    const auto& p10=block_at(after,"block_0009_0011");
    auto extra_source=[&](const std::string& file){return cpp_input_normalize_newlines(file_bytes_as_string(extra/(file+".cpp")));};
    if(!review_only) {
        run(after,p8,src("p8_sin_llamadas"),false,"120 12","Llama a repartoValido");
        run(after,p8,src("p8_antes"),false,"120 12","antes de llamar a cajasCompletas");
        run(after,p8,src("p8_resto_antes"),false,"120 12","%");
        run(after,p8,extra_source("p8_ignora_resultado"),false,"120 12","cajasCompletas");
        run(after,p10,extra_source("p10_sin_informe"),false,"18 5 3 3","informeCorrecto");
    }
    run(after,p10,src("p10_antes"),false,"26 13 2 0","13");
    const auto last_rejected=run(after,p10,extra_source("p10_ignora_resultado"),false,"18 5 3 3","informeCorrecto");
    const auto review=compiler_puzzle_review(data,after,p10,last_rejected);
    require(review.find("informeCorrecto")!=std::string::npos,"Named guarded review not saved");
    {state::StateStore store(env.paths.root);(void)store.load();store.save(data);}
    state::StateStore reopened(env.paths.root);data=reopened.load();state::prepare_lesson_state(data,after);
    require(compiler_puzzle_review(data,after,p10,last_rejected)==review,"Named guarded review lost on reopen");
    if(!review_only)for(const auto& owner:{"block_0007_0006","block_0009_0011"})
        require(compiler_puzzle_completed(data,after,block_at(after,owner)),"Verified guarded receipt lost on reopen");
    if(!review_only&&std::filesystem::exists(directory/"text.json")) {
        const auto revised=parse_lesson_json(file_bytes_as_string(directory/"text.json"),"es");
        state::prepare_lesson_state(data,revised);
        for(const auto& owner:{"block_0007_0006","block_0009_0011"})
            require(compiler_puzzle_completed(data,revised,block_at(revised,owner)),"Text-only edit lost guarded receipt");
    }
    std::cout<<"GUARDED_STATE_OK\n"<<std::flush;
}
