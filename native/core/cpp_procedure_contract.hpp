#pragma once
#include <algorithm>
#include <string>
#include <string_view>
#include <vector>
#include <set>

namespace lgaed::curriculum {

// Explicitly authored procedural objective, never inferred from lesson wording.
// The independent instrumented execution witnesses the requested assignments.
struct CppProcedureCheck {
    std::string kind,function,variable,callee,source_variable,standard_input;
    std::vector<int> expected_steps;
    std::vector<std::string> expected_outputs;
    bool operator==(const CppProcedureCheck&) const = default;
};

inline bool cpp_procedure_identifier(std::string_view n) {
    const auto alpha=[](char c){return (c>='A'&&c<='Z')||(c>='a'&&c<='z')||c=='_';};
    return !n.empty()&&n.size()<=64&&alpha(n.front())&&!n.starts_with("__")&&
        std::ranges::all_of(n,[&](char c){return alpha(c)||(c>='0'&&c<='9');});
}

inline bool cpp_procedure_check_valid(const CppProcedureCheck& p) {
    if(!cpp_procedure_identifier(p.function)||!cpp_procedure_identifier(p.variable)||
       p.variable=="main"||p.standard_input.size()>4096||p.standard_input.find('\0')!=std::string::npos||
       p.expected_outputs.empty()||p.expected_outputs.size()>4)return false;
    std::set<std::string> outputs;
    for(const auto& out:p.expected_outputs) {
        if(out.size()>4096||out.find('\0')!=std::string::npos)return false;
        std::string normalized;
        for(std::size_t i=0;i<out.size();++i) {
            if(out[i]=='\r'&&i+1<out.size()&&out[i+1]=='\n')continue;
            normalized+=out[i];
        }
        if(!outputs.insert(std::move(normalized)).second)return false;
    }
    if(p.kind=="conditionalAssignment")
        return p.function!="main"&&p.callee.empty()&&p.source_variable.empty()&&p.expected_steps.size()==1;
    if(p.kind=="consecutiveCalls"||p.kind=="copyThenCall")
        return cpp_procedure_identifier(p.callee)&&p.callee!="main"&&p.callee!=p.function&&
            p.expected_steps.size()==2&&(p.kind=="consecutiveCalls"?p.source_variable.empty():
            cpp_procedure_identifier(p.source_variable)&&p.source_variable!=p.variable&&p.source_variable!="main");
    return false;
}

} // namespace lgaed::curriculum
