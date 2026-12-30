#pragma once
#include "core/cpp_plan_flow.hpp"
#include "core/cpp_plan_observer.hpp"
#include "core/cpp_plan_client_observer.hpp"
#include "core/cpp_plan_vector_observer.hpp"
#include "core/cpp_plan_vector_watch.hpp"
#include "core/cpp_plan_function_cases.hpp"
#include "core/cpp_plan_helpers.hpp"
#include "core/cpp_plan_helper_observer.hpp"

namespace lgaed::curriculum::cpp_plan {

inline std::string quote(std::string_view text){
    // Fixed-width escapes keep all data (including UTF-8) out of C++ syntax.
    std::string str="\"";
    for(unsigned char ch:text){
        if(ch>=32&&ch<127&&ch!='"'&&ch!='\\')str+=static_cast<char>(ch);
        else{
            str+='\\';
            for(int shift:{6,3,0})str+=static_cast<char>('0'+((ch>>shift)&7));
        }
    }
    return str+"\"";
}
inline std::string writes(const std::optional<std::string>& value){
    return value?quote(*value):"nullptr";
}
inline std::string opt(const std::optional<int>& n){
    return n?"true,"+std::to_string(*n):"false,0";
}
inline std::string type_of(const std::string& p){
    if(p=="constIntVectorRef")return "::std::vector<int> const&";
    if(p=="intRef")return "int&";
    if(p=="constIntRef")return "const int&";
    if(p=="boolValue")return "bool";
    return "int";
}

inline std::optional<CppProjectFiles> probe(const CppProjectFiles& files,const CppReferenceCheck& ref,
        const std::string& nonce,std::string* feedback,bool* observation_unavailable=nullptr,
        OriginHints* origin_hints=nullptr){
    const auto fail=[&](std::string message,bool unsupported=true)->std::optional<CppProjectFiles>{
        if(observation_unavailable)*observation_unavailable=unsupported;
        if(feedback)*feedback=std::move(message);
        return {};
    };
    if(ref.kind!="procedure"||!cpp_reference_check_valid(ref))return fail("Falta evidencia para comprobar el procedimiento.");
    Program program;
    std::vector<Edit> constants;
    if(!check_source(program,files,ref,constants,feedback,observation_unavailable))return {};
    const auto& plan=program.resolved?*program.resolved:ref.procedure;
    const auto& main_path=program.locations.at("main");
    const auto& client_unit=program.owner("main");
    const auto& t=client_unit.t;
    const auto& entry=*client_unit.find("main");
    const auto contents=[&](const std::string& path)->std::string_view{
        return std::ranges::find(files,path,&CppProjectFiles::value_type::first)->second;
    };
    const auto source=contents(main_path);
    const auto ns=nonce+"_plan",scope="::"+ns+"::";
    std::string driver=R"CPP(#include <algorithm>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <map>
#include <sstream>
#include <type_traits>
#include <vector>
namespace )CPP"+ns+" {\ninline constexpr auto prefix=\"LGAED_FLOW_"+nonce+":\";\n";
    const bool vectors_requested=watches_vectors(plan);
    const bool client_requested=!plan.call_forms.empty()||!plan.local_totals.empty();
    if(vectors_requested)driver+=vector_observer;
    else driver+="inline void check_vectors(){} inline void reset_vectors(){} inline void finish_vectors(){}\n";
    driver+=observer;
    driver+=observer_trials;
    driver+=plan.argument_origins.empty()?empty_origins:origin_observer;
    driver+=client_requested?client_observer:empty_client;
    driver+="}\n";
    // All selected translation units share the same inline observer after
    // the real link. Keep declarations, internal linkage and includes local.
    auto prelude=driver;
    std::map<std::string,std::vector<Edit>> edits;
    std::map<std::string,std::string> suffix;
    std::map<std::string,std::string> ids{{"main","0"}};
    for(const auto& f:plan.functions)ids.emplace(f.name,std::to_string(ids.size()));
    ArgumentSites argument_sites(plan,ids,origin_hints);
    if(!argument_sites.link(program,files))return fail("No se pudo identificar la firma de una llamada.");
    std::string forwards;
    for(const auto& f:plan.functions){
        const auto& path=program.locations.at(f.name);
        const auto& unit=program.units.at(path);
        const auto& site=*unit.find(f.name);
        auto& assertions=suffix[path];
        const auto& id=ids.at(f.name);
        std::string params,args,post,addresses,vectors,mutable_refs;
        for(std::size_t i=0;i<site.parameters.size();++i){
            if(i){params+=",";args+=",";post+=",";addresses+=",";vectors+=",";}
            const auto& type=f.parameters[i];
            const auto& name=site.parameters[i].name;
            params+=type_of(type);
            args+=type=="constIntVectorRef"?"0":name;
            addresses+=type=="intRef"||type=="constIntRef"?"&"+name:"nullptr";
            if(type=="intRef")mutable_refs+="{"+std::to_string(i)+",&"+name+"},";
            vectors+=type=="constIntVectorRef"?"&"+name:"nullptr";
            post+=type=="intRef"?name:nonce+"_args["+std::to_string(i)+"]";
        }
        const std::string result=f.return_type=="string"?"::std::string":f.return_type;
        const auto signature=result+"(*)("+params+")";
        assertions+="static_assert(static_cast<"+signature+">(&::"+f.name+")!=nullptr);\n";
        for(const auto* tests:{&f.assertions,&f.constant_calls})for(const auto& test:*tests){
            assertions+="static_assert(::"+f.name+"("+arguments(test.arguments)+")=="+std::to_string(test.returns)+");\n";
        }
        const auto first=unit.t[site.brace].begin,last=unit.t[site.last].end;
        FlowSites sites(unit,site,ns);
        std::shared_ptr<const SemanticUnit> facts;
        for(const auto& trial:plan.cases)for(const auto& call:trial.calls){
            if(call.function!=f.name||facts||std::ranges::none_of(call.effects,[](const auto& e){
                return e.source=="accumulation";
            }))continue;
            facts=resolve_unit(files,path);
            if(!facts->valid)return fail("No se pudo analizar la unidad de "+site.name+
                ". Comprueba el componente de análisis y su compatibilidad con el código.");
            const auto inside=[&](unsigned at){return first<=at&&at<last;};
            if(std::ranges::any_of(facts->macros,inside)||std::ranges::any_of(facts->unsupported_writes,inside))
                return fail("No se pudo observar la actualización de "+site.name+
                    " dentro de una macro o de una expresión indirecta. Se necesita ampliar el análisis.");
        }
        const auto* accumulation=facts.get();
        std::vector<Edit> guards;
        if(vectors_requested||argument_sites.observes(f.name)||std::ranges::any_of(plan.call_forms,[&](const auto& g){return g.caller==f.name;})){
            if(!facts)facts=resolve_unit(files,path);
            if(!facts->valid)return fail("No se pudieron analizar los objetos y las llamadas en "+site.name+".");
            if(vectors_requested)vector_guard_edits(*facts,first,last,nonce,guards);
        }
        if(!sites.collect(plan,accumulation,client_requested?facts.get():nullptr,ids))
            return fail("No se pudo delimitar el recorrido de "+site.name+". Revisa las condiciones y el cuerpo del bucle.");
        if(argument_sites.observes(f.name))sites.track_origins(argument_sites,*facts,path);
        const auto body=sites.rewrite(contents(path),first,last,std::move(guards));
        if(body.empty())return fail("No se pudo observar el cálculo dentro de "+site.name+".");
        const auto frame=nonce+"_frame",value=nonce+"_value";
        std::string wrapper="{\n";
        if(site.constant)wrapper+="if(::std::is_constant_evaluated())"+std::string(contents(path).substr(first,last-first))+"\n";
        wrapper+="const "+scope+"Args "+nonce+"_args{"+args+"};\n";
        wrapper+=scope+"Frame "+frame+"{"+id+","+scope+"active};\n"+scope+"enter("+frame+","+nonce+"_args,{"+addresses+"},{"+vectors+"});\n";
        wrapper+=watch_vectors(f,site,scope,id);
        const bool is_void=f.return_type=="void";
        if(!is_void)wrapper+="const auto "+value+"=";
        wrapper+="[&]()->"+(site.result=="auto"?"auto":result)+body+"();\n";
        if(!is_void)wrapper+="return ";
        wrapper+=scope+"leave("+frame+",{"+post+"},"+(is_void?"0":value)+",{"+mutable_refs+"});\n}";
        edits[path].push_back({first,last,std::move(wrapper)});
    }
    // Rename only the entry definition. Replicas always have the same scope,
    // even for functions declared before and defined after the original main.
    const auto start=t[entry.start].begin,end=t[entry.last].end;
    FlowSites main_sites(client_unit,entry,ns);
    std::shared_ptr<const SemanticUnit> client_facts;
    if(client_requested||vectors_requested||argument_sites.observes("main")){
        client_facts=resolve_unit(files,main_path);
        if(!client_facts->valid)return fail("No se pudieron identificar los objetos y las llamadas de main.");
    }
    if(!main_sites.collect(plan,nullptr,client_requested?client_facts.get():nullptr,ids))
        return fail("No se pudo delimitar el recorrido de main. Revisa el cuerpo del bucle.");
    if(argument_sites.observes("main"))main_sites.track_origins(argument_sites,*client_facts,main_path);
    HelperGraph helpers;
    if(!plan.local_totals.empty()&&(!helpers.link(files,program,*client_facts,start,end)||
       !helpers.instrument(files,program,ns,plan,ids,edits)))
        return fail("No se pudo seguir una escritura entre funciones del programa. Revisa el componente de análisis.");
    if(client_requested){
        prelude+="\nnamespace "+ns+" {\n";
        prelude+=helpers.ids.empty()?std::string_view("inline void reset_helpers(){}\n"):helper_observer;
        prelude+="}\n";
    }
    std::vector<CppPlanValue> producers;
    std::vector<unsigned> origins(constants.size());
    for(const auto& f:plan.functions)for(const auto& value:f.constant_calls)producers.push_back(value);
    if(!plan.local_totals.empty()||std::ranges::any_of(producers,[](const auto& v){return v.output_field>=0;})){
        const auto facts=client_facts?client_facts:resolve_unit(files,main_path);
        if(!facts->valid)return fail("No se pudo analizar la procedencia de la salida en main. Revisa el componente de análisis.");
        for(std::size_t i=0;i<constants.size();++i)if(producers[i].output_field>=0){
            const auto it=facts->initializers.lower_bound(static_cast<unsigned>(constants[i].first));
            if(it==facts->initializers.end()||it->first>=constants[i].end)
                return fail("No se pudo identificar el origen de la constante impresa.");
            origins[i]=it->second;
        }
        main_sites.fields(*facts,!plan.local_totals.empty(),helpers.ids);
    }
    std::string clients;
    const auto client=[&](const std::string& label,std::optional<Edit> change){
        std::vector<Edit> changes{{t[entry.open-1].begin,t[entry.open-1].end,nonce+"_"+label},
                                {t[entry.last].begin,t[entry.last].begin,"\nreturn 0;\n"}};
        if(change)changes.push_back(*change);
        if(vectors_requested)vector_guard_edits(*client_facts,start,end,nonce,changes);
        clients+=main_sites.rewrite(source,start,end,std::move(changes))+"\n";
        return "&::"+nonce+"_"+label;
    };
    const auto normal=client("ordinary",{});
    std::vector<std::string> contrasts;
    for(const auto& change:constants)contrasts.push_back(client("constant"+std::to_string(contrasts.size()),change));
    std::map<std::pair<int,int>,std::string> variants;
    for(const auto& c:plan.cases)if(c.literal&&!variants.contains(*c.literal)){
        const auto [from,to]=*c.literal;
        std::string issue;
        bool ambiguous=false;
        const auto change=main_sites.literal(from,to,issue,ambiguous);
        if(!change)return fail(std::move(issue),ambiguous);
        variants.emplace(*c.literal,client("variant"+std::to_string(variants.size()),change));
    }
    edits[main_path].push_back({start,end,std::move(clients)});
    driver="\nnamespace "+ns+" {\nvoid verify(){\n"
        "Capture stream;auto saved=::std::cout.rdbuf(&stream);\n";
    driver+=argument_sites.setup;
    std::string dispatch;
    for(const auto& group:plan.call_forms){
        driver+="requested_forms.push_back({"+ids.at(group.caller)+",{";
        for(const auto& fn:group.functions)driver+=ids.at(fn)+",";
        driver+="},"+std::to_string(group.short_count)+","+std::to_string(group.qualified_count)+"});\n";
    }
    if(cpp_plan_using_in_calls(plan))for(const auto& f:plan.functions)if(f.local_using)
        driver+="import_options.push_back("+ids.at(f.name)+");\n";
    std::map<std::string,std::size_t> distinct_groups{{"",0}};
    for(const auto& total:plan.local_totals){
        const auto group=distinct_groups.emplace(total.distinct_group,distinct_groups.size()).first->second;
        driver+="requested_totals.push_back({"+ids.at(total.function)+","+std::to_string(total.output_field)+","+
            std::to_string(group)+"});\n";
    }
    if(!plan.local_totals.empty()){
        const auto inside=[&](unsigned pos){return start<=pos&&pos<end;};
        if(std::ranges::any_of(client_facts->unsupported_writes,inside)||
           std::ranges::any_of(client_facts->opaque_bindings,inside))
            driver+="opaque_client=true;\n";
    }
    for(const auto& relation:plan.relations){
        const auto id=ids.at(relation.function);
        for(const auto& row:relation.rows){
            driver+="rows.push_back({"+id+",{"+arguments(row.arguments)+"},"+std::to_string(row.returns)+",{";
            for(const auto& child:row.children)driver+="{"+arguments(child)+"},";
            driver+="},"+std::to_string(row.delta)+","+std::to_string(row.response_delta)+"});\n";
        }
        // Invoke isolated rows beside their definition, even for a helper
        // with internal linkage that the student's main never names.
        const auto target="invoke"+id;
        const auto decl="void "+target+"(const Args& a)";
        forwards+=decl+";\n";
        auto& isolated=suffix[program.locations.at(relation.function)];
        isolated+="namespace "+ns+" {"+decl+"{ (void)::"+relation.function+"(";
        dispatch+="case "+id+": "+target+"(a); break;";
        for(std::size_t i=0;i<relation.rows.front().arguments.size();++i){
            if(i)isolated+=",";
            isolated+="a["+std::to_string(i)+"]";
        }
        isolated+="); }}\n";
    }
    if(!dispatch.empty())driver+="isolated([](int id,const Args& a){switch(id){"+dispatch+"}});\n";
    if(!contrasts.empty())driver+="bool used["+std::to_string(contrasts.size())+"]{};\n";
    for(const auto& c:plan.cases){
        driver+="{ Trial x{"+quote(c.standard_input)+",{";
        for(const auto& output:c.outputs)driver+=quote(output)+",";
        driver+="},{";
        bool ordinary=true;
        for(const auto& call:c.calls){
            if(call.replace||call.text_replace)ordinary=false;
            driver+="{"+ids.at(call.function)+","+ids.at(call.caller)+",{"+arguments(call.arguments)+"},"+
                opt(call.returns)+",{"+arguments(call.after)+"},"+writes(call.writes)+","+opt(call.replace)+","+
                writes(call.text_returns)+","+writes(call.text_replace)+",{";
            for(const auto& binding:call.bindings)driver+=quote(binding)+",";
            driver+="},{";
            for(const auto& [index,values]:call.vectors)
                driver+="{"+std::to_string(index)+",{"+arguments(values)+"}},";
            driver+="},{"+arguments(call.mutable_arguments)+"},"+
                (call.loop_group.empty()?"nullptr":quote(call.loop_group))+","+
                (call.all_turns?"true":"false")+",{";
            for(const auto& e:call.effects){
                const std::string tag=e.source=="loopUpdate"?"Update":e.source=="branch"?"Branch":
                    e.source=="iteration"?"Iteration":e.source=="contributions"?"Contributions":
                    e.source=="accumulation"?"Accumulation":"";
                if(tag.empty())return fail("Falta una observación compatible con el procedimiento.");
                driver+="{"+tag+","+std::to_string(e.target)+","+std::to_string(e.min_hits)+","+
                    (e.first?"true":"false")+","+std::to_string(e.response_delta)+","+
                    (e.any_of.empty()?"nullptr":quote(e.any_of))+",{";
                for(const auto& sequence:e.sequences)driver+="{"+arguments(sequence)+"},";
                driver+="},"+std::string(e.grouping=="terms"?"true":"false")+","+
                    std::to_string(e.scale)+","+std::to_string(e.offset)+"},";
            }
            driver+="}},";
        }
        driver+="},"+std::string(c.ordered?"true":"false")+","+writes(c.main_writes)+","+
            (c.literal?variants.at(*c.literal):normal)+"};run(x);\n";
        if(ordinary&&!c.literal)for(std::size_t i=0;i<contrasts.size();++i){
            const auto& v=producers[i];
            if(v.output_field>=0)driver+="prove_field("+std::to_string(v.output_field)+","+
                std::to_string(origins[i])+","+std::to_string(static_cast<long long>(v.returns)*v.scale+v.offset)+");\n";
        }
        if(ordinary&&!c.literal)for(std::size_t i=0;i<contrasts.size();++i){
            const auto flag="used["+std::to_string(i)+"]";
            const auto& v=producers[i];
            if(v.output_field<0)driver+="if(!"+flag+")"+flag+"=run(x,"+contrasts[i]+");\n";
            else driver+="run(x,"+contrasts[i]+");prove_field("+std::to_string(v.output_field)+","+
                std::to_string(origins[i])+","+std::to_string((static_cast<long long>(v.returns)+1)*v.scale+v.offset)+
                ");"+flag+"=true;\n";
        }
        driver+="}\n";
    }
    if(!contrasts.empty())driver+="for(bool changed:used)if(!changed)fail(\"CONSTANT\");\n";
    if(!plan.argument_origins.empty())driver+="finish_origins();\n";
    append_function_cases(plan,program,ns,ids,suffix,forwards,driver);
    driver+="finish_vectors();::std::cout.rdbuf(saved);\n::std::fprintf(stderr,\"\\n%sOK\\n\",prefix);\n}\n}\n"
        "int main(){"+scope+"verify();}\n";
    suffix[main_path]+="\nnamespace "+ns+" {"+forwards+"}\n"+driver;
    auto instrumented=files;
    for(auto& [path,text]:instrumented)if(program.units.contains(path)){
        auto translated=apply_edits(text,std::move(edits[path]));
        if(translated.empty()&&!text.empty())return fail("No se pudieron separar las definiciones para observar las llamadas.");
        text=prelude+translated+"\n"+suffix[path];
    }
    return instrumented;
}

inline std::string hint(std::string_view event,const std::vector<std::string>& names,bool* recognized=nullptr){
    if(recognized)*recognized=true;
    const auto slash=event.find('/');
    std::size_t index=0;
    if(slash!=event.npos){
        std::from_chars(event.data()+slash+1,event.data()+event.size(),index);
        event=event.substr(0,slash);
    }
    const auto subject=index&&index<=names.size()?names[index-1]:std::string("la función");
    if(event=="VARIABLE")return "Pasa a "+subject+" la variable modificable solicitada. Revisa si usaste un literal, una constante o una expresión temporal.";
    if(event=="TRAVERSAL")return "Realiza las llamadas a "+subject+" en las vueltas del mismo bucle. Revisa dónde se ejecuta cada llamada.";
    if(event=="COVERAGE")return "Revisa el recorrido de "+subject+". Debe haber exactamente una llamada por vuelta, desde la primera hasta la última.";
    if(event=="ACCUMULATION")return "Las actualizaciones observadas no incorporan los sumandos pedidos al resultado. Revisa qué aporta cada vuelta al acumulador de "+subject+" y qué valor se devuelve.";
    if(event=="REF_ACCUMULATION")return "El estado observado dentro del recorrido difiere del solicitado. Revisa qué aporta cada vuelta al argumento por referencia de "+subject+".";
    if(event=="FIELD")return "El campo solicitado de la salida no conserva el valor esperado al variar el resultado de "+subject+". Revisa qué dato imprimes en esa posición.";
    if(event=="INDIRECT")return "El número impreso en el campo solicitado no procede del resultado de "+subject+". Usar ese resultado solo para decidir cuándo imprimir no basta.";
    if(event=="CONTRIBUTIONS")return "Revisa qué aporta cada vuelta al valor que devuelve "+subject+". Comprueba el valor inicial y cómo se actualiza hasta el retorno.";
    if(event=="REF_CONTRIBUTIONS")return "Revisa qué aporta cada vuelta al argumento por referencia de "+subject+". Comprueba cómo cambia a lo largo del bucle.";
    if(event=="ACCUMULATOR")return "Revisa qué valor devuelve "+subject+". El resultado debe proceder de las actualizaciones del acumulador dentro del bucle.";
    if(event=="UPDATE")return "Revisa cómo las actualizaciones del bucle de "+subject+" modifican el argumento por referencia.";
    if(event=="ITERATION")return "Revisa si las vueltas del bucle de "+subject+" contribuyen al resultado solicitado.";
    if(event=="BRANCH")return "Comprueba que la decisión dentro de "+subject+" intervenga en el resultado solicitado.";
    if(event=="ALTERNATIVE")return "Revisa cómo obtiene "+subject+" el resultado. Debe intervenir al menos uno de los procedimientos admitidos.";
    if(event=="GUARD")return "Valida los datos antes de llamar a "+subject+". Omite esa llamada cuando se rechaza la entrada.";
    if(event=="ARGS"||event=="DOMAIN")return "Comprueba los valores que pasas a "+subject+" y su dominio antes de llamar.";
    if(event=="BASE")return "Detén las llamadas al llegar a la base y evita duplicar el paso recursivo en "+subject+".";
    if(event=="CHILD")return "En "+subject+", resuelve el subproblema con una llamada recursiva cuando corresponda.";
    if(event=="PROGRESS")return "Revisa cómo reduces el argumento de "+subject+" para avanzar hasta la base.";
    if(event=="CHILD_USE")return "Usa la respuesta de la llamada recursiva para construir el resultado de "+subject+".";
    if(event=="BASE_RESULT")return "Revisa lo que devuelve "+subject+" al llegar a la base.";
    if(event=="RETURN")return "Revisa el resultado que devuelve "+subject+" antes de continuar.";
    if(event=="BINDING")return "Pasa el mismo objeto por referencia a "+subject+". Revisa si usaste una copia.";
    if(event=="STATE")return "Comprueba qué valores debe dejar "+subject+" en las referencias al terminar.";
    if(event=="WRITES")return "Revisa qué parte de la salida corresponde escribir a "+subject+".";
    if(event=="MISSING")return "Falta una llamada a "+subject+" en el recorrido solicitado.";
    if(event=="ORDER")return "Revisa desde dónde, cuántas veces y en qué orden llamas a "+subject+".";
    if(event=="USE")return "Utiliza cada resultado devuelto en el cálculo siguiente y al escribir el informe.";
    if(event=="CONSTANT")return "Usa el resultado constante solicitado en la salida de main.";
    if(event=="OUTPUT")return "Revisa la validación y la salida de main cuando cambian los datos.";
    if(event=="CALL_FORM")return "Revisa qué funciones llamas por su nombre corto y en cuáles identificas expresamente el espacio de nombres. Respeta la cantidad solicitada de cada forma.";
    if(event=="LOCAL_USING")return "Usa una declaración using dentro de main y llama a la función importada por su nombre corto en ese ámbito.";
    if(event=="VECTOR_LENGTH")return "Cambió la longitud de la colección original entregada a "+subject+". Conserva sus elementos durante el cálculo y el informe.";
    if(event=="VECTOR_ORDER")return "Cambió el orden de la colección original entregada a "+subject+". Si necesitas reordenar los elementos, trabaja con una copia.";
    if(event=="VECTOR_VALUES")return "Cambiaron los valores de la colección original entregada a "+subject+". Revisa las escrituras, también a través de referencias.";
    if(event=="LOCAL_TOTAL")return "El total de "+subject+" se acumula en un objeto global o estático. Usa un acumulador local de main, también puede estar en un bloque anidado.";
    constexpr std::string_view shared="SHARED_TOTAL_";
    if(event.starts_with(shared)){
        std::size_t other=0;
        const auto end=event.data()+event.size();
        const auto parsed=std::from_chars(event.data()+shared.size(),end,other);
        if(parsed.ec==std::errc{}&&parsed.ptr==end&&other&&other<=names.size()&&index&&index<=names.size())
            return "Los totales de "+names[other-1]+" y "+subject+" se acumularon en el mismo objeto. Usa un acumulador local distinto para cada total.";
    }
    if(event=="FUNCTION_ACCEPTED")return "Al probar "+subject+" por separado, aceptó una entrada que debía rechazar. Revisa los límites y comprueba todos los elementos exigidos.";
    if(event=="FUNCTION_REJECTED")return "Al probar "+subject+" por separado, rechazó una entrada válida. Revisa qué valores y casos límite se admiten.";
    if(event=="FUNCTION_RESULT")return "Al probar "+subject+" por separado, el valor devuelto no coincide con el solicitado. Revisa el cálculo de la función.";
    if(event=="TOTAL_USE")return "Revisa que el total impreso proceda de acumular localmente cada retorno de "+subject+" en el campo solicitado.";
    if(recognized)*recognized=false;
    return "No se pudo completar la observación del procedimiento.";
}
} // namespace lgaed::curriculum::cpp_plan
