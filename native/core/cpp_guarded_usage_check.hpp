#pragma once
#include "core/cpp_reference_contract.hpp"
#include "core/cpp_read_reference_usage_check.hpp"
#include <charconv>
#include <map>
#include <sstream>

namespace lgaed::curriculum {
namespace cpp_guarded_usage_detail {
using Token=cpp_expression_repair_detail::Token;
using Tokens=std::vector<Token>;

inline std::size_t skip_comments(const Tokens& ts,std::size_t i) {
    while(i<ts.size()&&ts[i].value.starts_with("comment:"))++i;
    return i;
}
inline std::size_t match(const Tokens& ts,std::size_t i,std::string_view open,std::string_view close) {
    if(i>=ts.size()||ts[i].value!=open)return ts.size();
    return cpp_function_signature_detail::matching(ts,i,ts.size(),open,close);
}
// Bound the right operand at unary-expression precedence. Parentheses,
// subscripts, function calls, member access and ordinary casts stay inside the
// operand. The original compiler still checks the unmodified source first.
inline std::size_t unary_end(const Tokens& ts,std::size_t i,unsigned depth=0) {
    i=skip_comments(ts,i);
    if(i>=ts.size()||depth>64)return ts.size();
    const auto& v=ts[i].value;
    if(v=="op:+"||v=="op:-"||v=="op:!"||v=="op:~"||v=="op:*"||v=="op:&"||v=="op:++"||v=="op:--")
        return unary_end(ts,i+1,depth+1);
    if(v=="id:static_cast"||v=="id:dynamic_cast"||v=="id:const_cast"||v=="id:reinterpret_cast") {
        const auto p=skip_comments(ts,i+1);
        if(p>=ts.size()||ts[p].value!="op:<")return ts.size();
        const auto e=match(ts,p,"op:<","op:>");
        if(e>=ts.size())return ts.size();
        i=skip_comments(ts,e+1);
        if(i>=ts.size()||ts[i].value!="op:(")return ts.size();
        i=match(ts,i,"op:(","op:)");
        if(i>=ts.size())return ts.size();
        ++i;
    } else if(v=="op:(") {
        const auto e=match(ts,i,"op:(","op:)");
        if(e>=ts.size())return ts.size();
        if(e==i+2&&(ts[i+1].value=="id:int"||ts[i+1].value=="id:long"||
            ts[i+1].value=="id:short"||ts[i+1].value=="id:bool"||ts[i+1].value=="id:double"))
            return unary_end(ts,e+1,depth+1);
        i=e+1;
    } else if(v.starts_with("id:")||v.starts_with("number:")||v.starts_with("literal:")||v=="op:::") {
        if(v=="op:::") {i=skip_comments(ts,i+1);if(i>=ts.size()||!ts[i].value.starts_with("id:"))return ts.size();}
        ++i;
    } else return ts.size();
    for(;;) {
        const auto j=skip_comments(ts,i);
        if(j>=ts.size())return i;
        const auto& k=ts[j].value;
        if(k=="op:("||k=="op:[") {
            const auto end=match(ts,j,k,k=="op:("?"op:)":"op:]");
            if(end>=ts.size())return ts.size(); i=end+1;
        } else if(k=="op:."||k=="op:->"||k=="op:::") {
            const auto t=skip_comments(ts,j+1);
            if(t>=ts.size()||!ts[t].value.starts_with("id:")) return ts.size();
            i=t+1;
        } else if(k=="op:++"||k=="op:--")i=j+1;
        else return i;
    }
}
inline std::size_t assignment_end(const Tokens& ts,std::size_t i) {
    unsigned conditional=0;
    for(;i<ts.size();++i) {
        const auto& v=ts[i].value;
        if(v=="op:("||v=="op:["||v=="op:{") {
            const auto end=match(ts,i,v,v=="op:("?"op:)":v=="op:["?"op:]":"op:}");
            if(end>=ts.size())return ts.size();i=end;
        } else if(v=="op:?")++conditional;
        else if(v=="op:")return i; // defensive, never the C++ colon token
        else if(v=="op::") {if(conditional)--conditional;else return i;}
        else if(v=="op:;"||v=="op:)"||v=="op:]"||v=="op:}"||(v=="op:,"&&!conditional))return i;
    }
    return ts.size();
}
inline std::string prefix(std::string_view nonce) {return "LGAED_GUARD_"+std::string(nonce)+":";}
inline std::optional<std::vector<int>> input_values(std::string_view text) {
    std::istringstream in{std::string(text)};
    std::vector<int> result;int x;
    while(in>>x){result.push_back(x);if(result.size()>32)return {};}
    if(!in.eof()||result.empty())return {};
    return result;
}
}

struct CppGuardedUsagePlan {std::string source;};
inline std::optional<CppGuardedUsagePlan> make_cpp_guarded_usage_probe(
    std::string_view source,const CppReferenceCheck& spec,const CppReferenceCase& witness,
    const std::vector<CppFunctionSignatureMatch>& matches,std::string_view nonce) {
    using namespace cpp_guarded_usage_detail;
    const bool composition=spec.kind=="compositionUsage";
    if((spec.kind!="guardedUsage"&&!composition)||matches.size()!=spec.signatures.size()||
       !cpp_reference_check_valid(spec)||!cpp_read_reference_usage_detail::valid_nonce(nonce)||
       source.find(nonce)!=source.npos)return {};
    auto scanned=cpp_expression_repair_detail::tokens(source);
    if(!scanned||!cpp_expression_repair_detail::source_tokens_valid(*scanned))return {};
    const auto& ts=*scanned;
    const std::string ns="lgaed_guard_"+std::string(nonce);
    // Insertion ordering at shared byte offsets preserves nested expressions:
    // all closing parentheses precede subsequent source text.
    std::map<std::size_t,std::string> before,after;
    for(std::size_t i=0;i<ts.size();++i) {
        const auto& t=ts[i];
        const bool div=t.value=="op:/"||t.value=="op:/=";
        const bool rem=t.value=="op:%"||t.value=="op:%=";
        if(!div&&!rem)continue;
        const std::string op=div?"/":"%";
        if(!composition&&std::ranges::find(spec.guarded_operations,op)==spec.guarded_operations.end())continue;
        // Slash and percent tokens in comments, strings or include directives are
        // not operators. The lexical scanner preserves those as single tokens.
        const auto start=skip_comments(ts,i+1);
        const auto end=t.value=="op:/="||t.value=="op:%="?assignment_end(ts,start):unary_end(ts,start);
        if(start>=ts.size()||end<=start||end>ts.size())return {};
        before[ts[start].begin]+="::"+ns+"::operand((";
        after[ts[end-1].end]= "), '"+op+"')"+after[ts[end-1].end];
    }
    for(std::size_t i=0;i<matches.size();++i) {
        const auto& m=matches[i];
        if(m.body_open>=m.body_close||m.body_close>=source.size()||
           m.parameter_names.size()!=spec.signatures[i].parameters.size()||
           std::ranges::any_of(m.parameter_names,[](const auto& p){return p.empty();}))return {};
        std::string entry="\n::"+ns+"::enter("+std::to_string(i);
        for(const auto& p:m.parameter_names)entry+=", "+p;
        entry+=");\n";
        const auto rt=spec.signatures[i].return_type;
        const bool suppress=composition&&witness.mode=="suppressReport"&&witness.function_index==i;
        before[m.body_open+1]+=entry+(rt=="void"?std::string{}:"auto "+ns+"_value = ")+"([&]() -> "+rt+" {\n"+(suppress?"return;\n":"");
        std::string suffix="\n})();\n";
        if(witness.mode!="ordinary"&&witness.function_index==i) {
            if(witness.mode=="forceComparisonFalse")suffix+=ns+"_value = false;\n";
            else if(witness.mode=="forceComparisonTrue")suffix+=ns+"_value = true;\n";
            else if(witness.mode=="forceCount")suffix+=ns+"_value = "+std::to_string(witness.forced_value)+";\n";
            else if(!suppress)return {};
        }
        if(rt=="void")suffix+="::"+ns+"::leave("+std::to_string(i)+", 0);\nreturn;\n";
        else suffix+="::"+ns+"::leave("+std::to_string(i)+", static_cast<int>("+ns+"_value));\nreturn "+ns+"_value;\n";
        before[m.body_close]+=suffix;
    }
    CppGuardedUsagePlan plan;
    plan.source="#include <cstdio>\n#include <cstdlib>\n#include <utility>\n#include <vector>\nnamespace "+ns+
        " { inline bool accepted=false; inline void start(char event) { ::std::fprintf(stderr,\"\\n"+
        prefix(nonce)+"%c\",event); } inline void end(){::std::fputc('\\n',stderr);::std::fflush(stderr);}"
        "inline void arg(int value){::std::fprintf(stderr,\":%d\",value);}"
        "inline void arg(const ::std::vector<int>& values){arg(static_cast<int>(values.size()));for(int v:values)arg(v);}"
        "template<class... T> inline void enter(unsigned i,const T&... values){start('E');::std::fprintf(stderr,\":%u\",i);"
        "(arg(values),...);end();"
        "if(i==0)accepted=false;else if(!accepted)::std::exit(86);}"
        "inline void leave(unsigned i,int value){start('R');::std::fprintf(stderr,\":%u:%d\",i,value);end();"
        "if(i==0)accepted=(value!=0);}"
        "template<class T> decltype(auto) operand(T&& value,char op){start('O');::std::fprintf(stderr,\":%c\",op);end();"
        "if(!accepted)::std::exit(86);return ::std::forward<T>(value);} }\n";
    for(std::size_t i=0;i<=source.size();++i) {
        if(auto a=after.find(i);a!=after.end())plan.source+=a->second;
        if(auto b=before.find(i);b!=before.end())plan.source+=b->second;
        if(i<source.size())plan.source+=source[i];
    }
    return plan;
}

// Evidence from the compiled private execution. Return a specific failure
// reason, even when the instrumentation stopped a forbidden operation.
inline bool cpp_guarded_has_call(std::string_view source,std::string_view name) {
    const auto tokens=cpp_expression_repair_detail::tokens(source);
    if(!tokens)return true;
    const auto& ts=*tokens;
    using namespace cpp_guarded_usage_detail;
    for(std::size_t j=0;j<ts.size();++j)if(ts[j].value=="id:"+std::string(name)) {
        const auto next=skip_comments(ts,j+1);
        if(next>=ts.size()||ts[next].value!="op:(")continue;
        const auto closing=match(ts,next,"op:(","op:)");
        if(closing>=ts.size())continue;
        const auto after=skip_comments(ts,closing+1);
        if(after<ts.size()&&ts[after].value=="op:{")continue;
        // Prototypes are not calls. Other ambiguous occurrences are treated
        // conservatively as possible calls, never as proof of execution.
        if(j&& (ts[j-1].value=="id:bool"||ts[j-1].value=="id:int"||ts[j-1].value=="id:void"))continue;
        return true;
    }
    return false;
}
inline std::string cpp_guarded_usage_feedback(std::string_view stderr_text,std::string_view nonce,
    const CppReferenceCheck& spec,const CppReferenceCase& witness,
    std::string_view source={},bool visible=false) {
    using namespace cpp_guarded_usage_detail;
    auto input=input_values(witness.standard_input);
    if(!input)return "Revisa los datos de entrada del contrato.";
    const bool composition=spec.kind=="compositionUsage";
    if(composition&&(input->front()<0||static_cast<std::size_t>(input->front())+3!=input->size()))
        return "Revisa el vector y los datos de entrada.";
    const auto pre=prefix(nonce);
    bool accepted=false,gate_called=false;std::size_t calls=0;std::optional<std::size_t> running;
    std::optional<int> total,containers;
    const auto name=[&](std::size_t i)->const std::string& {return spec.signatures.at(i).name;};
    const auto guard_error=[&](std::size_t i) {
        if(!gate_called&&!source.empty()&&!cpp_guarded_has_call(source,name(0)))
            return "Llama a "+name(0)+" para comprobar el dominio; no basta repetir la comprobaci\u00f3n en main.";
        if(gate_called&&!accepted) {
            std::string reason;
            if(visible&&!composition&&input->size()>=2&&name(0)=="repartoValido") {
                const int capacity=(*input)[1];
                if(capacity>12)reason="La capacidad de "+std::to_string(capacity)+" supera el m\u00e1ximo de 12. ";
                else if(capacity<1)reason="La capacidad debe ser al menos 1. ";
                else if((*input)[0]<0||(*input)[0]>120)reason="La cantidad est\u00e1 fuera del dominio de 0 a 120. ";
            }
            return reason+"Si "+name(0)+" devuelve false, omite "+name(i)+"; su llamada debe depender de ese resultado.";
        }
        if(visible&&!composition&&name(0)=="repartoValido"&&input->size()>=2&&(*input)[1]>12)
            return "La capacidad de "+std::to_string((*input)[1])+" supera el m\u00e1ximo de 12. Primero llama a "+name(0)+" y omite "+name(i)+" si rechaza los datos.";
        return "Comprueba el dominio con "+name(0)+" antes de llamar a "+name(i)+".";
    };
    while(!stderr_text.empty()) {
        const auto end=stderr_text.find('\n');auto line=stderr_text.substr(0,end);
        if(!line.empty()&&line.back()=='\r')line.remove_suffix(1);
        if(line.starts_with(pre)) {
            line.remove_prefix(pre.size());
            if(line=="O:/"||line=="O:%") {
                if(!accepted)return "Revisa cu\u00e1ndo usas "+std::string(line.substr(2))+
                    ": primero debes comprobar que la funci\u00f3n "+name(0)+" acepta los datos.";
            } else if(line.starts_with("E:")||line.starts_with("R:")) {
                const bool entry=line.front()=='E';line.remove_prefix(2);
                std::vector<int> values;
                while(!line.empty()) {
                    const auto p=line.find(':');auto field=line.substr(0,p);int value=0;
                    auto parsed=std::from_chars(field.data(),field.data()+field.size(),value);
                    if(parsed.ec!=std::errc{}||parsed.ptr!=field.data()+field.size())return "No se pudo comprobar el procedimiento.";
                    values.push_back(value);if(p==line.npos)break;line.remove_prefix(p+1);
                }
                if(values.empty()||values[0]<0||static_cast<std::size_t>(values[0])>=spec.signatures.size())
                    return "No se pudo comprobar el procedimiento.";
                const auto i=static_cast<std::size_t>(values[0]);
                if(entry) {
                    if(i!=0&&!accepted)return guard_error(i);
                    if(running||calls>=witness.expected_calls.size()||i!=witness.expected_calls[calls]) {
                        if(calls<witness.expected_calls.size())
                            return "Llama a "+name(witness.expected_calls[calls])+" antes de "+name(i)+"; usa su resultado.";
                        return "Revisa la llamada adicional a "+name(i)+".";
                    }
                    std::vector<int> expected;
                    if(composition) {
                        if(i<=1) {
                            expected.assign(input->begin(),input->end()-2);
                            if(i==0)expected.push_back((*input)[input->size()-2]);
                            expected.push_back(input->back());
                        }else if(i==2&&total)expected={*total,(*input)[input->size()-2]};
                        else if(i==3&&total&&containers)expected={*total,*containers};
                        else return "Usa primero el resultado de "+name(i-1)+" antes de llamar a "+name(i)+".";
                    }else {
                        for(const auto j:spec.argument_sources[i]) {
                            if(j>=input->size())return "Comprueba los argumentos de "+name(i)+".";
                            expected.push_back((*input)[j]);
                        }
                    }
                    if(values.size()!=expected.size()+1||!std::equal(expected.begin(),expected.end(),values.begin()+1))
                        return composition&&i>=2?"Pasa los resultados de las funciones anteriores a "+name(i)+".":"Pasa los valores de entrada originales a "+name(i)+".";
                    running=i;++calls;if(i==0){accepted=false;gate_called=true;}
                } else {
                    if(!running||*running!=i||values.size()!=2)return "No se pudo comprobar lo que devuelve "+name(i)+".";
                    if(i==0)accepted=values[1]!=0;
                    if(composition&&i==1)total=values[1];
                    if(composition&&i==2)containers=values[1];
                    running.reset();
                }
            } else return "No se pudo comprobar el procedimiento.";
        }
        if(end==stderr_text.npos)break;
        stderr_text.remove_prefix(end+1);
    }
    if(calls!=witness.expected_calls.size()||running) {
        const auto i=calls<witness.expected_calls.size()?witness.expected_calls[calls]:running.value_or(0);
        return "Utiliza la llamada a "+name(i)+" y respeta el orden del procedimiento.";
    }
    if(!witness.expected_calls.empty()&&accepted!=(witness.expected_calls.size()>1))
        return "Utiliza el resultado de "+name(0)+" antes de continuar.";
    return {};
}

} // namespace lgaed::curriculum
