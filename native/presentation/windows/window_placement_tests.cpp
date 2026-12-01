#include "presentation/windows/window_placement.hpp"
#include "presentation/windows/window_fullscreen.hpp"
#include "presentation/windows/lesson_view.hpp"
#include "platform/windows/state_store.hpp"
#include "core/lesson.hpp"
#include <commctrl.h>
#include <ole2.h>
#include <algorithm>
#include <array>
#include <filesystem>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace lgaed;
using namespace lgaed::presentation;
void check(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
bool same(const RECT& first,const RECT& second){return EqualRect(&first,&second)!=FALSE;}
bool same(const SavedWindowPlacement& first,const SavedWindowPlacement& second){
    return first.monitor==second.monitor&&same(first.normal,second.normal)&&
        same(first.monitor_bounds,second.monitor_bounds)&&first.dpi==second.dpi&&first.maximized==second.maximized;
}
void rectangle_is(const RECT& actual,const RECT& expected,const char* message){
    if(!same(actual,expected)){
        std::cerr<<"Rectangle actual="<<actual.left<<','<<actual.top<<','<<actual.right<<','<<actual.bottom
            <<" expected="<<expected.left<<','<<expected.top<<','<<expected.right<<','<<expected.bottom<<'\n';
        throw std::runtime_error(message);
    }
}
RECT rectangle(HWND root){RECT value{};check(GetWindowRect(root,&value),"Cannot read the hidden native window rectangle");return value;}
SavedWindowPlacement sample(){
    return {"display-left",{120,90,1020,690},{-1600,-200,0,900},144,false};
}
std::vector<WindowMonitor> layout(){
    return {{"display-primary",{0,0,1920,1080},{0,40,1920,1080},true},
        {"display-left",{-1600,-200,0,900},{-1560,-170,0,900},false}};
}
ResolvedWindowPlacement resolve(const SavedWindowPlacement& saved,const std::vector<WindowMonitor>& monitors,UINT dpi){
    const auto value=resolve_window_placement(saved,monitors,dpi);
    check(value.has_value(),"A valid monitor layout could not resolve a saved placement");return *value;
}
void check_visible(const ResolvedWindowPlacement& resolved,const std::vector<WindowMonitor>& monitors){
    const auto& monitor=monitors.at(resolved.monitor_index);
    auto screen=resolved.placement.rcNormalPosition;
    OffsetRect(&screen,monitor.work.left-monitor.bounds.left,monitor.work.top-monitor.bounds.top);
    check(screen.left>=monitor.work.left&&screen.top>=monitor.work.top&&screen.right<=monitor.work.right&&screen.bottom<=monitor.work.bottom,
        "A restored window extends outside the selected monitor's usable work area");
}
void monitor_policy(){
    auto saved=sample();auto monitors=layout();
    auto result=resolve(saved,monitors,144);
    check(result.monitor_index==1&&result.placement.length==sizeof(WINDOWPLACEMENT)&&result.placement.showCmd==SW_SHOWNORMAL,
        "The saved secondary monitor or normal show state was lost");
    rectangle_is(result.placement.rcNormalPosition,{-1480,-110,-580,490},
        "A stable negative-coordinate monitor changed the saved placement");
    check_visible(result,monitors);
    // Another monitor now occupies the old coordinates. The saved device must
    // win over its old position in the virtual desktop.
    monitors[0].bounds={-1600,-200,0,900};monitors[0].work={-1600,-160,0,900};
    monitors[1].bounds={1920,80,3520,1180};monitors[1].work={1960,110,3520,1180};
    result=resolve(saved,monitors,144);
    check(result.monitor_index==1,"Reordering monitors replaced the saved monitor with the one at its former coordinates");
    rectangle_is(result.placement.rcNormalPosition,{2040,170,2940,770},
        "The window did not retain its offsets on a relocated monitor");
    check_visible(result,monitors);
    // Workspace coordinates retain the monitor origin, not the taskbar offset.
    monitors[1].work={2000,180,3520,1180};
    result=resolve(saved,monitors,144);
    rectangle_is(result.placement.rcNormalPosition,{2040,170,2940,770},
        "A top/left taskbar was added twice to WINDOWPLACEMENT coordinates");
    check_visible(result,monitors);
    monitors=layout();result=resolve(saved,monitors,96);
    rectangle_is(result.placement.rcNormalPosition,{-1520,-140,-920,260},
        "A DPI change did not scale both the saved offsets and the restored size");
    check_visible(result,monitors);
    saved.normal={1400,1000,2300,1600};saved.maximized=true;
    result=resolve(saved,monitors,144);
    check(result.placement.showCmd==SW_SHOWMAXIMIZED,"The maximized show state was discarded");
    rectangle_is(result.placement.rcNormalPosition,{-940,270,-40,870},
        "A partly visible saved window did not fit wholly within the work area");
    check_visible(result,monitors);
    saved.normal={-100,-100,2900,1900};
    result=resolve(saved,monitors,144);
    rectangle_is(result.placement.rcNormalPosition,{-1600,-200,-40,870},
        "An oversized window did not shrink to the available work area");
    check_visible(result,monitors);
    std::cout<<"PASS synthetic negative origins, monitor identity/reordering, taskbars, DPI, maximization and visible clamping\n";
}
void disconnected_policy(){
    auto saved=sample();saved.monitor="removed-monitor";
    std::vector<WindowMonitor> monitors{
        {"near",{0,0,1920,1080},{0,0,1920,1040},true},
        {"far",{4000,0,5920,1080},{4000,0,5920,1040},false}};
    auto result=resolve(saved,monitors,144);
    check(result.monitor_index==0,"A disconnected display did not fall back to the nearest available display");
    rectangle_is(result.placement.rcNormalPosition,{120,90,1020,690},
        "Fallback to an available monitor lost the usable normal size/offsets");
    check_visible(result,monitors);
    // Largest overlap wins before centre distance; this also covers a device
    // name changing while its screen geometry remains available.
    saved.monitor_bounds={1800,0,4000,1080};
    monitors={{"small",{0,0,1920,1080},{0,0,1920,1040},true},
        {"overlap",{1920,0,3840,1080},{1920,0,3840,1040},false}};
    result=resolve(saved,monitors,144);
    check(result.monitor_index==1,"A renamed display did not select the monitor with the largest overlap");
    check_visible(result,monitors);
    saved.monitor_bounds={-100,-100,100,100};
    monitors={{"left",{-1500,-500,-500,500},{-1500,-500,-500,460},false},
        {"right",{500,-500,1500,500},{500,-500,1500,460},true}};
    result=resolve(saved,monitors,144);
    check(result.monitor_index==1,"Equidistant available monitors did not prefer the primary display");
    check_visible(result,monitors);
    check(!resolve_window_placement(saved,{},144),"An empty display configuration invented a target monitor");
    std::cout<<"PASS synthetic disconnected/renamed display fallback, overlap priority and primary tie-break\n";
}
state::StateData sentinel(){
    state::StateData data;
    data.preferences["native_windows"]["ui_language"]=std::string("es");
    data.preferences["native_windows"]["navigation/lesson"]=std::string("placement_qa_lesson");
    data.preferences["native_windows"]["ui/other_window/value"]=std::string("preserve another control");
    data.preferences["lesson_narration_settings"]["enabled"]=true;
    data.preferences["lesson_narration_settings"]["rate"]=1.25;
    state::set_saved_page(data,"placement_qa_lesson",5);
    state::Response response;response.answer="17";response.correct=true;response.selected=2;response.order={2,0,1};
    response.raw_json=R"({"opaque":"retain original response metadata","attempts":4})";
    state::put_response(data,"placement_qa_exercise",response);
    state::Draft draft;draft.source="int main() {\n    return 17;\n}\n";draft.input="17\n";
    draft.selection_start=4;draft.selection_end=8;
    state::put_draft(data,"placement_qa_compiler",draft);
    return data;
}
state::StateData without_placement(state::StateData data){
    if(auto domain=data.preferences.find("native_windows");domain!=data.preferences.end())
        std::erase_if(domain->second,[](const auto& entry){return entry.first.starts_with("ui/window/");});
    return data;
}
void encoding_and_invalid_data(){
    const auto original=sentinel();auto data=original;const auto saved=sample();
    save_window_placement(data,saved);
    check(without_placement(data)==original,"Saving the window mutated preferences, page, response or compiler draft");
    const auto copy=state::decode(state::encode(data));
    check(copy==data,"Native state encoding changed the placement or existing learner data");
    const auto decoded=load_window_placement(copy);
    check(decoded&&same(*decoded,saved),"The complete placement did not round-trip through native state encoding");
    save_window_placement(data,saved);check(data==copy,"Saving an unchanged placement was not idempotent");
    check(!load_window_placement(original),"A profile without placement invented a saved window");
    for(const auto* field:{"version","monitor","left","top","right","bottom","monitor_left","monitor_top","monitor_right","monitor_bottom","dpi","maximized"}){
        auto partial=data;partial.preferences["native_windows"].erase(std::string("ui/window/")+field);
        const auto before=partial;
        check(!load_window_placement(partial),"An incomplete placement was accepted");
        check(partial==before,"Reading an incomplete placement changed the profile");
    }
    const auto rejected=[&](const char* key,state::Value value){
        auto invalid=data;invalid.preferences["native_windows"][std::string("ui/window/")+key]=std::move(value);
        const auto before=invalid;
        check(!load_window_placement(invalid),"An invalid placement was accepted");
        check(invalid==before,"Reading invalid placement data changed the profile");
    };
    rejected("version",std::int64_t{2});
    rejected("version",std::string("1"));
    rejected("monitor",std::string{});
    rejected("left",std::numeric_limits<std::int64_t>::max());
    rejected("top",90.0);
    rejected("right",std::int64_t{120});
    rejected("bottom",std::int64_t{-1});
    rejected("monitor_right",std::int64_t{-1600});
    rejected("monitor_top",false);
    rejected("dpi",std::int64_t{0});
    rejected("dpi",std::int64_t{961});
    rejected("maximized",std::int64_t{1});
    auto invalid=saved;invalid.normal.right=invalid.normal.left;bool threw=false;
    try{save_window_placement(data,invalid);}catch(const std::invalid_argument&){threw=true;}
    check(threw&&data==copy,"Saving invalid placement either succeeded or partially changed the profile");
    std::cout<<"PASS complete state round-trip, learner-data preservation, idempotence and malformed-placement fallback\n";
}
struct QaProfile {
    std::filesystem::path root;
    QaProfile(){
        const auto parent=std::filesystem::path(L"C:/LGAED-QA");
        std::filesystem::create_directories(parent);
        root=parent/(L"window-placement-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()));
        check(std::filesystem::create_directory(root),"The isolated placement QA directory already exists");
    }
    ~QaProfile(){std::error_code error;std::filesystem::remove_all(root,error);}
};
struct Window {
    HWND value=nullptr;
    explicit Window(DWORD extra_style=0){
        value=CreateWindowExW(WS_EX_NOACTIVATE,L"STATIC",L"Window placement QA",
            WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN|extra_style,40,50,760,520,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
        check(value,"Cannot create an isolated hidden placement window");
    }
    ~Window(){if(IsWindow(value))DestroyWindow(value);}
    void close(){check(DestroyWindow(value),"Cannot destroy the saved hidden window");value=nullptr;}
};
BOOL CALLBACK collect_monitor(HMONITOR handle,HDC,LPRECT,LPARAM raw){
    MONITORINFOEXA value{};value.cbSize=sizeof(value);
    if(!GetMonitorInfoA(handle,&value))return FALSE;
    reinterpret_cast<std::vector<MONITORINFOEXA>*>(raw)->push_back(value);return TRUE;
}
void native_restart(){
    QaProfile qa;std::vector<MONITORINFOEXA> monitors;
    check(EnumDisplayMonitors(nullptr,nullptr,collect_monitor,reinterpret_cast<LPARAM>(&monitors))&&!monitors.empty(),
        "Cannot enumerate monitors for the hidden native placement fixture");
    const auto& target=monitors.back();
    const auto width=std::min<LONG>(860,target.rcWork.right-target.rcWork.left-80);
    const auto height=std::min<LONG>(570,target.rcWork.bottom-target.rcWork.top-90);
    check(width>300&&height>200,"The runner's desktop is too small for the native restart fixture");
    Window first;
    const auto foreground=GetForegroundWindow(),focus=GetFocus();
    check(SetWindowPos(first.value,nullptr,target.rcWork.left+37,target.rcWork.top+43,width,height,
        SWP_NOZORDER|SWP_NOACTIVATE),"Cannot move/resize the hidden source window");
    const auto expected=rectangle(first.value);
    const auto captured=capture_window_placement(first.value);
    check(captured&&captured->monitor==target.szDevice&&!captured->maximized,
        "Capture did not observe the moved window's actual monitor");
    const auto original=sentinel();state::StateData persisted;
    {
        state::StateStore store(qa.root);check(store.load().preferences.empty(),"Placement QA did not begin with an empty private store");
        persisted=original;save_window_placement(persisted,*captured);store.save(persisted);
    }
    first.close();
    state::StateStore reopened(qa.root);auto loaded=reopened.load();
    check(loaded==persisted&&without_placement(loaded)==original,"Reopening the store changed existing progress or window placement");
    Window second;
    const auto prepared=prepare_window_placement(second.value,loaded);
    check(prepared&&prepared->showCmd==SW_SHOWNORMAL,"Reopening a normal saved window did not prepare its normal show state");
    rectangle_is(rectangle(second.value),expected,"A reopened HWND did not recover the exact saved screen position and size");
    check(!IsWindowVisible(second.value)&&GetForegroundWindow()==foreground&&GetFocus()==focus,
        "Preparing placement displayed QA or stole focus");
    const auto recaptured=capture_window_placement(second.value);
    check(recaptured&&same(*recaptured,*captured),"A reopened window changed its persisted geometry/monitor/DPI");
    const auto before_invalid=rectangle(second.value);auto invalid=loaded;
    invalid.preferences["native_windows"]["ui/window/left"]=std::string("damaged");
    check(!prepare_window_placement(second.value,invalid),"Invalid placement was applied to a native window");
    rectangle_is(rectangle(second.value),before_invalid,"Invalid placement moved the existing native window");
    auto moved=*captured;moved.normal.left+=11;moved.normal.right+=11;
    save_window_placement(loaded,moved);reopened.save(loaded);
    state::StateStore third(qa.root);
    check(third.load()==loaded&&without_placement(loaded)==original,"A later placement save lost unrelated state or the store's write lease");
    check(!capture_window_placement(nullptr)&&!prepare_window_placement(nullptr,loaded),
        "Placement accepted an invalid HWND");
    std::cout<<"PASS hidden native move/resize, durable close/reopen, exact geometry and unchanged focus/state; available monitors="<<monitors.size()<<'\n';
}
void fullscreen_and_minimized(){
    for(const auto style:{DWORD{0},DWORD{WS_MAXIMIZE}}){
        Window root(style);
        const auto before=capture_window_placement(root.value);
        check(before&&before->maximized==(style==WS_MAXIMIZE),"Capture did not distinguish hidden normal and maximized windows");
        check(toggle_window_fullscreen(root.value),"Cannot enter F12 for placement capture");
        const auto during=capture_window_placement(root.value);
        check(during&&same(*during,*before),"Closing in F12 would persist fullscreen bounds instead of the underlying placement");
        state::StateData data;save_window_placement(data,*during);
        Window reopen;
        const auto prepared=prepare_window_placement(reopen.value,data);
        check(prepared&&prepared->showCmd==(style==WS_MAXIMIZE?SW_SHOWMAXIMIZED:SW_SHOWNORMAL),
            "Reopening after F12 lost the original normal/maximized show state");
        check(!IsWindowVisible(root.value)&&!IsWindowVisible(reopen.value),"F12 placement persistence exposed a hidden QA window");
        check(toggle_window_fullscreen(root.value),"Cannot restore the F12 placement fixture");
        const auto after=capture_window_placement(root.value);
        check(after&&same(*after,*before),"The fullscreen round-trip changed persisted normal placement");
    }
    Window minimized(WS_MINIMIZE);
    check(IsIconic(minimized.value)&&!IsWindowVisible(minimized.value),"The minimized placement fixture is not hidden/minimized");
    for(const bool was_maximized:{false,true}){
        const auto captured=capture_window_placement(minimized.value,was_maximized);
        check(captured&&captured->maximized==was_maximized,"Minimization lost the last non-minimized state");
        state::StateData data;save_window_placement(data,*captured);
        Window reopen;const auto prepared=prepare_window_placement(reopen.value,data);
        check(prepared&&prepared->showCmd==(was_maximized?SW_SHOWMAXIMIZED:SW_SHOWNORMAL),
            "A minimized saved window would reopen minimized or with the wrong restored state");
        check(!IsWindowVisible(reopen.value),"Preparing a minimized saved window displayed QA");
    }
    std::cout<<"PASS native pre-F12 normal/maximized capture and non-minimized restart after closing minimized\n";
}
void live_reader_preferences(){
    QaProfile qa;
    WindowsEnvironment environment;
    environment.options={ProfileId::Codex,std::wstring(L"window-placement"),false};
    environment.paths=make_profile_paths(qa.root,ProfileId::Codex,*environment.options.qa_instance);
    initialize_profile_directories(environment.paths);
    {
        state::StateStore store(environment.paths.root);
        check(store.load().preferences.empty(),"The reader placement profile was not empty");
        store.save(sentinel());
    }
    curriculum::Lesson lesson;lesson.id="window_placement_reader_qa";lesson.locale="es";
    lesson.title="Prueba aislada de preferencias de ventana";
    curriculum::Block paragraph;paragraph.type=curriculum::BlockType::paragraph;
    paragraph.stable_id="window_placement_paragraph";paragraph.text="La lectura conserva su estado al guardar la ventana.";
    curriculum::Page page;page.stable_id="window_placement_page";page.blocks.push_back(paragraph);
    lesson.pages.push_back(page);
    Window root;
    struct Reader {
        HWND value=nullptr;
        ~Reader(){if(IsWindow(value))DestroyWindow(value);}
        void close(){check(DestroyWindow(value),"Cannot close the isolated reader");value=nullptr;}
    } reader;
    const auto open=[&]{
        reader.value=create_lesson_view(root.value,environment,lesson);
        check(reader.value,"Cannot create the real reader for the placement preference test");
        MoveWindow(reader.value,0,0,740,500,FALSE);
        MSG message{};
        while(PeekMessageW(&message,nullptr,0,0,PM_REMOVE)){TranslateMessage(&message);DispatchMessageW(&message);}
        check(flush_lesson_view(reader.value),"The initial real reader state did not flush");
    };
    open();const auto before=read_lesson_state(reader.value);
    const auto captured=capture_window_placement(root.value);
    check(captured.has_value(),"Cannot capture placement for the active reader");
    auto expected=before;save_window_placement(expected,*captured);
    update_lesson_preferences(reader.value,[&](auto& data){save_window_placement(data,*captured);});
    check(read_lesson_state(reader.value)==expected,"The live reader rejected window preferences or changed progress/drafts");
    check(flush_lesson_view(reader.value),"Saving placement invalidated the active reader's StateStore write lease");
    {
        state::StateStore disk(environment.paths.root);
        check(disk.load()==expected,"The active reader's placement did not reach the durable store");
    }
    auto next=*captured;next.normal.left+=7;next.normal.right+=7;
    save_window_placement(expected,next);
    update_lesson_preferences(reader.value,[&](auto& data){save_window_placement(data,next);});
    check(flush_lesson_view(reader.value)&&read_lesson_state(reader.value)==expected,
        "A second position save conflicted with the reader or changed an unrelated response/draft");
    reader.close();open();
    const auto restored=read_lesson_state(reader.value);
    const auto restored_placement=load_window_placement(restored);
    check(restored_placement&&same(*restored_placement,next),"Reopening the real reader lost its saved window placement");
    for(const auto& [domain,entries]:before.preferences)for(const auto& [key,value]:entries){
        const auto* current=state::find(restored,domain,key);
        check(current&&*current==value,"Saving/reopening placement changed a preexisting reader preference or learning record");
    }
    check(!IsWindowVisible(root.value),"Reader placement persistence displayed the hidden QA host");
    reader.close();
    std::cout<<"PASS real LessonView preference mutation, two durable saves, flush/reopen and preserved responses/drafts without stale writes\n";
}
}
int main(){
    try{
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        struct Apartment {
            Apartment(){check(SUCCEEDED(OleInitialize(nullptr)),"Cannot initialize OLE for native reader placement QA");}
            ~Apartment(){OleUninitialize();}
        } apartment;
        INITCOMMONCONTROLSEX common{sizeof(common),ICC_STANDARD_CLASSES};
        check(InitCommonControlsEx(&common),"Cannot initialize native controls for placement QA");
        monitor_policy();disconnected_policy();encoding_and_invalid_data();native_restart();fullscreen_and_minimized();live_reader_preferences();
        return 0;
    }catch(const std::exception& error){std::cerr<<"FAIL window placement: "<<error.what()<<'\n';return 1;}
}
