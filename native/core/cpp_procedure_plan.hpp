#pragma once

#include "cpp_procedure_contract.hpp"
#include "cpp_project.hpp"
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
    bool operator==(const CppPlanValue&) const = default;
};
struct CppPlanFunction {
    std::string name, return_type;
    std::vector<std::string> parameters;
    bool preserve = false, is_constexpr = false, loop = false;
    std::vector<CppPlanValue> assertions, constant_calls;
    std::string file;
    bool local_using = false, match_by_signature = false;
    bool assertion_placement = false;
    bool operator==(const CppPlanFunction&) const = default;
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
struct CppPlanCase {
    std::string standard_input;
    std::vector<std::string> outputs;
    std::optional<std::pair<int,int>> literal;
    std::vector<CppPlanCall> calls;
    bool ordered = true;
    std::optional<std::string> main_writes;
    bool operator==(const CppPlanCase&) const = default;
};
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
    bool operator==(const CppProcedurePlan&) const = default;
};

// A feature name alone cannot detect deletion of the second of two
// obligations of the same kind. Include their positions, routes and
// normalized options in one compact coverage marker (see procedure.py).
// FNV-1a is a consistency check, not an authenticity or progress seal.
inline std::string cpp_flow_coverage(const CppProcedurePlan& plan) {
    std::uint64_t hash = 14695981039346656037ULL;
    bool present = false;
    const auto field = [&](std::string_view value) {
        present = true;
        // Every field is a validated ASCII identifier, an enum or a number.
        for (const unsigned char c : value) hash = (hash ^ c) * 1099511628211ULL;
        hash = (hash ^ '/') * 1099511628211ULL;
    };
    const auto number = [&](auto n) { field(std::to_string(n)); };
    for (std::size_t i = 0; i < plan.functions.size(); ++i) {
        const auto& fn = plan.functions[i];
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
            if (call.mutable_arguments.empty() && call.loop_group.empty() && call.effects.empty()) continue;
            field("call"); number(i); number(j); field(call.caller); field(call.function); field(call.loop_group);
            for (int index : call.mutable_arguments) number(index);
            if (call.all_turns) field("loopCoverage");
            for (const auto& effect : call.effects) {
                field(effect.source); number(effect.target); number(effect.min_hits);
                field(effect.first ? "first" : "last"); number(effect.response_delta);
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
    for (const auto& f : plan.functions) {
        if (!f.file.empty()) add("file");
        if (f.local_using) add("localUsing");
        if (f.match_by_signature) add("matchBySignature");
        if (f.preserve) add("preserve");
        if (f.is_constexpr) add("constexpr");
        if (f.loop) add("loop");
        if (f.assertion_placement) add("assertionPlacement");
        if (!f.assertions.empty()) add("assertions");
        if (!f.constant_calls.empty()) add("constantCalls");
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
inline bool mutable_reference(const CppPlanFunction& f) {
    return std::ranges::find(f.parameters, "intRef") != f.parameters.end();
}
inline bool vector_parameter(const CppPlanFunction& f) {
    return std::ranges::find(f.parameters, "constIntVectorRef") != f.parameters.end();
}
inline bool values_valid(const CppPlanFunction& f, const std::vector<CppPlanValue>& values) {
    if (values.empty()) return true;
    if (!f.is_constexpr || (f.return_type != "int" && f.return_type != "bool") ||
        mutable_reference(f) || vector_parameter(f) || values.size() > 64) return false;
    std::set<std::vector<int>> seen;
    for (const auto& v : values)
        if (!arguments_valid(f, v.arguments) || !scalar(v.returns, f.return_type) ||
            !seen.insert(v.arguments).second) return false;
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
using LoopGroups = std::map<std::string, std::pair<std::string, bool>>;
inline bool flow_valid(const CppPlanCall& call, const CppPlanFunction& fn,
                       LoopGroups& groups, std::size_t& contributions) {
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
        const bool per_turn = effect.source == "contributions";
        if (per_turn) {
            if (effect.sequences.empty() || effect.sequences.size() > 8 ||
                effect.min_hits != 1 || effect.first) return false;
            for (const auto& sequence : effect.sequences) {
                if (sequence.empty() || sequence.size() > 128 ||
                    !std::ranges::all_of(sequence, bounded)) return false;
                contributions += sequence.size();
                if (contributions > cpp_plan_contribution_limit) return false;
            }
        } else if (!effect.sequences.empty()) return false;
        if ((!per_turn && effect.source != "loopUpdate" && effect.source != "iteration" && effect.source != "branch") ||
            effect.min_hits < 1 || effect.min_hits > 4096 ||
            (effect.response_delta && ((!per_turn && effect.source != "loopUpdate") || !bounded(effect.response_delta))) ||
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
} // namespace cpp_plan_detail

inline bool cpp_plan_valid(const CppProcedurePlan& plan, std::string_view preserve,
                           std::string_view template_source) {
    using namespace cpp_plan_detail;
    if (!cpp_procedure_identifier(plan.id) ||
        (preserve != "none" && preserve != "program" && preserve != "slots") ||
        plan.functions.size() > 12 || plan.relations.size() > 12 || plan.cases.size() > 256 ||
        (plan.functions.empty() && (preserve != "program" || !plan.cases.empty()))) return false;
    bool needs_source = preserve != "none", has_local_using = false;
    const std::set<std::string> selected(plan.source_files.begin(), plan.source_files.end());
    if (selected.size() != plan.source_files.size() || selected.contains("") || selected.size() > 256)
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
            f.parameters.size() > 4 || !values_valid(f, f.assertions) || !values_valid(f, f.constant_calls))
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
            if (f == plan.functions.end() || !arguments_valid(*f, call.arguments) ||
                !flow_valid(call, *f, groups, contributions) ||
                (call.caller == call.function && relations.contains(call.function)) ||
                (c.ordered && !reached.contains(call.caller)) || (call.writes && !text_valid(*call.writes)) ||
                (call.returns && (f->return_type == "void" || f->return_type == "string" ||
                                  !scalar(*call.returns, f->return_type))) ||
                (call.text_returns && (f->return_type != "string" || !text_valid(*call.text_returns)))) return false;
            if (!call.bindings.empty() && (call.bindings.size() != f->parameters.size() ||
                std::ranges::all_of(call.bindings, [](const auto& id) { return id.empty(); }))) return false;
            if (call.vectors.size() > f->parameters.size() ||
                (!call.vectors.empty() && call.vectors.rbegin()->first >= f->parameters.size())) return false;
            for (std::size_t i = 0; i < f->parameters.size(); ++i) {
                const auto& type = f->parameters[i];
                if (call.vectors.contains(i) != (type == "constIntVectorRef")) return false;
                if (type == "constIntVectorRef") {
                    const auto& values = call.vectors.at(i);
                    if (call.arguments[i] || values.size() > 256 ||
                        !std::ranges::all_of(values, bounded)) return false;
                }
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
    return true;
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
    const bool flow = std::ranges::any_of(plan.functions, &CppPlanFunction::assertion_placement) ||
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
        frame = flow ? "procedure-v3/" : "procedure-v2/";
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
        for (const auto* group : {&f.assertions, &f.constant_calls}) {
            number(group->size());
            for (const auto& v : *group) { args(v.arguments); number(v.returns); }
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
