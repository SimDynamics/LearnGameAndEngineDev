#pragma once
#include "cpp_function_signature_check.hpp"
#include "cpp_expression_repair.hpp"
#include "cpp_early_return_check.hpp"

#include <algorithm>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace lgaed::curriculum {
struct CppReferenceSequenceCheck {
    std::string kind;
    std::string function;
    bool operator==(const CppReferenceSequenceCheck&) const = default;
};
inline bool cpp_reference_sequence_check_valid(const CppReferenceSequenceCheck& check) {
    const auto identifier=[](std::string_view name) {
        const auto alpha=[](char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||c=='_';};
        return !name.empty()&&name.size()<=64&&alpha(name.front())&&name!="main"&&!name.starts_with("__")&&
            std::ranges::all_of(name,[&](char c){return alpha(c)||(c>='0'&&c<='9');});
    };
    return identifier(check.function)&&(check.kind=="vectorOriginal"||check.kind=="swapOnce"||
        check.kind=="swapAliases"||check.kind=="swapTwice");
}
namespace cpp_reference_sequence_detail {
using namespace cpp_early_return_detail;
constexpr std::string_view trace_prefix="LGAED reference ";
constexpr std::string_view private_namespace="lgaed_reference_qa_detail";
struct Source {
    std::vector<cpp_expression_repair_detail::Token> storage;
    Tokens t;
    std::vector<std::size_t> begins, ends;
};
inline std::optional<Source> scan(std::string_view source) {
    if(source.find(trace_prefix)!=source.npos||source.find(private_namespace)!=source.npos)return {};
    const auto scanned=cpp_expression_repair_detail::tokens(source);
    if(!scanned)return {};
    Source result;result.storage=std::move(*scanned);
    for(const auto& item:result.storage) {
        if(item.value.starts_with("comment:"))continue;
        if(item.value.starts_with("directive:")) {
            if(!cpp_expression_repair_detail::include_directive(item.value))return {};
            continue;
        }
        result.t.push_back(item.value);result.begins.push_back(item.begin);result.ends.push_back(item.end);
    }
    return result;
}
inline CppFunctionSignatureRequirement signature(const CppReferenceSequenceCheck& check) {
    return {check.function,"void",check.kind=="vectorOriginal"?
        std::vector<std::string>{"intVectorRef"}:std::vector<std::string>{"intRef","intRef"}};
}
struct Call {std::size_t begin,end;std::vector<std::string> args;};
using Range=std::pair<std::size_t,std::size_t>;
inline std::optional<std::string> identifier(const Tokens& t,Range r) {
    while(r.first<r.second&&t[r.first]=="op:("&&closing(t,r.first,r.second,"op:(","op:)")==r.second-1) {
        ++r.first;--r.second;
    }
    if(r.second!=r.first+1||!t[r.first].starts_with("id:"))return {};
    return std::string(t[r.first].substr(3));
}
inline std::optional<std::vector<Call>> main_calls(const Source& source,std::size_t opening,
        std::size_t ending,std::string_view function,std::size_t arity) {
    const auto& t=source.t;
    const auto name="id:"+std::string(function);
    std::vector<Call> result;
    for(std::size_t i=0;i+1<t.size();++i) {
        if(source.begins[i]<=opening||source.begins[i]>=ending||t[i]!=name||t[i+1]!="op:(")continue;
        if(i&&(t[i-1]=="op:."||t[i-1]=="op:->"))return {};
        auto start=i;
        if(i&&t[i-1]=="op:::") {
            if(i>1&&t[i-2].starts_with("id:"))return {};
            --start;
        }
        const auto end=closing(t,i+1,t.size(),"op:(","op:)");
        if(end>=t.size()||source.begins[end]>=ending)return {};
        Call call{source.begins[start],source.ends[end],{}};
        auto first=i+2;
        for(auto k=first;k<=end;++k) {
            if(k<end&&t[k]=="op:(") {
                k=closing(t,k,end,"op:(","op:)");
                if(k>=end)return {};
                continue;
            }
            if(k==end||t[k]=="op:,") {
                const auto arg=identifier(t,{first,k});
                if(!arg)return {};
                call.args.push_back(*arg);first=k+1;
            }
        }
        if(call.args.size()!=arity)return {};
        result.push_back(std::move(call));i=end;
    }
    if(result.empty())return {};
    return result;
}
// Every observed call invokes the original expression, not a substitute.
// Entry accounting proves that it reached the actual authored function;
// references are checked against the original objects (even equal integers).
inline constexpr std::string_view instrumentation=R"CPP(
#include <cstdio>
#include <type_traits>
#include <vector>
namespace lgaed_reference_qa_detail {
inline unsigned bodies=0,observations=0;
inline bool active=false,bad=false;
inline const void* expected_a=nullptr;
inline const void* expected_b=nullptr;
inline void entered(const void* a,const void* b=nullptr) {
    ++bodies;
    if(!active||expected_a!=a||expected_b!=b)bad=true;
}
struct End {
    ~End(){std::fprintf(stderr,"LGAED reference end %u %u %d\n",bodies,observations,!bad&&!active);}
};
template<class F>
void swap_call(int& a,int& b,int& left,int& right,int tag,bool binding,F f) {
    const int left_before=left,right_before=right;
    const int a_id=&a==&left?1:&a==&right?2:0;
    const int b_id=&b==&left?1:&b==&right?2:0;
    const auto prior=bodies;
    if(active||!binding||&left==&right)bad=true;
    active=true;expected_a=&a;expected_b=&b;
    f();
    active=false;++observations;
    std::fprintf(stderr,"LGAED reference swap %d %d %d %d %d %d %d %u %d\n",
        tag,left_before,right_before,left,right,a_id,b_id,bodies-prior,!bad);
}
inline void vector_values(const char* stage,const std::vector<int>& a) {
    std::fprintf(stderr,"LGAED reference vector %s %zu",stage,a.size());
    if(a.size()<=8)for(int value:a)std::fprintf(stderr," %d",value);
    std::fprintf(stderr,"\n");
}
template<class F>
void vector_call(std::vector<int>& actual,std::vector<int>& original,F f) {
    if(active||&actual!=&original)bad=true;
    vector_values("before",original);
    active=true;expected_a=&actual;expected_b=nullptr;
    const auto prior=bodies;
    f();
    active=false;++observations;
    vector_values("after",original);
    std::fprintf(stderr,"LGAED reference vector call %u %d\n",bodies-prior,!bad);
}
}
)CPP";
struct Edit {std::size_t begin,end;std::string replacement;};
inline std::string apply(std::string_view source,std::vector<Edit> edits) {
    std::ranges::sort(edits,[](const Edit& a,const Edit& b){return a.begin>b.begin;});
    std::string result(source);
    for(const auto& edit:edits)result.replace(edit.begin,edit.end-edit.begin,edit.replacement);
    return result;
}
inline std::vector<std::string> lines(std::string_view text) {
    std::vector<std::string> result;
    while(!text.empty()) {
        const auto end=text.find('\n');
        if(end==text.npos) {result.emplace_back(text);break;}
        auto line=text.substr(0,end);
        if(!line.empty()&&line.back()=='\r')line.remove_suffix(1);
        result.emplace_back(line);text.remove_prefix(end+1);
    }
    return result;
}
inline std::optional<std::vector<int>> ints(std::string_view text) {
    std::istringstream stream{std::string(text)};
    std::vector<int> values;int v=0;
    for(;;) {
        stream>>std::ws;
        if(stream.eof())break;
        if(!(stream>>v))return {};
        values.push_back(v);
        if(values.size()>12)return {};
    }
    return values;
}
inline std::optional<std::vector<int>> tagged(std::string_view row,std::string_view prefix) {
    return row.starts_with(prefix)?ints(row.substr(prefix.size())):std::nullopt;
}
inline bool end_line(std::string_view line,std::size_t count) {
    const auto values=tagged(line,"LGAED reference end ");
    return values&&*values==std::vector<int>{static_cast<int>(count),static_cast<int>(count),1};
}
} // namespace cpp_reference_sequence_detail

