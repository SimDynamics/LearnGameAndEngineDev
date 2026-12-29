#pragma once
#include <string_view>

namespace lgaed::curriculum::cpp_plan {
// Insert in the private observer namespace before the common observer.
// Each guard belongs to the lifetime of one automatic object in the client.
// Neither the object address nor a reference to an element escapes the guard.
inline constexpr std::string_view vector_observer=R"CPP(
[[noreturn]] inline void fail(const char*,int);
using WatchedVector=::std::vector<int>;
struct VectorOwner;
inline VectorOwner* vector_owners=nullptr;
inline int unobserved_vector=0;

struct VectorOwner {
    const WatchedVector& object;
    VectorOwner* const previous;
    WatchedVector snapshot;
    int origin=0;

    explicit VectorOwner(const WatchedVector& v):object(v),previous(vector_owners){
        vector_owners=this;
    }
    VectorOwner(const VectorOwner&)=delete;
    VectorOwner& operator=(const VectorOwner&)=delete;

    void check()const{
        if(!origin)return;
        if(object.size()!=snapshot.size())fail("VECTOR_LENGTH",origin);
        if(object==snapshot)return;
        // Distinguish reordering (including repeated values) from
        // replacements. The authored input is bounded at the call site.
        const bool reordered=::std::is_permutation(snapshot.begin(),snapshot.end(),
                                                     object.begin(),object.end());
        fail(reordered?"VECTOR_ORDER":"VECTOR_VALUES",origin);
    }
    ~VectorOwner(){
        if(vector_owners!=this)fail("UNOBSERVED",origin);
        check();
        vector_owners=previous;
    }
};

// MSVC decides the actual declared type, including auto and type aliases.
// A reference declaration never owns a second lifetime for the same object.
template<class T> inline auto vector_owner(T& object){
    if constexpr(::std::is_same_v<T,WatchedVector>||::std::is_same_v<T,const WatchedVector>)
        return VectorOwner(object);
    else return false;
}
inline void preserve_vector(const WatchedVector& object,int fn){
    for(auto p=vector_owners;p;p=p->previous){
        if(&p->object!=&object)continue;
        // A second call or another alias must never rebase the snapshot.
        if(!p->origin){
            p->snapshot=object;
            p->origin=fn;
        }
        return;
    }
    // A temporary, borrowed subobject or uninstrumented owner has no
    // registered lifetime. Do not retain its address after this call.
    // A later contradiction takes precedence over missing observations.
    if(!unobserved_vector)unobserved_vector=fn;
}
inline void check_vectors(){
    for(auto p=vector_owners;p;p=p->previous)p->check();
}
inline void reset_vectors(){
    // Automatic guards must have unwound before the next trial. Keep
    // incompleteness sticky across all trials in this verification.
    if(vector_owners)fail("UNOBSERVED",0);
}
inline void finish_vectors(){
    reset_vectors();
    if(unobserved_vector)fail("UNOBSERVED",unobserved_vector);
}
)CPP";

} // namespace lgaed::curriculum::cpp_plan
