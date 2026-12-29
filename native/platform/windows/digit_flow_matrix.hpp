// Included by operation_sequence_tests.cpp. Reuse the real compiler, both
// loaders, authenticated receipts and hidden Windows reader from that suite.
namespace digit_matrix {
constexpr std::array<Owner,6> editors{{
    {3,"block_0002_0015","block_0002_0017"}, // experiment with either call order
    {6,"block_0005_0011","block_0005_0013"},
    {7,"block_0006_0007","block_0006_0009"},
    {8,"block_0007_0011","block_0007_0022"},
    {9,"block_0008_0012","block_0008_0021"},
    {13,"block_0012_0007","block_0012_0017"}
}};
const Owner& owner_for(int page) {
    const auto it=std::ranges::find(editors,page,&Owner::page);
    require(it!=editors.end(),"Unknown digit exercise "+std::to_string(page));
    return *it;
}

void validate_contracts(const Lesson& before,const Lesson& after,const Lesson& metadata,const fs::path& dir) {
    std::size_t cases=0,probes=0;
    for(const auto& owner:editors) {
        const auto& old=block_at(before,owner.editor);
        const auto& editor=block_at(after,owner.editor);
        const auto& projection=block_at(metadata,owner.editor);
        require(old.output_check&&editor.output_check&&old.initial_code==editor.initial_code&&
            old.standard_input==editor.standard_input&&old.output_check->cases.size()==editor.output_check->cases.size()&&
            old.output_check->input_comparison==editor.output_check->input_comparison,"Changed original editor");
        for(std::size_t i=0;i<editor.output_check->cases.size();++i){
            const auto& current=editor.output_check->cases[i];
            require(same_output_case_requirements(old.output_check->cases[i],current),"Changed public case");
            CppRunRequest req;req.stdin_utf8=current.standard_input;
            require(compiler_input_is_optional(editor,req)==(i!=0),"Only the first case should be mandatory");
        }
        cases+=editor.output_check->cases.size();
        require(editor.input_check==projection.input_check&&editor.required_procedures==projection.required_procedures,
            "Progress loader lost part of a digit contract");
        if(owner.page==3) {
            const auto& outputs=editor.output_check->cases.at(0).outputs;
            require(editor.input_check==old.input_check&&editor.required_procedures.empty()&&
                std::ranges::find(outputs,"3:12")!=outputs.end()&&std::ranges::find(outputs,"3:21")!=outputs.end(),
                "The experiment must accept both orders without prescribing a procedure");
            continue;
        }
        require(editor.input_check&&editor.input_check->reference_checks.size()==1&&
            editor.required_procedures.size()==3&&cpp_procedures_present(editor.required_procedures,editor.input_check),
            "Missing digit procedure");
        const auto& spec=editor.input_check->reference_checks.front();
        require(cpp_digit_flow(spec)&&spec.digit_order==(owner.page==13?"rightFirst":"leftFirst")&&
            spec.operations[1]==(owner.page==13?"subtract":"add")&&
            (owner.page==9?spec.input_names==std::vector<std::string>{"izquierda","derecha"}:spec.input_names.empty()),
            "Unexpected digit order, arithmetic role or fixed input names");
        require(old.input_check?old.input_check->probes==editor.input_check->probes:editor.input_check->probes.empty(),
            "Changed existing private probes");
        probes+=editor.input_check->probes.size();
    }
    require(cases==18&&probes==60,"Expected 18 public and 60 private cases");
    reject_in_both_loaders(read_text(dir/"missing.json"),"Missing digit reference check");
    reject_in_both_loaders(read_text(dir/"incomplete.json"),"Missing first return witness");
    auto stripped=JsonObject::Parse(winrt::to_hstring(after.raw_json));
    stripped.Remove(L"compilerProcedureRequirements");
    reject_in_both_loaders(winrt::to_string(stripped.Stringify()),"Undeclared digit flow");
    std::cout<<"DIGIT_FLOW_CONTRACTS_OK cases="<<cases<<" probes="<<probes<<std::endl;
}

// Read the external matrix only on request. Verify every source, owner and
// class count, even if the caller wants to replay just one page.
std::vector<Sample> read_manifest(const fs::path& path) {
    const auto rows=JsonObject::Parse(winrt::to_hstring(read_text(path)));
    std::vector<Sample> tests;
    for(const auto& entry:rows) {
        const auto record=entry.Value().GetObject();
        const auto name=winrt::to_string(entry.Key()),kind=winrt::to_string(record.GetNamedString(L"kind"));
        const int page=static_cast<int>(record.GetNamedNumber(L"page"));
        require(page!=3&&name.starts_with("p"+std::to_string(page)+"_")&&
            owner_for(page).editor==winrt::to_string(record.GetNamedString(L"activity")),"Unexpected editor "+name);
        const fs::path source(record.GetNamedString(L"path").c_str());
        require(source.is_absolute()&&source.extension()==L".cpp","Expected an absolute C++ source path");
        const auto bytes=read_text(source);
        require(state::sha256(bytes)==winrt::to_string(record.GetNamedString(L"sha256")),"Changed source "+name);
        tests.push_back({page,name,kind,cpp_input_normalize_newlines(bytes)});
    }
    for(const auto& owner:editors)if(owner.page!=3) {
        const auto count=[&](std::string_view kind) {
            return std::ranges::count_if(tests,[&](const auto& test){return test.page==owner.page&&test.kind==kind;});
        };
        require(count("procedimiento")==(owner.page==6?8:owner.page==7?7:6)&&
            count("salida")==(owner.page<8?1:owner.page==13?4:3)&&count("valida")==(owner.page==13?3:2),
            "Incomplete contrast set for page "+std::to_string(owner.page));
    }
    require(tests.size()==56,"Unexpected digit contrast count");
    std::cout<<"DIGIT_FLOW_MANIFEST_OK procedure=33 output=12 valid=11"<<std::endl;
    return tests;
}

std::string source_for(const fs::path& dir,int page) {
    return cpp_input_normalize_newlines(read_text(dir/("p"+std::to_string(page)+"_referencia.cpp")));
}
std::vector<Sample> portable(const fs::path& dir) {
    std::vector<Sample> tests;
    const auto change=[&](int page,std::string_view name,std::string_view from,std::string_view to,
                          std::string kind="procedimiento") {
        auto program=source_for(dir,page);
        replace_one(program,from,to);
        tests.push_back({page,"p"+std::to_string(page)+"_"+std::string(name),kind,program});
    };
    change(6,"fijo","cout << resultado << \":\" << marca;","cout << \"9:27\";");
    change(6,"retornos_ignorados","sumar(primero, segundo)","sumar(2, 7)");
    change(6,"suma_constante","return a + b;","return 9;");
    change(6,"declaracion_unica",";\n    const int segundo",", segundo");
    change(6,"digito_indirecto","const int primero{registrar(marca, 2)};",
        "const int dos{2}; const int primero{registrar(marca, dos)};");
    change(6,"tipo_incorrecto","int sumar(int a, int b)","int sumar(int a, const int& b)");
    change(6,"definicion_tardia","int sumar(int a, int b) {\n    return a + b;\n}","int sumar(int, int);");
    tests.back().source+="\nint sumar(int a,int b) { return a + b; }\n";
    // A correct trace on initial marks 0 and 2 alone cannot prove registrar.
    change(6,"marca_aislada","marca = marca * 10 + digito;","marca = marca == 0 ? digito : 27;");
    change(7,"suma_conmutada","sumar(primero, segundo)","sumar(segundo, primero)","valida");
    change(7,"otra_referencia","const int segundo{registrar(marca, 2)};",
        "int otra{marca}; const int segundo{registrar(otra, 2)}; marca = otra;");
    change(8,"parentesis","const int deIzquierda{registrar(marca, izquierda)};\n"
        "    const int deDerecha{registrar(marca, derecha)};\n\n"
        "    const int resultado{sumar(deIzquierda, deDerecha)};",
        "const int resultado{(registrar(marca, izquierda)) + (registrar(marca, derecha))};");
    change(8,"marca_recalculada","<< marca;","<< (10 * izquierda + derecha);");
    change(8,"copia","const int resultado{sumar(deIzquierda, deDerecha)};",
        "const auto copia = deDerecha + 3; int resultado = sumar(copia - 3, deIzquierda);","valida");
    change(8,"cancelacion","sumar(deIzquierda, deDerecha)",
        "sumar(deIzquierda - deIzquierda + izquierda, deDerecha)");
    change(8,"solo_nueves","<< resultado <<","<< (resultado + (izquierda == 9 && derecha == 9)) <<","salida");
    change(9,"suma_decorativa","<< resultado <<","<< (izquierda + derecha) <<");
    auto swapped=source_for(dir,9);
    replace_one(swapped,"cin >> izquierda >> derecha;","cin >> derecha >> izquierda;");
    replace_one(swapped,"registrar(marca, izquierda)","registrar(marca, derecha)");
    replace_one(swapped,"registrar(marca, derecha)};\n\n","registrar(marca, izquierda)};\n\n");
    tests.push_back({9,"p9_entrada_invertida","procedimiento",swapped});
    replace_one(swapped,"cin >> derecha","cin >> std::ws >> derecha");
    tests.push_back({9,"p9_con_manipulador","procedimiento",swapped});
    auto renamed=source_for(dir,9);
    replace_one(renamed,"int izquierda{};","auto izquierda = 0;");
    replace_one(renamed,"int derecha{};","auto derecha{0};");
    replace_one(renamed,"cin >> izquierda >> derecha;","cin >> std::ws >> izquierda; cin >> derecha;");
    tests.push_back({9,"p9_lectura_separada","valida",renamed});
    change(13,"resta_compensada","restar(deIzquierda, deDerecha)","-restar(deDerecha, deIzquierda)");
    change(13,"iguales_invertidos","restar(deIzquierda, deDerecha)",
        "izquierda == derecha ? restar(deDerecha, deIzquierda) : restar(deIzquierda, deDerecha)");
    change(13,"copias","const int resultado{restar(deIzquierda, deDerecha)};",
        "const int a=deIzquierda, b=deDerecha; const auto delta=restar(a,b); int resultado{delta};","valida");
    return tests;
}

// Different bounds, output format, function names and combination of roles.
// The second program prints the same answers but bypasses the first return.
void independent(const WindowsEnvironment& env) {
    CppReferenceCheck spec;
    spec.kind="functionFlow";spec.revision=1;spec.placement="beforeMain";
    spec.minimum=2;spec.maximum=8;spec.digit_order="rightFirst";
    spec.operations={"appendDigit","add"};spec.forms={"explicit","explicit"};
    spec.signatures={{"anotar","int",{"intRef","intValue"}},{"combinar","int",{"intValue","intValue"}}};
    const auto witness=[&](std::string mode,int forced,std::string output,bool equal=false) {
        CppReferenceCase item;
        item.standard_input=equal?"4 4":"3 6";
        item.expected_areas=equal?std::vector<std::string>{"4","4"}:std::vector<std::string>{"3","6"};
        item.mode=mode;item.forced_value=forced;item.expected_outputs={output};
        if(mode=="forceResult")item.function_index=1;
        spec.cases.push_back(item);
    };
    witness("ordinary",0,"9/63");
    witness("ordinary",0,"8/44",true);
    witness("forceFirst",5,"8/63");
    witness("forceSecond",4,"10/63");
    witness("forceMark",80,"9/80");
    witness("forceResult",16,"16/63");
    witness("forceFirst",5,"9/44",true);
    witness("forceSecond",6,"10/44",true);
    CppInputCheck check;check.reference_checks.push_back(spec);
    require(cpp_input_check_valid(check),"Standalone digit contract rejected");
    const std::string program=R"CPP(#include <iostream>
int anotar(int &serie, int valor) { serie=valor+10*serie; return valor; }
int combinar(int x, int y) { return y+x; }
int main() {
    int a{}, b{}, serie{};
    std::cin >> a >> b;
    const auto x = anotar(serie,b);
    const auto y = anotar(serie,a);
    const int copia{x};
    const int dato = combinar(y, copia);
    std::cout << dato << '/' << serie;
}
)CPP";
    for(bool correct:{true,false}) {
        CppRunRequest req;
        req.request_id=correct?470:471;req.revision=req.request_id;
        req.project_key="qa-series";req.projects_directory=env.paths.projects;
        req.input_check=check;req.source_utf8=program;req.stdin_utf8="3 6";
        if(!correct)replace_one(req.source_utf8,"combinar(y, copia)","combinar(y, b)");
        const auto result=run_cpp(req);
        const auto proof=capture_cpp_execution(req,result);
        require(result.error_utf8.empty()&&result.compilation.succeeded()&&result.execution.succeeded()&&
            result.execution.stdout_bytes=="9/63","Standalone digit execution failed "+result.error_utf8);
        require(proof.input_check_correct==correct&&(correct||!proof.input_check_feedback.empty()),
            "Wrong standalone digit verdict "+proof.input_check_feedback);
    }
    std::cout<<"DIGIT_FLOW_REUSE_OK"<<std::endl;
}

