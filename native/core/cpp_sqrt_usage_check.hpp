#pragma once
#include "core/cpp_reference_contract.hpp"
#include "core/cpp_guarded_usage_check.hpp"
#include <iomanip>

namespace lgaed::curriculum {
namespace cpp_sqrt_usage_detail {
inline std::string number(double v) {
    std::ostringstream s;s<<std::setprecision(17)<<v;
    auto t=s.str();if(t.find_first_of(".eE")==t.npos)t+=".0";return t;
}
inline void replace_all(std::string& s,std::string_view a,std::string_view b) {
    std::size_t p=0;while((p=s.find(a,p))!=s.npos){s.replace(p,a.size(),b);p+=b.size();}
}
inline std::string marker(std::string_view nonce){return "LGAED_SQRT_"+std::string(nonce)+":";}
// Shared observation of a real copy and its later comparison in numeric report probes.
inline std::string vector_observation(std::string_view additional_guard={}) {
    std::string source=R"CPP(struct Copy {unsigned original,copy;};
inline ::std::vector<Copy> copies;
struct Vector:Base {
    using Base::Base;
    unsigned id=++next_id;
    Vector()=default;
    Vector(const Vector& other):Base(other) {record(other);}
    Vector(Vector&& other) noexcept:Base(::std::move(other)){}
    Vector& operator=(const Vector& other){Base::operator=(other);record(other);return *this;}
    Vector& operator=(Vector&& other) noexcept{Base::operator=(::std::move(other));return *this;}
    using Base::operator=;
    void record(const Vector& other){
        if(calls==0&&!running&&id!=other.id&&static_cast<const Base&>(other)==expected)
            copies.push_back({other.id,id});
    }
    friend bool operator==(const Vector& a,const Vector& b){
        const bool actual=static_cast<const Base&>(a)==static_cast<const Base&>(b);
        if(report&&calls==expected.size()&&!running@GUARD@){
            for(const auto& c:copies)if((c.original==a.id&&c.copy==b.id)||(c.original==b.id&&c.copy==a.id)){
                if(!actual||static_cast<const Base&>(a)!=expected)fail("COPY");
                compared=true;return mode==3?false:actual;
            }
        }
        return actual;
    }
};
)CPP";
    replace_all(source,"@GUARD@",additional_guard);
    return source;
}
}
inline std::optional<std::string> make_cpp_sqrt_usage_probe(std::string_view source,const CppReferenceCheck& spec,
    const CppReferenceCase& witness,const CppFunctionSignatureMatch& match,std::string_view nonce,bool independent) {
    using namespace cpp_sqrt_usage_detail;
    if(!cpp_sqrt_kind(spec.kind)||!cpp_sqrt_contract_valid(spec)||match.parameter_names.size()!=2||
       std::ranges::any_of(match.parameter_names,[](const auto& s){return s.empty();})||
       !cpp_read_reference_usage_detail::valid_nonce(nonce)||source.find(nonce)!=source.npos)return {};
    const auto tokens=cpp_expression_repair_detail::tokens(source);
    if(!tokens||!cpp_expression_repair_detail::source_tokens_valid(*tokens))return {};
    const auto& ts=*tokens;const std::string ns="lgaed_sqrt_"+std::string(nonce);
    std::map<std::size_t,std::pair<std::size_t,std::string>> edits;
    std::map<std::size_t,std::string> inserts;
    auto next=[&](std::size_t i){return cpp_guarded_usage_detail::skip_comments(ts,i);};
    auto start_of=[&](std::size_t i){
        if(i>=2&&ts[i-1].value=="op:::"&&ts[i-2].value=="id:std"){
            i-=2;if(i&&ts[i-1].value=="op:::")--i;
        }else if(i&&ts[i-1].value=="op:::")--i;
        return i;
    };
    const bool report=spec.kind=="sqrtReport"&&!independent;
    for(std::size_t i=0;i<ts.size();++i){
        const auto& t=ts[i];
        if((t.value=="id:isfinite"||t.value=="id:sqrt")&&next(i+1)<ts.size()&&ts[next(i+1)].value=="op:("){
            auto a=start_of(i);
            edits.emplace(ts[a].begin,std::pair{t.end,"::"+ns+"::"+(t.value=="id:sqrt"?"root":"finite")});
        }else if(report&&t.value=="id:vector"){
            auto a=next(i+1),b=next(a+1),c=next(b+1);
            if(c<ts.size()&&ts[a].value=="op:<"&&ts[b].value=="id:double"&&ts[c].value=="op:>"){
                auto from=start_of(i);
                edits.emplace(ts[from].begin,std::pair{ts[c].end,"::"+ns+"::Vector"});
            }
        }else if(independent&&t.value=="id:main"){
            edits.emplace(t.begin,std::pair{t.end,ns+"_student_main"});
        }
    }
    const auto main=cpp_function_signature_check(source,{"main","int",{}});
    if(!main)return {};
    if(independent)edits.emplace(main->body_open+1,std::pair{main->body_close,"\nreturn 0;\n"});
    else inserts[main->body_open+1]="\n::"+ns+"::Completion "+ns+"_completion;\n";
    const auto& a=match.parameter_names[0];const auto& d=match.parameter_names[1];
    inserts[match.body_open+1]="\n::"+ns+"::begin("+a+", "+d+");\nconst bool "+ns+"_answer=([&]()->bool{\n";
    inserts[match.body_close]="\n})();\nreturn ::"+ns+"::finish("+ns+"_answer, "+d+");\n";
    std::string areas;
    if(independent)areas="-4.0, 0.0, 100.0, 101.0, 25.0, 2.0, 6.250000000000001, 6.250000000000002, "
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
inline const Base expected={@AREAS@};
inline constexpr bool report=@REPORT@, sequence=@SEQUENCE@, starting=@STARTING@;
inline constexpr int mode=@MODE@, forced=@FORCED@;
inline unsigned calls=0, next_id=0;
inline bool running=false, finite_seen=false, sqrt_seen=false, changed=false, compared=false;
inline double current=0, old=0;
inline const double* first_destination=nullptr;
inline bool equal(double a,double b){return a==b||(::std::isnan(a)&&::std::isnan(b));}
inline void event(const char* name){::std::fprintf(stderr,"\n@MARK@%s\n",name);::std::fflush(stderr);}
[[noreturn]] inline void fail(const char* name){event(name);::std::_Exit(86);}
inline bool valid(double a){return ::std::isfinite(a)&&a>=0.0&&a<=100.0;}
inline void begin(double area,double& dest){
    if(running||calls>=expected.size()||!equal(area,expected[calls]))fail("CALL");
    if(starting&&calls==0&&dest!=-3.0)fail("DESTINATION");
    if(sequence){if(calls==0)first_destination=&dest;else if(first_destination!=&dest)fail("DESTINATION");}
    current=area;old=dest;finite_seen=false;sqrt_seen=false;running=true;
}
inline bool finite(double x){
    if(running&&equal(x,current))finite_seen=true;
    return ::std::isfinite(x);
}
inline double root(double x){
    if(running){if(!valid(current)||!finite_seen||!equal(x,current))fail("EARLY_ROOT");sqrt_seen=true;}
    return ::std::sqrt(x);
}
inline bool finish(bool accepted,double& dest){
    if(!running)fail("CALL");
    if(accepted!=valid(current))fail("DOMAIN");
    if(accepted&&(!finite_seen||!sqrt_seen||!equal(dest,::std::sqrt(current))))fail("RESULT");
    if(!accepted&&(!equal(dest,old)||sqrt_seen))fail("DESTINATION");
    running=false;++calls;
    if(accepted&&!changed&&(mode==1||mode==2)){
        changed=true;
        if(mode==1){dest=old;return false;}
        dest=static_cast<double>(forced);
    }
    return accepted;
}
@VECTOR_OBSERVATION@struct Completion {
    ~Completion(){
        if(running||calls!=expected.size()){event("CALL");return;}
        if(report&&!compared){event(copies.empty()?"COPY":"COMPARE");return;}
        if((mode==1||mode==2)&&!changed){event("CALL");return;}
        event("OK");
    }
};
}
)CPP";
    replace_all(pre,"@VECTOR_OBSERVATION@",vector_observation());
    replace_all(pre,"@N@",ns);
    replace_all(pre,"@MARK@",marker(nonce));
    replace_all(pre,"@AREAS@",areas);
    replace_all(pre,"@REPORT@",report?"true":"false");
    replace_all(pre,"@SEQUENCE@",!independent&&spec.kind=="sqrtSequence"?"true":"false");
    replace_all(pre,"@STARTING@",!independent&&spec.kind!="sqrtReport"?"true":"false");
    const int mode=independent?0:witness.mode=="forceRejected"?1:witness.mode=="forceLength"?2:witness.mode=="forceComparisonFalse"?3:0;
    replace_all(pre,"@MODE@",std::to_string(mode));
    replace_all(pre,"@FORCED@",std::to_string(witness.forced_value));
    for(std::size_t i=0;i<=source.size();){
        if(auto it=inserts.find(i);it!=inserts.end())pre+=it->second;
        if(i==source.size())break;
        if(auto it=edits.find(i);it!=edits.end()){pre+=it->second.second;i=it->second.first;}else pre+=source[i++];
    }
    if(independent)pre+="\nint main(){::"+ns+"::Completion completed; unsigned i=0; for(double a: ::"+ns+"::expected){"
        "double dest=-3.0-static_cast<double>(i++); const bool ok=::"+match.name+"(a,dest); (void)ok;}return 0;}\n";
    return pre;
}

