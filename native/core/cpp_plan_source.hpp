#pragma once
#include "core/cpp_reference_contract.hpp"
#include "core/cpp_project.hpp"
#include <map>

namespace lgaed::curriculum::cpp_plan {
using namespace cpp_function_signature_detail;

// Keep offsets into the *submitted* translation unit. No textual replacement
// of a function name (which would also affect overloads, comments and calls).
struct Site {
    std::string name, result;
    std::vector<Parameter> parameters;
    std::size_t start, open, brace, last;
    bool constant;
};
inline std::string plan_return(Views tokens){
    if(auto known=canonical_return(tokens);!known.empty())return known;
    while(!tokens.empty()&&(tokens.front()=="id:inline"||tokens.front()=="id:static"||
          tokens.front()=="id:extern"))tokens.erase(tokens.begin());
    const_end(tokens);
    strip_std(tokens);
    return exact(tokens,{"id:string"})?"string":"";
}
struct Unit {
    Tokens t;
    std::vector<Site> sites;

    void scan(std::size_t first,std::size_t end,const std::string& prefix,unsigned depth=0) {
        if(depth>32)return;
        for(auto i=first;i<end;++i){
            if(t[i].value.starts_with("directive:")){first=i+1;continue;}
            const bool body=t[i].value=="op:{";
            if(!body&&t[i].value!="op:;")continue;
            auto start=first;
            const auto brace=i,last=body?matching(t,i,end,"op:{","op:}"):i;
            if(last==end)return;
            first=last+1;i=last;
            if(brace==start)continue;
            if(t[start].value=="id:inline"&&start+1<brace&&t[start+1].value=="id:namespace")++start;
            if(t[start].value=="id:namespace"&&body){
                std::string nested;
                for(auto j=start+1;j<brace;++j)if(identifier(t[j].value))nested+=t[j].value.substr(3)+"::";
                if(!nested.empty())scan(brace+1,last,prefix+nested,depth+1);
                continue;
            }
            auto op=start;
            while(op<brace&&t[op].value!="op:(")++op;
            if(op>=brace||op<=start+1||!identifier(t[op-1].value))continue;
            const auto close=matching(t,op,brace,"op:(","op:)");
            if(close==brace)continue;
            auto name=op-1;
            while(name>=start+2&&t[name-1].value=="op:::"&&identifier(t[name-2].value))name-=2;
            std::string full=prefix;
            for(auto j=name;j<op;j+=2)full+=t[j].value.substr(3)+(j+1<op?"::":"");
            if(name<=start)continue;
            auto type=plan_return(views(t,start,name));
            for(auto j=close+1;j<brace;++j)if(t[j].value=="op:->")type=plan_return(views(t,j+1,brace));
            if(type.empty()&&t[name-1].value=="id:auto")type="auto";
            if(type.empty())continue;
            const auto head=views(t,start,name);
            Site site{full,type,{},start,op,brace,last,std::ranges::find(head,"id:constexpr")!=head.end()};
            auto a=op+1;
            if(a+1==close&&t[a].value=="id:void")++a;
            if(a!=close)for(auto j=a;j<=close;++j){
                if(j!=close&&t[j].value!="op:,")continue;
                auto part=views(t,a,j);a=j+1;
                auto p=parameter(part);
                if(!p&&!part.empty()&&identifier(part.back())){
                    const std::string label(part.back().substr(3));part.pop_back();
                    const bool ref=!part.empty()&&part.back()=="op:&";
                    if(ref)part.pop_back();
                    const bool c=const_end(part);
                    if(ref&&c&&int_type(part))p=Parameter{"constIntRef",label};
                    if(!ref&&exact(part,{"id:bool"}))p=Parameter{"boolValue",label};
                }
                site.parameters.push_back(p.value_or(Parameter{}));
            }
            sites.push_back(std::move(site));
        }
    }
    bool read(std::string_view source){
        auto raw=cpp_expression_repair_detail::tokens(source);
        if(!raw||!cpp_expression_repair_detail::source_tokens_valid(*raw))return false;
        for(auto& x:*raw)if(!x.value.starts_with("comment:")){
            if(x.value.starts_with("directive:")){
                // source_tokens_valid has already ruled out macros and
                // trailing non-comment text. Keep the actual header name.
                const auto begin=x.value.find_first_of("<\"");
                const auto end=x.value.find(x.value[begin]=='<'?'>':'"',begin+1);
                x.value="directive:"+x.value.substr(begin,end-begin+1);
            }
            t.push_back(std::move(x));
        }
        scan(0,t.size(),"");
        return true;
    }
    const Site* find(const std::string& name,bool body=true)const{
        const Site* found=nullptr;
        for(const auto& site:sites)if(site.name==name&&(site.brace!=site.last)==body){
            if(found)return nullptr;
            found=&site;
        }
        return found;
    }
    Views skeleton(const std::vector<std::string>& names,bool original)const{
        Views result;
        std::map<std::size_t,std::size_t> skip;
        for(const auto& name:names){
            const auto slot=find(name,!original);
            if(!slot)return {};
            skip[slot->open]=slot->last;
        }
        for(std::size_t i=0;i<t.size();++i){
            if(const auto slot=skip.find(i);slot!=skip.end())i=slot->second;
            else result.push_back(t[i].value);
        }
        return result;
    }
};

inline std::string arguments(const std::vector<int>& values) {
    std::string result;
    for(int v:values){if(!result.empty())result+=",";result+=std::to_string(v);}
    return result;
}

struct Edit {std::size_t first,end;std::string value;};
inline std::string apply_edits(std::string_view source,std::vector<Edit> edits){
    std::ranges::sort(edits,{},&Edit::first);
    std::string result;
    std::size_t cursor=0;
    for(const auto& e:edits){
        if(e.first<cursor||e.end<e.first||e.end>source.size())return {};
        result+=source.substr(cursor,e.first-cursor);result+=e.value;cursor=e.end;
    }
    result+=source.substr(cursor);
    return result;
}

// A source requirement and a successful constant evaluation are separate
// facts. Locate the expression first, then also require it in the compiler.
inline std::optional<Edit> constant_site(const Unit& u,const Site& main,
        const CppPlanFunction& fn,const CppPlanValue& val,bool assertion){
    const auto& t=u.t;
    const auto call=fn.name+"("+arguments(val.arguments)+")";
    const auto expected=std::to_string(val.returns);
    const auto end=assertion?t.size():main.last;
    for(std::size_t i=assertion?0:main.brace+1;i+1<end;++i){
        if(t[i].value!=(assertion?"id:static_assert":"id:constexpr"))continue;
        auto j=i+1;
        if(assertion){
            if(t[j].value!="op:(")continue;
            const auto close=matching(t,j,end,"op:(","op:)");
            if(close>=end)continue;
            std::string expr;
            std::size_t depth=0,limit=j+1;
            for(;limit<close;++limit){
                if(t[limit].value=="op:,"&&!depth)break;
                if(t[limit].value=="op:(")++depth;
                if(t[limit].value=="op:)"&&depth)--depth;
            }
            ++j;
            while(j<limit&&t[j].value=="op:("&&matching(t,j,limit,"op:(","op:)")==limit-1){
                ++j;--limit;
            }
            for(;j<limit;++j){
                expr+=t[j].value.substr(t[j].value.find(':')+1);
            }
            if(expr==call+"=="+expected||expr==expected+"=="+call)return Edit{};
            if(fn.return_type=="bool"){
                const std::string b=val.returns?"true":"false";
                if(expr==call+"=="+b||expr==b+"=="+call||expr==(val.returns?call:"!"+call))return Edit{};
            }
        }else{
            for(;j<end&&t[j].value!="op:;";++j){
                if(j==i+1||!(t[j-1].value=="op:="||t[j-1].value=="op:{"||t[j-1].value=="op:("))continue;
                std::string expr;
                for(auto k=j;k<end&&expr.size()<call.size();++k){
                    expr+=t[k].value.substr(t[k].value.find(':')+1);
                    if(expr==call)return Edit{t[j].begin,t[k].end,
                        fn.return_type=="bool"?"(!"+call+")":"("+call+"+1)"};
                }
            }
        }
    }
    return {};
}

// Retain one token stream per compiled file. A declaration in a header
// or a definition in an omitted source cannot satisfy a requested call.
struct Program {
    std::map<std::string,Unit> units;
    std::map<std::string,std::string> locations;
    std::optional<CppProcedurePlan> resolved;
    const Unit& owner(const std::string& name)const{return units.at(locations.at(name));}
};
inline bool has_local_import(const Unit& unit,const Site& entry,const std::string& name){
    const auto& t=unit.t;
    for(auto i=entry.brace+1;i<entry.last;++i){
        if(t[i].value!="id:using")continue;
        auto j=i+1;
        bool selected=false;
        while(j<entry.last){
            if(t[j].value=="op:::")++j;
            std::string imported;
            while(j<entry.last&&(identifier(t[j].value)||t[j].value=="op:::")){
                imported+=t[j].value.substr(3);
                ++j;
            }
            selected|=imported==name;
            if(t[j].value!="op:,")break;
            ++j;
        }
        if(!selected||t[j].value!="op:;")continue;
        const auto simple="id:"+name.substr(name.rfind("::")+2);
        unsigned nested=0;
        for(++j;j<entry.last;++j){
            if(t[j].value=="op:{")++nested;
            if(t[j].value=="op:}"){
                if(!nested)break;
                --nested;
            }
            if(t[j].value==simple&&t[j+1].value=="op:("&&t[j-1].value!="op:::"&&
               t[j-1].value!="op:."&&t[j-1].value!="op:->")return true;
        }
    }
    return false;
}
inline bool same_program(std::string_view original,std::string_view current){
    if(original==current)return true;
    const auto a=cpp_expression_repair_detail::tokens(original);
    const auto b=cpp_expression_repair_detail::tokens(current);
    if(!a||!b)return false;
    const auto code=[](const auto& stream){
        Views result;
        for(const auto& x:stream)if(!x.value.starts_with("comment:"))result.push_back(x.value);
        return result;
    };
    return code(*a)==code(*b);
}
// A role may leave the local spelling to the student. Resolve it before
// matching source constraints or generating calls, without changing the
// authored plan, its evidence identifiers or its progress seal.
inline std::string_view enclosing_namespace(std::string_view name){
    const auto separator=name.rfind("::");
    return separator==name.npos?std::string_view{}:name.substr(0,separator);
}
inline std::string definition_location(const CppPlanFunction& fn){
    std::string location;
    const auto space=enclosing_namespace(fn.name);
    if(!space.empty())location+=" en el espacio de nombres "+std::string(space);
    if(!fn.file.empty())location+=(space.empty()?" en el archivo ":" del archivo ")+fn.file;
    return location;
}
inline std::string resolve_roles(Program& program,const CppProcedurePlan& plan){
    if(std::ranges::none_of(plan.functions,&CppPlanFunction::match_by_signature))return {};
    auto& resolved=program.resolved.emplace(plan);
    std::map<std::string,std::string> names{{"main","main"}};
    std::set<std::string> used;
    for(auto& fn:resolved.functions){
        const auto role=fn.name;
        if(fn.match_by_signature){
            const Site* candidate=nullptr;
            for(const auto& [path,unit]:program.units){
                if(!fn.file.empty()&&fn.file!=path)continue;
                for(const auto& site:unit.sites){
                    if(site.brace==site.last||site.name=="main"||
                       enclosing_namespace(site.name)!=enclosing_namespace(role)||
                       (site.result!=fn.return_type&&site.result!="auto")||
                       !std::ranges::equal(site.parameters,fn.parameters,{},&Parameter::type))continue;
                    if(candidate)return "Hay varias funciones con la firma solicitada"+definition_location(fn)+
                        ". Revisa cuál debe cumplir la tarea de "+role+".";
                    candidate=&site;
                }
            }
            if(!candidate)return "Falta una función con la firma solicitada para "+role+definition_location(fn)+
                ". Revisa el tipo de retorno y los parámetros. Puedes elegir el nombre de la función.";
            fn.name=candidate->name;
        }
        if(!used.insert(fn.name).second)return "Dos funciones del plan coinciden con la misma definición.";
        names.emplace(role,fn.name);
    }
    for(auto& relation:resolved.relations)relation.function=names.at(relation.function);
    for(auto& trial:resolved.cases)for(auto& call:trial.calls){
        call.function=names.at(call.function);
        call.caller=names.at(call.caller);
    }
    return {};
}

inline bool check_source(Program& program,const CppProjectFiles& files,const CppReferenceCheck& ref,
        std::vector<Edit>& constants,std::string* feedback){
    const auto reject=[&](std::string message){if(feedback)*feedback=std::move(message);return false;};
    const auto& selected=ref.procedure.source_files;
    const auto compiled=[&](const auto& path){
        return selected.empty()?path.empty():std::ranges::find(selected,path)!=selected.end();
    };
    for(const auto& [path,text]:files)if(compiled(path)){
        auto& unit=program.units[path];
        if(!unit.read(text))return reject("Usa definiciones directas e inclusiones de cabeceras para poder comprobar las llamadas.");
    }
    if(auto issue=resolve_roles(program,ref.procedure);!issue.empty())return reject(std::move(issue));
    const auto& plan=program.resolved?*program.resolved:ref.procedure;
    for(const auto& [path,unit]:program.units){
        for(const auto& site:unit.sites)if(site.brace!=site.last){
            if(site.name!="main"&&std::ranges::none_of(plan.functions,[&](const auto& f){return f.name==site.name;}))continue;
            if(!program.locations.emplace(site.name,path).second)
                return reject("Hay varias definiciones de la función "+site.name+". Conserva una sola definición.");
        }
    }
    if(!program.locations.contains("main"))return reject("Define main en uno de los archivos que se compilan.");
    const auto& client=program.owner("main");
    const auto entry=client.find("main");
    if(!entry||!entry->parameters.empty())return reject("Usa una definición de main sin parámetros para comprobar el procedimiento.");
    std::map<std::string,Unit> original;
    const auto check_template=[&](const std::string& path,const std::string& text){
        const auto current=std::ranges::find(files,path,&CppProjectFiles::value_type::first);
        if(current==files.end())return false;
        if(!compiled(path))return ref.preserve=="none"||same_program(text,current->second);
        auto& initial=original[path];
        if(!initial.read(text))return false;
        const auto& unit=program.units.at(path);
        if(ref.preserve=="program")return views(initial.t,0,initial.t.size())==views(unit.t,0,unit.t.size());
        if(ref.preserve=="slots"){
            std::vector<std::string> names;
            for(const auto& fn:plan.functions)if(!fn.preserve&&unit.find(fn.name))names.push_back(fn.name);
            const auto fixed=initial.skeleton(names,true);
            return (names.empty()||!fixed.empty())&&fixed==unit.skeleton(names,false);
        }
        return true;
    };
    const auto wrong_template=[&]{return reject(ref.preserve=="slots"?
        "Completa cada función en el lugar de su declaración y conserva el resto del programa, incluido main.":
        "Conserva las instrucciones del programa de observación. Puedes cambiar espacios y comentarios.");};
    if(!ref.template_source.empty()&&!check_template("",ref.template_source))return wrong_template();
    for(const auto& [path,text]:plan.project_files)if(!check_template(path,text))return wrong_template();
    if(plan.prohibit_using_namespace)for(const auto& [path,unit]:program.units){
        for(std::size_t i=1;i<unit.t.size();++i)
            if(unit.t[i-1].value=="id:using"&&unit.t[i].value=="id:namespace")
                return reject("Importa solo el nombre que necesitas dentro de main.");
    }
    bool require_using=false,imported=false;
    for(const auto& fn:plan.functions){
        if(!program.locations.contains(fn.name))
            return reject("Falta la definición de la función "+fn.name+". Escribe su cuerpo"+
                definition_location(fn)+" para que el programa pueda llamarla.");
        const auto& path=program.locations.at(fn.name);
        if(!fn.file.empty()&&fn.file!=path)return reject("La función "+fn.name+
            " está definida en otro archivo. Mueve su definición a "+fn.file+".");
        const auto& u=program.owner(fn.name);
        const auto site=u.find(fn.name);
        if(fn.local_using){
            require_using=true;
            imported|=has_local_import(client,*entry,fn.name);
        }
        if((site->result!=fn.return_type&&site->result!="auto")||site->parameters.size()!=fn.parameters.size())
            return reject("Revisa el tipo de retorno y la cantidad de parámetros de "+fn.name+".");
        for(std::size_t i=0;i<fn.parameters.size();++i)
            if(site->parameters[i].type!=fn.parameters[i]||site->parameters[i].name.empty())
                return reject("Revisa el parámetro "+std::to_string(i+1)+" de "+fn.name+
                    ". Comprueba su tipo y si debe recibirse por valor o por referencia.");
        if(fn.preserve){
            if(!original.contains(path))return reject("Conserva la ubicación de "+fn.name+".");
            const auto& initial=original.at(path);
            const auto old=initial.find(fn.name);
            if(!old||views(initial.t,old->start,old->last+1)!=views(u.t,site->start,site->last+1))
                return reject("Conserva la definición proporcionada de "+fn.name+".");
        }
        if(fn.is_constexpr&&!site->constant)return reject("Declara "+fn.name+" como constexpr.");
        if(fn.loop){
            const auto body=views(u.t,site->brace+1,site->last);
            if(std::ranges::none_of(body,[](auto token){return token=="id:for"||token=="id:while";}))
                return reject("Incluye el bucle solicitado dentro de "+fn.name+".");
        }
        for(const auto& assertion:fn.assertions)if(std::ranges::none_of(program.units,[&](const auto& file){
            return constant_site(file.second,*entry,fn,assertion,true).has_value();
        }))
            return reject("Comprueba las llamadas a "+fn.name+" con los static_assert solicitados.");
        for(const auto& value:fn.constant_calls){
            auto edit=constant_site(client,*entry,fn,value,false);
            if(!edit)return reject("Inicializa el objeto constexpr de main con la llamada solicitada a "+fn.name+".");
            constants.push_back(*edit);
        }
    }
    if(require_using&&!imported)return reject("Usa una declaración using local en main y llama a la función por su nombre corto.");
    return true;
}
} // namespace lgaed::curriculum::cpp_plan
