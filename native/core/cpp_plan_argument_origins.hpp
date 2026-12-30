#pragma once
#include "core/cpp_plan_semantics.hpp"
#include "core/cpp_plan_source.hpp"

namespace lgaed::curriculum::cpp_plan {

struct OriginHint { std::size_t function; std::string text; };
using OriginHints=std::map<std::string,OriginHint>;

// No submitted identifiers, teaching labels or private expected values are
// serialized into these events. Only the host can translate a site to a hint.
inline constexpr std::string_view empty_origins=R"CPP(
inline void reset_origins(){}
inline void enter_origin(int){}
inline void check_origins(){}
)CPP";
inline constexpr std::string_view origin_observer=R"CPP(
using PairKey=::std::pair<int,int>;
struct OriginRule {int slot,binding,group;};
struct OriginFact {int rule,object,hint;}; // negative object = unresolved, zero = contradiction
struct OriginSite {int caller,fn; ::std::vector<OriginFact> facts;};
inline ::std::vector<OriginRule> origin_rules;
inline ::std::vector<OriginSite> origin_sites;
inline ::std::map<PairKey,bool> origin_edges;
inline ::std::vector<PairKey> origin_stack;
inline ::std::map<PairKey,int> origin_epochs;
inline ::std::map<PairKey,PairKey> origin_bindings;
inline ::std::map<PairKey,::std::map<PairKey,int>> origin_groups;
// A pair must actually have been compared at least once. A trial may
// exercise just one branch. Two unrelated activations are never a witness.
struct Witness {
    ::std::map<int,bool> members;
    ::std::map<PairKey,bool> seen;
    ::std::map<int,::std::map<int,bool>> visits;
    void visit(int activation,int member){
        auto& previous=visits[activation];
        for(const auto& [other,used]:previous){
            if(member<other)seen[{member,other}]=true;
            else seen[{other,member}]=true;
        }
        previous[member]=true;
    }
    void check()const{
        for(auto i=members.begin();i!=members.end();++i){
            if(members.size()==1&&!seen.count({i->first,i->first}))fail("UNOBSERVED");
            for(auto j=members.begin();j!=i;++j)
                if(!seen.count({j->first,i->first}))fail("UNOBSERVED");
        }
    }
};
inline ::std::map<int,Witness> origin_witnesses;
inline int origin_member(OriginRule r){return r.binding?r.binding:-r.slot;}
inline void request_origin(int caller,int fn,OriginRule r){
    origin_edges[{caller,fn}]=true;
    origin_rules.push_back(r);
    if(r.binding)origin_witnesses[r.binding].members[r.slot]=true;
    if(r.group)origin_witnesses[-r.group].members[origin_member(r)]=true;
}
inline bool origin_missing=false;
inline void reset_origins(){
    origin_missing=false;
    origin_stack.clear();origin_epochs.clear();origin_groups.clear();origin_bindings.clear();
    for(auto& entry:origin_witnesses)entry.second.visits.clear();
}
inline int activation_id(){return active?active->activation:0;}
inline bool tracking_origins(){return trial&&!replay&&!isolating&&!varying_constant;}
inline void begin_origin(int object){
    if(tracking_origins()&&++origin_epochs[{activation_id(),object}]>262144)fail("BOUND");
}
inline constexpr void mark_origin(int site){
    if(!::std::is_constant_evaluated()&&tracking_origins()){
        if(origin_stack.size()>=16384)fail("BOUND");
        origin_stack.emplace_back(activation_id(),site);
    }
}
[[noreturn]] inline void origin_error(const char* why,int hint,int fn){
    fail((::std::string(why)+::std::to_string(hint)).c_str(),fn);
}
inline void enter_origin(int fn){
    const auto caller=active?active->fn:0;
    if(!origin_edges.count({caller,fn}))return;
    const auto activation=activation_id();
    if(origin_stack.empty()||origin_stack.back().first!=activation)fail("UNOBSERVED");
    const auto& site=origin_sites.at(origin_stack.back().second);
    if(site.caller!=caller||site.fn!=fn)fail("UNOBSERVED");
    origin_stack.pop_back();
    for(auto fact:site.facts){
        if(fact.object<0){origin_missing=true;continue;}
        if(!fact.object)origin_error("SOURCE_",fact.hint,fn);
        const PairKey object{fact.object,origin_epochs[{activation,fact.object}]};
        const auto rule=origin_rules.at(fact.rule);
        if(rule.binding){
            auto [entry,first]=origin_bindings.emplace(PairKey{activation,rule.binding},object);
            if(!first&&entry->second!=object)origin_error("REUSE_",fact.hint,fn);
            origin_witnesses.at(rule.binding).visit(activation,rule.slot);
        }
        if(rule.group){
            const int member=origin_member(rule);
            auto& group=origin_groups[{activation,rule.group}];
            auto [entry,first]=group.emplace(object,member);
            if(!first&&entry->second!=member)origin_error("DISTINCT_",fact.hint,fn);
            origin_witnesses.at(-rule.group).visit(activation,member);
        }
    }
}
inline void check_origins(){
    if(origin_missing||!origin_stack.empty())fail("UNOBSERVED");
}
inline void finish_origins(){
    for(const auto& entry:origin_witnesses)entry.second.check();
}
)CPP";

