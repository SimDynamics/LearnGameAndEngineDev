// Included by operation_sequence_tests.cpp, using the same native reader,
// receipt validation and isolated Windows compiler as the other flow tests.
namespace level_matrix {
constexpr std::array<Owner,7> editors{{
    {4,"block_0003_0015","block_0003_0027"},
    {5,"block_0004_0012","block_0004_0022"},
    {7,"block_0006_0005","block_0006_0007"},
    {10,"block_0009_0015","block_0009_0017"},
    {11,"block_0010_0008","block_0010_0024"},
    {14,"block_0013_0005","block_0013_0014"},
    {15,"block_0014_0014","block_0014_0029"}
}};
const Owner& owner_for(int page) {
    const auto it=std::ranges::find(editors,page,&Owner::page);
    require(it!=editors.end(),"Unknown level exercise "+std::to_string(page));
    return *it;
}
using digit_matrix::source_for;

void validate_contracts(const Lesson& before,const Lesson& after,const Lesson& metadata,const fs::path& dir) {
    std::size_t cases=0,probes=0,free_inputs=0;
    for(const auto& owner:editors) {
        const auto& old=block_at(before,owner.editor);
        const auto& editor=block_at(after,owner.editor);
        const auto& projection=block_at(metadata,owner.editor);
        require(old.output_check&&editor.output_check&&old.initial_code==editor.initial_code&&
            old.standard_input==editor.standard_input&&old.output_check->cases.size()==editor.output_check->cases.size()&&
            old.output_check->input_comparison==editor.output_check->input_comparison,"Changed level editor");
        for(std::size_t i=0;i<editor.output_check->cases.size();++i) {
            const auto& prior=old.output_check->cases[i];
            const auto& current=editor.output_check->cases[i];
            require(same_output_case_requirements(prior,current)&&std::ranges::equal(
                prior.review_feedback,current.review_feedback,[](const auto& a,const auto& b) {
                    return a.outputs==b.outputs&&a.text==b.text;
                }),"Changed public case or authored feedback");
            CppRunRequest req;req.stdin_utf8=current.standard_input;
            require(compiler_input_is_optional(editor,req)==(i!=0),"Expected just the first mandatory case");
        }
        cases+=editor.output_check->cases.size();
        if(editor.standard_input)++free_inputs;
        require(editor.input_check&&editor.input_check==projection.input_check&&
            editor.required_procedures==projection.required_procedures&&!editor.required_procedures.empty()&&
            cpp_procedures_present(editor.required_procedures,editor.input_check)&&
            editor.input_check->reference_checks.size()==1,"Missing level procedure");
        const auto& spec=editor.input_check->reference_checks.front();
        const int page=owner.page;
        require(cpp_level_flow(spec)&&spec.placement==(page==10||page==15?"byRole":"beforeMain")&&
            spec.operations.size()==(page<=5?1u:page==7?2u:4u)&&
            spec.operations.front()==(page==5||page==7?"clampLevel":"validateLevels")&&
            spec.max_count==8&&spec.minimum==-10&&spec.maximum==10&&spec.floor==0&&
            spec.ceiling==(page>=14?4:6),"Unexpected roles, placement or bounds on page "+std::to_string(page));
        require(old.input_check?old.input_check->probes==editor.input_check->probes:editor.input_check->probes.empty(),
            "Lost existing private probes");
        probes+=editor.input_check->probes.size();
    }
    require(cases==39&&probes==99&&free_inputs==5,"Expected 39 public, 99 private cases and five editable inputs");
    reject_in_both_loaders(read_text(dir/"missing.json"),"Missing level reference check");
    reject_in_both_loaders(read_text(dir/"incomplete.json"),"Missing per-element witness");
    auto stripped=JsonObject::Parse(winrt::to_hstring(after.raw_json));
    stripped.Remove(L"compilerProcedureRequirements");
    reject_in_both_loaders(winrt::to_string(stripped.Stringify()),"Undeclared level flow");
    std::cout<<"LEVEL_FLOW_CONTRACTS_OK cases="<<cases<<" probes="<<probes<<std::endl;
}

// Always verify both the editorial matrix and its supplement before filtering.
std::vector<Sample> read_manifest(const fs::path& manifest) {
    std::vector<Sample> tests;
    for(const auto& path:{manifest,manifest.parent_path()/"pasos_extra.json"}) {
        const auto rows=JsonObject::Parse(winrt::to_hstring(read_text(path)));
        require(rows.Size()==(path==manifest?94u:1u),"Incomplete level manifest");
        for(const auto& entry:rows) {
            const auto record=entry.Value().GetObject();
            const auto name=winrt::to_string(entry.Key()),kind=winrt::to_string(record.GetNamedString(L"kind"));
            const int page=static_cast<int>(record.GetNamedNumber(L"page"));
            require(name.starts_with("p"+std::to_string(page)+"_")&&
                std::ranges::find(tests,name,&Sample::name)==tests.end()&&
                owner_for(page).editor==winrt::to_string(record.GetNamedString(L"activity")),"Unexpected sample "+name);
            const fs::path source(record.GetNamedString(L"path").c_str());
            require(source.is_absolute()&&source.extension()==L".cpp","Expected an absolute C++ source path");
            const auto bytes=read_text(source);
            require(state::sha256(bytes)==winrt::to_string(record.GetNamedString(L"sha256")),"Changed source "+name);
            tests.push_back({page,name,kind,cpp_input_normalize_newlines(bytes)});
        }
    }
    struct Counts {int page,procedure,output,valid;};
    for(const auto [page,procedure,output,valid]:std::array<Counts,7>{{
            {4,5,4,1},{5,5,3,1},{7,6,2,1},{10,15,2,4},{11,9,5,1},{14,5,5,1},{15,11,5,4}}}) {
        const auto count=[&](std::string_view kind) {
            return std::ranges::count_if(tests,[&](const auto& test){return test.page==page&&test.kind==kind;});
        };
        require(count("procedimiento")==procedure&&count("salida")==output&&count("valida")==valid,
            "Incomplete level contrasts for page "+std::to_string(page));
    }
    std::cout<<"LEVEL_FLOW_MANIFEST_OK procedure=56 output=26 valid=13"<<std::endl;
    return tests;
}

std::vector<Sample> portable(const fs::path& dir) {
    std::vector<Sample> tests;
    const auto change=[&](int page,std::string_view name,std::string_view from,std::string_view to,
                          std::string kind="procedimiento") {
        auto program=source_for(dir,page);
        replace_one(program,from,to);
        tests.push_back({page,"p"+std::to_string(page)+"_"+std::string(name),kind,program});
    };
    change(4,"copia","datosValidos(const std::vector<int>& niveles)","datosValidos(std::vector<int> niveles)");
    change(5,"recalcula","<< ajustado;","<< (original < 0 ? 0 : original > 6 ? 6 : original);");
    change(5,"otra_variable","const int ajustado{limitarNivel(original)};",
        "int dato=original; const auto ajustado=limitarNivel(dato);","valida");
    change(5,"entrada_auto","int original{};","auto original=0;","valida");
    change(5,"separada","const int ajustado{limitarNivel(original)};",
        "int ajustado{}; ajustado=limitarNivel(original);","valida");
    change(5,"conserva_copia","cout << original",
        "const int copia=original; original=ajustado; cout << copia");
    change(7,"auto_ref","int& nivel : niveles","auto& nivel : niveles","valida");
    change(7,"por_valor","int& nivel : niveles","int nivel : niveles","salida");
    change(7,"recalcula","nivel = limitarNivel(nivel);",
        "limitarNivel(nivel); nivel = nivel < 0 ? 0 : nivel > 6 ? 6 : nivel;");
    change(10,"solo_primera_lista","if (niveles.size() > 8)","if (niveles.size() != 3)");
    change(10,"consulta_copia","contarAlLimite(const std::vector<int>& niveles)",
        "contarAlLimite(std::vector<int> niveles)","valida");
    change(10,"consulta_ref","datosValidos(const std::vector<int>& niveles)",
        "datosValidos(std::vector<int>& niveles)","valida");
    change(10,"recalculo_ternario","nivel = limitarNivel(nivel);",
        "limitarNivel(nivel); nivel = nivel<0 ? 0 : nivel>6 ? 6 : nivel;");
    change(15,"intercambia_iguales","nivel = limitarNivel(nivel);",
        "nivel = limitarNivel(nivel); if (niveles.size()>1 && &nivel==&niveles.back() && niveles[0]==niveles[1]) {"
        "auto a=niveles[0]; niveles[0]=niveles[1]; niveles[1]=a; }");
    auto deduced=source_for(dir,10);
    const auto check_at=deduced.find("bool datosValidos("),clamp_at=deduced.find("int limitarNivel(");
    require(check_at<clamp_at&&clamp_at!=deduced.npos,"Expected separate validation and clamping");
    deduced.replace(check_at,clamp_at-check_at,
        "#include <algorithm>\nint auxiliar(int x){return x;}\n"
        "auto datosValidos(const std::vector<int>& v){return v.size()<=8 && "
        "std::all_of(v.begin(),v.end(),[](int n){return n>=-10 && n<=10;});}\n");
    replace_one(deduced,"int contarAlLimite(","auto contarAlLimite(");
    replace_one(deduced,"int cantidad{};","std::size_t cantidad{};");
    replace_one(deduced,"const int alLimite","const auto alLimite");
    tests.push_back({10,"p10_consultas_auto","valida",deduced});
    auto chaining=source_for(dir,10);
    replace_one(chaining,"void ajustarNiveles","std::vector<int>& ajustarNiveles");
    replace_one(chaining,"nivel = limitarNivel(nivel);\n    }","nivel = limitarNivel(nivel);\n    }\n    return niveles;");
    replace_one(chaining,"ajustarNiveles(niveles);","auto& cambiados=ajustarNiveles(niveles);");
    replace_one(chaining,"contarAlLimite(niveles)","contarAlLimite(cambiados)");
    tests.push_back({10,"p10_devuelve_ref","valida",chaining});
    auto prototypes=source_for(dir,10);
    const auto start=prototypes.find("bool datosValidos("),main_at=prototypes.find("int main()");
    require(start<main_at&&main_at!=prototypes.npos,"Missing definitions before main");
    const auto definitions=prototypes.substr(start,main_at-start);
    prototypes.replace(start,main_at-start,
        "bool datosValidos(const std::vector<int>&);\nint limitarNivel(int);\n"
        "void ajustarNiveles(std::vector<int>&);\nint contarAlLimite(const std::vector<int>&);\n");
    tests.push_back({10,"p10_prototipos","valida",prototypes+"\n"+definitions});
    change(11,"modifica_antes","if (!datosValidos(niveles))","ajustarNiveles(niveles); if (!datosValidos(niveles))","salida");
    change(14,"ref","limitarNivel(int nivel)","limitarNivel(const int& nivel)");
    change(15,"ajusta_copia","ajustarNiveles(niveles);","auto copia=niveles; ajustarNiveles(copia); niveles=copia;");
    change(15,"omite_en_rango","nivel = limitarNivel(nivel);","if(nivel < 0 || nivel > 4) nivel = limitarNivel(nivel);");
    change(15,"recuento_ignorado","<< alLimite;","<< [&]{int total=0; for(int n:niveles) total+=n==4; return total;}();");
    change(15,"intermedios","nivel = limitarNivel(nivel);","const int brillo=limitarNivel(nivel); nivel=brillo;","valida");
    return tests;
}

// Same output format for both submissions, with a different function name,
// input domain and saturation interval from any curriculum editor.
void independent(const WindowsEnvironment& env) {
    CppReferenceCheck spec;
    spec.kind="functionFlow";spec.revision=1;spec.placement="beforeMain";spec.preserve="none";
    spec.minimum=-50;spec.maximum=60;spec.max_count=10;spec.floor=-2;spec.ceiling=13;
    spec.operations={"clampLevel"};spec.forms={"explicit"};spec.signatures={{"acotar","int",{"intValue"}}};
    CppReferenceCase item;
    item.standard_input="-18";item.expected_areas={"-18"};item.mode="ordinary";item.expected_outputs={"-18/-2"};
    spec.cases.push_back(item);
    item.standard_input="32";item.expected_areas={"32"};item.expected_outputs={"32/13"};
    spec.cases.push_back(item);
    item.mode="forceResult";item.forced_value=7;item.expected_outputs={"32/7"};
    spec.cases.push_back(item);
    CppInputCheck check;check.reference_checks.push_back(spec);
    require(cpp_input_check_valid(check),"Standalone level contract rejected");
    const std::string program=R"CPP(#include <iostream>
int acotar(int x) { return x < -2 ? -2 : x > 13 ? 13 : x; }
int main() {
    int entrada{};
    std::cin >> entrada;
    const int salida=acotar(entrada);
    std::cout << entrada << "/" << salida;
}
)CPP";
    for(bool correct:{true,false}) {
        CppRunRequest req;
        req.request_id=correct?570:571;req.revision=req.request_id;
        req.project_key="qa-scale";req.projects_directory=env.paths.projects;
        req.input_check=check;req.source_utf8=program;req.stdin_utf8="32";
        if(!correct)replace_one(req.source_utf8,"<< salida;","<< (entrada < -2 ? -2 : entrada > 13 ? 13 : entrada);");
        const auto result=run_cpp(req);
        const auto proof=capture_cpp_execution(req,result);
        require(result.error_utf8.empty()&&result.compilation.succeeded()&&result.execution.succeeded()&&
            result.execution.stdout_bytes=="32/13","Standalone level execution failed "+result.error_utf8);
        require(proof.input_check_correct==correct&&(correct||!proof.input_check_feedback.empty()),
            "Wrong standalone level verdict "+proof.input_check_feedback);
    }
    std::cout<<"LEVEL_FLOW_REUSE_OK"<<std::endl;
}

