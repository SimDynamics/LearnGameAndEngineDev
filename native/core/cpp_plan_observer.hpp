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
enum Source { Update, Iteration, Branch, Contributions, Accumulation };
struct Effect {
    Source source; int target, minimum; bool first; int delta; const char* alternative;
    ::std::vector<Args> sequences;
    bool terms=false;
    int scale=1,offset=0;
};
using Point=::std::pair<Source,int>;
struct Store {
    int site=0,occurrence=0;
    ::std::uintptr_t address=0;
    unsigned declaration=0;
    long long before=0,after=0;
};
struct Interval { ::std::size_t first,last; };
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
    bool all_turns;
    ::std::vector<Effect> effects;
    bool seen=false;
    ::std::map<Point,int> hits;
    // Store events once per invocation. Nested loops refer to overlapping
    // ranges in this history, even when each arm uses a different lvalue.
    bool record_turns=false;
    ::std::vector<Store> history;
    ::std::map<int,::std::vector<Interval>> turns;
    ::std::map<int,Store> pending;
    ::std::map<int,::std::uintptr_t> destinations;
    Args return_sources;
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
    int activation=0;
};
inline ::std::vector<Row> rows;
inline Trial* trial=nullptr;
inline ::std::map<Text,const int*> identities;
inline Frame* active=nullptr;
inline const Row* root=nullptr;
inline bool changing=false, altered=false, varying_constant=false, isolating=false;
inline int budget=0, depth=0;
inline Text transcript, outside;
inline ::std::map<::std::size_t,Args> emitters;
inline ::std::map<::std::size_t,::std::size_t> literals;
inline ::std::map<int,Args> dependencies;
inline Args origins(const Args& operands){
    Args result;
    for(auto id:operands){
        const auto it=dependencies.find(id);
        if(it==dependencies.end())result.push_back(id);
        else result.insert(result.end(),it->second.begin(),it->second.end());
    }
    ::std::sort(result.begin(),result.end());
    result.erase(::std::unique(result.begin(),result.end()),result.end());
    return result;
}
inline void classify(Args&,int,int,bool);
inline void reset_origins();
inline void enter_origin(int);
inline void check_origins();
inline void reset_client();
inline void check_client(const Trial&);
template<class T> decltype(auto) transfer(int destination,Args operands,int storage,T&& value){
    auto inputs=origins(operands);
    if(storage)classify(inputs,destination,storage,::std::find(operands.begin(),operands.end(),destination)!=operands.end());
    dependencies[destination]=::std::move(inputs);
    return static_cast<T&&>(value);
}
// The operand may be prepared before the stream to its left. Associate
// evidence with a byte range only when that operand is actually inserted.
template<class T> struct Emission {
    Args inputs;
    T value;
    friend ::std::ostream& operator<<(::std::ostream& out,const Emission& item){
        const auto start=transcript.size();
        out<<item.value;
        if(&out==&::std::cout&&transcript.size()>start){
            if constexpr(::std::is_same_v<T,const char*>)literals[start]=transcript.size()-start;
            else emitters[start]=item.inputs;
        }
        return out;
    }
};
template<class T> Emission<T> emit(Args operands,T value){
    return {origins(operands),::std::move(value)};
}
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

// A replay changes exactly one dynamic point in exactly one matched call.
// Once it diverges, downstream calls need not follow the original trace.
struct Replay {
    Call* call; Point point; int remaining,target,delta;
    bool changed=false,returned=false;
    long long difference=0;
    int loop=0,expected_turns=0;
    bool observes()const{return delta?difference==delta:difference!=0;}
};
inline Replay* replay=nullptr;
inline void return_path(Args values){
    if(!replay&&active&&active->call)active->call->return_sources=::std::move(values);
}

