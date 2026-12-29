#pragma once
#include <string_view>

namespace lgaed::curriculum::cpp_level_flow_detail {
// The scalar exercise requires the actual input variable to keep its value.
// End its observation with the lifetime of the object, including early returns.
inline constexpr std::string_view lifetime=R"CPP(
    inline static void (*on_end)(const Element&)=nullptr;
    constexpr ~Element(){
        if(!::std::is_constant_evaluated()&&on_end)on_end(*this);
    }
)CPP";
// This translation unit runs only against a private witness. Origin 1 denotes
// a read, 2 an argument position at entry to the mutator and 3 its return.
// Equal elements at distinct indices must not be interchangeable.
inline constexpr std::string_view observer=R"CPP(
using Raw=int;
using ::std::copy;
enum Phase { initial, checking, accepted, rejected, adjusting, adjusted, counting, counted };
inline Phase phase=initial;
inline Id reads=0;
inline bool active=false, saved=false, retired=false;
inline Element* original_scalar=nullptr;
inline ::std::vector<bool> called(input.size());
inline void emit(const char* key){
    ::std::fprintf(stderr,"\n%s%s\n",prefix,key);
    ::std::fflush(stderr);
}
[[noreturn]] inline void fail(const char* key){emit(key);::std::_Exit(86);}
inline Element tag(int value,Id origin,Id i){
    Element item(value);item.origin=origin;item.offset=i;item.alternate=value+1;
    return item;
}
inline void read(::std::istream& in,Element& item){
    if(!active||&in!=&::std::cin)return;
    if(scalar){
        if(reads)fail("LEVEL_SCALAR");
        original_scalar=&item;
    }
    item=tag(item.value,1,reads++);
}
inline void check_scalar(){
    if(original_scalar&&original_scalar->value!=input[0])fail("LEVEL_SCALAR");
}
inline void finish_scalar(const Element& n){
    if(&n!=original_scalar)return;
    check_scalar();
    original_scalar=nullptr;
}
inline int limited(int n){return ::std::clamp(n,lower,upper);}
inline int delivered(Id i){
    return (mode==forceElement&&i==0)||(mode==forceResult&&scalar)?forced:limited(input[i]);
}
inline bool valid(){
    return input.size()<=capacity&&::std::all_of(input.begin(),input.end(),
        [](int n){return n>=low&&n<=high;});
}

