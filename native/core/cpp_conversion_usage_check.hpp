#pragma once
#include "core/cpp_sqrt_usage_check.hpp"

namespace lgaed::curriculum {
namespace cpp_conversion_usage_detail {
inline std::string marker(std::string_view nonce){return "LGAED_CONVERT_"+std::string(nonce)+":";}
}
inline std::optional<std::string> make_cpp_conversion_usage_probe(std::string_view source,const CppReferenceCheck& spec,
    const CppReferenceCase& witness,const CppFunctionSignatureMatch& match,std::string_view nonce,bool independent) {
    using namespace cpp_sqrt_usage_detail;
    if(!cpp_conversion_kind(spec.kind)||!cpp_numeric_contract_valid(spec)||match.parameter_names.size()!=2||
       std::ranges::any_of(match.parameter_names,[](const auto& s){return s.empty();})||
       !cpp_read_reference_usage_detail::valid_nonce(nonce)||source.find(nonce)!=source.npos)return {};
    const auto tokens=cpp_expression_repair_detail::tokens(source);
    if(!tokens||!cpp_expression_repair_detail::source_tokens_valid(*tokens))return {};
    const auto& ts=*tokens;const std::string ns="lgaed_convert_"+std::string(nonce);
    std::map<std::size_t,std::pair<std::size_t,std::string>> edits;
    std::map<std::size_t,std::string> inserts;
    auto next=[&](std::size_t i){return cpp_guarded_usage_detail::skip_comments(ts,i);};
    auto start_of=[&](std::size_t i){
        if(i>=2&&ts[i-1].value=="op:::"&&ts[i-2].value=="id:std"){
            i-=2;if(i&&ts[i-1].value=="op:::")--i;
        }else if(i&&ts[i-1].value=="op:::")--i;
        return i;
    };
    const bool report=spec.kind=="conversionReport"&&!independent;
    const auto& a=match.parameter_names[0];const auto& d=match.parameter_names[1];
    for(std::size_t i=0;i<ts.size();++i){
        const auto& t=ts[i];
        if(t.value=="id:isfinite"&&next(i+1)<ts.size()&&ts[next(i+1)].value=="op:("){
            edits.emplace(ts[start_of(i)].begin,std::pair{t.end,"::"+ns+"::finite"});
        }else if(t.value=="id:static_cast"){
            auto p=next(i+1),q=next(p+1),r=next(q+1),s=next(r+1);
            if(s<ts.size()&&ts[p].value=="op:<"&&ts[q].value=="id:int"&&ts[r].value=="op:>"&&ts[s].value=="op:(")
                edits.emplace(t.begin,std::pair{ts[r].end,"::"+ns+"::convert"});
        }else if(report&&t.value=="id:vector"){
            auto p=next(i+1),q=next(p+1),r=next(q+1);
            if(r<ts.size()&&ts[p].value=="op:<"&&ts[r].value=="op:>"&&(ts[q].value=="id:double"||ts[q].value=="id:int"))
                edits.emplace(ts[start_of(i)].begin,std::pair{ts[r].end,"::"+ns+"::"+(ts[q].value=="id:double"?"Vector":"IntVector")});
        }else if(independent&&t.value=="id:main"){
            edits.emplace(t.begin,std::pair{t.end,ns+"_student_main"});
        }else if(t.value=="id:"+d&&t.begin>match.body_open&&t.end<match.body_close){
            const auto p=next(i+1);
            if(p<ts.size()&&ts[p].value=="op:="){
                const auto begin=next(p+1);
                const auto end=cpp_guarded_usage_detail::assignment_end(ts,begin);
                if(begin>=ts.size()||end<=begin||end>ts.size())return {};
                inserts[ts[begin].begin]+="::"+ns+"::write((";
                inserts[ts[end-1].end]+="))";
            }
        }
    }
    const auto main=cpp_function_signature_check(source,{"main","int",{}});
    if(!main)return {};
    if(independent)edits.emplace(main->body_open+1,std::pair{main->body_close,"\nreturn 0;\n"});
    else inserts[main->body_open+1]="\n::"+ns+"::Completion "+ns+"_completion;\n";
    inserts[match.body_open+1]="\n::"+ns+"::begin("+a+", "+d+");\nconst bool "+ns+"_answer=([&]()->bool{\n";
    inserts[match.body_close]="\n})();\nreturn ::"+ns+"::finish("+ns+"_answer, "+d+");\n";
    std::string areas;
    if(independent)areas="6.5, -6.5, -100.0, 100.0, -100.5, 100.5, 0.0, -0.0, 17.0, "
        "3.0000000000000004, -3.0000000000000004, 99.99999999999999, -99.99999999999999, 100.00000000000001, "
        "::std::numeric_limits<double>::quiet_NaN(), ::std::numeric_limits<double>::infinity(), -::std::numeric_limits<double>::infinity()";
    else for(const auto& s:witness.expected_areas){const auto x=cpp_sqrt_area(s);if(!x)return {};if(!areas.empty())areas+=", ";areas+=number(*x);}
    std::string pre=R"CPP(#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <limits>
#include <utility>
namespace @N@ {
using Base=::std::vector<double>;
using IntBase=::std::vector<int>;
inline const Base expected={@AREAS@};
inline constexpr bool report=@REPORT@, sequence=@SEQUENCE@, independent=@INDEPENDENT@;
inline constexpr int mode=@MODE@, forced=@FORCED@, seed=@SEED@;
inline unsigned calls=0,next_id=0;
inline bool running=false,finite_seen=false,cast_seen=false,changed=false,compared=false,integer_vector_ok=false;
inline double current=0;
inline int old=0;
inline const int* first_destination=nullptr;
inline IntBase accepted_values;
inline bool equal(double a,double b){return a==b||(::std::isnan(a)&&::std::isnan(b));}
inline void event(const char* name){::std::fprintf(stderr,"\n@MARK@%s\n",name);::std::fflush(stderr);}
[[noreturn]] inline void fail(const char* name){event(name);::std::_Exit(86);}
inline bool domain(double x){return ::std::isfinite(x)&&x>=-100.0&&x<=100.0;}
inline bool valid(double x){return domain(x)&&::std::trunc(x)==x;}
inline void begin(double area,int& dest){
    if(running||calls>=expected.size()||!equal(area,expected[calls]))fail("CALL");
    if(!independent&&(!sequence||calls==0)&&dest!=seed)fail("SEED");
    if(sequence){if(calls==0)first_destination=&dest;else if(first_destination!=&dest)fail("SEED");}
    current=area;old=dest;finite_seen=false;cast_seen=false;running=true;
}
inline bool finite(double x){
    if(running&&equal(x,current))finite_seen=true;
    return ::std::isfinite(x);
}
inline int convert(double x){
    if(running){if(!domain(current)||!finite_seen||!equal(x,current))fail("EARLY_CAST");cast_seen=true;}
    // Only call the requested conversion after its educational range has been established.
    return static_cast<int>(x);
}
inline int write(int x){
    if(running&&!valid(current))fail("EARLY_WRITE");
    return x;
}
inline bool finish(bool accepted,int& dest){
    if(!running)fail("CALL");
    if(!accepted&&dest!=old)fail("EARLY_WRITE");
    if(accepted!=valid(current))fail("ROUNDTRIP");
    if(accepted&&(!finite_seen||!cast_seen||dest!=static_cast<int>(current)))fail("RESULT");
    running=false;++calls;
    if(accepted&&!changed&&(mode==1||mode==2)){
        changed=true;
        if(mode==1){dest=old;return false;}
        dest=forced;
    }
    if(accepted)accepted_values.push_back(dest);
    return accepted;
}
@VECTOR_OBSERVATION@
// The report must contain an actual vector<int> with the accepted destinations,
// in original order (including repeats). Observe its use on the original
// program path, and compare its contents after all calls, including empty input.
struct IntVector:IntBase {
    using IntBase::IntBase;
    using IntBase::operator=;
    mutable bool read=false;
    void observe() const {
        if(!running&&calls==expected.size()&&static_cast<const IntBase&>(*this)==accepted_values)read=true;
    }
    auto begin() noexcept {observe();return IntBase::begin();}
    auto end() noexcept {observe();return IntBase::end();}
    auto begin() const noexcept {observe();return IntBase::begin();}
    auto end() const noexcept {observe();return IntBase::end();}
    auto cbegin() const noexcept {observe();return IntBase::cbegin();}
    auto cend() const noexcept {observe();return IntBase::cend();}
    int& operator[](std::size_t i){observe();return IntBase::operator[](i);}
    const int& operator[](std::size_t i)const{observe();return IntBase::operator[](i);}
    int& at(std::size_t i){observe();return IntBase::at(i);}
    const int& at(std::size_t i)const{observe();return IntBase::at(i);}
    ~IntVector(){
        if(!running&&calls==expected.size()&&(read||accepted_values.empty())&&
            static_cast<const IntBase&>(*this)==accepted_values)integer_vector_ok=true;
    }
};
struct Completion {
    ~Completion(){
        if(running||calls!=expected.size()){event("CALL");return;}
        if(report&&!compared){event(copies.empty()?"COPY":"COMPARE");return;}
        if(report&&!integer_vector_ok){event("INT_VECTOR");return;}
        if((mode==1||mode==2)&&!changed){event("CALL");return;}
        event("OK");
    }
};
}
)CPP";
    replace_all(pre,"@VECTOR_OBSERVATION@",vector_observation());
    replace_all(pre,"@N@",ns);replace_all(pre,"@MARK@",cpp_conversion_usage_detail::marker(nonce));
    replace_all(pre,"@AREAS@",areas);replace_all(pre,"@REPORT@",report?"true":"false");
    replace_all(pre,"@SEQUENCE@",!independent&&spec.kind=="conversionSequence"?"true":"false");
    replace_all(pre,"@INDEPENDENT@",independent?"true":"false");
    const int mode=independent?0:witness.mode=="forceRejected"?1:witness.mode=="forceInteger"?2:witness.mode=="forceComparisonFalse"?3:0;
    replace_all(pre,"@MODE@",std::to_string(mode));replace_all(pre,"@FORCED@",std::to_string(witness.forced_value));
    replace_all(pre,"@SEED@",std::to_string(witness.initial_destination.value_or(0)));
    for(std::size_t i=0;i<=source.size();){
        if(auto it=inserts.find(i);it!=inserts.end())pre+=it->second;
        if(i==source.size())break;
        if(auto it=edits.find(i);it!=edits.end()){pre+=it->second.second;i=it->second.first;}else pre+=source[i++];
    }
    if(independent)pre+="\nint main(){::"+ns+"::Completion completed; unsigned i=0; for(double a: ::"+ns+"::expected){"
        "int dest=17+static_cast<int>(i++); const bool ok=::"+match.name+"(a,dest); (void)ok;}return 0;}\n";
    return pre;
}

