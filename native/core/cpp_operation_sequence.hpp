#pragma once

#include "core/cpp_sqrt_usage_check.hpp"

namespace lgaed::curriculum {
namespace cpp_operation_sequence_detail {

inline std::string marker(std::string_view nonce) {
    return "LGAED_STEPS_" + std::string(nonce) + ":";
}

// Private drivers observe one execution at a time. Each event must consume the
// previous event's value. A forced run changes one intermediate result and lets
// the student's own control flow produce the corresponding output.
inline constexpr std::string_view observer = R"CPP(#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <utility>
#include <vector>
namespace @N@ {
using Base = ::std::vector<double>;
using Integers = ::std::vector<int>;
enum Mode { ordinary, forceRejected, forceInteger, forceComparisonFalse = 3, forceLookup };
inline constexpr Mode mode = @MODE@;
inline constexpr double lower = @LOWER@, upper = @UPPER@;
inline constexpr bool guarded = @GUARD@, rounding = @ROUND@, sequence = @SAME@;
inline constexpr bool lookup = @LOOKUP@, report = @COPY@, seeded = @SEEDED@;
inline constexpr int seed = @SEED@, forced = @FORCED@;
inline const Base expected = {@VALUES@};
inline unsigned calls = 0, next_id = 0;
inline bool running = false, changed = false, compared = false;
inline bool finite_seen = false, rounded = false, converted = false, written = false;
inline double current = 0, intermediate = 0;
inline int prior = 0, carried = 0, converted_value = 0;
inline const int* destination = nullptr;
inline bool pending = false, searching = false, vector_verified = false;
inline const Integers* collection = nullptr;
inline Integers unique_values;

inline void event(const char* name) {
    ::std::fprintf(stderr, "\n@MARK@%s\n", name);
    ::std::fflush(stderr);
}
[[noreturn]] inline void fail(const char* name) {
    event(name);
    ::std::_Exit(86);
}
inline bool equal(double a, double b) {
    return a == b || (::std::isnan(a) && ::std::isnan(b));
}
inline bool valid() {
    return ::std::isfinite(current) && current >= lower && current <= upper;
}
inline void start(double value) {
    if (pending || searching) fail("LOOKUP_MISSING");
    if (running || calls >= expected.size() || !equal(value, expected[calls])) fail("CALL");
    current = intermediate = value;
    finite_seen = rounded = converted = written = false;
    running = true;
}
inline void begin(double value, int& target) {
    start(value);
    if (seeded && (!sequence || !calls) && target != seed) fail("SEED");
    if (sequence && calls && (destination != &target || target != carried)) fail("REFERENCE");
    destination = &target;
    prior = target;
}
template<class Predicate> bool finite(Predicate predicate, double x) {
    const bool actual = predicate(x);
    if (actual != ::std::isfinite(x)) fail("DOMAIN");
    if (running && equal(current, x)) finite_seen = true;
    return actual;
}
inline void require_domain() {
    if (!running || !valid() || (guarded && !finite_seen)) fail("DOMAIN");
}
inline double nearest(double (*operation)(double), double x) {
    if (!guarded) start(x);
    require_domain();
    if (rounded || !equal(current, x) ||
        operation != static_cast<double (*)(double)>(::std::round)) fail("ROUND");
    rounded = true;
    intermediate = operation(x);
    if (mode == forceInteger && !changed) {
        changed = true;
        intermediate = forced;
    }
    return intermediate;
}
inline int convert(double x) {
    if (!guarded && !rounding) start(x);
    if (rounding && !rounded) fail("ROUND");
    require_domain();
    if (converted || x != intermediate) fail("CAST");
    converted = true;
    converted_value = static_cast<int>(x);
    if (!rounding && mode == forceInteger && !changed) {
        changed = true;
        converted_value = forced;
    }
    if (!guarded) {
        running = false;
        ++calls;
    }
    return converted_value;
}
// In an assignment the right-hand side is evaluated before the left-hand
// side. This also catches an attempted write that leaves the same integer.
inline int& write_target(int& target) {
    if (!running || !valid() || destination != &target) fail("REJECT_WRITE");
    if (!converted || written) fail("WRITE");
    written = true;
    return target;
}
inline bool finish(bool accepted, int& target) {
    if (!running || destination != &target) fail("REFERENCE");
    if (!accepted && (written || target != prior)) fail("REJECT_WRITE");
    if (accepted != valid()) fail("ACCEPT");
    if (accepted && rounding && !rounded) fail("ROUND");
    if (accepted && !converted) fail("CAST");
    if (accepted && (!written || target != converted_value)) fail("WRITE");
    ++calls;
    running = false;
    if (accepted && mode == forceRejected && !changed) {
        changed = true;
        accepted = false;
        target = prior;
    }
    carried = target;
    pending = lookup && accepted;
    return accepted;
}

inline void begin_lookup(const Integers& values, int key) {
    if (!calls && !running) fail("CALL");
    if (running || searching || !pending) fail("LOOKUP_ORDER");
    if (key != carried) fail("LOOKUP_KEY");
    if ((collection && collection != &values) || values != unique_values) fail("COLLECTION");
    collection = &values;
    searching = true;
}
inline bool finish_lookup(bool found) {
    if (!searching) fail("LOOKUP_ORDER");
    const bool present = ::std::find(unique_values.begin(), unique_values.end(), carried) != unique_values.end();
    if (found != present) fail("LOOKUP_RESULT");
    if (mode == forceLookup && !changed) {
        changed = true;
        found = !found;
    }
    if (!found) unique_values.push_back(carried);
    pending = searching = false;
    return found;
}

// Each lookup checks the prefix before insertion. Check the same object's
// final contents before it is destroyed, including the last accepted value.
struct IntVector : Integers {
    using Integers::Integers;
    using Integers::operator=;
    ~IntVector() {
        if (collection == this) {
            if (running || searching || pending || calls != expected.size())
                fail(pending ? "LOOKUP_MISSING" : "COLLECTION");
            if (static_cast<const Integers&>(*this) != unique_values) fail("COLLECTION");
            vector_verified = true;
            collection = nullptr;
        } else if (!collection && !running && calls == expected.size() && empty() && unique_values.empty()) {
            vector_verified = true;
        }
    }
};
@VECTOR_OBSERVATION@
struct Completion {
    ~Completion() {
        if (running || calls != expected.size()) {
            event(guarded ? "CALL" : (rounding && !rounded ? "ROUND" : "CAST"));
        } else if (pending || searching) {
            event("LOOKUP_MISSING");
        } else if (lookup && (!vector_verified || collection)) {
            event("COLLECTION");
        } else if (report && !compared) {
            event(copies.empty() ? "COPY" : "COMPARE");
        } else if (mode != ordinary && mode != forceComparisonFalse && !changed) {
            event("CALL");
        } else {
            event("OK");
        }
    }
};
}
)CPP";

// Isolate the function from main, including invalid inputs that standard
// formatted console extraction cannot portably supply.
inline constexpr std::string_view boundaries = R"CPP(
    lower, upper,
    ::std::nextafter(lower, -::std::numeric_limits<double>::infinity()),
    ::std::nextafter(lower, upper),
    ::std::nextafter(upper, lower),
    ::std::nextafter(upper, ::std::numeric_limits<double>::infinity()),
    lower - 0.25, upper + 0.25, lower + 0.5, upper - 0.5,
    0.0, -0.0, 0.25, -0.25, 1.75, -1.75,
    -2.5, ::std::nextafter(-2.5, -3.0), ::std::nextafter(-2.5, -2.0),
    2.5, ::std::nextafter(2.5, 2.0), ::std::nextafter(2.5, 3.0),
    ::std::numeric_limits<double>::quiet_NaN(),
    ::std::numeric_limits<double>::infinity(),
    -::std::numeric_limits<double>::infinity()
)CPP";

