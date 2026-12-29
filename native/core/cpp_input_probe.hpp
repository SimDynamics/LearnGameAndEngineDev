#pragma once

#include <algorithm>
#include <cstddef>
#include <charconv>
#include <utility>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>
#include "core/cpp_procedure_contract.hpp"
#include "core/cpp_reference_contract.hpp"

namespace lgaed::curriculum {

// Authored private executions of an unchanged program. These do not add public
// output cases or constrain the student's choice of variable names or syntax.
struct CppInputProbe {
    std::string standard_input;
    std::vector<std::string> outputs;
    bool operator==(const CppInputProbe&) const = default;
};
struct CppInputFunctionCase {
    std::string function;
    std::vector<int> arguments;
    bool expected = false;
    bool operator==(const CppInputFunctionCase&) const = default;
};
struct CppInputCheck {
    static constexpr std::size_t max_probes = 20;
    std::vector<CppInputProbe> probes;
    // The loader still requires a whole probe to distinguish the first case.
    // An absent option retains the historical per-probe requirement.
    bool allow_same_output = false;
    std::vector<CppInputFunctionCase> function_cases;
    std::vector<std::string> early_returns;
    // UI-only hint metadata: no change to the grading objective or old seals.
    std::optional<std::pair<int,int>> input_limits;
    std::vector<CppProcedureCheck> procedure_checks;
    std::vector<CppReferenceCheck> reference_checks;
    [[nodiscard]] bool observes_procedures() const {
        return std::ranges::any_of(reference_checks,[](const auto& check){return check.kind=="procedure";});
    }
    bool operator==(const CppInputCheck&) const = default;
};

inline std::string cpp_input_normalize_newlines(std::string_view text) {
    std::string result;
    result.reserve(text.size());
    for(std::size_t index=0;index<text.size();++index) {
        if(text[index]=='\r'&&index+1<text.size()&&text[index+1]=='\n')continue;
        result+=text[index];
    }
    return result;
}

// Match the six ASCII separators used by the public input evaluator. Unicode
// whitespace is data, and exact input comparison deliberately retains CRLF.
inline std::string cpp_input_case_key(std::string_view text,bool token_comparison) {
    if(!token_comparison)return std::string(text);
    const auto separator=[](char c) {
        return c==' '||c=='\t'||c=='\r'||c=='\n'||c=='\v'||c=='\f';
    };
    std::string result;
    for(std::size_t index=0;index<text.size();) {
        if(separator(text[index])) {++index;continue;}
        const auto start=index;
        while(index<text.size()&&!separator(text[index]))++index;
        result+=std::to_string(index-start)+":";
        result.append(text.substr(start,index-start));
    }
    return result;
}

inline bool cpp_input_function_name(std::string_view name) {
    const auto alpha=[](char c) {return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||c=='_';};
    return !name.empty()&&name.size()<=64&&alpha(name.front())&&
        std::ranges::all_of(name,[&](char c){return alpha(c)||(c>='0'&&c<='9');})&&
        name!="main"&&!name.starts_with("__");
}

inline bool cpp_input_has_extended_objective(const CppInputCheck& check) {
    return !check.function_cases.empty()||!check.early_returns.empty()||!check.procedure_checks.empty()||!check.reference_checks.empty();
}

inline bool cpp_procedures_present(const std::vector<std::string>& required,
                                   const std::optional<CppInputCheck>& check) {
    if(required.size()==1&&required.front()=="outputOnly")
        return !check||!cpp_input_has_extended_objective(*check);
    if(!check)return required.empty();
    const auto& refs=check->reference_checks;
    const auto declared=[&](std::string_view name){
        return std::ranges::find(required,name)!=required.end();
    };
    std::set<std::string> evidence;
    for(const auto& ref:refs)if(ref.kind=="procedure"){
        if(!declared("referenceChecks")||!cpp_reference_check_valid(ref))return false;
        for(const auto& name:cpp_plan_requirements(ref.procedure,ref.preserve))
            if(!declared(name)||!evidence.insert(name).second)return false;
    }
    for(const auto& ref:refs)if((ref.kind=="operationSequence"||ref.kind=="functionFlow")&&
        (!declared("referenceChecks")||!std::ranges::all_of(ref.operations,declared)||
         !cpp_reference_check_valid(ref)))return false;
    return std::ranges::all_of(required,[&](const std::string& name){
        if(name.starts_with("procedure:"))return evidence.contains(name);
        if(name=="procedure"||name=="outputOnly")return false;
        if(name=="procedureChecks")return !check->procedure_checks.empty();
        if(name=="referenceChecks")return !refs.empty();
        if(name=="functionCases")return !check->function_cases.empty();
        if(name=="earlyReturns")return !check->early_returns.empty();
        return std::ranges::any_of(refs,[&](const auto& ref){
            return ref.kind==name||std::ranges::find(ref.operations,name)!=ref.operations.end();
        });
    });
}

// A length-prefixed suffix; legacy plans add no bytes at all.
inline std::string cpp_input_extended_frame(const CppInputCheck& check) {
    if(!cpp_input_has_extended_objective(check))return {};
    const auto field=[](std::string_view v){return std::to_string(v.size())+":"+std::string(v);};
    std::string frame="input-extended-v1/"+field(std::to_string(check.function_cases.size()));
    for(const auto& c:check.function_cases) {
        frame+=field(c.function)+field(std::to_string(c.arguments.size()))+field(c.expected?"1":"0");
        for(const auto a:c.arguments)frame+=field(std::to_string(a));
    }
    frame+=field(std::to_string(check.early_returns.size()));
    for(const auto& name:check.early_returns)frame+=field(name);
    // Old v2 objectives retain exactly their earlier seal. Only a new
    // procedure appends this separately tagged frame.
    if(!check.procedure_checks.empty()) {
        frame+="procedure-v1/"+field(std::to_string(check.procedure_checks.size()));
        for(const auto& p:check.procedure_checks) {
            frame+=field(p.kind)+field(p.function)+field(p.variable)+field(p.callee)+
                field(p.source_variable)+field(p.standard_input)+field(std::to_string(p.expected_steps.size()));
            for(int step:p.expected_steps)frame+=field(std::to_string(step));
            frame+=field(std::to_string(p.expected_outputs.size()));
            for(const auto& output:p.expected_outputs)frame+=field(output);
        }
    }
    if(!check.reference_checks.empty()) {
        frame+="references-v1/"+field(std::to_string(check.reference_checks.size()));
        for(const auto& ref:check.reference_checks) {
            frame+=field(ref.kind)+field(std::to_string(ref.signatures.size()));
            if(ref.kind=="procedure"){
                frame+=field(cpp_plan_frame(ref.procedure,ref.preserve,ref.template_source,ref.revision));
                continue;
            }
            if(ref.kind=="functionFlow"){
                frame+="flow-v1/"+field(std::to_string(ref.revision))+field(ref.placement)+field(std::to_string(ref.max_count));
                for(const auto& form:ref.forms)frame+=field(form);
                if(cpp_digit_flow(ref)){
                    frame+="digits-v1/"+field(ref.digit_order)+field(std::to_string(ref.input_names.size()));
                    for(const auto& name:ref.input_names)frame+=field(name);
                }
                if(cpp_level_flow(ref)){
                    frame+="levels-v1/"+field(std::to_string(ref.floor))+field(std::to_string(ref.ceiling))+
                        field(ref.preserve)+field(ref.template_source);
                }
            }
            if(ref.kind=="operationSequence"||ref.kind=="functionFlow") {
                frame+="operations-v1/"+field(std::to_string(ref.minimum))+field(std::to_string(ref.maximum));
                frame+=field(std::to_string(ref.operations.size()));
                for(const auto& op:ref.operations)frame+=field(op);
            }
            for(const auto& sig:ref.signatures) {
                frame+=field(sig.name)+field(sig.return_type)+field(std::to_string(sig.parameters.size()));
                for(const auto& parameter:sig.parameters)frame+=field(parameter);
            }
            if(ref.kind=="guardedUsage") {
                frame+="guarded-v1/"+field(std::to_string(ref.argument_sources.size()));
                for(const auto& sources:ref.argument_sources) {
                    frame+=field(std::to_string(sources.size()));
                    for(auto index:sources)frame+=field(std::to_string(index));
                }
                frame+=field(std::to_string(ref.guarded_operations.size()));
                for(const auto& op:ref.guarded_operations)frame+=field(op);
            }
            frame+=field(std::to_string(ref.cases.size()));
            for(const auto& c:ref.cases) {
                frame+=field(c.standard_input)+field(c.mode)+field(std::to_string(c.function_index))+
                    field(std::to_string(c.forced_value))+field(std::to_string(c.expected_calls.size()));
                for(auto call:c.expected_calls)frame+=field(std::to_string(call));
                frame+=field(std::to_string(c.expected_outputs.size()));
                for(const auto& out:c.expected_outputs)frame+=field(out);
                if(ref.kind=="operationSequence"||ref.kind=="functionFlow") {
                    frame+=field(std::to_string(c.expected_areas.size()));
                    for(const auto& value:c.expected_areas)frame+=field(value);
                    frame+=field(c.initial_destination?std::to_string(*c.initial_destination):std::string{});
                }else if(cpp_numeric_reference_kind(ref.kind)) {
                    frame+=(cpp_conversion_kind(ref.kind)?"conversion-areas-v1/":"sqrt-areas-v1/")+field(std::to_string(c.expected_areas.size()));
                    for(const auto& area:c.expected_areas)frame+=field(area);
                    if(cpp_conversion_kind(ref.kind))frame+=field(c.initial_destination?std::to_string(*c.initial_destination):std::string{});
                }
            }
        }
    }
    return frame;
}

// -1: lower boundary, +1: upper boundary, 0: generic/inside.
inline int cpp_input_limit_direction(const CppInputCheck& check,std::string_view input) {
    if(!check.input_limits)return 0;
    const auto blank=[](char c){return c==' '||c=='\t'||c=='\r'||c=='\n'||c=='\v'||c=='\f';};
    while(!input.empty()&&blank(input.front()))input.remove_prefix(1);
    while(!input.empty()&&blank(input.back()))input.remove_suffix(1);
    if(input.starts_with("+"))input.remove_prefix(1);
    int value=0;
    const auto [end,error]=std::from_chars(input.data(),input.data()+input.size(),value);
    if(error!=std::errc{}||end!=input.data()+input.size())return 0;
    if(value<=check.input_limits->first)return -1;
    if(value>=check.input_limits->second)return 1;
    return 0;
}

inline bool cpp_input_check_valid(const CppInputCheck& check) {
    if(check.input_limits&&check.input_limits->first>=check.input_limits->second)return false;
    if(check.probes.size()>CppInputCheck::max_probes||
       (check.probes.empty()&&((check.procedure_checks.empty()&&check.reference_checks.empty())||check.allow_same_output||check.input_limits)))return false;
    if(check.procedure_checks.size()>4||check.reference_checks.size()>4)return false;
    std::set<std::string> flow_functions,plan_ids;
    bool legacy_reference=false;
    for(const auto& ref:check.reference_checks){
        if(!cpp_reference_check_valid(ref))return false;
        if(ref.kind=="functionFlow"){
            for(const auto& signature:ref.signatures)if(!flow_functions.insert(signature.name).second)return false;
        }else if(ref.kind=="procedure"){
            if(!plan_ids.insert(ref.procedure.id).second)return false;
        }else if(legacy_reference||!flow_functions.empty())return false;
        else legacy_reference=true;
    }
    std::set<std::pair<std::string,std::string>> procedure_owners;
    for(const auto& procedure:check.procedure_checks)
        if(!cpp_procedure_check_valid(procedure)||
           !procedure_owners.emplace(procedure.function,procedure.variable).second)return false;
    std::set<std::string> inputs;
    for(const auto& probe:check.probes) {
        if(probe.standard_input.size()>4096||
           probe.standard_input.find('\0')!=std::string::npos||
           !inputs.insert(probe.standard_input).second||
           probe.outputs.empty()||probe.outputs.size()>4)return false;
        std::set<std::string> outputs;
        for(const auto& output:probe.outputs) {
            if(output.size()>4096||output.find('\0')!=std::string::npos||
               !outputs.insert(cpp_input_normalize_newlines(output)).second)return false;
        }
    }
    if(check.function_cases.size()>16||check.early_returns.size()>4)return false;
    std::set<std::pair<std::string,std::vector<int>>> cases;
    for(const auto& c:check.function_cases)
        if(!cpp_input_function_name(c.function)||c.arguments.empty()||c.arguments.size()>4||
           !cases.emplace(c.function,c.arguments).second)return false;
    std::set<std::string> guards;
    for(const auto& name:check.early_returns)
        if(!cpp_input_function_name(name)||!guards.insert(name).second)return false;
    return true;
}

inline bool cpp_input_reference_only_with_local_int(const CppInputCheck& check) {
    return check.probes.empty()&&!check.allow_same_output&&!check.input_limits&&
        check.function_cases.empty()&&check.early_returns.empty()&&check.procedure_checks.empty()&&
        check.reference_checks.size()==1&&
        (check.reference_checks.front().kind=="swapOnce"||check.reference_checks.front().kind=="swapAliases");
}
inline bool cpp_input_expected_output(std::string_view observed,const CppInputProbe& probe) {
    const auto canonical=cpp_input_normalize_newlines(observed);
    return std::ranges::any_of(probe.outputs,[&](const auto& expected) {
        return cpp_input_normalize_newlines(expected)==canonical;
    });
}

} // namespace lgaed::curriculum
