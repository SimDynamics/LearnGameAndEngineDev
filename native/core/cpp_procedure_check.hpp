#pragma once
#include "cpp_procedure_contract.hpp"
#include "cpp_expression_repair.hpp"
#include "cpp_early_return_check.hpp"

namespace lgaed::curriculum {
namespace cpp_procedure_detail {
using namespace cpp_early_return_detail;
using Range=std::pair<std::size_t,std::size_t>;

inline Range unparen(const Tokens& t,Range r) {
    while(r.first<r.second&&t[r.first]=="op:("&&closing(t,r.first,r.second,"op:(","op:)")==r.second-1) {
        ++r.first;--r.second;
    }
    return r;
}
inline bool single(const Tokens& t,Range r,std::string_view wanted) {
    r=unparen(t,r);
    return r.second==r.first+1&&t[r.first]==wanted;
}
inline bool call(const Tokens& t,Range r,std::string_view callee,std::string_view argument) {
    r=unparen(t,r);
    auto a=r.first,b=r.second;
    if(a+2<b&&t[a]=="op:::")++a; // explicit global function
    return a+3<b&&t[a]==callee&&t[a+1]=="op:("&&
        closing(t,a+1,b,"op:(","op:)")==b-1&&single(t,{a+2,b-1},argument);
}
struct Assignment {std::string_view op;Range rhs;};
inline std::optional<Assignment> assignment(const Tokens& t,Range r,std::string_view variable) {
    if(r.first==r.second||t[r.second-1]!="op:;")return {};
    --r.second;r=unparen(t,r);
    for(auto i=r.first;i<r.second;++i) {
        if(t[i]=="op:(") {
            i=closing(t,i,r.second,"op:(","op:)");
            if(i==r.second)return {};
        } else if(t[i]=="op:="||t[i]=="op:+="||t[i]=="op:-="||
                  t[i]=="op:*="||t[i]=="op:/="||t[i]=="op:%=") {
            if(!single(t,{r.first,i},variable)||i+1==r.second)return {};
            return Assignment{t[i],{i+1,r.second}};
        }
    }
    return {};
}
inline bool declaration(const Tokens& t,Range r,std::string_view variable) {
    auto a=r.first,b=r.second;
    if(a>=b||t[b-1]!="op:;")return false;
    while(a<b&&(t[a]=="id:const"||t[a]=="id:volatile"||t[a]=="id:signed"||
                t[a]=="id:unsigned"||t[a]=="id:short"||t[a]=="id:long"))++a;
    if(a<b&&(t[a]=="id:int"||t[a]=="id:auto"||t[a]=="id:char"||
             t[a]=="id:float"||t[a]=="id:double"||t[a]=="id:bool"))++a;
    if(a>=b||a==r.first||t[a]!=variable||a+1>=b)return false;
    return t[a+1]=="op:{"||t[a+1]=="op:="||t[a+1]=="op:("||t[a+1]=="op:;";
}
inline bool declaration_call(const Tokens& t,Range r,std::string_view name,
        std::string_view callee,std::string_view argument) {
    if(!declaration(t,r,name))return false;
    const auto id=std::find(t.begin()+r.first,t.begin()+r.second,name);
    const auto a=static_cast<std::size_t>(id-t.begin())+1,b=r.second-1;
    if(a>=b)return false;
    if(t[a]=="op:=")return call(t,{a+1,b},callee,argument);
    if(t[a]=="op:{"&&t[b-1]=="op:}"&&closing(t,a,b,"op:{","op:}")==b-1)
        return call(t,{a+1,b-1},callee,argument);
    if(t[a]=="op:("&&closing(t,a,b,"op:(","op:)")==b-1)
        return call(t,{a+1,b-1},callee,argument);
    return false;
}
inline bool includes(const Tokens& t,Range r,std::string_view value) {
    return std::find(t.begin()+r.first,t.begin()+r.second,value)!=t.begin()+r.second;
}
inline bool suspicious_write(const Tokens& t,Range r,std::string_view variable) {
    for(auto i=r.first;i<r.second;++i)if(t[i]==variable) {
        if(i>r.first&&(t[i-1]=="id:int"||t[i-1]=="id:auto"||t[i-1]=="id:long"||
                       t[i-1]=="id:short"||t[i-1]=="id:double"||t[i-1]=="id:float"||
                       t[i-1]=="id:bool"||t[i-1]=="id:char"||t[i-1]=="op:++"||
                       t[i-1]=="op:--"))return true;
        if(i+1<r.second&&(t[i+1]=="op:="||t[i+1]=="op:+="||t[i+1]=="op:-="||
           t[i+1]=="op:*="||t[i+1]=="op:/="||t[i+1]=="op:%="||t[i+1]=="op:++"||
           t[i+1]=="op:--"||t[i+1]=="op:&="||t[i+1]=="op:|="||t[i+1]=="op:^="||
           t[i+1]=="op:<<="||t[i+1]=="op:>>="))return true;
    }
    return assignment(t,r,variable).has_value();
}
inline std::optional<std::vector<Range>> statements(const Tokens& t,Range r) {
    std::vector<Range> result;
    for(auto i=r.first;i<r.second;) {
        auto e=statement_end(t,i,r.second);
        if(e<=i||(t[e-1]!="op:;"&&t[e-1]!="op:}"))return {};
        result.push_back({i,e});i=e;
    }
    return result;
}
inline std::optional<Range> function_body(const Tokens& t,std::string_view function) {
    std::optional<Range> result;
    for(std::size_t i=0;i+2<t.size();++i) {
        if(t[i]!=function||t[i+1]!="op:(")continue;
        const auto c=closing(t,i+1,t.size(),"op:(","op:)");
        if(c==t.size())return {};
        auto a=c+1;
        if(a<t.size()&&t[a]=="id:noexcept")++a;
        if(a==t.size()||t[a]!="op:{")continue;
        const auto e=closing(t,a,t.size(),"op:{","op:}");
        if(e==t.size()||result)return {};
        result=Range{a+1,e};i=e;
    }
    return result;
}
struct Mark {std::size_t statement;bool wrap;};
inline std::optional<std::vector<Mark>> conditional(const Tokens& t,Range body,
    const std::vector<Range>& root,std::string_view variable) {
    bool declared=false,updated=false,returned=false;
    std::vector<Mark> marks;
    if(std::count(t.begin()+body.first,t.begin()+body.second,"id:return")!=1)return {};
    for(const auto r:root) {
        if(returned)return {};
        if(declaration(t,r,variable)) {
            if(declared||updated)return {};
            declared=true;continue;
        }
        if(t[r.first]=="id:return") {
            if(!updated||!single(t,{r.first+1,r.second-1},variable))return {};
            returned=true;continue;
        }
        if(t[r.first]=="id:if"&&r.first+1<r.second&&t[r.first+1]=="op:(") {
            const auto c=closing(t,r.first+1,r.second,"op:(","op:)");
            if(c>=r.second-1)return {};
            if(suspicious_write(t,{r.first+2,c},variable))return {};
            const bool braced=t[c+1]=="op:{";
            const auto branch_end=statement_end(t,c+1,r.second);
            const Range branch=braced?Range{c+2,branch_end-1}:Range{c+1,branch_end};
            if(branch_end!=r.second&&suspicious_write(t,{branch_end,r.second},variable))return {};
            const auto children=statements(t,branch);
            if(!children)return {};
            for(const auto child:*children) {
                if(assignment(t,child,variable)) {
                    if(!declared||updated||branch_end!=r.second||
                       literal_condition(t,r.first+2,c)||includes(t,{r.first+2,c}, "id:return"))
                        return {};
                    updated=true;marks.push_back({child.second-1,!braced});
                } else if(suspicious_write(t,child,variable))return {};
            }
            continue;
        }
        if(suspicious_write(t,r,variable)||t[r.first]=="id:goto"||t[r.first]=="id:throw")return {};
    }
    if(!declared||!updated||!returned)return {};
    return marks;
}
inline std::optional<std::vector<Mark>> consecutive(const Tokens& t,
    const std::vector<Range>& root,std::string_view variable,
    std::string_view callee,std::string_view source,bool copy_first) {
    bool declared=false,source_declared=!copy_first,before_output=false,after_output=false,returned=false;
    std::vector<Mark> marks;
    for(std::size_t j=0;j<root.size();++j) {
        const auto r=root[j];
        if(returned)return {};
        if(t[r.first]=="id:return") {
            if(marks.size()!=2)return {};
            returned=true;continue;
        }
        if(declaration(t,r,variable)) {
            if(declared)return {};
            declared=true;continue;
        }
        if(copy_first&&declaration(t,r,source)) {
            if(!declared||source_declared||!marks.empty()||before_output||
               !declaration_call(t,r,source,callee,variable))return {};
            source_declared=true;continue;
        }
        if(output_statement(t,r.first,r.second)) {
            if(marks.empty()&&declared&&source_declared)before_output=true;
            if(marks.size()==2)after_output=true;
        }
        if(const auto a=assignment(t,r,variable)) {
            if(!declared||!source_declared||marks.size()>=2||a->op!="op:="||
               (marks.empty()&&!before_output))return {};
            if(!marks.empty()&&r.first!=marks.back().statement+1)return {};
            const bool valid=copy_first&&marks.empty()?single(t,a->rhs,source):
                call(t,a->rhs,callee,variable);
            if(!valid)return {};
            marks.push_back({r.second-1,false});continue;
        }
        if(suspicious_write(t,r,variable)||t[r.first]=="id:goto"||
           t[r.first]=="id:throw"||includes(t,r,"id:return")||
           (copy_first&&suspicious_write(t,r,source)))return {};
    }
    if(marks.size()!=2||!before_output||!after_output)return {};
    return marks;
}
} // namespace cpp_procedure_detail

// A successful lexical match only permits a private execution of the
// instrumented copy. The caller must verify its exact trace and output.
inline std::optional<std::string> cpp_procedure_instrument(std::string_view source,
    const CppProcedureCheck& check) {
    if(!cpp_procedure_check_valid(check)||source.find("LGAED procedure step")!=source.npos)return {};
    const auto scanned=cpp_expression_repair_detail::tokens(source);
    if(!scanned)return {};
    cpp_procedure_detail::Tokens t;
    std::vector<std::size_t> indices;
    for(std::size_t i=0;i<scanned->size();++i) {
        const auto& value=(*scanned)[i].value;
        if(value.starts_with("comment:"))continue;
        if(value.starts_with("directive:")) {
            if(!cpp_expression_repair_detail::include_directive(value))return {};
            continue;
        }
        t.push_back(value);indices.push_back(i);
    }
    using namespace cpp_procedure_detail;
    const auto variable="id:"+check.variable;
    const auto function="id:"+check.function;
    const auto body=function_body(t,function);
    if(!body)return {};
    const auto root=statements(t,*body);
    if(!root)return {};
    std::optional<std::vector<Mark>> marks;
    if(check.kind=="conditionalAssignment")marks=conditional(t,*body,*root,variable);
    else if(check.kind=="consecutiveCalls"||check.kind=="copyThenCall")
        marks=consecutive(t,*root,variable,"id:"+check.callee,"id:"+check.source_variable,
                          check.kind=="copyThenCall");
    if(!marks||marks->size()!=check.expected_steps.size())return {};
    const std::string trace="\nstd::fprintf(stderr,\"LGAED procedure step %lld\\n\",static_cast<long long>("+
        check.variable+"));\n";
    std::string result(source);
    for(auto i=marks->rbegin();i!=marks->rend();++i) {
        const auto offset=(*scanned)[indices[i->statement]].end;
        result.insert(offset,trace+(i->wrap?"}":""));
        if(i->wrap) {
            // Start of the unbraced assignment is after its condition.
            auto p=i->statement;
            while(p>body->first&&t[p]!="id:if")--p;
            if(t[p]!="id:if"||t[p+1]!="op:(")return {};
            const auto c=closing(t,p+1,i->statement,"op:(","op:)");
            if(c>=i->statement)return {};
            result.insert((*scanned)[indices[c+1]].begin,"{");
        }
    }
    result.insert(0,"#include <cstdio>\n");
    return result;
}
} // namespace lgaed::curriculum
