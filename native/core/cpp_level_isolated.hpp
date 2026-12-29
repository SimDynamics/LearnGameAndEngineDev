#pragma once

#include "core/cpp_reference_contract.hpp"

namespace lgaed::curriculum::cpp_level_flow_detail {

// Exercise the unmodified functions without main, including for activities
// whose public example has no input. An absent role is never called.
inline std::string isolated(const CppReferenceCheck& spec,
        const std::vector<CppFunctionSignatureMatch>& matches) {
    const auto function=[&](std::string_view role)->std::string {
        for(std::size_t i=0;i<spec.operations.size();++i)
            if(spec.operations[i]==role)return "::"+matches.at(i).name;
        return "nullptr";
    };
    std::string driver="constexpr int lower="+std::to_string(spec.floor)+
        ", upper="+std::to_string(spec.ceiling)+";\nconstexpr unsigned capacity="+
        std::to_string(spec.max_count)+";\nconstexpr bool by_role="+
        (spec.placement=="byRole"?"true":"false")+";\n";
    driver+=R"cpp(
using V=std::vector<int>;
template<class F> constexpr bool present=!std::is_same_v<F,decltype(nullptr)>;
template<class F,class R> constexpr bool query=
    std::is_convertible_v<F,R(*)(const V&)>||
    (by_role&&(std::is_convertible_v<F,R(*)(V)>||std::is_convertible_v<F,R(*)(V&)>));
int limited(int n){return n<lower?lower:n>upper?upper:n;}

template<class Validate,class Clamp,class Adjust,class Count>
const char* levels(Validate validate,Clamp clamp,Adjust adjust,Count count) {
    if constexpr(present<Clamp>){
        if constexpr(!std::is_convertible_v<Clamp,int(*)(int)>)return "LEVEL_CLAMP";
        else for(int n=low;n<=high;++n)if(clamp(n)!=limited(n))return "LEVEL_CLAMP";
    }
    const auto check=[&](const V& input)->const char*{
        bool valid=input.size()<=capacity;
        for(int n:input)valid=valid&&low<=n&&n<=high;
        V data=input;
        if constexpr(present<Validate>){
            if constexpr(!query<Validate,bool>)return "LEVEL_VALIDATE";
            else {
                const bool answer=validate(data);
                if(data!=input)return "LEVEL_MUTATE";
                if(answer!=valid)return "LEVEL_VALIDATE";
            }
        }
        if(!valid)return nullptr;
        if constexpr(present<Adjust>){
            if constexpr(!std::is_invocable_v<Adjust,V&>||
                (!by_role&&!std::is_convertible_v<Adjust,void(*)(V&)>))return "LEVEL_ADJUST";
            else {
                V expected=input;
                for(int& n:expected)n=limited(n);
                adjust(data);
                if(data!=expected)return "LEVEL_ADJUST";
                if constexpr(present<Count>){
                    if constexpr(!std::is_invocable_v<Count,V&>)return "LEVEL_COUNT";
                    else {
                        using R=std::invoke_result_t<Count,V&>;
                        if constexpr(!query<Count,R>||!std::is_integral_v<R>||
                            std::is_same_v<R,bool>||(!by_role&&!std::is_same_v<R,int>))return "LEVEL_COUNT";
                        else {
                            unsigned total=0;
                            for(int n:expected)if(n==upper)++total;
                            const auto answer=count(data);
                            if(data!=expected)return "LEVEL_MUTATE";
                            if(static_cast<unsigned long long>(answer)!=total)return "LEVEL_COUNT";
                        }
                    }
                }
            }
        }
        return nullptr;
    };
    if constexpr(present<Validate>||present<Adjust>){
        for(int n=low-1;n<=high+1;++n)
            if(const auto error=check(V{n}))return error;
        for(unsigned size=0;size<=capacity+1;++size){
            if(const auto error=check(V(size,upper)))return error;
            if(const auto error=check(V(size,lower)))return error;
            V data(size);
            const int pattern[]={high,low,upper-1,upper,high,lower};
            for(unsigned i=0;i<size;++i)data[i]=pattern[i%6];
            if(const auto error=check(data))return error;
            if constexpr(present<Validate>){
                for(unsigned i=0;i<size;++i){
                    const int saved=data[i];
                    for(int invalid:{low-1,high+1}){
                        data[i]=invalid;
                        if(const auto error=check(data))return error;
                    }
                    data[i]=saved;
                }
            }
        }
    }
    return "OK";
}
)cpp";
    driver+="const char* test(){return levels("+function("validateLevels")+","+function("clampLevel")+
        ","+function("adjustLevels")+","+function("countCeiling")+");}\n";
    return driver;
}
} // namespace lgaed::curriculum::cpp_level_flow_detail
