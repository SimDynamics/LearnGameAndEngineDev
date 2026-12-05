#pragma once
#include "core/catalog.hpp"
#include <map>
#include <set>
#include <stdexcept>

namespace lgaed::curriculum {
// Presentation order and parents may change. The lesson ID still owns its
// original answers, drafts, audio and reading history.
struct CatalogLayoutNode {
    CatalogLocation location;
    std::string id,title,asset,domain;
    std::vector<std::string> prerequisites;
    std::size_t number=0;
};
struct CatalogLayout {
    std::map<std::string,CatalogLayoutNode,std::less<>> nodes;
    std::map<std::string,std::vector<std::string>,std::less<>> children;
    std::map<std::string,std::string,std::less<>> successors;
    std::vector<std::string> lessons;

    static void require(bool condition,const std::string& reason) {
        if(!condition)throw std::invalid_argument("catalogLayout: "+reason);
    }
    static std::string_view last_id(const CatalogLocation& loc) {
        if(!loc.lesson.empty())return loc.lesson;
        if(!loc.unit.empty())return loc.unit;
        return loc.course.empty()?std::string_view(loc.route):std::string_view(loc.course);
    }
    void append(CatalogLayoutNode node) {
        const auto parent=catalog_parent(node.location);
        const auto parent_id=std::string(last_id(parent));
        auto& siblings=children[parent_id];
        require(nodes.size()<10000,"demasiadas entradas");
        require(!node.title.empty()&&node.title.find_first_not_of(" \r\t\n")!=std::string::npos,"título vacío en "+node.id);
        require(!nodes.contains(node.id),"identidad repetida: "+node.id);
        siblings.push_back(node.id);
        node.number=siblings.size();
        if(!node.location.lesson.empty())lessons.push_back(node.id);
        const auto id=node.id;
        nodes.emplace(id,std::move(node));
    }
    void validate() const {
        std::set<std::string> earlier,paths;
        // Node order in 'lessons' is the same as in the four nested lists.
        // A prerequisite of a whole subtree must precede its first lesson.
        std::set<std::string> examined;
        for(const auto& id:lessons){
            const auto& leaf=nodes.at(id);
            auto path=leaf.asset;
            std::ranges::transform(path,path.begin(),[](char c){return c>='A'&&c<='Z'?static_cast<char>(c-'A'+'a'):c;});
            require(paths.insert(path).second,"recurso de lección duplicado: "+leaf.asset);
            for(const auto& key:{leaf.location.route,leaf.location.course,leaf.location.unit,id}){
                if(!examined.insert(key).second)continue;
                std::set<std::string> seen;
                for(const auto& prerequisite:nodes.at(key).prerequisites){
                    require(earlier.contains(prerequisite),key+" requiere una lección ausente o posterior: "+prerequisite);
                    require(seen.insert(prerequisite).second,"requisito duplicado en "+key);
                }
            }
            earlier.insert(id);
        }
        for(const auto& [id,node]:nodes)
            require(examined.contains(id),"la entrada no contiene lecciones: "+id);
        std::set<std::string> resolved;
        for(const auto& [from,to]:successors){
            require(!nodes.contains(from),"una identidad vigente tiene sucesor: "+from);
            std::set<std::string> path;
            auto at=from;
            while(!nodes.contains(at)&&!resolved.contains(at)){
                require(path.insert(at).second,"ciclo de sucesores en "+at);
                const auto next=successors.find(at);
                require(next!=successors.end(),"destino de continuación ausente: "+at);
                at=next->second;
            }
            resolved.insert(path.begin(),path.end());
        }
    }
    const CatalogLayoutNode* resolve(std::string_view id) const {
        auto node=nodes.find(id);
        while(node==nodes.end()){
            const auto next=successors.find(id);
            if(next==successors.end())return nullptr;
            id=next->second;node=nodes.find(id);
        }
        return &node->second;
    }
    CatalogLocation recover(const CatalogLocation& saved) const {
        for(const auto& id:{saved.lesson,saved.unit,saved.course,saved.route})
            if(const auto* node=resolve(id))return node->location;
        CatalogLocation home;home.locale=saved.locale;home.authored=true;return home;
    }
    std::vector<std::string> requirements(const CatalogLocation& loc) const {
        std::vector<std::string> out;
        for(const auto& id:{loc.route,loc.course,loc.unit,loc.lesson}){
            if(id.empty())break;
            const auto& list=nodes.at(id).prerequisites;
            out.insert(out.end(),list.begin(),list.end());
        }
        return out;
    }
};
} // namespace lgaed::curriculum
