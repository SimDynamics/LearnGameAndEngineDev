#pragma once

#include "core/cpp_read_reference_usage_check.hpp"
#include "core/cpp_reference_contract.hpp"
#include "core/cpp_digit_flow.hpp"
#include "core/cpp_level_signature.hpp"
#include "core/cpp_level_isolated.hpp"

namespace lgaed::curriculum {
namespace cpp_flow_signature_detail {
using namespace cpp_function_signature_detail;

inline std::string type_name(std::string_view type) {
    return type=="intVector"?"std::vector<int>":std::string(type);
}

inline bool written_type(Views type,std::string_view expected) {
    if(expected=="intVector"){strip_std(type);return vector_type(type);}
    if(expected=="double")return exact(type,{"id:double"});
    if(expected=="bool")return exact(type,{"id:bool"});
    return expected=="int"&&int_type(type);
}

// Examine the whole declarator. A call in an initializer, a comment, or a
// local declaration in a body cannot provide a global forward declaration.
inline Views return_prefix(const Tokens& tokens,std::size_t start,std::size_t name) {
    while(start<name){
        const auto& value=tokens[start].value;
        if(value=="id:inline"||value=="id:static"||value=="id:constexpr"||value=="id:extern")++start;
        else if(value=="op:[")start=matching(tokens,start,name,"op:[","op:]")+1;
        else break;
    }
    return start<name ? views(tokens,start,name) : Views{};
}

inline std::string parameters_hint(const CppFunctionSignatureRequirement& sig) {
    if(sig.parameters.front()=="intRef")
        return sig.name+" debe recibir primero el entero que modifica por referencia y después el dígito por valor.";
    if(sig.parameters.front()=="intValue")
        return sig.name+" debe recibir dos enteros por valor.";
    return sig.name+" debe recibir el vector de enteros por referencia constante"+
        (sig.parameters.size()==2?" y el límite entero por valor.":".");
}

// The isolated driver calls the student's definitions, including any helpers.
// Check the actual C++ return type before evaluating values. The discarded
// branch also permits a specific runtime diagnosis for a wrong deduced type.
inline constexpr std::string_view scalar_driver=R"cpp(
template<class Expected,class F>
bool pairs(F fn) {
    if constexpr(!std::is_same_v<decltype(fn(0,0)),Expected>)return false;
    else {
        static_assert(std::is_convertible_v<F,Expected(*)(int,int)>);
        std::vector<int> values;
        if(high-low<=64){
            for(int i=low;i<=high;++i)values.push_back(i);
        }else{
            const int mid=low+(high-low)/2;
            for(int i:{low,low+1,mid-1,mid,mid+1,high-1,high,-5,-2,-1,0,1,2,5})
                if(i>=low&&i<=high)values.push_back(i);
        }
        for(int x:values)for(int y:values){
            if constexpr(std::is_same_v<Expected,double>){
                if(fn(x,y)!=(static_cast<double>(x)+y)/2.0)return false;
            }else if(fn(x,y)!=(x>y?x:y))return false;
        }
        return true;
    }
}
)cpp";

inline constexpr std::string_view vector_driver=R"cpp(
using V=std::vector<int>;
template<class Validate,class Filter,class Sum>
const char* selected_values(Validate validate,Filter filter,Sum sum){
    static_assert(std::is_convertible_v<Validate,bool(*)(const V&,int)>);
    static_assert(std::is_convertible_v<Filter,V(*)(const V&,int)>);
    static_assert(std::is_convertible_v<Sum,int(*)(const V&)>);
    const auto check=[&](const V& input,int threshold)->const char*{
        const auto valid=[](int n){return low<=n&&n<=high;};
        bool accepted=input.size()<=count&&valid(threshold);
        for(int value:input)accepted=accepted&&valid(value);
        V data=input;
        if(validate(data,threshold)!=accepted||input!=data)return "VALIDATE";
        if(!accepted)return nullptr;
        V selected;
        int total=0;
        for(int value:input)if(value>threshold){
            selected.push_back(value);
            total+=value;
        }
        V output=filter(data,threshold);
        if(output!=selected||data!=input)return "FILTER";
        if(sum(output)!=total||output!=selected||data!=input)return "SUM";
        return nullptr;
    };
    const int mid=low+(high-low)/2;
    const int sample=high-low>=8?low+8:high;
    for(int threshold:{low-1,low,low+1,mid,high-1,high,high+1}){
        for(const V& data:{V{},V{low},V{high},V{low,sample},V{high,low},
                V{low+1,high,high,mid,low},V{high,low+1,high},V{low-1},V{high+1},
                V{low,high+1},V{high,low-1},V(count,high),V(count+1,low)})
            if(const char* error=check(data,threshold))return error;
    }
    for(unsigned size=0;size<=count;++size){
        V data(size,low);
        for(unsigned i=0;i<size;++i)data[i]=i%2?high:mid;
        if(const char* error=check(data,low))return error;
        for(unsigned i=0;i<size;++i){
            const int saved=data[i];
            for(int bad:{low-1,high+1}){
                data[i]=bad;
                if(const char* error=check(data,mid))return error;
            }
            data[i]=saved;
        }
    }
    if(high-low<=64)for(int i=low;i<=high;++i)for(int j=low;j<=high;++j)
        if(const char* error=check(V{i},j))return error;
    return "OK";
}
template<class Validate,class Filter,class Sum>
const char* vectors(Validate validate,Filter filter,Sum sum){
    if constexpr(!std::is_same_v<std::invoke_result_t<Validate,const V&,int>,bool>)return "VALIDATE";
    else if constexpr(!std::is_same_v<std::invoke_result_t<Filter,const V&,int>,V>)return "FILTER";
    else if constexpr(!std::is_same_v<std::invoke_result_t<Sum,const V&>,int>)return "SUM";
    else return selected_values(validate,filter,sum);
}
)cpp";
} // namespace cpp_flow_signature_detail