inline std::string cpp_sqrt_usage_event(std::string_view trace,std::string_view nonce) {
    const auto mark=cpp_sqrt_usage_detail::marker(nonce);
    std::string event;unsigned count=0;
    while(!trace.empty()){
        const auto pos=trace.find('\n');auto line=trace.substr(0,pos);
        if(!line.empty()&&line.back()=='\r')line.remove_suffix(1);
        if(line.starts_with(mark)){event=std::string(line.substr(mark.size()));++count;}
        if(pos==trace.npos)break;trace.remove_prefix(pos+1);
    }
    return count==1?event:std::string{};
}
inline bool cpp_sqrt_usage_verified(std::string_view trace,std::string_view nonce){
    return cpp_sqrt_usage_event(trace,nonce)=="OK";
}
inline std::string cpp_sqrt_usage_feedback(std::string_view trace,std::string_view nonce){
    const auto e=cpp_sqrt_usage_event(trace,nonce);
    if(e=="OK")return {};
    if(e=="CALL")return "Llama a la funci\u00f3n calcularLado una vez por \u00e1rea, con los datos solicitados.";
    if(e=="EARLY_ROOT")return "C\u00e1lculo anticipado: valida el \u00e1rea con std::isfinite y el dominio antes de calcular std::sqrt.";
    if(e=="DOMAIN")return "En calcularLado, acepta solo un \u00e1rea finita entre cero y cien.";
    if(e=="DESTINATION")return "Conserva el destino en calcularLado al rechazar y usa la misma referencia en las llamadas sucesivas.";
    if(e=="RESULT")return "Calcula con std::sqrt despu\u00e9s de validar y guarda la longitud en la referencia de calcularLado.";
    if(e=="COPY"||e=="COMPARE")return "Compara el vector de \u00e1reas con una copia tomada antes del recorrido; no escribas el resultado fijo.";
    return {};
}
} // namespace lgaed::curriculum
