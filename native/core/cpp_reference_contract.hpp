#pragma once
#include "cpp_function_signature_check.hpp"
#include "cpp_procedure_contract.hpp"
#include <set>
#include <tuple>

namespace lgaed::curriculum {
struct CppReferenceCase {
    std::string standard_input, mode;
    std::vector<std::string> expected_outputs;
    std::size_t function_index=0;
    int forced_value=0;
    std::vector<std::size_t> expected_calls;
    bool operator==(const CppReferenceCase&) const = default;
};
struct CppReferenceCheck {
    std::string kind;
    std::vector<CppFunctionSignatureRequirement> signatures;
    std::vector<CppReferenceCase> cases;
    bool operator==(const CppReferenceCheck&) const = default;
};
inline bool cpp_reference_case_text(std::string_view s) {
    return s.size()<=4096&&s.find('\0')==s.npos;
}
inline bool cpp_reference_check_valid(const CppReferenceCheck& spec) {
    const bool read=spec.kind=="readUsage";
    if(!read&&spec.kind!="vectorOriginal"&&spec.kind!="swapOnce"&&
        spec.kind!="swapAliases"&&spec.kind!="swapTwice")return false;
    if(spec.signatures.empty()||spec.signatures.size()>2||spec.cases.empty()||spec.cases.size()>12)return false;
    std::set<std::string> owners;
    for(const auto& sig:spec.signatures) {
        if((!sig.name.empty()&&(!cpp_procedure_identifier(sig.name)||sig.name=="main"||
                !owners.insert(sig.name).second))||
            (sig.return_type!="bool"&&sig.return_type!="int"&&sig.return_type!="void")||
            sig.parameters.empty()||sig.parameters.size()>3)return false;
        for(const auto& p:sig.parameters)
            if(p!="constStringRef"&&p!="constIntVectorRef"&&p!="intValue"&&p!="intRef"&&p!="intVectorRef")return false;
    }
    if(!read) {
        if(spec.signatures.size()!=1||spec.signatures[0].name.empty()||spec.signatures[0].return_type!="void")return false;
        const auto expected=spec.kind=="vectorOriginal"?std::vector<std::string>{"intVectorRef"}:
            std::vector<std::string>{"intRef","intRef"};
        if(spec.signatures[0].parameters!=expected)return false;
    } else {
        for(const auto& sig:spec.signatures)
            if(sig.return_type=="void"||std::ranges::any_of(sig.parameters,[](const auto& p){return p=="intRef"||p=="intVectorRef";}))return false;
        if(spec.signatures.size()==2&&
            (spec.signatures[0].return_type!="bool"||spec.signatures[1].return_type!="int"))return false;
    }
    bool ordinary=false;
    std::set<std::tuple<std::string,std::string,std::size_t,int>> unique;
    for(const auto& c:spec.cases) {
        if(!cpp_reference_case_text(c.standard_input)||c.expected_outputs.empty()||c.expected_outputs.size()>4||
            c.function_index>=spec.signatures.size()||c.expected_calls.size()>8||
            !unique.emplace(c.standard_input,c.mode,c.function_index,c.forced_value).second)return false;
        std::set<std::string> outputs;
        for(const auto& out:c.expected_outputs) {
            if(!cpp_reference_case_text(out))return false;
            std::string n;for(std::size_t i=0;i<out.size();++i){
                if(out[i]=='\r'&&i+1<out.size()&&out[i+1]=='\n')continue;n+=out[i];
            }
            if(!outputs.insert(std::move(n)).second)return false;
        }
        if(std::ranges::any_of(c.expected_calls,[&](auto i){return i>=spec.signatures.size();}))return false;
        if(c.mode=="ordinary") {
            ordinary=true;
            if(c.function_index!=0||c.forced_value!=0)return false;
        } else {
            if(!read)return false;
            if(c.mode=="forceComparisonFalse"||c.mode=="forceComparisonTrue") {
                if(spec.signatures[c.function_index].return_type!="bool"||c.forced_value!=0)return false;
            } else if(c.mode=="forceCount") {
                if(spec.signatures[c.function_index].return_type!="int"||c.forced_value<-1000||c.forced_value>1000)return false;
            } else return false;
        }
        if(read) {
            if(c.expected_calls.empty())return false;
        } else if(!c.expected_calls.empty())return false;
    }
    return ordinary;
}
} // namespace lgaed::curriculum
