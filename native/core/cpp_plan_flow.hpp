#pragma once
#include "core/cpp_plan_source.hpp"
#include "core/cpp_plan_semantics.hpp"
#include "core/cpp_plan_argument_origins.hpp"

namespace lgaed::curriculum::cpp_plan {

// Delimit only the supported statement/expression sites. The actual compiler
// still resolves types, overloads, value categories and constant evaluation.
// All offsets refer to the submitted unit, including in replicas of main.
class FlowSites {
    const Tokens& t;
    const Site& fn;
    const std::string scope, prefix;
    std::vector<std::size_t> mate;
    std::map<std::size_t,std::string> before,after;
    std::map<std::size_t,std::string> targets;
    std::set<std::size_t> argument_uses;
    bool retry_argument=false;
    bool at(std::size_t i,std::string_view text) const {
        return i<fn.last&&t[i].value==text;
    }
    bool opening(std::size_t i) const {
        return at(i,"op:(")||at(i,"op:[")||at(i,"op:{");
    }
    std::size_t next(std::size_t i) const {return opening(i)?mate[i]+1:i+1;}
    std::size_t statement(std::size_t i,unsigned depth=0) const {
        if(i>=fn.last||depth>64)return fn.last+1;
        if(at(i,"op:{"))return next(i);
        if(at(i,"id:do")){
            const auto tail=statement(i+1,depth+1);
            return at(tail,"id:while")&&at(tail+1,"op:(")?next(tail+1)+1:fn.last+1;
        }
        if(at(i,"id:if")||at(i,"id:while")||at(i,"id:for")||at(i,"id:switch")){
            const auto open=i+(at(i+1,"id:constexpr")?2:1);
            if(!at(open,"op:("))return fn.last+1;
            const auto end=statement(next(open),depth+1);
            return at(i,"id:if")&&at(end,"id:else")?statement(end+1,depth+1):end;
        }
        for(;i<fn.last;i=next(i))if(at(i,"op:;"))return i+1;
        return fn.last+1;
    }
    void wrap(std::size_t begin,std::size_t end,std::string left,std::string right){
        before[t[begin].begin]+=left;
        auto& tail=after[t[end-1].end];
        tail=right+tail;
    }
    static bool step(std::string_view op){return op=="op:++"||op=="op:--";}
    void update(std::size_t i,const SemanticUnit* semantics){
        if(!identifier(t[i].value)||!cpp_expression_repair_detail::identifier(t[i].value.substr(3))||
           at(i-1,"op:.")||at(i-1,"op:->")||at(i-1,"op:::"))return;
        const auto id=std::to_string(i);
        const auto& op=t[i+1].value;
        std::string head;
        if(semantics){
            const auto resolved=semantics->stores.find(static_cast<unsigned>(t[i].begin));
            if(resolved==semantics->stores.end())return;
            const auto& decl=resolved->second;
            // Read the original value only where it is defined. A first
            // assignment to an uninitialized object is never read early.
            head=scope+"before_store("+id+","+t[i].value.substr(3)+","+
                std::to_string(decl.declaration)+","+
                ((decl.initialized||op!="op:=")?"true":"false")+"),";
        }
        const auto start="("+head+scope+"updated("+id+",(";
        if(step(t[i-1].value)){
            if(!at(i+1,"op:[")&&!at(i+1,"op:.")&&!at(i+1,"op:->"))wrap(i-1,i+1,start,")))");
            return;
        }
        if(step(op)){
            // Postfix yields the previous value. Observe the store separately.
            wrap(i,i+2,"("+head+scope+"post("+id+",","))");
            replacements.push_back({t[i+1].begin,t[i+1].end,op=="op:++"?",true":",false"});
            return;
        }
        if(op!="op:="&&op!="op:+="&&op!="op:-="&&op!="op:*="&&op!="op:/="&&
           op!="op:%="&&op!="op:&="&&op!="op:|="&&op!="op:^="&&op!="op:<<="&&op!="op:>>=")return;
        // Do not rewrite a declarator as an assignment expression.
        if(op=="op:="&&!(at(i-1,"op:;")||at(i-1,"op:{")||at(i-1,"op:)")||
            at(i-1,"op:(")||at(i-1,"op:}")||at(i-1,"id:else")))return;
        auto end=i+2;
        for(;end<fn.last;end=next(end)){
            if(at(end,"op:;")||at(end,"op:,")||at(end,"op:)")||at(end,"op:}")||at(end,"op:]"))break;
        }
        if(end>i+2&&end<fn.last)wrap(i,end,start,")))");
    }
    void call_sites(std::size_t i,const std::map<std::string,std::set<int>>& requested){
        if(!identifier(t[i].value)||at(i-1,"op:.")||at(i-1,"op:->"))return;
        auto begin=i;
        std::string name=t[i].value.substr(3);
        while(begin>=fn.brace+3&&at(begin-1,"op:::")&&identifier(t[begin-2].value)&&!at(begin-2,"id:return")){
            begin-=2;name=t[begin].value.substr(3)+"::"+name;
        }
        if(at(begin-1,"op:::"))--begin;
        auto open=i+1;
        for(auto outer=begin;at(outer-1,"op:(")&&mate[outer-1]==open;--outer)++open;
        if(!at(open,"op:("))return;
        for(const auto& [target,indices]:requested){
            if(auto it=targets.find(t[begin].begin);it!=targets.end()){
                if(target!=it->second)continue;
            }else if(target!=name&&!target.ends_with("::"+name))continue;
            wrap(begin,i+1,scope+"direct(",")");
            int index=0;
            const auto close=mate[open];
            for(auto a=open+1;a<close;++index){
                auto b=a;
                while(b<close&&!at(b,"op:,"))b=next(b);
                if(indices.contains(index)){
                    for(auto arg=a;arg<b;++arg)if(identifier(t[arg].value))argument_uses.insert(arg);
                }
                a=b+1;
            }
            break;
        }
    }
    std::vector<Edit> replacements;
public:
    FlowSites(const Unit& u,const Site& f,const std::string& ns)
        :t(u.t),fn(f),scope("::"+ns+"::"),prefix(ns+"_loop"),mate(f.last+1,f.last){}
    void track_origins(ArgumentSites& sites,const SemanticUnit& unit,const std::string& path){
        sites.instrument(unit,fn.name,path,t[fn.brace].begin,t[fn.last].begin,scope,before,after);
    }
    bool collect(const CppProcedurePlan& plan,const SemanticUnit* semantics=nullptr,
                 const SemanticUnit* client=nullptr,const std::map<std::string,std::string>& ids={}){
        bool updates=false,iterations=false,groups=false,branches=false;
        std::map<std::string,std::set<int>> requested;
        for(const auto& trial:plan.cases)for(const auto& c:trial.calls){
            if(c.function==fn.name)for(const auto& e:c.effects){
                updates|=e.source=="loopUpdate"||(e.source=="contributions"&&e.response_delta)||e.source=="accumulation";
                iterations|=e.source=="iteration"||e.source=="contributions";
                branches|=e.source=="branch";
            }
            if(c.caller==fn.name){
                groups|=!c.loop_group.empty();
                if(!c.mutable_arguments.empty())
                    requested[c.function].insert(c.mutable_arguments.begin(),c.mutable_arguments.end());
            }
        }
        retry_argument=!requested.empty();
        if(!updates&&!iterations&&!groups&&!branches&&!retry_argument){
            if(client)client_calls(*client,plan,ids);
            return true;
        }
        std::vector<std::size_t> stack;
        for(auto i=fn.brace+1;i<fn.last;++i){
            if(opening(i))stack.push_back(i);
            else if(at(i,"op:)")||at(i,"op:}")||at(i,"op:]")){
                if(stack.empty()||t[stack.back()].value[3]!=(at(i,"op:)")?'(':at(i,"op:}")?'{':'['))return false;
                mate[stack.back()]=i;stack.pop_back();
            }
        }
        if(!stack.empty())return false;
        if(semantics){
            for(const auto& ret:semantics->returns){
                if(ret.first<t[fn.brace].begin||ret.last>t[fn.last].end)continue;
                std::string sources;
                for(auto id:ret.inputs)sources+=std::to_string(id)+",";
                before[ret.first]+="("+scope+"return_path({"+sources+"}),(";
                after[ret.last]="))"+after[ret.last];
            }
        }
        std::set<std::size_t> tails,control;
        std::size_t inside=0,increment=0,increment_end=0,body_begin=0;
        for(auto i=fn.brace+1;i<fn.last;++i){
            const auto id=std::to_string(i);
            if((updates||iterations||groups)&&!tails.contains(i)&&
                    (at(i,"id:for")||at(i,"id:while")||at(i,"id:do"))){
                const bool post=at(i,"id:do");
                if(!post&&!at(i+1,"op:("))return false;
                const auto body=post?i+1:next(i+1),end=statement(body);
                if(body>=end||end>fn.last)return false;
                if(post)tails.insert(end);
                const auto last=post?statement(i):end;
                if(last>fn.last)return false;
                const auto name=prefix+id;
                wrap(i,last,"{"+scope+"Loop "+name+"; ","}");
                if(at(i,"id:for")&&(updates||groups)){
                    const auto close=mate[i+1];
                    auto step_begin=close,condition=close;
                    for(auto j=i+2;j<close;j=next(j))if(at(j,"op:;")){
                        condition=step_begin;step_begin=j+1;
                    }
                    // The temporary lives through the full increment expression.
                    // These calls belong to the same turn as the preceding body.
                    if(step_begin<close){
                        // Perturbing the induction variable can skip a stop
                        // value or index outside the container. Keep it intact.
                        for(auto k=step_begin;k<close;++k)if(identifier(t[k].value))
                            for(auto j=condition;j<step_begin;++j)if(at(j,t[k].value))control.insert(k);
                        increment=step_begin;increment_end=close;
                        wrap(step_begin,close,"(static_cast<void>("+scope+"Turn{"+name+",false}),(","))");
                    }
                }
                std::string enter="{"+scope+"Turn "+name+"_turn{"+name+"};";
                if(iterations)enter+="if("+scope+"stop_before_body("+id+"))break;";
                wrap(body,end,enter+" ","}");
                body_begin=body;
                inside=std::max(inside,end);
            }
            if(branches&&at(i,"id:if")&&at(i+1,"op:(")){
                const auto close=mate[i+1];
                auto first=i+2;
                for(auto k=first;k<close;k=next(k))if(at(k,"op:;"))first=k+1;
                if(first<close)wrap(first,close,scope+"branch("+id+",static_cast<bool>(", "))");
            }
            if(updates&&!control.contains(i)&&((i>=body_begin&&i<inside)||(i>=increment&&i<increment_end)))update(i,semantics);
        }
        // Enclose the call inside its control path and wrap only the callee
        // for category observation. This order also handles unbraced loops.
        if(client)client_calls(*client,plan,ids);
        if(retry_argument)for(auto i=fn.brace+1;i<fn.last;++i)call_sites(i,requested);
        return true;
    }
    // Only an executed expression supplies evidence. Clang resolves its
    // declaration even when several namespace aliases share a short name.
    void client_calls(const SemanticUnit& unit,const CppProcedurePlan& plan,
                      const std::map<std::string,std::string>& ids,const std::string& binding={}){
        for(const auto& site:unit.invocations){
            if(site.first<t[fn.brace].begin||site.last>t[fn.last].end||!ids.contains(site.name))continue;
            targets[site.callee]=site.name;
            const bool form=std::ranges::any_of(plan.call_forms,[&](const auto& group){
                return group.caller==fn.name&&std::ranges::find(group.functions,site.name)!=group.functions.end();
            })||(fn.name=="main"&&cpp_plan_using_in_calls(plan)&&std::ranges::any_of(plan.functions,
                [&](const auto& f){return f.name==site.name&&f.local_using;}));
            // A helper may consume or obtain a contribution. It cannot
            // supply the caller's required spelling or local using.
            const bool total=(fn.name=="main"||!binding.empty())&&std::ranges::any_of(plan.local_totals,
                [&](const auto& entry){return entry.function==site.name;});
            if(!form&&!total)continue;
            const auto& id=ids.at(site.name);
            std::string left,right;
            if(form){
                left="("+scope+"form("+ids.at(fn.name)+","+id+","+
                    (site.qualified?"2":site.imported?"5":"1")+"),(";
                right="))";
            }
            if(total){
                auto key=std::to_string(site.object);
                if(!binding.empty())key=binding+".local("+key+")";
                left+=scope+"produced("+key+","+id+",(";
                right+="))";
            }
            before[site.first]+=left;
            after[site.last]=right+after[site.last];
        }
    }
    using Helpers=std::map<std::string,unsigned>;
    // Numeric emitters are identified by overload resolution and associated
    // with the byte position where the operand actually reaches cout.
    void fields(const SemanticUnit& unit,bool totals=false,const Helpers& helpers={},
                const std::string& binding={},bool scalar=false,unsigned global_base=0){
        const auto inside=[&](unsigned a,unsigned b){
            return a>t[fn.brace].begin&&b<=t[fn.last].begin;
        };
        const auto object=[&](unsigned id){
            if(!id||binding.empty())return std::to_string(id);
            if(unit.nonlocal.contains(id))return std::to_string(id+global_base);
            return binding+".local("+std::to_string(id)+")";
        };
        const auto storage=[&](unsigned id)->std::string{
            if(!totals)return "0";
            if(unit.nonlocal.contains(id))return "2";
            if(!binding.empty())return binding+".storage("+std::to_string(id)+")";
            return unit.automatic.contains(id)?"1":"0";
        };
        std::set<unsigned> observed;
        for(const auto& site:unit.invocations)
            if(inside(site.first,site.last)&&helpers.contains(site.symbol)&&
               !unit.constant_calls.contains(site.first))observed.insert(site.object);
        const auto ids=[&](const auto& inputs){
            std::string text;
            std::set<unsigned> visited;
            const auto append=[&](auto&& self,unsigned id)->void{
                if(!visited.insert(id).second)return;
                text+=object(id)+",";
                if(observed.contains(id))return;
                if(const auto it=unit.call_inputs.find(id);it!=unit.call_inputs.end())
                    for(auto child:it->second)self(self,child);
            };
            for(auto id:inputs)append(append,id);
            return "{"+text+"}";
        };
        // Execute the def-use transfer only on the path taken by this client.
        // A write in an untaken else cannot replace a value in the taken arm.
        if(totals){
            for(const auto& call:unit.invocations){
                if(!observed.contains(call.object))continue;
                std::string args;
                for(const auto& arg:call.arguments)
                    args+="{"+object(arg.object)+","+storage(arg.object)+","+ids(arg.inputs)+"},";
                before[call.first]+=scope+"delegate({"+std::to_string(helpers.at(call.symbol))+","+
                    object(call.object)+",{"+args+"}},[&]() -> decltype(auto) {return (";
                after[call.last]=");})"+after[call.last];
            }
            for(const auto& call:unit.indirect_calls)if(inside(call.first,call.last)){
                before[call.first]+="("+scope+"opaque_path=true,(";
                after[call.last]="))"+after[call.last];
            }
            for(const auto& [at,objects]:unit.lifetimes){
                if(at<=t[fn.brace].begin||at>=t[fn.last].begin)continue;
                before[at]+=scope+"begin_locals("+ids(objects)+");";
            }
            for(const auto& clear:unit.clears){
                if(clear.first<t[fn.brace].begin||clear.last>t[fn.last].end)continue;
                before[clear.first]+="("+scope+"clear_value("+object(clear.object)+"),(";
                after[clear.last]="))"+after[clear.last];
            }
        }
        for(const auto& edge:unit.transfers){
            if(edge.first<t[fn.brace].begin||edge.last>t[fn.last].end)continue;
            if(edge.compound&&!totals)continue;
            before[edge.first]=scope+"transfer("+object(edge.object)+","+
                ids(edge.inputs)+","+storage(edge.object)+",("+before[edge.first];
            after[edge.last]+="))";
        }
        if(scalar)for(const auto& value:unit.returned_values)if(inside(value.first,value.last)){
            before[value.first]=binding+".returned("+ids(value.inputs)+",("+before[value.first];
            after[value.last]+="))";
        }
        for(const auto& sink:unit.insertions){
            if(sink.first<t[fn.brace].begin||sink.last>t[fn.last].end)continue;
            before[sink.first]=scope+"emit("+ids(sink.inputs)+",("+before[sink.first];
            auto& suffix=after[sink.last];
            suffix+="))";
        }
    }
    // Only vary the producer of an argument. The same number can appear in
    // a guard, a different declaration or a separate constant expression.
    std::optional<Edit> literal(int from,int to,std::string& issue,bool& ambiguous)const{
        std::optional<Edit> result;
        const auto number="number:"+std::to_string(from);
        std::set<std::string> needed;
        for(auto j=fn.last-1;j>fn.brace;--j){
            if(retry_argument){
                // A backward slice follows local copies and references. A
                // later declaration cannot explain an earlier invocation.
                if(argument_uses.contains(j))needed.insert(t[j].value);
                if(t[j].value!=number&&!identifier(t[j].value))continue;
                auto k=j;
                while(k>fn.brace+1&&(at(k-1,"op:(")||at(k-1,"op:{")||at(k-1,"op:=")))--k;
                if(k==j||!needed.contains(t[k-1].value))continue;
                if(identifier(t[j].value))needed.insert(t[j].value);
            }
            if(t[j].value!=number)continue;
            if(result){
                ambiguous=true;
                issue="No se pudo aislar el dato inicial de main. Revisa qué valor se pasa como argumento.";
                return {};
            }
            result=Edit{t[j].begin,t[j].end,"("+std::to_string(to)+")"};
        }
        if(!result)issue=retry_argument?
            "Pasa como argumento una variable modificable inicializada con el dato solicitado en main.":
            "Conserva en main el dato inicial solicitado para comprobar la validación previa.";
        return result;
    }
    std::string rewrite(std::string_view source,std::size_t start,std::size_t end,
                        std::vector<Edit> edits={})const{
        // A replacement of a complete expression (e.g. the constant control)
        // consumes its inner instrumentation, never part of an adjacent site.
        const auto covered=[&](auto pos){
            return std::ranges::any_of(edits,[&](const auto& e){return e.first<=pos&&pos<e.end;});
        };
        std::map<std::size_t,std::string> inserts;
        for(const auto& [pos,s]:after)if(!covered(pos-1))inserts[pos]+=s;
        // Keep generated qualified names separate from the preceding
        // token, notably the colon in an unspaced conditional expression.
        for(const auto& [pos,s]:before)if(!covered(pos))inserts[pos]+=" "+s;
        for(const auto& e:replacements)if(!covered(e.first))edits.push_back(e);
        for(auto& e:edits)if(auto i=inserts.find(e.first);i!=inserts.end()){
            e.value=i->second+e.value;
            inserts.erase(i);
        }
        for(auto& [pos,s]:inserts)edits.push_back({pos,pos,std::move(s)});
        for(auto& e:edits){e.first-=start;e.end-=start;}
        return apply_edits(source.substr(start,end-start),std::move(edits));
    }
};
} // namespace lgaed::curriculum::cpp_plan
