#pragma once

#include "core/cpp_reference_contract.hpp"
#include "core/cpp_read_reference_usage_check.hpp"

namespace lgaed::curriculum {
namespace cpp_function_flow_detail {

inline std::string marker(std::string_view nonce) {
    return "LGAED_FLOW_" + std::string(nonce) + ":";
}

// The private wrapper covers a definition, not a spelling of a call in main.
// A call in an output expression, an early return and a helper therefore all
// take the same path. Each driver observes just one execution of main.
inline constexpr std::string_view observer = R"CPP(
inline bool running = false, active = false;
inline void event(const char* code) {
    ::std::fprintf(stderr, "\n%s%s\n", prefix, code);
    ::std::fflush(stderr);
}
[[noreturn]] inline void fail(const char* code) {
    event(code);
    ::std::_Exit(86);
}
inline bool seen_mean = false, seen_maximum = false;
template<bool Mean, unsigned Index, class F>
auto scalar(int first, int second, F evaluate) {
    constexpr auto problem = Mean ? (Index ? "MEAN:1" : "MEAN:0") : (Index ? "MAXIMUM:1" : "MAXIMUM:0");
    bool& seen = Mean ? seen_mean : seen_maximum;
    if (!running || active || seen || expected.size() != 2 ||
        first != expected[0] || second != expected[1]) fail(problem);
    active = seen = true;
    auto result = evaluate();
    active = false;
    using Required = ::std::conditional_t<Mean, double, int>;
    if constexpr (!::std::is_same_v<decltype(result), Required>) {
        fail(problem);
    } else {
        const double answer = Mean ? (first + second) / 2.0 : (::std::max)(first, second);
        if (result != answer) fail(problem);
        if (mode == forceResult && Index == replace_index) result = static_cast<Required>(replacement);
    }
    return result;
}

inline const Values* original = nullptr;
inline bool accepted = false, summed = false, original_size = false, returned_size = false;
inline ::std::vector<const Values*> measured;
inline Values filtered;
struct Selection { const int* storage; bool used; };
inline ::std::vector<Selection> selections;
inline bool valid(int value) { return value >= lower && value <= upper; }
template<class F> bool validate(const Values& data, int threshold, F evaluate) {
    if (!running || active || original || data != expected || threshold != limit) fail("VALIDATE");
    original = &data;
    original_size = ::std::find(measured.begin(), measured.end(), original) != measured.end();
    active = true;
    const bool answer = evaluate();
    active = false;
    const bool wanted = expected.size() <= capacity && valid(limit) &&
        ::std::all_of(expected.begin(), expected.end(), valid);
    if (data != expected || answer != wanted) fail("VALIDATE");
    accepted = answer && mode != forceRejected;
    if (accepted) {
        for (int value : expected) if (value > limit) filtered.push_back(value);
    }
    return accepted;
}
template<class F> Values select(const Values& data, int threshold, F evaluate) {
    if (!running || active || !original || !accepted) fail("ORDER");
    if (&data != original || data != expected || threshold != limit) fail("ORIGINAL");
    active = true;
    Values result = evaluate();
    active = false;
    if (data != expected || result != filtered) fail("FILTER");
    if (mode == forceSelection) result = substituted;
    // A standard vector move transfers its storage, including move assignment
    // through a helper's output parameter. Give empty results distinct storage
    // too, so an unrelated empty vector cannot stand in for a returned one.
    if (result.empty()) result.reserve(1);
    selections.push_back({result.data(), false});
    return result;
}
inline bool use_result(const Values& data) {
    if (original == &data || data != (mode == forceSelection ? substituted : filtered)) return false;
    for (auto it = selections.rbegin(); it != selections.rend(); ++it) {
        if (it->storage == data.data()) {
            it->used = true;
            return true;
        }
    }
    return false;
}
template<class F> int sum(const Values& data, F evaluate) {
    if (!running || active || !accepted) fail("ORDER");
    if (selections.empty()) fail("NO_FILTER");
    if (summed || !use_result(data)) fail("SUM_INPUT");
    active = summed = true;
    const int result = evaluate();
    active = false;
    int answer = 0;
    for (int value : data) answer += value;
    if (!use_result(data) || result != answer) fail("SUM");
    return mode == forceResult ? replacement : result;
}
inline ::std::size_t measure(const Values& data) {
    // Internal calls such as validation of the original length are not the
    // student's report. Leave their real values untouched.
    if (running && !active) {
        if (!original && data == expected) {
            // A report may cache the completed vector's length before validation.
            // Confirm the receiver against the reference supplied to validate.
            if (::std::find(measured.begin(), measured.end(), &data) == measured.end()) measured.push_back(&data);
            if (mode == forceOriginalSize) return static_cast<::std::size_t>(replacement);
        } else if (accepted && &data == original) {
            if (data != expected) fail("ORIGINAL");
            original_size = true;
            if (mode == forceOriginalSize) return static_cast<::std::size_t>(replacement);
        } else if (accepted && use_result(data)) {
            returned_size = true;
        }
    }
    return data.size();
}
template<class T> auto measure(const T& data) { return ::std::size(data); }

struct Completion {
    Completion() { running = true; }
    ~Completion() {
        running = false;
        if (active) fail("ORDER");
        if (mean_index >= 0 && !seen_mean) fail(mean_index ? "NO_MEAN:1" : "NO_MEAN:0");
        if (maximum_index >= 0 && !seen_maximum) fail(maximum_index ? "NO_MAXIMUM:1" : "NO_MAXIMUM:0");
        if (pipeline && !original) fail("NO_VALIDATE");
        if (accepted) {
            if (selections.empty()) fail("NO_FILTER");
            if (!summed) fail(filtered.empty() ? "EMPTY_SUM" : "NO_SUM");
            if (!returned_size) fail("FILTER_SIZE");
            if (!original_size) fail("ORIGINAL_SIZE");
            for (const auto& result : selections) if (!result.used) fail("DISCARDED");
        }
        event("OK");
    }
};
}
)CPP";

