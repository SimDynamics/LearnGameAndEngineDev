#pragma once
#include "core/cpp_plan_source.hpp"
#include <algorithm>
#include <map>
#include <string>

namespace lgaed::curriculum::cpp_plan {

// Append after the client trials. These calls must neither satisfy a missing
// edge of main nor consume a recorded argument, variation or recursion row.
// The generated dispatcher owns fresh arguments, even for reference types.
inline void append_function_cases(const CppProcedurePlan& plan,const Program& program,
        const std::string& ns,const std::map<std::string,std::string>& ids,
        std::map<std::string,std::string>& suffix,std::string& forwards,std::string& driver){
    if(std::ranges::none_of(plan.functions,[](const auto& fn){return !fn.function_cases.empty();}))return;
    driver+=R"CPP(
const auto check_function=[](int fn,auto invoke,auto expected,auto... supplied){
    reset();
    ::std::istringstream blank;
    const auto previous_input=::std::cin.rdbuf(blank.rdbuf());
    const auto initial_budget=budget;
    isolating=true;
    try{
        // A runtime call also enters the observer for a constexpr definition.
        auto observed=invoke(supplied...);
        if(depth||active||current||budget==initial_budget)fail("INCOMPLETE",fn);
        if(observed!=expected){
            if constexpr(::std::is_same_v<decltype(observed),bool>)
                fail(observed?"FUNCTION_ACCEPTED":"FUNCTION_REJECTED",fn);
            else fail("FUNCTION_RESULT",fn);
        }
    }catch(...){fail("INCOMPLETE",fn);}
    isolating=false;
    ::std::cin.rdbuf(previous_input);
};
)CPP";
    const auto scalar=[](int value,bool boolean)->std::string{
        if(boolean)return value?"true":"false";
        return std::to_string(value);
    };
    for(const auto& fn:plan.functions){
        if(fn.function_cases.empty())continue;
        const auto& id=ids.at(fn.name);
        const auto target="function_trial_"+id;
        std::string params,args;
        for(std::size_t i=0;i<fn.parameters.size();++i){
            if(i){params+=",";args+=",";}
            const auto& type=fn.parameters[i];
            const auto name="a"+std::to_string(i);
            params+=type=="constIntVectorRef"?"Args& ":type=="boolValue"?"bool ":"int ";
            params+=name;
            args+=name;
        }

        // Define the bridge beside the resolved function, including functions
        // with internal linkage. Only the bridge is visible to the driver.
        const auto decl=fn.return_type+" "+target+"("+params+")";
        forwards+=decl+";\n";
        auto& body=suffix[program.locations.at(fn.name)];
        body+="\nnamespace "+ns+" {\n"+decl+"{\n";
        for(const int index:fn.preserve_vectors){
            const auto pos=std::to_string(index);
            body+="VectorOwner guard"+pos+"{a"+pos+"};preserve_vector(a"+pos+","+id+");\n";
        }
        body+="return (::"+fn.name+")("+args+");\n}}\n";

        for(const auto& test:fn.function_cases){
            driver+="check_function("+id+","+target+","+scalar(test.returns.value(),fn.return_type=="bool");
            for(std::size_t i=0;i<fn.parameters.size();++i){
                driver+=",";
                const auto& type=fn.parameters[i];
                if(type=="constIntVectorRef")driver+="Args{"+arguments(test.vectors.at(i))+"}";
                else driver+=scalar(test.arguments.at(i),type=="boolValue");
            }
            driver+=");\n";
        }
    }
}

} // namespace lgaed::curriculum::cpp_plan
