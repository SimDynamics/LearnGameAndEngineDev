#pragma once

#include "core/cpp_reference_contract.hpp"
#include "core/cpp_vector_origin.hpp"

namespace lgaed::curriculum::cpp_digit_flow_detail {
using namespace cpp_function_signature_detail;

struct Declaration {
    std::size_t end{};
    std::string variable;
};

// One initializer per full statement. Check the stored object dynamically,
// so e.g. a comma expression discarding the return cannot satisfy this test.
inline std::optional<std::vector<Declaration>> declarations(const Tokens& t,
        const CppFunctionSignatureMatch& entry,const CppReferenceCheck& spec,std::string* feedback=nullptr) {
    const auto& recorder=spec.signatures.front().name;
    const auto fail=[&](const std::string& hint)->std::optional<std::vector<Declaration>>{
        if(feedback)*feedback=hint;
        return {};
    };
    const auto hint="Guarda los dos retornos de "+recorder+" en declaraciones separadas, en el orden pedido.";
    std::vector<Declaration> result;
    const auto target="id:"+recorder;
    auto start=std::size_t{};
    for(std::size_t i=0;i<t.size()&&t[i].begin<entry.body_close;++i){
        if(t[i].begin<=entry.body_open||t[i].value=="op:;"){start=i+1;continue;}
        if(t[i].value!=target||i+1>=t.size()||t[i+1].value!="op:(")continue;
        if(result.size()>=2||(!result.empty()&&result.back().end>t[i].begin))return fail(hint);
        while(start<i&&t[start].value=="op:{")++start;
        while(start<i&&t[start].value=="op:[")start=matching(t,start,i,"op:[","op:]")+1;
        auto init=start;
        while(init<i&&t[init].value!="op:="&&t[init].value!="op:("&&t[init].value!="op:{")++init;
        if(init<start+2||init==i||!identifier(t[init-1].value))return fail(hint);
        auto type=views(t,start,init-1);
        if(!type.empty()&&(type.back()=="op:&"||type.back()=="op:&&"))type.pop_back();
        const_end(type);
        // An alias to int is just as suitable as an explicit type or auto.
        // The original compiler and saved() check the resulting object.
        if(!int_type(type)&&!(type.size()==1&&identifier(type.front())&&type.front()!="id:return"))return fail(hint);
        auto end=init;
        for(;end<t.size()&&t[end].begin<entry.body_close;++end){
            const auto& op=t[end].value;
            if(op=="op:;")break;
            if(op=="op:,")return fail(hint);
            if(op=="op:("||op=="op:{"||op=="op:["){
                end=matching(t,end,t.size(),op,op=="op:("?"op:)":op=="op:{"?"op:}":"op:]");
                if(end==t.size())return fail(hint);
            }
        }
        if(end==t.size()||t[end].begin>=entry.body_close)return fail(hint);
        if(spec.cases.front().standard_input.empty()){
            const auto close=matching(t,i+1,end,"op:(","op:)");
            auto first=i+2;
            while(first<close&&t[first].value!="op:,")++first;
            ++first;
            auto last=close;
            while(first<last&&t[first].value=="op:("&&matching(t,first,last,"op:(","op:)")==last-1){
                ++first;--last;
            }
            if(first+1!=last||!t[first].value.starts_with("number:"))
                return fail("Escribe cada dígito directamente en la llamada correspondiente a "+recorder+".");
        }
        result.push_back({t[end].end,t[init-1].value.substr(3)});
    }
    if(result.size()!=2)return fail(hint);
    return result;
}

// The real definitions are also tested without the client's main, proxies
// or substituted results. Include unrelated nonzero initial destinations.
inline constexpr std::string_view isolated=R"CPP(
const char* digits(int (*record)(int&,int),int (*combine)(int,int),bool add){
    for(int x=low;x<=high;++x){
        for(int previous:{0,3,42}){
            int mark=previous;
            const int value=record(mark,x);
            if(mark!=previous*10+x)return "DIGIT_WRITE";
            if(value!=x)return "DIGIT_RETURN";
        }
        for(int y=low;y<=high;++y)
            if(combine(x,y)!=(add?x+y:x-y))return "DIGIT_VALUE";
    }
    return "OK";
}
)CPP";

