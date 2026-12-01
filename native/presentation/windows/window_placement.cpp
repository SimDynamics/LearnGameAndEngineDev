#include "presentation/windows/window_placement.hpp"
#include "presentation/windows/window_fullscreen.hpp"

#include <algorithm>
#include <cstdint>
#include <exception>
#include <limits>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace lgaed::presentation {
namespace {
constexpr std::string_view domain="native_windows";
constexpr std::string_view prefix="ui/window/";
constexpr std::int64_t coordinate_limit=1'000'000;
bool valid_dpi(UINT dpi) noexcept {return dpi>=48&&dpi<=960;}
std::int64_t width(const RECT& area) noexcept {return static_cast<std::int64_t>(area.right)-area.left;}
std::int64_t height(const RECT& area) noexcept {return static_cast<std::int64_t>(area.bottom)-area.top;}
bool valid_rect(const RECT& area) noexcept {
    for(const auto value:{area.left,area.top,area.right,area.bottom})
        if(value < -coordinate_limit||value > coordinate_limit)return false;
    return width(area)>0&&width(area)<=coordinate_limit&&height(area)>0&&height(area)<=coordinate_limit;
}
bool valid(const SavedWindowPlacement& value) noexcept {
    return !value.monitor.empty()&&value.monitor.size()<CCHDEVICENAME&&value.monitor.find('\0')==std::string::npos&&
        valid_rect(value.normal)&&valid_rect(value.monitor_bounds)&&valid_dpi(value.dpi);
}
bool valid(const WindowMonitor& monitor) noexcept {
    return !monitor.device.empty()&&valid_rect(monitor.bounds)&&valid_rect(monitor.work)&&
        monitor.work.left>=monitor.bounds.left&&monitor.work.top>=monitor.bounds.top&&
        monitor.work.right<=monitor.bounds.right&&monitor.work.bottom<=monitor.bounds.bottom;
}
const state::Value* field(const state::StateData& data,std::string_view key){
    return state::find(data,domain,std::string(prefix)+std::string(key));
}
std::optional<std::int64_t> integer(const state::StateData& data,std::string_view key){
    const auto* value=field(data,key);if(!value)return std::nullopt;
    const auto* number=std::get_if<std::int64_t>(value);
    return number?std::optional(*number):std::nullopt;
}
bool read_rect(const state::StateData& data,std::string_view stem,RECT& result){
    LONG* coordinates[]{&result.left,&result.top,&result.right,&result.bottom};
    constexpr std::string_view names[]{"left","top","right","bottom"};
    for(std::size_t i=0;i<4;++i){
        const auto value=integer(data,std::string(stem)+std::string(names[i]));
        if(!value||*value < -coordinate_limit||*value > coordinate_limit)return false;
        *coordinates[i]=static_cast<LONG>(*value);
    }
    return valid_rect(result);
}
void write_rect(state::Preferences& data,std::string_view stem,const RECT& value){
    const LONG coordinates[]{value.left,value.top,value.right,value.bottom};
    constexpr std::string_view names[]{"left","top","right","bottom"};
    for(std::size_t i=0;i<4;++i)
        data[std::string(prefix)+std::string(stem)+std::string(names[i])]=static_cast<std::int64_t>(coordinates[i]);
}
std::int64_t intersection(const RECT& first,const RECT& second) noexcept {
    const auto x=std::max<std::int64_t>(0,static_cast<std::int64_t>(std::min(first.right,second.right))-std::max(first.left,second.left));
    const auto y=std::max<std::int64_t>(0,static_cast<std::int64_t>(std::min(first.bottom,second.bottom))-std::max(first.top,second.top));
    return x*y;
}
std::int64_t distance(const RECT& saved,const RECT& target) noexcept {
    // Doubled coordinates keep odd-pixel centers exact without floating point.
    const auto center_x=static_cast<std::int64_t>(saved.left)+saved.right;
    const auto center_y=static_cast<std::int64_t>(saved.top)+saved.bottom;
    const auto x=center_x-std::clamp<std::int64_t>(center_x,2LL*target.left,2LL*target.right);
    const auto y=center_y-std::clamp<std::int64_t>(center_y,2LL*target.top,2LL*target.bottom);
    return x*x+y*y;
}
std::optional<std::size_t> choose_monitor(const SavedWindowPlacement& saved,std::span<const WindowMonitor> monitors){
    std::optional<std::size_t> best;
    std::int64_t best_area=-1,best_distance=std::numeric_limits<std::int64_t>::max();
    for(std::size_t i=0;i<monitors.size();++i){
        const auto& candidate=monitors[i];if(!valid(candidate))continue;
        if(candidate.device==saved.monitor)return i;
        const auto area=intersection(saved.monitor_bounds,candidate.bounds),away=distance(saved.monitor_bounds,candidate.bounds);
        if(!best||area>best_area||(area==best_area&&(away<best_distance||
            (away==best_distance&&candidate.primary&&!monitors[*best].primary)))){
            best=i;best_area=area;best_distance=away;
        }
    }
    return best;
}
std::int64_t scale(std::int64_t value,UINT from,UINT to) noexcept {
    const auto numerator=value*to;
    return numerator>=0?(numerator+from/2)/from:-((-numerator+from/2)/from);
}
struct MonitorCollection {
    std::vector<WindowMonitor> values;
    std::exception_ptr error;
};
BOOL CALLBACK collect_monitor(HMONITOR monitor,HDC,LPRECT,LPARAM raw){
    auto& result=*reinterpret_cast<MonitorCollection*>(raw);
    try{
        MONITORINFOEXA info{};info.cbSize=sizeof(info);
        if(GetMonitorInfoA(monitor,&info))
            result.values.push_back({info.szDevice,info.rcMonitor,info.rcWork,(info.dwFlags&MONITORINFOF_PRIMARY)!=0});
        return TRUE;
    }catch(...){result.error=std::current_exception();return FALSE;}
}
}
std::optional<SavedWindowPlacement> load_window_placement(const state::StateData& data){
    if(integer(data,"version")!=1)return std::nullopt;
    SavedWindowPlacement result;
    const auto* monitor_value=field(data,"monitor"),*maximized_value=field(data,"maximized");
    const auto* monitor=monitor_value?std::get_if<std::string>(monitor_value):nullptr;
    const auto* maximized=maximized_value?std::get_if<bool>(maximized_value):nullptr;
    const auto dpi=integer(data,"dpi");
    if(!monitor||!maximized||!dpi||*dpi<48||*dpi>960||
        !read_rect(data,"",result.normal)||!read_rect(data,"monitor_",result.monitor_bounds))return std::nullopt;
    result.monitor=*monitor;result.dpi=static_cast<UINT>(*dpi);result.maximized=*maximized;
    return valid(result)?std::optional(std::move(result)):std::nullopt;
}
void save_window_placement(state::StateData& data,const SavedWindowPlacement& value){
    if(!valid(value))throw std::invalid_argument("Invalid native window placement");
    auto& prefs=data.preferences[std::string(domain)];
    prefs[std::string(prefix)+"version"]=std::int64_t{1};
    prefs[std::string(prefix)+"monitor"]=value.monitor;
    prefs[std::string(prefix)+"dpi"]=static_cast<std::int64_t>(value.dpi);
    prefs[std::string(prefix)+"maximized"]=value.maximized;
    write_rect(prefs,"",value.normal);write_rect(prefs,"monitor_",value.monitor_bounds);
}
std::optional<SavedWindowPlacement> capture_window_placement(HWND root,bool previously_maximized){
    if(!IsWindow(root)||(GetWindowLongPtrW(root,GWL_STYLE)&WS_CHILD)||
        (GetWindowLongPtrW(root,GWL_EXSTYLE)&WS_EX_TOOLWINDOW))return std::nullopt;
    WindowedPlacement snapshot;
    if(!get_windowed_placement(root,snapshot))return std::nullopt;
    SavedWindowPlacement result;
    result.monitor=snapshot.monitor.szDevice;result.monitor_bounds=snapshot.monitor.rcMonitor;
    const auto command=snapshot.placement.showCmd;
    if(command==SW_SHOWNORMAL){
        // Normal and Windows Snap windows remember their actual outer bounds.
        // In a snapped window rcNormalPosition can still describe the earlier
        // floating rectangle. The snapshot also covers F12 from a snapped view.
        result.normal=snapshot.screen;
        OffsetRect(&result.normal,-snapshot.monitor.rcWork.left,-snapshot.monitor.rcWork.top);
    }else{
        result.normal=snapshot.placement.rcNormalPosition;
        // WINDOWPLACEMENT is in workspace coordinates. Subtracting the monitor
        // origin yields work-area offsets; do not subtract rcWork a second time.
        OffsetRect(&result.normal,-snapshot.monitor.rcMonitor.left,-snapshot.monitor.rcMonitor.top);
    }
    result.dpi=snapshot.dpi;
    result.maximized=command==SW_SHOWMAXIMIZED||
        ((command==SW_SHOWMINIMIZED||command==SW_MINIMIZE||command==SW_SHOWMINNOACTIVE)&&previously_maximized);
    return valid(result)?std::optional(std::move(result)):std::nullopt;
}
std::optional<ResolvedWindowPlacement> resolve_window_placement(
    const SavedWindowPlacement& saved,std::span<const WindowMonitor> monitors,UINT target_dpi){
    if(!valid(saved)||!valid_dpi(target_dpi))return std::nullopt;
    const auto chosen=choose_monitor(saved,monitors);if(!chosen)return std::nullopt;
    const auto& monitor=monitors[*chosen];
    const auto available_width=width(monitor.work),available_height=height(monitor.work);
    const auto restored_width=std::clamp(scale(width(saved.normal),saved.dpi,target_dpi),std::int64_t{1},available_width);
    const auto restored_height=std::clamp(scale(height(saved.normal),saved.dpi,target_dpi),std::int64_t{1},available_height);
    const auto left=monitor.bounds.left+std::clamp(scale(saved.normal.left,saved.dpi,target_dpi),std::int64_t{0},available_width-restored_width);
    const auto top=monitor.bounds.top+std::clamp(scale(saved.normal.top,saved.dpi,target_dpi),std::int64_t{0},available_height-restored_height);
    ResolvedWindowPlacement result;result.monitor_index=*chosen;
    result.placement.showCmd=saved.maximized?SW_SHOWMAXIMIZED:SW_SHOWNORMAL;
    result.placement.ptMinPosition={-1,-1};result.placement.ptMaxPosition={-1,-1};
    result.placement.rcNormalPosition={static_cast<LONG>(left),static_cast<LONG>(top),
        static_cast<LONG>(left+restored_width),static_cast<LONG>(top+restored_height)};
    return result;
}
std::optional<WINDOWPLACEMENT> prepare_window_placement(HWND root,const state::StateData& data){
    if(!IsWindow(root)||IsWindowVisible(root)||(GetWindowLongPtrW(root,GWL_STYLE)&WS_CHILD)||
        (GetWindowLongPtrW(root,GWL_EXSTYLE)&WS_EX_TOOLWINDOW))return std::nullopt;
    const auto saved=load_window_placement(data);if(!saved)return std::nullopt;
    MonitorCollection monitors;
    const bool enumerated=EnumDisplayMonitors(nullptr,nullptr,collect_monitor,reinterpret_cast<LPARAM>(&monitors))!=FALSE;
    if(monitors.error)std::rethrow_exception(monitors.error);
    if(!enumerated)return std::nullopt;
    auto target=resolve_window_placement(*saved,monitors.values,saved->dpi);if(!target)return std::nullopt;
    auto hidden=target->placement;hidden.showCmd=SW_HIDE;
    if(!SetWindowPlacement(root,&hidden))return std::nullopt;
    // GetDpiForWindow is valid for this per-monitor-aware HWND after moving it.
    // A second pass avoids applying the launch monitor's DPI to the saved one.
    target=resolve_window_placement(*saved,monitors.values,GetDpiForWindow(root));if(!target)return std::nullopt;
    hidden=target->placement;hidden.showCmd=SW_HIDE;
    if(!SetWindowPlacement(root,&hidden))return std::nullopt;
    return target->placement;
}
}
