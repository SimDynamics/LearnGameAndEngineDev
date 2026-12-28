// Included by operation_sequence_tests.cpp. The same receipt, reader and
// evidence assertions apply to both kinds of authored procedure.
namespace flow_matrix {
// Unrelated exercise with its own bounds, labels and names. Both variants
// produce the same public answer, but only one consumes the second result.
void independent(const WindowsEnvironment& env) {
    CppReferenceCheck spec;
    spec.kind="functionFlow";spec.placement="beforeMain";spec.revision=1;
    spec.minimum=-7;spec.maximum=12;
    spec.operations={"mean","maximum"};spec.forms={"trailing","deduced"};
    spec.signatures={{"puntoMedio","double",{"intValue","intValue"}},
                     {"pico","int",{"intValue","intValue"}}};
    const auto witness=[&](std::string mode,std::size_t index,int forced,std::string output) {
        CppReferenceCase item;
        item.standard_input="-3 8";item.expected_areas={"-3","8"};
        item.mode=mode;item.function_index=index;item.forced_value=forced;item.expected_outputs={output};
        spec.cases.push_back(item);
    };
    witness("ordinary",0,0,"2.5/8");
    witness("forceResult",0,5,"5/8");
    witness("forceResult",1,4,"2.5/4");
    CppInputCheck check;check.reference_checks.push_back(spec);
    require(cpp_input_check_valid(check),"Standalone flow configuration rejected");
    const std::string program=R"CPP(#include <iostream>
auto puntoMedio(int a, int b) -> double { return (a + b) * 0.5; }
auto pico(int a, int b) { return a > b ? a : b; }
int main() {
    int izquierda{}, derecha{};
    std::cin >> izquierda >> derecha;
    const auto centro{puntoMedio(izquierda, derecha)};
    const auto alto{pico(izquierda, derecha)};
    std::cout << centro << "/" << alto;
}
)CPP";
    for(bool correct:{true,false}) {
        CppRunRequest req;
        req.request_id=correct?410:411;req.revision=req.request_id;
        req.project_key="qa-puntos";req.projects_directory=env.paths.projects;
        req.input_check=check;req.source_utf8=program;req.stdin_utf8="-3 8";
        if(!correct)replace_one(req.source_utf8,"<< alto;","<< (izquierda > derecha ? izquierda : derecha);");
        const auto result=run_cpp(req);
        const auto proof=capture_cpp_execution(req,result);
        require(result.error_utf8.empty()&&result.compilation.succeeded()&&result.execution.succeeded()&&
            result.execution.stdout_bytes=="2.5/8","Standalone flow execution failed "+result.error_utf8);
        require(proof.input_check_correct==correct&&(correct||!proof.input_check_feedback.empty()),
            "Standalone flow verdict incorrect "+proof.input_check_feedback);
    }
    std::cout<<"FLOW_REUSE_OK"<<std::endl;
}
// A second vector task with its own bounds, report and declarations. The
// incorrect variant keeps the original copy's allocation and all its values.
void independent_vector(const WindowsEnvironment& env) {
    CppReferenceCheck spec;
    spec.kind="functionFlow";spec.placement="beforeMain";spec.revision=1;
    spec.minimum=2;spec.maximum=15;spec.max_count=5;
    spec.operations={"validateRange","filterGreater","sum"};
    spec.forms={"trailing","trailing","trailing"};
    spec.signatures={{"admisible","bool",{"constIntVectorRef","intValue"}},
                     {"superar","intVector",{"constIntVectorRef","intValue"}},
                     {"acumular","int",{"constIntVectorRef"}}};
    const auto witness=[&](std::string mode,std::string output,int forced=0) {
        CppReferenceCase item;
        item.standard_input="2 12 6 12 9 6";item.expected_areas={"2","12","6","12","9"};
        item.initial_destination=6;item.mode=mode;item.expected_outputs={output};
        if(mode=="forceSelection")item.expected_calls={7,8};
        if(mode=="forceResult")item.function_index=2;
        item.forced_value=forced;
        spec.cases.push_back(item);
    };
    witness("ordinary","5/3/33[12][12][9]");
    witness("forceRejected","fuera");
    witness("forceSelection","5/2/15[7][8]");
    witness("forceOriginalSize","4/3/33[12][12][9]",4);
    witness("forceResult","5/3/7[12][12][9]",7);
    CppInputCheck check;check.reference_checks.push_back(spec);
    require(cpp_input_check_valid(check),"Standalone vector configuration rejected");
    const std::string program=R"CPP(#include <iostream>
#include <vector>
struct Informe { std::vector<int> copia; };
auto admisible(const std::vector<int>& datos, int corte) -> bool {
    if (datos.size() > 5 || corte < 2 || corte > 15) return false;
    for (int n : datos) if (n < 2 || n > 15) return false;
    return true;
}
auto superar(const std::vector<int>& datos, int corte) -> std::vector<int> {
    std::vector<int> salida;
    for (int n : datos) if (n > corte) salida.push_back(n);
    return salida;
}
auto acumular(const std::vector<int>& datos) -> int {
    int suma{};
    for (int n : datos) suma += n;
    return suma;
}
int main() {
    std::vector<int> lote;
    for (int i{}; i < 5; ++i) {
        int n{};
        std::cin >> n;
        lote.push_back(n);
    }
    int corte{};
    std::cin >> corte;
    if (!admisible(lote,corte)) { std::cout << "fuera"; return 0; }
    const auto superiores = superar(lote,corte);
    std::vector<int> temporal;
    temporal.assign(superiores.begin(),superiores.end());
    Informe informe;
    informe.copia.swap(temporal);
    informe.copia.reserve(16);
    const int acumulado = acumular(informe.copia);
    std::cout << lote.size() << "/" << informe.copia.size() << "/" << acumulado;
    for (int n : informe.copia) std::cout << "[" << n << "]";
}
)CPP";
    for(bool correct:{true,false}) {
        CppRunRequest req;
        req.request_id=correct?412:413;req.revision=req.request_id;
        req.project_key="qa-lote";req.projects_directory=env.paths.projects;
        req.input_check=check;req.source_utf8=program;req.stdin_utf8=spec.cases.front().standard_input;
        if(!correct)replace_one(req.source_utf8,"informe.copia.reserve(16);",R"CPP(informe.copia.reserve(16);
    std::vector<int> otros;
    for (int n : lote) if (n > corte) otros.push_back(n);
    if (otros == informe.copia) {
        for (std::size_t i{}; i < otros.size(); ++i) informe.copia[i] = otros[i];
    })CPP");
        const auto result=run_cpp(req);
        const auto proof=capture_cpp_execution(req,result);
        require(result.error_utf8.empty()&&result.compilation.succeeded()&&result.execution.succeeded()&&
            result.execution.stdout_bytes==spec.cases.front().expected_outputs.front(),
            "Standalone vector execution failed "+result.error_utf8+result.compilation.stderr_bytes);
        require(proof.input_check_correct==correct&&(correct||proof.input_check_feedback.contains("acumular")),
            "Wrong vector provenance verdict "+proof.input_check_feedback);
    }
    std::cout<<"FLOW_VECTOR_REUSE_OK"<<std::endl;
}
constexpr std::array<Owner,7> editors{{
    {8,"block_0007_0003","block_0007_0004"}, // prerequisite for the repair
    {6,"block_0005_0007","block_0005_0008"},
    {7,"block_0006_0007","block_0006_0008"},
    {8,"block_0007_0016","block_0007_0017"},
    {12,"block_0011_0012","block_0011_0013"},
    {13,"block_0012_0014","block_0012_0015"},
    {14,"block_0013_0012","block_0013_0013"}
}};
std::string label(const Owner& owner) {
    return owner.editor=="block_0007_0016"?"8b":std::to_string(owner.page);
}
const Owner& owner_for(const Sample& sample) {
    for(const auto& owner:editors)
        if(owner.page==sample.page&&sample.name.starts_with("p"+label(owner)+"_"))return owner;
    throw std::runtime_error("Unexpected editor for "+sample.name);
}
std::string source_for(const fs::path& directory,std::string_view page) {
    return cpp_input_normalize_newlines(read_text(directory/("p"+std::string(page)+"_referencia.cpp")));
}
void selection_copies(std::vector<Sample>& tests,const std::string& source) {
    // Exercise the same report with a real copy and with an unrelated vector
    // of equal contents. The ordinary cases include an empty result.
    const auto variant=[&](std::string name,std::string kind,std::string_view body,
                           std::string_view size="elegidos.size()",std::string_view sum="total(elegidos)") {
        auto program=source;
        replace_one(program,"elegidos.size()",size);
        replace_one(program,"total(elegidos)",sum);
        replace_one(program,"const auto elegidos{seleccionar(puntos, limite)};",body);
        tests.push_back({13,"p13_copia_"+name,kind,std::move(program)});
    };
    variant("cadena","valida",R"CPP(const auto recibidos = seleccionar(puntos, limite);
    const std::vector<int> copia(recibidos);
    const auto elegidos = copia;)CPP");
    variant("asignacion","valida",R"CPP(const auto recibidos = seleccionar(puntos, limite);
    std::vector<int> elegidos;
    elegidos.reserve(12);
    elegidos = recibidos;
    elegidos.reserve(24);)CPP");
    variant("movimiento","valida",R"CPP(const auto recibidos = seleccionar(puntos, limite);
    auto copia = transferir(recibidos);
    std::vector<int> elegidos;
    elegidos = std::move(copia);)CPP");
    replace_one(tests.back().source,"int main() {",R"CPP(#include <utility>
auto transferir(std::vector<int> entrada) -> std::vector<int> {
    auto destino = std::move(entrada);
    return destino;
}
int main() {)CPP");
    variant("iteradores","valida",R"CPP(const auto recibidos = seleccionar(puntos, limite);
    std::vector<int> elegidos(recibidos.begin(), recibidos.end());)CPP");
    variant("algoritmo","valida",R"CPP(const auto recibidos = seleccionar(puntos, limite);
    std::vector<int> copia;
    std::copy(recibidos.begin(), recibidos.end(), std::back_inserter(copia));
    std::vector<int> elegidos(copia.size());
    std::copy(copia.cbegin(), copia.cend(), elegidos.begin());)CPP");
    tests.back().source.insert(0,"#include <algorithm>\n#include <iterator>\n");
    variant("intermedios","valida",R"CPP(const auto recibidos = seleccionar(puntos, limite);
    auto elegidos = recibidos;
    const auto paraSumar = recibidos;
    const auto cuantos = elegidos.size();
    const int suma = total(paraSumar);)CPP","cuantos","suma");

    // Fall back to the real return during a forced-selection probe if the
    // values differ. Output perturbations alone cannot detect this substitution.
    const std::string rebuilt=R"CPP(const auto recibidos = seleccionar(puntos, limite);
    std::vector<int> otros;
    for (int x : puntos) if (x > limite) otros.push_back(x);
    )CPP";
    variant("vacia_ajena","procedimiento",rebuilt+
        "const auto& elegidos = puntos.empty() ? otros : recibidos;");
    variant("sobrescrita","procedimiento",rebuilt+R"CPP(auto elegidos = recibidos;
    if (otros == recibidos) elegidos = otros;)CPP");
    variant("reconstruida","procedimiento",rebuilt+R"CPP(auto elegidos = recibidos;
    if (!otros.empty() && otros == recibidos) {
        elegidos.clear();
        for (int x : puntos) if (x > limite) elegidos.push_back(x);
    })CPP");
    const auto split=rebuilt+R"CPP(const auto& elegidos = recibidos;
    const auto& informe = (!otros.empty() && otros == recibidos) ? otros : recibidos;)CPP";
    variant("tamano_ajeno","procedimiento",split,"informe.size()");
    variant("suma_ajena","procedimiento",split,"elegidos.size()","total(informe)");
}
void selection_integers(std::vector<Sample>& tests,const std::string& source) {
    const auto variant=[&](std::string name,std::string kind,std::string_view body) {
        auto program=source;
        replace_one(program,"const auto elegidos{seleccionar(puntos, limite)};",
            "const auto recibidos = seleccionar(puntos, limite);\n    "+std::string(body));
        tests.push_back({13,"p13_entero_"+name,kind,std::move(program)});
    };
    variant("rango","valida",R"CPP(std::vector<int> elegidos;
    for (int x : recibidos) elegidos.push_back(x);)CPP");
    variant("indice","valida",R"CPP(std::vector<int> elegidos(recibidos.size());
    for (std::size_t i{}; i < recibidos.size(); ++i) {
        const int actual{recibidos.at(i)};
        int intermedio{};
        intermedio = actual;
        elegidos[i] = intermedio;
    })CPP");
    variant("auxiliar","valida",R"CPP(std::vector<int> elegidos;
    for (int n : recibidos) {
        const int desplazado = ajustar(n);
        elegidos.push_back(desplazado - 3);
    })CPP");
    replace_one(tests.back().source,"int main() {",R"CPP(int ajustar(int valor) {
    return valor + 3;
}
int main() {)CPP");
    variant("iterador","valida",R"CPP(std::vector<int> elegidos;
    auto it = recibidos.cbegin();
    while (it != recibidos.cend()) {
        const int valor = *it++;
        elegidos.emplace_back(valor);
    })CPP");
    // Only the empty execution differs between these two programs. The
    // second one traverses the original input instead of the returned range.
    variant("vacia","valida",R"CPP(std::vector<int> elegidos;
    if (puntos.empty()) {
        for (int n : recibidos) elegidos.push_back(n);
    } else elegidos = recibidos;)CPP");
    variant("vacia_ajena","procedimiento",R"CPP(std::vector<int> elegidos;
    if (puntos.empty()) {
        for (int n : puntos) if (n > limite) elegidos.push_back(n);
    } else elegidos = recibidos;)CPP");
    // Reading the real return is insufficient. Only one of the two
    // destinations carries its positions on the nonempty witnesses.
    variant("vacia_distraccion","procedimiento",R"CPP(std::vector<int> copia, otros;
    for (int n : recibidos) copia.push_back(n);
    for (int n : puntos) if (n > limite) otros.push_back(n);
    const auto& elegidos = puntos.empty() ? otros : copia;)CPP");
    variant("escalado","valida",R"CPP(std::vector<int> elegidos;
    for (const int& n : recibidos) {
        int temporal = 2 * n;
        temporal += 4;
        temporal -= 4;
        temporal /= 2;
        elegidos.push_back(temporal);
    })CPP");

    // The ordinary return contains two sevens. Reusing position zero
    // preserves every number, the order, the count and the sum.
    variant("duplicado","procedimiento",R"CPP(auto elegidos = recibidos;
    if (recibidos.size() >= 2 && recibidos[0] == recibidos[1]) {
        const int primero = recibidos[0];
        elegidos[1] = primero;
    })CPP");
    // Even a forced return produces the expected report. Substitute only
    // when an independent calculation produces the exact same selection.
    const std::string alternate=R"CPP(std::vector<int> otros;
    for (int x : puntos) if (x > limite) otros.push_back(x);
    auto elegidos = recibidos;
    )CPP";
    variant("sobrescrito","procedimiento",alternate+R"CPP(if (otros == recibidos) {
        for (std::size_t i{}; i < otros.size(); ++i) {
            int n = recibidos[i];
            n = otros[i];
            elegidos[i] = n;
        }
    })CPP");
    variant("distraccion","procedimiento",alternate+R"CPP(if (otros == recibidos) {
        for (std::size_t i{}; i < otros.size(); ++i) {
            const int ajeno = otros[i];
            const int autentico = recibidos[i];
            if (autentico == ajeno) elegidos[i] = ajeno;
        }
    })CPP");
    variant("recalculado","procedimiento",alternate+R"CPP(if (!otros.empty() && otros == recibidos) {
        elegidos.clear();
        for (int n : otros) {
            const int desplazado = n + 3;
            elegidos.push_back(desplazado - 3);
        }
    })CPP");
    variant("cancelado","procedimiento",alternate+R"CPP(if (otros == recibidos) {
        for (std::size_t i{}; i < otros.size(); ++i) {
            int original = recibidos[i];
            elegidos[i] = otros[i] + (original - original);
        }
    })CPP");
    // Mixed template deduction needs native int. This path must still
    // verify vector receipts even if the independently built list matches.
    for (bool valid : {true,false}) {
        const std::string reserve=R"CPP(const int capacidad = limite;
    auto elegidos = recibidos;
    elegidos.reserve(std::max(1, capacidad));)CPP";
        if (valid) variant("plantilla","valida",reserve);
        else variant("plantilla_ajena","procedimiento",reserve+R"CPP(
    std::vector<int> otros;
    for (int n : puntos) if (n > limite) otros.push_back(n);
    if (otros == recibidos) elegidos = otros;)CPP");
        tests.back().source.insert(0,"#include <algorithm>\n");
    }
}
std::vector<Sample> portable(const fs::path& directory) {
    std::vector<Sample> tests;
    for(const auto& owner:editors) {
        const auto id=label(owner);
        tests.push_back({owner.page,"p"+id+"_referencia","referencia",source_for(directory,id)});
    }
    auto mean=source_for(directory,"6"),maximum=source_for(directory,"8b");
    replace_one(mean,"segundo) -> double {","segundo) {");
    replace_one(maximum,"segundo) -> int {","segundo) {");
    tests.push_back({6,"p6_media_deducida","procedimiento",mean});
    tests.push_back({8,"p8b_mayor_deducido","procedimiento",maximum});
    tests.push_back({13,"p13_omite_vacia","procedimiento",omit_empty_sum(source_for(directory,"13"))});
    // These programs keep the visible answer and all ordinary private
    // outputs. Each isolates a different reason to require a full trace.
    const auto mutate=[&](int page,std::string_view label,std::string_view from,std::string_view to){
        auto program=source_for(directory,std::to_string(page));
        replace_one(program,from,to);
        tests.push_back({page,"p"+std::to_string(page)+"_"+std::string(label),"procedimiento",program});
    };
    mutate(6,"media_constante","return (primero + segundo) / 2.0;","return 6.5;");
    mutate(7,"solo_primer_caso","mayor(primero, segundo)};",
        "primero == -4 ? mayor(primero, segundo) : (primero > segundo ? primero : segundo)};");
    mutate(13,"procesa_limite_invalido","if (!datosValidos(puntos, limite)) {",
        "if (!datosValidos(puntos, limite)) {\n"
        "        if (puntos.empty() && limite > 20) (void)total(seleccionar(puntos, limite));");
    mutate(13,"ignora_total","<< total(elegidos)",
        "<< (total(elegidos), [&] { int s{}; for (int x : elegidos) s += x; return s; }())");
    mutate(13,"ignora_original","<< puntos.size();","<< (puntos.size(), cantidad);");
    mutate(13,"recalcula_seleccion","const auto elegidos{seleccionar(puntos, limite)};",
        "(void)seleccionar(puntos, limite);\n"
        "    vector<int> elegidos; for (int x : puntos) if (x > limite) elegidos.push_back(x);");
    auto cached=source_for(directory,"13");
    replace_one(cached,"if (!datosValidos(puntos, limite)) {",
        "const auto n = puntos.size();\n    if (!datosValidos(puntos, limite)) {");
    replace_one(cached,"<< puntos.size();","<< n;");
    replace_one(cached,"elegidos.size()","std::size(elegidos)");
    tests.push_back({13,"p13_guarda_tamano","valida",cached});
    selection_copies(tests,source_for(directory,"13"));
    selection_integers(tests,source_for(directory,"13"));
    return tests;
}
std::vector<Sample> read_manifest(const fs::path& manifest) {
    const auto records=JsonObject::Parse(winrt::to_hstring(read_text(manifest)));
    std::vector<Sample> tests;
    int references=0,correct=0,procedure=0,output=0;
    for(const auto& entry:records) {
        const auto row=entry.Value().GetObject();
        const auto name=winrt::to_string(entry.Key()),kind=winrt::to_string(row.GetNamedString(L"kind"));
        const auto page=static_cast<int>(row.GetNamedNumber(L"page"));
        const fs::path path(row.GetNamedString(L"path").c_str());
        require(path.is_absolute()&&path.extension()==L".cpp","Expected a .cpp fixture");
        const auto bytes=read_text(path);
        require(state::sha256(bytes)==winrt::to_string(row.GetNamedString(L"sha256")),"Changed source "+name);
        tests.push_back({page,name,kind,cpp_input_normalize_newlines(bytes)});
        require(owner_for(tests.back()).editor==winrt::to_string(row.GetNamedString(L"owner")),
            "Mismatched manifest editor "+name);
        if(kind=="referencia") {
            require(name.ends_with("_referencia"),"Invalid reference identity");
            ++references;
        }
        if(kind=="valida")++correct;
        if(kind=="procedimiento")++procedure;
        if(kind=="salida")++output;
    }
    require(tests.size()==86&&references==7&&correct==11&&procedure==27&&output==41,"Incomplete flow matrix");
    return tests;
}