// A copy can answer a query. It cannot replace the object on which the
// mutation was requested. Track live objects, not buffer addresses (a vector
// may reallocate, and an empty vector need not have a buffer).
struct Values;
inline Values* original=nullptr;
inline void retire(const Values&);
struct Values : ::std::vector<Element> {
    using Base=::std::vector<Element>;
    using Base::Base;
    using Base::operator=;
    Id identity=++serial, ancestor=identity;
    inline static Id serial=0;
    inline static ::std::vector<Values*> live;
    struct Registration {
        Values* self;
        Registration(Values* v):self(v){live.push_back(self);}
        ~Registration(){::std::erase(live,self);}
    } registration{this};
    Values()=default;
    Values(const Values& v):Base(v),ancestor(v.ancestor){}
    Values(Values&& v) noexcept:Base(::std::move(v)){}
    Values& operator=(const Values& v){
        Base::operator=(v);
        if(this!=original)ancestor=v.ancestor;
        return *this;
    }
    Values& operator=(Values&& v) noexcept{Base::operator=(::std::move(v));return *this;}
    ~Values(){if(this==original)retire(*this);}
    Values* root()const{
        for(auto* v:live)if(v->identity==ancestor)return v;
        for(auto* v:live)if(v==this)return v;
        return nullptr;
    }
};
inline void before(const Values& data){
    if(data.size()!=input.size())fail("LEVEL_MUTATE");
    for(Id i=0;i<input.size();++i){
        const auto& n=data[i];
        if(n.value!=input[i])fail("LEVEL_MUTATE");
        // The leading size can be read into size_t, which is not a tagged int.
        if(from_stream&&(n.origin!=1||reads<input.size()||n.offset!=reads-input.size()+i))
            fail("LEVEL_INPUT");
    }
}
inline void after(const Values& data){
    if(data.size()!=input.size())fail("LEVEL_SIZE");
    for(Id i=0;i<input.size();++i){
        const auto& n=data[i];
        if(!called[i])fail("LEVEL_POSITION");
        if(n.origin!=3||n.offset!=i||n.value!=delivered(i))fail("LEVEL_RETURN");
    }
}
inline void retire(const Values& v){
    if(phase==adjusted||phase==counted)after(v);
    else if(phase==rejected||phase==accepted)before(v);
    else fail("LEVEL_ORIGINAL");
    retired=true;original=nullptr;
}
template<class F> bool validate(const Values& v,F fn){
    if(phase!=initial||!validates)fail("LEVEL_ORDER");
    original=v.root();
    if(!original)fail("LEVEL_ORIGINAL");
    before(*original);before(v);
    phase=checking;
    const bool result=fn();
    before(v);before(*original);
    if(result!=valid())fail("LEVEL_VALIDATE");
    phase=(result&&mode!=forceRejected)?accepted:rejected;
    return phase==accepted;
}
template<class F> Element clamp_one(Element n,F fn){
    if(scalar){
        if(phase!=initial||n.value!=input[0]||(from_stream&&(n.origin!=1||n.offset!=0)))
            fail("LEVEL_SCALAR");
        phase=adjusting;
        n=tag(n.value,2,0);
    }
    if(phase!=adjusting)fail("LEVEL_ORDER");
    if(n.origin!=2||n.offset>=input.size()||input[n.offset]!=n.value)
        fail("LEVEL_POSITION");
    if(fn(n.value)!=limited(n.value))fail("LEVEL_CLAMP");
    called[n.offset]=true;
    if(scalar)phase=adjusted;
    return tag(delivered(n.offset),3,n.offset);
}
inline void store(const Element& result){
    check_scalar();
    if(phase!=adjusted||result.origin!=3||result.value!=delivered(0))fail("LEVEL_SAVE");
    if(from_stream&&(!original_scalar||original_scalar==&result))fail("LEVEL_SCALAR");
    saved=true;
}
template<class F> decltype(auto) adjust(Values& v,F fn){
    if(phase==rejected)fail("LEVEL_REJECT");
    if(phase!=(validates?accepted:initial))fail("LEVEL_ORDER");
    if(!validates)original=v.root();
    if(&v!=original)fail("LEVEL_ORIGINAL");
    before(v);
    for(Id i=0;i<v.size();++i)v[i]=tag(v[i],2,i);
    phase=adjusting;
    // The observable obligation is the mutation. A by-role implementation
    // may also return the vector by reference for use in the next call.
    struct Check {
        Values& data;
        ~Check(){after(data);phase=adjusted;}
    } check{v};
    return fn();
}
template<class F> int tally(const Values& v,F fn){
    if(phase==rejected)fail("LEVEL_REJECT");
    if(phase!=adjusted||!original)fail("LEVEL_ORDER_COUNT");
    after(*original);after(v);
    phase=counting;
    int expected=0;
    for(auto n:v)expected+=n.value==upper;
    const auto value=fn();
    after(v);after(*original);
    if(value!=expected)fail("LEVEL_COUNT");
    phase=counted;
    return mode==forceResult?forced:expected;
}
inline void verify(){
    if(scalar){
        check_scalar();
        if(!saved)fail("LEVEL_SAVE");
    }else if(validates&&phase==rejected){
        if(original)before(*original);
    }else if(!adjusts){
        if(phase!=accepted)fail("LEVEL_ORDER");
    }else if(counts&&phase!=counted)fail("LEVEL_ORDER_COUNT");
    else if(!counts&&phase!=adjusted)fail("LEVEL_ADJUST");
    else if(original)after(*original);
}
// Intercept actual writes instead of treating a reference to cout as output.
struct Sink : ::std::streambuf {
    ::std::streambuf* target{};
    int_type overflow(int_type c)override{
        if(traits_type::eq_int_type(c,traits_type::eof()))return traits_type::not_eof(c);
        verify();return target->sputc(traits_type::to_char_type(c));
    }
    ::std::streamsize xsputn(const char* s,::std::streamsize n)override{
        if(n>0)verify();return target->sputn(s,n);
    }
    int sync()override{return target->pubsync();}
};
struct Completion {
    Sink output;
    Completion(){
        active=true;Element::on_read=read;
        if(scalar)Element::on_end=finish_scalar;
        output.target=::std::cout.rdbuf(&output);
    }
    ~Completion(){
        ::std::cout.rdbuf(output.target);
        verify();
        if(!scalar&&!retired&&!original)fail("LEVEL_ORIGINAL");
        active=false;Element::on_read=nullptr;Element::on_end=nullptr;emit("OK");
    }
};
)CPP";
} // namespace lgaed::curriculum::cpp_level_flow_detail
