#pragma once
#include <windows.h>
#include <winver.h>
#include <array>
#include <charconv>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lgaed::windows {
struct EducationalMsvc {
    std::filesystem::path root;
    std::wstring file_version;
    bool fallback{};
};
inline std::wstring msvc_file_version(const std::filesystem::path& file) {
    DWORD unused{};
    const auto size=GetFileVersionInfoSizeW(file.c_str(),&unused);
    if (!size) return {};
    std::vector<unsigned char> data(size);
    if (!GetFileVersionInfoW(file.c_str(),0,size,data.data())) return {};
    VS_FIXEDFILEINFO* f=nullptr; UINT length{};
    if (!VerQueryValueW(data.data(),L"\\",reinterpret_cast<void**>(&f),&length)
        || !f || length<sizeof(*f) || f->dwSignature!=0xfeef04bd) return {};
    return std::to_wstring(HIWORD(f->dwFileVersionMS))+L"."+std::to_wstring(LOWORD(f->dwFileVersionMS))+
        L"."+std::to_wstring(HIWORD(f->dwFileVersionLS))+L"."+std::to_wstring(LOWORD(f->dwFileVersionLS));
}
inline std::optional<std::array<unsigned,4>> parse_msvc_version(std::wstring_view s, unsigned min_parts) {
    std::array<unsigned,4> v{}; unsigned part=0;
    while (!s.empty()) {
        if (part==v.size()) return {};
        auto end=s.find(L'.'); auto text=s.substr(0,end);
        if (text.empty() || text.size()>9) return {};
        unsigned n=0;
        for(auto ch:text) { if(ch<L'0'||ch>L'9')return {}; n=n*10+static_cast<unsigned>(ch-L'0'); }
        v[part++]=n;
        if(end==std::wstring_view::npos) break;
        s.remove_prefix(end+1); if(s.empty())return {};
    }
    if(part<min_parts) return {};
    return v;
}
inline std::optional<EducationalMsvc> resolve_educational_msvc(std::filesystem::path pinned,
        std::wstring_view compiler_pin, bool strict) {
    pinned=pinned.lexically_normal();
    if(pinned.filename().empty()) pinned=pinned.parent_path();
    const auto minimum=parse_msvc_version(pinned.filename().wstring(),3);
    const auto expected=parse_msvc_version(compiler_pin,3);
    if(!minimum||!expected||(*minimum)[0]!=14||(*expected)[0]!=19)return {};
    auto candidate=[&](const std::filesystem::path& root)->std::optional<EducationalMsvc>{
        const auto version=parse_msvc_version(root.filename().wstring(),3);
        if(!version||(*version)[0]!=(*minimum)[0]||*version<*minimum)return {};
        std::error_code ec;
        for(const auto* rel:{L"bin/Hostx64/x64/cl.exe",L"bin/Hostx64/x64/link.exe",
                L"bin/Hostx64/x64/c1xx.dll",L"include/expected",L"include/vector",L"lib/x64/libcpmt.lib"})
            if(!std::filesystem::is_regular_file(root/rel,ec)||ec)return {};
        auto actual=msvc_file_version(root/L"bin/Hostx64/x64/cl.exe");
        const auto parsed=parse_msvc_version(actual,4);
        if(!parsed||(*parsed)[0]!=(*expected)[0]||(*parsed)[1]!=(*version)[1]||*parsed<*expected)return {};
        const bool replacement=root!=pinned||*parsed!=*expected;
        if(strict&&replacement)return {};
        return EducationalMsvc{root,std::move(actual),replacement};
    };
    if(auto exact=candidate(pinned);exact&&!exact->fallback)return exact;
    if(strict)return {};
    // Never consult PATH or user-controlled overrides. Only sibling packages in
    // the same Visual Studio installation used to build the app may be selected.
    std::optional<EducationalMsvc> best;
    std::array<unsigned,4> best_version{};
    std::error_code ec;
    for(std::filesystem::directory_iterator it(pinned.parent_path(),ec),end;!ec&&it!=end;it.increment(ec)) {
        if(!it->is_directory(ec)||ec)continue;
        if(auto item=candidate(it->path())) {
            const auto version=*parse_msvc_version(item->root.filename().wstring(),3);
            if(!best||version>best_version) {best=std::move(item);best_version=version;}
        }
    }
    return best;
}
} // namespace lgaed::windows