void validate_contracts(const Lesson& before,const Lesson& after,const Lesson& metadata,const fs::path& dir) {
    const auto phase=[](std::string event) {
        return cpp_function_flow_phase("LGAED_FLOW_sample_12345:"+event,"sample_12345");
    };
    const auto empty=phase("EMPTY:11:12"), filled=phase("SITES:11:13:12");
    require(empty && filled && !phase("EMPTY:0") && !phase("SITES:11:") &&
        !phase("SITES:11:0") && !phase("EMPTY:11:12\nLGAED_FLOW_sample_12345:OK"),
        "Malformed or duplicate origin trace accepted");
    require(!cpp_function_flow_confirmed({*empty}) &&
        !cpp_function_flow_confirmed({*empty,phase("SITES:11:13").value(),phase("SITES:13:12").value()}) &&
        cpp_function_flow_confirmed({*empty,*filled}) && cpp_function_flow_confirmed({*filled,*empty}),
        "An empty loop needs a matching nonempty witness, in either order");
    std::size_t cases=0,probes=0;
    for(const auto& owner:editors) {
        const auto& old=block_at(before,owner.editor);
        const auto& editor=block_at(after,owner.editor);
        const auto& projection=block_at(metadata,owner.editor);
        require(old.output_check&&editor.output_check&&old.initial_code==editor.initial_code&&
            old.standard_input==editor.standard_input&&old.output_check->cases.size()==editor.output_check->cases.size()&&
            old.output_check->input_comparison==editor.output_check->input_comparison,"Changed original editor");
        for(std::size_t i=0;i<editor.output_check->cases.size();++i){
            require(same_output_case_requirements(old.output_check->cases[i],editor.output_check->cases[i]),
                "Changed public output requirements");
            CppRunRequest req;req.stdin_utf8=editor.output_check->cases[i].standard_input;
            require(compiler_input_is_optional(editor,req)==(i!=0),"Only the first case should be mandatory");
        }
        cases+=editor.output_check->cases.size();
        require(editor.input_check==projection.input_check&&editor.required_procedures==projection.required_procedures,
            "Progress loader dropped part of a procedure");
        if(owner.editor==editors.front().editor) {
            require(editor.input_check==old.input_check&&editor.required_procedures.empty(),
                "The deliberate truncation example acquired a procedure");
            continue;
        }
        require(editor.input_check&&!editor.required_procedures.empty(),"Missing flow contract");
        const auto& check=*editor.input_check;
        require(check.reference_checks.size()==(owner.page==6?2u:1u)&&
            std::ranges::all_of(check.reference_checks,[](const auto& ref){return ref.kind=="functionFlow";}),
            "Incorrect function flow composition");
        probes+=check.probes.size();
        if(old.input_check)for(const auto& original:old.input_check->probes)
            require(std::ranges::find(check.probes,original)!=check.probes.end(),"Lost a published input probe");
    }
    require(cases==41&&probes==80,"Expected 41 public and 80 private cases");
    reject_in_both_loaders(read_text(dir/"missing.json"),"Missing function flow");
    reject_in_both_loaders(read_text(dir/"incomplete.json"),"Incomplete function flow");
    auto undeclared=JsonObject::Parse(winrt::to_hstring(after.raw_json));
    undeclared.Remove(L"compilerProcedureRequirements");
    reject_in_both_loaders(winrt::to_string(undeclared.Stringify()),"Undeclared flow");
    std::cout<<"FLOW_CONTRACTS_OK cases="<<cases<<" probes="<<probes<<std::endl;
}
void check_table(const state::StateData& data,const Lesson& lesson,std::size_t completed,bool revised=false) {
    const auto proofs=compiler_completion_snapshot(lesson,[&](const Block& block){
        return compiler_puzzle_progress_completed(data,lesson,block);
    });
    for(std::size_t i=0;i<editors.size();++i) {
        const auto& owner=editors[i];
        const auto& editor=block_at(lesson,owner.editor);
        const bool expected=i<completed&&!(revised&&owner.page==6);
        require(proofs.at(editor.stable_id)==expected&&
            compiler_puzzle_completed(data,lesson,editor)==expected&&
            compiler_puzzle_case_count(data,lesson,editor)==(expected?1u:0u)&&unlocked(data,lesson,owner)==expected,
            "Lost or extraneous progress at "+label(owner));
    }
}
void revision(const WindowsEnvironment& env,const fs::path& dir,const Lesson& edited,const state::StateData& receipts) {
    const auto revised=parse_lesson_json(read_text(dir/"revised.json"),"es");
    state::StateData reopened;
    {state::StateStore reader(env.paths.root);reopened=reader.load();}
    require(reopened==receipts,"Lost a partial or final table on reopening");
    state::prepare_lesson_state(reopened,edited);
    check_table(reopened,edited,editors.size());
    state::prepare_lesson_state(reopened,revised);
    check_table(reopened,revised,editors.size(),true);
    for(const auto& owner:editors) {
        const auto& old=block_at(edited,owner.editor);
        const auto& updated=block_at(revised,owner.editor);
        require((old.input_check!=updated.input_check)==(owner.page==6),"Unexpected revised criterion");
        const auto before=state::get_draft(receipts,draft_key("programming",edited,old),old.initial_code);
        const auto after=state::get_draft(reopened,draft_key("programming",revised,updated),updated.initial_code);
        require(before.has_saved&&after.has_saved&&before.source==after.source&&before.input==after.input&&
            before.selection_start==after.selection_start&&before.selection_end==after.selection_end,
            "Lost an existing draft during a contract revision");
    }
    const auto metadata=parse_lesson_progress_metadata(revised.raw_json,"es");
    check_table(reopened,metadata,editors.size(),true);
    // Re-evaluate exactly the changed activity using its preserved draft.
    const auto& owner=editors[1];
    const auto& editor=block_at(revised,owner.editor);
    const auto draft=state::get_draft(reopened,draft_key("programming",revised,editor),editor.initial_code);
    run_sample(env,revised,metadata,revised,reopened,owner,
        {owner.page,"p6_revalidated","valida",draft.source},2900,&reopened);
    check_table(reopened,revised,editors.size());
    std::cout<<"FLOW_REVISION_OK revalidated=1 retained=6"<<std::endl;
}
} // namespace flow_matrix