// An unlisted input is a sandbox run. It must neither create a receipt nor
// revoke one already earned with the compulsory input.
void free_input(const WindowsEnvironment& env,const Lesson& lesson,const Owner& owner,
                const Sample& sample,const state::StateData& initial,const state::StateData& approved) {
    const auto& editor=block_at(lesson,owner.editor);
    auto req=request_for(env,lesson,editor,sample,4500+owner.page);
    req.stdin_utf8=owner.page==5?"-8":"2 -2 5";
    require(compiler_input_is_optional(editor,req)&&compiler_runtime_request_allowed(editor,req),
        "An independent input became mandatory or unavailable");
    const auto result=run_cpp(req);
    const auto proof=capture_cpp_execution(req,result);
    const std::string expected=owner.page==4?"Aceptado":owner.page==5?"-8:0":
        owner.page==11?"Niveles: 0 5\nAl limite: 0":"Niveles: 0 4\nAl limite: 1";
    require(result.error_utf8.empty()&&result.compilation.succeeded()&&result.execution.succeeded()&&
        cpp_input_normalize_newlines(result.execution.stdout_bytes)==expected&&
        evaluate_cpp_output_check(*editor.output_check,proof,req.revision).verdict==OutputVerdict::unavailable,
        "Unexpected output or verdict on free input "+result.error_utf8);
    for(bool earned:{false,true}) {
        auto data=earned?approved:initial;
        require(!record_compiler_puzzle_case(data,lesson,editor,req,proof,"QA")&&
            compiler_puzzle_completed(data,lesson,editor)==earned&&unlocked(data,lesson,owner)==earned,
            "A free run changed mandatory progress");
    }
    std::cout<<"LEVEL_FLOW_FREE_OK page="<<owner.page<<std::endl;
}

