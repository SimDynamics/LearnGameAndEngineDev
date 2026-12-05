#pragma once

#include <cstddef>
#include <stdexcept>
#include <string>
#include <string_view>

namespace lgaed::curriculum {
// Input is a validated JSON number token. This is the fixed-point decimal
// representation used by stable_state_layout.fingerprint, without binary64.
inline std::string canonical_json_decimal(std::string_view token) {
    const bool negative = token.starts_with('-');
    if (negative) token.remove_prefix(1);
    const auto exponent_start = token.find_first_of("eE");
    const auto mantissa = token.substr(0, exponent_start);
    int exponent = 0;
    if (exponent_start != token.npos) {
        auto power = token.substr(exponent_start + 1);
        const bool subtract = power.starts_with('-');
        if (subtract || power.starts_with('+')) power.remove_prefix(1);
        for (const char digit : power) {
            // At most 32 MiB of source may precede the exponent.
            if (exponent > 100000000) throw std::invalid_argument("JSON decimal exponent exceeds the document limit");
            exponent = exponent * 10 + (digit - '0');
        }
        if (subtract) exponent = -exponent;
    }
    std::string digits(mantissa);
    const auto dot = digits.find('.');
    if (dot != digits.npos) {
        exponent -= static_cast<int>(digits.size() - dot - 1);
        digits.erase(dot, 1);
    }
    const auto first = digits.find_first_not_of('0');
    const auto significant = first == digits.npos ? 1 : digits.size() - first;
    if (significant > 10000 || exponent < -10000 || exponent > 10000)
        throw std::invalid_argument("Decimal JSON number exceeds fingerprint limits");
    if (first == digits.npos) return "0";
    digits.erase(0, first);
    while (digits.size() > 1 && digits.back() == '0' && exponent < 0) {
        digits.pop_back();
        ++exponent;
    }
    if (exponent >= 0) digits.append(static_cast<std::size_t>(exponent), '0');
    else {
        const auto fraction = static_cast<std::size_t>(-exponent);
        if (fraction >= digits.size()) digits.insert(0, fraction - digits.size() + 1, '0');
        digits.insert(digits.size() - fraction, 1, '.');
    }
    if (negative) digits.insert(0, 1, '-');
    return digits;
}
}