struct Edit {
    std::size_t begin, end;
    std::string replacement;
};

// Observe the receiver of a size query. Only the dynamic report phase can
// consume the observation. Other uses of size, e.g. in the tested functions,
// remain unmodified. A nested call such as select(v, k).size() runs once.
inline bool instrument_sizes(std::string_view source, const std::string& scope,
        const std::vector<CppFunctionSignatureMatch>& matches, std::vector<Edit>& edits) {
    auto scanned = cpp_expression_repair_detail::tokens(source);
    if (!scanned || !cpp_expression_repair_detail::source_tokens_valid(*scanned)) return false;
    auto& t = *scanned;
    std::erase_if(t, [](const auto& token) { return token.value.starts_with("comment:"); });
    for (std::size_t i = 2; i + 2 < t.size(); ++i) {
        if (t[i].value != "id:size" || t[i+1].value != "op:(" ||
            std::ranges::any_of(matches, [&](const auto& fn) {
                return t[i].begin > fn.body_open && t[i].end <= fn.body_close;
            })) continue;
        if (t[i-1].value == "op:::" && t[i-2].value == "id:std") {
            const auto start = i >= 3 && t[i-3].value == "op:::" ? i-3 : i-2;
            edits.push_back({t[start].begin, t[i].end, scope + "measure"});
            continue;
        }
        if (t[i-1].value != "op:." || t[i+2].value != "op:)") continue;
        auto start = i-2;
        if (t[start].value == "op:)") {
            unsigned depth = 1;
            while (start && depth) {
                const auto& symbol = t[--start].value;
                if (symbol == "op:)") ++depth;
                else if (symbol == "op:(") --depth;
            }
            if (depth) return false;
            if (start && t[start-1].value.starts_with("id:") && t[start-1].value != "id:return") --start;
        } else if (!t[start].value.starts_with("id:")) continue;
        if (start && t[start-1].value == "op:::") --start;
        if (start && (t[start-1].value == "op:." || t[start-1].value == "op:->")) continue;
        edits.push_back({t[start].begin, t[start].begin, scope + "measure("});
        edits.push_back({t[i-1].begin, t[i+1].end, ""});
    }
    return true;
}

