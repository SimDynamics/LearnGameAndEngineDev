#pragma once
#include "core/cpp_plan_semantics.hpp"
#include "core/cpp_plan_source.hpp"
#include <algorithm>

namespace lgaed::curriculum::cpp_plan {

inline bool watches_vectors(const CppProcedurePlan& plan){
    return std::ranges::any_of(plan.functions,[](const auto& fn){return !fn.preserve_vectors.empty();});
}

// After enter() has verified the actual arguments, bind by the identity of
// the vector object, not by its element buffer, a variable name or contents.
// Assessor-created execution cuts and changed constants are not observations
// of the original vector's preservation.
inline std::string watch_vectors(const CppPlanFunction& fn,const Site& site,
                                 const std::string& scope,const std::string& id){
    if(fn.preserve_vectors.empty())return {};
    std::string code="if(!"+scope+"isolating&&!"+scope+"replay&&!"+scope+"varying_constant&&!"+scope+"root){\n";
    for(const auto index:fn.preserve_vectors){
        const auto& argument=site.parameters.at(static_cast<std::size_t>(index)).name;
        code+=scope+"preserve_vector("+argument+","+id+");\n";
    }
    return code+"}\n";
}

// The semantic provider supplies complete local declaration statements
// directly inside compound statements. Their guards are created after the
// declaration and destroyed before the objects on every ordinary scope exit,
// including return, break, continue and unwinding through a nested scope.
inline void vector_guard_edits(const SemanticUnit& unit,std::size_t first,std::size_t last,
                               const std::string& nonce,std::vector<Edit>& edits){
    const auto scope="::"+nonce+"_plan::";
    for(const auto& [offset,names]:unit.vector_owners){
        if(offset<=first||offset>=last)continue;
        std::string suffix;
        std::size_t ordinal=0;
        for(const auto& name:names){
            if(name.empty()||!std::ranges::all_of(name,[](unsigned char c){
                return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||
                       c=='_'||c=='$'||c>=128;
            }))continue;
            const auto guard=nonce+"_owner_"+std::to_string(offset)+"_"+std::to_string(ordinal++);
            suffix+=" [[maybe_unused]] auto "+guard+"="+scope+"vector_owner<decltype("+name+")>("+name+");";
        }
        // Replace the semicolon itself. For adjacent statements like
        // "v;for(...)" this keeps the guard outside any loop wrapper
        // whose opening insertion is at the next token's first byte.
        if(!suffix.empty())edits.push_back({offset-1,offset,";"+suffix});
    }
}

} // namespace lgaed::curriculum::cpp_plan