constexpr std::string_view prediction="block_0002_0014";
void revision(const WindowsEnvironment& env,const fs::path& dir,const Lesson& edited,const state::StateData& receipts) {
    const auto revised=parse_lesson_json(read_text(dir/"revised.json"),"es");
    const auto metadata=parse_lesson_progress_metadata(revised.raw_json,"es");
    state::StateData data;
    {state::StateStore reader(env.paths.root);data=reader.load();}
    require(data==receipts,"Changed level receipts on reopening");
    state::prepare_lesson_state(data,edited);
    for(const auto& owner:editors)
        require(compiler_puzzle_completed(data,edited,block_at(edited,owner.editor))&&unlocked(data,edited,owner),
            "Lost credit or reference on editorial change");
    state::prepare_lesson_state(data,revised);
    const auto& prior=block_at(revised,prediction);
    const auto response=state::get_response(data,revised,prior);
    require(response&&response->correct&&response->answer==prior.answers.at(0)&&
        attempts::number(data,"reserve_programming",0)==3.5,"Lost prediction or attempt reserve");
    for(const auto& owner:editors) {
        const auto& old=block_at(edited,owner.editor);
        const auto& current=block_at(revised,owner.editor);
        const bool kept=owner.page!=5;
        require((old.input_check==current.input_check)==kept&&compiler_puzzle_completed(data,revised,current)==kept&&
            compiler_puzzle_progress_completed(data,metadata,block_at(metadata,owner.editor))==kept&&
            compiler_puzzle_case_count(data,revised,current)==(kept?1u:0u)&&unlocked(data,revised,owner)==kept,
            "Unexpected revalidation for page "+std::to_string(owner.page));
        const auto a=state::get_draft(receipts,draft_key("programming",edited,old),old.initial_code);
        const auto b=state::get_draft(data,draft_key("programming",revised,current),current.initial_code);
        require(a.has_saved&&b.has_saved&&a.source==b.source&&a.input==b.input&&
            a.selection_start==b.selection_start&&a.selection_end==b.selection_end,"Contract revision lost a draft");
    }
    const auto& owner=owner_for(5);
    const auto& editor=block_at(revised,owner.editor);
    const auto draft=state::get_draft(data,draft_key("programming",revised,editor),editor.initial_code);
    run_sample(env,revised,metadata,revised,data,owner,{5,"p5_revalidated","valida",draft.source},4900,&data);
    std::cout<<"LEVEL_FLOW_REVISION_OK revalidated=1 retained=6"<<std::endl;
}

