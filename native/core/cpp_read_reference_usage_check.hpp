#pragma once

#include "core/cpp_function_signature_check.hpp"

#include <algorithm>
#include <charconv>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace lgaed::curriculum {

enum class CppReadReferenceUsageMode {
    ordinary,
    force_comparison_false,
    force_comparison_true,
    force_count
};

struct CppReadReferenceUsagePlan {
    std::string source;
};

namespace cpp_read_reference_usage_detail {

inline bool valid_nonce(std::string_view nonce) {
    return nonce.size()>=8&&nonce.size()<=128&&
        std::ranges::all_of(nonce,[](char c){
            return (c>='0'&&c<='9')||(c>='a'&&c<='z')||(c>='A'&&c<='Z')||c=='_';
        });
}

inline std::string trace_prefix(std::string_view nonce) {
    return "LGAED_REF_"+std::string(nonce)+":";
}

} // namespace cpp_read_reference_usage_detail

// This private executable is independent of the student's ordinary build and
// console. Entry markers prove which actual selected definitions ran and in
// what sequence, not which textual calls happen to occur in the source.
//
// An optional perturbation evaluates the original body, then deliberately
// substitutes its value. Checking both the resulting output and call trace
// catches a decorative call whose return value was discarded. It also catches
// a count controlled by a separately recomputed condition instead of the
// selected boolean function. The compiler still validates the student's
// unmodified program first. These are finite educational witnesses, not a
// proof of arbitrary program equivalence or a substitute for normal tests.
inline std::optional<CppReadReferenceUsagePlan> make_cpp_read_reference_usage_probe(
        std::string_view source,const std::vector<CppFunctionSignatureMatch>& matches,
        std::string_view nonce,
        CppReadReferenceUsageMode mode=CppReadReferenceUsageMode::ordinary,
        std::size_t function_index=0,int forced_value=17) {
    using namespace cpp_read_reference_usage_detail;
    if(matches.empty()||matches.size()>32||!valid_nonce(nonce)||
       source.find(nonce)!=std::string_view::npos)return {};
    switch(mode) {
        case CppReadReferenceUsageMode::ordinary:break;
        case CppReadReferenceUsageMode::force_comparison_false:
        case CppReadReferenceUsageMode::force_comparison_true:
        case CppReadReferenceUsageMode::force_count:
            if(function_index>=matches.size())return {};
            if(mode==CppReadReferenceUsageMode::force_count&&
               (forced_value < -1000000 || forced_value > 1000000))return {};
            break;
        default:return {};
    }
    struct Definition {std::size_t begin,end,index;};
    std::vector<Definition> definitions;
    for(std::size_t i=0;i<matches.size();++i) {
        const auto& match=matches[i];
        if(match.body_open>=match.body_close||match.body_close>=source.size()||
           source[match.body_open]!='{'||source[match.body_close]!='}')return {};
        definitions.push_back({match.body_open,match.body_close,i});
    }
    std::ranges::sort(definitions,{},&Definition::begin);
    for(std::size_t i=1;i<definitions.size();++i)
        if(definitions[i-1].end>=definitions[i].begin)return {};

    // The helper's namespace uses the caller's private nonce; placing it ahead
    // of the learner source keeps any later using declaration from changing the
    // destination. A newline starts each record even after intervening stderr
    // text. Flush promptly for short-lived programs.
    const auto probe_namespace="lgaed_reference_probe_"+std::string(nonce);
    CppReadReferenceUsagePlan plan;
    plan.source="#include <cstdio>\nnamespace "+probe_namespace+
        " { inline void record(unsigned i) { ::std::fprintf(stderr, \"\\n"+
        trace_prefix(nonce)+"%u\\n\",i); ::std::fflush(stderr); } }\n";
    std::size_t cursor=0;
    for(const auto& def:definitions) {
        plan.source.append(source.substr(cursor,def.begin+1-cursor));
        plan.source+="\n::"+probe_namespace+"::record("+std::to_string(def.index)+"u);\n";
        const bool force=mode!=CppReadReferenceUsageMode::ordinary&&def.index==function_index;
        if(force) {
            // Preserve early returns, local variables and nested control flow by
            // running the whole original body in a lambda with the same return
            // type and reference capture. No names of learner parameters matter.
            const bool force_int=mode==CppReadReferenceUsageMode::force_count;
            plan.source+=force_int?"(void)([&]() -> int {\n":"(void)([&]() -> bool {\n";
            plan.source.append(source.substr(def.begin+1,def.end-def.begin-1));
            plan.source+="\n})();\nreturn ";
            plan.source+=force_int?std::to_string(forced_value):
                mode==CppReadReferenceUsageMode::force_comparison_true?"true":"false";
            plan.source+=";\n";
        } else {
            plan.source.append(source.substr(def.begin+1,def.end-def.begin-1));
        }
        cursor=def.end;
    }
    plan.source.append(source.substr(cursor));
    return plan;
}

// Only authenticated-format marker records are read from stderr. Additional
// learner diagnostic text is not confused with a record. The complete sequence
// (including repeated or out-of-order entries) must agree with the contract.
inline bool validate_cpp_read_reference_usage_trace(
        std::string_view stderr_text,std::string_view nonce,
        const std::vector<std::size_t>& expected_indices) {
    using namespace cpp_read_reference_usage_detail;
    if(!valid_nonce(nonce))return false;
    const auto prefix=trace_prefix(nonce);
    std::size_t matched=0;
    while(!stderr_text.empty()) {
        const auto end=stderr_text.find('\n');
        auto line=stderr_text.substr(0,end);
        if(!line.empty()&&line.back()=='\r')line.remove_suffix(1);
        if(line.starts_with(prefix)) {
            const auto number=line.substr(prefix.size());
            std::size_t index=0;
            const auto converted=std::from_chars(number.data(),number.data()+number.size(),index);
            if(end==std::string_view::npos||number.empty()||converted.ec!=std::errc{}||
               converted.ptr!=number.data()+number.size()||
               number!=std::to_string(index)||matched>=expected_indices.size()||
               index!=expected_indices[matched++])return false;
        }
        if(end==std::string_view::npos)break;
        stderr_text.remove_prefix(end+1);
    }
    return matched==expected_indices.size();
}

} // namespace lgaed::curriculum
