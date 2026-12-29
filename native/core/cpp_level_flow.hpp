#pragma once
#include "core/cpp_level_signature.hpp"
#include "core/cpp_level_observer.hpp"
#include "core/cpp_vector_origin.hpp"

namespace lgaed::curriculum::cpp_level_flow_detail {
inline std::string feedback(std::string_view event){
    if(event=="LEVEL_VALIDATE")return "Revisa el resultado de la validación para todas las longitudes y los dos extremos del intervalo.";
    if(event=="LEVEL_CLAMP")return "Comprueba el retorno para un solo nivel, tanto dentro como fuera del intervalo de ajuste.";
    if(event=="LEVEL_REJECT")return "Cuando la validación rechaza los datos, conserva el vector y omite el ajuste y el recuento.";
    if(event=="LEVEL_ORDER")return "Comprueba la validación antes de ajustar y usa su resultado para decidir si puedes continuar.";
    if(event=="LEVEL_ORDER_COUNT")return "Llama al recuento sobre el vector ya ajustado antes de imprimir.";
    if(event=="LEVEL_COUNT")return "Revisa el resultado del recuento de los elementos que alcanzan el límite.";
    if(event=="LEVEL_MUTATE")return "Conserva todos los valores originales hasta que termine la validación. Una consulta no debe cambiarlos.";
    if(event=="LEVEL_INPUT")return "Usa los valores leídos en sus posiciones originales al llamar a la función.";
    if(event=="LEVEL_ORIGINAL")return "Pasa el vector original por referencia a la función que lo modifica.";
    if(event=="LEVEL_SIZE")return "Mantén el tamaño del vector original durante el ajuste.";
    if(event=="LEVEL_POSITION")return "Llama a la función para cada posición con el nivel de esa posición, incluso si ya está en el intervalo.";
    if(event=="LEVEL_RETURN")return "Guarda en cada posición el resultado que devuelve la función al recibir ese elemento.";
    if(event=="LEVEL_SAVE"||event=="LEVEL_SCALAR")return "Conserva el dato original y guarda el resultado que devuelve la función en otra variable antes de mostrarlo.";
    return "Revisa el ajuste de cada posición del vector original y el orden de las llamadas.";
}

struct Change {std::size_t start,end;std::string text;};
// With an implicit conversion in both directions, the conditional operator
// cannot choose between a tagged int and a literal. Lift bare integer arms
// only. Comparisons, subscripts, template arguments and strings stay intact.
inline std::optional<std::string> tagged_literals(std::string_view client,const std::string& scope){
    if(client.find('?')==client.npos&&client.find("auto")==client.npos)return std::string(client);
    const auto scanned=cpp_expression_repair_detail::tokens(client);
    if(!scanned)return {};
    const auto t=code(*scanned);
    std::string result;
    std::size_t start=0,questions=0;
    for(std::size_t i=0;i+2<t.size();++i){
        // A local inferred from zero must retain subsequent input receipts.
        const bool local=i>=2&&t[i-2].value=="id:auto"&&identifier(t[i-1].value)&&
            (t[i].value=="op:="||t[i].value=="op:{");
        const bool first=t[i].value=="op:?";
        if(first)++questions;
        else if(t[i].value=="op::"&&questions)--questions;
        else if(!local)continue;
        const auto& n=t[i+1];
        if(!n.value.starts_with("number:")||n.value.find_first_not_of("0123456789",7)!=n.value.npos)continue;
        const auto& next=t[i+2].value;
        if(next!="op::"&&(first||(next!="op:)"&&next!="op:;"&&next!="op:}"&&next!="op:,")))continue;
        result+=client.substr(start,n.begin-start);
        result+=" "+scope+"Element("+n.value.substr(7)+") ";
        start=n.end;
    }
    result+=client.substr(start);
    return result;
}
// Observe a stored value after its initializer/assignment. The receipt, not
// the spelling of an expression, establishes whether the return reached it.
inline void scalar_stores(const Tokens& t,const CppFunctionSignatureMatch& main,
        const std::string& fn,const std::string& scope,std::vector<Change>& changes){
    std::size_t start=0;
    for(std::size_t i=0;i<t.size()&&t[i].begin<main.body_close;++i){
        if(t[i].begin<=main.body_open){start=i+1;continue;}
        if(t[i].value!="op:;")continue;
        for(auto j=start+1;j<i;++j){
            if(t[j].value!="id:"+fn)continue;
            for(auto k=start+1;k<j;++k){
                if(t[k].value!="op:="&&t[k].value!="op:{"&&t[k].value!="op:(")continue;
                const auto& left=t[k-1].value;
                if(!identifier(left)||left=="id:if"||left=="id:return")continue;
                changes.push_back({t[i].end,t[i].end,"\n"+scope+"store("+left.substr(3)+");\n"});
                break;
            }
            break;
        }
        start=i+1;
    }
}

inline std::optional<std::string> probe(std::string_view source,const CppReferenceCheck& spec,
        const CppReferenceCase& witness,const Matches& matches,const std::string& ns,const std::string& marker){
    const auto entry=cpp_function_signature_check(source,{"main","int",{}});
    const auto scanned=cpp_expression_repair_detail::tokens(source);
    if(!entry||!scanned||matches.empty())return {};
    const bool scalar=spec.operations.size()==1&&spec.operations.front()=="clampLevel";
    const auto scope="::"+ns+"::";
    std::vector<Change> changes{{entry->body_open+1,entry->body_open+1,
        "\n"+scope+"Completion "+ns+"_completion;\n"}};
    if(scalar)scalar_stores(code(*scanned),*entry,matches.front().name,scope,changes);
    const auto placeholder="/*"+ns+"*/";
    std::string raw;
    for(std::size_t i=0;i<matches.size();++i){
        const auto& fn=matches[i];
        if(fn.parameter_names.size()!=1||fn.parameter_names.front().empty()||
            fn.body_open>=fn.body_close||fn.body_close>=source.size())return {};
        const auto& param=fn.parameter_names.front();
        const auto& op=spec.operations[i];
        const bool single=op=="clampLevel";
        const auto wrapper=single?"clamp_one":op=="validateLevels"?"validate":op=="adjustLevels"?"adjust":"tally";
        std::string content(source.substr(fn.body_open,fn.body_close-fn.body_open+1));
        std::string lambda;
        if(single){
            // Keep scalar arithmetic and library overloads (e.g. std::clamp)
            // on native int, but tag both sides of this function's boundary.
            raw=std::move(content);content=placeholder;
            lambda="("+scope+"Raw "+param+")->"+scope+"Raw ";
        }else lambda=op=="validateLevels"?"()->bool ":op=="adjustLevels"?"()->decltype(auto) ":"()->"+scope+"Raw ";
        changes.push_back({fn.body_open,fn.body_close+1,
            "{return "+scope+wrapper+"("+param+",[&]"+lambda+content+");}"});
    }
    std::ranges::sort(changes,{},&Change::start);
    std::string client;
    std::size_t pos=0;
    for(const auto& change:changes){
        if(change.start<pos||change.end>source.size())return {};
        client+=source.substr(pos,change.start-pos);
        client+=change.text;pos=change.end;
    }
    client+=source.substr(pos);
    const auto compatible=tagged_literals(client,scope);
    if(!compatible)return {};
    auto observed=cpp_vector_origin::instrument(*compatible,scope,{},true);
    if(!observed)return {};
    if(!raw.empty()){
        const auto at=observed->find(placeholder);
        if(at==std::string::npos)return {};
        observed->replace(at,placeholder.size(),raw);
    }
    std::string values;
    for(const auto& text:witness.expected_areas){
        int n{};
        if(std::from_chars(text.data(),text.data()+text.size(),n).ec!=std::errc{})return {};
        values+=std::to_string(n)+",";
    }
    std::string driver=R"CPP(#include <algorithm>
#include <cstdlib>
#include <cstdio>
#include <functional>
#include <iostream>
#include <utility>
#include <type_traits>
#include <vector>
namespace )CPP"+ns+" {\n";
    driver+=cpp_vector_origin::make_integer_observer(lifetime);
    const auto flag=[](bool b){return std::string(b?"true":"false");};
    driver+="enum Mode { ordinary,forceElement,forceRejected,forceResult };\n"
        "constexpr auto prefix=\""+marker+"\";\nconstexpr Mode mode="+witness.mode+";\n"
        "constexpr int forced="+std::to_string(witness.forced_value)+
        ", low="+std::to_string(spec.minimum)+", high="+std::to_string(spec.maximum)+
        ", lower="+std::to_string(spec.floor)+", upper="+std::to_string(spec.ceiling)+";\n"
        "constexpr unsigned capacity="+std::to_string(spec.max_count)+";\n"
        "constexpr bool scalar="+flag(scalar)+", validates="+flag(spec.operations.front()=="validateLevels")+
        ", adjusts="+flag(matches.size()>=2)+", counts="+flag(matches.size()==4)+
        ", from_stream="+flag(!witness.standard_input.empty())+";\n"
        "const ::std::vector<int> input={"+values+"};\n";
    driver+=observer;
    driver+="}\n"+*observed;
    return driver;
}
} // namespace lgaed::curriculum::cpp_level_flow_detail
