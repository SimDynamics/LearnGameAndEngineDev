#pragma once

#include "core/cpp_reference_contract.hpp"
#include "core/cpp_read_reference_usage_check.hpp"
#include "core/cpp_vector_origin.hpp"
#include "core/cpp_digit_flow.hpp"
#include "core/cpp_level_flow.hpp"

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
inline ::std::string phase = "OK";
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
)CPP";

inline constexpr std::string_view vector_observer = R"CPP(
inline const Values* original = nullptr;
inline bool accepted = false, summed = false, original_size = false, returned_size = false;
inline ::std::vector<const Values*> measured;
inline Values filtered;
// One entry per real call, even when two calls return equal sequences.
inline ::std::vector<bool> consumed;
inline Id empty_visit{}, sum_site{};
inline bool rebuilt_sum=false;
inline ::std::vector<Id> size_sites, empty_sizes;
inline void visit_empty(Id receipt) {
    if (running && accepted && !active && receipt && receipt<=consumed.size()) empty_visit=receipt;
}
inline bool valid(int value) { return value >= lower && value <= upper; }
template<class F> bool validate(const Values& data, int threshold, F evaluate) {
    if (!running || active || original || data != expected || threshold != limit) fail("VALIDATE");
    original = &data;
    original_size = ::std::find(measured.begin(), measured.end(), original) != measured.end();
    active = true;
    const bool answer = evaluate();
    active = false;
    const bool wanted = expected.raw_size() <= capacity && valid(limit) &&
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
    consumed.push_back(false);
    result.stamp(consumed.size());
    return result;
}
inline bool use_result(const Values& data, bool for_sum) {
    if (original == &data || data != (mode == forceSelection ? substituted : filtered)) return false;
    auto receipt = data.receipt();
    const bool rebuilt=!receipt && !data.raw_size() && empty_visit;
    if (rebuilt) receipt=empty_visit;
    if (!receipt || receipt > consumed.size()) return false;
    if (for_sum) {
        sum_site=data.destination();
        rebuilt_sum=rebuilt;
    } else {
        if (!data.raw_size() && !rebuilt) visit_empty(receipt);
        auto& sites=rebuilt ? empty_sizes : size_sites;
        if (::std::find(sites.begin(),sites.end(),data.destination())==sites.end())
            sites.push_back(data.destination());
        if (!rebuilt) returned_size=true;
    }
    consumed[receipt-1] = true;
    return true;
}
template<class F> int sum(const Values& data, F evaluate) {
    if (!running || active || !accepted) fail("ORDER");
    if (consumed.empty()) fail("NO_FILTER");
    if (summed || !use_result(data,true)) fail("SUM_INPUT");
    active = summed = true;
    const int result = evaluate();
    active = false;
    int answer = 0;
    for (int value : data) answer += value;
    if (!use_result(data,true) || result != answer) fail("SUM");
    return mode == forceResult ? replacement : result;
}
inline Id Values::size() const noexcept {
    const auto& data=*this;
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
        } else if (accepted) use_result(data,false);
    }
    return raw_size();
}
inline void check_selection() {
    if (!original) fail("NO_VALIDATE");
    if (!accepted) return;
    if (consumed.empty()) fail("NO_FILTER");
    if (!summed) fail(filtered.empty() ? "EMPTY_SUM" : "NO_SUM");
    if (!returned_size && empty_sizes.empty()) fail("FILTER_SIZE");
    if (!original_size) fail("ORIGINAL_SIZE");
    for (bool used : consumed) if (!used) fail("DISCARDED");
    // A direct empty copy has a receipt. A scalar loop with zero iterations
    // instead requires corroboration from a nonempty run of this contract.
    if (mode==forceSelection || filtered.raw_size()) {
        phase="SITES:"+::std::to_string(sum_site);
        for (auto site:size_sites) phase+=":"+::std::to_string(site);
    } else if (rebuilt_sum || !returned_size) {
        phase="EMPTY:"+::std::to_string(rebuilt_sum ? sum_site : 0);
        if (!returned_size) for (auto site:empty_sizes) phase+=":"+::std::to_string(site);
    }
}
)CPP";

