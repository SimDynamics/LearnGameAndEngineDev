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
    struct Parameter {unsigned id; bool reference, writable;};
    struct Definition {
        std::string symbol;
        unsigned first,last; // compound statement, including both braces
        std::vector<Parameter> parameters;
        bool scalar;
    };
    // Canonical spellings for definitions, including non-scalar returns.
    // The body offset disambiguates overloads and ignores prototypes.
    struct Signature {
        std::string name,result,symbol;
        std::vector<std::pair<std::string,std::string>> parameters; // type, name
    };
    std::map<unsigned,Signature> signatures;
    struct ArgumentOrigin {
        enum Kind { Unknown, Object, Literal, Computed } kind=Unknown;
        std::string name,symbol;
        unsigned declaration=0;
        bool local=false,constant=false;
    };
    struct Argument {
        unsigned object; // direct lvalue, zero for an expression
        std::set<unsigned> inputs;
        ArgumentOrigin origin;
    };
    struct Invocation {
        unsigned first,last,object,callee;
        std::string name;
        bool qualified,imported;
        std::string symbol; // Clang USR, shared across translation units
        std::vector<Argument> arguments;
    };
    std::vector<Invocation> invocations;
    std::vector<Definition> definitions;
    std::map<unsigned,std::set<unsigned>> call_inputs;
    std::vector<Insertion> returned_values;
    std::vector<Insertion> indirect_calls;
    std::set<unsigned> automatic;
    std::set<unsigned> nonlocal;
    std::set<unsigned> opaque_bindings;
    std::set<unsigned> constant_calls;
    // Executing the same local declaration again begins another lifetime.
    // An empty list assignment clears the value, never the object identity.
    std::map<unsigned,std::vector<unsigned>> lifetimes;
    // Declaration -> statement whose execution creates the scalar. Includes
    // selection/for initializers that are not themselves block statements.
    std::map<unsigned,unsigned> origin_starts;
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