inline std::optional<std::string> cpp_reference_sequence_instrument(std::string_view source,
        const CppReferenceSequenceCheck& check) {
    using namespace cpp_reference_sequence_detail;
    if(!cpp_reference_sequence_check_valid(check))return {};
    const auto scanned=scan(source);
    const auto function=cpp_function_signature_check(source,signature(check));
    const auto main=cpp_function_signature_check(source,{"main","int",{}});
    if(!scanned||!function||!main||function->body_close>=main->body_open)return {};
    const bool vector=check.kind=="vectorOriginal";
    const auto calls=main_calls(*scanned,main->body_open,main->body_close,check.function,vector?1:2);
    if(!calls||function->parameter_names.size()!=(vector?1u:2u))return {};
    if(check.kind=="swapAliases"&&!std::ranges::any_of(*calls,[](const Call& call){
        return call.args==std::vector<std::string>{"vistaIzquierda","segundaVista"};
    }))return {};
    std::string left="izquierda",right="derecha";
    if(check.kind=="swapTwice") {
        const auto first=std::ranges::find_if(*calls,[](const Call& call){return call.args[0]!=call.args[1];});
        if(first==calls->end())return {};
        left=first->args[0];right=first->args[1];
    }
    const std::string prefix="::"+std::string(private_namespace)+"::";
    std::vector<Edit> edits;
    std::string enter="\n"+prefix+"entered(&"+function->parameter_names[0];
    if(!vector)enter+=",&"+function->parameter_names[1];
    enter+=");\n";
    edits.push_back({function->body_open+1,function->body_open+1,enter});
    edits.push_back({main->body_open+1,main->body_open+1,"\n"+prefix+"End lgaed_reference_qa_guard;\n"});
    for(const auto& call:*calls) {
        const auto original=std::string(source.substr(call.begin,call.end-call.begin));
        std::string replacement="([&](){";
        if(vector) {
            if(call.args[0]!="numeros")return {};
            replacement+="static_assert(std::is_same_v<decltype(numeros),std::vector<int>>);";
            replacement+=prefix+"vector_call(numeros,numeros,[&](){"+original+";});";
        }else {
            replacement+="static_assert(std::is_same_v<decltype("+left+"),int>&&std::is_same_v<decltype("+right+"),int>);";
            int tag=0;std::string binding="true";
            if(check.kind=="swapAliases") {
                replacement+="static_assert(std::is_same_v<decltype(vistaIzquierda),int&>&&std::is_same_v<decltype(vistaDerecha),int&>&&std::is_same_v<decltype(segundaVista),int&>);";
                binding="(&vistaIzquierda==&izquierda&&&segundaVista==&izquierda&&&vistaDerecha==&derecha)";
                if(call.args==std::vector<std::string>{"vistaIzquierda","vistaDerecha"})tag=1;
                else if(call.args==std::vector<std::string>{"vistaIzquierda","segundaVista"})tag=2;
                else return {};
            }else {
                if(call.args==std::vector<std::string>{left,right})tag=1;
                else if(check.kind=="swapTwice"&&call.args==std::vector<std::string>{left,left})tag=2;
                else return {};
            }
            replacement+=prefix+"swap_call("+call.args[0]+","+call.args[1]+","+left+","+right+","+
                std::to_string(tag)+","+binding+",[&](){"+original+";});";
        }
        replacement+="}())";
        edits.push_back({call.begin,call.end,replacement});
    }
    auto result=apply(source,std::move(edits));
    result.insert(0,instrumentation);
    return result;
}

