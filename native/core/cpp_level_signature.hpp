#pragma once
#include "core/cpp_reference_contract.hpp"
#include <map>

namespace lgaed::curriculum::cpp_level_flow_detail {
using namespace cpp_function_signature_detail;
using Matches=std::vector<CppFunctionSignatureMatch>;

inline Tokens code(const Tokens& scanned) {
    Tokens result;
    for(const auto& t:scanned)
        if(!t.value.starts_with("comment:")&&!t.value.starts_with("directive:"))result.push_back(t);
    return result;
}

// A value parameter is an option for a query, never for the mutator. Keep this
// extension local: other functionFlow contracts require a const reference.
inline std::optional<Parameter> argument(Views v) {
    if(auto p=parameter(v))return p;
    if(v.empty()||!identifier(v.back()))return {};
    std::string name(v.back().substr(3));v.pop_back();
    const_end(v);strip_std(v);
    if(vector_type(v))return Parameter{"intVectorValue",name};
    return {};
}
inline bool integer_result(Views v) {
    const_end(v);strip_std(v);
    if(v.empty())return false;
    if(exact(v,{"id:size_t"}))return true;
    if(!v.empty()&&(v.front()=="id:signed"||v.front()=="id:unsigned")){
        v.erase(v.begin());
        if(v.empty())return true;
    }
    if(!v.empty()&&v.back()=="id:int")v.pop_back();
    return v.empty()||exact(v,{"id:long"})||exact(v,{"id:long","id:long"})||exact(v,{"id:short"});
}
inline std::string task_hint(std::string_view op) {
    if(op=="clampLevel")return "La función que calcula un nivel debe recibir un entero por valor y devolver un entero.";
    if(op=="adjustLevels")return "El ajuste debe recibir el vector original por referencia y modificar sus elementos.";
    if(op=="validateLevels")return "Revisa la declaración de la función que valida el vector y devuelve un bool.";
    return "Revisa la declaración del recuento. Debe consultar el vector y devolver una cantidad entera.";
}

// Collapse only the editable slots declared by the initial program. A body
// already present in that program is protected, even when its name is a role.
inline std::optional<Views> skeleton(const Tokens& t,const CppReferenceCheck& spec,
        std::set<std::string>& slots,bool initial) {
    Views out;
    bool binding=false;
    for(std::size_t i=0;i<t.size();++i){
        out.push_back(t[i].value);
        if(spec.preserve=="rangeBinding"&&t[i].value=="id:for"&&!binding){
            if(i+1>=t.size()||t[i+1].value!="op:(")return {};
            const auto end=matching(t,i+1,t.size(),"op:(","op:)");
            auto colon=i+2;
            while(colon<end&&t[colon].value!="op::")++colon;
            if(colon==end||colon<i+4||!identifier(t[colon-1].value))return {};
            // The loop variable and range are part of the original code.
            // Dynamic position receipts check whether writes reached the vector.
            binding=true;i=colon-2;
        }
        if(spec.preserve!="definitions"||!identifier(t[i].value)||i+1>=t.size()||t[i+1].value!="op:(")continue;
        const auto name=t[i].value.substr(3);
        const auto req=std::ranges::find(spec.signatures,name,&CppFunctionSignatureRequirement::name);
        if(req==spec.signatures.end()||(!initial&&!slots.contains(name)))continue;
        const auto end=matching(t,i+1,t.size(),"op:(","op:)");
        if(end+1>=t.size()||t[end+1].value!=(initial?"op:;":"op:{"))continue;
        const auto arg=argument(views(t,i+2,end));
        if(!arg||arg->type!=req->parameters[0])continue;
        if(initial)slots.insert(name);
        else slots.erase(name);
        i=initial?end+1:matching(t,end+1,t.size(),"op:{","op:}");
        if(i>=t.size())return {};
    }
    if(spec.preserve=="rangeBinding"&&!binding)return {};
    return out;
}
inline bool preserved(const Tokens& input,const CppReferenceCheck& spec){
    if(spec.preserve=="none")return true;
    const auto scanned=cpp_expression_repair_detail::tokens(spec.template_source);
    if(!scanned)return false;
    const auto original=code(*scanned);
    std::set<std::string> slots;
    const auto expected=skeleton(original,spec,slots,true);
    if(!expected||(spec.preserve=="definitions"&&slots.empty()))return false;
    const auto actual=skeleton(input,spec,slots,false);
    return slots.empty()&&actual==expected;
}

inline std::optional<Matches> signatures(const Tokens& t,const CppFunctionSignatureMatch& entry,
        const CppReferenceCheck& spec,std::string* feedback) {
    const auto fail=[&](std::string hint)->std::optional<Matches>{
        if(feedback)*feedback=std::move(hint);
        return {};
    };
    const bool by_role=spec.placement=="byRole";
    // Resolve the mutator first. A scalar helper it uses takes precedence
    // over an unrelated int(int) function declared earlier in the file.
    struct Candidate {CppFunctionSignatureMatch fn;bool deduced;};
    std::vector<std::vector<Candidate>> choices(spec.operations.size());
    std::size_t first=0;
    for(std::size_t i=0;i<t.size();++i){
        const bool body=t[i].value=="op:{";
        if(!body&&t[i].value!="op:;")continue;
        auto start=first;
        const auto last=body?matching(t,i,t.size(),"op:{","op:}"):i;
        if(last==t.size())return fail("Revisa las llaves de cada definición.");
        first=last+1;
        const auto brace=i;i=last;
        if(start==brace)continue;
        auto open=start;
        while(open<brace&&t[open].value!="op:(")++open;
        if(open==brace||open<=start+1||!identifier(t[open-1].value)){
            const auto prefix=views(t,start,brace);
            if(by_role&&t[start].value!="id:using"&&t[start].value!="id:typedef"&&
               t[start].value!="id:struct"&&t[start].value!="id:class"&&t[start].value!="id:enum"&&
               std::ranges::find(prefix,"id:const")==prefix.end()&&std::ranges::find(prefix,"id:constexpr")==prefix.end())
                return fail("Mantén el estado en variables locales. Pasa los datos y resultados entre las funciones.");
            continue;
        }
        if(!body||t[brace].begin==entry.body_open)continue;
        const auto close=matching(t,open,brace,"op:(","op:)");
        if(close==brace)continue;
        const auto p=argument(views(t,open+1,close));
        if(!p||p->name.empty())continue;
        const auto name=t[open-1].value.substr(3);
        while(start<open-1&&(t[start].value=="id:static"||t[start].value=="id:inline"||
              t[start].value=="id:constexpr"||t[start].value=="id:extern"))++start;
        auto type=views(t,start,open-1);
        for(auto j=close+1;j<brace;++j)if(t[j].value=="op:->")type=views(t,j+1,brace);
        auto rt=canonical_return(type);
        if(by_role&&p->type=="intVectorRef"){
            auto value=type;
            if(!value.empty()&&value.back()=="op:&")value.pop_back();
            const_end(value);strip_std(value);
            if(vector_type(value)||exact(type,{"id:auto","op:&"}))rt="mutator";
        }
        if(by_role&&exact(type,{"id:auto"})){
            const auto content=views(t,brace+1,last);
            if(p->type=="intValue")rt="int";
            else if(std::ranges::find(content,"id:return")==content.end())rt="void";
            else if(std::ranges::find(content,"id:false")!=content.end()||
                    std::ranges::find(content,"id:true")!=content.end())rt="bool";
            else rt="deduced";
        }
        for(std::size_t k=0;k<choices.size();++k){
            const auto& req=spec.signatures[k];
            const auto& op=spec.operations[k];
            const bool query=op=="validateLevels"||op=="countCeiling";
            if(!by_role&&name!=req.name)continue;
            if(p->type!=req.parameters[0]&&!(by_role&&query&&
               (p->type=="intVectorRef"||p->type=="intVectorValue")))continue;
            if(rt!=req.return_type&&!(by_role&&((op=="adjustLevels"&&rt=="mutator")||(query&&rt=="deduced")||
               (op=="countCeiling"&&integer_result(type)))))continue;
            if(!by_role&&t[last].begin>=entry.body_open)return fail("Define "+name+" antes de main.");
            choices[k].push_back({{name,{p->name},t[brace].begin,t[last].begin,
                t[open].begin,t[close].begin},rt=="deduced"});
        }
    }
    const auto uses=[&](const CppFunctionSignatureMatch& caller){
        std::map<std::string,std::size_t> result;
        for(const auto& token:t)if(token.begin>caller.body_open&&token.begin<caller.body_close&&identifier(token.value))
            result.try_emplace(token.value.substr(3),token.begin);
        return result;
    };
    const auto in_main=uses(entry);
    const auto resolve=[&](std::size_t k,const auto& caller,std::size_t mutation){
        CppFunctionSignatureMatch best;
        unsigned rank=0;
        for(const auto& c:choices[k]){
            const auto site=caller.find(c.fn.name);
            unsigned score=c.deduced?1:2;
            if(site!=caller.end()){
                score+=4;
                // Two auto queries can have the same parameter list. Their
                // order in main is a hint only. The native probe checks types.
                if(c.deduced&&mutation&&((spec.operations[k]=="validateLevels")==(site->second<mutation)))++score;
            }
            if(score>rank){rank=score;best=c.fn;}
        }
        return best;
    };
    Matches found(choices.size());
    std::size_t mutation=0;
    if(by_role){
        found[2]=resolve(2,in_main,0);
        if(auto it=in_main.find(found[2].name);it!=in_main.end())mutation=it->second;
        found[1]=resolve(1,uses(found[2]),0);
    }
    std::set<std::string> roles;
    for(std::size_t k=0;k<found.size();++k){
        if(!by_role||k==0||k==3)found[k]=resolve(k,in_main,mutation);
        if(found[k].name.empty()||!roles.insert(found[k].name).second){
            if(!by_role&&spec.signatures[k].parameters[0]=="constIntVectorRef")
                return fail("Define "+spec.signatures[k].name+" en su sitio con el vector por referencia constante y el retorno pedido.");
            return fail(task_hint(spec.operations[k]));
        }
    }
    if(!preserved(t,spec)){
        if(spec.preserve=="rangeBinding")return fail("Revisa la declaración del elemento del bucle de ajuste. Conserva la inicialización, la llamada y el recorrido de salida.");
        if(spec.preserve=="definitions")return fail("Completa las declaraciones en su sitio. Conserva main y las definiciones que ya estaban escritas.");
        return fail("Conserva el programa inicial, incluidas las llamadas y su orden. Ejecuta el código que recibiste.");
    }
    return found;
}
} // namespace lgaed::curriculum::cpp_level_flow_detail
