#pragma once
#include "core/cpp_plan_probe.hpp"
#include <filesystem>

// Each header is consumed in a different translation unit, without the
// instrumentation prelude, the learner's main or any other client header.
// All changes here are made only to copies of the submitted project.
namespace lgaed::curriculum::cpp_plan::interfaces {
inline std::optional<std::size_t> guard_end(const std::vector<Token>& tokens,const std::string& name){
    // Check that the named guard encloses the whole interface. A definition
    // under a nested conditional also has to be active in the isolated client.
    bool opened=false,defined=false,closed=false;
    unsigned depth=0;
    std::size_t end=0;
    for(const auto& token:tokens){
        if(token.value.starts_with("comment:"))continue;
        const auto parts=directive(token);
        if(closed)return {};
        if(!opened){
            if(parts==Words{"pragma","once"})continue;
            if(parts!=Words{"ifndef",name}&&parts!=Words{"if","!","defined",name}&&
               parts!=Words{"if","!","defined","(",name,")"})return {};
            opened=true;depth=1;
            continue;
        }
        if(parts.empty()){
            if(!defined)return {};
            continue;
        }
        const auto& op=parts.front();
        if(op=="endif"){closed=--depth==0;if(closed)end=token.begin;continue;}
        if(op=="if"||op=="ifdef"||op=="ifndef"){++depth;continue;}
        if(depth==1&&(op=="else"||op.starts_with("elif")))return {};
        if(op=="define"&&parts.size()>=2&&parts[1]==name)defined=true;
        if(op=="include"&&!defined)return {};
    }
    if(closed&&defined)return end;
    return {};
}

struct Client {
    std::string path,header,source;
    std::map<std::size_t,std::string> declarations;
};
struct Probe {
    CppProjectFiles files;
    std::vector<std::string> sources;
    std::vector<Client> clients;
    std::vector<std::string> controls;
    std::vector<std::pair<std::string,std::string>> markers;
    std::string invalid_guard;
    bool unavailable=false;
};

inline std::string marker(const std::string& name){
    return "\n#pragma message(\""+name+"\")\n";
}
inline std::string guard_hint(const CppPlanHeader& h){
    return "Revisa la guarda de "+h.file+". Abre la cabecera con #ifndef "+h.guard+
        ", define la misma macro con #define dentro de la guarda y ciérrala con #endif después de todo el contenido.";
}
inline std::string declaration_hint(const std::string& file,const std::string& name){
    return "Otro cliente que solo incluya "+file+" necesita encontrar allí la declaración de "+name+
        ". Comprueba su nombre, el tipo de retorno y los parámetros en esa cabecera.";
}

inline void require_types(Probe& probe,const CppProcedurePlan& plan,const CppPlanHeader& h,
                          const std::string& id,Client& client,std::string& text){
    for(const auto& name:h.declarations){
        const auto fn=std::ranges::find(plan.functions,name,&CppPlanFunction::name);
        if(fn==plan.functions.end()){probe.unavailable=true;return;}
        std::string args;
        for(const auto& param:fn->parameters){
            if(!args.empty())args+=",";
            args+=type_of(param);
        }
        const auto result=fn->return_type=="string"?"::std::string":fn->return_type;
        const auto variable=id+"_decl"+std::to_string(client.declarations.size());
        client.declarations.emplace(1+std::ranges::count(text,'\n'),name);
        // A typed address forces overload resolution and a real link against
        // the selected sources. A declaration copied into main is invisible.
        text+=result+" (*"+variable+")("+args+") = &::"+name+";\n";
    }
}

inline void add_client(Probe& probe,const CppProcedurePlan& plan,const CppPlanHeader& h,const std::string& id){
    const auto file=std::ranges::find(probe.files,h.file,&File::first);
    if(file==probe.files.end()){probe.unavailable=true;return;}
    Client client{id+".cpp",h.file,{},{}};
    std::string text=h.declarations.empty()&&h.guard.empty()?"":"#include \""+h.file+"\"\n";
    if(!h.guard.empty()){
        const auto active=id+"_guard";
        probe.markers.emplace_back(active,guard_hint(h));
        text+="#ifdef "+h.guard+marker(active)+"#endif\n";
    }
    require_types(probe,plan,h,id,client,text);
    if(!h.guard.empty())text+="#include \""+h.file+"\"\n";
    probe.controls.push_back(id+"_end");
    text+=marker(probe.controls.back());
    probe.sources.push_back(client.path);
    probe.files.emplace_back(client.path,std::move(text));
    probe.clients.push_back(std::move(client));
}

// Resolve literal names as for the project /I option. Quoted includes
// search the including file's directory first. Preserve UTF-8 paths.
inline bool targets(const CppProjectFiles& files,const Token& token,
                    const std::string& source,const std::string& header){
    if(!token.value.starts_with("directive:"))return false;
    const auto path=[](std::string_view s){
        return std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(s.data()),s.size()));
    };
    const auto normalized=[](const auto& input){
        const auto text=input.lexically_normal().generic_u8string();
        return std::string(reinterpret_cast<const char*>(text.data()),text.size());
    };
    const auto name=path(std::string_view(token.value).substr(11,token.value.size()-12));
    auto resolved=normalized(name);
    if(token.value[10]=='"'){
        const auto local=normalized(path(source).parent_path()/name);
        if(cpp_project_contains_path(files,local))resolved=local;
    }
    return cpp_project_contains_path({{header,{}}},resolved);
}

