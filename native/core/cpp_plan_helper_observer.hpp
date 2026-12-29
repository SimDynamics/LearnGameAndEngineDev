#pragma once
#include <string_view>

namespace lgaed::curriculum::cpp_plan {
// Shared by the compiled units of one private program. This separate
// stack is transparent to the curriculum's call, order and loop observers.
inline constexpr std::string_view helper_observer=R"CPP(
struct Actual {int object,storage; Args sources;};
struct Formal {int object; bool reference,writable;};
struct Route {
    int function,result;
    ::std::vector<Actual> arguments;
    bool entered=false;
};
inline Route* pending_route=nullptr;
inline int next_slot=0;
inline void reset_helpers(){pending_route=nullptr;next_slot=0;}
inline bool expected_helper(int function){
    return pending_route&&!pending_route->entered&&pending_route->function==function;
}
template<class Invoke> decltype(auto) delegate(Route request,Invoke invoke){
    // The original expression runs once. Nested calls in its arguments
    // finish before the callee binds those arguments to its own frame.
    struct Restore {
        Route* previous;
        ~Restore(){
            if(!pending_route->entered)opaque_path=true;
            pending_route=previous;
        }
    } restore{pending_route};
    pending_route=&request;
    dependencies.erase(request.result);
    return invoke();
}
struct Binding {
    struct Slot {int object,storage;};
    Route& call=*pending_route;
    ::std::map<int,Slot> slots;
    Args owned;
    int local(int id){
        if(auto p=slots.find(id);p!=slots.end())return p->second.object;
        // Separate activations and different source files can reuse
        // lexical offsets, including for temporaries and branch nodes.
        if(++next_slot>262144)fail("BOUND");
        const int key=0x10000000+next_slot;
        slots.emplace(id,Slot{key,0});
        owned.push_back(key);
        return key;
    }
    int storage(int id)const{
        const auto p=slots.find(id);
        return p==slots.end()?0:p->second.storage;
    }
    explicit Binding(::std::initializer_list<Formal> params){
        call.entered=true;
        if(params.size()!=call.arguments.size())fail("UNOBSERVED");
        auto arg=call.arguments.begin();
        for(auto param:params){
            if(param.reference&&arg->object){
                slots[param.object]={arg->object,arg->storage};
            }else{
                if(param.writable)fail("UNOBSERVED");
                dependencies[local(param.object)]=origins(arg->sources);
            }
            ++arg;
        }
    }
    ~Binding(){
        for(int key:owned){
            dependencies.erase(key);
            lifetimes.erase(key);
            seeds.erase(key);
        }
    }
    template<class T> decltype(auto) returned(Args operands,T&& value){
        dependencies[call.result]=origins(operands);
        return static_cast<T&&>(value);
    }
};
)CPP";
} // namespace lgaed::curriculum::cpp_plan