// Scope belongs to a dynamic invocation of a loop, not just a line of
// source. A group retains all common enclosing loops still possible.
inline int serial=0,steps=0;
inline ::std::map<int,int> lengths;
struct Loop { int instance=++serial,turn=0; };
struct Turn;
inline Turn* current=nullptr;
struct Turn {
    Loop& loop;
    Frame* owner=active;
    Turn* previous=current;
    explicit Turn(Loop& l,bool enter=true):loop(l){
        if(++steps>262144)fail("BOUND");
        if(enter){
            lengths[loop.instance]=++loop.turn;
            if(auto c=recording()){
                const auto start=c->history.size();
                c->turns[loop.instance].push_back({start,start});
            }
        }
        current=this;
    }
    Call* recording()const{
        auto c=owner?owner->call:nullptr;
        return c&&c->record_turns&&!replay?c:nullptr;
    }
    ~Turn(){
        // A for increment extends the previous interval. Destruction also
        // handles continue, break and an early return from the loop body.
        if(auto c=recording()){
            auto& ranges=c->turns[loop.instance];
            if(!ranges.empty())ranges.back().last=c->history.size();
        }
        current=previous;
    }
};
struct Group {
    ::std::map<int,int> candidates;
    int count=0,strict_fn=0;
};
inline ::std::map<Text,Group> groups;
inline void observe_group(const Call& call){
    if(!call.group)return;
    auto [it,fresh]=groups.try_emplace(call.group);
    auto& group=it->second;
    auto& previous=group.candidates;
    ++group.count;
    if(call.all_turns)group.strict_fn=call.fn;
    ::std::map<int,int> candidates;
    for(auto p=current;p&&p->owner==active;p=p->previous){
        const auto& l=p->loop;
        if(fresh||(previous.count(l.instance)&&previous.at(l.instance)<l.turn))
            candidates.emplace(l.instance,l.turn);
    }
    if(candidates.empty())fail(call.all_turns?"COVERAGE":"TRAVERSAL",call.fn);
    previous.swap(candidates);
}
inline void check_coverage(){
    for(const auto& [name,group]:groups)if(group.strict_fn){
        // Each surviving instance already has strictly increasing turns.
        // Only its final extent can expose a gap after the last call.
        if(::std::none_of(group.candidates.begin(),group.candidates.end(),[&](const auto& item){
            return lengths.at(item.first)==group.count;
        }))fail("COVERAGE",group.strict_fn);
    }
}
template<class T> void before_store(int site,T& value,unsigned declaration,bool readable){
    if constexpr(::std::is_integral_v<T> && sizeof(T)<=sizeof(int)){
        if(!replay&&current&&active&&active->call&&active->call->record_turns){
            auto& event=active->call->pending[site];
            event.address=reinterpret_cast<::std::uintptr_t>(&value);
            event.declaration=declaration;
            event.before=readable?static_cast<long long>(value):0;
        }
    }
}
inline bool touch(Source source,int site,long long after=0){
    if(!active||!active->call)return false;
    auto& c=*active->call;
    if(c.effects.empty())return false;
    const Point point{source,site};
    if(!replay){
        const int occurrence=++c.hits[point];
        if(c.record_turns&&source==Update){
            if(c.history.size()>=262144)fail("BOUND",c.fn);
            auto event=c.pending[site];
            event.site=site;event.occurrence=occurrence;event.after=after;
            c.history.push_back(event);
        }
        return false;
    }
    if(!replay->changed&&replay->call==&c&&point==replay->point&&!--replay->remaining){
        replay->changed=true;
        return true;
    }
    return false;
}
inline bool stop_before_body(int site){
    const auto& loop=current->loop;
    if(replay&&active&&active->call==replay->call){
        if(replay->point==Point{Contributions,loop.instance}&&loop.turn==replay->remaining){
            replay->changed=true;
            return true;
        }
        // A replay of an induction variable must not run into another
        // iteration beyond the control's domain. Reject this witness.
        if(replay->loop==loop.instance&&loop.turn>replay->expected_turns)return true;
    }
    return touch(Iteration,site);
}
inline bool branch(int site,bool condition){
    return touch(Branch,site)?!condition:condition;
}
template<class T> T& updated(int site,T& value){
    if constexpr(::std::is_integral_v<T>&&!::std::is_const_v<T>){
        if(current&&active&&current->owner==active&&
           touch(Update,site,static_cast<long long>(value))&&
           (::std::is_same_v<T,bool>||value!=(::std::numeric_limits<T>::max)())){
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
        check_vectors();
        if(traits_type::eq_int_type(c,traits_type::eof()))return traits_type::not_eof(c);
        if(isolating)return c;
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
    check_vectors();
    const auto fn=frame.fn;
    if(--budget<0||++depth>128)fail("BOUND",fn);
    frame.activation=16384-budget;
    // A constant feeds arbitrary later arguments and branches. Replaying the
    // control's trace here would reject precisely that dependency. Still
    // bound the execution, maintain the stack and capture the whole output.
    const auto arguments=categories;
    categories=0;
    if(isolating||varying_constant||(replay&&replay->changed)){active=&frame;return;}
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
        if(!replay)enter_origin(fn);
    }
    active=&frame;
}
template<class T> T leave(Frame& frame,const Args& after,T value,
        ::std::initializer_list<::std::pair<int,int*>> refs){
    check_vectors();
    const auto fn=frame.fn;
    if(active!=&frame)fail("ORDER",fn);
    active=frame.parent;
    --depth;
    if(isolating)return value;
    if(replay&&replay->changed){
        if(auto c=frame.call;c&&replay->call==c){
            replay->returned=true;
            if(replay->target>=0){
                const auto i=replay->target;
                replay->difference=static_cast<long long>(after.at(i))-c->after.at(i);
            }else if constexpr(!::std::is_same_v<T,Text>){
                replay->difference=static_cast<long long>(value)-c->result;
            }
            if(!c->after.empty())for(auto [i,p]:refs)*p=c->after.at(i);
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
        if(!replay)for(auto [i,p]:refs)c->destinations[i]=reinterpret_cast<::std::uintptr_t>(p);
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
        for(auto [i,p]:refs)if(c->args.at(i)!=after.at(i)){
            const int site=-1-4*fn-i;
            if(!replay&&active&&active->call&&active->call->record_turns)
                active->call->pending[site]={site,0,reinterpret_cast<::std::uintptr_t>(p),0,c->args.at(i),after.at(i)};
            updated(site,*p);
        }
    }
    return value;
}
inline void reset(){
    reset_vectors();
    reset_client();reset_origins();
    active=nullptr;depth=0;budget=16384;altered=false;
    current=nullptr;categories=0;serial=steps=0;groups.clear();lengths.clear();
    transcript.clear();outside.clear();identities.clear();emitters.clear();dependencies.clear();literals.clear();
    ::std::cin.clear();::std::cout.clear();
}
inline bool execute(Trial& x,int (*contrast)()=nullptr){
    reset();
    varying_constant=contrast!=nullptr;
    trial=&x;
    for(auto& c:x.calls){
        c.seen=false;
        if(!replay&&!contrast){
            c.hits.clear();c.history.clear();c.turns.clear();c.pending.clear();c.destinations.clear();c.return_sources.clear();
            c.record_turns=::std::any_of(c.effects.begin(),c.effects.end(),[](const Effect& e){
                return e.source==Contributions||e.source==Accumulation;
            });
        }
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
    if(replay)return replay->changed&&replay->returned&&
        (!replay->loop||lengths[replay->loop]==replay->expected_turns);
    const bool accepted=::std::find(x.outputs.begin(),x.outputs.end(),transcript)!=x.outputs.end();
    if(contrast)return !accepted;
    check_coverage();
    for(const auto& c:x.calls)if(!c.seen)fail(c.variables.empty()?"MISSING":"VARIABLE",c.fn);
    check_client(x);check_origins();
    if(!accepted||!matches(outside,x.main_writes))fail(altered?"USE":"OUTPUT");
    return true;
}
)CPP";

inline constexpr std::string_view observer_trials=R"CPP(
// Numeric fields are counted in the *emitted* stream. A disappearing
// line and a guarded literal cannot serve as evidence for a numeric value.
inline const Args& field_sources(int field,long long& number){
    auto digit=[](char c){return '0'<=c&&c<='9';};
    for(::std::size_t i=0;i<transcript.size();){
        const auto start=i;
        const bool sign=transcript[i]=='-'||transcript[i]=='+';
        if(sign&&i+1<transcript.size()&&digit(transcript[i+1]))++i;
        if(!digit(transcript[i])){++i;continue;}
        long long value=0;
        while(i<transcript.size()&&digit(transcript[i])){
            if(value<=2147483648LL)value=value*10+(transcript[i]-'0');
            ++i;
        }
        if(field--!=0)continue;
        if(transcript[start]=='-')value=-value;
        number=value;
        const auto it=emitters.find(start);
        if(it==emitters.end()){
            // A numeric literal embedded in text has a known, independent
            // origin. An opaque formatter with no observed operand does not.
            auto literal=literals.upper_bound(start);
            if(literal!=literals.begin()){
                --literal;
                if(start-literal->first<literal->second)fail("INDIRECT");
            }
            fail("UNOBSERVED");
        }
        return it->second;
    }
    fail("FIELD");
}
inline void prove_field(int field,int producer,long long expected){
    long long number=0;
    const auto& inputs=field_sources(field,number);
    if(number!=expected)fail("FIELD");
    if(::std::find(inputs.begin(),inputs.end(),producer)==inputs.end())fail("INDIRECT");
}
// Contrast the complete target with the target after each possible prefix
// of ONE dynamic loop. All unrelated arguments, branches after the loop and
// incoming reference values stay part of the same invocation.
struct Experiments {
    Trial& trial_case;
    int attempts=0;
    bool measure(Replay& test){
        if(++attempts>2048)fail("BOUND",test.call->fn);
        replay=&test;
        const bool measured=execute(trial_case);
        replay=nullptr;
        return measured;
    }
    bool contributions(Call& call,const Effect& e){
        for(const auto& [instance,ranges]:call.turns){
            ::std::vector<const Args*> choices;
            for(const auto& seq:e.sequences)if(seq.size()==ranges.size())choices.push_back(&seq);
            if(choices.empty())continue;
            long long next=0; // control minus itself
            for(int k=static_cast<int>(ranges.size());k>0;--k){
                Replay cut{&call,{Contributions,instance},k,e.target,0};
                if(!measure(cut)){choices.clear();break;}
                const auto change=next-cut.difference;
                ::std::erase_if(choices,[&](const Args* seq){return (*seq)[k-1]!=change;});
                if(choices.empty())break;
                next=cut.difference;
            }
            if(choices.empty())continue;
            if(!e.delta)return true;
            // Prefix values alone cannot distinguish recomputing every
            // partial total. Demand a surviving write from *each* turn.
            bool all=true;
            for(const auto range:ranges){
                bool carries=false;
                for(auto j=range.first;j<range.last;++j){
                    const auto& store=call.history[j];
                    Replay change{&call,{Update,store.site},store.occurrence,e.target,e.delta};
                    change.loop=instance;
                    change.expected_turns=static_cast<int>(ranges.size());
                    if(measure(change)&&change.observes()){carries=true;break;}
                }
                if(!carries){all=false;break;}
            }
            if(all)return true;
        }
        return false;
    }
    // Keep writes, logical terms and loop turns separate. A witness must
    // refer to one concrete object throughout the same dynamic traversal.
    bool accumulation(Call& c,const Effect& e){
        using Size=::std::size_t;
        const auto target=e.target<0?c.result:c.after.at(e.target);
        for(const auto& [instance,ranges]:c.turns){
            if(ranges.empty()||ranges.size()>128)continue;
            ::std::map<::std::uintptr_t,::std::vector<Size>> objects;
            for(Size j=ranges.front().first;j<ranges.back().last;++j){
                const auto address=c.history[j].address;
                if(address)objects[address].push_back(j);
            }
            for(const auto& [address,indices]:objects){
                const auto& last=c.history[indices.back()];
                if(last.after*e.scale+e.offset!=target)continue;
                if(e.target<0&&last.declaration&&::std::find(c.return_sources.begin(),c.return_sources.end(),
                    static_cast<int>(last.declaration))==c.return_sources.end())continue;
                const bool direct=e.target>=0&&c.destinations.at(e.target)==address;
                for(const auto& seq:e.sequences){
                    if(!e.terms&&ranges.size()!=seq.size())continue;
                    if(e.terms&&indices.size()<seq.size())continue;
                    // Partition at real store boundaries. A single write
                    // may not invent several terms. Split sums and nested
                    // unit increments can reach a term in several stores.
                    ::std::vector<Size> ends;
                    Size pos=0;
                    long long value=c.history[indices.front()].before;
                    long long subtotal=0;
                    bool valid=true;
                    for(const auto range:ranges){
                        const auto first=pos;
                        while(pos<indices.size()&&indices[pos]<range.last){
                            const auto j=indices[pos++];
                            const auto& event=c.history[j];
                            if(j<range.first||value!=event.before){valid=false;break;}
                            subtotal+=event.after-value;
                            value=event.after;
                            if(e.terms&&ends.size()<seq.size()&&subtotal==seq[ends.size()]){
                                ends.push_back(j);
                                subtotal=0;
                            }
                        }
                        if(!valid||first==pos||(e.terms&&subtotal!=0)){valid=false;break;}
                        if(!e.terms){
                            if(subtotal!=seq[ends.size()]){valid=false;break;}
                            ends.push_back(indices[pos-1]);subtotal=0;
                        }
                    }
                    if(!valid||ends.size()!=seq.size()||subtotal!=0||pos!=indices.size())continue;
                    if(!e.delta&&direct)return true;
                    // Perturb actual versions only to check that the client
                    // uses them. Never infer the value of a store from a cut.
                    bool carried=true;
                    for(Size k=e.delta?0:ends.size()-1;k<ends.size();++k){
                        const auto& event=c.history[ends[k]];
                        Replay check{&c,{Update,event.site},event.occurrence,e.target,e.delta};
                        check.loop=instance;
                        check.expected_turns=static_cast<int>(ranges.size());
                        if(!measure(check)||!check.observes()){carried=false;break;}
                    }
                    if(carried)return true;
                }
            }
        }
        return false;
    }
    bool witness(Call& c,const Effect& e){
        if(e.source==Accumulation)return accumulation(c,e);
        if(e.source==Contributions)return contributions(c,e);
        for(const auto& [point,count]:c.hits){
            if(point.first!=e.source||count<e.minimum)continue;
            Replay test{&c,point,e.first?1:count,e.target,e.delta};
            if(measure(test)&&test.observes())return true;
        }
        return false;
    }
};
inline bool run(Trial& x,int (*contrast)()=nullptr){
    const auto result=execute(x,contrast);
    if(contrast)return result;
    Experiments experiments{x};
    for(auto& c:x.calls){
        ::std::map<Text,bool> groups_met;
        for(const auto& e:c.effects){
            if(e.alternative){
                auto& met=groups_met[e.alternative];
                if(!met)met=experiments.witness(c,e);
            }else if(!experiments.witness(c,e)){
                if(e.source==Accumulation)fail(e.target<0?"ACCUMULATION":"REF_ACCUMULATION",c.fn);
                if(e.source==Contributions)fail(e.target<0?"CONTRIBUTIONS":"REF_CONTRIBUTIONS",c.fn);
                fail(e.source==Branch?"BRANCH":e.source==Iteration?"ITERATION":
                     e.target<0?"ACCUMULATOR":"UPDATE",c.fn);
            }
        }
        for(const auto& group:groups_met)if(!group.second)fail("ALTERNATIVE",c.fn);
    }
    // Also require a stable, unmodified execution after the interventions.
    if(experiments.attempts)execute(x);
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