struct Edit {
    std::size_t begin, end;
    std::string replacement;
};

inline std::optional<std::string> instrument(std::string_view source, const CppFunctionSignatureMatch& entry,
        const std::vector<CppFunctionSignatureMatch>& matches, const std::string& ns,
        bool independent, bool rounding, bool lookup, bool compare) {
    const auto scanned = cpp_expression_repair_detail::tokens(source);
    if (!scanned || !cpp_expression_repair_detail::source_tokens_valid(*scanned)) return {};
    const auto& tokens = *scanned;
    std::vector<Edit> edits;
    const std::string scope = "::" + ns + "::";
    const auto insert = [&](std::size_t pos, std::string text) {
        edits.push_back({pos, pos, std::move(text)});
    };
    const bool guarded = !matches.empty();
    if (independent) {
        edits.push_back({entry.body_open + 1, entry.body_close, "\nreturn 0;\n"});
    } else {
        insert(entry.body_open + 1, "\n" + scope + "Completion " + ns + "_completion;\n");
    }

    // Wrap the selected function bodies so every early return and either
    // orientation of a conditional passes through the same postcondition.
    for (std::size_t i = 0; i < matches.size(); ++i) {
        if (i && independent) continue;
        const auto& fn = matches[i];
        const auto& params = fn.parameter_names;
        if (params.size() != 2 || params[0].empty() || params[1].empty()) return {};
        insert(fn.body_open + 1, "\n" + scope + (i ? "begin_lookup(" : "begin(") +
            params[0] + ", " + params[1] + ");\nconst bool " + ns + "_result = ([&]() -> bool {\n");
        insert(fn.body_close, "\n})();\nreturn " + scope + (i ? "finish_lookup(" : "finish(") +
            ns + "_result" + (i ? "" : ", " + params[1]) + ");\n");
    }

    const auto next = [&](std::size_t i) { return cpp_guarded_usage_detail::skip_comments(tokens, i); };
    const auto qualified_start = [&](std::size_t i) {
        if (i >= 2 && tokens[i-1].value == "op:::" && tokens[i-2].value == "id:std") i -= 2;
        if (i && tokens[i-1].value == "op:::") --i;
        return tokens[i].begin;
    };
    const auto& operation = guarded ? matches.front() : entry;
    const auto target = guarded ? "id:" + operation.parameter_names[1] : std::string{};
    for (std::size_t i = 0; i < tokens.size(); ++i) {
        const auto& token = tokens[i];
        const auto& name = token.value;
        const bool in_main = token.begin > entry.body_open && token.end <= entry.body_close;
        if (independent && in_main) continue;
        if (independent && name == "id:main") {
            edits.push_back({token.begin, token.end, ns + "_original_main"});
            continue;
        }
        if (in_main && (lookup || compare) && name == "id:vector") {
            const auto open = next(i+1), type = next(open+1), close = next(type+1);
            if (close >= tokens.size() || tokens[open].value != "op:<" || tokens[close].value != "op:>") continue;
            if (compare && tokens[type].value == "id:double")
                edits.push_back({qualified_start(i), tokens[close].end, scope + "Vector"});
            if (lookup && tokens[type].value == "id:int")
                edits.push_back({qualified_start(i), tokens[close].end, scope + "IntVector"});
            continue;
        }
        if (token.begin <= operation.body_open || token.end > operation.body_close) continue;
        if ((guarded && name == "id:isfinite") || (rounding && name == "id:round")) {
            const auto open = next(i+1);
            if (open >= tokens.size() || tokens[open].value != "op:(") continue;
            // Preserve the student's actual callee. Replacing a bare name with
            // a standard function here could silently correct a shadowed call.
            const auto begin = qualified_start(i);
            const std::string callee(source.substr(begin, token.end - begin));
            const auto adapter = name == "id:round" ? "nearest(" + callee + ", "
                : "finite([&](double arg) { return " + callee + "(arg); }, ";
            edits.push_back({begin, tokens[open].end, scope + adapter});
        } else if (name == "id:static_cast") {
            const auto open = next(i+1), type = next(open+1), close = next(type+1), arguments = next(close+1);
            if (arguments < tokens.size() && tokens[open].value == "op:<" && tokens[type].value == "id:int"
                && tokens[close].value == "op:>" && tokens[arguments].value == "op:(")
                edits.push_back({token.begin, tokens[close].end, scope + "convert"});
        } else if (guarded && name == target) {
            const auto op = next(i+1);
            if (op < tokens.size() && tokens[op].value == "op:=")
                edits.push_back({token.begin, token.end, scope + "write_target(" + operation.parameter_names[1] + ")"});
        }
    }
    std::stable_sort(edits.begin(), edits.end(), [](const Edit& a, const Edit& b) {
        return a.begin < b.begin || (a.begin == b.begin && a.end < b.end);
    });
    std::string result;
    std::size_t pos = 0;
    for (const auto& edit : edits) {
        if (edit.begin < pos || edit.end > source.size()) return {};
        result.append(source.substr(pos, edit.begin - pos));
        result += edit.replacement;
        pos = edit.end;
    }
    result.append(source.substr(pos));
    if (independent) {
        result += "\nint main() {\n    " + scope + "Completion completed;\n    int seed = 17;\n"
            "    for (double value : " + scope + "expected) {\n"
            "        int target = ++seed;\n        (void)::" + operation.name + "(value, target);\n    }\n}\n";
    }
    return result;
}

} // namespace cpp_operation_sequence_detail