inline std::optional<std::vector<CppFunctionSignatureMatch>> cpp_flow_signatures(
        std::string_view source,const CppReferenceCheck& spec,std::string* feedback=nullptr) {
    using namespace cpp_flow_signature_detail;
    const auto fail=[&](std::string reason)->std::optional<std::vector<CppFunctionSignatureMatch>>{
        if(feedback)*feedback=std::move(reason);
        return {};
    };
    if(spec.kind!="functionFlow"||!cpp_reference_check_valid(spec))
        return fail("Falta una comprobación de las funciones de esta práctica.");
    const auto entry=cpp_function_signature_check(source,{"main","int",{}});
    const auto scanned=cpp_expression_repair_detail::tokens(source);
    if(!scanned||!entry)return fail("No se pudo identificar la definición de main.");
    Tokens t;
    for(const auto& token:*scanned)
        if(!token.value.starts_with("comment:")&&!token.value.starts_with("directive:"))t.push_back(token);
    if(cpp_level_flow(spec))return cpp_level_flow_detail::signatures(t,*entry,spec,feedback);
    std::vector<CppFunctionSignatureMatch> matches;
    for(std::size_t k=0;k<spec.signatures.size();++k){
        const auto& req=spec.signatures[k];
        const bool trailing=spec.forms[k]=="trailing";
        const auto name="id:"+req.name;
        bool declared=false;
        std::optional<CppFunctionSignatureMatch> definition;
        std::size_t start=0;
        for(std::size_t i=0;i<t.size();++i){
            if(t[i].value=="op:("||t[i].value=="op:["){
                const auto& open=t[i].value;
                i=matching(t,i,t.size(),open,open=="op:("?"op:)":"op:]");
                continue;
            }
            const bool body=t[i].value=="op:{";
            if(!body&&t[i].value!="op:;")continue;
            const auto close=body?matching(t,i,t.size(),"op:{","op:}"):i;
            if(close==t.size())return fail("Revisa las llaves de "+req.name+".");
            const auto begin=start;
            const auto end=i;
            start=close+1;i=close;
            auto pos=begin;
            for(;pos<end;++pos){
                if(t[pos].value=="op:[")pos=matching(t,pos,end,"op:[","op:]");
                else if(t[pos].value=="op:("||t[pos].value=="op:=")break;
            }
            if(pos>=end||pos==begin||t[pos].value!="op:("||t[pos-1].value!=name)continue;
            const auto last=matching(t,pos,end,"op:(","op:)");
            if(last==end)return fail(parameters_hint(req));
            auto suffix=last+1;
            if(suffix<end&&t[suffix].value=="id:noexcept"){
                ++suffix;
                if(suffix<end&&t[suffix].value=="op:(")suffix=matching(t,suffix,end,"op:(","op:)")+1;
            }
            const bool arrow=suffix<end&&t[suffix].value=="op:->";
            const auto prefix=return_prefix(t,begin,pos-1);
            const bool automatic=exact(prefix,{"id:auto"});
            if(spec.forms[k]=="explicit"){
                if(!(automatic&&arrow&&written_type(views(t,suffix+1,end),req.return_type))&&
                   !(written_type(prefix,req.return_type)&&suffix==end))
                    return fail("Declara el retorno de "+req.name+" como "+type_name(req.return_type)+".");
            }else if(!automatic||(trailing?
                !arrow||!written_type(views(t,suffix+1,end),req.return_type):suffix!=end)){
                return fail(req.name+(trailing?" debe declarar su tipo de retorno con auto y -> "+
                    type_name(req.return_type)+".":" debe deducir el tipo "+type_name(req.return_type)+
                    " con auto, sin flecha."));
            }
            const auto params=parameters(t,pos+1,last);
            if(!params||params->size()!=req.parameters.size())return fail(parameters_hint(req));
            CppFunctionSignatureMatch match{req.name,{},t[end].begin,t[close].begin,t[pos].begin,t[last].begin};
            for(std::size_t p=0;p<params->size();++p){
                if(params->at(p).type!=req.parameters[p])return fail(parameters_hint(req));
                match.parameter_names.push_back(params->at(p).name);
            }
            if(!body){if(t[end].begin<entry->body_open)declared=true;continue;}
            if(definition)return fail("Se esperaba una sola definición de "+req.name+".");
            definition=std::move(match);
        }
        if(!definition)return fail("Falta la definición de "+req.name+".");
        if(spec.placement=="beforeMain"&&definition->body_close>=entry->body_open)
            return fail("Define "+req.name+" antes de main.");
        if(spec.placement=="prototypeBeforeMain"&&(!declared||definition->body_open<=entry->body_close))
            return fail("Declara "+req.name+" antes de main y coloca su definición después de main.");
        matches.push_back(std::move(*definition));
    }
    if(cpp_digit_flow(spec)&&!cpp_digit_flow_detail::declarations(t,*entry,spec,feedback))return {};
    if(feedback)feedback->clear();
    return matches;
}