using Insertions=std::map<std::string,std::map<std::size_t,std::string>>;
inline void observe_include(Probe& p,Insertions& edits,const CppProcedurePlan& plan,const CppPlanHeader& h,
                            const std::string& id,const std::string& source,const Unit& unit){
    const auto tag=id+"_include_"+std::to_string(p.markers.size())+"_ok";
    p.markers.emplace_back(tag,"En "+source+" incluye "+h.file+
        " mediante un #include activo antes de definir las funciones. Así el compilador podrá contrastarlas con la declaración compartida.");
    auto limit=unit.t.size();
    for(const auto& site:unit.sites)if(site.brace!=site.last&&
       (site.name=="main"||std::ranges::find(h.declarations,site.name)!=h.declarations.end()))
        limit=std::min(limit,site.start);

    // Check in this translation unit too. The isolated client might see a
    // declaration disabled locally by a preprocessing switch in the source.
    std::string witness=marker(tag);
    if(!h.declarations.empty()){
        Client client{tag+".hpp",h.file,source,{}};
        std::string text;
        require_types(p,plan,h,tag,client,text);
        witness+="#include <"+client.path+">\n";
        p.files.emplace_back(client.path,std::move(text));
        p.clients.push_back(std::move(client));
    }
    witness="\n#ifndef "+tag+"_done\n#define "+tag+"_done\n"+witness+"#endif\n";
    if(!h.guard.empty())witness="\n#ifdef "+id+"_seen\n"+witness+"#endif\n";
    for(std::size_t i=0;i<limit;++i)if(targets(p.files,unit.t[i],source,h.file))
        edits[source][unit.t[i].end]+=witness;
}
inline Probe prepare(const CppProjectFiles& files,const std::vector<std::string>& sources,
                     const std::vector<CppReferenceCheck>& refs,const std::string& nonce){
    Probe p;
    p.files=files;
    Insertions insertions;
    std::map<std::string,Unit> scanned;
    for(const auto& ref:refs)for(const auto& h:ref.procedure.headers){
        const auto id=nonce+"_"+std::to_string(p.controls.size());
        if(cpp_project_contains_path(files,id+".cpp")){p.unavailable=true;return p;}
        add_client(p,ref.procedure,h,id);
        const auto header=std::ranges::find(files,h.file,&File::first);
        if(header==files.end()){p.unavailable=true;return p;}
        if(!h.guard.empty()){
            const auto tokens=cpp_expression_repair_detail::tokens(header->second);
            if(!tokens&&!header->second.empty())p.unavailable=true;
            else if(auto end=tokens?guard_end(*tokens,h.guard):std::nullopt)
                insertions[h.file][*end]+="\n#define "+id+"_seen\n";
            else p.invalid_guard=guard_hint(h);
        }
        for(const auto& source:h.included_by){
            const auto item=std::ranges::find(files,source,&File::first);
            if(item==files.end()||std::ranges::find(sources,source)==sources.end()){
                p.unavailable=true;continue;
            }
            auto [unit,added]=scanned.try_emplace(source);
            if(added&&!item->second.empty()&&!unit->second.read(item->second,true)){
                p.unavailable=true;continue;
            }
            observe_include(p,insertions,ref.procedure,h,id,source,unit->second);
        }
    }
    for(auto& [path,changes]:insertions){
        auto& text=std::ranges::find(p.files,path,&File::first)->second;
        for(auto it=changes.rbegin();it!=changes.rend();++it)text.insert(it->first,it->second);
    }
    p.sources.insert(p.sources.end(),sources.begin(),sources.end());
    return p;
}
} // namespace lgaed::curriculum::cpp_plan::interfaces