inline std::string cpp_conversion_usage_event(std::string_view trace,std::string_view nonce) {
    const auto mark=cpp_conversion_usage_detail::marker(nonce);
    std::string event;unsigned count=0;
    while(!trace.empty()){
        const auto pos=trace.find('\n');auto line=trace.substr(0,pos);
        if(!line.empty()&&line.back()=='\r')line.remove_suffix(1);
        if(line.starts_with(mark)){event=std::string(line.substr(mark.size()));++count;}
        if(pos==trace.npos)break;trace.remove_prefix(pos+1);
    }
    return count==1?event:std::string{};
}
inline bool cpp_conversion_usage_verified(std::string_view trace,std::string_view nonce){return cpp_conversion_usage_event(trace,nonce)=="OK";}
inline std::string cpp_conversion_usage_feedback(std::string_view trace,std::string_view nonce) {
    const auto e=cpp_conversion_usage_event(trace,nonce);
    if(e=="CALL")return "Llama a convertirEntero una vez por medida, con los datos solicitados.";
    if(e=="SEED")return "Conserva el destino inicial solicitado y, en la secuencia, reutiliza la misma referencia.";
    if(e=="EARLY_CAST")return "Antes de convertir con static_cast<int>, comprueba que el origen es finito y est\u00e1 entre -100 y 100.";
    if(e=="EARLY_WRITE")return "El rechazo lleg\u00f3 despu\u00e9s de escribir en el destino. Comprueba la igualdad exacta de vuelta antes de modificar la referencia.";
    if(e=="ROUNDTRIP")return "Comprueba la conversi\u00f3n sin p\u00e9rdida: acepta solo una medida finita del dominio cuya vuelta a double sea exactamente igual al origen.";
    if(e=="RESULT")return "Guarda el entero obtenido por la conversi\u00f3n comprobada en la referencia de convertirEntero.";
    if(e=="COPY"||e=="COMPARE")return "Compara realmente el vector de medidas con una copia anterior al recorrido mediante ==.";
    if(e=="INT_VECTOR")return "Guarda los enteros aceptados en un vector<int>, con su orden y repeticiones, y rec\u00f3rrelo para producir el informe.";
    return {};
}
} // namespace lgaed::curriculum
