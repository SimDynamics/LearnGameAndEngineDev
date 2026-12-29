#pragma once
#include <string_view>

namespace lgaed::curriculum::cpp_plan {
// The driver selects these observers once per plan. Keep the historical
// probe small when no observation of the client is requested.
inline constexpr std::string_view empty_client=R"CPP(
inline void classify(Args&,int,bool){}
inline void reset_client(){}
inline void check_client(const Trial&){}
)CPP";

inline constexpr std::string_view client_observer=R"CPP(
struct FormGroup { int caller; Args members; int short_names,qualified; };
struct Forms { int flags=0,hits=0; };
inline ::std::vector<FormGroup> requested_forms;
inline ::std::vector<::std::pair<int,int>> requested_totals;
inline Args import_options;
inline bool opaque_path=false;
inline ::std::map<::std::pair<int,int>,Forms> spellings;
inline ::std::map<int,Args> tickets;
inline int sequence=0;

inline void reset_client(){
    spellings.clear();tickets.clear();sequence=0;
}
inline void form(int caller,int fn,int flags){
    auto& seen=spellings[{caller,fn}];
    seen.flags|=flags;
    ++seen.hits;
}
// Declaration offsets, expression nodes and conditional choices are
// nonnegative. A negative token identifies ONE dynamic result, even when
// all invocations return the same value. Its low bits travel with each
// copy independently, so a decorative local cannot relabel another path.
enum Storage { Raw, LocalSeed, StaticSeed, LocalSum, StaticSum };
inline int produced(int site,int fn,int value){
    const int key=8*(++sequence);
    tickets[fn].push_back(key);
    dependencies[site]={-key};
    return value;
}
inline void classify(Args& inputs,int storage,bool update){
    const auto contributions=::std::count_if(inputs.begin(),inputs.end(),[](int i){return i<0;});
    for(auto& token:inputs)if(token<0){
        const int old=(-token)%8;
        if(old==StaticSum)continue;
        // A copy of a completed sum is not an accumulation. A genuine
        // read/write or a join can turn a temporary into a contribution.
        if(update||(contributions>1&&old<LocalSum))
            token=token+old-(storage==1?LocalSum:StaticSum);
        else if(old==Raw)token-=storage;
    }
}
inline void check_client(const Trial& x){
    const auto count=[&](int caller,int fn){
        return ::std::count_if(x.calls.begin(),x.calls.end(),[&](const Call& c){
            return c.caller==caller&&c.fn==fn;
        });
    };
    for(const auto& group:requested_forms){
        if(!count(group.caller,group.members.front()))continue;
        int short_names=0,qualified=0;
        for(int fn:group.members){
            const auto observation=spellings[{group.caller,fn}];
            if(observation.hits!=count(group.caller,fn))fail("UNOBSERVED",fn);
            short_names+=(observation.flags&1)!=0;
            qualified+=(observation.flags&2)!=0;
        }
        if(short_names!=group.short_names||qualified!=group.qualified)fail("CALL_FORM");
    }
    bool required=false,imported=false;
    for(int fn:import_options)if(count(0,fn)){
        required=true;
        imported|=(spellings[{0,fn}].flags&4)!=0;
    }
    if(required&&!imported)fail("LOCAL_USING");
    for(const auto& [fn,field]:requested_totals){
        const auto calls=count(0,fn);
        if(!calls)continue;
        if(tickets[fn].size()!=static_cast<::std::size_t>(calls))fail("UNOBSERVED",fn);
        long long number=0,sum=0;
        for(const auto& c:x.calls)if(!c.caller&&c.fn==fn)
            sum+=c.change?c.replacement:c.result;
        const auto& sources=field_sources(field,number);
        for(int key:tickets[fn]){
            bool found=false;
            for(int input:sources)if(input<0&&(-input/8)*8==key){
                const int storage=(-input)%8;
                if(storage==StaticSeed||storage==StaticSum)fail("LOCAL_TOTAL",fn);
                found|=storage==LocalSum||(calls==1&&storage==LocalSeed);
            }
            if(!found)fail(opaque_path?"UNOBSERVED":"TOTAL_USE",fn);
        }
        if(number!=sum)fail("TOTAL_USE",fn);
    }
}
)CPP";
} // namespace lgaed::curriculum::cpp_plan
