// Included within the input_dependency_state_tests QA namespace.
void run_u6l8_composition_state(const std::filesystem::path& directory,bool report_only=false) {
    const auto before=parse_lesson_json(file_bytes_as_string(directory/"before.json"),"es");
    const auto after=parse_lesson_json(file_bytes_as_string(directory/"after.json"),"es");
    const auto metadata=parse_lesson_progress_metadata(after.raw_json,"es");
    const auto env=input_qa_environment(LaunchOptions{ProfileId::Codex,
        L"u6l8-composition-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()),false});
    initialize_profile_directories(env.paths);
    state::StateData data;state::prepare_lesson_state(data,before);
    std::uint64_t sequence=800;
    const auto sources=std::filesystem::path(L"C:/LGAED-QA/608lector/contrastes");
    const auto run=[&](const Lesson& lesson,const Block& editor,const std::string& file,bool expected,std::string source_override={}) {
        CppRunRequest request;
        request.request_id=++sequence;request.revision=sequence+100;
        request.project_key=draft_key("programming",lesson,editor);
        request.projects_directory=env.paths.projects;
        request.source_utf8=source_override.empty()?cpp_input_normalize_newlines(file_bytes_as_string(sources/(file+".cpp"))):std::move(source_override);
        request.stdin_utf8=editor.standard_input.value_or("");
        request.input_check=editor.input_check;request.local_int_check=editor.local_int_check;
        request.compile_timeout=std::chrono::seconds(60);request.execution_timeout=std::chrono::seconds(8);
        require(compiler_runtime_request_allowed(editor,request),"Composition runner denied contract");
        const auto result=run_cpp(request);
        const auto proof=capture_cpp_execution(request,result);
        require(result.error_utf8.empty()&&result.compilation.succeeded()&&result.execution.succeeded(),
            file+": ordinary execution failed: "+result.error_utf8+result.compilation.stderr_bytes);
        const auto& c=editor.output_check->cases.front();
        require(cpp_input_expected_output(result.execution.stdout_bytes,{c.standard_input,c.outputs}),
            file+": the public output changed");
        require(result.input_evidence.size()==request.input_check->probes.size(),file+": incomplete input probes");
        for(std::size_t i=0;i<result.input_evidence.size();++i)
            require(result.input_evidence[i].execution.succeeded()&&cpp_input_expected_output(
                result.input_evidence[i].execution.stdout_bytes,request.input_check->probes[i]),file+": private output changed");
        require(proof.input_check_correct==expected,file+": unexpected verdict: "+proof.input_check_feedback);
        require(file_bytes_as_string(result.run_directory/L"main.cpp")==request.source_utf8&&
            file_bytes_as_string(result.run_directory/L"stdin.bin")==request.stdin_utf8,file+": original evidence changed");
        if(!expected) {
            require(!proof.input_check_feedback.empty(),file+": missing diagnostic");
            const auto wanted=file.starts_with("p5")?"contenedoresNecesarios":file.starts_with("p9")?"unidadesConReserva":
                file.find("contenedores")!=file.npos?"contenedoresNecesarios":
                file.find("mostrar")!=file.npos?"mostrarPlan":
                file=="p10_antes"?"planValido":"planValido";
            require(proof.input_check_feedback.find(wanted)!=std::string::npos,file+": unnamed failed function: "+proof.input_check_feedback);
            require(record_compiler_puzzle_review(data,lesson,editor,request,proof,proof.input_check_feedback),file+": review lost");
        }
        require(record_compiler_puzzle_case(data,lesson,editor,request,proof,"QA")==expected,file+": receipt disagrees");
        std::cout<<file<<" "<<(expected?"approved":"rejected")<<" "<<proof.input_check_feedback<<"\n"<<std::flush;
        return request;
    };
    if(!report_only) {
        const auto& old=block_at(before,"block_0004_0014");
        const auto legacy=run(before,old,"p5_sin_llamada",true);
        state::Draft draft;draft.source=legacy.source_utf8;draft.input=legacy.stdin_utf8;
        draft.selection_start=1;draft.selection_end=5;
        state::put_draft(data,draft_key("programming",before,old),draft);
        require(compiler_puzzle_completed(data,before,old),"Old output-only credit was not earned");
        state::prepare_lesson_state(data,after);
        require(!compiler_puzzle_completed(data,after,block_at(after,"block_0004_0014")),"Old receipt bypassed new procedure");
        const auto saved=state::get_draft(data,draft_key("programming",after,block_at(after,"block_0004_0014")),old.initial_code);
        require(saved.has_saved&&saved.source==draft.source&&saved.input==draft.input,"Composition migration erased draft");
    } else state::prepare_lesson_state(data,after);
    for(const auto& [owner,prefix]:std::array<std::pair<std::string,std::string>,3>{{
        {"block_0004_0014","p5"},{"block_0008_0018","p9"},{"block_0009_0022","p10"}}}) {
        if(report_only&&prefix!="p10")continue;
        const auto& editor=block_at(after,owner);const auto& former=block_at(before,owner);
        require(editor.input_check&&editor.input_check==block_at(metadata,owner).input_check&&
            editor.input_check->reference_checks.size()==1&&editor.input_check->probes==former.input_check->probes&&
            same_public_cases(*former.output_check,*editor.output_check),"Composition loader lost authored cases");
        const auto variants=prefix=="p5"?std::vector<std::string>{"sin_funcion","sin_llamada"}:
            prefix=="p9"?std::vector<std::string>{"sin_funcion","sin_llamada","por_valor"}:
            std::vector<std::string>{"sin_funciones","sin_llamadas","antes","sin_contenedores","sin_mostrar","sin_definir_contenedores","sin_definir_mostrar"};
        if(!report_only)for(const auto& variant:variants)run(after,editor,prefix+"_"+variant,false);
        for(const auto& valid:{"correcta","alternativa"})run(after,editor,prefix+"_"+valid,true);
        require(compiler_puzzle_completed(data,after,editor)&&compiler_puzzle_case_count(data,after,editor)==1&&
            compiler_puzzle_progress_completed(data,metadata,block_at(metadata,owner)),"Composition did not complete one required case");
    }
    auto outside=cpp_input_normalize_newlines(file_bytes_as_string(sources/"p10_correcta.cpp"));
    const auto print=outside.find("    std::cout << \"Unidades: \"");
    const auto end=outside.find(';',print);
    require(print!=outside.npos&&end!=outside.npos,"Missing report fixture body");
    const auto statement=outside.substr(print,end-print+1);
    outside.erase(print,end-print+1);
    const auto call=outside.find("        mostrarPlan(unidades, contenedores);");
    require(call!=outside.npos,"Missing report fixture call");
    outside.insert(call+std::string("        mostrarPlan(unidades, contenedores);").size(),"\n"+statement);
    const auto& p10=block_at(after,"block_0009_0022");
    const auto last_rejected=run(after,p10,"p10_mostrar_fora",false,std::move(outside));
    const auto review=compiler_puzzle_review(data,after,p10,last_rejected);
    require(review.find("mostrarPlan")!=std::string::npos,"Named composition review not saved");
    {state::StateStore store(env.paths.root);(void)store.load();store.save(data);}
    state::StateStore reopened(env.paths.root);data=reopened.load();state::prepare_lesson_state(data,after);
    require(compiler_puzzle_review(data,after,p10,last_rejected)==review,"Named composition review lost on reopen");
    const auto revised=parse_lesson_json(file_bytes_as_string(directory/"text.json"),"es");state::prepare_lesson_state(data,revised);
    for(const auto& owner:{"block_0004_0014","block_0008_0018","block_0009_0022"})
        if(!report_only||std::string_view(owner)=="block_0009_0022")
            require(compiler_puzzle_completed(data,revised,block_at(revised,owner)),"Composition credit lost on reopening or text revision");
    std::cout<<"COMPOSITION_STATE_OK\n"<<std::flush;
}