inline std::optional<std::string> make_cpp_flow_independent_probe(
        std::string_view source,const CppReferenceCheck& spec,
        const std::vector<CppFunctionSignatureMatch>& matches,std::string_view nonce) {
    if(!cpp_read_reference_usage_detail::valid_nonce(nonce)||source.find(nonce)!=source.npos||
       matches.empty()||cpp_flow_signatures(source,spec)!=matches)return {};
    const auto entry=cpp_function_signature_check(source,{"main","int",{}});
    if(!entry)return {};
    const auto ns="lgaed_flow_"+std::string(nonce);
    std::string driver="namespace "+ns+" { int run(); }\n";
    driver.append(source.substr(0,entry->body_open));
    driver+="{ return ::"+ns+"::run(); }";
    driver.append(source.substr(entry->body_close+1));
    driver+="\n#include <cstdio>\n#include <type_traits>\n#include <vector>\nnamespace "+ns+" {\n"
        "constexpr int low="+std::to_string(spec.minimum)+", high="+std::to_string(spec.maximum)+";\n";
    if(cpp_level_flow(spec)){
        driver+=cpp_level_flow_detail::isolated(spec,matches);
    }else if(cpp_digit_flow(spec)){
        driver+=cpp_digit_flow_detail::isolated;
        driver+="const char* test(){return digits(::"+matches[0].name+",::"+matches[1].name+","+
            (spec.operations[1]=="add"?"true":"false")+");}\n";
    }else if(spec.operations.front()=="validateRange"){
        driver+="constexpr unsigned count="+std::to_string(spec.max_count)+";\n";
        driver+=cpp_flow_signature_detail::vector_driver;
        driver+="const char* test(){return vectors(::"+matches[0].name+",::"+matches[1].name+",::"+matches[2].name+");}\n";
    }else{
        driver+=cpp_flow_signature_detail::scalar_driver;
        driver+="const char* test(){\n";
        for(std::size_t i=0;i<matches.size();++i){
            const bool mean=spec.operations[i]=="mean";
            const auto index=(i==(mean?0u:1u))?std::string{}:":"+std::to_string(i);
            driver+="if(!pairs<"+std::string(mean?"double":"int")+">(::"+matches[i].name+
                "))return \""+(mean?"MEAN":"MAXIMUM")+index+"\";\n";
        }
        driver+="return \"OK\";}\n";
    }
    driver+="int run(){std::fprintf(stderr,\"\\nLGAED_FLOW_"+std::string(nonce)+":%s\\n\",test());return 0;}\n}\n";
    return driver;
}
} // namespace lgaed::curriculum
