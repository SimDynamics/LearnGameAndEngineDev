#pragma once

#include "cpp_project.hpp"
#include <map>
#include <memory>
#include <set>

namespace lgaed::curriculum::cpp_plan {
// Offsets are byte offsets in the original UTF-8 unit. A definition is
// identified by its declaration, never by the spelling of the identifier.
struct SemanticUnit {
    struct Write {
        unsigned declaration;
        bool initialized;
    };
    struct Insertion {
        unsigned first, last;
        std::set<unsigned> inputs;
    };
    struct Transfer {
        unsigned first,last,object;
        std::set<unsigned> inputs;
        bool compound=false;
    };
    struct Invocation {
        unsigned first,last,object,callee;
        std::string name;
        bool qualified,imported;
    };
    std::vector<Invocation> invocations;
    std::set<unsigned> automatic;
    std::set<unsigned> nonlocal;
    std::set<unsigned> opaque_bindings;
    // Executing the same local declaration again begins another lifetime.
    // An empty list assignment clears the value, never the object identity.
    std::map<unsigned,std::vector<unsigned>> lifetimes;
    struct Clear {unsigned first,last,object;};
    std::vector<Clear> clears;
    std::map<unsigned,std::vector<std::string>> vector_owners;
    std::map<unsigned,unsigned> aliases;
    unsigned underlying(unsigned id) const {
        if(auto a=aliases.find(id);a!=aliases.end())return a->second;
        return id;
    }
    std::map<unsigned,Write> stores;
    std::vector<Insertion> insertions;
    std::vector<Insertion> returns;
    std::vector<Transfer> transfers;
    std::map<unsigned,unsigned> initializers;
    std::set<unsigned> macros;
    std::set<unsigned> unsupported_writes;
    bool valid=false;
};

// Only the Windows evaluation worker loads the optional semantic provider.
std::shared_ptr<const SemanticUnit> resolve_unit(const CppProjectFiles&,const std::string& path);
} // namespace lgaed::curriculum::cpp_plan