inline std::optional<std::string> instrument(std::string_view source, const CppReferenceCheck& spec,
        const std::vector<CppFunctionSignatureMatch>& matches, const std::string& ns) {
    const auto main = cpp_function_signature_check(source, {"main", "int", {}});
    if (!main) return {};
    const std::string scope = "::" + ns + "::";
    std::vector<Edit> edits{{main->body_open + 1, main->body_open + 1,
        "\n" + scope + "Completion " + ns + "_completion;\n"}};
    if (spec.max_count && !instrument_sizes(source, scope, matches, edits)) return {};
    for (std::size_t i = 0; i < matches.size(); ++i) {
        const auto& fn = matches[i];
        const auto& role = spec.operations[i];
        if (fn.name != spec.signatures[i].name || fn.parameter_names.size() != spec.signatures[i].parameters.size() ||
            fn.parameter_close >= fn.body_open || fn.body_open >= fn.body_close || fn.body_close >= source.size())
            return {};
        auto call = scope;
        if (role == "mean" || role == "maximum") {
            call += role == "mean" ? "scalar<true, " : "scalar<false, ";
            call += std::to_string(i) + ">";
        } else call += role == "validateRange" ? "validate" : role == "filterGreater" ? "select" : "sum";
        call += "(";
        for (const auto& parameter : fn.parameter_names) {
            if (parameter.empty()) return {};
            call += parameter + ", ";
        }
        // Keep trailing conversions and auto deduction exactly as written
        // inside the lambda, including branches with multiple returns.
        call += "[&]()";
        call += source.substr(fn.parameter_close + 1, fn.body_open - fn.parameter_close - 1);
        edits.push_back({fn.body_open + 1, fn.body_open + 1, "\nreturn " + call + "{\n"});
        edits.push_back({fn.body_close, fn.body_close, "\n});\n"});
    }
    std::stable_sort(edits.begin(), edits.end(), [](const auto& a, const auto& b) {
        return a.begin < b.begin || (a.begin == b.begin && a.end < b.end);
    });
    std::string result;
    std::size_t pos = 0;
    for (const auto& edit : edits) {
        if (edit.begin < pos || edit.end > source.size()) return {};
        result += source.substr(pos, edit.begin - pos);
        result += edit.replacement;
        pos = edit.end;
    }
    result += source.substr(pos);
    return result;
}
} // namespace cpp_function_flow_detail

inline std::optional<std::string> make_cpp_function_flow_probe(std::string_view source,
        const CppReferenceCheck& spec, const CppReferenceCase& witness,
        const std::vector<CppFunctionSignatureMatch>& matches, std::string_view nonce) {
    using namespace cpp_function_flow_detail;
    if (spec.kind != "functionFlow" || !cpp_reference_check_valid(spec) ||
        matches.size() != spec.signatures.size() || !cpp_read_reference_usage_detail::valid_nonce(nonce) ||
        source.find(nonce) != source.npos || std::ranges::find(spec.cases, witness) == spec.cases.end())
        return {};
    const std::string ns = "lgaed_flow_" + std::string(nonce);
    const auto observed = instrument(source, spec, matches, ns);
    if (!observed) return {};
    const auto index = [&](std::string_view role) {
        const auto it = std::ranges::find(spec.operations, role);
        return it == spec.operations.end() ? "-1" : std::to_string(it - spec.operations.begin());
    };
    std::string values, substituted;
    for (const auto& item : witness.expected_areas) {
        int n{};
        if (std::from_chars(item.data(), item.data() + item.size(), n).ec != std::errc{}) return {};
        values += std::to_string(n) + ",";
    }
    for (auto n : witness.expected_calls) substituted += std::to_string(n) + ",";
    std::string driver = R"CPP(#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <type_traits>
#include <vector>
namespace )CPP" + ns + R"CPP( {
using Values = ::std::vector<int>;
enum Mode { ordinary, forceResult, forceSelection, forceRejected, forceOriginalSize };
)CPP";
    driver += "inline constexpr auto prefix = \"" + marker(nonce) + "\";\n"
        "inline constexpr Mode mode = " + witness.mode + ";\n"
        "inline constexpr unsigned replace_index = " + std::to_string(witness.function_index) + ";\n"
        "inline constexpr int replacement = " + std::to_string(witness.forced_value) + ";\n"
        "inline constexpr int mean_index = " + index("mean") + ", maximum_index = " + index("maximum") + ";\n"
        "inline constexpr int lower = " + std::to_string(spec.minimum) + ", upper = " + std::to_string(spec.maximum) + ";\n"
        "inline constexpr int limit = " + std::to_string(witness.initial_destination.value_or(0)) + ";\n"
        "inline constexpr unsigned capacity = " + std::to_string(spec.max_count) + ";\n"
        "inline constexpr bool pipeline = capacity > 0;\n"
        "inline const Values expected = {" + values + "}, substituted = {" + substituted + "};\n";
    driver += observer;
    driver += *observed;
    return driver;
}

