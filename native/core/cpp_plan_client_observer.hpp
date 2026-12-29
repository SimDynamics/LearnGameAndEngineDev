#pragma once
#include <string_view>

namespace lgaed::curriculum::cpp_plan {
// The driver selects these observers once per plan. Keep the historical
// probe small when no observation of the client is requested.
inline constexpr std::string_view empty_client=R"CPP(
inline void classify(Args&,int,int,bool){}
inline void reset_client(){}
inline void check_client(const Trial&){}
)CPP";

inline constexpr std::string_view client_observer=R"CPP(
struct FormGroup { int caller; Args members; int short_names,qualified; };
struct Forms { int flags=0,hits=0; };
inline ::std::vector<FormGroup> requested_forms;
struct Total {int fn,field,group;};
inline ::std::vector<Total> requested_totals;
inline Args import_options;
inline bool opaque_client=false,opaque_path=false;
inline ::std::map<::std::pair<int,int>,Forms> spellings;
inline ::std::map<int,Args> tickets;
// Keep immutable paths. Copying a partial sum and later reusing the
// source must not change the object recorded on the first output path.
enum Storage { Raw, LocalSeed, StaticSeed, LocalSum, StaticSum };
struct Contribution {int key; Storage storage; int owner;};
inline ::std::vector<Contribution> paths;
inline ::std::map<int,int> lifetimes;
inline ::std::map<int,int> seeds;
inline int lifetime=0,seed=0;

inline void reset_helpers();
inline void reset_client(){
    reset_helpers();
    opaque_path=opaque_client;
    spellings.clear();tickets.clear();paths.clear();lifetimes.clear();seeds.clear();lifetime=seed=0;
}
// A seed marks a value before its first contribution. Its own category
// keeps it disjoint from declarations, call sites and branch nodes.
inline void seed_value(int id,Args& inputs){
    if(++seed>262144)fail("BOUND");
    inputs.push_back(seeds[id]=0x60000000+seed);
}
inline void clear_value(int id){
    auto& inputs=dependencies[id];
    inputs.clear();
    seed_value(id,inputs);
}
inline void begin_locals(Args objects){
    for(int id:objects){
        if(++lifetime>262144)fail("BOUND");
        lifetimes[id]=-lifetime;
        clear_value(id);
        // Unwrapped constexpr producers are also queried by declaration.
        dependencies[id].push_back(id);
    }
}
inline void form(int caller,int fn,int flags){
    auto& seen=spellings[{caller,fn}];
    seen.flags|=flags;
    ++seen.hits;
}
// Declaration offsets, expression nodes and conditional choices are
// nonnegative. A negative token identifies a version of one result,
// even when all the actual return values are identical.
inline int remember(Contribution entry){
    if(paths.size()>=262144)fail("BOUND");
    paths.push_back(entry);
    return -static_cast<int>(paths.size());
}
inline int produced(int site,int fn,int value){
    const int key=static_cast<int>(paths.size())+1;
    tickets[fn].push_back(key);
    dependencies[site]={remember({key,Raw,0})};
    return value;
}
// For tmp = total + part; total = tmp, the storage receiving the
// recurrence is total. Compare original result keys, since forwarding
// through tmp can have produced a different version of every path.
inline bool extends_total(int destination,const Args& inputs,bool fresh){
    const auto& previous=dependencies[destination];
    const auto keys=[](const Args& state){
        Args result;
        for(int token:state)if(token<0)result.push_back(paths[-token-1].key);
        ::std::sort(result.begin(),result.end());
        result.erase(::std::unique(result.begin(),result.end()),result.end());
        return result;
    };
    const auto before=keys(previous);
    if(before.empty()){
        const auto it=seeds.find(destination);
        return fresh&&it!=seeds.end()&&::std::binary_search(inputs.begin(),inputs.end(),it->second);
    }
    const auto after=keys(inputs);
    return after.size()>before.size()&&::std::includes(after.begin(),after.end(),before.begin(),before.end());
}
inline void classify(Args& inputs,int destination,int storage,bool update){
    const auto owner=lifetimes.contains(destination)?lifetimes.at(destination):destination;
    const auto contributors=::std::count_if(inputs.begin(),inputs.end(),[](int i){return i<0;});
    if(!contributors){seed_value(destination,inputs);return;}
    // A completed sum keeps its origin through a plain copy, even one
    // written as copy += sum. A new contribution can extend a partial sum.
    const bool fresh=::std::any_of(inputs.begin(),inputs.end(),[](int i){
        return i<0&&paths[-i-1].storage<LocalSum;
    });
    const bool accumulates=((update||contributors>1)&&fresh)||extends_total(destination,inputs,fresh);
    for(auto& token:inputs)if(token<0){
        const auto old=paths[-token-1];
        if(old.storage==StaticSum)continue;
        auto next=old.storage;
        if(accumulates)
            next=storage==1?LocalSum:StaticSum;
        else if(old.storage==Raw)next=storage==1?LocalSeed:StaticSeed;
        else continue;
        if(next!=old.storage||old.owner!=owner)token=remember({old.key,next,owner});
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
    ::std::map<::std::pair<int,int>,int> owners;
    for(const auto& [fn,field,group]:requested_totals){
        const auto calls=count(0,fn);
        if(!calls)continue;
        if(tickets[fn].size()!=static_cast<::std::size_t>(calls))fail("UNOBSERVED",fn);
        long long number=0,sum=0;
        for(const auto& c:x.calls)if(!c.caller&&c.fn==fn)
            sum+=c.change?c.replacement:c.result;
        const auto& sources=field_sources(field,number);
        for(int key:tickets[fn]){
            bool found=false;
            for(int input:sources)if(input<0){
                const auto& path=paths[-input-1];
                if(path.key!=key)continue;
                if(path.storage==StaticSeed||path.storage==StaticSum)fail("LOCAL_TOTAL",fn);
                if(path.storage!=LocalSum&&!(calls==1&&path.storage==LocalSeed))continue;
                found=true;
                if(!group)continue;
                const int other=owners.emplace(::std::pair{group,path.owner},fn).first->second;
                if(other!=fn)fail(("SHARED_TOTAL_"+::std::to_string(other)).c_str(),fn);
            }
            if(!found)fail(opaque_path?"UNOBSERVED":"TOTAL_USE",fn);
        }
        if(number!=sum)fail("TOTAL_USE",fn);
    }
}
)CPP";
} // namespace lgaed::curriculum::cpp_plan
