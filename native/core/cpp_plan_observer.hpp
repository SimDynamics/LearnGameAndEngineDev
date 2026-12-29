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
enum Source { Update, Iteration, Branch };
struct Effect { Source source; int target, minimum; bool first; int delta; const char* alternative; };
using Point=::std::pair<Source,int>;
struct Call {
    int fn,caller; Args args;
    bool check_result; int result;
    Args after; const char* writes;
    bool change; int replacement;
    const char *text_result, *text_replacement;
    ::std::vector<Text> bindings;
    ::std::map<::std::size_t,Args> vectors;
    Args variables;
    const char* group;
    ::std::vector<Effect> effects;
    bool seen=false;
    ::std::map<Point,int> hits;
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
// Attach argument categories to the immediate callee *after* evaluating all
// arguments. A sibling, a nested call or an unused declaration cannot lend
// its argument mask to this call. Constant evaluation has no observer state.
inline unsigned categories=0;
struct Categories {
    unsigned saved;
    explicit Categories(unsigned mask):saved(categories){categories=mask;}
    ~Categories(){categories=saved;}
};
template<class F> struct Direct {
    F function;
    template<class... A> constexpr decltype(auto) operator()(A&&... args) const {
        if(::std::is_constant_evaluated())return function(static_cast<A&&>(args)...);
        unsigned mask=0,index=0;
        ((mask|=unsigned(::std::is_lvalue_reference_v<A&&> &&
               !::std::is_const_v<::std::remove_reference_t<A>>) << index++),...);
        Categories guard(mask);
        return function(static_cast<A&&>(args)...);
    }
};
template<class F> constexpr auto direct(F f){return Direct<F>{f};}

// Scope belongs to a dynamic invocation of a loop, not just a line of
// source. A group retains all common enclosing loops still possible.
inline int serial=0,steps=0;
struct Loop { int instance=++serial,turn=0; };
struct Turn;
inline Turn* current=nullptr;
struct Turn {
    Loop& loop;
    Frame* owner=active;
    Turn* previous=current;
    explicit Turn(Loop& l,bool enter=true):loop(l){
        if(++steps>262144)fail("BOUND");
        if(enter)++loop.turn;
        current=this;
    }
    ~Turn(){current=previous;}
};
inline ::std::map<Text,::std::map<int,int>> groups;
inline void observe_group(const Call& call){
    if(!call.group)return;
    auto [it,fresh]=groups.try_emplace(call.group);
    auto& previous=it->second;
    ::std::map<int,int> candidates;
    for(auto p=current;p&&p->owner==active;p=p->previous){
        const auto& l=p->loop;
        if(fresh||(previous.count(l.instance)&&previous.at(l.instance)<l.turn))
            candidates.emplace(l.instance,l.turn);
    }
    if(candidates.empty())fail("TRAVERSAL",call.fn);
    previous.swap(candidates);
}

// A replay changes exactly one dynamic point in exactly one matched call.
// Once it diverges, downstream calls need not follow the original trace.
struct Replay {
    Call* call; Point point; int remaining,target,delta;
    bool changed=false,returned=false,different=false;
    bool observes(long long diff)const{return delta?diff==delta:diff!=0;}
};
inline Replay* replay=nullptr;
inline bool touch(Source source,int site){
    if(!active||!active->call)return false;
    auto& c=*active->call;
    if(c.effects.empty())return false;
    const Point point{source,site};
    if(!replay){++c.hits[point];return false;}
    if(!replay->changed&&replay->call==&c&&point==replay->point&&!--replay->remaining){
        replay->changed=true;
        return true;
    }
    return false;
}
inline bool branch(int site,bool condition){
    return touch(Branch,site)?!condition:condition;
}
template<class T> T& updated(int site,T& value){
    if constexpr(::std::is_integral_v<T>&&!::std::is_const_v<T>){
        if(current&&active&&current->owner==active&&
           (::std::is_same_v<T,bool>||value!=(::std::numeric_limits<T>::max)())&&touch(Update,site)){
            if constexpr(::std::is_same_v<T,bool>)value=!value;
            else ++value;
        }
    }
    return value;
}
template<class T> auto post(int site,T& value,bool increment){
    auto old=increment?value++:value--;
    updated(site,value);
    return old;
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
    const auto arguments=categories;
    categories=0;
    if(varying_constant||(replay&&replay->changed)){active=&frame;return;}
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
                    for(auto i:c.variables)if(!(arguments&(1u<<i)))fail("VARIABLE",fn);
                    observe_group(c);
                    frame.call=&c;c.seen=true;break;
                }
            }
            if(trial->ordered)break;
        }
        if(!frame.call)fail(route?"ARGS":trial->calls.empty()?"GUARD":"ORDER",fn);
    }
    active=&frame;
}
template<class T> T leave(Frame& frame,const Args& after,T value,
        ::std::initializer_list<::std::pair<int,int*>> refs){
    const auto fn=frame.fn;
    if(active!=&frame)fail("ORDER",fn);
    active=frame.parent;
    --depth;
    if(replay&&replay->changed){
        if(auto c=frame.call;c&&replay->call==c){
            replay->returned=true;
            if(replay->target>=0){
                const auto i=replay->target;
                replay->different=replay->observes(static_cast<long long>(after.at(i))-c->after.at(i));
            }else if constexpr(!::std::is_same_v<T,Text>){
                replay->different=replay->observes(static_cast<long long>(value)-c->result);
            }
        }
        // Keep the client's inputs within the authored domain where possible.
        if constexpr(!::std::is_same_v<T,Text>){
            if(auto c=frame.call;c&&c->check_result)
                return static_cast<T>(c->change?c->replacement:c->result);
        }
        return value;
    }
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
        // The caller can delegate a loop update to a contracted helper.
        // Count only actual changes. Negative sites identify an observed
        // function/parameter independently of its translation unit.
        for(auto [i,p]:refs)if(c->args.at(i)!=after.at(i))
            updated(-1-4*fn-i,*p);
    }
    return value;
}
inline void reset(){
    active=nullptr;depth=0;budget=16384;altered=false;
    current=nullptr;categories=0;serial=steps=0;groups.clear();
    transcript.clear();outside.clear();identities.clear();
    ::std::cin.clear();::std::cout.clear();
}
inline bool execute(Trial& x,int (*contrast)()=nullptr){
    reset();
    varying_constant=contrast!=nullptr;
    trial=&x;
    for(auto& c:x.calls){
        c.seen=false;
        if(!replay&&!contrast)c.hits.clear();
    }
    ::std::istringstream input(x.input);
    const auto saved=::std::cin.rdbuf(input.rdbuf());
    const auto flags=::std::cout.flags();
    const auto precision=::std::cout.precision();
    const auto fill=::std::cout.fill();
    const int status=(contrast?contrast:x.program)();
    ::std::cout.flush();
    ::std::cin.rdbuf(saved);
    ::std::cout.flags(flags);::std::cout.precision(precision);::std::cout.fill(fill);
    if((status&&!replay)||depth||active||current)fail("INCOMPLETE");
    trial=nullptr;
    varying_constant=false;
    if(replay)return replay->changed&&replay->returned&&replay->different;
    const bool accepted=::std::find(x.outputs.begin(),x.outputs.end(),transcript)!=x.outputs.end();
    if(contrast)return !accepted;
    for(const auto& c:x.calls)if(!c.seen)fail(c.variables.empty()?"MISSING":"VARIABLE",c.fn);
    if(!accepted||!matches(outside,x.main_writes))fail(altered?"USE":"OUTPUT");
    return true;
}
inline bool run(Trial& x,int (*contrast)()=nullptr){
    const auto result=execute(x,contrast);
    if(contrast)return result;
    int attempts=0;
    const auto witness=[&](Call& c,const Effect& e){
        for(const auto& [point,count]:c.hits){
            if(point.first!=e.source||count<e.minimum)continue;
            if(++attempts>2048)fail("BOUND",c.fn);
            Replay test{&c,point,e.first?1:count,e.target,e.delta};
            replay=&test;
            const bool witnessed=execute(x);
            replay=nullptr;
            if(witnessed)return true;
        }
        return false;
    };
    for(auto& c:x.calls){
        ::std::map<Text,bool> groups_met;
        for(const auto& e:c.effects){
            if(e.alternative){
                auto& met=groups_met[e.alternative];
                if(!met)met=witness(c,e);
            }else if(!witness(c,e)){
                fail(e.source==Branch?"BRANCH":e.source==Iteration?"ITERATION":
                     e.target<0?"ACCUMULATOR":"UPDATE",c.fn);
            }
        }
        for(const auto& group:groups_met)if(!group.second)fail("ALTERNATIVE",c.fn);
    }
    // Also require a stable, unmodified execution after the interventions.
    if(attempts)execute(x);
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