inline constexpr std::string_view completion = R"CPP(
struct Completion {
    Completion() { running = true; }
    ~Completion() {
        running = false;
        if (active) fail("ORDER");
        if (mean_index >= 0 && !seen_mean) fail(mean_index ? "NO_MEAN:1" : "NO_MEAN:0");
        if (maximum_index >= 0 && !seen_maximum) fail(maximum_index ? "NO_MAXIMUM:1" : "NO_MAXIMUM:0");
        check_selection();
        event(phase.c_str());
    }
};
}
)CPP";

struct Edit {
    std::size_t begin, end;
    std::string replacement;
};

inline std::optional<std::string> instrument(std::string_view source, const CppReferenceCheck& spec,
        const std::vector<CppFunctionSignatureMatch>& matches, const std::string& ns, bool track_integers) {
    const auto main = cpp_function_signature_check(source, {"main", "int", {}});
    if (!main) return {};
    const std::string scope = "::" + ns + "::";
    std::vector<Edit> edits{{main->body_open + 1, main->body_open + 1,
        "\n" + scope + "Completion " + ns + "_completion;\n"}};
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
    if (spec.max_count) return cpp_vector_origin::instrument(result, scope, matches, track_integers);
    return result;
}
} // namespace cpp_function_flow_detail

inline std::optional<std::string> make_cpp_function_flow_probe(std::string_view source,
        const CppReferenceCheck& spec, const CppReferenceCase& witness,
        const std::vector<CppFunctionSignatureMatch>& matches, std::string_view nonce, bool track_integers=true) {
    using namespace cpp_function_flow_detail;
    if (spec.kind != "functionFlow" || !cpp_reference_check_valid(spec) ||
        matches.size() != spec.signatures.size() || !cpp_read_reference_usage_detail::valid_nonce(nonce) ||
        source.find(nonce) != source.npos || std::ranges::find(spec.cases, witness) == spec.cases.end())
        return {};
    const std::string ns = "lgaed_flow_" + std::string(nonce);
    if (cpp_level_flow(spec))
        return cpp_level_flow_detail::probe(source, spec, witness, matches, ns, marker(nonce));
    if (cpp_digit_flow(spec))
        return cpp_digit_flow_detail::probe(source, spec, witness, matches, ns, marker(nonce));
    const auto observed = instrument(source, spec, matches, ns, track_integers);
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
#include <functional>
#include <istream>
#include <iterator>
#include <memory>
#include <source_location>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>
namespace )CPP" + ns + R"CPP( {
enum Mode { ordinary, forceResult, forceSelection, forceRejected, forceOriginalSize };
)CPP";
    if (spec.max_count) {
        driver += cpp_vector_origin::integer_observer;
        driver += cpp_vector_origin::observer;
    }
    else driver += "using Values = ::std::vector<int>;\n";
    driver += "inline constexpr auto prefix = \"" + marker(nonce) + "\";\n"
        "inline constexpr Mode mode = " + witness.mode + ";\n"
        "inline constexpr unsigned replace_index = " + std::to_string(witness.function_index) + ";\n"
        "inline constexpr int replacement = " + std::to_string(witness.forced_value) + ";\n"
        "inline constexpr int mean_index = " + index("mean") + ", maximum_index = " + index("maximum") + ";\n"
        "inline constexpr int lower = " + std::to_string(spec.minimum) + ", upper = " + std::to_string(spec.maximum) + ";\n"
        "inline constexpr int limit = " + std::to_string(witness.initial_destination.value_or(0)) + ";\n"
        "inline constexpr unsigned capacity = " + std::to_string(spec.max_count) + ";\n"
        "inline const Values expected = {" + values + "}, substituted = {" + substituted + "};\n";
    driver += observer;
    if (spec.max_count) driver += vector_observer;
    else driver += "inline void check_selection() {}\n";
    driver += completion;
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

// Scalar reconstruction of an empty selection is provisional. A positive
// nonempty witness must independently authenticate the same destination(s).
// Group by contract, not by request: a request can contain several flows.
struct CppFlowSites {
    bool provisional{};
    std::size_t sum{};
    std::vector<std::size_t> sizes;
    bool confirms(const CppFlowSites& required) const {
        if (provisional || (required.sum && sum!=required.sum)) return false;
        return required.sizes.empty() || std::ranges::any_of(required.sizes,[&](auto site) {
            return std::ranges::find(sizes,site)!=sizes.end();
        });
    }
};

inline std::optional<CppFlowSites> cpp_function_flow_phase(std::string_view trace,std::string_view nonce) {
    const auto event=cpp_function_flow_event(trace,nonce);
    if (event=="OK") return CppFlowSites{};
    CppFlowSites sites;
    sites.provisional=event.starts_with("EMPTY:");
    if (!sites.provisional && !event.starts_with("SITES:")) return {};
    auto fields=std::string_view(event).substr(6);
    for (bool first=true;;first=false) {
        const auto end=fields.find(':');
        const auto field=fields.substr(0,end);
        std::size_t value{};
        const auto parsed=std::from_chars(field.data(),field.data()+field.size(),value);
        if (parsed.ec!=std::errc{} || parsed.ptr!=field.data()+field.size() ||
            (!value && (!first || !sites.provisional))) return {};
        if (first) sites.sum=value;
        else sites.sizes.push_back(value);
        if (end==fields.npos) break;
        fields.remove_prefix(end+1);
    }
    if (sites.sizes.empty() && (!sites.provisional || !sites.sum)) return {};
    return sites;
}

inline bool cpp_function_flow_verified(std::string_view trace, std::string_view nonce) {
    const auto phase=cpp_function_flow_phase(trace,nonce);
    return phase && !phase->provisional;
}

inline bool cpp_function_flow_confirmed(const std::vector<CppFlowSites>& phases) {
    return std::ranges::all_of(phases,[&](const auto& required) {
        return !required.provisional || std::ranges::any_of(phases,[&](const auto& observed) {
            return observed.confirms(required);
        });
    });
}

inline std::string cpp_function_flow_feedback(std::string_view trace, std::string_view nonce,
        const std::vector<std::string>& names) {
    auto event = cpp_function_flow_event(trace, nonce);
    if (event.starts_with("LEVEL_")) return cpp_level_flow_detail::feedback(event);
    const auto name = [&](std::size_t i) { return i < names.size() ? names[i] : std::string("la función"); };
    const auto position = event.ends_with(":1") ? 1u :
        event.ends_with(":0") ? 0u : event.ends_with("MAXIMUM") && names.size() > 1 ? 1u : 0u;
    if (event.ends_with(":0") || event.ends_with(":1")) event.resize(event.size() - 2);
    if (event=="DIGIT_INPUT")
        return "Conserva el orden de lectura del programa inicial. Revisa el orden de las declaraciones que llaman a "+name(0)+".";
    if (event=="DIGIT_ORDER")
        return "Revisa en qué orden llegan los dos dígitos a "+name(0)+". Comprueba cuál corresponde a cada entrada.";
    if (event=="DIGIT_REFERENCE")
        return "Pasa a "+name(0)+" el mismo entero por referencia en las dos llamadas. Debe empezar en cero y conservar el cambio anterior.";
    if (event=="DIGIT_WRITE")
        return "Revisa cómo "+name(0)+" modifica el entero por referencia. Conserva los dígitos previos al incorporar el nuevo.";
    if (event=="DIGIT_RETURN")
        return "Distingue el dígito que devuelve "+name(0)+" del entero que cambia por referencia.";
    if (event=="DIGIT_SAVED" || event=="DIGIT_OPERANDS")
        return "Guarda los dos retornos de "+name(0)+" por separado y usa esos valores como argumentos de "+name(1)+".";
    if (event=="DIGIT_POSITION")
        return "Revisa las posiciones de los argumentos de "+name(1)+". Distingue el orden de los datos del orden de registro.";
    if (event=="DIGIT_OPERATION")
        return "Llama a "+name(1)+" después de guardar los dos retornos de "+name(0)+" y usa el resultado en la salida.";
    if (event=="DIGIT_VALUE")
        return "Revisa lo que devuelve "+name(1)+" con distintos pares de enteros, incluso cuando son iguales.";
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
        return "Llama a " + name(2) + " con la selección que devuelve " + name(1) +
            " o con una copia de esa selección. Usa la suma en el informe.";
    if (event == "SUM")
        return "Revisa " + name(2) + ". Debe sumar todos los valores de la selección y devolver un int.";
    if (event == "FILTER_SIZE") return "Aplica size() al vector que devuelve " + name(1) + " o a una copia de ese vector.";
    if (event == "ORIGINAL_SIZE") return "Obtén el tamaño original con size() sobre el vector que recibió " + name(0) + ".";
    return {};
}

} // namespace lgaed::curriculum