void verify_hint(const Sample& sample,const std::string& feedback,const Block& editor) {
    const auto& name=sample.name;
    if(name=="p7_por_valor"||name=="p7_sin_referencia") {
        require(feedback.contains(editor.output_check->cases.front().review_feedback.at(0).text),
            "Lost custom output guidance "+feedback);
    }
    if(sample.kind!="procedimiento")return;
    require(!feedback.empty()&&!feedback.contains("forceElement")&&!feedback.contains("forceResult")&&
        !feedback.contains("forceRejected")&&!feedback.contains("main.cpp"),"Missing or private guidance "+feedback);
    if(name=="p15_ajusta_copia"||name=="p15_copia_ajustada")
        require(feedback.contains("original"),"Missing original-vector guidance "+feedback);
    if(name=="p5_recalcula")
        require(feedback.contains("devuelve")||feedback.contains("retorno")||feedback.contains("resultado"),
            "Missing returned-value guidance "+feedback);
    if(name=="p15_recuento_ignorado")
        require(feedback.contains("recuento")||feedback.contains("contar")||feedback.contains("resultado"),
            "Missing count guidance "+feedback);
    if(name=="p15_omite_en_rango")
        require(feedback.contains("posición")||feedback.contains("cada"),"Missing per-element guidance "+feedback);
}