void run_flow_matrix(const WindowsEnvironment& env,const fs::path& dir,const fs::path& manifest,
        const std::string& only) {
    using namespace flow_matrix;
    if(manifest.empty()&&(only.empty()||only=="reuse")){
        independent(env);
        independent_vector(env);
        if(only=="reuse")return;
    }
    const auto before=parse_lesson_json(read_text(dir/"before.json"),"es");
    const auto after=parse_lesson_json(read_text(dir/"after.json"),"es");
    const auto edited=parse_lesson_json(read_text(dir/"edited.json"),"es");
    const auto metadata=parse_lesson_progress_metadata(after.raw_json,"es");
    validate_contracts(before,after,metadata,dir);
    const auto tests=manifest.empty()?portable(dir):read_manifest(manifest);
    state::StateData initial;
    state::prepare_lesson_state(initial,before);state::prepare_lesson_state(initial,after);
    auto accumulated=initial;
    const auto selected=[&](const Sample& test){
        return only.empty()||only==test.name||only==label(owner_for(test));
    };
    const bool needs_first=only=="8b"||only.starts_with("p8b_");
    unsigned count=0,failed=0;
    const auto run=[&](const Sample& test,const state::StateData& seed,state::StateData* receipts=nullptr) {
        const auto& owner=owner_for(test);
        std::cout<<"RUN "<<test.name<<std::endl;
        try {
            if(test.name=="p6_media_deducida")legacy_case(env,before,after,owner,test);
            run_sample(env,after,metadata,edited,seed,owner,test,++count+2000,receipts);
        } catch(const std::exception& error) {
            ++failed;std::cerr<<"FAIL "<<test.name<<" "<<error.what()<<std::endl;
        }
    };
    // Accumulate only authenticated reference attempts. Independent variants
    // start without credit, except for the real prerequisite on page eight.
    for(std::size_t i=0;i<editors.size();++i) {
        const auto& owner=editors[i];
        const auto name="p"+label(owner)+"_referencia";
        const auto it=std::ranges::find(tests,name,&Sample::name);
        require(it!=tests.end()&&it->kind=="referencia","Missing "+name);
        if(!selected(*it)&&!(i==0&&needs_first))continue;
        run(*it,accumulated,&accumulated);
        if(i==0)initial=accumulated;
        if(only.empty()&&!failed)check_table(accumulated,after,i+1);
    }
    if(only.empty()&&!failed)revision(env,dir,edited,accumulated);
    for(const auto& test:tests)if(test.kind!="referencia"&&selected(test))run(test,initial);
    require(failed==0,std::to_string(failed)+" failed flow variants");
    require(count>static_cast<unsigned>(needs_first),"No matching flow sample");
    std::cout<<"FLOW_MATRIX_OK "<<count<<std::endl;
}