// Inputs and returned integers occupy separate identity ranges. An input
// numerically equal to a return must never stand in for the stored return.
inline constexpr std::string_view observer=R"CPP(
inline unsigned reads{}, calls{}, saved_count{};
inline int* destination{};
inline int previous{}, returned[2]{};
inline bool combined{}, evaluating{};
inline void event(const char* code){
    ::std::fprintf(stderr,"\n%s%s\n",prefix,code);
    ::std::fflush(stderr);
}
[[noreturn]] inline void fail(const char* code){
    event(code);
    ::std::_Exit(86);
}
inline Element stamp(int value,Id origin){
    Element e(value);
    e.origin=origin;
    e.alternate=value+1;
    return e;
}
inline bool is(Element e,int value,Id origin){
    return e.value==value && e.origin==origin && e.alternate==value+1;
}
inline const Element* bound[2]{};
template<class T> constexpr auto initial(T value){
    if constexpr(::std::is_same_v<T,int>)return Element(value);
    else return value;
}
inline Element& input_slot(Element& variable,unsigned slot){
    bound[slot]=&variable;
    return variable;
}
inline void read(::std::istream& in,Element& digit){
    if(&in!=&::std::cin||reads>=2)return;
    if(bound[1-reads]==&digit)fail("DIGIT_INPUT");
    digit=stamp(digit.value,++reads);
}
inline int& storage(Element& m){return m.value;}
inline int& storage(int& m){return m;}
template<class M>
Element record(int (*fn)(int&,int),M& mark,Element digit){
    if(evaluating||calls>=2||calls!=saved_count)fail("DIGIT_SAVED");
    const auto slot=right_first ? 1-calls : calls;
    if(digit.value!=expected[slot] || (from_input && !is(digit,expected[slot],slot+1)))
        fail("DIGIT_ORDER");
    int& dest=storage(mark);
    if(!calls)destination=&dest;
    if(destination!=&dest||dest!=previous)fail("DIGIT_REFERENCE");
    evaluating=true;
    int result=fn(dest,digit.value);
    evaluating=false;
    previous=previous*10+digit.value;
    if(dest!=previous)fail("DIGIT_WRITE");
    if(result!=digit.value)fail("DIGIT_RETURN");
    if((mode==forceFirst&&!calls)||(mode==forceSecond&&calls))result=replacement;
    if(mode==forceMark&&calls)dest=replacement;
    returned[calls]=result;
    ++calls;
    return stamp(result,2+calls);
}
inline void saved(unsigned i,Element value){
    if(saved_count!=i||calls!=i+1||!is(value,returned[i],3+i))fail("DIGIT_SAVED");
    ++saved_count;
}
inline int combine(int (*fn)(int,int),Element a,Element b){
    if(evaluating||combined||saved_count!=2)fail("DIGIT_OPERATION");
    const unsigned left=right_first?1:0, right=1-left;
    if(!is(a,returned[left],3+left)||!is(b,returned[right],3+right)){
        if(!is(b,returned[left],3+left)||!is(a,returned[right],3+right))fail("DIGIT_OPERANDS");
        if(!add)fail("DIGIT_POSITION");
    }
    evaluating=combined=true;
    const auto value=fn(a.value,b.value);
    evaluating=false;
    if(value!=(add?a.value+b.value:a.value-b.value))fail("DIGIT_VALUE");
    return mode==forceResult?replacement:value;
}
struct Completion {
    Completion(){Element::on_read=read;}
    ~Completion(){
        Element::on_read=nullptr;
        if(saved_count!=2)fail("DIGIT_SAVED");
        if(!combined||evaluating)fail("DIGIT_OPERATION");
        event("OK");
    }
};
)CPP";