inline std::optional<std::string> make_cpp_operation_sequence_probe(
        std::string_view source, const CppReferenceCheck& spec, const CppReferenceCase& witness,
        const std::vector<CppFunctionSignatureMatch>& matches, std::string_view nonce, bool independent) {
    using namespace cpp_operation_sequence_detail;
    using cpp_sqrt_usage_detail::replace_all;
    if (!cpp_operation_contract_valid(spec) || matches.size() != spec.signatures.size()
        || (independent && matches.empty()) || !cpp_read_reference_usage_detail::valid_nonce(nonce)
        || source.find(nonce) != source.npos || std::ranges::find(spec.cases, witness) == spec.cases.end())
        return {};
    for (std::size_t i = 0; i < matches.size(); ++i)
        if (matches[i].name != spec.signatures[i].name) return {};

    const auto entry = cpp_function_signature_check(source, {"main", "int", {}});
    if (!entry) return {};
    const auto enabled = [&](std::string_view op) {
        return std::ranges::find(spec.operations, op) != spec.operations.end();
    };
    const std::string ns = "lgaed_steps_" + std::string(nonce);
    const bool rounding = enabled("round");
    const bool lookup = !independent && enabled("lookupOnSuccess");
    const bool compare = !independent && enabled("compareOriginal");
    const auto instrumented = instrument(source, *entry, matches, ns, independent, rounding, lookup, compare);
    if (!instrumented) return {};

    std::string values;
    if (independent) {
        values = boundaries;
    } else {
        for (const auto& input : witness.expected_areas) {
            const auto value = cpp_sqrt_area(input);
            if (!value) return {};
            if (!values.empty()) values += ", ";
            values += cpp_sqrt_usage_detail::number(*value);
        }
    }
    std::string driver(observer);
    replace_all(driver, "@VECTOR_OBSERVATION@", cpp_sqrt_usage_detail::vector_observation("&&!pending&&!searching"));
    replace_all(driver, "@N@", ns);
    replace_all(driver, "@MARK@", marker(nonce));
    replace_all(driver, "@MODE@", independent ? "ordinary" : witness.mode);
    replace_all(driver, "@LOWER@", std::to_string(spec.minimum));
    replace_all(driver, "@UPPER@", std::to_string(spec.maximum));
    replace_all(driver, "@GUARD@", matches.empty() ? "false" : "true");
    replace_all(driver, "@ROUND@", rounding ? "true" : "false");
    replace_all(driver, "@SAME@", !independent && enabled("sameDestination") ? "true" : "false");
    replace_all(driver, "@LOOKUP@", lookup ? "true" : "false");
    replace_all(driver, "@COPY@", compare ? "true" : "false");
    replace_all(driver, "@SEEDED@", !independent && witness.initial_destination ? "true" : "false");
    replace_all(driver, "@SEED@", std::to_string(witness.initial_destination.value_or(0)));
    replace_all(driver, "@FORCED@", std::to_string(witness.forced_value));
    replace_all(driver, "@VALUES@", values);
    return driver + *instrumented;
}

