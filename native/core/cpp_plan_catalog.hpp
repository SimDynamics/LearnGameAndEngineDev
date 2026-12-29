#pragma once

#include <string_view>

namespace lgaed::curriculum {

struct CppPlanCapability {
    std::string_view name;
    int since;
    std::string_view layer, traits, evidence;

    constexpr bool has(std::string_view trait) const {
        auto remaining = traits;
        while (!remaining.empty()) {
            auto end = remaining.find(' ');
            if (remaining.substr(0, end) == trait) return true;
            if (end == remaining.npos) break;
            remaining.remove_prefix(end + 1);
        }
        return false;
    }
};

inline constexpr CppPlanCapability cpp_plan_catalog[] = {
#define LGAED_CAP(...) {__VA_ARGS__},
#include "cpp_plan_capabilities.inc"
#undef LGAED_CAP
};
inline constexpr int cpp_plan_catalog_version = [] {
    int version = 1;
    for (const auto& item : cpp_plan_catalog) if (item.since > version) version = item.since;
    return version;
}();
inline constexpr const CppPlanCapability* cpp_plan_capability(std::string_view name, int version) {
    for (const auto& item : cpp_plan_catalog)
        if (item.name == name && item.since <= version) return &item;
    return nullptr;
}

} // namespace lgaed::curriculum