void revision(const WindowsEnvironment& env,const fs::path& dir,const Lesson& edited,const state::StateData& receipts) {
    const auto revised=parse_lesson_json(read_text(dir/"revised.json"),"es");
    const auto metadata=parse_lesson_progress_metadata(revised.raw_json,"es");
    state::StateData data;
    {state::StateStore reader(env.paths.root);data=reader.load();}
    require(data==receipts,"Changed digit receipts on reopening");
    state::prepare_lesson_state(data,edited);
    for(const auto& owner:editors)
        require(compiler_puzzle_completed(data,edited,block_at(edited,owner.editor))&&unlocked(data,edited,owner),
            "Lost credit or reference on editorial change");
    state::prepare_lesson_state(data,revised);
    for(const auto& owner:editors) {
        const auto& old=block_at(edited,owner.editor);
        const auto& current=block_at(revised,owner.editor);
        const bool kept=owner.page!=6;
        require((old.input_check==current.input_check)==kept&&compiler_puzzle_completed(data,revised,current)==kept&&
            compiler_puzzle_progress_completed(data,metadata,block_at(metadata,owner.editor))==kept&&
            compiler_puzzle_case_count(data,revised,current)==(kept?1u:0u)&&unlocked(data,revised,owner)==kept,
            "Unexpected revalidation for page "+std::to_string(owner.page));
        const auto a=state::get_draft(receipts,draft_key("programming",edited,old),old.initial_code);
        const auto b=state::get_draft(data,draft_key("programming",revised,current),current.initial_code);
        require(a.has_saved&&b.has_saved&&a.source==b.source&&a.input==b.input&&
            a.selection_start==b.selection_start&&a.selection_end==b.selection_end,"Contract revision lost a draft");
    }
    const auto& owner=owner_for(6);
    const auto& editor=block_at(revised,owner.editor);
    const auto draft=state::get_draft(data,draft_key("programming",revised,editor),editor.initial_code);
    run_sample(env,revised,metadata,revised,data,owner,{6,"p6_revalidated","valida",draft.source},3900,&data);
    std::cout<<"DIGIT_FLOW_REVISION_OK revalidated=1 retained=5"<<std::endl;
}