inline bool cpp_reference_sequence_verify(const CppReferenceSequenceCheck& check,
        std::string_view stderr_text,std::string_view standard_input) {
    using namespace cpp_reference_sequence_detail;
    if(!cpp_reference_sequence_check_valid(check))return false;
    const auto records=lines(stderr_text);
    if(check.kind=="vectorOriginal") {
        if(records.size()!=4||!end_line(records[3],1))return false;
        const auto expected=ints(standard_input);
        if(!expected||expected->empty()||expected->front()<0||expected->front()>8||
            expected->size()!=static_cast<std::size_t>(expected->front()+1)||
            std::ranges::any_of(*expected,[](int v){return v< -12||v>12;}))return false;
        const auto before=tagged(records[0],"LGAED reference vector before ");
        const auto after=tagged(records[1],"LGAED reference vector after ");
        const auto call=tagged(records[2],"LGAED reference vector call ");
        if(before!=expected||!after||!call||*call!=std::vector<int>{1,1})return false;
        auto clamped=*expected;
        for(auto it=clamped.begin()+1;it!=clamped.end();++it)if(*it<0)*it=0;
        return *after==clamped;
    }
    const std::size_t count=check.kind=="swapOnce"?1:3;
    if(records.size()!=count+1||!end_line(records.back(),count))return false;
    std::optional<std::pair<int,int>> prior;
    for(std::size_t i=0;i<count;++i) {
        const auto row=tagged(records[i],"LGAED reference swap ");
        if(!row||row->size()!=9)return false;
        const auto& v=*row;const bool alias=i==1;
        if(v[0]!=(alias?2:1)||v[5]!=1||v[6]!=(alias?1:2)||v[7]!=1||v[8]!=1)return false;
        if(v[1]< -12||v[1]>12||v[2]< -12||v[2]>12)return false;
        if(prior) {
            if(v[1]!=prior->first||v[2]!=prior->second)return false;
        }else if(check.kind=="swapTwice") {
            const auto expected=ints(standard_input);
            if(!expected||expected->size()!=2||v[1]!=(*expected)[0]||v[2]!=(*expected)[1])return false;
        }
        if(v[3]!=(alias?v[1]:v[2])||v[4]!=(alias?v[2]:v[1]))return false;
        prior=std::pair{v[3],v[4]};
    }
    return true;
}

