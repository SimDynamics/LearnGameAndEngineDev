#pragma once
#include "cpp_function_signature_check.hpp"
#include "cpp_procedure_contract.hpp"
#include "cpp_procedure_plan.hpp"
#include <set>
#include <tuple>
#include <charconv>
#include <cmath>

namespace lgaed::curriculum {
struct CppReferenceCase {
    std::string standard_input, mode;
    std::vector<std::string> expected_outputs;
    std::size_t function_index=0;
    int forced_value=0;
    std::vector<std::size_t> expected_calls;
    std::vector<std::string> expected_areas;
    std::optional<int> initial_destination;
    bool operator==(const CppReferenceCase&) const = default;
};
struct CppReferenceCheck {
    std::string kind;
    std::vector<CppFunctionSignatureRequirement> signatures;
    std::vector<CppReferenceCase> cases;
    std::vector<std::vector<std::size_t>> argument_sources;
    std::vector<std::string> guarded_operations;
    std::vector<std::string> operations;
    int minimum=0,maximum=0;
    std::vector<std::string> forms;
    std::string placement;
    int max_count=0,revision=0;
    std::string digit_order;
    std::vector<std::string> input_names;
    int floor=0,ceiling=0;
    std::string preserve,template_source;
    CppProcedurePlan procedure;
    bool operator==(const CppReferenceCheck&) const = default;
};
inline bool cpp_reference_case_text(std::string_view s) {
    return s.size()<=4096&&s.find('\0')==s.npos;
}
inline bool cpp_sqrt_kind(std::string_view kind) {
    return kind=="sqrtSequence"||kind=="sqrtApproximation"||kind=="sqrtReport";
}
inline bool cpp_conversion_kind(std::string_view kind) {
    return kind=="conversionSequence"||kind=="conversionSingle"||kind=="conversionReport";
}
inline bool cpp_numeric_reference_kind(std::string_view kind) {return cpp_sqrt_kind(kind)||cpp_conversion_kind(kind);}
inline std::optional<double> cpp_sqrt_area(std::string_view text) {
    double v{};
    if(text.empty()||text.size()>40)return {};
    const auto r=std::from_chars(text.data(),text.data()+text.size(),v);
    if(r.ec!=std::errc{}||r.ptr!=text.data()+text.size()||!std::isfinite(v))return {};
    return v;
}
inline bool cpp_numeric_contract_valid(const CppReferenceCheck& spec) {
    const bool conversion=cpp_conversion_kind(spec.kind);
    const bool report=spec.kind=="sqrtReport"||spec.kind=="conversionReport";
    if(spec.signatures.size()!=1||!cpp_procedure_identifier(spec.signatures[0].name)||
        spec.signatures[0].name=="main"||spec.signatures[0].return_type!="bool"||
        spec.signatures[0].parameters!=std::vector<std::string>{"doubleValue",conversion?"intRef":"doubleRef"}||
        spec.cases.empty()||spec.cases.size()>12||!spec.argument_sources.empty()||!spec.guarded_operations.empty())return false;
    std::set<std::tuple<std::string,std::string,int>> unique;
    std::set<std::string> modes;
    for(const auto& c:spec.cases) {
        if(!cpp_reference_case_text(c.standard_input)||c.expected_outputs.empty()||c.expected_outputs.size()>4||
            c.function_index!=0||c.expected_areas.size()>8||c.expected_calls!=std::vector<std::size_t>(c.expected_areas.size(),0)||
            !unique.emplace(c.standard_input,c.mode,c.forced_value).second)return false;
        if(conversion!=c.initial_destination.has_value())return false;
        if(c.initial_destination&&(*c.initial_destination<-1000000||*c.initial_destination>1000000))return false;
        if(spec.kind=="conversionSequence"&&(c.expected_areas.size()<2||!c.standard_input.empty()))return false;
        if(spec.kind=="conversionSingle"&&c.expected_areas.size()!=1)return false;
        if(spec.kind=="sqrtSequence"&&c.expected_areas.size()!=3)return false;
        if(spec.kind=="sqrtApproximation"&&c.expected_areas.size()!=1)return false;
        if(!conversion&&!report&&!c.standard_input.empty())return false;
        bool accepted=false;
        for(const auto& area:c.expected_areas) {
            const auto x=cpp_sqrt_area(area);if(!x)return false;
            accepted|=conversion?(*x>=-100&&*x<=100&&std::trunc(*x)==*x):(*x>=0&&*x<=100);
        }
        std::set<std::string> seen;
        for(const auto& out:c.expected_outputs) {
            if(!cpp_reference_case_text(out)||!seen.insert(out).second)return false;
        }
        if(c.mode=="ordinary"||c.mode=="forceRejected") {
            if(c.forced_value!=0||(c.mode=="forceRejected"&&!accepted))return false;
        } else if(c.mode=="forceLength"&&!conversion) {
            if(!accepted||c.forced_value<0||c.forced_value>10)return false;
        } else if(c.mode=="forceInteger"&&conversion) {
            if(!accepted||c.forced_value<-100||c.forced_value>100)return false;
        } else if(c.mode=="forceComparisonFalse") {
            if(!report||c.forced_value!=0)return false;
        } else return false;
        if(c.mode!="ordinary"&&std::ranges::none_of(spec.cases,[&](const auto& w){
            return w.mode=="ordinary"&&w.standard_input==c.standard_input&&w.expected_areas==c.expected_areas&&w.initial_destination==c.initial_destination;
        }))return false;
        modes.insert(c.mode);
    }
    return modes.contains("ordinary")&&modes.contains("forceRejected")&&modes.contains(conversion?"forceInteger":"forceLength")&&
        (!report||modes.contains("forceComparisonFalse"));
}
inline bool cpp_sqrt_contract_valid(const CppReferenceCheck& spec) {return cpp_sqrt_kind(spec.kind)&&cpp_numeric_contract_valid(spec);}
// Each declared step must be observable. A witness changes just one result
// on the same input, so printing a precomputed report cannot prove its use.
inline bool cpp_operation_contract_valid(const CppReferenceCheck& spec) {
    if(spec.kind!="operationSequence"||spec.minimum>=spec.maximum||
       spec.minimum < -1000000||spec.maximum>1000000||spec.cases.empty()||spec.cases.size()>12||
       !spec.argument_sources.empty()||!spec.guarded_operations.empty())return false;
    const auto has=[&](std::string_view op){
        return std::ranges::find(spec.operations,op)!=spec.operations.end();
    };
    const bool writes=has("writeOnSuccess"),lookup=has("lookupOnSuccess");
    const bool same=has("sameDestination"),compare=has("compareOriginal");
    std::vector<std::string> steps;
    if(writes)steps={"finite","closedInterval"};
    if(has("round"))steps.emplace_back("round");
    steps.emplace_back("toInt");
    if(writes)steps.emplace_back("writeOnSuccess");
    if(writes&&same)steps.emplace_back("sameDestination");
    if(writes&&lookup)steps.insert(steps.end(),{"lookupOnSuccess","appendUnique"});
    if(writes&&compare)steps.emplace_back("compareOriginal");
    if(steps!=spec.operations||spec.signatures.size()!=std::size_t(writes)+std::size_t(lookup))return false;
    std::set<std::string> names;
    for(std::size_t i=0;i<spec.signatures.size();++i){
        const auto& sig=spec.signatures[i];
        const std::vector<std::string> parameters=i==0?std::vector<std::string>{"doubleValue","intRef"}:
            std::vector<std::string>{"constIntVectorRef","intValue"};
        if(!cpp_procedure_identifier(sig.name)||sig.name=="main"||!names.insert(sig.name).second||
           sig.return_type!="bool"||sig.parameters!=parameters)return false;
    }
    std::set<std::string> required{"ordinary","forceInteger"};
    if(writes)required.insert("forceRejected");
    if(lookup)required.insert("forceLookup");
    if(compare)required.insert("forceComparisonFalse");
    std::set<std::string> observed;
    std::set<std::pair<std::string,std::string>> unique;
    for(const auto& c:spec.cases){
        if(!cpp_reference_case_text(c.standard_input)||c.expected_outputs.empty()||c.expected_outputs.size()>4||
           !required.contains(c.mode)||!unique.emplace(c.standard_input,c.mode).second||
           !c.expected_calls.empty()||c.function_index||c.expected_areas.size()>32||
           (!writes&&(c.expected_areas.size()!=1||c.initial_destination))||
           (same&&(!c.initial_destination||c.expected_areas.size()<2))||
           (c.initial_destination&&(*c.initial_destination < -1000000||*c.initial_destination>1000000)))return false;
        std::set<std::string> outputs;
        for(const auto& output:c.expected_outputs)
            if(!cpp_reference_case_text(output)||!outputs.insert(output).second)return false;
        std::optional<int> first;
        for(const auto& value:c.expected_areas){
            const auto x=cpp_sqrt_area(value);
            if(!x)return false;
            if(*x>=spec.minimum&&*x<=spec.maximum){
                if(!first)first=static_cast<int>(has("round")?std::round(*x):*x);
            }else if(!writes)return false;
        }
        if(c.mode=="forceInteger"){
            if(!first||c.forced_value==*first||c.forced_value<spec.minimum||c.forced_value>spec.maximum)return false;
        }else if(c.forced_value||((c.mode=="forceRejected"||c.mode=="forceLookup")&&!first))return false;
        if(c.mode!="ordinary"&&std::ranges::none_of(spec.cases,[&](const auto& base){
            return base.mode=="ordinary"&&base.standard_input==c.standard_input&&
                base.expected_areas==c.expected_areas&&base.initial_destination==c.initial_destination;
        }))return false;
        observed.insert(c.mode);
    }
    return observed==required;
}
inline bool cpp_digit_flow(const CppReferenceCheck& spec) {
    return spec.kind=="functionFlow"&&spec.operations.size()==2&&spec.operations[0]=="appendDigit"&&
        (spec.operations[1]=="add"||spec.operations[1]=="subtract");
}
inline bool cpp_level_flow(const CppReferenceCheck& spec) {
    if(spec.kind!="functionFlow")return false;
    const auto& ops=spec.operations;
    return (ops.size()==1&&(ops[0]=="validateLevels"||ops[0]=="clampLevel"))||
        (ops.size()==2&&ops[0]=="clampLevel"&&ops[1]=="adjustLevels")||
        (ops.size()==4&&ops[0]=="validateLevels"&&ops[1]=="clampLevel"&&
         ops[2]=="adjustLevels"&&ops[3]=="countCeiling");
}

// A fixed program has no stdin. Otherwise the authored values must describe
// exactly the scalar or the count followed by the original (unadjusted) vector.
inline bool cpp_level_input_matches(std::string_view input,const std::vector<int>& values,bool scalar) {
    if(input.empty())return true;
    constexpr std::string_view spaces=" \t\n\r\f\v";
    const auto consume=[&](int expected) {
        const auto first=input.find_first_not_of(spaces);
        if(first==input.npos)return false;
        input.remove_prefix(first);
        if(input.front()=='+'){
            input.remove_prefix(1);
            if(input.empty()||input.front()=='-')return false;
        }
        int value{};
        const auto [end,error]=std::from_chars(input.data(),input.data()+input.size(),value);
        if(error!=std::errc{}||value!=expected)return false;
        input.remove_prefix(static_cast<std::size_t>(end-input.data()));
        return input.empty()||spaces.find(input.front())!=spaces.npos;
    };
    if(!scalar&&!consume(static_cast<int>(values.size())))return false;
    for(int v:values)if(!consume(v))return false;
    return input.find_first_not_of(spaces)==input.npos;
}

inline bool cpp_level_contract_valid(const CppReferenceCheck& spec) {
    const auto& ops=spec.operations;
    if(!cpp_level_flow(spec)||spec.revision<1||spec.revision>1000000||
       spec.signatures.size()!=ops.size()||spec.forms.size()!=ops.size()||
       !spec.argument_sources.empty()||!spec.guarded_operations.empty()||
       spec.cases.empty()||spec.cases.size()>12)return false;
    const bool full=ops.size()==4,scalar=ops.size()==1&&ops.front()=="clampLevel";
    const bool validates=ops.front()=="validateLevels",adjusts=ops.size()>=2;
    const bool by_role=spec.placement=="byRole";
    if(spec.minimum < -100||spec.maximum>100||spec.floor<spec.minimum||spec.floor>=spec.ceiling||
       spec.ceiling>spec.maximum||spec.max_count<1||spec.max_count>32||
       !spec.digit_order.empty()||!spec.input_names.empty()||
       (by_role?(!full||spec.preserve!="none"):spec.placement!="beforeMain"))return false;
    if(spec.preserve!="none"&&spec.preserve!="program"&&
       !(spec.preserve=="definitions"&&validates)&&
       !(spec.preserve=="rangeBinding"&&ops.size()==2))return false;
    if((spec.preserve=="none")!=spec.template_source.empty()||
       spec.template_source.find('\0')!=std::string::npos)return false;
    std::set<std::string> names;
    for(std::size_t i=0;i<ops.size();++i){
        const auto& fn=spec.signatures[i];
        const auto result=ops[i]=="validateLevels"?"bool":ops[i]=="adjustLevels"?"void":"int";
        const auto arg=ops[i]=="clampLevel"?"intValue":ops[i]=="adjustLevels"?"intVectorRef":"constIntVectorRef";
        if(spec.forms[i]!="explicit"||!cpp_procedure_identifier(fn.name)||fn.name=="main"||
           (by_role&&fn.name!=ops[i])||!names.insert(fn.name).second||fn.return_type!=result||
           fn.parameters.size()!=1||fn.parameters.front()!=arg)return false;
    }
    std::set<std::pair<std::string,std::string>> seen;
    bool accepted=false,rejected=false,force_rejected=false,force_element=false,force_result=false;
    for(const auto& c:spec.cases){
        if(!cpp_reference_case_text(c.standard_input)||c.standard_input.empty()!=spec.cases.front().standard_input.empty()||
           c.expected_outputs.empty()||c.expected_outputs.size()>4||c.initial_destination||!c.expected_calls.empty()||
           !seen.emplace(c.standard_input,c.mode).second||c.expected_areas.size()>33||
           (scalar&&c.expected_areas.size()!=1)||c.function_index!=(c.mode=="forceResult"&&full?3u:0u))return false;
        std::set<std::string> outputs;
        for(const auto& out:c.expected_outputs)if(!cpp_reference_case_text(out)||!outputs.insert(out).second)return false;
        std::vector<int> values;
        bool valid=c.expected_areas.size()<=static_cast<std::size_t>(spec.max_count);
        for(const auto& token:c.expected_areas){
            int v{};
            const auto [end,error]=std::from_chars(token.data(),token.data()+token.size(),v);
            if(error!=std::errc{}||end!=token.data()+token.size()||v < -1000000||v>1000000)return false;
            valid=valid&&v>=spec.minimum&&v<=spec.maximum;
            values.push_back(v);
        }
        if((!valid&&!validates)||!cpp_level_input_matches(c.standard_input,values,scalar))return false;
        if(c.mode=="ordinary"){
            if(c.forced_value)return false;
            accepted|=valid;
            rejected|=!valid;
            continue;
        }
        if(!valid||values.empty()||std::ranges::none_of(spec.cases,[&](const auto& base){
            return base.mode=="ordinary"&&base.standard_input==c.standard_input&&base.expected_areas==c.expected_areas;
        }))return false;
        const auto first=std::clamp(values.front(),spec.floor,spec.ceiling);
        if(c.mode=="forceRejected"){
            if(!validates||c.forced_value)return false;
            force_rejected=true;
        }else if(c.mode=="forceElement"){
            if(!adjusts||c.forced_value<spec.floor||c.forced_value>spec.ceiling||c.forced_value==first)return false;
            force_element=true;
        }else if(c.mode=="forceResult"){
            if((!scalar&&!full)||c.forced_value < -100||c.forced_value>100)return false;
            const auto result=scalar?first:std::ranges::count_if(values,[&](int v){return v>=spec.ceiling;});
            if(c.forced_value==result)return false;
            force_result=true;
        }else return false;
    }
    return accepted&&(!validates||force_rejected||(!full&&rejected))&&
        (!adjusts||force_element)&&(!(full||scalar)||force_result);
}
// Values always describe the original operands. Only the side effect and
// the order of the two recorded returns follow digit_order.
inline bool cpp_digit_witness_valid(const CppReferenceCheck& spec,const CppReferenceCase& c,int left,int right) {
    if(!c.expected_calls.empty()||c.function_index!=(c.mode=="forceResult"?1u:0u)||
       c.forced_value<0||c.forced_value>999)return false;
    if(!c.standard_input.empty()){
        constexpr std::string_view spaces=" \t\n\r\f\v";
        const std::string_view input=c.standard_input;
        const auto a=input.find_first_not_of(spaces);
        if(a==input.npos||input[a]!='0'+left)return false;
        const auto b=input.find_first_not_of(spaces,a+1);
        if(b==input.npos||b==a+1||input[b]!='0'+right||input.find_first_not_of(spaces,b+1)!=input.npos)return false;
    }
    if(c.mode=="ordinary")return c.forced_value==0;
    if(c.mode=="forceFirst"||c.mode=="forceSecond")
        return c.forced_value<=9&&c.forced_value!=left&&c.forced_value!=right;
    if(c.mode=="forceMark")return c.forced_value!=(spec.digit_order=="leftFirst"?10*left+right:10*right+left);
    return c.mode=="forceResult"&&c.forced_value!=(spec.operations[1]=="add"?left+right:left-right);
}
// Roles describe the observations, not names in the student's code.
inline bool cpp_flow_contract_valid(const CppReferenceCheck& spec) {
    if(cpp_level_flow(spec))return cpp_level_contract_valid(spec);
    const auto& ops=spec.operations;
    const bool pipeline=ops==std::vector<std::string>{"validateRange","filterGreater","sum"};
    const bool digits=cpp_digit_flow(spec);
    if(spec.kind!="functionFlow"||spec.revision<1||spec.revision>1000000||
       ops.empty()||ops.size()>3||spec.signatures.size()!=ops.size()||spec.forms.size()!=ops.size()||
       (spec.placement!="beforeMain"&&spec.placement!="prototypeBeforeMain")||
       !spec.argument_sources.empty()||!spec.guarded_operations.empty()||
       spec.minimum < -10000||spec.minimum>=spec.maximum||spec.maximum>10000||
       (pipeline?(spec.max_count<1||spec.max_count>32||spec.minimum<0):spec.max_count!=0)||
       spec.cases.empty()||spec.cases.size()>12)return false;
    std::set<std::string> roles,names;
    std::set<std::pair<std::string,std::size_t>> mandatory;
    const bool reads_digits=digits&&!spec.cases.front().standard_input.empty();
    if(digits){
        if(spec.minimum<0||spec.maximum>9||spec.placement!="beforeMain"||
           (spec.digit_order!="leftFirst"&&spec.digit_order!="rightFirst")||
           (!spec.input_names.empty()&&(!reads_digits||spec.input_names.size()!=2)))return false;
        for(const auto& name:spec.input_names)
            if(!cpp_procedure_identifier(name)||name=="main"||!names.insert(name).second)return false;
        mandatory={{"forceFirst",0},{"forceSecond",0},{"forceMark",0},{"forceResult",1}};
    }else if(!spec.digit_order.empty()||!spec.input_names.empty())return false;
    for(std::size_t i=0;i<ops.size();++i){
        const auto& fn=spec.signatures[i];
        if(!roles.insert(ops[i]).second||!cpp_procedure_identifier(fn.name)||fn.name=="main"||
           !names.insert(fn.name).second)return false;
        if(digits){
            if(spec.forms[i]!="explicit"||fn.return_type!="int"||
               fn.parameters!=std::vector<std::string>{i==0?"intRef":"intValue","intValue"})return false;
            continue;
        }
        if((!pipeline&&ops[i]!="mean"&&ops[i]!="maximum")||
           (spec.forms[i]!="trailing"&&(spec.forms[i]!="deduced"||spec.placement!="beforeMain")))return false;
        const auto type=ops[i]=="mean"?"double":ops[i]=="validateRange"?"bool":ops[i]=="filterGreater"?"intVector":"int";
        std::vector<std::string> args{pipeline?"constIntVectorRef":"intValue"};
        if(ops[i]!="sum")args.emplace_back("intValue");
        if(fn.return_type!=type||fn.parameters!=args)return false;
        if(!pipeline||ops[i]=="sum")mandatory.emplace("forceResult",i);
    }
    if(pipeline){
        mandatory.emplace("forceRejected",0);
        mandatory.emplace("forceSelection",0);
        mandatory.emplace("forceOriginalSize",0);
    }
    std::set<std::tuple<std::string,std::string,std::size_t>> seen;
    bool ordinary=false,equal_digits=false,distinct_digits=false;
    for(const auto& c:spec.cases){
        if(!cpp_reference_case_text(c.standard_input)||c.expected_outputs.empty()||c.expected_outputs.size()>4||
           !seen.emplace(c.standard_input,c.mode,c.function_index).second||c.initial_destination.has_value()!=pipeline||
           c.function_index>=ops.size()||c.expected_areas.size()>33||(!pipeline&&c.expected_areas.size()!=2))return false;
        std::set<std::string> outputs;
        for(const auto& out:c.expected_outputs)if(!cpp_reference_case_text(out)||!outputs.insert(out).second)return false;
        bool valid=!pipeline||(c.expected_areas.size()<=static_cast<std::size_t>(spec.max_count)&&
            *c.initial_destination>=spec.minimum&&*c.initial_destination<=spec.maximum);
        std::vector<int> values;
        for(const auto& token:c.expected_areas){
            int value{};
            const auto parsed=std::from_chars(token.data(),token.data()+token.size(),value);
            if(parsed.ec!=std::errc{}||parsed.ptr!=token.data()+token.size()||value < -1000000||value>1000000)return false;
            valid=valid&&value>=spec.minimum&&value<=spec.maximum;
            values.push_back(value);
        }
        if(!pipeline&&!valid)return false;
        if(c.mode=="ordinary")ordinary=true;
        else{
            if(!valid||std::ranges::none_of(spec.cases,[&](const auto& base){
                return base.mode=="ordinary"&&base.standard_input==c.standard_input&&
                    base.expected_areas==c.expected_areas&&base.initial_destination==c.initial_destination;
            }))return false;
            mandatory.erase({c.mode,c.function_index});
        }
        if(digits){
            if(c.standard_input.empty()!=spec.cases.front().standard_input.empty()||
               !cpp_digit_witness_valid(spec,c,values[0],values[1]))return false;
            if(c.mode=="ordinary"){
                equal_digits|=values[0]==values[1];
                distinct_digits|=values[0]!=values[1];
            }
            continue;
        }
        if(c.mode=="forceResult"){
            if((pipeline&&c.function_index!=2)||c.forced_value < -1000000||c.forced_value>1000000)return false;
            double expected=0;
            if(pipeline){for(int v:values)if(v>*c.initial_destination)expected+=v;}
            else expected=ops[c.function_index]=="mean"?(values[0]+values[1])/2.0:std::max(values[0],values[1]);
            if(expected==c.forced_value)return false;
        }else if(c.mode=="forceOriginalSize"){
            if(!pipeline||c.function_index||c.forced_value<0||c.forced_value>1000||
               c.forced_value==static_cast<int>(values.size()))return false;
        }else if(c.function_index||c.forced_value)return false;
        if(c.mode=="forceSelection"){
            if(!pipeline||c.expected_calls.empty()||c.expected_calls.size()>32)return false;
            std::vector<std::size_t> selected;
            for(int v:values)if(v>*c.initial_destination)selected.push_back(static_cast<std::size_t>(v));
            if(c.expected_calls.size()==selected.size()||std::ranges::any_of(c.expected_calls,[](auto v){return v>10000;}))return false;
        }else if(!c.expected_calls.empty()||
            (c.mode!="ordinary"&&c.mode!="forceResult"&&!(pipeline&&(c.mode=="forceRejected"||c.mode=="forceOriginalSize"))))return false;
    }
    return ordinary&&mandatory.empty()&&(!digits||(distinct_digits&&(!reads_digits||equal_digits)));
}
inline bool cpp_reference_check_valid(const CppReferenceCheck& spec) {
    if(spec.kind=="procedure")return spec.revision>=1&&spec.revision<=1000000&&
        spec.signatures.empty()&&spec.cases.empty()&&spec.argument_sources.empty()&&
        spec.guarded_operations.empty()&&spec.operations.empty()&&spec.forms.empty()&&
        spec.placement.empty()&&spec.digit_order.empty()&&spec.input_names.empty()&&
        !spec.minimum&&!spec.maximum&&!spec.max_count&&!spec.floor&&!spec.ceiling&&
        cpp_plan_valid(spec.procedure,spec.preserve,spec.template_source);
    if(spec.procedure!=CppProcedurePlan{})return false;
    if((spec.floor||spec.ceiling||!spec.preserve.empty()||!spec.template_source.empty())&&!cpp_level_flow(spec))return false;
    if(spec.kind=="functionFlow")return cpp_flow_contract_valid(spec);
    if(!spec.forms.empty()||!spec.placement.empty()||spec.max_count||spec.revision||
       !spec.digit_order.empty()||!spec.input_names.empty())return false;
    if(spec.kind=="operationSequence")return cpp_operation_contract_valid(spec);
    if(!spec.operations.empty()||spec.minimum||spec.maximum)return false;
    if(cpp_numeric_reference_kind(spec.kind))return cpp_numeric_contract_valid(spec);
    if(std::ranges::any_of(spec.cases,[](const auto& c){return !c.expected_areas.empty()||c.initial_destination.has_value();}))return false;
    const bool guarded=spec.kind=="guardedUsage";
    const bool composition=spec.kind=="compositionUsage";
    const bool read=spec.kind=="readUsage"||guarded||composition;
    if(!read&&spec.kind!="vectorOriginal"&&spec.kind!="swapOnce"&&
        spec.kind!="swapAliases"&&spec.kind!="swapTwice")return false;
    if(spec.signatures.empty()||spec.signatures.size()>(composition?4:2)||spec.cases.empty()||spec.cases.size()>12)return false;
    std::set<std::string> owners;
    for(const auto& sig:spec.signatures) {
        if((!sig.name.empty()&&(!cpp_procedure_identifier(sig.name)||sig.name=="main"||
                !owners.insert(sig.name).second))||
            (sig.return_type!="bool"&&sig.return_type!="int"&&sig.return_type!="void")||
            sig.parameters.empty()||sig.parameters.size()>(guarded?4:3))return false;
        for(const auto& p:sig.parameters)
            if(p!="constStringRef"&&p!="constIntVectorRef"&&p!="intValue"&&p!="intRef"&&p!="intVectorRef")return false;
    }
    if(guarded) {
        if(spec.signatures.size()!=2||spec.signatures[0].return_type!="bool"||
            spec.argument_sources.size()!=spec.signatures.size()||spec.guarded_operations.size()>2)return false;
        std::set<std::string> ops;
        for(const auto& op:spec.guarded_operations)if((op!="/"&&op!="%")||!ops.insert(op).second)return false;
        for(std::size_t i=0;i<spec.signatures.size();++i) {
            const auto& sig=spec.signatures[i];
            if(sig.name.empty()||sig.return_type=="void"||sig.parameters.size()!=spec.argument_sources[i].size()||
                std::ranges::any_of(sig.parameters,[](const auto& p){return p!="intValue";})||
                std::ranges::any_of(spec.argument_sources[i],[](auto j){return j>=32;}))return false;
        }
    } else if(!spec.argument_sources.empty()||!spec.guarded_operations.empty())return false;
    if(composition) {
        const std::vector<std::vector<std::string>> params={{"constIntVectorRef","intValue","intValue"},
            {"constIntVectorRef","intValue"},{"intValue","intValue"},{"intValue","intValue"}};
        const std::vector<std::string> returns={"bool","int","int","void"};
        if(spec.signatures.size()!=4)return false;
        for(std::size_t i=0;i<4;++i)if(spec.signatures[i].name.empty()||
            spec.signatures[i].parameters!=params[i]||spec.signatures[i].return_type!=returns[i])return false;
    } else if(!read) {
        if(spec.signatures.size()!=1||spec.signatures[0].name.empty()||spec.signatures[0].return_type!="void")return false;
        const auto expected=spec.kind=="vectorOriginal"?std::vector<std::string>{"intVectorRef"}:
            std::vector<std::string>{"intRef","intRef"};
        if(spec.signatures[0].parameters!=expected)return false;
    } else {
        for(const auto& sig:spec.signatures)
            if(sig.return_type=="void"||std::ranges::any_of(sig.parameters,[](const auto& p){return p=="intRef"||p=="intVectorRef";}))return false;
        if(!guarded&&spec.signatures.size()==2&&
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
            } else if(c.mode=="suppressReport") {
                if(!composition||c.function_index!=3||c.forced_value!=0||c.expected_outputs!=std::vector<std::string>{""})return false;
            } else return false;
        }
        if(guarded) {
            if(c.expected_calls.empty()||c.expected_calls.front()!=0||c.expected_calls.size()>2||
                (c.expected_calls.size()==2&&c.expected_calls[1]!=1))return false;
            // Never force acceptance of an invalid precondition. Only a false
            // perturbation on an originally accepted input is permitted.
            if(c.function_index==0&&c.mode!="ordinary"&&c.mode!="forceComparisonFalse")return false;
            if(c.function_index==0&&c.mode=="forceComparisonFalse"&&c.expected_calls.size()!=1)return false;
        }
        if(composition) {
            if(c.expected_calls!=std::vector<std::size_t>{0}&&c.expected_calls!=std::vector<std::size_t>{0,1,2,3})return false;
            if(c.function_index==0&&c.mode!="ordinary"&&(c.mode!="forceComparisonFalse"||c.expected_calls.size()!=1))return false;
            if(c.function_index>0&&(c.expected_calls.size()!=4||
                (c.function_index==3?c.mode!="suppressReport":c.mode!="forceCount")))return false;
        }
        if(read) {
            if(c.expected_calls.empty())return false;
        } else if(!c.expected_calls.empty())return false;
    }
    if(guarded) {
        bool gate_probe=false, result_probe=false;
        for(const auto& c:spec.cases)if(c.mode!="ordinary") {
            const auto original=std::ranges::find_if(spec.cases,[&](const auto& w) {
                return w.mode=="ordinary"&&w.standard_input==c.standard_input&&w.expected_calls==std::vector<std::size_t>{0,1};
            });
            if(original==spec.cases.end())return false;
            if(c.function_index==0)gate_probe=true;
            else if(c.expected_calls==std::vector<std::size_t>{0,1})result_probe=true;
            else return false;
        }
        if(!gate_probe||!result_probe)return false;
    }
    if(composition) {
        std::set<std::size_t> forced;
        bool rejected=false;
        for(const auto& c:spec.cases) {
            if(c.mode=="ordinary"&&c.expected_calls.size()==1)rejected=true;
            if(c.mode=="ordinary")continue;
            if(std::ranges::none_of(spec.cases,[&](const auto& w){return w.mode=="ordinary"&&
                w.standard_input==c.standard_input&&w.expected_calls==std::vector<std::size_t>{0,1,2,3};}))return false;
            forced.insert(c.function_index);
        }
        if(!rejected||forced!=std::set<std::size_t>{0,1,2,3})return false;
    }
    return ordinary;
}
} // namespace lgaed::curriculum
