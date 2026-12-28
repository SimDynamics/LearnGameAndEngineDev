#include "core/cpp_read_reference_usage_check.hpp"
#include <iostream>
#include <stdexcept>

using namespace lgaed::curriculum;
namespace {
constexpr std::string_view nonce="a1B2_c3D4_987654";
constexpr auto requirements=[]{
    return std::vector<CppFunctionSignatureRequirement>{
        {"","bool",{"constStringRef","constStringRef"}},
        {"","int",{"constIntVectorRef","intValue"}}
    };
};

void require(bool condition,std::string_view message) {
    if(!condition)throw std::runtime_error(std::string(message));
}
std::string fixture(std::string_view variant="actual") {
    // The definitions are intentionally reversed relative to the roles in
    // the contract; their order in the source is not their execution order.
    std::string code=R"(#include <iostream>
#include <string>
#include <vector>
int piezas(std::vector<int> const& caja,int requerido) {
    if(caja.empty()) return 0;
    int resultado=0;
    for(int valor:caja) if(valor>requerido) ++resultado;
    return resultado;
}
bool pedidoEsIgual(std::string const& lado,const std::string& otro) {
    if(lado.empty()) return otro.empty();
    return lado==otro;
}
int main() {
    using namespace std;
    string etiqueta,pedido;
    int limite,cantidad;
    cin>>etiqueta>>pedido>>limite>>cantidad;
    vector<int> cajas;
    for(int i=0;i<cantidad;++i){int n;cin>>n;cajas.push_back(n);}
)";
    if(variant=="actual")code+=R"(
    if(!pedidoEsIgual(etiqueta,pedido)){cout<<"Otro pedido";return 0;}
    cout<<"Revisar: "<<piezas(cajas,limite);
)";
    else if(variant=="ignored-bool")code+=R"(
    pedidoEsIgual(etiqueta,pedido);
    if(etiqueta!=pedido){cout<<"Otro pedido";return 0;}
    cout<<"Revisar: "<<piezas(cajas,limite);
)";
    else if(variant=="unconditional")code+=R"(
    const bool misma=pedidoEsIgual(etiqueta,pedido);
    const int total=piezas(cajas,limite);
    if(misma)cout<<"Revisar: "<<total;else cout<<"Otro pedido";
)";
    else if(variant=="ignored-count")code+=R"(
    if(!pedidoEsIgual(etiqueta,pedido)){cout<<"Otro pedido";return 0;}
    piezas(cajas,limite);
    int total=0; for(int valor:cajas)if(valor>limite)++total;
    cout<<"Revisar: "<<total;
)";
    else if(variant=="unused")code+=R"(
    if(etiqueta!=pedido){cout<<"Otro pedido";return 0;}
    int total=0; for(int valor:cajas)if(valor>limite)++total;
    cout<<"Revisar: "<<total;
)";
    else throw std::runtime_error("Unknown fixture variant");
    return code+"}\n";
}
std::vector<CppFunctionSignatureMatch> matches(std::string_view source) {
    std::vector<CppFunctionSignatureMatch> resolved;
    for(const auto& requirement:requirements()) {
        const auto match=cpp_function_signature_check(source,requirement);
        require(match.has_value(),"Missing free-named required definition");
        resolved.push_back(*match);
    }
    return resolved;
}
std::string marker(std::size_t index) {
    return "\nLGAED_REF_"+std::string(nonce)+":"+std::to_string(index)+"\n";
}
}