inline std::string cpp_operation_sequence_event(std::string_view trace, std::string_view nonce) {
    if (!cpp_read_reference_usage_detail::valid_nonce(nonce)) return {};
    const auto mark = cpp_operation_sequence_detail::marker(nonce);
    std::optional<std::string> event;
    while (!trace.empty()) {
        const auto end = trace.find('\n');
        auto line = trace.substr(0, end);
        if (line.ends_with('\r')) line.remove_suffix(1);
        if (line.starts_with(mark)) {
            if (event) return {};
            event = line.substr(mark.size());
        }
        if (end == trace.npos) break;
        trace.remove_prefix(end + 1);
    }
    return event.value_or("");
}

inline bool cpp_operation_sequence_verified(std::string_view trace, std::string_view nonce) {
    return cpp_operation_sequence_event(trace, nonce) == "OK";
}

inline std::string cpp_operation_sequence_feedback(std::string_view trace, std::string_view nonce,
        const std::vector<std::string>& roles) {
    const auto event = cpp_operation_sequence_event(trace, nonce);
    if (event == "CALL" && !roles.empty())
        return "Llama a " + roles.front() + " una vez por cada valor original y respeta el orden de entrada.";
    if (event == "CALL") return "Comprueba que procesas cada valor original una sola vez y en el orden solicitado.";
    if (event == "SEED") return "Revisa el valor del destino antes de llamar a la función.";
    if (event == "REFERENCE") return "Conserva el mismo destino y su valor entre llamadas consecutivas.";
    if (event == "DOMAIN") return "Comprueba la finitud y los límites del valor original antes de redondear o convertir.";
    if (event == "ROUND") return "Usa std::round sobre el valor original antes de convertir el resultado a entero.";
    if (event == "CAST") return "Revisa la conversión a entero del resultado obtenido en el paso anterior.";
    if (event == "WRITE") return "Guarda el resultado de la conversión en el destino por referencia al aceptar.";
    if (event == "REJECT_WRITE") return "El destino se modificó al rechazar el dato. Conserva su valor anterior.";
    if (event == "ACCEPT") return "Revisa cuándo la función acepta el valor original y cuándo lo rechaza.";
    if ((event == "LOOKUP_ORDER" || event == "LOOKUP_MISSING") && roles.size() == 2)
        return "Llama a " + roles[1] + " una vez por cada valor que acepte " + roles[0] +
            ". Omite la búsqueda cuando lo rechace.";
    if (event == "LOOKUP_KEY") return "Busca el entero obtenido en la llamada que acaba de aceptarse.";
    if (event == "LOOKUP_RESULT") return "Revisa si la búsqueda reconoce los valores que ya se guardaron.";
    if (event == "COLLECTION") return "Revisa la lista después de cada búsqueda. Guarda cada entero una sola vez y en orden de aparición.";
    if (event == "COPY" || event == "COMPARE")
        return "Compara mediante == todos los datos originales con una copia hecha antes del recorrido, incluidos los rechazados.";
    return {};
}

} // namespace lgaed::curriculum