void verify_hint(const std::string& name,const std::string& feedback) {
    // A private compile error or generic rejection must not masquerade as
    // evidence that these particular contrasts were detected.
    std::string_view expected;
    if(name.ends_with("_retornos_ignorados")||name=="p8_cancelacion")expected="retornos";
    if(name.ends_with("_marca_recalculada")||name=="p6_marca_aislada"||name=="p7_otra_referencia")
        expected="referencia";
    if(name=="p9_entrada_invertida"||name=="p9_con_manipulador")expected="lectura";
    if(name=="p13_resta_compensada"||name=="p13_iguales_invertidos")expected="posiciones";
    if(name.ends_with("_parentesis_izq")||name=="p6_declaracion_unica")expected="declaraciones";
    if(name=="p6_definicion_tardia")expected="antes de main";
    if(name.ends_with("_operacion_decorativa"))expected="devuelve";
    require(feedback.contains(expected),"Incorrect guidance for "+name+": "+feedback);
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
    state::prepare_lesson_state(initial,before);state::prepare_lesson_state(initial,after);
    auto accumulated=initial;
    unsigned count=0,failed=0;
    const auto execute=[&](const Sample& sample,bool accumulate) {
        if(!only.empty()&&only!=sample.name&&only!=std::to_string(sample.page))return;
        const auto& owner=owner_for(sample.page);
        std::cout<<"RUN "<<sample.name<<std::endl;
        try {
            if(sample.name=="p6_retornos_ignorados"&&manifest.empty())legacy_case(env,before,after,owner,sample);
            const auto feedback=run_sample(env,after,metadata,edited,accumulate?accumulated:initial,owner,sample,++count+3000,
                accumulate?&accumulated:nullptr);
            if(sample.kind=="procedimiento")verify_hint(sample.name,feedback);
        } catch(const std::exception& error) {
            ++failed;std::cerr<<"FAIL "<<sample.name<<" "<<error.what()<<std::endl;
        }
    };
    // Only the experiment and five actual reference solutions contribute
    // to the shared progress table. Each contrast starts without credit.
    for(const auto& owner:editors)
        execute({owner.page,"p"+std::to_string(owner.page)+"_referencia","referencia",source_for(dir,owner.page)},true);
    if(only.empty()&&!failed)revision(env,dir,edited,accumulated);
    for(const auto& test:tests)execute(test,false);
    require(failed==0,std::to_string(failed)+" failed digit variants");
    require(count>0,"No matching digit sample");
    std::cout<<"DIGIT_FLOW_MATRIX_OK "<<count<<std::endl;
}
} // namespace digit_matrix