int main(int argc,char** argv) {
    try {
        using Mode=CppReadReferenceUsageMode;
        if(argc==4&&std::string_view(argv[1])=="--emit") {
            const std::string source=fixture(argv[2]);
            const std::string_view mode=argv[3];
            const auto selected=mode=="ordinary"?Mode::ordinary:
                mode=="false"?Mode::force_comparison_false:
                mode=="true"?Mode::force_comparison_true:
                mode=="count"?Mode::force_count:throw std::runtime_error("Unknown mode");
            const auto probe=make_cpp_read_reference_usage_probe(source,matches(source),nonce,
                selected,selected==Mode::force_count?1:0,17);
            require(probe.has_value(),"Cannot create executable private fixture");
            std::cout<<probe->source;
            return 0;
        }
        const auto source=fixture();
        const auto selected=matches(source);
        require(selected.size()==2&&selected[0].name=="pedidoEsIgual"&&selected[1].name=="piezas",
            "Free names and reverse definition order were not preserved");
        const auto ordinary=make_cpp_read_reference_usage_probe(source,selected,nonce);
        require(ordinary.has_value(),"Ordinary probe generation failed");
        const auto count_entry=ordinary->source.find("::record(1u)");
        const auto comparison_entry=ordinary->source.find("::record(0u)");
        require(count_entry!=std::string::npos&&comparison_entry!=std::string::npos&&count_entry<comparison_entry,
            "Markers were not inserted into the actual definitions");
        require(ordinary->source.find("if(caja.empty()) return 0;")!=std::string::npos&&
            ordinary->source.find("return lado==otro;")!=std::string::npos,
            "Ordinary probe changed the original function body");
        const auto denied=make_cpp_read_reference_usage_probe(source,selected,nonce,Mode::force_comparison_false);
        const auto allowed=make_cpp_read_reference_usage_probe(source,selected,nonce,Mode::force_comparison_true);
        const auto counted=make_cpp_read_reference_usage_probe(source,selected,nonce,Mode::force_count,1,17);
        require(denied&&allowed&&counted,"Return perturbation generation failed");
        require(denied->source.find("-> bool {")!=std::string::npos&&
            denied->source.find("})();\nreturn false;")!=std::string::npos&&
            allowed->source.find("})();\nreturn true;")!=std::string::npos&&
            counted->source.find("-> int {")!=std::string::npos&&
            counted->source.find("})();\nreturn 17;")!=std::string::npos,
            "Perturbation did not preserve the body and replace the selected result");
        // Repair exercises ask for one named definition. The same mechanism
        // must work without a second role or a particular parameter name.
        const auto repaired=R"(#include <vector>
int contarDesde(std::vector<int> const& valores,int piso) {
    int cuenta=0;for(auto v:valores)if(v>=piso)++cuenta;
    return cuenta;
})";
        const auto named=cpp_function_signature_check(repaired,
            CppFunctionSignatureRequirement{"contarDesde","int",{"constIntVectorRef","intValue"}});
        require(named.has_value(),"Named repair signature was not found");
        const auto repair=make_cpp_read_reference_usage_probe(repaired,{*named},nonce,Mode::force_count,0,2);
        require(repair&&repair->source.find("::record(0u)")!=std::string::npos&&
            repair->source.find("})();\nreturn 2;")!=std::string::npos,
            "Single-function repair requires the same actual use witness");
        auto invalid=selected;invalid[1].body_close=invalid[0].body_close;
        require(!make_cpp_read_reference_usage_probe(source,invalid,nonce)&&
            !make_cpp_read_reference_usage_probe(source,selected,"bad nonce!")&&
            !make_cpp_read_reference_usage_probe(source+std::string(nonce),selected,nonce)&&
            !make_cpp_read_reference_usage_probe(source,selected,nonce,Mode::force_count,2)&&
            !make_cpp_read_reference_usage_probe(source,selected,nonce,Mode::force_count,1,1000001),
            "Invalid/conflicting probe plan was accepted");
        const auto verify=[&](std::string stream,std::vector<std::size_t> expected,bool accepted){
            require(validate_cpp_read_reference_usage_trace(stream,nonce,expected)==accepted,
                "Trace did not distinguish the exact execution sequence");
        };
        verify(marker(0)+marker(1),{0,1},true);
        verify(marker(0),{0},true);
        verify(marker(0)+marker(1),{0},false);  // unconditional count
        verify(marker(1)+marker(0),{0,1},false);  // reversed execution
        verify(marker(0)+marker(0)+marker(1),{0,1},false);  // repeated comparison
        verify("",{0,1},false);  // declarations never called
        verify(marker(0),{0,1},false);
        verify("student stderr"+marker(0)+"between"+marker(1),{0,1},true);
        verify("LGAED_REF_"+std::string(nonce)+":00\n",{0},false);
        verify("LGAED_REF_"+std::string(nonce)+":0",{0},false);
        verify("LGAED_REF_"+std::string(nonce)+":0\r\n",{0},true);
        verify("LGAED_REF_wrong_nonce:0\n",{0},false);
        std::cout<<"Read-reference real-call and perturbation plan tests passed\n";
    }catch(const std::exception& e) {
        std::cerr<<e.what()<<'\n';return 1;
    }
}