inline std::string cpp_function_flow_event(std::string_view trace, std::string_view nonce) {
    if (!cpp_read_reference_usage_detail::valid_nonce(nonce)) return {};
    const auto prefix = cpp_function_flow_detail::marker(nonce);
    std::optional<std::string> event;
    while (!trace.empty()) {
        const auto end = trace.find('\n');
        auto line = trace.substr(0, end);
        if (line.ends_with('\r')) line.remove_suffix(1);
        if (line.starts_with(prefix)) {
            if (event) return {};
            event = line.substr(prefix.size());
        }
        if (end == trace.npos) break;
        trace.remove_prefix(end + 1);
    }
    return event.value_or("");
}

inline bool cpp_function_flow_verified(std::string_view trace, std::string_view nonce) {
    return cpp_function_flow_event(trace, nonce) == "OK";
}

inline std::string cpp_function_flow_feedback(std::string_view trace, std::string_view nonce,
        const std::vector<std::string>& names) {
    auto event = cpp_function_flow_event(trace, nonce);
    const auto name = [&](std::size_t i) { return i < names.size() ? names[i] : std::string("la función"); };
    const auto position = event.ends_with(":1") ? 1u :
        event.ends_with(":0") ? 0u : event.ends_with("MAXIMUM") && names.size() > 1 ? 1u : 0u;
    if (event.ends_with(":0") || event.ends_with(":1")) event.resize(event.size() - 2);
    if (event == "NO_MEAN" || event == "NO_MAXIMUM")
        return "Llama a " + name(position) + " con los dos enteros originales y usa el valor que devuelve.";
    if (event == "MEAN")
        return "Revisa los dos argumentos de " + name(position) + ". Debe devolver la media como double, conservando las fracciones.";
    if (event == "MAXIMUM")
        return "Revisa los dos argumentos de " + name(position) + ". Debe devolver el mayor de los dos como int.";
    if (event == "NO_VALIDATE" || event == "VALIDATE")
        return "Comprueba con " + name(0) + " la cantidad, todos los valores originales y el límite, incluso si el vector está vacío.";
    if (event == "ORDER")
        return "Llama primero a " + name(0) + ". Solo si acepta los datos puedes llamar a " + name(1) + " y después a " + name(2) + ".";
    if (event == "ORIGINAL")
        return "Usa el mismo vector original y el mismo límite en " + name(0) + " y en " + name(1) + ". Conserva todos sus valores.";
    if (event == "NO_FILTER" || event == "DISCARDED")
        return "Usa la selección que devuelve " + name(1) + " con el vector original y el límite.";
    if (event == "FILTER")
        return "Revisa " + name(1) + ". Conserva los valores mayores que el límite en el orden original y con sus repeticiones.";
    if (event == "EMPTY_SUM")
        return "Llama a " + name(2) + " también cuando " + name(1) + " devuelva una selección vacía.";
    if (event == "NO_SUM" || event == "SUM_INPUT")
        return "Llama a " + name(2) + " con la selección devuelta por " + name(1) + " y usa su resultado en el informe.";
    if (event == "SUM")
        return "Revisa " + name(2) + ". Debe sumar todos los valores de la selección y devolver un int.";
    if (event == "FILTER_SIZE") return "Obtén la cantidad del vector que devuelve " + name(1) + " mediante size().";
    if (event == "ORIGINAL_SIZE") return "Obtén el tamaño original con size() sobre el vector que recibió " + name(0) + ".";
    return {};
}

} // namespace lgaed::curriculum
