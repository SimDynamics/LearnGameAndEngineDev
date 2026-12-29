#pragma once
#include "core/cpp_plan_flow.hpp"

namespace lgaed::curriculum::cpp_plan {
// Student-defined helpers are transparent to curricular roles. Follow
// direct, resolved calls, including overloads and forward declarations.
struct HelperGraph {
    struct Body {
        std::string path;
        std::shared_ptr<const SemanticUnit> facts;
        const SemanticUnit::Definition* definition;
        unsigned globals;
    };
    FlowSites::Helpers ids;
    std::map<std::string,Body> bodies;
    bool link(const CppProjectFiles& files,const Program& program,const SemanticUnit& main,
              std::size_t first,std::size_t end){
        std::vector<std::string> todo;
        const auto visit=[&](const SemanticUnit& unit,std::size_t start,std::size_t last){
            for(const auto& call:unit.invocations){
                if(call.first<start||call.last>last||call.symbol.empty()||
                   program.locations.contains(call.name))continue;
                if(ids.emplace(call.symbol,static_cast<unsigned>(ids.size()+1)).second)
                    todo.push_back(call.symbol);
            }
        };
        visit(main,first,end);
        if(todo.empty())return true;
        unsigned offset=0;
        for(const auto& [path,unit]:program.units){
            auto facts=resolve_unit(files,path);
            if(!facts->valid)return false;
            // Globals in the main unit keep their original offsets. The
            // others use a disjoint range shared across activations.
            const bool client=path==program.locations.at("main");
            for(const auto& def:facts->definitions)
                bodies.try_emplace(def.symbol,Body{path,facts,&def,client?0u:0x30000000u+offset});
            if(!client)offset+=static_cast<unsigned>(unit.t.empty()?1:unit.t.back().end+1);
        }
        for(std::size_t i=0;i<todo.size();++i){
            const auto it=bodies.find(todo[i]);
            if(it==bodies.end())continue;
            const auto& b=it->second;
            visit(*b.facts,b.definition->first,b.definition->last);
        }
        return true;
    }
    bool instrument(const CppProjectFiles& files,const Program& program,const std::string& ns,
                    const CppProcedurePlan& plan,const std::map<std::string,std::string>& roles,
                    std::map<std::string,std::vector<Edit>>& edits)const{
        const auto scope="::"+ns+"::",binding=ns+"_binding";
        for(const auto& [symbol,id]:ids){
            const auto it=bodies.find(symbol);
            if(it==bodies.end())continue;
            const auto& b=it->second;
            const auto& def=*b.definition;
            const auto& unit=program.units.at(b.path);
            const auto text=std::string_view(std::ranges::find(files,b.path,&CppProjectFiles::value_type::first)->second);
            Site site{};
            const auto token=[&](unsigned pos){
                const auto at=std::ranges::lower_bound(unit.t,pos,{},[](const auto& t){return t.begin;});
                return static_cast<std::size_t>(at-unit.t.begin());
            };
            site.brace=token(def.first);site.last=token(def.last-1);
            if(site.brace>=site.last||site.last>=unit.t.size()||
               unit.t[site.brace].begin!=def.first||unit.t[site.last].end!=def.last)return false;
            FlowSites flow(unit,site,ns);
            flow.client_calls(*b.facts,plan,roles,binding);
            flow.fields(*b.facts,true,ids,binding,def.scalar,b.globals);
            const auto body=flow.rewrite(text,def.first,def.last);
            if(body.empty())return false;
            std::string params;
            for(const auto& p:def.parameters)
                params+="{"+std::to_string(p.id)+","+(p.reference?"true":"false")+","+
                    (p.writable?"true":"false")+"},";
            const auto inside=[&](unsigned pos){return def.first<pos&&pos<def.last;};
            const bool indirect=std::ranges::any_of(b.facts->unsupported_writes,inside)||
                                std::ranges::any_of(b.facts->opaque_bindings,inside);
            // Keep the original body for constant evaluation, direct
            // function trials and calls outside the instrumented client.
            auto wrapper="{if(::std::is_constant_evaluated()||!"+scope+"expected_helper("+
                std::to_string(id)+"))"+std::string(text.substr(def.first,def.last-def.first))+
                "else {"+scope+"Binding "+binding+"{"+params+"};\n"+
                (indirect?scope+"opaque_path=true;\n":"")+body+"}}";
            edits[b.path].push_back({def.first,def.last,std::move(wrapper)});
        }
        return true;
    }
};
} // namespace lgaed::curriculum::cpp_plan
