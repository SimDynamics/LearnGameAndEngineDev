#pragma once
#include "cpp_expression_repair.hpp"

namespace lgaed::curriculum {

struct CppFunctionSignatureRequirement {
    std::string name,return_type;
    std::vector<std::string> parameters;
    bool operator==(const CppFunctionSignatureRequirement&) const = default;
};
struct CppFunctionSignatureMatch {
    std::string name;
    std::vector<std::string> parameter_names;
    // Exact offsets, in bytes, of both braces and of the parameter parentheses.
    std::size_t body_open=0,body_close=0,parameter_open=0,parameter_close=0;
    bool operator==(const CppFunctionSignatureMatch&) const = default;
};

namespace cpp_function_signature_detail {
using Token=cpp_expression_repair_detail::Token;
using Tokens=std::vector<Token>;
using Views=std::vector<std::string_view>;

inline std::size_t matching(const Tokens& t,std::size_t first,std::size_t end,
    std::string_view open,std::string_view close) {
    std::size_t depth=0;
    for(auto i=first;i<end;++i) {
        if(t[i].value==open)++depth;
        else if(t[i].value==close&&depth&&--depth==0)return i;
    }
    return end;
}
inline bool identifier(std::string_view value) {
    return value.starts_with("id:")&&value.size()>3;
}
inline bool exact(const Views& t,std::initializer_list<std::string_view> v) {
    return t.size()==v.size()&&std::equal(t.begin(),t.end(),v.begin());
}
inline bool int_type(const Views& t) {
    return exact(t,{"id:int"})||exact(t,{"id:signed"})||
        exact(t,{"id:signed","id:int"})||exact(t,{"id:int","id:signed"});
}
inline bool const_end(Views& t) {
    bool constant=false;
    if(!t.empty()&&t.front()=="id:const") {constant=true;t.erase(t.begin());}
    if(!t.empty()&&t.back()=="id:const") {constant=true;t.pop_back();}
    return constant;
}
inline void strip_std(Views& t) {
    if(t.size()>=3&&t[0]=="op:::"&&t[1]=="id:std"&&t[2]=="op:::")
        t.erase(t.begin(),t.begin()+3);
    else if(t.size()>=2&&t[0]=="id:std"&&t[1]=="op:::")
        t.erase(t.begin(),t.begin()+2);
}
inline bool vector_type(Views t) {
    if(t.size()<4||t[0]!="id:vector"||t[1]!="op:<"||t.back()!="op:>")return false;
    return int_type(Views(t.begin()+2,t.end()-1));
}
inline std::string canonical_parameter(Views t) {
    if(t.empty())return {};
    const bool reference=t.back()=="op:&";
    if(reference)t.pop_back();
    const bool constant=const_end(t);
    strip_std(t);
    if(int_type(t)) {
        // A top-level const on an int passed by value does not make it a reference.
        if(!reference)return "intValue";
        return constant?std::string{}:"intRef";
    }
    if(exact(t,{"id:double"}))return reference?(constant?std::string{}:"doubleRef"):"doubleValue";
    if(exact(t,{"id:string"})&&reference&&constant)return "constStringRef";
    if(vector_type(t)&&reference)return constant?"constIntVectorRef":"intVectorRef";
    return {};
}
inline std::string canonical_return(Views t) {
    while(!t.empty()&&(t.front()=="id:inline"||t.front()=="id:static"||
                       t.front()=="id:constexpr"||t.front()=="id:extern"))t.erase(t.begin());
    const_end(t);
    if(int_type(t))return "int";
    if(exact(t,{"id:bool"}))return "bool";
    if(exact(t,{"id:void"}))return "void";
    return {};
}
inline Views views(const Tokens& t,std::size_t a,std::size_t b) {
    Views result;
    for(auto i=a;i<b;++i)result.push_back(t[i].value);
    return result;
}
struct Parameter {std::string type,name;};
inline std::optional<Parameter> parameter(Views t) {
    if(t.empty())return {};
    if(auto kind=canonical_parameter(t);!kind.empty())return Parameter{kind,{}};
    if(!identifier(t.back()))return {};
    const std::string name(t.back().substr(3));t.pop_back();
    if(auto kind=canonical_parameter(t);!kind.empty())return Parameter{kind,name};
    return {};
}
inline std::optional<std::vector<Parameter>> parameters(const Tokens& t,std::size_t a,std::size_t b) {
    if(a==b||(b==a+1&&t[a].value=="id:void"))return std::vector<Parameter>{};
    std::vector<Parameter> result;
    auto start=a;
    for(auto i=a;i<=b;++i) {
        // Required type forms are deliberately bounded: vector<int> has no
        // comma. No arrays, packs, pointers, function types, or default values.
        if(i!=b&&t[i].value!="op:,")continue;
        auto p=parameter(views(t,start,i));
        if(!p)return {};
        result.push_back(std::move(*p));start=i+1;
    }
    return result;
}
struct Definition {
    CppFunctionSignatureMatch match;
    std::string return_type;
    std::vector<std::string> parameters;
};
inline std::optional<Definition> definition(const Tokens& t,std::size_t start,std::size_t brace,
                                            std::size_t close) {
    for(auto op=start+1;op<brace;++op) {
        if(t[op].value!="op:("||!identifier(t[op-1].value))continue;
        const auto end=matching(t,op,brace,"op:(","op:)");
        if(end==brace)continue;
        auto suffix=end+1;
        if(suffix<brace&&t[suffix].value=="id:noexcept") {
            ++suffix;
            if(suffix<brace&&t[suffix].value=="op:(") {
                auto x=matching(t,suffix,brace,"op:(","op:)");
                if(x==brace)continue;
                suffix=x+1;
            }
        }
        auto rt=canonical_return(views(t,start,op-1));
        if(suffix<brace&&t[suffix].value=="op:->") {
            auto prefix=views(t,start,op-1);
            while(!prefix.empty()&&(prefix.front()=="id:inline"||prefix.front()=="id:static"||
                prefix.front()=="id:constexpr"||prefix.front()=="id:extern"))prefix.erase(prefix.begin());
            if(!exact(prefix,{"id:auto"}))continue;
            rt=canonical_return(views(t,suffix+1,brace));suffix=brace;
        }
        if(suffix!=brace||rt.empty())continue;
        const auto pp=parameters(t,op+1,end);
        if(!pp)continue;
        Definition d;
        d.return_type=std::move(rt);
        d.match.name=t[op-1].value.substr(3);
        d.match.body_open=t[brace].begin;d.match.body_close=t[close].begin;
        d.match.parameter_open=t[op].begin;d.match.parameter_close=t[end].begin;
        for(const auto& x:*pp) {
            d.parameters.push_back(x.type);
            d.match.parameter_names.push_back(x.name);
        }
        return d;
    }
    return {};
}
} // namespace cpp_function_signature_detail

// A lexical selection of ordinary global definitions; the compiler and the
// runtime exercise probes still establish C++ validity and use of the function.
// Named and unnamed requirements must have exactly one matching definition.
inline std::optional<CppFunctionSignatureMatch> cpp_function_signature_check(
    std::string_view source,const CppFunctionSignatureRequirement& requirement,
    std::string* diagnostic=nullptr) {
    const auto fail=[&](std::string_view why)->std::optional<CppFunctionSignatureMatch>{
        if(diagnostic)*diagnostic=why;
        return {};
    };
    const auto scanned=cpp_expression_repair_detail::tokens(source);
    if(!scanned)return fail("invalid_source_tokens");
    using namespace cpp_function_signature_detail;
    Tokens t;
    for(const auto& token:*scanned) {
        if(token.value.starts_with("comment:"))continue;
        if(token.value.starts_with("directive:")) {
            if(!cpp_expression_repair_detail::include_directive(token.value))
                return fail("unsupported_preprocessing");
            continue;
        }
        t.push_back(token);
    }
    std::optional<CppFunctionSignatureMatch> result;
    std::size_t start=0;
    for(std::size_t i=0;i<t.size();++i) {
        if(t[i].value=="op:("||t[i].value=="op:[") {
            const auto op=t[i].value;
            i=matching(t,i,t.size(),op,op=="op:("?"op:)":"op:]");
            if(i==t.size())return fail("invalid_source_tokens");
        } else if(t[i].value=="op:;")start=i+1;
        else if(t[i].value=="op:{") {
            const auto close=matching(t,i,t.size(),"op:{","op:}");
            if(close==t.size())return fail("invalid_source_tokens");
            if(const auto d=definition(t,start,i,close)) {
                if((requirement.name.empty()?d->match.name!="main":d->match.name==requirement.name)&&
                    d->return_type==requirement.return_type&&d->parameters==requirement.parameters) {
                    if(result)return fail("ambiguous_function_definition");
                    result=d->match;
                }
            }
            i=close;start=i+1;
        }
    }
    if(!result)return fail("missing_matching_function_definition");
    if(diagnostic)diagnostic->clear();
    return result;
}
} // namespace lgaed::curriculum
