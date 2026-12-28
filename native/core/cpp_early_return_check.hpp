#pragma once
#include "code_format_compat.hpp"

namespace lgaed::curriculum {
namespace cpp_early_return_detail {
using Tokens=std::vector<std::string_view>;
inline std::size_t closing(const Tokens& t,std::size_t i,std::size_t end,
                           std::string_view open,std::string_view close) {
    std::size_t depth=0;
    for(;i<end;++i) {
        if(t[i]==open)++depth;
        else if(t[i]==close&&--depth==0)return i;
    }
    return end;
}

// Obvious constant guards; executable probes check condition semantics.
inline bool literal_condition(const Tokens& t,std::size_t a,std::size_t b) {
    while(a<b) {
        if(t[a]=="op:!") {++a;continue;}
        if(t[a]=="op:("&&closing(t,a,b,"op:(","op:)")==b-1){++a;--b;continue;}
        break;
    }
    if(b==a+1)return t[a]=="id:true"||t[a]=="id:false"||t[a].starts_with("number:");
    if(b==a+3&&(t[a+1]=="op:=="||t[a+1]=="op:!="||t[a+1]=="op:<"||
                t[a+1]=="op:>"||t[a+1]=="op:<="||t[a+1]=="op:>="))
        return literal_condition(t,a,a+1)&&literal_condition(t,a+2,b);
    return a==b;
}
inline bool direct_return(const Tokens& t,std::size_t a,std::size_t b) {
    while(a<b&&t[a]=="op:{"&&t[b-1]=="op:}"&&
          closing(t,a,b,"op:{","op:}")==b-1) {++a;--b;}
    while(a<b&&t[a]=="op:;")++a;
    while(a<b&&t[b-1]=="op:;"&&b-a>2)--b;
    return b==a+2&&t[a]=="id:return"&&t[a+1]=="op:;";
}

// Skip one statement including attached else. Nested guards and lambdas
// cannot qualify as direct returns of the named function.
inline std::size_t statement_end(const Tokens& t,std::size_t a,std::size_t b,
                                 unsigned recursion=0) {
    if(a>=b||recursion>128)return b;
    if(t[a]=="op:{") {
        const auto c=closing(t,a,b,"op:{","op:}");
        return c==b?b:c+1;
    }
    if((t[a]=="id:if"||t[a]=="id:while"||t[a]=="id:for"||
        t[a]=="id:switch")&&a+1<b&&t[a+1]=="op:(") {
        const auto c=closing(t,a+1,b,"op:(","op:)");
        if(c==b)return b;
        auto e=statement_end(t,c+1,b,recursion+1);
        if(t[a]=="id:if"&&e<b&&t[e]=="id:else")
            e=statement_end(t,e+1,b,recursion+1);
        return e;
    }
    for(auto i=a;i<b;++i) {
        if(t[i]=="op:("||t[i]=="op:["||t[i]=="op:{") {
            const auto open=t[i];
            i=closing(t,i,b,open,open=="op:("?"op:)":open=="op:["?"op:]":"op:}");
            if(i==b)return b;
        } else if(t[i]=="op:;")return i+1;
    }
    return b;
}
inline bool output_statement(const Tokens& t,std::size_t a,std::size_t b) {
    if(a>=b)return false;
    if(t[a]=="id:std"&&a+2<b&&t[a+1]=="op:::")a+=2;
    if(a+1>=b)return false;
    return (t[a]=="id:cout"&&t[a+1]=="op:<<")||
        ((t[a]=="id:printf"||t[a]=="id:puts"||t[a]=="id:print"||
          t[a]=="id:println")&&t[a+1]=="op:(");
}
inline bool body_matches(const Tokens& t,std::size_t a,std::size_t b) {
    bool guard=false;
    for(auto i=a;i<b;) {
        const auto e=statement_end(t,i,b);
        if(e<=i)return false;
        if(t[i]=="id:return"||t[i]=="id:throw"||t[i]=="id:goto")return false;
        if(output_statement(t,i,e))return guard;
        if(t[i]=="id:if"&&i+1<e&&t[i+1]=="op:(") {
            const auto c=closing(t,i+1,e,"op:(","op:)");
            if(c<e&&direct_return(t,c+1,e)&&!literal_condition(t,i+2,c))guard=true;
        }
        i=e;
    }
    return false;
}
} // namespace cpp_early_return_detail

// Structural educational check, not a general C++ control-flow proof.
// Use with compiler validation and independent input probes.
inline bool cpp_early_return_check(std::string_view source,std::string_view function) {
    if(function.empty())return false;
    const auto tokens=code_format::cpp_tokens(source);
    if(!tokens)return false;
    cpp_early_return_detail::Tokens t;
    for(const auto& token:*tokens) {
        if(token.starts_with("comment:"))continue;
        if(token.starts_with("directive:")) {
            // Conditional preprocessing can hide the apparent guard.
            if(token.find("include")==std::string::npos)return false;
            continue;
        }
        t.push_back(token);
    }
    const auto name=std::string("id:")+std::string(function);
    const auto n=t.size();
    using namespace cpp_early_return_detail;
    for(std::size_t i=0;i+3<n;++i) {
        if(t[i]!="id:void"||t[i+1]!=name||t[i+2]!="op:(")continue;
        const auto args=closing(t,i+2,n,"op:(","op:)");
        if(args==n)return false;
        auto start=args+1;
        if(start<n&&t[start]=="id:noexcept") {
            ++start;
            if(start<n&&t[start]=="op:(") {
                const auto c=closing(t,start,n,"op:(","op:)");
                if(c==n)return false;
                start=c+1;
            }
        }
        if(start>=n||t[start]!="op:{")continue;
        const auto end=closing(t,start,n,"op:{","op:}");
        if(end==n)return false;
        if(body_matches(t,start+1,end))return true;
        i=end;
    }
    return false;
}
} // namespace lgaed::curriculum