class ArgumentSites {
    using Origin=SemanticUnit::ArgumentOrigin;
    using Rule=CppPlanArgumentOrigin;
    using Labels=std::map<std::pair<std::string,std::string>,int>;
    const CppProcedurePlan& plan;
    const std::map<std::string,std::string>& ids;
    OriginHints* hints;
    std::map<std::string,std::string> symbols;
    std::map<std::string,int> objects;
    int site_count=0,hint_count=0;

    static int label(Labels& labels,const Rule& r,const std::string& name){
        if(name.empty())return 0;
        return labels.emplace(std::pair{r.caller,name},static_cast<int>(labels.size()+1)).first->second;
    }
    static std::string description(const Rule& r,const std::string& path){
        const auto arg=r.argument==0?"primer argumento":r.argument==1?"segundo argumento":
            "argumento "+std::to_string(r.argument+1);
        return (path.empty()?"En "+r.caller:"En "+path+", dentro de "+r.caller)+
            ", revisa el "+arg+" de "+r.function+". ";
    }
    // Negative marks a lack of evidence, not a learner error. Do not
    // describe an alias's type as if it were that of the underlying object.
    int classify(const Rule& r,const Origin& object,unsigned first,unsigned last,std::string& issue){
        if(object.kind==Origin::Unknown)return -1;
        if(object.kind==Origin::Literal){
            issue=object.name.empty()?"Escribiste un literal. ":"Escribiste directamente el número "+object.name+". ";
        }else if(object.kind==Origin::Computed){
            issue="Pasaste el resultado de una operación. ";
        }else if(r.local&&(!object.local||object.declaration<=first||object.declaration>=last)){
            issue=object.name+" no es un objeto declarado dentro de "+r.caller+". ";
        }else if(r.constant&&!object.constant){
            issue=object.name+" puede cambiar. ";
        }else{
            const std::string key=object.symbol.empty()?"@"+std::to_string(object.declaration):object.symbol;
            return objects.emplace(key,static_cast<int>(objects.size()+1)).first->second;
        }
        issue+=r.constant?"Usa una constante":"Usa un objeto";
        if(r.local)issue+=(r.constant?" declarada dentro de ":" declarado dentro de ")+r.caller;
        issue+=".";
        return 0;
    }
public:
    std::string setup;
    ArgumentSites(const CppProcedurePlan& p,const std::map<std::string,std::string>& names,OriginHints* out)
        :plan(p),ids(names),hints(out){}
    bool link(const Program& program,const CppProjectFiles& files){
        Labels bindings,groups;
        int slot=0;
        for(const auto& r:plan.argument_origins){
            if(!symbols.contains(r.function)){
                const auto& unit=program.owner(r.function);
                const auto& site=*unit.find(r.function);
                const auto facts=resolve_unit(files,program.locations.at(r.function));
                const auto it=facts->signatures.find(static_cast<unsigned>(unit.t[site.brace].begin));
                if(!facts->valid||it==facts->signatures.end()||it->second.symbol.empty()||
                   it->second.name!=r.function)return false;
                symbols.emplace(r.function,it->second.symbol);
            }
            setup+="request_origin("+ids.at(r.caller)+","+ids.at(r.function)+",{"+
                std::to_string(++slot)+","+std::to_string(label(bindings,r,r.binding))+","+
                std::to_string(label(groups,r,r.distinct_group))+"});\n";
        }
        return true;
    }
    bool observes(const std::string& name)const{
        return std::ranges::any_of(plan.argument_origins,[&](const Rule& r){return r.caller==name;});
    }
    // Wrap the call, not its arguments. This preserves braced initializers,
    // overload resolution and value categories. A marker on a dead path is
    // never evaluated and cannot support (or veto) an actual call.
    void instrument(const SemanticUnit& unit,const std::string& caller,const std::string& path,
            std::size_t first,std::size_t last,const std::string& scope,
            std::map<std::size_t,std::string>& before,std::map<std::size_t,std::string>& after){
        std::map<unsigned,int> automatic;
        for(const auto& site:unit.invocations){
            if(site.first<=first||site.last>last||!symbols.contains(site.name)||
               symbols.at(site.name)!=site.symbol||unit.macros.contains(site.first))continue;
            std::string facts;
            for(std::size_t i=0;i<plan.argument_origins.size();++i){
                const auto& r=plan.argument_origins[i];
                if(r.caller!=caller||r.function!=site.name)continue;
                const auto pos=static_cast<std::size_t>(r.argument);
                const auto object=pos<site.arguments.size()?site.arguments[pos].origin:Origin{};
                std::string issue;
                int id=classify(r,object,static_cast<unsigned>(first),static_cast<unsigned>(last),issue);
                if(id>0&&unit.automatic.contains(object.declaration)&&(!r.binding.empty()||!r.distinct_group.empty())){
                    if(!unit.origin_starts.contains(object.declaration))id=-1;
                    else automatic[object.declaration]=id;
                }
                const auto hint=std::to_string(++hint_count);
                if(hints){
                    const auto index=static_cast<std::size_t>(std::stoul(ids.at(site.name)));
                    const auto prefix=description(r,path);
                    if(!id)(*hints)["SOURCE_"+hint]={index,prefix+issue};
                    if(id>0&&!r.binding.empty())(*hints)["REUSE_"+hint]={index,prefix+
                        "Aquí usaste "+object.name+". Reutiliza el mismo objeto en las llamadas que comparten ese dato."};
                    if(id>0&&!r.distinct_group.empty())(*hints)["DISTINCT_"+hint]={index,prefix+
                        "Estás usando "+object.name+" para dos datos que requieren objetos distintos."};
                }
                facts+="{"+std::to_string(i)+","+std::to_string(id)+","+hint+"},";
            }
            if(facts.empty())continue;
            setup+="origin_sites.push_back({"+ids.at(caller)+","+ids.at(site.name)+",{"+facts+"}});\n";
            // An argument-category probe wraps only the callee name.
            // The origin must still surround the complete invocation.
            auto& prefix=before[site.first];
            const auto direct=scope+"direct(";
            prefix.insert(prefix.size()-(prefix.ends_with(direct)?direct.size():0),
                "("+scope+"mark_origin("+std::to_string(site_count++)+"),(");
            after[site.last]="))"+after[site.last];
        }
        for(const auto& [decl,object]:automatic){
            const auto at=unit.origin_starts.at(decl);
            if(at>first&&at<last)before[at]+=scope+"begin_origin("+std::to_string(object)+");";
        }
    }
};

} // namespace lgaed::curriculum::cpp_plan