inline std::optional<std::string> probe(std::string_view source,const CppReferenceCheck& spec,
        const CppReferenceCase& witness,const std::vector<CppFunctionSignatureMatch>& functions,
        const std::string& ns,const std::string& prefix){
    const auto main=cpp_function_signature_check(source,{"main","int",{}});
    auto scanned=cpp_expression_repair_detail::tokens(source);
    if(!main||!scanned)return {};
    std::erase_if(*scanned,[](const auto& t){
        return t.value.starts_with("comment:")||t.value.starts_with("directive:");
    });
    const auto& t=*scanned;
    const auto stored=declarations(t,*main,spec);
    if(!stored)return {};
    const auto scope="::"+ns+"::";
    std::string client;
    std::size_t pos=0;
    const auto edit=[&](std::size_t start,std::size_t end,const std::string& replacement){
        client+=source.substr(pos,start-pos);
        client+=replacement;
        pos=end;
    };
    std::size_t depth=0;
    for(std::size_t i=0;i<t.size();++i){
        const auto& tok=t[i];
        if(tok.value=="op:{")++depth;
        if(tok.value=="op:}"&&depth)--depth;
        if(tok.begin==main->body_open)edit(tok.end,tok.end,"\n"+scope+"Completion "+ns+"_completion;\n");
        // Bind only destinations retained from a repair. The input stream
        // counts successful reads, not shift operators or manipulators.
        if(depth&&tok.value=="op:>>"&&!spec.input_names.empty()){
            auto operand=i+1;
            while(operand<t.size()&&t[operand].value=="op:(")++operand;
            for(std::size_t n=0;n<spec.input_names.size();++n){
                const auto& name=spec.input_names[n];
                if(operand<t.size()&&t[operand].value=="id:"+name)
                    edit(t[operand].begin,t[operand].end,scope+"input_slot("+name+","+std::to_string(n)+")");
            }
        }
        // auto x = 0 and auto x{0} otherwise infer a native int, losing
        // input identity before the first read. Keep other widths intact.
        if(tok.begin>main->body_open&&tok.begin<main->body_close&&
           tok.value=="id:auto"&&i+4<t.size()&&identifier(t[i+1].value)&&
           (t[i+2].value=="op:="||t[i+2].value=="op:{")&&t[i+3].value.starts_with("number:")&&
           (t[i+4].value=="op:;"||t[i+4].value=="op:}"))
            edit(t[i+3].begin,t[i+3].end,scope+"initial("+t[i+3].value.substr(7)+")");
        for(std::size_t k=0;k<functions.size();++k){
            const auto& fn=functions[k];
            if(tok.begin==fn.body_open)
                edit(tok.end,tok.end,"\nif(!"+scope+"evaluating)"+scope+"fail(\"DIGIT_OPERATION\");\n");
            if(!depth||tok.value!="id:"+fn.name||i+1>=t.size()||t[i+1].value!="op:(")continue;
            const auto begin=i&&t[i-1].value=="op:::"?t[i-1].begin:tok.begin;
            edit(begin,t[i+1].end,scope+(k?"combine":"record")+"(::"+fn.name+",");
        }
        for(std::size_t j=0;j<stored->size();++j){
            const auto& decl=stored->at(j);
            if(tok.end==decl.end)
                edit(tok.end,tok.end,"\n"+scope+"saved("+std::to_string(j)+","+decl.variable+");\n");
        }
    }
    client+=source.substr(pos);
    const auto observed=cpp_vector_origin::instrument(client,scope,functions,true,false);
    if(!observed)return {};
    std::string driver=R"CPP(#include <cstdio>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <type_traits>
#include <utility>
namespace )CPP"+ns+R"CPP( {
enum Mode { ordinary, forceFirst, forceSecond, forceMark, forceResult };
)CPP";
    driver+=cpp_vector_origin::integer_observer;
    driver+="inline constexpr auto prefix=\""+prefix+"\";\n"
        "inline constexpr Mode mode="+witness.mode+";\n"
        "inline constexpr int replacement="+std::to_string(witness.forced_value)+";\n"
        "inline constexpr int expected[]={"+std::to_string(std::stoi(witness.expected_areas[0]))+","+
        std::to_string(std::stoi(witness.expected_areas[1]))+"};\n"
        "inline constexpr bool from_input="+(witness.standard_input.empty()?"false":"true")+
        ", right_first="+(spec.digit_order=="rightFirst"?"true":"false")+
        ", add="+(spec.operations[1]=="add"?"true":"false")+";\n";
    driver+=observer;
    driver+="}\n"+*observed;
    return driver;
}
} // namespace lgaed::curriculum::cpp_digit_flow_detail