void run(const WindowsEnvironment& env,const fs::path& dir,const fs::path& manifest,const std::string& only) {
    if(manifest.empty()&&(only.empty()||only=="reuse")) {
        independent(env);
        if(only=="reuse")return;
    }
    const auto before=parse_lesson_json(read_text(dir/"before.json"),"es");
    const auto after=parse_lesson_json(read_text(dir/"after.json"),"es");
    const auto metadata=parse_lesson_progress_metadata(after.raw_json,"es");
    const auto edited=parse_lesson_json(read_text(dir/"edited.json"),"es");
    validate_contracts(before,after,metadata,dir);
    const auto tests=manifest.empty()?portable(dir):read_manifest(manifest);
    state::StateData initial;
    state::prepare_lesson_state(initial,before);
    const auto& question=block_at(before,prediction);
    state::Response answer;answer.correct=true;answer.answer=question.answers.at(0);
    state::put_response(initial,before,question,answer);
    initial.preferences["attempt_reserve_seconds_test"]["reserve_programming"]=3.5;
    state::prepare_lesson_state(initial,after);
    auto accumulated=initial;
    unsigned count=0,failed=0;
    const auto execute=[&](const Sample& sample,bool accumulate) {
        if(!only.empty()&&only!=sample.name&&only!=std::to_string(sample.page))return;
        const auto& owner=owner_for(sample.page);
        const auto& editor=block_at(after,owner.editor);
        ++count;
        std::cout<<"RUN "<<sample.name<<std::endl;
        try {
            if(sample.name=="p5_recalcula"&&manifest.empty())legacy_case(env,before,after,owner,sample);
            const auto feedback=run_sample(env,after,metadata,edited,accumulate?accumulated:initial,owner,sample,4000+count,
                accumulate?&accumulated:nullptr);
            verify_hint(sample,feedback,editor);
            if(accumulate&&editor.standard_input)free_input(env,after,owner,sample,initial,accumulated);
        } catch(const std::exception& error) {
            ++failed;std::cerr<<"FAIL "<<sample.name<<" "<<error.what()<<std::endl;
        }
    };
    for(const auto& owner:editors){
        auto name="p"+std::to_string(owner.page)+"_referencia";
        // A contrast can itself test passing by reference. Its manifest
        // label must never select the reference solution as well.
        while(std::ranges::find(tests,name,&Sample::name)!=tests.end())name+="_modelo";
        execute({owner.page,name,"referencia",source_for(dir,owner.page)},true);
    }
    if(only.empty()&&!failed)revision(env,dir,edited,accumulated);
    // The unchanged starter itself is the requested submission on page 11.
    execute({11,"p11_plantilla","valida",block_at(after,owner_for(11).editor).initial_code},false);
    for(const auto& sample:tests)execute(sample,false);
    require(failed==0,std::to_string(failed)+" failed level variants");
    require(count>0,"No matching level sample");
    std::cout<<"LEVEL_FLOW_MATRIX_OK "<<count<<std::endl;
}
} // namespace level_matrix
