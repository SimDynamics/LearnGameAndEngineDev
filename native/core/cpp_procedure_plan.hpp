#pragma once

#include "cpp_procedure_contract.hpp"
#include "cpp_plan_catalog.hpp"
#include "cpp_project.hpp"
#include <bitset>
#include <cstdint>
#include <map>
#include <optional>
#include <utility>

namespace lgaed::curriculum {

// Finite observations. An event names an edge, not an operation in a
// hard-coded pipeline. The same signature can participate in many edges.
struct CppPlanValue {
    std::vector<int> arguments;
    int returns = 0;
    // A negative sentinel keeps the historical whole-output contrast.
    int output_field = -1;
    int scale = 1, offset = 0;
    bool operator==(const CppPlanValue&) const = default;
};
struct CppPlanRow {
    std::vector<int> arguments;
    int returns = 0;
    std::vector<std::vector<int>> children;
    int delta = 0, response_delta = 0;
    bool operator==(const CppPlanRow&) const = default;
};
struct CppPlanRelation {
    std::string function;
    std::vector<CppPlanRow> rows;
    bool operator==(const CppPlanRelation&) const = default;
};
struct CppPlanEffect {
    std::string source;
    // A negative sentinel represents the return. Nonnegative indices
    // select a mutable reference in the post-call observation.
    int target = -1;
    int min_hits = 1;
    bool first = false;
    int response_delta = 0;
    std::string any_of;
    std::vector<std::vector<int>> sequences;
    std::string grouping;
    int scale = 1, offset = 0;
    bool operator==(const CppPlanEffect&) const = default;
};
inline constexpr std::size_t cpp_plan_contribution_limit = 16384;
struct CppPlanCall {
    std::string function, caller;
    std::vector<int> arguments;
    std::optional<int> returns;
    std::vector<int> after;
    std::optional<std::string> writes;
    std::optional<int> replace;
    std::optional<std::string> text_returns, text_replace;
    std::vector<std::string> bindings;
    std::map<std::size_t, std::vector<int>> vectors;
    std::vector<int> mutable_arguments;
    std::string loop_group;
    std::vector<CppPlanEffect> effects;
    bool all_turns = false;
    bool operator==(const CppPlanCall&) const = default;
};
struct CppPlanFunction {
    std::string name, return_type;
    std::vector<std::string> parameters;
    bool preserve = false, is_constexpr = false, loop = false;
    std::vector<CppPlanValue> assertions, constant_calls;
    std::string file;
    bool local_using = false, match_by_signature = false;
    bool assertion_placement = false;
    std::vector<int> preserve_vectors;
    // Only arguments, vectors and returns are permitted in isolated trials.
    std::vector<CppPlanCall> function_cases;
    bool operator==(const CppPlanFunction&) const = default;
};
struct CppPlanCase {
    std::string standard_input;
    std::vector<std::string> outputs;
    std::optional<std::pair<int,int>> literal;
    std::vector<CppPlanCall> calls;
    bool ordered = true;
    std::optional<std::string> main_writes;
    bool operator==(const CppPlanCase&) const = default;
};
struct CppPlanCallForm {
    std::string caller;
    std::vector<std::string> functions;
    int short_count = 0, qualified_count = 0;
    bool operator==(const CppPlanCallForm&) const = default;
};
struct CppPlanLocalTotal {
    std::string function;
    int output_field = -1;
    std::string distinct_group;
    bool operator==(const CppPlanLocalTotal&) const = default;
};
struct CppPlanHeader {
    std::string file;
    std::vector<std::string> declarations, included_by;
    std::string guard;
    bool operator==(const CppPlanHeader&) const = default;
};
struct CppPlanArgumentOrigin {
    std::string caller, function;
    int argument = -1;
    bool local = false, constant = false;
    std::string binding, distinct_group;
    bool operator==(const CppPlanArgumentOrigin&) const = default;
};
// 12 possible callees, 12 callers plus main and 4 positions per edge.
inline constexpr unsigned cpp_plan_origin_limit = 13 * 12 * 4;
struct CppProcedurePlan {
    std::string id;
    std::vector<CppPlanFunction> functions;
    std::vector<CppPlanRelation> relations;
    std::vector<CppPlanCase> cases;
    // Active translation units are selected by the editor, never by a plan.
    // Retain initial files only when a source-preservation rule needs them.
    CppProjectFiles project_files;
    std::vector<std::string> source_files;
    bool prohibit_using_namespace = false;
    int catalog_version = 1;
    std::vector<CppPlanCallForm> call_forms;
    std::vector<CppPlanLocalTotal> local_totals;
    std::vector<CppPlanHeader> headers;
    std::vector<std::string> fixed_files;
    std::vector<CppPlanArgumentOrigin> argument_origins;
    bool operator==(const CppProcedurePlan&) const = default;
};

// In a grouped observation the AST resolves aliases and using declarations
// at the actual call. Preserve the historical disjunction among candidates.
inline bool cpp_plan_using_in_calls(const CppProcedurePlan& plan) {
    return std::ranges::any_of(plan.call_forms, [&](const auto& group) {
        if (group.caller != "main" || group.short_count == 0) return false;
        return std::ranges::any_of(plan.functions, [&](const auto& fn) {
            return fn.local_using && std::ranges::find(group.functions, fn.name) != group.functions.end();
        });
    });
}

// A feature name alone cannot detect deletion of the second of two
// obligations of the same kind. Include their positions, routes and
// normalized options in one compact coverage marker (see procedure.py).
// FNV-1a is a consistency check, not an authenticity or progress seal.
inline std::string cpp_flow_coverage(const CppProcedurePlan& plan) {
    std::uint64_t hash = 14695981039346656037ULL;
    bool present = false;
    const auto field = [&](std::string_view value) {
        present = true;
        for (const unsigned char c : value) hash = (hash ^ c) * 1099511628211ULL;
        hash = (hash ^ '/') * 1099511628211ULL;
    };
    const auto number = [&](auto n) { field(std::to_string(n)); };
    if (plan.catalog_version != 1) { field("catalogVersion"); number(plan.catalog_version); }
    for (const auto& group : plan.call_forms) {
        field("callForms"); field(group.caller); number(group.functions.size());
        for (const auto& name : group.functions) field(name);
        number(group.short_count); number(group.qualified_count);
    }
    for (const auto& total : plan.local_totals) {
        field("localTotals"); field(total.function); number(total.output_field);
        if (!total.distinct_group.empty()) { field("distinctGroup"); field(total.distinct_group); }
    }
    // Slashes delimit fields. Count UTF-8 bytes to disambiguate paths.
    const auto path_field = [&](std::string_view path) { number(path.size()); field(path); };
    for (const auto& h : plan.headers) {
        field("header"); path_field(h.file);
        number(h.declarations.size());
        for (const auto& name : h.declarations) field(name);
        number(h.included_by.size());
        for (const auto& path : h.included_by) path_field(path);
        field(h.guard);
    }
    if (!plan.fixed_files.empty()) {
        field("fixedFiles"); number(plan.fixed_files.size());
        for (const auto& path : plan.fixed_files) path_field(path);
    }
    for (const auto& origin : plan.argument_origins) {
        field("argumentOrigins"); field(origin.caller); field(origin.function); number(origin.argument);
        number(origin.local); number(origin.constant); field(origin.binding); field(origin.distinct_group);
    }
    for (std::size_t i = 0; i < plan.functions.size(); ++i) {
        const auto& fn = plan.functions[i];
        if (!fn.function_cases.empty()) {
            field("functionCases"); number(i); field(fn.name); number(fn.function_cases.size());
            for (const auto& trial : fn.function_cases) {
                number(trial.arguments.size());
                for (int value : trial.arguments) number(value);
                number(trial.vectors.size());
                for (const auto& [index, values] : trial.vectors) {
                    number(index); number(values.size());
                    for (int value : values) number(value);
                }
                if (trial.returns) number(*trial.returns);
            }
        }
        if (!fn.preserve_vectors.empty()) {
            field("preserveVectors"); number(i); field(fn.name); number(fn.preserve_vectors.size());
            for (int index : fn.preserve_vectors) number(index);
        }
        for (const auto& item : fn.constant_calls) if (item.output_field >= 0) {
            field("outputField"); number(i); field(fn.name); number(item.arguments.size());
            for (int arg : item.arguments) number(arg);
            number(item.returns); number(item.output_field); number(item.scale); number(item.offset);
        }
        if (!fn.assertion_placement) continue;
        field("assertionPlacement"); number(i); field(fn.name); field("afterDefinitionBeforeMain");
        for (const auto& assertion : fn.assertions) {
            field("assert");
            for (int value : assertion.arguments) number(value);
            number(assertion.returns);
        }
    }
    for (std::size_t i = 0; i < plan.cases.size(); ++i) {
        const auto& calls = plan.cases[i].calls;
        for (std::size_t j = 0; j < calls.size(); ++j) {
            const auto& call = calls[j];
            // Every call can be a witness for a plan-wide obligation.
            if (plan.catalog_version >= 3) {
                field("route"); number(i); number(j); field(call.caller); field(call.function);
                if (call.returns) { field("returns"); number(*call.returns); }
                if (call.replace) { field("replace"); number(*call.replace); }
            }
            if (call.mutable_arguments.empty() && call.loop_group.empty() && call.effects.empty()) continue;
            field("call"); number(i); number(j); field(call.caller); field(call.function); field(call.loop_group);
            for (int index : call.mutable_arguments) number(index);
            if (call.all_turns) field("loopCoverage");
            for (const auto& effect : call.effects) {
                field(effect.source); number(effect.target); number(effect.min_hits);
                field(effect.first ? "first" : "last"); number(effect.response_delta);
                if (!effect.grouping.empty()) {
                    field(effect.grouping); number(effect.scale); number(effect.offset);
                }
                if (!effect.any_of.empty()) { field("anyOf"); field(effect.any_of); }
                if (!effect.sequences.empty()) {
                    field("sequences"); number(effect.sequences.size());
                    for (const auto& sequence : effect.sequences) {
                        number(sequence.size());
                        for (int delta : sequence) number(delta);
                    }
                }
            }
        }
    }
    return present ? "flow_" + std::to_string(hash) : "";
}

// The declaration of required evidence lives outside the executable plan.
// Removing a condition from the plan must not convert that condition into
// a successful console-only check.
inline std::set<std::string> cpp_plan_requirements(const CppProcedurePlan& plan, std::string_view preserve) {
    const auto id = "procedure:" + plan.id;
    std::set<std::string> result{id};
    const auto add = [&](std::string_view field) { result.insert(id + ":" + std::string(field)); };
    if (const auto coverage = cpp_flow_coverage(plan); !coverage.empty()) add(coverage);
    if (preserve != "none") add(preserve);
    if (plan.prohibit_using_namespace) add("prohibitUsingNamespace");
    if (!plan.call_forms.empty()) add("callForms");
    if (!plan.local_totals.empty()) add("localTotals");
    if (!plan.fixed_files.empty()) add("fixedFiles");
    if (!plan.argument_origins.empty()) add("argumentOrigins");
    for (const auto& h : plan.headers) {
        if (!h.declarations.empty()) add("declarations");
        if (!h.included_by.empty()) add("includedBy");
        if (!h.guard.empty()) add("guard");
    }
    for (const auto& t : plan.local_totals) if (!t.distinct_group.empty()) add("distinctGroup");
    for (const auto& f : plan.functions) {
        if (!f.preserve_vectors.empty()) add("preserveVectors");
        if (!f.function_cases.empty()) add("functionCases");
        if (!f.file.empty()) add("file");
        if (f.local_using) add("localUsing");
        if (f.match_by_signature) add("matchBySignature");
        if (f.preserve) add("preserve");
        if (f.is_constexpr) add("constexpr");
        if (f.loop) add("loop");
        if (f.assertion_placement) add("assertionPlacement");
        if (!f.assertions.empty()) add("assertions");
        if (!f.constant_calls.empty()) add("constantCalls");
        if (std::ranges::any_of(f.constant_calls, [](const auto& v) { return v.output_field >= 0; }))
            add("outputField");
    }
    for (const auto& relation : plan.relations) {
        add("relations");
        for (const auto& row : relation.rows) {
            if (!row.children.empty()) add("children");
            if (row.delta) add("delta");
        }
    }
    for (const auto& c : plan.cases) {
        add("calls");
        if (c.ordered && c.calls.size() > 1) add("ordered");
        if (c.calls.empty()) add("omit");
        if (c.literal) add("literal");
        if (c.main_writes) add("writes");
        for (const auto& call : c.calls) {
            if (call.replace || call.text_replace) add("replace");
            if (call.returns || call.text_returns) add("returns");
            if (call.text_returns) add("textReturns");
            if (!call.vectors.empty()) add("vectors");
            if (!call.bindings.empty()) add("bindings");
            if (call.writes) add("writes");
            if (!call.after.empty()) add("after");
            if (!call.mutable_arguments.empty()) add("mutableArguments");
            if (!call.loop_group.empty()) add("loopGroup");
            if (call.all_turns) add("loopCoverage");
            if (!call.effects.empty()) add("effects");
            for (const auto& effect : call.effects) {
                add(effect.source);
                if (effect.response_delta) add("responseDelta");
                if (!effect.any_of.empty()) add("anyOf");
            }
        }
    }
    return result;
}

namespace cpp_plan_detail {
inline bool name_valid(std::string_view name) {
    if (name.size() > 128) return false;
    for (;;) {
        const auto at = name.find("::");
        const auto part = name.substr(0, at);
        if (!cpp_procedure_identifier(part) || part == "main") return false;
        if (at == name.npos) return true;
        name.remove_prefix(at + 2);
    }
}
inline bool text_valid(std::string_view text) {
    return text.size() <= 4096 && text.find('\0') == text.npos;
}
inline bool bounded(int n) { return -1000000 <= n && n <= 1000000; }
inline bool scalar(int n, std::string_view type) {
    return type == "bool" || type == "boolValue" ? (n == 0 || n == 1) : bounded(n);
}
inline bool arguments_valid(const CppPlanFunction& f, const std::vector<int>& args) {
    if (args.size() != f.parameters.size()) return false;
    for (std::size_t i = 0; i < args.size(); ++i)
        if (!scalar(args[i], f.parameters[i])) return false;
    return true;
}
inline bool call_arguments_valid(const CppPlanFunction& f, const CppPlanCall& call) {
    if (!arguments_valid(f, call.arguments) ||
        (!call.vectors.empty() && call.vectors.rbegin()->first >= f.parameters.size())) return false;
    for (std::size_t i = 0; i < f.parameters.size(); ++i) {
        const auto it = call.vectors.find(i);
        if ((it != call.vectors.end()) != (f.parameters[i] == "constIntVectorRef")) return false;
        if (it != call.vectors.end() && (call.arguments[i] || it->second.size() > 256 ||
            !std::ranges::all_of(it->second, bounded))) return false;
    }
    return true;
}
inline bool mutable_reference(const CppPlanFunction& f) {
    return std::ranges::find(f.parameters, "intRef") != f.parameters.end();
}
inline bool vector_parameter(const CppPlanFunction& f) {
    return std::ranges::find(f.parameters, "constIntVectorRef") != f.parameters.end();
}
inline bool affine_valid(int scale, int offset) {
    return scale && bounded(scale) && bounded(offset);
}
// Signed decimal tokens in console text. Treat arbitrarily long fields as
// nonmatches, but keep counting them when looking for a later field.
inline void collect_output_fields(std::string_view text, std::vector<long long>& values, std::size_t width) {
    const auto digit = [](char ch) { return ch >= '0' && ch <= '9'; };
    for (std::size_t i = 0; i < text.size() && values.size() < width;) {
        if (!digit(text[i])) { ++i; continue; }
        const bool negative = i && text[i-1] == '-';
        long long value = 0;
        do {
            if (value <= 2147483648LL) value = value * 10 + (text[i] - '0');
            ++i;
        } while (i < text.size() && digit(text[i]));
        values.push_back(negative ? -value : value);
    }
}
inline bool values_valid(const CppPlanFunction& f, const std::vector<CppPlanValue>& values,
                         const CppProcedurePlan& plan, bool calls) {
    if (values.empty()) return true;
    if (!f.is_constexpr || (f.return_type != "int" && f.return_type != "bool") ||
        mutable_reference(f) || vector_parameter(f) || values.size() > 64) return false;
    std::set<std::vector<int>> seen;
    for (const auto& v : values) {
        if (!arguments_valid(f, v.arguments) || !scalar(v.returns, f.return_type) ||
            !seen.insert(v.arguments).second) return false;
        if (v.output_field == -1) {
            if (v.scale != 1 || v.offset) return false;
            continue;
        }
        if (!calls || !cpp_plan_capability("outputField", plan.catalog_version) ||
            f.return_type != "int" || v.output_field < 0 || v.output_field >= 2048 ||
            !affine_valid(v.scale, v.offset)) return false;
        const auto expected = static_cast<long long>(v.returns) * v.scale + v.offset;
        if (!std::in_range<int>(expected) || !std::in_range<int>(expected + v.scale)) return false;
    }
    return true;
}
inline bool relation_valid(const CppPlanFunction& f, const CppPlanRelation& relation) {
    if (f.return_type != "int" || mutable_reference(f) || vector_parameter(f) ||
        relation.rows.empty() || relation.rows.size() > 64)
        return false;
    std::set<std::vector<int>> domain, reached;
    for (const auto& row : relation.rows) {
        if (!domain.insert(row.arguments).second || !arguments_valid(f, row.arguments) ||
            !bounded(row.returns) || !bounded(row.delta) || !bounded(row.response_delta) ||
            (row.delta == 0) != (row.response_delta == 0) || (row.delta && row.children.empty()) ||
            row.children.size() > 64) return false;
        std::set<std::vector<int>> children;
        for (const auto& child : row.children)
            if (!arguments_valid(f, child) || !children.insert(child).second) return false;
    }
    // Every allowed path must reach a terminal row in the domain. No
    // dependence on argument order, sign, number or particular step size.
    while (reached.size() < domain.size()) {
        const auto before = reached.size();
        for (const auto& row : relation.rows)
            if (std::ranges::all_of(row.children, [&](const auto& args) { return reached.contains(args); }))
                reached.insert(row.arguments);
        if (before == reached.size()) return false;
    }
    return true;
}
inline std::string normalize(std::string_view text) {
    std::string result;
    for (std::size_t i = 0; i < text.size(); ++i)
        if (text[i] != '\r' || i + 1 == text.size() || text[i+1] != '\n') result += text[i];
    return result;
}
inline bool replaced(const CppPlanCase& c) {
    return std::ranges::any_of(c.calls, [](const auto& call) { return call.replace || call.text_replace; });
}

inline bool function_cases_valid(const CppProcedurePlan& plan, const CppPlanFunction& fn) {
    if (fn.function_cases.empty()) return true;
    if (!cpp_plan_capability("functionCases", plan.catalog_version) || fn.function_cases.size() > 64 ||
        (fn.return_type != "int" && fn.return_type != "bool") || mutable_reference(fn)) return false;
    const auto relation = std::ranges::find(plan.relations, fn.name, &CppPlanRelation::function);
    using Input = std::pair<decltype(CppPlanCall::arguments), decltype(CppPlanCall::vectors)>;
    std::map<Input, int> expected;
    for (const auto& trial : fn.function_cases) {
        if (!call_arguments_valid(fn, trial) || !trial.returns || !scalar(*trial.returns, fn.return_type) ||
            !expected.emplace(Input{trial.arguments, trial.vectors}, *trial.returns).second) return false;
        // A plain return check cannot silently discard trace obligations.
        CppPlanCall plain;
        plain.arguments = trial.arguments;
        plain.vectors = trial.vectors;
        plain.returns = trial.returns;
        if (plain != trial) return false;
        if (relation != plan.relations.end()) {
            const auto row = std::ranges::find(relation->rows, trial.arguments, &CppPlanRow::arguments);
            if (row == relation->rows.end() || row->returns != *trial.returns) return false;
        }
        for (const auto* group : {&fn.assertions, &fn.constant_calls}) for (const auto& item : *group)
            if (item.arguments == trial.arguments && item.returns != *trial.returns) return false;
    }
    for (const auto& c : plan.cases) {
        // Replacing a nested call can legitimately change its caller's return.
        const bool changed = replaced(c);
        for (const auto& call : c.calls) {
            if (call.function != fn.name || !call.returns || (changed && !call.replace)) continue;
            const auto it = expected.find({call.arguments, call.vectors});
            if (it != expected.end() && it->second != *call.returns) return false;
        }
    }
    return true;
}

// Edges and identity labels are both local to a caller. Distinctness is
// required between identities, not between repeated uses of one identity.
inline bool argument_origins_valid(const CppProcedurePlan& plan, const std::set<std::string>& names) {
    if (plan.argument_origins.empty()) return true;
    if (plan.argument_origins.size() > cpp_plan_origin_limit ||
        !cpp_plan_capability("argumentOrigins", plan.catalog_version)) return false;
    using Key = std::pair<std::string, std::string>;
    using Trials = std::bitset<256>;
    struct Slot { const CppPlanArgumentOrigin* origin; bool writable, boolean; };
    std::map<Key, std::map<int, Slot>> slots;
    std::map<Key, std::vector<Key>> bindings;
    std::map<Key, std::map<std::string, std::set<Key>>> groups;
    for (const auto& origin : plan.argument_origins) {
        const auto fn = std::ranges::find(plan.functions, origin.function, &CppPlanFunction::name);
        if ((origin.caller != "main" && !names.contains(origin.caller)) ||
            fn == plan.functions.end() || origin.argument < 0 ||
            static_cast<std::size_t>(origin.argument) >= fn->parameters.size() ||
            (!origin.binding.empty() && !cpp_procedure_identifier(origin.binding)) ||
            (!origin.distinct_group.empty() && !cpp_procedure_identifier(origin.distinct_group))) return false;
        const auto& param = fn->parameters[origin.argument];
        const Key edge{origin.caller, origin.function};
        if (param == "constIntVectorRef" || (param == "intRef" && origin.constant) ||
            !slots[edge].emplace(origin.argument, Slot{&origin, param == "intRef", param == "boolValue"}).second)
            return false;
        if (!origin.binding.empty()) bindings[{origin.caller, origin.binding}].push_back(edge);
        if (!origin.distinct_group.empty()) {
            // A qualified slot key cannot collide with a binding identifier.
            const auto member = origin.binding.empty() ? origin.function + "/" + std::to_string(origin.argument)
                                                        : origin.binding;
            groups[{origin.caller, origin.distinct_group}][member].insert(edge);
        }
    }
    std::map<Key, Trials> active;
    std::set<Key> repeated;
    for (std::size_t i = 0; i < plan.cases.size(); ++i) {
        const auto& calls = plan.cases[i].calls;
        std::map<std::string, std::size_t> counts;
        for (const auto& call : calls) ++counts[call.function];
        struct Facts {
            bool constant = false, writable = false, conflict = false;
            std::optional<int> integer;
            std::optional<bool> truth;
        };
        std::map<Key, Facts> observed;
        for (const auto& call : calls) {
            const Key edge{call.caller, call.function};
            const auto found = slots.find(edge);
            if (found == slots.end()) continue;
            if (active[edge].test(i)) repeated.insert(edge);
            active[edge].set(i);
            for (const auto& [arg, slot] : found->second) {
                const auto& origin = *slot.origin;
                const bool writable = slot.writable ||
                    std::ranges::find(call.mutable_arguments, arg) != call.mutable_arguments.end();
                if (writable && origin.constant) return false;
                // Repeated invocations of a nested caller create new objects.
                if (origin.binding.empty() || (call.caller != "main" && counts[call.caller] != 1)) continue;
                auto& facts = observed[{call.caller, origin.binding}];
                facts.constant |= origin.constant;
                facts.writable |= writable;
                if (call.caller == "main") {
                    const int value = call.arguments[arg];
                    // Compare within one conversion domain. An object such
                    // as 0.5 converts to 0 and true at different parameters.
                    if (slot.boolean) {
                        facts.conflict |= facts.truth && *facts.truth != (value != 0);
                        facts.truth = value != 0;
                    } else {
                        facts.conflict |= facts.integer && *facts.integer != value;
                        facts.integer = value;
                    }
                }
                if (facts.constant && (facts.writable || facts.conflict)) return false;
            }
        }
    }
    if (active.size() != slots.size()) return false;
    for (const auto& [binding, edges] : bindings) {
        if (edges.size() == 1 && !repeated.contains(edges.front())) return false;
        for (auto a = edges.begin(); a != edges.end(); ++a)
            for (auto b = edges.begin(); b != a; ++b)
                if ((active.at(*a) & active.at(*b)).none()) return false;
    }
    for (const auto& [group, members] : groups) {
        if (members.size() < 2) return false;
        std::vector<Trials> witnessed;
        for (const auto& [identity, edges] : members) {
            Trials trials;
            for (const auto& edge : edges) trials |= active.at(edge);
            for (const auto& other : witnessed) if ((trials & other).none()) return false;
            witnessed.push_back(trials);
        }
    }
    return true;
}

inline bool call_obligations_valid(const CppProcedurePlan& plan, const std::set<std::string>& names) {
    if (plan.call_forms.size() > 64 || plan.local_totals.size() > 64 ||
        (!plan.call_forms.empty() && !cpp_plan_capability("callForms", plan.catalog_version)) ||
        (!plan.local_totals.empty() && !cpp_plan_capability("localTotals", plan.catalog_version))) return false;
    const auto called = [&](const auto& name, bool from_main) {
        return std::ranges::any_of(plan.cases, [&](const auto& c) {
            return std::ranges::any_of(c.calls, [&](const auto& call) {
                return call.function == name && (!from_main || call.caller == "main");
            });
        });
    };
    for (const auto& fn : plan.functions) if (!fn.preserve_vectors.empty()) {
        if (!cpp_plan_capability("preserveVectors", plan.catalog_version) ||
            fn.preserve_vectors.size() > fn.parameters.size() ||
            (fn.function_cases.empty() && !called(fn.name, false))) return false;
        std::set<int> indices;
        for (int index : fn.preserve_vectors)
            if (index < 0 || static_cast<std::size_t>(index) >= fn.parameters.size() ||
                fn.parameters[index] != "constIntVectorRef" || !indices.insert(index).second) return false;
    }
    std::set<std::pair<std::string, std::set<std::string>>> groups;
    for (const auto& group : plan.call_forms) {
        if ((group.caller != "main" && !names.contains(group.caller)) ||
            group.functions.empty() || group.functions.size() > names.size() ||
            group.short_count < 0 || group.qualified_count < 0 ||
            static_cast<std::size_t>(group.short_count) + static_cast<std::size_t>(group.qualified_count)
                != group.functions.size()) return false;
        const std::set<std::string> members(group.functions.begin(), group.functions.end());
        if (members.size() != group.functions.size() || !groups.emplace(group.caller, members).second ||
            !std::ranges::all_of(members, [&](const auto& name) { return names.contains(name); })) return false;
        bool observed = false;
        for (const auto& c : plan.cases) {
            std::set<std::string> used;
            for (const auto& call : c.calls)
                if (call.caller == group.caller && members.contains(call.function)) used.insert(call.function);
            if (used.empty()) continue;
            if (used.size() != members.size()) return false;
            observed = true;
        }
        if (!observed) return false;
    }
    std::set<std::pair<std::string, int>> totals;
    std::map<std::string, std::set<std::string>> distinct;
    for (const auto& total : plan.local_totals) {
        const auto fn = std::ranges::find(plan.functions, total.function, &CppPlanFunction::name);
        if (fn == plan.functions.end() || fn->return_type != "int" ||
            total.output_field < 0 || total.output_field >= 2048 ||
            !totals.emplace(total.function, total.output_field).second || !called(total.function, true)) return false;
        if (!total.distinct_group.empty() &&
            (!cpp_plan_capability("distinctGroup", plan.catalog_version) ||
             !cpp_procedure_identifier(total.distinct_group) ||
             !distinct[total.distinct_group].insert(total.function).second)) return false;
    }
    if (!distinct.empty()) {
        // Pairwise witnesses can come from separate executions.
        std::map<std::string, std::bitset<256>> active;
        for (std::size_t i = 0; i < plan.cases.size(); ++i)
            for (const auto& call : plan.cases[i].calls)
                if (call.caller == "main") active[call.function].set(i);
        for (const auto& [group, members] : distinct) {
            if (members.size() < 2) return false;
            for (auto i = members.begin(); i != members.end(); ++i)
                for (auto j = members.begin(); j != i; ++j)
                    if ((active.at(*i) & active.at(*j)).none()) return false;
        }
    }
    return true;
}

inline bool output_fields_valid(const CppProcedurePlan& plan) {
    using Fields = std::vector<std::pair<std::size_t, long long>>;
    Fields constants;
    for (const auto& f : plan.functions) for (const auto& v : f.constant_calls) {
        if (v.output_field >= 0)
            constants.emplace_back(static_cast<std::size_t>(v.output_field),
                                   static_cast<long long>(v.returns) * v.scale + v.offset);
    }
    if (constants.empty() && plan.local_totals.empty()) return true;
    for (const auto& c : plan.cases) {
        Fields fields;
        if (!c.literal && !replaced(c)) fields = constants;
        for (const auto& total : plan.local_totals) {
            long long sum = 0;
            bool active = false;
            for (const auto& call : c.calls) {
                if (call.caller != "main" || call.function != total.function) continue;
                if (!call.returns) return false;
                active = true;
                sum += call.replace.value_or(*call.returns);
            }
            if (active) fields.emplace_back(static_cast<std::size_t>(total.output_field), sum);
        }
        if (fields.empty()) continue;
        std::size_t width = 0;
        for (const auto& item : fields) width = (std::max)(width, item.first + 1);
        // A single complete output must satisfy every applicable field.
        if (!std::ranges::any_of(c.outputs, [&](const auto& out) {
            std::vector<long long> values;
            values.reserve(width);
            collect_output_fields(out, values, width);
            return std::ranges::all_of(fields, [&](const auto& field) {
                return field.first < values.size() && values[field.first] == field.second;
            });
        })) return false;
    }
    return true;
}
using LoopGroups = std::map<std::string, std::pair<std::string, bool>>;
inline bool flow_valid(const CppPlanCall& call, const CppPlanFunction& fn,
                       LoopGroups& groups, std::size_t& contributions, int version) {
    if (call.all_turns && call.loop_group.empty()) return false;
    if (!call.loop_group.empty()) {
        const auto group = std::pair{call.caller, call.all_turns};
        if (!cpp_procedure_identifier(call.loop_group) ||
            groups.emplace(call.loop_group, group).first->second != group) return false;
    }
    std::set<int> indices;
    for (int index : call.mutable_arguments) {
        if (index < 0 || static_cast<std::size_t>(index) >= fn.parameters.size() ||
            fn.parameters[index] == "constIntVectorRef" || !indices.insert(index).second) return false;
    }
    if (call.effects.size() > 8) return false;
    std::map<std::string, int> alternatives;
    for (auto it = call.effects.begin(); it != call.effects.end(); ++it) {
        const auto& effect = *it;
        if (!effect.any_of.empty()) {
            if (!cpp_procedure_identifier(effect.any_of)) return false;
            ++alternatives[effect.any_of];
        }
        const auto cap = cpp_plan_capability(effect.source, version);
        if (!cap || !cap->has("effect")) return false;
        if (cap->has("grouping")) {
            if (effect.grouping != "turns" && effect.grouping != "terms") return false;
            if (effect.target == -1 && fn.return_type != "int") return false;
        } else if (!effect.grouping.empty()) return false;
        if (cap->has("affine")) {
            if (!affine_valid(effect.scale, effect.offset)) return false;
        } else if (effect.scale != 1 || effect.offset) return false;
        if (cap->has("sequences")) {
            if (effect.sequences.empty() || effect.sequences.size() > 8 ||
                effect.min_hits != 1 || effect.first) return false;
            for (const auto& sequence : effect.sequences) {
                if (sequence.empty() || sequence.size() > 128 ||
                    !std::ranges::all_of(sequence, bounded)) return false;
                contributions += sequence.size();
                if (contributions > cpp_plan_contribution_limit) return false;
            }
        } else if (!effect.sequences.empty()) return false;
        if (effect.min_hits < 1 || effect.min_hits > 4096 ||
            (effect.response_delta && (!cap->has("responseDelta") || !bounded(effect.response_delta))) ||
            std::find(call.effects.begin(), it, effect) != it) return false;
        if (effect.target == -1) {
            if (!call.returns || (fn.return_type != "int" && fn.return_type != "bool")) return false;
            if (fn.return_type == "bool" && effect.response_delta &&
                effect.response_delta != (*call.returns ? -1 : 1)) return false;
        } else if (effect.target < 0 || static_cast<std::size_t>(effect.target) >= fn.parameters.size() ||
                   fn.parameters[effect.target] != "intRef" || call.after.empty()) return false;
    }
    return std::ranges::all_of(alternatives, [](const auto& item) { return item.second >= 2; });
}

// The loader checks header membership against the original editor, even
// when there is no preservation rule and no template in the executable plan.
inline bool project_obligations_valid(const CppProcedurePlan& plan, const std::set<std::string>& selected) {
    if (plan.headers.empty() && plan.fixed_files.empty()) return true;
    const auto allows = [&](auto name) { return cpp_plan_capability(name, plan.catalog_version) != nullptr; };
    if (selected.empty() || plan.headers.size() > 256 || plan.fixed_files.size() > 256 ||
        (!plan.fixed_files.empty() && !allows("fixedFiles"))) return false;
    std::set<std::string> fixed, headers;
    for (const auto& path : plan.fixed_files)
        if (path.empty() || !fixed.insert(path).second ||
            std::ranges::find(plan.project_files, path, &CppProjectFiles::value_type::first) == plan.project_files.end())
            return false;
    for (const auto& h : plan.headers) {
        if (h.file.empty() || selected.contains(h.file) || !headers.insert(h.file).second ||
            (h.declarations.empty() && h.included_by.empty() && h.guard.empty()) ||
            (!h.guard.empty() && (!allows("guard") || !cpp_procedure_identifier(h.guard))) ||
            (!h.declarations.empty() && !allows("declarations")) ||
            (!h.included_by.empty() && !allows("includedBy")) ||
            h.declarations.size() > plan.functions.size() || h.included_by.size() > selected.size()) return false;
        std::set<std::string> names, clients;
        for (const auto& name : h.declarations) {
            const auto fn = std::ranges::find(plan.functions, name, &CppPlanFunction::name);
            if (fn == plan.functions.end() || fn->match_by_signature || !names.insert(name).second) return false;
        }
        for (const auto& path : h.included_by)
            if (!selected.contains(path) || !clients.insert(path).second) return false;
    }
    return true;
}
} // namespace cpp_plan_detail

inline bool cpp_plan_valid(const CppProcedurePlan& plan, std::string_view preserve,
                           std::string_view template_source) {
    using namespace cpp_plan_detail;
    const bool standalone = preserve == "program" ||
        (preserve == "none" && (!plan.headers.empty() || !plan.fixed_files.empty()));
    if (plan.catalog_version < 1 || plan.catalog_version > cpp_plan_catalog_version ||
        !cpp_procedure_identifier(plan.id) ||
        (preserve != "none" && preserve != "program" && preserve != "slots") ||
        plan.functions.size() > 12 || plan.relations.size() > 12 || plan.cases.size() > 256 ||
        (plan.functions.empty() && (!standalone || !plan.cases.empty()))) return false;
    bool needs_source = preserve != "none" || !plan.fixed_files.empty(), has_local_using = false;
    const std::set<std::string> selected(plan.source_files.begin(), plan.source_files.end());
    if (selected.size() != plan.source_files.size() || selected.contains("") || selected.size() > 256 ||
        !project_obligations_valid(plan, selected))
        return false;
    std::set<std::string> names, relations;
    for (const auto& f : plan.functions) {
        needs_source |= f.preserve;
        has_local_using |= f.local_using;
        if (!name_valid(f.name) || !names.insert(f.name).second ||
            (!f.file.empty() && !selected.contains(f.file)) ||
            (f.local_using && !f.name.contains("::")) ||
            (f.assertion_placement && f.assertions.empty()) ||
            (f.return_type != "int" && f.return_type != "void" && f.return_type != "bool" &&
             f.return_type != "string") ||
            f.parameters.size() > 4 || !values_valid(f, f.assertions, plan, false) ||
            !values_valid(f, f.constant_calls, plan, true))
            return false;
        for (const auto& p : f.parameters)
            if (p != "intValue" && p != "boolValue" && p != "intRef" && p != "constIntRef" &&
                p != "constIntVectorRef") return false;
    }
    if (plan.prohibit_using_namespace && !has_local_using) return false;
    if (selected.empty()) {
        if (!plan.project_files.empty() || needs_source != !template_source.empty()) return false;
    } else {
        if (!template_source.empty() || needs_source != !plan.project_files.empty()) return false;
        if (needs_source) {
            std::set<std::string> paths;
            for (const auto& file : plan.project_files)
                if (!paths.insert(file.first).second) return false;
            for (const auto& path : selected) if (!paths.contains(path)) return false;
        }
    }
    if (std::ranges::any_of(plan.functions, [](const auto& f) { return !f.constant_calls.empty(); }) &&
        std::ranges::none_of(plan.cases, [](const auto& c) { return !c.literal && !replaced(c); })) return false;
    const auto fn = [&](const auto& name) {
        return std::ranges::find(plan.functions, name, &CppPlanFunction::name);
    };
    for (const auto& r : plan.relations) {
        const auto f = fn(r.function);
        if (f == plan.functions.end() || !relations.insert(r.function).second || !relation_valid(*f, r)) return false;
    }
    std::size_t contributions = 0;
    for (const auto& c : plan.cases) {
        if (!text_valid(c.standard_input) || c.calls.size() > 128 || c.outputs.empty() || c.outputs.size() > 4 ||
            (c.main_writes && !text_valid(*c.main_writes))) return false;
        if (c.literal) {
            const auto [from, to] = *c.literal;
            if (from < 0 || from == to || !bounded(from) || !bounded(to)) return false;
        }
        std::set<std::string> outputs;
        for (const auto& o : c.outputs) if (!text_valid(o) || !outputs.insert(normalize(o)).second) return false;
        std::set<std::string> reached{"main"};
        std::map<std::string, std::size_t> binding_uses;
        LoopGroups groups;
        const CppPlanCall* change = nullptr;
        for (const auto& call : c.calls) {
            const auto f = fn(call.function);
            if (f == plan.functions.end() || !call_arguments_valid(*f, call) ||
                !flow_valid(call, *f, groups, contributions, plan.catalog_version) ||
                (call.caller == call.function && relations.contains(call.function)) ||
                (c.ordered && !reached.contains(call.caller)) || (call.writes && !text_valid(*call.writes)) ||
                (call.returns && (f->return_type == "void" || f->return_type == "string" ||
                                  !scalar(*call.returns, f->return_type))) ||
                (call.text_returns && (f->return_type != "string" || !text_valid(*call.text_returns)))) return false;
            if (!call.bindings.empty() && (call.bindings.size() != f->parameters.size() ||
                std::ranges::all_of(call.bindings, [](const auto& id) { return id.empty(); }))) return false;
            for (std::size_t i = 0; i < f->parameters.size(); ++i) {
                const auto& type = f->parameters[i];
                if (!call.bindings.empty() && !call.bindings[i].empty()) {
                    if ((type != "intRef" && type != "constIntRef") ||
                        !cpp_procedure_identifier(call.bindings[i])) return false;
                    ++binding_uses[call.bindings[i]];
                }
            }
            // A relation also governs calls from main or from another
            // function. Each argument tuple has a single expected result.
            const auto relation = std::ranges::find(plan.relations, call.function, &CppPlanRelation::function);
            if (relation != plan.relations.end()) {
                const auto row = std::ranges::find(relation->rows, call.arguments, &CppPlanRow::arguments);
                if (row == relation->rows.end() || (call.returns && *call.returns != row->returns)) return false;
            }
            if (!call.after.empty()) {
                if (!mutable_reference(*f) || !arguments_valid(*f, call.after)) return false;
                for (std::size_t i = 0; i < call.after.size(); ++i)
                    if (f->parameters[i] != "intRef" && call.after[i] != call.arguments[i]) return false;
            }
            if (call.replace) {
                if (change || !call.returns || call.returns == call.replace ||
                    !scalar(*call.replace, f->return_type)) return false;
                change = &call;
            }
            if (call.text_replace) {
                if (change || !call.text_returns || call.text_returns == call.text_replace ||
                    !text_valid(*call.text_replace)) return false;
                change = &call;
            }
            if (reached.contains(call.caller)) reached.insert(call.function);
        }
        for (const auto& entry : binding_uses) if (entry.second < 2) return false;
        if (!c.ordered) {
            for (;;) {
                const auto before = reached.size();
                for (const auto& call : c.calls)
                    if (reached.contains(call.caller)) reached.insert(call.function);
                if (before == reached.size()) break;
            }
            for (const auto& call : c.calls) if (!reached.contains(call.caller)) return false;
        }
        // No credit for 'uses return' without a matched control with an
        // observable difference, including when the original result is zero.
        if (change && !std::ranges::any_of(plan.cases, [&](const auto& base) {
            return base.standard_input == c.standard_input && base.literal == c.literal && !replaced(base) &&
                std::ranges::none_of(base.outputs, [&](const auto& out) { return outputs.contains(normalize(out)); }) &&
                std::ranges::any_of(base.calls, [&](const auto& call) {
                    return call.function == change->function && call.caller == change->caller &&
                        call.arguments == change->arguments && call.vectors == change->vectors &&
                        call.returns == change->returns && call.text_returns == change->text_returns;
                });
        })) return false;
    }
    for (const auto& f : plan.functions) if (!function_cases_valid(plan, f)) return false;
    return call_obligations_valid(plan, names) && argument_origins_valid(plan, names) && output_fields_valid(plan);
}

// Frame the typed plan used at execution. Counts, optional fields including
// explicit zero and empty writes, and every ordered element have distinct
// representations. Reformatting JSON or spelling a default leaves it intact.
inline std::string cpp_plan_frame(const CppProcedurePlan& plan, std::string_view preserve,
                                  std::string_view template_source, int revision) {
    std::string frame = "procedure-v1/";
    const auto text = [&](std::string_view s) { frame += std::to_string(s.size()) + ":"; frame += s; };
    const auto number = [&](auto n) { text(std::to_string(n)); };
    const auto args = [&](const auto& values) {
        number(values.size());
        for (auto v : values) number(v);
    };
    const auto optional_field = [&](const auto& value, auto put) {
        number(value.has_value());
        if (value) put(*value);
    };
    // Keep the existing frame byte-for-byte for scalar single-source plans.
    // Project selection, preserved files and all additional observations are
    // part of the new seal. A student's submitted files are sealed separately.
    const bool flow = plan.catalog_version != 1 ||
        std::ranges::any_of(plan.functions, &CppPlanFunction::assertion_placement) ||
        std::ranges::any_of(plan.cases, [](const auto& c) {
            return std::ranges::any_of(c.calls, [](const auto& call) {
                return !call.mutable_arguments.empty() || !call.loop_group.empty() || !call.effects.empty();
            });
        });
    const bool extended = flow || !plan.source_files.empty() || plan.prohibit_using_namespace ||
        std::ranges::any_of(plan.functions, [](const auto& f) { return f.local_using || f.match_by_signature || !f.file.empty(); }) ||
        std::ranges::any_of(plan.cases, [](const auto& c) {
            return std::ranges::any_of(c.calls, [](const auto& call) {
                return call.text_returns || call.text_replace || !call.vectors.empty() || !call.bindings.empty();
            });
        });
    if (extended) {
        frame = plan.catalog_version >= 6 ? "procedure-v8/" : plan.catalog_version >= 5 ? "procedure-v7/" :
            plan.catalog_version >= 4 ? "procedure-v6/" : plan.catalog_version >= 3 ? "procedure-v5/" :
            plan.catalog_version != 1 ? "procedure-v4/" : flow ? "procedure-v3/" : "procedure-v2/";
        if (plan.catalog_version != 1) number(plan.catalog_version);
        if (plan.catalog_version >= 3) {
            number(plan.call_forms.size());
            for (const auto& group : plan.call_forms) {
                text(group.caller); number(group.functions.size());
                for (const auto& name : group.functions) text(name);
                number(group.short_count); number(group.qualified_count);
            }
            number(plan.local_totals.size());
            for (const auto& total : plan.local_totals) {
                text(total.function); number(total.output_field);
                if (plan.catalog_version >= 4) text(total.distinct_group);
            }
        }
        if (plan.catalog_version >= 5) {
            number(plan.headers.size());
            for (const auto& h : plan.headers) {
                text(h.file);
                number(h.declarations.size());
                for (const auto& name : h.declarations) text(name);
                number(h.included_by.size());
                for (const auto& path : h.included_by) text(path);
                text(h.guard);
            }
            number(plan.fixed_files.size());
            for (const auto& path : plan.fixed_files) text(path);
        }
        if (plan.catalog_version >= 6) {
            number(plan.argument_origins.size());
            for (const auto& origin : plan.argument_origins) {
                text(origin.caller); text(origin.function); number(origin.argument);
                number(origin.local); number(origin.constant); text(origin.binding); text(origin.distinct_group);
            }
        }
        number(plan.prohibit_using_namespace);
        number(plan.source_files.size());
        for (const auto& path : plan.source_files) text(path);
        number(plan.project_files.size());
        for (const auto& [path, source] : plan.project_files) { text(path); text(source); }
    }
    text(plan.id); number(revision); text(preserve); text(template_source);
    number(plan.functions.size());
    for (const auto& f : plan.functions) {
        text(f.name); text(f.return_type); number(f.parameters.size());
        for (const auto& p : f.parameters) text(p);
        number(f.preserve); number(f.is_constexpr); number(f.loop);
        if (extended) { text(f.file); number(f.local_using); number(f.match_by_signature); }
        if (flow) number(f.assertion_placement);
        if (plan.catalog_version >= 3) args(f.preserve_vectors);
        if (plan.catalog_version >= 4) {
            number(f.function_cases.size());
            for (const auto& trial : f.function_cases) {
                args(trial.arguments); number(trial.vectors.size());
                for (const auto& [index, values] : trial.vectors) { number(index); args(values); }
                optional_field(trial.returns, number);
            }
        }
        for (const auto* group : {&f.assertions, &f.constant_calls}) {
            number(group->size());
            for (const auto& v : *group) {
                args(v.arguments); number(v.returns);
                if (plan.catalog_version != 1) { number(v.output_field); number(v.scale); number(v.offset); }
            }
        }
    }
    number(plan.relations.size());
    for (const auto& r : plan.relations) {
        text(r.function); number(r.rows.size());
        for (const auto& row : r.rows) {
            args(row.arguments); number(row.returns); number(row.children.size());
            for (const auto& child : row.children) args(child);
            number(row.delta); number(row.response_delta);
        }
    }
    number(plan.cases.size());
    for (const auto& c : plan.cases) {
        text(c.standard_input); number(c.outputs.size());
        for (const auto& output : c.outputs) text(output);
        optional_field(c.literal, [&](const auto& v) { number(v.first); number(v.second); });
        number(c.ordered); optional_field(c.main_writes, text);
        number(c.calls.size());
        for (const auto& call : c.calls) {
            text(call.function); text(call.caller); args(call.arguments);
            optional_field(call.returns, number); args(call.after);
            optional_field(call.writes, text); optional_field(call.replace, number);
            if (extended) {
                optional_field(call.text_returns, text); optional_field(call.text_replace, text);
                number(call.bindings.size());
                for (const auto& binding : call.bindings) text(binding);
                number(call.vectors.size());
                for (const auto& [index, values] : call.vectors) { number(index); args(values); }
            }
            if (flow) {
                args(call.mutable_arguments); text(call.loop_group);
                if (call.all_turns) text("loopCoverage");
                number(call.effects.size());
                for (const auto& e : call.effects) {
                    text(e.source); number(e.target); number(e.min_hits); number(e.first); number(e.response_delta);
                    if (plan.catalog_version != 1) { text(e.grouping); number(e.scale); number(e.offset); }
                    if (!e.any_of.empty()) { text("anyOf"); text(e.any_of); }
                    if (!e.sequences.empty()) {
                        text("sequences"); number(e.sequences.size());
                        for (const auto& sequence : e.sequences) args(sequence);
                    }
                }
            }
        }
    }
    return frame;
}

} // namespace lgaed::curriculum
