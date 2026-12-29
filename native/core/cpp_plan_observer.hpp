#pragma once
#include <string_view>

namespace lgaed::curriculum::cpp_plan {
// One shared observer per private executable, including when its functions
// span translation units. Row edges are finite and acyclic before generation.
inline constexpr std::string_view observer=R"CPP(
using Args=::std::vector<int>;
using Text=::std::string;
struct Row {
    int fn; Args args; int result;
    ::std::vector<Args> children;
    int delta, response_delta;
};
struct Call {
    int fn,caller; Args args;
    bool check_result; int result;
    Args after; const char* writes;
    bool change; int replacement;
    const char *text_result, *text_replacement;
    ::std::vector<Text> bindings;
    ::std::map<::std::size_t,Args> vectors;
    bool seen=false;
};
struct Trial {
    const char* input;
    ::std::vector<Text> outputs;
    ::std::vector<Call> calls;
    bool ordered;
    const char* main_writes;
    int (*program)();
};
struct Frame {
    int fn; Frame* parent;
    const Row* row=nullptr;
    Call* call=nullptr;
    int children=0;
    Text output;
};
inline ::std::vector<Row> rows;
inline Trial* trial=nullptr;
inline ::std::map<Text,const int*> identities;
inline Frame* active=nullptr;
inline const Row* root=nullptr;
inline bool changing=false, altered=false, varying_constant=false;
inline int budget=0, depth=0;
inline Text transcript, outside;
[[noreturn]] inline void fail(const char* code,int fn=0){
    ::std::fprintf(stderr,"\n%s%s/%d\n",prefix,code,fn);
    ::std::fflush(stderr);
    ::std::_Exit(86);
}
struct Capture final : ::std::streambuf {
    int_type overflow(int_type c) override {
        if(traits_type::eq_int_type(c,traits_type::eof()))return traits_type::not_eof(c);
        if(transcript.size()>=65536)fail("OUTPUT");
        transcript+=traits_type::to_char_type(c);
        (active?active->output:outside)+=traits_type::to_char_type(c);
        return c;
    }
};
inline bool matches(const Text& s,const char* expected){
    return !expected||s==expected||s==Text(expected)+"\n";
}
inline void enter(Frame& frame,const Args& args,
        const ::std::vector<const int*>& addresses,
        const ::std::vector<const Args*>& vectors){
    const auto fn=frame.fn;
    if(--budget<0||++depth>128)fail("BOUND",fn);
    // A constant feeds arbitrary later arguments and branches. Replaying the
    // control's trace here would reject precisely that dependency. Still
    // bound the execution, maintain the stack and capture the whole output.
    if(varying_constant){active=&frame;return;}
    bool constrained=false;
    for(const auto& row:rows)if(row.fn==fn){
        constrained=true;
        if(row.args==args){frame.row=&row;break;}
    }
    if(constrained&&!frame.row)fail("DOMAIN",fn);
    if(active&&active->fn==fn&&active->row){
        if(++active->children!=1||active->row->children.empty())fail("BASE",fn);
        const auto& options=active->row->children;
        if(::std::find(options.begin(),options.end(),args)==options.end())fail("PROGRESS",fn);
    }else if(root){
        // The isolated entry may use other observed helpers. Their
        // ordinary edges are checked by the main scenarios, not here.
        if(!active&&root!=frame.row)fail("DOMAIN",fn);
    }else{
        if(!trial)fail("ORDER",fn);
        const int parent=active?active->fn:0;
        bool route=false;
        for(auto& c:trial->calls)if(!c.seen){
            if(c.fn==fn&&c.caller==parent){
                route=true;
                if(c.args==args&&::std::all_of(c.vectors.begin(),c.vectors.end(),[&](const auto& item){
                    return item.first<vectors.size()&&vectors[item.first]&&*vectors[item.first]==item.second;
                })){
                    for(::std::size_t i=0;i<c.bindings.size();++i)if(!c.bindings[i].empty()){
                        const auto pointer=addresses.at(i);
                        if(!pointer||identities.emplace(c.bindings[i],pointer).first->second!=pointer)
                            fail("BINDING",fn);
                    }
                    frame.call=&c;c.seen=true;break;
                }
            }
            if(trial->ordered)break;
        }
        if(!frame.call)fail(route?"ARGS":trial->calls.empty()?"GUARD":"ORDER",fn);
    }
    active=&frame;
}
template<class T> T leave(Frame& frame,const Args& after,T value){
    const auto fn=frame.fn;
    if(active!=&frame)fail("ORDER",fn);
    active=frame.parent;
    --depth;
    if constexpr(!::std::is_same_v<T,Text>)if(frame.row){
        const auto& row=*frame.row;
        if(frame.children!=(row.children.empty()?0:1))fail("CHILD",fn);
        const bool outer=changing&&!active;
        if(value!=row.result+(outer?row.response_delta:0))
            fail(outer?"CHILD_USE":row.children.empty()?"BASE_RESULT":"RETURN",fn);
        // Only the immediate child is perturbed. The rest of its descent
        // still has to implement the ordinary relation, including its base.
        if(changing&&active&&!active->parent&&active->fn==fn){
            altered=true;value+=active->row->delta;
        }
    }
    if(auto c=frame.call){
        if(!c->after.empty()&&c->after!=after)fail("STATE",fn);
        if constexpr(::std::is_same_v<T,Text>){
            if(c->text_result&&value!=c->text_result)fail(altered?"USE":"RETURN",fn);
        }else if(c->check_result&&value!=c->result)fail(altered?"USE":"RETURN",fn);
        if(!matches(frame.output,c->writes))fail(altered?"USE":"WRITES",fn);
        if constexpr(::std::is_same_v<T,Text>){
            if(c->text_replacement){altered=true;value=c->text_replacement;}
        }else if(c->change){altered=true;value=c->replacement;}
    }
    return value;
}
inline void reset(){
    active=nullptr;depth=0;budget=16384;altered=false;
    transcript.clear();outside.clear();identities.clear();
    ::std::cin.clear();::std::cout.clear();
}
inline bool run(Trial& x,int (*contrast)()=nullptr){
    reset();
    varying_constant=contrast!=nullptr;
    trial=&x;
    for(auto& c:x.calls)c.seen=false;
    ::std::istringstream input(x.input);
    const auto saved=::std::cin.rdbuf(input.rdbuf());
    const auto flags=::std::cout.flags();
    const auto precision=::std::cout.precision();
    const auto fill=::std::cout.fill();
    const int status=(contrast?contrast:x.program)();
    ::std::cout.flush();
    ::std::cin.rdbuf(saved);
    ::std::cout.flags(flags);::std::cout.precision(precision);::std::cout.fill(fill);
    if(status||depth||active)fail("INCOMPLETE");
    trial=nullptr;
    varying_constant=false;
    const bool accepted=::std::find(x.outputs.begin(),x.outputs.end(),transcript)!=x.outputs.end();
    if(contrast)return !accepted;
    for(const auto& c:x.calls)if(!c.seen)fail("MISSING",c.fn);
    if(!accepted||!matches(outside,x.main_writes))fail(altered?"USE":"OUTPUT");
    return true;
}
template<class F> void isolated(F invoke){
    for(const auto& row:rows){
        root=&row;
        for(int attempt=0;attempt<=(row.delta?1:0);++attempt){
            reset();changing=attempt!=0;
            invoke(row.fn,row.args);
            if(depth||active||(changing&&!altered))fail("INCOMPLETE",row.fn);
        }
    }
    changing=false;root=nullptr;
}
)CPP";
} // namespace lgaed::curriculum::cpp_plan
