#pragma once
#include "core/cpp_reference_contract.hpp"
#include "core/cpp_plan_directives.hpp"
#include "core/cpp_plan_semantics.hpp"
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
            // A body with an unfamiliar return type is still a definition.
            // Retain its offsets so the semantic provider can resolve aliases
            // or report a different type, rather than claiming it is absent.
            if(type.empty()&&!body)continue;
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
    bool read(std::string_view source,bool conditional_includes=false){
        auto raw=cpp_expression_repair_detail::tokens(source);
        if(!raw||(!cpp_expression_repair_detail::source_tokens_valid(*raw)&&
           !(conditional_includes&&interfaces::only_conditional_includes(*raw))))return false;
        for(auto& x:*raw)if(!x.value.starts_with("comment:")){
            if(x.value.starts_with("directive:")){
                if(!cpp_expression_repair_detail::include_directive(x.value))continue;
                // The checks above have already ruled out macros and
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

// Compare a complete operand, never a substring of a compound assertion.
// Only parentheses enclosing the entire current range are transparent.
// The compiler separately evaluates every requested call in the probe.
struct ConstantExpression {
    const Tokens& t;
    std::size_t first,end;

    ConstantExpression grouped()const{
        auto a=first,b=end;
        while(a<b&&t[a].value=="op:("&&matching(t,a,b,"op:(","op:)")==b-1){
            ++a;--b;
        }
        return {t,a,b};
    }
    std::size_t separator(std::string_view token)const{
        for(auto i=first;i<end;++i){
            if(t[i].value==token)return i;
            if(t[i].value=="op:(")i=matching(t,i,end,"op:(","op:)");
        }
        return end;
    }
    bool literal(int expected,bool boolean)const{
        const auto part=grouped();
        if(part.first==part.end)return false;
        const auto& head=t[part.first].value;
        if(boolean&&part.first+1==part.end&&head==(expected?"id:true":"id:false"))return true;
        const bool negative=head=="op:-";
        const auto number=ConstantExpression{t,part.first+(negative||head=="op:+"),part.end}.grouped();
        const auto value=static_cast<long long>(expected);
        return number.first+1==number.end&&
            t[number.first].value=="number:"+std::to_string(negative?-value:value);
    }
    // A local callable or function pointer can shadow an unqualified name.
    // Never infer identity from the value it returns. Skip completed scopes.
    bool shadowed(std::size_t at)const{
        std::size_t depth=0;
        for(auto j=at;j>1;){
            const auto& token=t[--j].value;
            if(token=="op:}"||token=="op:%>"){++depth;continue;}
            if((token=="op:{"||token=="op:<%")&&depth){--depth;continue;}
            if(depth||token!=t[at].value||t[j-1].value=="op:::")continue;
            const auto& before=t[j-1].value;
            const auto& after=t[j+1].value;
            if(after=="op:="||after=="op:{"||
               (after=="op:)"&&j+2<t.size()&&t[j+2].value=="op:("&&
                (before=="op:*"||before=="op:&"||before=="id:const")))
                return true;
        }
        return false;
    }
    bool call(const CppPlanFunction& fn,const CppPlanValue& val)const{
        const auto expr=grouped();
        if(expr.first==expr.end||t[expr.end-1].value!="op:)")return false;
        auto i=expr.first;
        if(t[i].value=="op:(")i=matching(t,i,expr.end,"op:(","op:)")+1;
        else while(i<expr.end&&(identifier(t[i].value)||t[i].value=="op:::"))++i;
        if(i>=expr.end||t[i].value!="op:("||
           matching(t,i,expr.end,"op:(","op:)")!=expr.end-1)return false;
        const auto callee=ConstantExpression{t,expr.first,i}.grouped();
        std::string name;
        for(auto j=callee.first;j<callee.end;++j){
            if(j==callee.first&&t[j].value=="op:::")continue;
            const bool component=(callee.end-j)%2==1;
            if(component?!identifier(t[j].value):t[j].value!="op:::")return false;
            name+=t[j].value.substr(3);
        }
        if(name!=fn.name||fn.parameters.size()!=val.arguments.size())return false;
        if(callee.end-callee.first==1&&shadowed(callee.first))return false;
        ++i;
        const auto close=expr.end-1;
        for(std::size_t k=0;k<val.arguments.size();++k){
            if(k){
                if(i==close||t[i].value!="op:,")return false;
                ++i;
            }
            const auto stop=ConstantExpression{t,i,close}.separator("op:,");
            if(!ConstantExpression{t,i,stop}.literal(val.arguments[k],fn.parameters[k]=="boolValue"))
                return false;
            i=stop;
        }
        return i==close;
    }
    bool assertion(const CppPlanFunction& fn,const CppPlanValue& val)const{
        // A top-level comma introduces the optional diagnostic string.
        const auto condition=ConstantExpression{t,first,separator("op:,")}.grouped();
        const auto eq=condition.separator("op:==");
        const bool boolean=fn.return_type=="bool";
        if(eq<condition.end){
            const ConstantExpression left{t,condition.first,eq},right{t,eq+1,condition.end};
            return (left.call(fn,val)&&right.literal(val.returns,boolean))||
                   (right.call(fn,val)&&left.literal(val.returns,boolean));
        }
        if(!boolean||condition.first==condition.end)return false;
        if(val.returns)return condition.call(fn,val);
        const auto& op=t[condition.first].value;
        return (op=="op:!"||op=="id:not")&&
            ConstantExpression{t,condition.first+1,condition.end}.call(fn,val);
    }
};

inline bool has_assertion(const Unit& unit,const CppPlanFunction& fn,const CppPlanValue& val){
    const auto& t=unit.t;
    const auto definition=fn.assertion_placement?unit.find(fn.name):nullptr;
    const auto entry=fn.assertion_placement?unit.find("main"):nullptr;
    if(fn.assertion_placement&&(!definition||!entry))return false;
    std::size_t depth=0;
    for(std::size_t i=0;i+1<t.size();++i){
        const auto& token=t[i].value;
        if(token=="op:{"||token=="op:<%")++depth;
        if((token=="op:}"||token=="op:%>")&&depth)--depth;
        if(token!="id:static_assert"||t[i+1].value!="op:(")continue;
        if(fn.assertion_placement&&(depth||i<=definition->last||i>=entry->start))continue;
        const auto close=matching(t,i+1,t.size(),"op:(","op:)");
        if(close<t.size()&&ConstantExpression{t,i+2,close}.assertion(fn,val))return true;
    }
    return false;
}

inline std::optional<Edit> constant_site(const Unit& u,const Site& main,
        const CppPlanFunction& fn,const CppPlanValue& val){
    const auto& t=u.t;
    for(auto i=main.brace+1;i+1<main.last;++i){
        if(t[i].value!="id:constexpr")continue;
        for(auto j=i+2;j<main.last&&t[j].value!="op:;";++j){
            if(!(t[j-1].value=="op:="||t[j-1].value=="op:{"||t[j-1].value=="op:("))continue;
            auto open=j;
            if(t[open].value=="op:(")open=matching(t,open,main.last,"op:(","op:)")+1;
            else while(open<main.last&&(identifier(t[open].value)||t[open].value=="op:::"))++open;
            if(open==j||open>=main.last||t[open].value!="op:(")continue;
            const auto close=matching(t,open,main.last,"op:(","op:)");
            if(close==main.last||!ConstantExpression{t,j,close+1}.call(fn,val))continue;
            const auto call=fn.name+"("+arguments(val.arguments)+")";
            return Edit{t[j].begin,t[close].end,fn.return_type=="bool"?"(!"+call+")":"("+call+"+1)"};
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
// libclang spells canonical types with implementation-dependent spacing and
// optional elaborated type specifiers. Preserve qualifiers and non-default
// template arguments. MSVC still checks the complete function pointer type.
inline std::string signature_type(std::string text){
    for(const std::string_view tag:{"class ","struct "}){
        for(auto at=text.find(tag);at!=text.npos;at=text.find(tag,at))text.erase(at,tag.size());
    }
    for(std::size_t i=0;i+1<text.size();){
        if(text[i]==' '&&(text[i+1]=='*'||text[i+1]=='&'||text[i+1]=='>'||(i&&text[i-1]==',')))text.erase(i,1);
        else ++i;
    }
    if(text=="std::basic_string<char>"||
       text=="std::basic_string<char,std::char_traits<char>,std::allocator<char>>")return "std::string";
    if(text=="const std::vector<int,std::allocator<int>>&")return "const std::vector<int>&";
    return text;
}
inline std::string signature_parameter(const std::string& type){
    if(type=="int"||type=="const int")return "intValue";
    if(type=="bool"||type=="const bool")return "boolValue";
    if(type=="int&")return "intRef";
    if(type=="const int&")return "constIntRef";
    if(type=="const std::vector<int>&")return "constIntVectorRef";
    return {};
}
inline bool resolve_signatures(Unit& unit,const CppProjectFiles& files,const std::string& path,
                               const CppProcedurePlan& plan){
    std::shared_ptr<const SemanticUnit> facts;
    for(auto& site:unit.sites){
        if(site.brace==site.last||site.name=="main")continue;
        const bool unknown_parameter=std::ranges::any_of(site.parameters,[](const auto& p){return p.type.empty();});
        // An unqualified "string" can also be a user-defined alias.
        const bool ambiguous=!path.empty()&&(site.result=="auto"||(site.result=="string"&&
            std::ranges::none_of(views(unit.t,site.start,site.open),[](auto t){return t=="id:std";})));
        if(!site.result.empty()&&!ambiguous&&!unknown_parameter)continue;
        if(std::ranges::none_of(plan.functions,[&](const auto& fn){
            if(!fn.match_by_signature)return fn.name==site.name;
            return (fn.file.empty()||fn.file==path)&&enclosing_namespace(fn.name)==enclosing_namespace(site.name);
        }))continue;
        if(!facts)facts=resolve_unit(files,path);
        const auto found=facts->signatures.find(static_cast<unsigned>(unit.t[site.brace].begin));
        if(!facts->valid||found==facts->signatures.end()||found->second.name!=site.name){
            if(!site.result.empty()&&!unknown_parameter)continue; // existing MSVC signature check
            return false;
        }
        const auto& signature=found->second;
        const auto result=signature_type(signature.result);
        if(result.empty())return false;
        site.result=result=="std::string"?"string":result;
        site.parameters.clear();
        for(const auto& [type,name]:signature.parameters)
            site.parameters.push_back({signature_parameter(signature_type(type)),name});
    }
    return true;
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
    for(auto& group:resolved.call_forms){
        group.caller=names.at(group.caller);
        for(auto& fn:group.functions)fn=names.at(fn);
    }
    for(auto& total:resolved.local_totals)total.function=names.at(total.function);
    for(auto& edge:resolved.argument_origins){
        edge.caller=names.at(edge.caller);
        edge.function=names.at(edge.function);
    }
    for(auto& trial:resolved.cases)for(auto& call:trial.calls){
        call.function=names.at(call.function);
        call.caller=names.at(call.caller);
    }
    return {};
}

inline bool check_source(Program& program,const CppProjectFiles& files,const CppReferenceCheck& ref,
        std::vector<Edit>& constants,std::string* feedback,bool* observation_unavailable=nullptr){
    const auto reject=[&](std::string message){if(feedback)*feedback=std::move(message);return false;};
    const auto unsupported=[&](std::string message){
        if(observation_unavailable)*observation_unavailable=true;
        return reject(std::move(message));
    };
    const auto& selected=ref.procedure.source_files;
    const auto compiled=[&](const auto& path){
        return selected.empty()?path.empty():std::ranges::find(selected,path)!=selected.end();
    };
    for(const auto& [path,text]:files)if(compiled(path)){
        auto& unit=program.units[path];
        if(!unit.read(text,!ref.procedure.headers.empty()))return unsupported("No se pudo analizar la estructura de las funciones.");
        if(!resolve_signatures(unit,files,path,ref.procedure))
            return unsupported("No se pudo determinar la firma de una función del programa.");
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
    if(!entry||!entry->parameters.empty())return unsupported("No se pudo observar esta forma de main.");
    std::map<std::string,Unit> original;
    const auto check_template=[&](const std::string& path,const std::string& text){
        const auto current=std::ranges::find(files,path,&CppProjectFiles::value_type::first);
        if(current==files.end())return false;
        if(!compiled(path))return ref.preserve=="none"||same_program(text,current->second);
        auto& initial=original[path];
        if(!initial.read(text,!ref.procedure.headers.empty()))return false;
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
    // Whole-project and per-file protection share the authenticated token
    // comparison used for file-specific feedback in the runner.
    if(ref.preserve=="program"){
        const auto match=interfaces::fixed_mismatch(files,ref);
        if(!match)return unsupported("No se pudo comparar el programa proporcionado.");
        if(!match->empty())return wrong_template();
    }
    if(ref.preserve=="slots"||std::ranges::any_of(plan.functions,[](const auto& f){return f.preserve;}))
        for(const auto& [path,text]:plan.project_files)if(!check_template(path,text))return wrong_template();
    if(plan.prohibit_using_namespace)for(const auto& [path,unit]:program.units){
        for(std::size_t i=1;i<unit.t.size();++i)
            if(unit.t[i-1].value=="id:using"&&unit.t[i].value=="id:namespace")
                return reject("Importa solo el nombre que necesitas dentro de main.");
    }
    const bool semantic_using=cpp_plan_using_in_calls(plan);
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
        if(fn.local_using&&!semantic_using){
            require_using=true;
            imported|=has_local_import(client,*entry,fn.name);
        }
        if(site->result!=fn.return_type&&site->result!="auto"){
            const auto display=[](const std::string& type){return type=="string"?"std::string":type;};
            return reject("La función "+fn.name+" debe devolver "+display(fn.return_type)+
                ", pero su definición devuelve "+display(site->result)+". Revisa el tipo de retorno.");
        }
        if(site->parameters.size()!=fn.parameters.size())
            return reject("Revisa la cantidad de parámetros de "+fn.name+".");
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
            return has_assertion(file.second,fn,assertion);
        }))
            return reject("Comprueba las llamadas a "+fn.name+" con los static_assert solicitados."+
                (fn.assertion_placement?" Colócalos en el ámbito global del mismo archivo, después de definir "+
                 fn.name+" y antes de definir main.":""));
        for(const auto& value:fn.constant_calls){
            auto edit=constant_site(client,*entry,fn,value);
            if(!edit)return reject("Inicializa el objeto constexpr de main con la llamada solicitada a "+fn.name+".");
            constants.push_back(*edit);
        }
    }
    if(require_using&&!imported)return reject("Usa una declaración using local en main y llama a la función por su nombre corto.");
    return true;
}
} // namespace lgaed::curriculum::cpp_plan
