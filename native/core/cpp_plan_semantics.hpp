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
    };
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