// An independent harness calls the real authored function, not main's report.
// A distinct-pair arithmetic trick is insufficient: it must also preserve
// one single object passed as both parameters and survive two round trips.
inline std::optional<std::string> cpp_reference_sequence_independent_probe(std::string_view source,
        const CppReferenceSequenceCheck& check) {
    using namespace cpp_reference_sequence_detail;
    if(!cpp_reference_sequence_check_valid(check)||!scan(source))return {};
    const auto function=cpp_function_signature_check(source,signature(check));
    const auto main=cpp_function_signature_check(source,{"main","int",{}});
    if(!function||!main||function->body_close>=main->body_open)return {};
    std::string body="{\n";
    if(check.kind=="vectorOriginal") {
        body+="for(int n=0;n<=8;++n)for(int shift=-12;shift<=12;++shift){std::vector<int> a;";
        body+="for(int i=0;i<n;++i)a.push_back(((shift+12+i*7)%25)-12);auto expected=a;";
        body+="for(auto& x:expected)if(x<0)x=0;::"+check.function+"(a);if(a!=expected)return 10;}\n";
    }else {
        body+="for(int x=-12;x<=12;++x)for(int y=-12;y<=12;++y){int a=x,b=y;::"+check.function+"(a,b);";
        body+="if(a!=y||b!=x)return 11;::"+check.function+"(a,b);if(a!=x||b!=y)return 12;}\n";
        body+="for(int x=-12;x<=12;++x){int one=x;::"+check.function+"(one,one);if(one!=x)return 13;}\n";
    }
    body+="std::fprintf(stderr,\"LGAED reference independent ok\\n\");return 0;\n}";
    auto result=std::string(source);
    result.replace(main->body_open,main->body_close-main->body_open+1,body);
    result.insert(0,"#include <cstdio>\n#include <vector>\n");
    return result;
}
inline bool cpp_reference_sequence_independent_verified(std::string_view stderr_text) {
    return cpp_reference_sequence_detail::lines(stderr_text)==std::vector<std::string>{"LGAED reference independent ok"};
}
} // namespace lgaed::curriculum
