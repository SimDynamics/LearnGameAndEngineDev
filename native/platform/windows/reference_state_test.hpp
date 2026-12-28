// Included from input_dependency_state_tests.cpp inside its QA namespace.
void run_u6_reference_state(const std::filesystem::path& directory,int lesson_number) {
    require(lesson_number==5||lesson_number==6,"Unsupported reference lesson");
    const auto before=parse_lesson_json(file_bytes_as_string(directory/"before.json"),"es");
    const auto after=parse_lesson_json(file_bytes_as_string(directory/"after.json"),"es");
    const auto metadata=parse_lesson_progress_metadata(after.raw_json,"es");
    struct Case {std::string_view owner,reference;};
    const std::array<Case,4> reading{{{"block_0002_0021","block_0002_0030"},
        {"block_0003_0019","block_0003_0028"},{"block_0005_0019","block_0005_0029"},
        {"block_0007_0016","block_0007_0026"}}};
    const std::array<Case,4> writing{{{"block_0004_0006","block_0004_0017"},
        {"block_0007_0007","block_0007_0010"},{"block_0011_0010","block_0011_0012"},
        {"block_0013_0010","block_0013_0020"}}};
    const auto& cases=lesson_number==5?reading:writing;
    const auto env=input_qa_environment(LaunchOptions{ProfileId::Codex,
        L"u6l"+std::to_wstring(lesson_number)+L"-references-"+std::to_wstring(GetCurrentProcessId())+
        L"-"+std::to_wstring(GetTickCount64()),false});
    initialize_profile_directories(env.paths);
    state::StateData data;state::prepare_lesson_state(data,before);
    std::uint64_t sequence=200;
    const auto run=[&](const Lesson& lesson,const Block& editor,const std::string& program,
                       bool should_credit,bool review=false,bool require_private_trace=false) {
        CppRunRequest request;
        request.request_id=++sequence;request.revision=sequence+100;
        request.project_key=draft_key("programming",lesson,editor);
        request.projects_directory=env.paths.projects;
        request.source_utf8=program;request.stdin_utf8=editor.standard_input.value_or("");
        request.input_check=editor.input_check;
        request.local_int_check=editor.local_int_check;
        request.compile_timeout=std::chrono::seconds(60);request.execution_timeout=std::chrono::seconds(8);
        require(compiler_runtime_request_allowed(editor,request),"Reference runner denied authored contract");
        const auto result=run_cpp(request);
        const auto proof=capture_cpp_execution(request,result);
        require(result.error_utf8.empty()&&result.compilation.succeeded()&&result.execution.succeeded(),
            "Reference ordinary program failed: "+result.error_utf8+
            result.compilation.stdout_bytes+result.compilation.stderr_bytes);
        const auto& public_case=editor.output_check->cases.front();
        require(cpp_input_expected_output(result.execution.stdout_bytes,
            {public_case.standard_input,public_case.outputs}),
            "Equivalent reference variant changed public output: "+editor.stable_id);
        require(!editor.local_int_check||proof.local_int_check_correct,
            "Published local-int contract lost or failed alongside reference contract");
        if(request.input_check) {
            require(result.input_evidence.size()==request.input_check->probes.size(),
                "Incomplete ordinary input evidence");
            for(std::size_t j=0;j<result.input_evidence.size();++j)
                require(result.input_evidence[j].execution.succeeded()&&
                    cpp_input_expected_output(result.input_evidence[j].execution.stdout_bytes,
                        request.input_check->probes[j]),"A variant changed a published private input output");
            require(proof.input_check_correct==should_credit,
                "Reference verdict disagrees: "+editor.stable_id+" / "+proof.input_check_feedback+
                (result.input_reference_evidence.empty()?" / no reference trace":
                    result.input_reference_evidence.front().compilation.stdout_bytes+
                    result.input_reference_evidence.front().compilation.stderr_bytes+
                    result.input_reference_evidence.front().execution.stderr_bytes));
            if(!request.input_check->reference_checks.empty()&&(should_credit||require_private_trace)) {
                require(!result.input_reference_evidence.empty(),
                    "Reference verdict lacked real private execution evidence");
                for(const auto& ev:result.input_reference_evidence)
                    require(ev.compilation.succeeded()&&(should_credit?ev.execution.succeeded():
                        ev.execution.status==CppPhaseStatus::completed),
                        "Reference evidence failed compilation or execution");
            }
        }
        require(file_bytes_as_string(result.run_directory/L"main.cpp")==request.source_utf8&&
            file_bytes_as_string(result.run_directory/L"stdin.bin")==request.stdin_utf8&&
            file_bytes_as_string(result.run_directory/L"execution-stdout.bin")==result.execution.stdout_bytes&&
            file_bytes_as_string(result.run_directory/L"execution-stderr.bin")==result.execution.stderr_bytes,
            "Instrumented reference phase replaced original run artifacts");
        require(record_compiler_puzzle_case(data,lesson,editor,request,proof,"QA")==should_credit,
            "Reference completion verdict disagrees");
        if(review) {
            require(!proof.input_check_feedback.empty()&&record_compiler_puzzle_review(data,lesson,editor,request,proof,
                proof.input_check_feedback),"Missing reference-specific review");
            require(!compiler_puzzle_review(data,lesson,editor,request).empty(),"Reference review was not persisted");
        }
        return request;
    };
    const auto replace_all_text=[](std::string s,std::string_view from,std::string_view to) {
        std::size_t count=0,p=0;
        while((p=s.find(from,p))!=std::string::npos){s.replace(p,from.size(),to);p+=to.size();++count;}
        require(count>0,"Reference replacement target missing");return s;
    };
    const auto evidence_source=[](const std::filesystem::path& path,std::string fallback) {
        if(std::filesystem::is_regular_file(path))return cpp_input_normalize_newlines(file_bytes_as_string(path));
        return fallback; // CI can reproduce the same mutation without a local historical evidence folder.
    };
    const auto& unaffected=block_at(before,lesson_number==5?"block_0001_0010":"block_0003_0003");
    run(before,unaffected,unaffected.initial_code,true);
    require(compiler_puzzle_completed(data,before,unaffected),"Unrelated editor was not earned");
    const auto reopen=[&]{
        {state::StateStore store(env.paths.root);(void)store.load();store.save(data);}
        state::StateStore reader(env.paths.root);data=reader.load();state::prepare_lesson_state(data,after);
    };
    for(std::size_t i=0;i<cases.size();++i) {
        const auto& plan=cases[i];const auto& former=block_at(before,plan.owner);
        const auto& current=block_at(after,plan.owner);const auto& projected=block_at(metadata,plan.owner);
        require(current.input_check&&current.input_check==projected.input_check&&
            current.input_check->reference_checks.size()==1&&former.local_int_check==current.local_int_check&&
            current.local_int_check==projected.local_int_check&&same_public_cases(*former.output_check,*current.output_check),
            "Reference contract did not survive both loaders or changed public cases");
        if(former.input_check)require(former.input_check->probes==current.input_check->probes,
            "Published input probes changed");
        else require(current.input_check->probes.empty(),"Reference-only editor gained ordinary probes");
        const auto program=cpp_input_normalize_newlines(block_at(before,plan.reference).code);
        std::string wrong=program,alternative=program;
        std::vector<std::pair<std::string,bool>> extra;
        if(lesson_number==5) {
            const std::filesystem::path qa=L"C:/LGAED-QA/605lector/contrastes";
            if(i==0) {
                wrong=replace_all_text(program,"const std::string&","const std::string");
                alternative=replace_all_text(program,"const std::string&","std::string const &");
                extra.emplace_back(replace_all_text(program,"const std::string&","std::string&"),false);
            } else if(i==1) {
                wrong=evidence_source(qa/"copia.cpp",replace_once(
                    replace_once(program,"const std::vector<int>& datos","std::vector<int> datos"),
                    "datos[0] + 1","++datos[0]"));
                alternative=replace_once(program,"const std::vector<int>& datos","std::vector<int> const & valores");
                alternative=replace_all_text(alternative,"datos[0]","valores[0]");
                extra.emplace_back(replace_once(program,"const std::vector<int>& datos","const std::vector<int> datos"),false);
                extra.emplace_back(replace_once(program,"const std::vector<int>& datos","std::vector<int>& datos"),false);
            } else if(i==2) {
                wrong=replace_once(program,"const std::vector<int>& datos","const std::vector<int> datos");
                alternative=replace_once(program,"const std::vector<int>& datos, int minimo",
                    "std::vector<int> const& datos, int const minimo");
                extra.emplace_back(replace_once(program,"int minimo)","const int& minimo)"),false);
            } else {
                wrong=evidence_source(qa/"por_valor.cpp",replace_once(
                    replace_all_text(program,"const std::string&","const std::string"),
                    "const std::vector<int>&","const std::vector<int>"));
                alternative=replace_all_text(program,"coinciden","mismoNombre");
                alternative=replace_all_text(alternative,"contarSuperiores","cuantasCajas");
                alternative=replace_all_text(alternative,"const std::string&","std::string const &");
                alternative=replace_all_text(alternative,"const std::vector<int>&","std::vector<int> const &");
                alternative=replace_once(alternative,
                    "if (mismoNombre(etiqueta, pedido)) {\n        cout << \"Revisar: \" << cuantasCajas(cajas, limite);\n    } else {\n        cout << \"Otro pedido\";\n    }",
                    "if (!mismoNombre(etiqueta, pedido)) {\n        cout << \"Otro pedido\";\n    } else {\n        cout << \"Revisar: \" << cuantasCajas(cajas, limite);\n    }");
                const auto inline_program=R"(#include <iostream>
#include <string>
#include <vector>
int main(){using namespace std; string etiqueta,pedido;int limite{},cantidad{};
    cin>>etiqueta>>pedido>>limite>>cantidad;
    vector<int> cajas;for(int i{};i<cantidad;++i){int piezas{};cin>>piezas;cajas.push_back(piezas);}
    if(etiqueta!=pedido)cout<<"Otro pedido";else{int cuenta{};for(int x:cajas)if(x>limite)++cuenta;cout<<"Revisar: "<<cuenta;}
})";
                extra.emplace_back(evidence_source(qa/"sin_funciones.cpp",inline_program),false);
                auto unconditional=replace_once(program,"if (coinciden(etiqueta, pedido)) {",
                    "const int cuenta = contarSuperiores(cajas, limite);\n    if (coinciden(etiqueta, pedido)) {");
                unconditional=replace_once(unconditional,"cout << \"Revisar: \" << contarSuperiores(cajas, limite);",
                    "cout << \"Revisar: \" << cuenta;");
                extra.emplace_back(unconditional,true);
                auto unused=replace_once(program,"if (coinciden(etiqueta, pedido)) {",
                    "if (etiqueta == pedido) {");
                extra.emplace_back(unused,true);
            }
        } else {
            const std::filesystem::path qa=L"C:/LGAED-QA/606lector/contrastes";
            const std::filesystem::path editorial=L"C:/LGAED-QA/editorial606-cpp";
            if(i==0) {
                wrong=evidence_source(qa/"a5.cpp",replace_once(
                    replace_once(program,"std::vector<int>& datos","std::vector<int> datos"),
                    "cout << \"\\n\" << numero;","cout << \"\\n\" << (numero < 0 ? 0 : numero);"));
                alternative=replace_once(program,"std::vector<int>& datos","std::vector<int> & elementos");
                alternative=replace_all_text(alternative," : datos"," : elementos");
            } else {
                alternative=replace_once(program,"const int anterior{primero};","int aux = primero;");
                alternative=replace_once(alternative,"segundo = anterior;","segundo = aux;");
                if(i==1) {
                    wrong=evidence_source(qa/"b8.cpp",replace_once(program,"intercambiar(izquierda, derecha);",
                        "const int copia{izquierda};\n    izquierda = derecha;\n    derecha = copia;"));
                    const auto broken_swap=replace_once(program,
                        "const int anterior{primero};\n\n    primero = segundo;\n    segundo = anterior;",
                        "primero = primero + segundo;\n    segundo = primero - segundo;\n    primero = primero - segundo;");
                    extra.emplace_back(evidence_source(qa/"p8_mismo_objeto.cpp",broken_swap),true);
                } else if(i==2) {
                    auto direct=replace_once(program,
                        "int& vistaIzquierda{izquierda};\n    int& vistaDerecha{derecha};\n    int& segundaVista{izquierda};\n","");
                    direct=replace_all_text(direct,"vistaIzquierda","izquierda");
                    direct=replace_all_text(direct,"vistaDerecha","derecha");
                    direct=replace_all_text(direct,"segundaVista","izquierda");
                    wrong=evidence_source(qa/"a12.cpp",direct);
                    const auto other=replace_once(program,"intercambiar(vistaIzquierda, segundaVista);",
                        "intercambiar(vistaDerecha, vistaDerecha);");
                    extra.emplace_back(other,false);
                    extra.emplace_back(evidence_source(editorial/"p12_otro_compartido.cpp",other),false);
                    extra.emplace_back(evidence_source(qa/"c12.cpp",replace_once(program,
                        "intercambiar(vistaIzquierda, segundaVista);","")),false);
                } else {
                    wrong=evidence_source(qa/"a14.cpp",replace_once(program,"intercambiar(izquierda, izquierda);",""));
                    const auto print_only=R"(#include <iostream>
int main(){using namespace std;int izquierda{},derecha{};cin>>izquierda>>derecha;
cout<<"Una: "<<derecha<<" "<<izquierda<<"\n";
cout<<"Compartido: "<<derecha<<" "<<izquierda<<"\n";
cout<<"Dos: "<<izquierda<<" "<<derecha;})";
                    extra.emplace_back(evidence_source(qa/"b14.cpp",print_only),false);
                }
                alternative=replace_all_text(alternative,"int& primero, int& segundo","int & primero, int & segundo");
            }
        }
        const auto legacy=run(before,former,wrong,true);
        require(compiler_puzzle_completed(data,before,former),"Legacy output-only credit missing");
        state::Draft draft;draft.source=wrong;draft.input=legacy.stdin_utf8;
        draft.selection_start=1;draft.selection_end=5;
        state::put_draft(data,draft_key("programming",before,former),draft);
        state::prepare_lesson_state(data,after);
        require(!compiler_puzzle_completed(data,after,current),"Legacy output receipts certified a new reference requirement");
        require(compiler_puzzle_completed(data,after,block_at(after,unaffected.stable_id)),
            "Unrelated completion lost during reference migration");
        const auto old=state::get_draft(data,draft_key("programming",after,current),current.initial_code);
        require(old.has_saved&&old.source==draft.source&&old.input==draft.input,
            "Reference migration erased saved draft");
        for(const auto& [extra_source,trace]:extra)run(after,current,extra_source,false,true,trace);
        const auto rejected=run(after,current,wrong,false,true);
        reopen();
        require(!compiler_puzzle_review(data,after,current,rejected).empty()&&
                !compiler_puzzle_completed(data,after,current),"Rejected reference attempt changed after reopen");
        run(after,current,alternative,true);
        run(after,current,program,true);
        draft.source=program;state::put_draft(data,draft_key("programming",after,current),draft);
        for(int j=0;j<2;++j) {
            reopen();
            require(compiler_puzzle_completed(data,after,current)&&compiler_puzzle_case_count(data,after,current)==1&&
                compiler_puzzle_progress_completed(data,metadata,projected),
                "Reference completion or access disappeared after reopening");
            const auto d=state::get_draft(data,draft_key("programming",after,current),current.initial_code);
            require(d.has_saved&&d.source==draft.source&&d.input==draft.input,"Corrected draft disappeared");
            require(compiler_puzzle_completed(data,after,block_at(after,unaffected.stable_id)),
                "Unrelated editor lost its receipt");
        }
        std::cout<<"PASS U6L"<<lesson_number<<" reference "<<plan.owner<<"\n"<<std::flush;
    }
}
