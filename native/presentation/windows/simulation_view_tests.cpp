#include "presentation/windows/simulation_view.hpp"
#include "presentation/windows/simulation_test_capture.hpp"
#include "presentation/windows/code_gutter.hpp"
#include "presentation/windows/simulation_step_card_style.hpp"
#include "presentation/windows/rich_text.hpp"
#include "presentation/windows/reader_theme.hpp"
#include "core/simulation.hpp"

#include <commctrl.h>
#include <richedit.h>
#include <oleacc.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace lgaed::curriculum;
using namespace lgaed::presentation;
constexpr int scenario_id=103,array_label_id=104,array_id=105,step_id=106,explanation_id=107,variables_id=108,
    output_id=110,previous_id=111,next_id=112,reset_id=113,input_label_id=114,input_id=115,apply_id=116,restore_id=117,error_id=118,
    input_format_id=120,step_selector_id=121,original_order_id=122,transition_id=123,
    previous_decision_id=124,next_decision_id=125,result_comparison_id=126,
    frequencies_id=127,frequencies_label_id=128,frequency_filter_id=129,
    progress_label_id=130,progress_id=131,add_empty_id=132,group_first_id=200;
std::filesystem::path failure_captures;
using lgaed::test::capture;
void fitted_text(SimulationView& view);
void check(bool value,const char* reason){if(!value)throw std::runtime_error(reason);}
// The QA host is deliberately hidden. IsWindowVisible follows ancestors,
// so it reports false even when a child has the WS_VISIBLE style applied.
// Check the child's own style and keep the hidden-host assertion intact.
bool control_shown(HWND child) {
    return child&&(GetWindowLongPtrW(child,GWL_STYLE)&WS_VISIBLE)!=0;
}
void pump(HWND dialog=nullptr){MSG message{};while(PeekMessageW(&message,nullptr,0,0,PM_REMOVE))
    if(message.message!=WM_QUIT&&(!dialog||!IsDialogMessageW(dialog,&message))){TranslateMessage(&message);DispatchMessageW(&message);}}
struct Window {HWND value=nullptr;~Window(){if(IsWindow(value))DestroyWindow(value);}};
std::vector<SimulationValue> numbers(std::initializer_list<std::int64_t> values){std::vector<SimulationValue> result;for(const auto value:values)result.emplace_back(value);return result;}
SimulationSpec fixture(SimulationViewMode mode) {
    SimulationSpec spec;spec.view=mode;spec.editable=true;
    spec.title="Recorrer un array por grupos";
    spec.description="Cada casilla conserva su índice. El intervalo resaltado empieza en inicio y termina antes de fin.";
    spec.values=numbers({10,3,-8,3,3,3});
    spec.labels={"Datos ordenados","inicio","fin","frecuencia","máxima","mayores","Salida"};
    spec.explanations={"El array tiene {size} datos. Todavía no se ha recorrido ningún grupo.",
        "El grupo {group} empieza en el índice {start} con el valor {value}.",
        "El valor {value} continúa. El límite fin pasa a {end} y la frecuencia es {frequency}.",
        "El grupo de {value} tiene frecuencia {frequency}; supera la máxima anterior. Los candidatos son {leaders}.",
        "El grupo de {value} empata con la máxima {maximum}. Se conservan {leaders}.",
        "El grupo de {value} tiene frecuencia {frequency}. La máxima sigue siendo {maximum}.",
        "El recorrido termina en el límite {end}. La máxima es {maximum} y los mayores son {leaders}.",
        "El array está vacío; no hay grupos ni candidatos."};
    spec.output_template="{value}:{frequency}";
    spec.scenarios={{"tie","Empate entre dos grupos",numbers({9,4,9,4})},{"empty","Array vacío",{}}};
    return spec;
}
void resize(SimulationView& view,int width) {
    const auto height=view.height_for_width(width);check(height>0,"The responsive view has no height");
    check(view.height_for_width(width)==height,"Repeated measurement changed the simulation height");
    MoveWindow(view.window(),0,0,width,height,FALSE);pump();
    check(view.height_for_width(width)==height,"Applying the measured size changed the simulation height");
    RECT client{};GetClientRect(view.window(),&client);check(client.bottom-client.top==height,"The native host did not retain its measured height");
    fitted_text(view);
}
void click(SimulationView& view,int id) {
    const auto button=GetDlgItem(view.window(),id);check(button&&IsWindowEnabled(button),"A required simulation button is absent or disabled");
    SendMessageW(button,BM_CLICK,0,0);pump();
}
// Click the center of the exact rendered cell, also when rows wrap.
// Win32 messages stay in the isolated test host; no desktop input.
void click_array_cell(SimulationView& view,std::size_t cell,bool drag=false,bool modified=false) {
    const auto canvas=GetDlgItem(view.window(),array_id);check(canvas,"Array canvas is missing");
    const auto rect=view.cell_bounds_in_canvas(cell);
    check(rect.has_value(),"The selected cell does not exist");
    const POINT point{(rect->left+rect->right)/2,(rect->top+rect->bottom)/2};
    check(PtInRect(&*rect,point),"The rendered cell has no clickable interior");
    const auto keys=static_cast<WPARAM>(MK_LBUTTON|(modified?MK_CONTROL:0));
    SendMessageW(canvas,WM_LBUTTONDOWN,keys,MAKELPARAM(point.x,point.y));
    if(drag)SendMessageW(canvas,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(point.x+45,point.y));
    SendMessageW(canvas,WM_LBUTTONUP,modified?MK_CONTROL:0,MAKELPARAM(point.x,point.y));pump();
}
// Hit testing uses the chart's actual client coordinates, clipped to the
// visible viewport even when the group has been scrolled or filtered.
void click_frequency_card(SimulationView& view,std::size_t group,
        bool drag=false,bool modified=false,bool double_click=false) {
    const auto chart=GetDlgItem(view.window(),frequencies_id);
    check(chart,"The native histogram is missing");
    const auto rect=view.frequency_card_bounds_in_canvas(group);
    check(rect.has_value(),"The requested histogram card is not visible");
    const POINT point{(rect->left+rect->right)/2,(rect->top+rect->bottom)/2};
    check(PtInRect(&*rect,point),"Histogram card has no clickable interior");
    const auto keys=static_cast<WPARAM>(MK_LBUTTON|(modified?MK_CONTROL:0));
    SendMessageW(chart,WM_LBUTTONDOWN,keys,MAKELPARAM(point.x,point.y));
    if(double_click)SendMessageW(chart,WM_LBUTTONDBLCLK,keys,MAKELPARAM(point.x,point.y));
    if(drag)SendMessageW(chart,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(point.x+45,point.y));
    SendMessageW(chart,WM_LBUTTONUP,modified?MK_CONTROL:0,
        MAKELPARAM(point.x,point.y));
    pump();
}
std::string native_text(HWND window) {
    std::wstring value(static_cast<std::size_t>(GetWindowTextLengthW(window))+1,L'\0');
    value.resize(static_cast<std::size_t>(GetWindowTextW(window,value.data(),static_cast<int>(value.size()))));return utf8(value);
}
std::string text(SimulationView& view,int id){const auto window=GetDlgItem(view.window(),id);check(window,"A simulation control is missing");
    wchar_t type[48]{};GetClassNameW(window,type,48);return std::wstring_view(type)==MSFTEDIT_CLASS?edit_text(window):native_text(window);}
int window_height(HWND window){RECT area{};GetClientRect(window,&area);return static_cast<int>(area.bottom-area.top);}
void key(HWND dialog,WPARAM value,bool control=false,bool shift=false) {
    std::array<BYTE,256> previous{};check(GetKeyboardState(previous.data()),"Cannot preserve the test-thread keyboard state");
    struct RestoreKeys {std::array<BYTE,256>& keys;~RestoreKeys(){SetKeyboardState(keys.data());}} restore{previous};
    auto keys=previous;
    for(const auto modifier:{VK_CONTROL,VK_LCONTROL,VK_RCONTROL,VK_SHIFT,VK_LSHIFT,VK_RSHIFT,VK_MENU,VK_LMENU,VK_RMENU})keys[modifier]=0;
    if(control)keys[VK_CONTROL]=keys[VK_LCONTROL]=0x80;
    if(shift)keys[VK_SHIFT]=keys[VK_LSHIFT]=0x80;
    check(SetKeyboardState(keys.data()),"Cannot set the isolated test-thread keyboard modifiers");
    const auto target=GetFocus();check(target,"Keyboard input has no actual focused window");
    check(PostMessageW(target,WM_KEYDOWN,value,1)&&PostMessageW(target,WM_KEYUP,value,(LPARAM{1}<<30)|(LPARAM{1}<<31)|1),
        "Cannot queue native keyboard input");pump(dialog);
}
int rich_edit_scale(HWND edit) {
    int numerator=0,denominator=0;
    SendMessageW(edit,EM_GETZOOM,reinterpret_cast<WPARAM>(&numerator),reinterpret_cast<LPARAM>(&denominator));
    return denominator?MulDiv(numerator,100,denominator):100;
}
void control_wheel(HWND host,HWND edit,int delta) {
    {
        std::array<BYTE,256> previous{};
        check(GetKeyboardState(previous.data()),"Cannot preserve the test-thread keyboard state for Ctrl+wheel");
        struct RestoreKeys {std::array<BYTE,256>& keys;~RestoreKeys(){SetKeyboardState(keys.data());}} restore{previous};
        auto keys=previous;
        for(const auto key:{VK_CONTROL,VK_LCONTROL,VK_RCONTROL,VK_SHIFT,VK_LSHIFT,VK_RSHIFT,VK_MENU,VK_LMENU,VK_RMENU})keys[key]=0;
        keys[VK_CONTROL]=keys[VK_LCONTROL]=0x80;
        check(SetKeyboardState(keys.data()),"Cannot set the isolated test-thread Ctrl modifier");
        RECT client{};GetClientRect(edit,&client);POINT point{client.right/2,client.bottom/2};ClientToScreen(edit,&point);
        // Exercise RichEdit's real local gesture without desktop-global input.
        SendMessageW(edit,WM_MOUSEWHEEL,MAKEWPARAM(MK_CONTROL,static_cast<WORD>(delta)),MAKELPARAM(point.x,point.y));
    }
    pump(host);
}
struct RichEditSample {
    CHARFORMAT2W base{},first{};
    PARAFORMAT2 paragraph{};
};
RichEditSample rich_edit_sample(HWND edit) {
    RichEditSample result;result.base.cbSize=sizeof(result.base);result.first.cbSize=sizeof(result.first);
    result.paragraph.cbSize=sizeof(result.paragraph);
    SendMessageW(edit,EM_GETCHARFORMAT,SCF_DEFAULT,reinterpret_cast<LPARAM>(&result.base));
    CHARRANGE before{},sample{0,1};POINT scroll{};
    SendMessageW(edit,EM_EXGETSEL,0,reinterpret_cast<LPARAM>(&before));
    SendMessageW(edit,EM_GETSCROLLPOS,0,reinterpret_cast<LPARAM>(&scroll));
    SendMessageW(edit,EM_EXSETSEL,0,reinterpret_cast<LPARAM>(&sample));
    SendMessageW(edit,EM_GETCHARFORMAT,SCF_SELECTION,reinterpret_cast<LPARAM>(&result.first));
    SendMessageW(edit,EM_GETPARAFORMAT,0,reinterpret_cast<LPARAM>(&result.paragraph));
    SendMessageW(edit,EM_EXSETSEL,0,reinterpret_cast<LPARAM>(&before));
    SendMessageW(edit,EM_SETSCROLLPOS,0,reinterpret_cast<LPARAM>(&scroll));
    return result;
}
std::map<int,std::string> rich_edit_contents(SimulationView& view) {
    std::map<int,std::string> result;
    for(auto child=GetWindow(view.window(),GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT)){
        wchar_t type[48]{};GetClassNameW(child,type,48);
        if((GetWindowLongPtrW(child,GWL_STYLE)&WS_VISIBLE)&&std::wstring_view(type)==MSFTEDIT_CLASS)
            result.emplace(GetDlgCtrlID(child),edit_text(child));
    }
    return result;
}
std::map<int,std::string> rich_edit_fonts(SimulationView& view,int expected_scale) {
    std::map<int,std::string> result;
    for(auto child=GetWindow(view.window(),GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT)){
        wchar_t type[48]{};GetClassNameW(child,type,48);
        if(!(GetWindowLongPtrW(child,GWL_STYLE)&WS_VISIBLE)||std::wstring_view(type)!=MSFTEDIT_CLASS)continue;
        int numerator=0,denominator=0;
        check(SendMessageW(child,EM_GETZOOM,reinterpret_cast<WPARAM>(&numerator),
            reinterpret_cast<LPARAM>(&denominator))!=FALSE,
            "Cannot retrieve the native zoom accepted by RichEdit");
        check(numerator>0&&numerator<=64&&denominator>0&&denominator<=64,
            "RichEdit returned an invalid zoom numerator/denominator");
        check(rich_edit_scale(child)==expected_scale,
            "A visible RichEdit did not apply the requested text scale");
        const auto sample=rich_edit_sample(child);
        result.emplace(GetDlgCtrlID(child),utf8(sample.base.szFaceName)+":"+std::to_string(sample.base.yHeight)+";"+
            utf8(sample.first.szFaceName)+":"+std::to_string(sample.first.yHeight));
    }
    return result;
}
std::string name(HWND window,bool allow_missing=false) {
    Microsoft::WRL::ComPtr<IAccessible> accessible;
    check(SUCCEEDED(AccessibleObjectFromWindow(window,OBJID_CLIENT,IID_PPV_ARGS(accessible.GetAddressOf()))),"Cannot read the real accessible object");
    VARIANT child{};child.vt=VT_I4;child.lVal=CHILDID_SELF;BSTR value=nullptr;
    const auto status=accessible->get_accName(child,&value);
    // A cleared warning can have no Name property (S_FALSE, null BSTR).
    // All existing callers still require a nonempty, valid native name.
    if(allow_missing&&status==S_FALSE&&!value)return {};
    check(status==S_OK&&value,"A native control has no accessible name");
    const auto result=utf8(value);SysFreeString(value);return result;
}
void bounds(SimulationView& view,const char* context="responsive layout") {
    RECT area{};GetClientRect(view.window(),&area);
    for(auto child=GetWindow(view.window(),GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT)){
        if(!(GetWindowLongPtrW(child,GWL_STYLE)&WS_VISIBLE))continue;
        RECT box{};GetWindowRect(child,&box);MapWindowPoints(nullptr,view.window(),reinterpret_cast<POINT*>(&box),2);
        if(box.left<0||box.right>area.right||box.top<0||box.bottom>area.bottom){wchar_t type[96]{};GetClassNameW(child,type,96);
            const auto rectangle=[](const RECT& value){return "["+std::to_string(value.left)+","+std::to_string(value.top)+","+
                std::to_string(value.right)+","+std::to_string(value.bottom)+"]";};
            const auto detail=std::string(context)+": control "+std::to_string(GetDlgCtrlID(child))+" ("+utf8(type)+") "+rectangle(box)+
                " escaped viewport "+rectangle(area);
            if(!failure_captures.empty())try{capture(view.window(),failure_captures/"failed-responsive-layout.bmp");}
                catch(const std::exception& error){std::cerr<<"Cannot capture failure: "<<error.what()<<'\n';}
            throw std::runtime_error(detail);}
        check(box.right>box.left&&box.bottom>box.top,"A visible simulation control has zero size");
    }
}
void plain_ink(HWND window) {
    CHARFORMAT2W format{};format.cbSize=sizeof(format);
    SendMessageW(window,EM_GETCHARFORMAT,SCF_DEFAULT,reinterpret_cast<LPARAM>(&format));
    check((format.dwMask&CFM_COLOR)&&!(format.dwEffects&CFE_AUTOCOLOR)&&format.crTextColor==reader_theme::foreground(window),
        "The plain input/output default ink does not use the current reader palette");
    CHARRANGE before{},sample{0,1};SendMessageW(window,EM_EXGETSEL,0,reinterpret_cast<LPARAM>(&before));
    SendMessageW(window,EM_EXSETSEL,0,reinterpret_cast<LPARAM>(&sample));format={};format.cbSize=sizeof(format);
    SendMessageW(window,EM_GETCHARFORMAT,SCF_SELECTION,reinterpret_cast<LPARAM>(&format));
    SendMessageW(window,EM_EXSETSEL,0,reinterpret_cast<LPARAM>(&before));
    check((format.dwMask&CFM_COLOR)&&!(format.dwEffects&CFE_AUTOCOLOR)&&format.crTextColor==reader_theme::foreground(window),
        "Existing plain input/output text retained unreadable ink");
}
struct HeightRequest {HWND target=nullptr;int required=-1;};
LRESULT CALLBACK height_request_probe(HWND window,UINT message,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR raw) {
    auto* probe=reinterpret_cast<HeightRequest*>(raw);
    if(message==WM_NOTIFY&&lp){const auto* header=reinterpret_cast<NMHDR*>(lp);
        if(header->hwndFrom==probe->target&&header->code==EN_REQUESTRESIZE){const auto* request=reinterpret_cast<REQRESIZE*>(lp);
            probe->required=static_cast<int>(request->rc.bottom-request->rc.top);}}
    return DefSubclassProc(window,message,wp,lp);
}
void fitted_text(SimulationView& view) {
    for(auto child=GetWindow(view.window(),GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT)){
        const auto style=GetWindowLongPtrW(child,GWL_STYLE);wchar_t type[48]{};GetClassNameW(child,type,48);
        if(!(style&WS_VISIBLE)||std::wstring_view(type)!=MSFTEDIT_CLASS||GetDlgCtrlID(child)==input_id)continue;
        HeightRequest probe{child};constexpr UINT_PTR probe_id=0x53494d48;
        check(SetWindowSubclass(view.window(),height_request_probe,probe_id,reinterpret_cast<DWORD_PTR>(&probe)),"Cannot inspect native text height");
        SendMessageW(child,EM_REQUESTRESIZE,0,0);RemoveWindowSubclass(view.window(),height_request_probe,probe_id);
        check(probe.required>=0,"The visible RichEdit did not provide its native required height");
        // The native layout deliberately bounds five read-only fields and
        // makes them keyboard-scrollable when their full text exceeds the cap.
        // A scrollable viewport is not a clipped, unreachable text region.
        const auto id=GetDlgCtrlID(child);
        const bool bounded=(id==explanation_id||id==output_id||
            id==original_order_id||id==transition_id||
            id==result_comparison_id)&&(style&WS_TABSTOP);
        if(!bounded&&probe.required>window_height(child))throw std::runtime_error("RichEdit "+std::to_string(id)+
            " needs "+std::to_string(probe.required)+" pixels but has "+std::to_string(window_height(child))+"; text would be clipped");
    }
}
std::map<int,std::string> layout_snapshot(SimulationView& view) {
    std::map<int,std::string> result;
    const auto rectangle=[](const RECT& value){return "["+std::to_string(value.left)+","+std::to_string(value.top)+","+
        std::to_string(value.right)+","+std::to_string(value.bottom)+"]";};
    for(auto child=GetWindow(view.window(),GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT)){
        const auto style=GetWindowLongPtrW(child,GWL_STYLE);if(!(style&WS_VISIBLE))continue;
        RECT box{};GetWindowRect(child,&box);MapWindowPoints(nullptr,view.window(),reinterpret_cast<POINT*>(&box),2);
        auto detail="rect="+rectangle(box);
        wchar_t type[48]{};GetClassNameW(child,type,48);
        if(std::wstring_view(type)==MSFTEDIT_CLASS){
            const auto sample=rich_edit_sample(child);const auto& base=sample.base;const auto& first=sample.first;const auto& paragraph=sample.paragraph;
            int numerator=0,denominator=0;SendMessageW(child,EM_GETZOOM,reinterpret_cast<WPARAM>(&numerator),reinterpret_cast<LPARAM>(&denominator));
            RECT client{},format{};GetClientRect(child,&client);SendMessageW(child,EM_GETRECT,0,reinterpret_cast<LPARAM>(&format));
            const auto lines=SendMessageW(child,EM_GETLINECOUNT,0,0);
            GETTEXTLENGTHEX length{GTL_NUMCHARS|GTL_PRECISE,1200};
            const auto characters=SendMessageW(child,EM_GETTEXTLENGTHEX,reinterpret_cast<WPARAM>(&length),0);
            detail+=" client="+rectangle(client)+" format="+rectangle(format)+" lines="+std::to_string(lines)+" chars="+std::to_string(characters)+
                " baseTwips="+std::to_string(base.yHeight)+
                " firstTwips="+std::to_string(first.yHeight)+" face="+utf8(first.szFaceName)+
                " zoom="+std::to_string(numerator)+"/"+std::to_string(denominator)+" effects="+std::to_string(first.dwEffects)+
                " spacing="+std::to_string(first.sSpacing)+" weight="+std::to_string(first.wWeight)+" offset="+std::to_string(first.yOffset)+
                " paragraph=[mask:"+std::to_string(paragraph.dwMask)+",alignment:"+std::to_string(paragraph.wAlignment)+
                ",left:"+std::to_string(paragraph.dxStartIndent)+",right:"+std::to_string(paragraph.dxRightIndent)+
                ",offset:"+std::to_string(paragraph.dxOffset)+",before:"+std::to_string(paragraph.dySpaceBefore)+
                ",after:"+std::to_string(paragraph.dySpaceAfter)+",line:"+std::to_string(paragraph.dyLineSpacing)+
                ",rule:"+std::to_string(paragraph.bLineSpacingRule)+"]";
            for(const auto axis:{SB_VERT,SB_HORZ}){SCROLLINFO scroll{sizeof(scroll),SIF_ALL};const auto available=GetScrollInfo(child,axis,&scroll);
                detail+=std::string(axis==SB_VERT?" vertical=[":" horizontal=[")+"style:"+
                    std::to_string(bool(style&(axis==SB_VERT?WS_VSCROLL:WS_HSCROLL)))+",available:"+std::to_string(bool(available))+
                    ",min:"+std::to_string(scroll.nMin)+",max:"+std::to_string(scroll.nMax)+",page:"+std::to_string(scroll.nPage)+
                    ",pos:"+std::to_string(scroll.nPos)+",track:"+std::to_string(scroll.nTrackPos)+"]";}
            for(auto line=std::max<LRESULT>(0,lines-2);line<lines;++line){
                const auto at=SendMessageW(child,EM_LINEINDEX,static_cast<WPARAM>(line),0);
                const auto count=at>=0?SendMessageW(child,EM_LINELENGTH,static_cast<WPARAM>(at),0):-1;
                detail+=" line["+std::to_string(line)+"]="+std::to_string(at)+":"+std::to_string(count);}
        }
        result.emplace(GetDlgCtrlID(child),std::move(detail));
    }
    return result;
}
void report_layout_difference(const char* stage,const std::map<int,std::string>& before,const std::map<int,std::string>& after) {
    for(const auto& [id,value]:after){const auto previous=before.find(id);
        if(previous==before.end()||previous->second!=value)std::cerr<<"ZOOM "<<stage<<" control "<<id<<" before: "<<
            (previous==before.end()?"absent":previous->second)<<"; after: "<<value<<'\n';}
}
struct ScrollState {
    CHARRANGE selection{};POINT position{};SCROLLINFO vertical{sizeof(SCROLLINFO),SIF_ALL};
    LRESULT first=0,lines=0,characters=0,dialog_flags=0;LONG_PTR style=0;bool has_range=false;
};
ScrollState scroll_state(HWND edit) {
    ScrollState result;SendMessageW(edit,EM_EXGETSEL,0,reinterpret_cast<LPARAM>(&result.selection));
    SendMessageW(edit,EM_GETSCROLLPOS,0,reinterpret_cast<LPARAM>(&result.position));
    result.first=SendMessageW(edit,EM_GETFIRSTVISIBLELINE,0,0);result.lines=SendMessageW(edit,EM_GETLINECOUNT,0,0);
    GETTEXTLENGTHEX length{GTL_NUMCHARS|GTL_PRECISE,1200};
    result.characters=SendMessageW(edit,EM_GETTEXTLENGTHEX,reinterpret_cast<WPARAM>(&length),0);
    result.has_range=GetScrollInfo(edit,SB_VERT,&result.vertical)!=FALSE;result.style=GetWindowLongPtrW(edit,GWL_STYLE);
    MSG next{};next.hwnd=edit;next.message=WM_KEYDOWN;next.wParam=VK_NEXT;next.lParam=1;
    result.dialog_flags=SendMessageW(edit,WM_GETDLGCODE,VK_NEXT,reinterpret_cast<LPARAM>(&next));return result;
}
std::string scroll_description(const ScrollState& state) {
    return "selection=["+std::to_string(state.selection.cpMin)+","+std::to_string(state.selection.cpMax)+"] first="+
        std::to_string(state.first)+" scroll=["+std::to_string(state.position.x)+","+std::to_string(state.position.y)+"] lines="+
        std::to_string(state.lines)+" chars="+std::to_string(state.characters)+" range=[available:"+std::to_string(state.has_range)+
        ",min:"+std::to_string(state.vertical.nMin)+",max:"+std::to_string(state.vertical.nMax)+",page:"+std::to_string(state.vertical.nPage)+
        ",pos:"+std::to_string(state.vertical.nPos)+"] style="+std::to_string(state.style)+" nextFlags="+std::to_string(state.dialog_flags);
}
struct KeyboardDelivery {int home=0,page_down=0,page_up=0;};
LRESULT CALLBACK keyboard_delivery_probe(HWND window,UINT message,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR raw) {
    auto* delivery=reinterpret_cast<KeyboardDelivery*>(raw);
    if(message==WM_KEYDOWN){if(wp==VK_HOME)++delivery->home;else if(wp==VK_NEXT)++delivery->page_down;else if(wp==VK_PRIOR)++delivery->page_up;}
    return DefSubclassProc(window,message,wp,lp);
}
struct KeyboardProbe {
    HWND window=nullptr;KeyboardDelivery delivered;static constexpr UINT_PTR id=0x53494d4b;
    explicit KeyboardProbe(HWND target):window(target){
        check(SetWindowSubclass(window,keyboard_delivery_probe,id,reinterpret_cast<DWORD_PTR>(&delivered)),"Cannot inspect native keyboard delivery");}
    ~KeyboardProbe(){if(IsWindow(window))RemoveWindowSubclass(window,keyboard_delivery_probe,id);}
};
void group_colors_are_visible(HWND canvas) {
    if(reader_theme::palette(canvas).high_contrast)return;
    RECT bounds{};GetClientRect(canvas,&bounds);const auto screen=GetDC(canvas),dc=CreateCompatibleDC(screen);
    const auto bitmap=CreateCompatibleBitmap(screen,bounds.right,bounds.bottom);check(dc&&bitmap,"Cannot inspect real array colors");
    const auto old=SelectObject(dc,bitmap);SendMessageW(canvas,WM_PRINT,reinterpret_cast<WPARAM>(dc),PRF_CLIENT|PRF_ERASEBKGND);
    const auto dpi=static_cast<int>(GetDpiForWindow(canvas));const auto inset=MulDiv(8,dpi,96),y=MulDiv(30,dpi,96);
    const auto first=GetPixel(dc,inset,y),second=GetPixel(dc,bounds.right/6+inset,y),third=GetPixel(dc,bounds.right/3+inset,y);
    SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);ReleaseDC(canvas,screen);
    check(first!=CLR_INVALID&&first!=second&&second==third,"Array mode did not visibly distinguish equal-value groups by color");
}
// Native WM_PRINT inspection: distinguish the border and "Actual" heading
// from an otherwise identical final histogram, without a desktop capture.
std::vector<COLORREF> frequency_header_pixels(SimulationView& view,std::size_t group) {
    const auto bounds=view.frequency_card_bounds_in_canvas(group);
    check(bounds.has_value(),"The histogram group to inspect is not visible");
    const auto chart=GetDlgItem(view.window(),frequencies_id);
    RECT client{};GetClientRect(chart,&client);
    const auto screen=GetDC(chart);
    check(screen!=nullptr,"Cannot inspect histogram native paint surface");
    const auto dc=CreateCompatibleDC(screen);
    const auto bitmap=CreateCompatibleBitmap(screen,
        std::max<LONG>(1,client.right),std::max<LONG>(1,client.bottom));
    check(dc&&bitmap,"Cannot allocate histogram paint capture");
    const auto previous=SelectObject(dc,bitmap);
    SendMessageW(chart,WM_PRINT,reinterpret_cast<WPARAM>(dc),
        PRF_CLIENT|PRF_ERASEBKGND);
    std::vector<COLORREF> pixels;
    const auto right=std::min<LONG>(bounds->right-2,bounds->left+160);
    const auto bottom=std::min<LONG>(bounds->bottom-2,bounds->top+36);
    for(LONG y=bounds->top+2;y<bottom;y+=2)
        for(LONG x=bounds->left+2;x<right;x+=2)
            pixels.push_back(GetPixel(dc,x,y));
    SelectObject(dc,previous);DeleteObject(bitmap);
    DeleteDC(dc);ReleaseDC(chart,screen);
    check(!pixels.empty(),"The histogram header paint is empty");
    return pixels;
}
// Catch an omitted native label before the larger interaction scenarios
// misdiagnose the resulting missing output, narration or layout state.
void native_text_control_contract(HWND host) {
    const auto spec=fixture(SimulationViewMode::walkthrough);
    SimulationView view(host,spec,"es");
    const std::array<int,16> required{
        100,101,102,104,106,107,109,110,
        114,118,119,122,123,126,128,130
    };
    for(const auto id:required){
        const auto control=GetDlgItem(view.window(),id);
        if(!control)throw std::runtime_error("Missing authored native text control "+std::to_string(id));
        wchar_t type[48]{};
        check(GetClassNameW(control,type,48)>0&&std::wstring_view(type)==MSFTEDIT_CLASS,
            "An authored native text control is not a RichEdit");
        constexpr LONG_PTR expected=ES_READONLY|ES_MULTILINE;
        check((GetWindowLongPtrW(control,GWL_STYLE)&expected)==expected,
            "An authored native text control lost its read-only multiline contract");
    }
    resize(view,820);
    const auto trace=build_simulation_trace(spec);
    check(text(view,output_id)==trace.frames.front().output,
        "The mounted output does not match the initial computed frame");
    check(view.go_to_step(trace.frames.size()-1)&&
        text(view,output_id)==trace.frames.back().output,
        "The mounted native output does not expose the completed computed result");
}
void current_frequency_decision(HWND host,const std::filesystem::path& captures) {
    const auto spec=fixture(SimulationViewMode::walkthrough);
    const auto authored=spec;
    SimulationView view(host,spec,"es");resize(view,850);
    const auto chart=GetDlgItem(view.window(),frequencies_id);
    const auto current_count=[&](const SimulationView& target)->std::string{
        for(const auto& region:target.reading_regions())
            if(region.key.find("/frequencies/")!=std::string::npos)
                return region.source_text;
        return {};
    };
    check(current_count(view).empty(),
        "The initial frame fabricated a current histogram decision");
    check(view.go_to_step(2),"Cannot inspect the first completed decision");
    const auto first=name(chart);
    check(first.find("Grupo 1: -8, frecuencia 1, candidato al máximo actual, grupo de la decisión actual")!=std::string::npos&&
        current_count(view)==first,
        "The first group is not identified as both the current decision and a candidate");
    check(view.go_to_step(3)&&
        name(chart).find("grupo de la decisión actual")==std::string::npos&&
        name(chart).find("Grupo 1: -8, frecuencia 1")!=std::string::npos,
        "Starting a new group reused the previous group decision marker");
    check(view.go_to_step(7),"Cannot inspect the second decision");
    const auto winning=name(chart);
    check(winning.find("Grupo 1: -8, frecuencia 1, grupo de la decisión actual")==std::string::npos&&
        winning.find("Grupo 2: 3, frecuencia 4, candidato al máximo actual, grupo de la decisión actual")!=std::string::npos,
        "The winner of the second comparison was not marked as current");
    check(view.go_to_step(8)&&
        name(chart).find("grupo de la decisión actual")==std::string::npos,
        "Counting another element incorrectly marked a completed decision");

    check(view.go_to_step(9),"Cannot inspect the losing group decision");
    const auto losing=name(chart);
    check(losing.find("Grupo 2: 3, frecuencia 4, candidato al máximo actual")!=std::string::npos&&
        losing.find("Grupo 3: 10, frecuencia 1, grupo de la decisión actual")!=std::string::npos&&
        losing.find("Grupo 3: 10, frecuencia 1, candidato al máximo actual")==std::string::npos,
        "The currently examined losing group was confused with the winning candidate");
    const auto painted_current=frequency_header_pixels(view,2);
    if(!captures.empty())capture(view.window(),captures/"frequencies-current-loser.bmp");
    check(view.go_to_step(view.step_count()-1),"Cannot inspect the completed walkthrough");
    const auto done=name(chart);
    check(done.find("Grupo 3: 10, frecuencia 1")!=std::string::npos&&
        done.find("grupo de la decisión actual")==std::string::npos,
        "Done retained the marker of an already completed group comparison");
    const auto painted_done=frequency_header_pixels(view,2);
    check(painted_current!=painted_done,
        "The current group marker was not rendered in the native histogram header");
    check(view.go_to_step(9)&&name(chart)==losing,
        "Returning to the same decision did not restore the current group marker");

    click(view,frequency_filter_id);
    check(name(chart).find("Grupo 3:")==std::string::npos&&
        name(chart).find("grupo de la decisión actual")==std::string::npos,
        "The filtered candidate-only chart showed a losing current group");
    click(view,frequency_filter_id);
    check(name(chart)==losing,
        "Showing all groups did not restore the current losing decision");
    click_frequency_card(view,1);
    check(view.step_index()==7&&
        name(chart).find("Grupo 2: 3, frecuencia 4, candidato al máximo actual, grupo de la decisión actual")!=std::string::npos,
        "Clicking a completed group did not move the current decision marker");

    view.set_text_scale(150);resize(view,340);
    bounds(view,"current histogram decision at 150 percent");
    check(name(chart).find("grupo de la decisión actual")!=std::string::npos,
        "The readable current decision was lost during zoom/reflow");

    const auto scenario=GetDlgItem(view.window(),scenario_id);
    SendMessageW(scenario,CB_SETCURSEL,1,0);
    SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(scenario_id,CBN_SELCHANGE),
        reinterpret_cast<LPARAM>(scenario));pump();
    check(current_count(view).empty(),"A new scenario leaked the old current group");
    check(view.go_to_step(6),"Cannot inspect the equality decision");
    const auto tie=name(chart);
    check(tie.find("Grupo 1: 4, frecuencia 2, candidato al máximo actual")!=std::string::npos&&
        tie.find("Grupo 1: 4, frecuencia 2, candidato al máximo actual, grupo de la decisión actual")==std::string::npos&&
        tie.find("Grupo 2: 9, frecuencia 2, candidato al máximo actual, grupo de la decisión actual")!=std::string::npos,
        "A tie did not distinguish the current equal-frequency group from earlier candidates");

    auto candidates=fixture(SimulationViewMode::candidates);
    SimulationView examined(host,candidates,"es");resize(examined,820);
    const auto by_group=GetDlgItem(examined.window(),frequencies_id);
    check(name(by_group).find("Grupo 1: -8, frecuencia 1, candidato al máximo actual, grupo de la decisión actual")!=std::string::npos,
        "Candidates view did not mark its initially examined group");
    check(examined.go_to_step(1)&&
        name(by_group).find("Grupo 2: 3, frecuencia 4, candidato al máximo actual, grupo de la decisión actual")!=std::string::npos,
        "Candidates view failed to distinguish the selected group from older observations");

    auto summary=fixture(SimulationViewMode::summary);
    SimulationView final(host,summary,"es");resize(final,820);
    check(name(GetDlgItem(final.window(),frequencies_id)).find(
        "grupo de la decisión actual")==std::string::npos,
        "A static summary invented a current per-group decision");
    check(spec==authored,"Marking the current group modified authored data");
}
void layout_reflow_cancels_pending_histogram_and_array_click(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    const auto authored=spec;
    SimulationView view(host,spec,"es");resize(view,850);
    check(view.go_to_step(7),"Cannot prepare a completed-group view for interrupted reflow");
    const auto chart=GetDlgItem(view.window(),frequencies_id);
    const auto canvas=GetDlgItem(view.window(),array_id);
    check(chart&&canvas,"Missing interactive simulation surfaces");
    const auto output_before=text(view,output_id);
    const auto array_before=name(canvas);
    const auto reading_before=view.reading_regions()[2].key;
    const auto initial_count=view.step_count();
    const auto center=[](RECT box) {
        const POINT pt{(box.left+box.right)/2,(box.top+box.bottom)/2};
        check(PtInRect(&box,pt),"No clickable interior for reflow test");
        return pt;
    };
    const auto press=[](HWND window,POINT pt){
        SendMessageW(window,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(pt.x,pt.y));
    };
    const auto release=[](HWND window,POINT pt){
        SendMessageW(window,WM_LBUTTONUP,0,MAKELPARAM(pt.x,pt.y));
    };
    const auto assert_untouched=[&](const char* why){
        check(view.step_index()==7&&view.step_count()==initial_count&&
            text(view,output_id)==output_before&&name(canvas)==array_before&&
            view.reading_regions()[2].key==reading_before&&
            text(view,error_id).empty()&&spec==authored,why);
    };

    // The original screen coordinates become valid again after restoring
    // the same width. Without cancelling the chart press on the intervening
    // reflow, a later mouse-up wrongly navigates to that old group.
    const auto first_card=view.frequency_card_bounds_in_canvas(0);
    check(first_card.has_value(),"Missing visible completed chart card");
    const auto chart_point=center(*first_card);
    press(chart,chart_point);
    resize(view,340);
    resize(view,850);
    release(chart,chart_point);pump();
    assert_untouched("A chart mouse-up completed a press from before responsive reflow");

    // Source cells must obey the identical rule, including when a font
    // scale change triggers a redraw at the original host width.
    const auto first_cell=view.cell_bounds_in_canvas(0);
    check(first_cell.has_value(),"Missing clickable array cell");
    const auto cell_point=center(*first_cell);
    press(canvas,cell_point);
    view.set_text_scale(140);resize(view,850);
    view.set_text_scale(100);resize(view,850);
    release(canvas,cell_point);pump();
    assert_untouched("An array mouse-up completed a press from before a font reflow");

    // Explicit new presses remain valid. The cancellation must not disable
    // the chart or array navigation of the calculated trace.
    click_frequency_card(view,0);
    check(view.step_index()==2&&text(view,output_id)=="-8:1\n",
        "Cancelling the old chart press blocked a new complete chart click");
    check(view.go_to_step(7),"Cannot return to the original frame for the array click");
    click_array_cell(view,0);
    check(view.step_index()==1&&text(view,output_id).empty()&&
        text(view,error_id).empty()&&spec==authored,
        "Cancelling an old array press blocked a new complete array click");
}

void intervening_interaction_cancels_pending_mouse_press(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    const auto authored=spec;
    SimulationView view(host,spec,"es");resize(view,850);
    check(view.go_to_step(7),"Cannot prepare the histogram before an interrupted press");
    const auto chart=GetDlgItem(view.window(),frequencies_id);
    const auto array=GetDlgItem(view.window(),array_id);
    const auto editor=GetDlgItem(view.window(),input_id);
    check(chart&&array&&editor,"Missing native chart, array, or editor");
    const auto center=[](RECT box) {
        const POINT pt{(box.left+box.right)/2,(box.top+box.bottom)/2};
        check(PtInRect(&box,pt),"The target has no clickable interior");
        return pt;
    };
    const auto press=[](HWND control,POINT pt) {
        SendMessageW(control,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(pt.x,pt.y));
    };
    const auto release=[](HWND control,POINT pt) {
        SendMessageW(control,WM_LBUTTONUP,0,MAKELPARAM(pt.x,pt.y));
    };

    // Unlike a reentrant callback on UP, a keyboard, button or direct host
    // action can intervene BETWEEN messages. Merely checking the epoch
    // around the UP callback would not detect this superseded chart press.
    const auto card=view.frequency_card_bounds_in_canvas(0);
    check(card.has_value(),"The first completed frequency card is missing");
    const auto chart_point=center(*card);
    press(chart,chart_point);
    check(view.go_to_step(8)&&
        text(view,output_id)=="-8:1\n3:4\n",
        "Cannot advance the model while the old chart press is pending");
    release(chart,chart_point);pump();
    check(view.step_index()==8&&
        text(view,output_id)=="-8:1\n3:4\n"&&
        text(view,error_id).empty()&&spec==authored,
        "Mouse-up selected a stale chart card after an intervening model step");

    // A new Apply resets the trace. The old array cell existed in both
    // traces, but that does not authorize a click on the newly applied data.
    check(view.go_to_step(7),"Cannot restore the original trace for an array press");
    const auto cell=view.cell_bounds_in_canvas(0);
    check(cell.has_value(),"The first array cell is missing");
    const auto array_point=center(*cell);
    press(array,array_point);
    set_edit_text(editor,"1\n2\n3");
    click(view,apply_id);
    check(view.step_index()==0&&view.step_count()==8&&
        text(view,output_id).empty()&&text(view,error_id).empty(),
        "An independent Apply did not commit before the pending mouse-up");
    release(array,array_point);pump();
    check(view.step_index()==0&&view.step_count()==8&&
        text(view,output_id).empty()&&text(view,input_id)=="1\n2\n3"&&
        text(view,error_id).empty()&&spec==authored,
        "Mouse-up selected an old array-cell target in the newly applied trace");

    // Ordinary complete presses must still navigate in both native surfaces.
    click_array_cell(view,0);
    check(view.step_index()==1&&text(view,output_id).empty(),
        "A legitimate cell click was lost after the cancelled array press");
    check(view.go_to_step(view.step_count()-1),
        "Cannot prepare the new trace for a legitimate histogram click");
    click_frequency_card(view,0);
    check(view.step_index()==2&&text(view,output_id)=="1:1\n"&&
        text(view,error_id).empty()&&spec==authored,
        "A legitimate histogram click was lost after the cancelled card press");
}

void reentrant_reader_gesture_does_not_override_newer_selection(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    const auto authored=spec;
    enum class ReaderAction {none,navigate,apply};
    ReaderAction action=ReaderAction::none;
    HWND target=nullptr;
    SimulationView* active=nullptr;
    bool nested_succeeded=false;
    int callbacks_fired=0;
    SimulationCallbacks callbacks{};
    callbacks.passive_gesture=[&](HWND child,UINT message,WPARAM,LPARAM)
            ->std::optional<LRESULT>{
        if(child!=target||message!=WM_LBUTTONUP)return std::nullopt;
        const auto selected=action;
        action=ReaderAction::none;target=nullptr;
        ++callbacks_fired;
        if(selected==ReaderAction::navigate){
            nested_succeeded=active->go_to_step(8);
        }else if(selected==ReaderAction::apply){
            const auto editor=GetDlgItem(active->window(),input_id);
            const auto apply=GetDlgItem(active->window(),apply_id);
            check(editor&&apply,"The reentrant Apply controls are unavailable");
            set_edit_text(editor,"1\n2\n3");
            SendMessageW(active->window(),WM_COMMAND,
                MAKEWPARAM(apply_id,BN_CLICKED),reinterpret_cast<LPARAM>(apply));
            nested_succeeded=active->step_index()==0&&active->step_count()==8;
        }
        return std::nullopt;
    };
    SimulationView view(host,spec,"es",callbacks);active=&view;resize(view,850);
    check(view.go_to_step(7),"Cannot show the first two completed groups");
    const auto chart=GetDlgItem(view.window(),frequencies_id);
    const auto canvas=GetDlgItem(view.window(),array_id);
    check(chart&&canvas,"The native click surfaces are unavailable");

    // A callback navigates during mouse-up. The previous card target cannot
    // displace the decision that was just accepted by that callback.
    action=ReaderAction::navigate;target=chart;
    click_frequency_card(view,0);
    check(callbacks_fired==1&&nested_succeeded&&view.step_index()==8&&
        text(view,output_id)=="-8:1\n3:4\n"&&
        text(view,error_id).empty()&&spec==authored,
        "A stale histogram click overwrote a newer reader decision");

    // An independent callback applies a new trace while an old array cell
    // is being released. Both traces contain index zero; that does not
    // authorize selecting step one of the newly applied trace.
    check(view.go_to_step(7),"Cannot restore the group-comparison step");
    action=ReaderAction::apply;target=canvas;nested_succeeded=false;
    click_array_cell(view,0);
    check(callbacks_fired==2&&nested_succeeded&&
        view.step_index()==0&&view.step_count()==8&&
        text(view,input_id)=="1\n2\n3"&&text(view,output_id).empty()&&
        text(view,error_id).empty()&&spec==authored,
        "An old array click overwrote a newly applied simulation trace");

    click_array_cell(view,0);
    check(view.step_index()==1&&text(view,error_id).empty()&&
        text(view,output_id).empty()&&spec==authored,
        "Rejecting superseded clicks blocked a later valid cell click");
}

void cancelled_passive_gesture_cannot_finish_click(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    const auto authored=spec;
    HWND reject_target=nullptr;
    UINT reject_message=0;
    int rejections=0;
    SimulationCallbacks listener{};
    listener.passive_gesture=[&](HWND child,UINT message,WPARAM,LPARAM)
            ->std::optional<LRESULT>{
        if(child==reject_target&&message==reject_message){
            // The failure is one-shot: the matching mouse-up succeeds.
            // A stale pressed target would incorrectly turn it into a click.
            reject_target=nullptr;
            ++rejections;
            throw std::runtime_error("Gesto cancelado al presionar o mover");
        }
        return std::nullopt;
    };
    SimulationView view(host,spec,"es",listener);resize(view,850);
    check(view.go_to_step(7),"Cannot prepare selectable array and frequency cells");
    const auto old_output=text(view,output_id);
    const auto old_count=view.step_count();
    const auto old_reading=view.reading_regions()[2].key;
    const auto canvas=GetDlgItem(view.window(),array_id);
    const auto frequencies=GetDlgItem(view.window(),frequencies_id);
    check(canvas&&frequencies,"Missing array or histogram Win32 surface");

    const auto press=[&](HWND control,RECT bounds,UINT failing_message,int expected){
        const POINT point{(bounds.left+bounds.right)/2,(bounds.top+bounds.bottom)/2};
        check(PtInRect(&bounds,point),"The target has no clickable center");
        reject_target=control;reject_message=failing_message;
        SendMessageW(control,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(point.x,point.y));
        if(failing_message==WM_MOUSEMOVE){
            // Move one pixel, below the drag-cancel threshold. Only the
            // observer failure should cancel this otherwise valid press.
            SendMessageW(control,WM_MOUSEMOVE,MK_LBUTTON,
                MAKELPARAM(point.x+1,point.y+1));
        }
        SendMessageW(control,WM_LBUTTONUP,0,MAKELPARAM(point.x,point.y));
        pump();
        const auto warning=text(view,error_id);
        check(rejections==expected&&reject_target==nullptr&&
            view.step_index()==7&&view.step_count()==old_count&&
            text(view,output_id)==old_output&&
            view.reading_regions()[2].key==old_reading&&
            warning.find("No se pudo procesar el gesto de la simulación.")!=std::string::npos&&
            warning.find("Gesto cancelado al presionar o mover")!=std::string::npos&&
            spec==authored,
            "A successful mouse-up completed a gesture whose press or move had failed");
        check(std::ranges::any_of(view.reading_regions(),[&](const auto& region){
            return region.target==GetDlgItem(view.window(),error_id)&&
                region.source_text==warning;
        }),"The interrupted gesture was missing from accessible narration");
        // A normal new step clears the temporary gesture error without
        // changing the learner's pending input or the authored specification.
        check(view.go_to_step(8)&&text(view,error_id).empty()&&
            view.go_to_step(7)&&text(view,output_id)==old_output,
            "An interrupted gesture poisoned later navigation");
    };

    for(const auto failing_message:{WM_LBUTTONDOWN,WM_MOUSEMOVE}){
        const auto cell=view.cell_bounds_in_canvas(0);
        const auto card=view.frequency_card_bounds_in_canvas(0);
        check(cell.has_value()&&card.has_value(),
            "Cannot locate previously computed clickable cell and chart card");
        press(canvas,*cell,failing_message,rejections+1);
        press(frequencies,*card,failing_message,rejections+1);
    }

    // A fresh, complete click must still navigate on each surface.
    click_array_cell(view,0);
    check(view.step_index()==1&&text(view,error_id).empty()&&spec==authored,
        "A cancelled array press blocked a later valid cell click");
    check(view.go_to_step(7),"Cannot return to the completed-group frame");
    click_frequency_card(view,0);
    check(view.step_index()==2&&text(view,output_id)=="-8:1\n"&&
        text(view,error_id).empty()&&spec==authored,
        "A cancelled histogram press blocked a later valid card click");
}

void passive_gesture_exceptions_are_isolated(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    const auto authored=spec;
    HWND fail_target=nullptr;
    int exceptions=0;
    SimulationCallbacks callback{};
    callback.passive_gesture=[&](HWND target,UINT message,WPARAM,LPARAM)
            ->std::optional<LRESULT>{
        if(target==fail_target&&message==WM_LBUTTONUP){
            ++exceptions;
            throw std::runtime_error("Fallo QA del gesto del lector");
        }
        return std::nullopt;
    };
    SimulationView view(host,spec,"es",callback);resize(view,850);
    check(view.go_to_step(7),"Cannot prepare two visible calculated groups");
    const auto old_step=view.step_index();
    const auto old_output=text(view,output_id);
    const auto old_count=view.step_count();
    const auto old_array=name(GetDlgItem(view.window(),array_id));
    const std::array<int,4> targets{array_id,frequencies_id,variables_id,explanation_id};
    for(std::size_t index=0;index<targets.size();++index){
        fail_target=GetDlgItem(view.window(),targets[index]);
        check(fail_target,"Missing passive-gesture Win32 child control");
        if(targets[index]==array_id)click_array_cell(view,0);
        else if(targets[index]==frequencies_id)click_frequency_card(view,0);
        else {
            SendMessageW(fail_target,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(5,5));
            SendMessageW(fail_target,WM_LBUTTONUP,0,MAKELPARAM(5,5));
            pump();
        }
        const auto warning=text(view,error_id);
        check(exceptions==static_cast<int>(index+1)&&
            warning.find("No se pudo procesar el gesto de la simulación.")!=std::string::npos&&
            warning.find("Fallo QA del gesto del lector")!=std::string::npos&&
            view.step_index()==old_step&&view.step_count()==old_count&&
            text(view,output_id)==old_output&&
            name(GetDlgItem(view.window(),array_id))==old_array&&
            spec==authored,
            "A throwing passive reader gesture navigated or corrupted the native simulation");
        check(std::ranges::any_of(view.reading_regions(),[&](const auto& region){
            return region.target==GetDlgItem(view.window(),error_id)&&
                region.source_text==warning;
        }),"The passive-gesture failure was not present in the accessible narration");

        // A fresh interaction clears only the transient native warning.
        // The following test must start on the same applied model and frame.
        check(view.go_to_step(8)&&text(view,error_id).empty()&&
            view.go_to_step(old_step)&&text(view,output_id)==old_output,
            "A failed reader gesture prevented subsequent native navigation");
    }
    fail_target=nullptr;
    click_array_cell(view,0);
    check(view.step_index()==1&&text(view,error_id).empty()&&spec==authored,
        "A later real array-cell click failed after a throwing passive gesture");
}

void histogram_card_navigation(HWND host) {
    const auto input=fixture(SimulationViewMode::walkthrough);
    const auto authored=input;
    const auto expected=build_simulation_trace(input);
    int changes=0,layouts=0;
    SimulationCallbacks gestures{};
    gestures.changed=[&]{++changes;};
    gestures.layout_changed=[&]{++layouts;};
    // A consuming reader parent must not suppress a valid short click.
    gestures.passive_gesture=[](HWND,UINT message,WPARAM,LPARAM)->std::optional<LRESULT>{
        if(message==WM_LBUTTONDOWN||message==WM_LBUTTONUP)return LRESULT{0};
        return std::nullopt;
    };
    SimulationView view(host,input,"es",gestures);resize(view,850);
    const auto chart=GetDlgItem(view.window(),frequencies_id);
    check(!view.frequency_card_bounds_in_canvas(0)&&
        !view.frequency_card_bounds_in_canvas(1),
        "An initial walkthrough exposed a future card for clicking");
    check(view.go_to_step(7)&&view.frequency_card_bounds_in_canvas(0)&&
        view.frequency_card_bounds_in_canvas(1)&&
        !view.frequency_card_bounds_in_canvas(2),
        "A partially observed later group became clickable prematurely");
    const auto before=changes;
    click_frequency_card(view,0,true);
    click_frequency_card(view,0,false,true);
    click_frequency_card(view,0,false,false,true);
    check(view.step_index()==7&&changes==before,
        "Dragging, Ctrl+click or double-click incorrectly navigated the chart");
    SendMessageW(chart,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(1,1));
    SendMessageW(chart,WM_LBUTTONUP,0,MAKELPARAM(1,1));pump();
    check(view.step_index()==7,"Clicking outside any card changed the computed step");
    click_frequency_card(view,0);
    check(view.step_index()==expected.candidate_frames[0]&&
        text(view,output_id)=="-8:1\n"&&
        text(view,step_id)=="Paso 3 de 11"&&
        !view.frequency_card_bounds_in_canvas(1),
        "The first bar did not jump to its completed decision without future output");
    check(view.go_to_step(9),"Cannot prepare all completed histogram groups");
    click_frequency_card(view,1);
    check(view.step_index()==expected.candidate_frames[1]&&
        text(view,output_id)=="-8:1\n3:4\n"&&
        SendMessageW(GetDlgItem(view.window(),step_selector_id),CB_GETCURSEL,0,0)==
            static_cast<LRESULT>(expected.candidate_frames[1]),
        "Clicking the second bar selected a different group or stale step selector");
    check(view.go_to_step(9),"Cannot prepare filtered histogram");
    click(view,frequency_filter_id);
    check(!view.frequency_card_bounds_in_canvas(0)&&
        view.frequency_card_bounds_in_canvas(1)&&
        !view.frequency_card_bounds_in_canvas(2),
        "Filtered bar geometry reused the old visual slot as a group identity");
    click_frequency_card(view,1);
    check(view.step_index()==expected.candidate_frames[1]&&
        text(view,output_id)=="-8:1\n3:4\n"&&
        name(chart).find("Grupo 1:")==std::string::npos&&
        name(chart).find("Grupo 3:")==std::string::npos,
        "Filtered click selected visual slot zero rather than original group two");
    check(view.go_to_step(0)&&!view.frequency_card_bounds_in_canvas(1),
        "Returning to the beginning preserved a clickable future histogram");
    check(changes>=5&&layouts==changes&&input==authored,
        "Histogram exploration mutated authored data or failed to update narration");

    const auto scenario=GetDlgItem(view.window(),scenario_id);
    SendMessageW(scenario,CB_SETCURSEL,1,0);
    SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(scenario_id,CBN_SELCHANGE),
        reinterpret_cast<LPARAM>(scenario));pump();
    check(view.go_to_step(6)&&
        view.frequency_card_bounds_in_canvas(0)&&
        view.frequency_card_bounds_in_canvas(1),
        "A tie scenario failed to rebuild its clickable groups");
    click_frequency_card(view,0);
    check(view.step_index()==3&&text(view,output_id)=="4:2\n"&&
        !view.frequency_card_bounds_in_canvas(1),
        "Tie scenario kept future candidate output after choosing its first group");
    SendMessageW(scenario,CB_SETCURSEL,2,0);
    SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(scenario_id,CBN_SELCHANGE),
        reinterpret_cast<LPARAM>(scenario));pump();
    check(view.step_count()==1&&!view.frequency_card_bounds_in_canvas(0),
        "An empty scenario retained clickable histogram geometry");

    auto candidates=fixture(SimulationViewMode::candidates);
    SimulationView candidate_view(host,candidates,"es");resize(candidate_view,850);
    check(candidate_view.go_to_step(2),"Cannot prepare completed candidate groups");
    click_frequency_card(candidate_view,1);
    check(candidate_view.step_index()==1&&
        text(candidate_view,output_id)=="-8:1\n3:4\n",
        "Candidates mode did not navigate to the clicked completed group");
    check(candidate_view.go_to_step(2),"Cannot prepare a filtered candidate chart");
    click(candidate_view,frequency_filter_id);
    check(candidate_view.frequency_card_bounds_in_canvas(1)&&
        !candidate_view.frequency_card_bounds_in_canvas(0),
        "Candidate filter changed the original group-to-card mapping");
    click_frequency_card(candidate_view,1);
    check(candidate_view.step_index()==1&&
        text(candidate_view,variables_id).find("Valor examinado: 3")!=std::string::npos,
        "Candidate filter click selected a different group");

    auto summary=fixture(SimulationViewMode::summary);
    SimulationView static_view(host,summary,"es");resize(static_view,850);
    const auto initial_regions=static_view.reading_regions();
    check(static_view.frequency_card_bounds_in_canvas(0).has_value(),
        "Summary chart failed to draw the factual first group");
    click_frequency_card(static_view,0);
    const auto after_regions=static_view.reading_regions();
    check(static_view.step_index()==0&&
        after_regions.size()==initial_regions.size()&&
        std::equal(initial_regions.begin(),initial_regions.end(),after_regions.begin(),
            [](const SimulationReadingRegion& left,const SimulationReadingRegion& right){
                return left.key==right.key&&left.source_text==right.source_text;
            }),
        "A static summary reacted to a histogram click");

    // A scrollbar changes the client width and scroll offset. Use a late
    // group to ensure that both painting and clicking share that geometry.
    auto large=fixture(SimulationViewMode::walkthrough);
    large.scenarios.clear();large.editable=false;large.values.clear();
    for(std::int64_t v=0;v<64;++v)large.values.emplace_back(v);
    const auto large_trace=build_simulation_trace(large);
    SimulationView scrolled(host,large,"es");scrolled.set_text_scale(150);
    resize(scrolled,340);
    check(scrolled.go_to_step(scrolled.step_count()-1),"Cannot complete long histogram");
    const auto long_chart=GetDlgItem(scrolled.window(),frequencies_id);
    check(!scrolled.frequency_card_bounds_in_canvas(63)&&
        scrolled.frequency_card_bounds_in_canvas(0),
        "Long-chart viewport showed a distant group without scrolling");
    SendMessageW(long_chart,WM_VSCROLL,SB_BOTTOM,0);pump();
    check(scrolled.frequency_card_bounds_in_canvas(63)&&
        !scrolled.frequency_card_bounds_in_canvas(0),
        "Scrolling to the bottom did not update hit-test coordinates");
    click_frequency_card(scrolled,63);
    check(scrolled.step_index()==large_trace.candidate_frames[63]&&
        text(scrolled,output_id).find("63:1\n")!=std::string::npos,
        "Clicking a scrolled card did not land at the last decision");
    check(scrolled.go_to_step(0)&&
        !scrolled.frequency_card_bounds_in_canvas(63),
        "Returning to the start retained an off-screen future card");
}
void progressive_frequency_bars(HWND host,const std::filesystem::path& captures) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    const auto authored=spec;
    SimulationView view(host,spec,"es");resize(view,850);
    const auto bars=GetDlgItem(view.window(),frequencies_id);
    const auto heading=GetDlgItem(view.window(),frequencies_label_id);
    check(bars&&heading&&!control_shown(bars)&&!control_shown(heading),
        "The initial walkthrough revealed a not-yet-completed group");
    const auto shown_group_count=[&](const SimulationView& current)->std::string{
        for(const auto& region:current.reading_regions())
            if(region.key.find("/frequencies")!=std::string::npos)return region.source_text;
        return {};
    };
    check(shown_group_count(view).empty()&&native_text(bars).empty(),
        "The hidden chart exposed future groups to native accessibility");
    check(view.go_to_step(1)&&!control_shown(bars)&&shown_group_count(view).empty(),
        "Counting an element revealed a frequency before its group's decision");
    check(view.go_to_step(2)&&control_shown(bars)&&control_shown(heading),
        "A completed group has no visual frequency representation");
    check(!(GetWindowLongPtrW(bars,GWL_STYLE)&WS_TABSTOP)&&
        !(GetWindowLongPtrW(bars,GWL_STYLE)&WS_VSCROLL),
        "A one-group chart should not consume an extra keyboard tab stop");
    const auto first=name(bars);
    check(text(view,frequencies_label_id).find("escala máxima visible 1")!=std::string::npos,
        "The chart did not identify the frequency scale currently known");
    check(first.find("Frecuencias de 1 grupo terminado")!=std::string::npos&&
        first.find("Grupo 1: -8, frecuencia 1, candidato al máximo actual")!=std::string::npos&&
        first.find("Grupo 2:")==std::string::npos&&
        shown_group_count(view)==first,
        "The first bar does not describe precisely the completed groups");
    wchar_t type[96]{};GetClassNameW(bars,type,96);
    check(std::wstring_view(type)==L"LearnGameAndEngineDev.SimulationFrequencies",
        "Frequency bars are not drawn by their native Win32 control");
    check(view.go_to_step(5)&&
        name(bars).find("Frecuencias de 1 grupo terminado")!=std::string::npos&&
        name(bars).find("Grupo 1: -8, frecuencia 1")!=std::string::npos&&
        name(bars).find("Grupo 2:")==std::string::npos&&
        name(bars).find("grupo de la decisión actual")==std::string::npos,
        "Counting the next group exposed its frequency or kept a stale decision marker");
    check(view.go_to_step(7),"Could not complete the second group");
    const auto second=name(bars);
    check(text(view,frequencies_label_id).find("escala máxima visible 4")!=std::string::npos,
        "Discovering a higher frequency did not change the chart's declared scale");
    check(second.find("Frecuencias de 2 grupos terminados")!=std::string::npos&&
        second.find("Grupo 1: -8, frecuencia 1")!=std::string::npos&&
        second.find("Grupo 2: 3, frecuencia 4, candidato al máximo actual")!=std::string::npos&&
        second.find("Grupo 3:")==std::string::npos,
        "The second group's bars did not update after its maximum decision");
    check(view.go_to_step(8)&&
        name(bars).find("Frecuencias de 2 grupos terminados")!=std::string::npos&&
        name(bars).find("Grupo 2: 3, frecuencia 4")!=std::string::npos&&
        name(bars).find("Grupo 3:")==std::string::npos&&
        name(bars).find("grupo de la decisión actual")==std::string::npos,
        "Starting the last group revealed its future frequency or a stale decision marker");
    check(view.go_to_step(9),"Could not complete the final group");
    const auto third=name(bars);
    check(third.find("Frecuencias de 3 grupos terminados")!=std::string::npos&&
        third.find("Grupo 3: 10, frecuencia 1")!=std::string::npos&&
        third.find("Grupo 3: 10, frecuencia 1, candidato")==std::string::npos&&
        third.find("Grupo 2: 3, frecuencia 4, candidato al máximo actual")!=std::string::npos,
        "The chart marked a losing group as a candidate");
    view.set_text_scale(150);resize(view,340);bounds(view,"frequency chart at 150 percent");
    RECT native{};GetClientRect(bars,&native);
    check(native.right>200&&native.bottom>250,
        "Frequency chart did not wrap bars at the narrower reader width");
    if(!captures.empty())capture(view.window(),captures/"frequencies-narrow-150.bmp");
    check(view.go_to_step(0)&&!control_shown(bars)&&shown_group_count(view).empty(),
        "Returning to initial step retained future histogram bars");
    check(view.go_to_step(view.step_count()-1)&&
        name(bars).find("Frecuencias de 3 grupos terminados")!=std::string::npos&&
        name(bars).find("Grupo 3: 10, frecuencia 1")!=std::string::npos&&
        name(bars).find("grupo de la decisión actual")==std::string::npos&&
        spec==authored,
        "Terminal walkthrough lost completed groups or retained a fictitious current decision");

    const auto scenario=GetDlgItem(view.window(),scenario_id);
    SendMessageW(scenario,CB_SETCURSEL,1,0);
    SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(scenario_id,CBN_SELCHANGE),
        reinterpret_cast<LPARAM>(scenario));pump();
    check(!control_shown(bars)&&shown_group_count(view).empty()&&view.step_index()==0,
        "Changing scenario leaked prior frequencies or retained the old frame");
    check(view.go_to_step(3)&&name(bars).find("Frecuencias de 1 grupo terminado")!=std::string::npos&&
        name(bars).find("Grupo 1: 4, frecuencia 2")!=std::string::npos,
        "The tie scenario did not compute its first completed group");
    check(view.go_to_step(6),"The tie scenario cannot reach the second completed group");
    const auto tie=name(bars);
    check(tie.find("Frecuencias de 2 grupos terminados")!=std::string::npos&&
        tie.find("Grupo 1: 4, frecuencia 2, candidato al máximo actual")!=std::string::npos&&
        tie.find("Grupo 2: 9, frecuencia 2, candidato al máximo actual")!=std::string::npos,
        "Equal-frequency groups did not remain simultaneous candidate bars");

    SendMessageW(scenario,CB_SETCURSEL,2,0);
    SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(scenario_id,CBN_SELCHANGE),
        reinterpret_cast<LPARAM>(scenario));pump();
    check(view.step_count()==1&&!control_shown(bars)&&
        native_text(bars).empty()&&shown_group_count(view).empty()&&
        !(GetWindowLongPtrW(bars,GWL_STYLE)&WS_TABSTOP),
        "The empty scenario retained a stale histogram, navigation or narration");

    for(const auto mode:{SimulationViewMode::array,SimulationViewMode::groups}) {
        auto other=fixture(mode);
        SimulationView static_view(host,other,"es");resize(static_view,850);
        const auto static_bars=GetDlgItem(static_view.window(),frequencies_id);
        check(static_bars&&!control_shown(static_bars)&&
            shown_group_count(static_view).empty(),
            "An array-only or group-selector mode exposed unrelated histogram bars");
    }
    {
        auto candidates=fixture(SimulationViewMode::candidates);
        SimulationView visit(host,candidates,"es");resize(visit,850);
        const auto candidate_bars=GetDlgItem(visit.window(),frequencies_id);
        check(control_shown(candidate_bars)&&
            name(candidate_bars).find("Frecuencias de 1 grupo terminado")!=std::string::npos,
            "Candidates mode cannot visualize its first completed group");
        check(visit.go_to_step(1)&&
            name(candidate_bars).find("Frecuencias de 2 grupos terminados")!=std::string::npos&&
            name(candidate_bars).find("Grupo 3:")==std::string::npos,
            "Candidates mode revealed the future third group");
    }
    {
        auto summary=fixture(SimulationViewMode::summary);
        SimulationView final(host,summary,"es");resize(final,850);
        const auto all=GetDlgItem(final.window(),frequencies_id);
        check(control_shown(all)&&name(all).find("Frecuencias de 3 grupos terminados")!=std::string::npos,
            "Summary does not show all verified groups");
        auto texts=fixture(SimulationViewMode::summary);
        texts.text_values=true;texts.scenarios.clear();
        texts.values={std::string(""),std::string(" "),std::string(" ")};
        SimulationView quoted(host,texts,"es");resize(quoted,850);
        const auto text_bars=GetDlgItem(quoted.window(),frequencies_id);
        check(name(text_bars).find("Grupo 1: \"\" (cadena vacía), frecuencia 1")!=std::string::npos&&
            name(text_bars).find("Grupo 2: \" \" (1 espacio), frecuencia 2, candidato al máximo actual")!=std::string::npos,
            "The chart lost meaningful spaces or empty string group identities");
    }
    {
        auto many=fixture(SimulationViewMode::summary);many.scenarios.clear();
        many.values.clear();
        for(int value=0;value<64;++value)many.values.emplace_back(static_cast<std::int64_t>(value));
        SimulationView scaled(host,many,"es");scaled.set_text_scale(150);
        resize(scaled,340);bounds(scaled,"64 groups in responsive histogram");
        const auto all=GetDlgItem(scaled.window(),frequencies_id);
        RECT size{};GetClientRect(all,&size);
        const auto dpi=static_cast<int>(GetDpiForWindow(all));
        const auto limit=MulDiv(MulDiv(440,dpi,96),150,100);
        SCROLLINFO initial{sizeof(initial),SIF_ALL};
        check(size.bottom>0&&size.bottom<=limit,
            "The 64-group histogram exceeds its bounded viewport");
        check((GetWindowLongPtrW(all,GWL_STYLE)&WS_VSCROLL)!=0,
            "The 64-group histogram has no native vertical scrollbar");
        check((GetWindowLongPtrW(all,GWL_STYLE)&WS_TABSTOP)!=0,
            "The 64-group histogram is not keyboard-reachable");
        check(GetScrollInfo(all,SB_VERT,&initial)!=FALSE,
            "The 64-group histogram has no native scroll information");
        if(initial.nPos!=0)
            throw std::runtime_error("The first real histogram layout lost its origin: "+
                std::to_string(initial.nPos));
        check(initial.nMax+1>static_cast<int>(initial.nPage),
            "The 64-group histogram does not expose an overflowing scroll range");
        check(name(all).find("Grupo 64: 63, frecuencia 1")!=std::string::npos,
            "The 64-group histogram lost its final accessible group");
        const auto authored=scaled.reading_regions();
        SendMessageW(all,WM_VSCROLL,SB_BOTTOM,0);pump();
        SCROLLINFO bottom{sizeof(bottom),SIF_ALL};
        GetScrollInfo(all,SB_VERT,&bottom);
        check(bottom.nPos>0&&bottom.nPos==bottom.nMax-static_cast<int>(bottom.nPage)+1&&
            scaled.reading_regions().size()==authored.size(),
            "Dragging to the final histogram groups changed narration or stopped early");
        SendMessageW(all,WM_KEYDOWN,VK_HOME,1);pump();
        SCROLLINFO top{sizeof(top),SIF_ALL};
        GetScrollInfo(all,SB_VERT,&top);
        check(top.nPos==0,"Home did not return to the start of the histogram");
        SendMessageW(all,WM_KEYDOWN,VK_NEXT,1);pump();
        SCROLLINFO paged{sizeof(paged),SIF_ALL};
        GetScrollInfo(all,SB_VERT,&paged);
        check(paged.nPos>0&&paged.nPos<bottom.nPos,
            "PageDown did not move within the histogram without changing steps");
        SendMessageW(all,WM_KEYDOWN,VK_END,1);pump();
        SCROLLINFO ended{sizeof(ended),SIF_ALL};
        GetScrollInfo(all,SB_VERT,&ended);
        check(ended.nPos==bottom.nPos&&
            name(all).find("Grupo 64: 63, frecuencia 1")!=std::string::npos,
            "End did not reach the final group or changed the accessible values");
        SendMessageW(all,WM_MOUSEWHEEL,MAKEWPARAM(0,static_cast<WORD>(WHEEL_DELTA)),0);pump();
        SCROLLINFO wheeled{sizeof(wheeled),SIF_ALL};
        GetScrollInfo(all,SB_VERT,&wheeled);
        check(wheeled.nPos<ended.nPos,
            "Mouse wheel did not scroll the chart within its own viewport");
        SendMessageW(all,WM_KEYDOWN,VK_HOME,1);pump();
        SCROLLINFO zero{sizeof(zero),SIF_POS};
        GetScrollInfo(all,SB_VERT,&zero);
        check(zero.nPos==0,"The histogram did not restore its original scroll origin");
        check(scaled.step_index()==0,"Scrolling histogram cards modified the summary state");
    }
}

void histogram_follows_new_groups_only_at_end(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    spec.values.clear();spec.scenarios.clear();
    for(std::int64_t value=0;value<64;++value)spec.values.emplace_back(value);
    const auto authored=spec;
    SimulationView view(host,spec,"es");resize(view,340);
    const auto chart=GetDlgItem(view.window(),frequencies_id);
    check(chart,"Missing histogram for progressive auto-follow");
    const auto scroll=[&]{
        SCROLLINFO state{sizeof(state),SIF_RANGE|SIF_PAGE|SIF_POS};
        check(GetScrollInfo(chart,SB_VERT,&state)!=FALSE&&state.nPage>0,
            "The histogram exposes no native scroll page");
        return state;
    };
    const auto bottom=[&](const SCROLLINFO& state){
        return std::max(state.nMin,state.nMax-
            std::max(0,static_cast<int>(state.nPage)-1));
    };
    // Each unique value has a start and a completed decision, so decision
    // group n occurs at computed frame 2*n. No future bars are shown.
    for(std::size_t group=1;group<=10;++group){
        check(view.go_to_step(2*group),"Cannot advance to the next completed group");
        const auto current=scroll();
        check(current.nPos==bottom(current)&&
            name(chart).find("Frecuencias de "+std::to_string(group)+
                (group==1?" grupo terminado":" grupos terminados"))!=std::string::npos,
            "The newly completed histogram bar did not stay in view");
    }
    const auto full=scroll();
    check(bottom(full)>0&&full.nPos==bottom(full)&&
        (GetWindowLongPtrW(chart,GWL_STYLE)&WS_VSCROLL)!=0,
        "The ten-group histogram has no bounded native viewport");

    // Do not snatch control from a student intentionally studying earlier
    // groups while the model advances to a newer completed decision.
    SendMessageW(chart,WM_VSCROLL,MAKEWPARAM(SB_TOP,0),0);
    check(scroll().nPos==0,"Cannot position the chart at its first row");
    check(view.go_to_step(22),"Cannot finish group eleven");
    check(scroll().nPos==0&&
        name(chart).find("Grupo 11: 10, frecuencia 1")!=std::string::npos,
        "A new group displaced a student studying the first bars");

    SendMessageW(chart,WM_VSCROLL,MAKEWPARAM(SB_BOTTOM,0),0);
    const auto reopened=scroll();
    check(reopened.nPos==bottom(reopened)&&reopened.nPos>0,
        "Cannot resume auto-follow from the final histogram row");
    check(view.go_to_step(24),"Cannot finish group twelve");
    const auto followed=scroll();
    // Another card can share the existing final row. Follow the end and
    // expose that card even when no additional scroll distance is needed.
    check(followed.nPos==bottom(followed)&&followed.nPos>=reopened.nPos&&
        view.frequency_card_bounds_in_canvas(11).has_value(),
        "A new bar remained hidden after the student returned to the end");
    check(view.go_to_step(2),"Cannot return to a previously calculated group");
    const auto previous=scroll();
    check(previous.nPos==0&&
        name(chart).find("Grupo 2:")==std::string::npos&&
        spec==authored,
        "Returning to an earlier model step retained future histogram bars");
}


void histogram_reflow_retains_visible_group(HWND host) {
    auto spec=fixture(SimulationViewMode::summary);
    spec.values.clear();spec.scenarios.clear();
    for(std::int64_t i=0;i<64;++i)spec.values.emplace_back(i);
    const auto source=spec;
    SimulationView view(host,spec,"es");resize(view,340);
    const auto chart=GetDlgItem(view.window(),frequencies_id);
    check(chart,"Missing histogram for reading reflow");
    const auto state=[&]{
        SCROLLINFO value{sizeof(value),SIF_RANGE|SIF_PAGE|SIF_POS};
        check(GetScrollInfo(chart,SB_VERT,&value)&&value.nPage>0,
            "Cannot inspect histogram scroll during reflow");
        return value;
    };
    const auto end=[&](const SCROLLINFO& value){
        return std::max(value.nMin,value.nMax-
            std::max(0,static_cast<int>(value.nPage)-1));
    };
    check(end(state())>0,"The 64-group chart must have internal overflow");
    // At the absolute origin, reflow must not create a fractional row offset.
    check(state().nPos==0&&view.frequency_card_bounds_in_canvas(0),
        "The initial chart did not start at its exact origin");
    view.set_text_scale(150);resize(view,340);
    check(state().nPos==0&&view.frequency_card_bounds_in_canvas(0),
        "Zooming a chart at the top introduced an unintended scroll offset");
    resize(view,680);
    check(state().nPos==0&&view.frequency_card_bounds_in_canvas(0),
        "Changing histogram columns at the top moved the scroll origin");
    resize(view,340);
    view.set_text_scale(100);resize(view,340);
    check(state().nPos==0&&view.frequency_card_bounds_in_canvas(0)&&spec==source,
        "Restoring the original geometry moved the chart away from its origin");
    for(int row=0;row<25;++row)
        SendMessageW(chart,WM_VSCROLL,MAKEWPARAM(SB_LINEDOWN,0),0);
    const auto middle=state();
    check(middle.nPos>0&&middle.nPos<end(middle),
        "Cannot prepare a mid-chart reading position");
    std::size_t tracked=64;
    for(std::size_t group=0;group<64;++group)
        if(view.frequency_card_bounds_in_canvas(group)){tracked=group;break;}
    check(tracked>0&&tracked<60,
        "Cannot identify a previously visible histogram group");
    const auto before_name=name(chart);
    const auto nearby=[&](int zoom,const char* reason){
        const auto frame=view.frequency_card_bounds_in_canvas(tracked);
        const auto dpi=static_cast<int>(GetDpiForWindow(chart));
        int row_height=0;
        for(std::size_t group=0;group<64;++group)
            if(const auto bounds=view.frequency_card_bounds_in_canvas(group))
                row_height=std::max(row_height,static_cast<int>(bounds->bottom-bounds->top));
        row_height+=MulDiv(MulDiv(8,dpi,96),zoom,100);
        check(frame.has_value()&&frame->top<=row_height&&
            name(chart)==before_name&&spec==source,reason);
    };
    view.set_text_scale(150);resize(view,340);
    nearby(150,"Zoom moved the currently viewed histogram group offscreen");
    resize(view,680);
    nearby(150,"Changing histogram columns lost the visible group");
    SendMessageW(view.window(),WM_DPICHANGED_AFTERPARENT,0,0);pump(host);
    resize(view,680);
    nearby(150,"DPI rebase moved the histogram to another group");
    resize(view,340);
    nearby(150,"Narrowing the histogram again lost the prior group");
    view.set_text_scale(100);resize(view,340);
    nearby(100,"Restoring the scale did not retain the group being studied");

    // At the end, the student's anchor is the last row rather than a
    // particular middle group; keep it visible as the row count changes.
    SendMessageW(chart,WM_VSCROLL,MAKEWPARAM(SB_BOTTOM,0),0);
    check(state().nPos==end(state()),"Cannot reach histogram end");
    view.set_text_scale(150);resize(view,340);
    check(state().nPos==end(state())&&spec==source,
        "Zooming at the histogram end left the last cards hidden");
    resize(view,680);
    check(state().nPos==end(state())&&spec==source,
        "Widening the histogram after a bottom scroll lost its end");
}



void histogram_first_overflow_does_not_jump_to_last_group(HWND host) {
    auto spec=fixture(SimulationViewMode::summary);
    spec.values.clear();spec.scenarios.clear();spec.editable=false;
    for(std::int64_t value=0;value<9;++value)spec.values.emplace_back(value);
    const auto authored=spec;
    SimulationView view(host,spec,"es");
    // Keep both geometries independent of the test monitor's actual DPI.
    const auto dpi=static_cast<int>(GetDpiForWindow(view.window()));
    const int wide=MulDiv(1180,dpi,96),narrow=MulDiv(340,dpi,96);
    resize(view,wide);
    const auto chart=GetDlgItem(view.window(),frequencies_id);
    check(chart,"The compact histogram is missing");
    const auto scroll=[&]{
        SCROLLINFO state{sizeof(state),SIF_RANGE|SIF_PAGE|SIF_POS};
        check(GetScrollInfo(chart,SB_VERT,&state)&&state.nPage>0,
            "Cannot inspect the native histogram scroll range");
        return state;
    };
    const auto full=scroll();
    check(full.nMax-full.nMin+1<=static_cast<int>(full.nPage)&&
        full.nPos==0&&view.frequency_card_bounds_in_canvas(0)&&
        view.frequency_card_bounds_in_canvas(8),
        "The wide nine-group histogram must fit without internal scrolling");

    // Origin and end are both zero while everything fits. Widening the range
    // must not reinterpret that position as an intentional SB_BOTTOM.
    resize(view,narrow);
    const auto overflow=scroll();
    check(overflow.nMax-overflow.nMin+1>static_cast<int>(overflow.nPage)&&
        overflow.nPos==0&&view.frequency_card_bounds_in_canvas(0)&&
        !view.frequency_card_bounds_in_canvas(8)&&spec==authored,
        "The first histogram overflow skipped directly to its last groups");

    // Return through a fully fitting view, then narrow it again. A bottom
    // scroll from an earlier layout must not leak through the no-overflow
    // transition and move the learner away from the first row.
    SendMessageW(chart,WM_VSCROLL,MAKEWPARAM(SB_BOTTOM,0),0);
    const auto at_end=scroll();
    check(at_end.nPos>0&&view.frequency_card_bounds_in_canvas(8),
        "Cannot reach the real end of the narrow histogram");
    resize(view,wide);
    const auto fitted_again=scroll();
    check(fitted_again.nPos==0&&
        fitted_again.nMax-fitted_again.nMin+1<=
            static_cast<int>(fitted_again.nPage),
        "The wide histogram retained a phantom scrollbar");
    resize(view,narrow);
    const auto narrowed_again=scroll();
    check(narrowed_again.nPos==0&&view.frequency_card_bounds_in_canvas(0)&&
        !view.frequency_card_bounds_in_canvas(8)&&spec==authored,
        "Reflow to a narrow histogram reused an obsolete bottom anchor");

    // A genuine scrollable bottom does carry through a new reader zoom.
    SendMessageW(chart,WM_VSCROLL,MAKEWPARAM(SB_BOTTOM,0),0);
    view.set_text_scale(150);resize(view,narrow);
    const auto zoomed=scroll();
    const auto final_row=std::max(zoomed.nMin,zoomed.nMax-
        std::max(0,static_cast<int>(zoomed.nPage)-1));
    check(zoomed.nPos==final_row&&view.frequency_card_bounds_in_canvas(8)&&
        spec==authored,
        "An explicitly chosen last row stopped following the end on reader zoom");
}

void explicit_decision_jumps_reveal_histogram_bar(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    spec.values.clear();spec.scenarios.clear();spec.editable=false;
    for(std::int64_t value=0;value<64;++value)spec.values.emplace_back(value);
    const auto authored=spec;
    SimulationView view(host,spec,"es");
    view.set_text_scale(150);resize(view,340);
    const auto chart=GetDlgItem(view.window(),frequencies_id);
    const auto selector=GetDlgItem(view.window(),step_selector_id);
    check(chart&&selector,"Missing Win32 controls for direct decision navigation");
    const auto pick=[&](std::size_t step){
        check(SendMessageW(selector,CB_SETCURSEL,
            static_cast<WPARAM>(step),0)!=CB_ERR,
            "The step selector cannot reach the requested decision");
        SendMessageW(view.window(),WM_COMMAND,
            MAKEWPARAM(step_selector_id,CBN_SELCHANGE),
            reinterpret_cast<LPARAM>(selector));pump();
        check(view.step_index()==step,
            "Direct step selection did not update the computed model");
    };
    check(!view.frequency_card_bounds_in_canvas(0),
        "The initial state exposed a future histogram card");
    // A direct jump skips fifty complete groups. The group being examined
    // must be reachable on screen without the user manually scrolling down.
    pick(102);
    check(view.frequency_card_bounds_in_canvas(50).has_value()&&
        !view.frequency_card_bounds_in_canvas(0).has_value()&&
        !view.frequency_card_bounds_in_canvas(51).has_value()&&
        text(view,output_id).ends_with("50:1\n"),
        "A direct step jump left the selected group offscreen or leaked future data");
    click(view,next_decision_id);
    check(view.step_index()==104&&
        view.frequency_card_bounds_in_canvas(51).has_value()&&
        !view.frequency_card_bounds_in_canvas(52).has_value(),
        "Next decision failed to reveal its actual group");
    SendMessageW(chart,WM_VSCROLL,MAKEWPARAM(SB_TOP,0),0);
    check(view.frequency_card_bounds_in_canvas(0).has_value()&&
        !view.frequency_card_bounds_in_canvas(51).has_value(),
        "Cannot inspect the first bars before testing explicit vs sequential moves");
    click(view,previous_id);
    click(view,next_id);
    check(view.step_index()==104&&
        !view.frequency_card_bounds_in_canvas(51).has_value()&&
        view.frequency_card_bounds_in_canvas(0).has_value(),
        "Sequential navigation unexpectedly stole a manually selected scroll position");
    // Choosing the currently selected decision through the drop-down is an
    // explicit reveal command even if it changes no model state.
    pick(104);
    check(view.frequency_card_bounds_in_canvas(51).has_value()&&
        !view.frequency_card_bounds_in_canvas(0).has_value(),
        "Re-selecting the current decision did not reveal its histogram card");
    SendMessageW(chart,WM_VSCROLL,MAKEWPARAM(SB_TOP,0),0);
    click(view,previous_decision_id);
    check(view.step_index()==102&&
        view.frequency_card_bounds_in_canvas(50).has_value(),
        "Previous decision did not reveal the chosen group");
    pick(2);
    check(view.step_index()==2&&
        view.frequency_card_bounds_in_canvas(0).has_value()&&
        !view.frequency_card_bounds_in_canvas(1).has_value()&&
        spec==authored,
        "Returning to an early decision retained future bars or changed authored data");

    auto candidates=fixture(SimulationViewMode::candidates);
    candidates.values=spec.values;candidates.scenarios.clear();candidates.editable=false;
    SimulationView candidate_view(host,candidates,"es");
    candidate_view.set_text_scale(150);resize(candidate_view,340);
    const auto candidate_selector=GetDlgItem(candidate_view.window(),step_selector_id);
    check(candidate_selector&&SendMessageW(candidate_selector,CB_SETCURSEL,58,0)!=CB_ERR,
        "Cannot select a distant completed group in candidates view");
    SendMessageW(candidate_view.window(),WM_COMMAND,
        MAKEWPARAM(step_selector_id,CBN_SELCHANGE),
        reinterpret_cast<LPARAM>(candidate_selector));pump();
    check(candidate_view.step_index()==58&&
        candidate_view.frequency_card_bounds_in_canvas(58).has_value()&&
        !candidate_view.frequency_card_bounds_in_canvas(59).has_value(),
        "Candidates mode did not reveal the directly selected group or disclosed a future one");

    // A filtered candidate chart is not permitted to reveal a losing
    // current group by bypassing its computed maximum. Navigation changes
    // the decision, not the explicitly chosen histogram filter.
    auto filtered_spec=fixture(SimulationViewMode::candidates);
    filtered_spec.values=numbers({0,0});
    filtered_spec.scenarios.clear();filtered_spec.editable=false;
    for(std::int64_t value=1;value<=62;++value)
        filtered_spec.values.emplace_back(value);
    SimulationView filtered(host,filtered_spec,"es");
    filtered.set_text_scale(150);resize(filtered,340);
    const auto filtered_selector=GetDlgItem(filtered.window(),step_selector_id);
    check(filtered_selector&&SendMessageW(filtered_selector,CB_SETCURSEL,1,0)!=CB_ERR,
        "Cannot expose the first losing group");
    SendMessageW(filtered.window(),WM_COMMAND,
        MAKEWPARAM(step_selector_id,CBN_SELCHANGE),
        reinterpret_cast<LPARAM>(filtered_selector));pump();
    click(filtered,frequency_filter_id);
    check(filtered.frequency_card_bounds_in_canvas(0).has_value()&&
        !filtered.frequency_card_bounds_in_canvas(1).has_value(),
        "The candidate filter did not hide the losing group");
    check(SendMessageW(filtered_selector,CB_SETCURSEL,40,0)!=CB_ERR,
        "Cannot choose a distant losing group under the candidate filter");
    SendMessageW(filtered.window(),WM_COMMAND,
        MAKEWPARAM(step_selector_id,CBN_SELCHANGE),
        reinterpret_cast<LPARAM>(filtered_selector));pump();
    check(filtered.step_index()==40&&
        filtered.frequency_card_bounds_in_canvas(0).has_value()&&
        !filtered.frequency_card_bounds_in_canvas(40).has_value()&&
        name(GetDlgItem(filtered.window(),frequencies_id)).find("Grupo 41:")==std::string::npos,
        "Direct navigation leaked a losing bar through the active candidate filter");
}

void candidate_filter_rejects_native_and_observer_failures(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    const auto authored=spec;
    bool throw_on_notify=false;
    int notifications=0;
    SimulationCallbacks callbacks{};
    callbacks.changed=[&]{
        ++notifications;
        if(throw_on_notify){
            throw_on_notify=false;
            throw std::runtime_error("Fallo QA de aviso del filtro");
        }
    };
    SimulationView view(host,spec,"es",callbacks);resize(view,850);
    check(view.go_to_step(7),"Cannot prepare two completed frequency bars");
    const auto filter=GetDlgItem(view.window(),frequency_filter_id);
    const auto bars=GetDlgItem(view.window(),frequencies_id);
    const auto output=GetDlgItem(view.window(),output_id);
    check(filter&&bars&&output&&control_shown(filter),
        "The computed candidate-frequency filter is not available");
    const auto all_name=name(bars),initial_output=text(view,output_id);
    const auto key=[&]{
        for(const auto& region:view.reading_regions())
            if(region.key.find("/frequencies/")!=std::string::npos)return region.key;
        return std::string{};
    };
    const auto all_key=key();
    check(all_key.find("/frequencies/all")!=std::string::npos&&
        native_text(filter)=="Mostrar solo candidatos",
        "The initial group-comparison mode has an invalid identity");
    const CHARRANGE selected{0,4};
    SendMessageW(output,EM_EXSETSEL,0,reinterpret_cast<LPARAM>(&selected));
    int failures_left=1;
    const auto reject_zoom=[](HWND child,UINT message,WPARAM wp,LPARAM lp,
            UINT_PTR,DWORD_PTR raw)->LRESULT{
        auto& remaining=*reinterpret_cast<int*>(raw);
        if(message==EM_SETZOOM&&remaining>0){--remaining;return FALSE;}
        return DefSubclassProc(child,message,wp,lp);
    };
    constexpr UINT_PTR hook_id=0x5349464c;
    check(SetWindowSubclass(output,reject_zoom,hook_id,
        reinterpret_cast<DWORD_PTR>(&failures_left))!=FALSE,
        "Cannot intercept a late native frequency-filter zoom");
    struct Unhook {
        HWND child;SUBCLASSPROC callback;UINT_PTR id;
        ~Unhook(){if(IsWindow(child))RemoveWindowSubclass(child,callback,id);}
    } guard{output,reject_zoom,hook_id};
    click(view,frequency_filter_id);
    const auto failure=text(view,error_id);
    CHARRANGE retained{};
    SendMessageW(output,EM_EXGETSEL,0,reinterpret_cast<LPARAM>(&retained));
    check(failures_left==0&&view.step_index()==7&&
        text(view,output_id)==initial_output&&name(bars)==all_name&&
        key()==all_key&&native_text(filter)=="Mostrar solo candidatos"&&
        retained.cpMin==selected.cpMin&&retained.cpMax==selected.cpMax&&
        failure.find("No se pudo cambiar el filtro de frecuencias.")!=std::string::npos&&
        failure.find("RichEdit rechazó la escala de la salida.")!=std::string::npos&&
        spec==authored,
        "A rejected frequency-filter presentation changed the mode or its reading");
    check(std::ranges::any_of(view.reading_regions(),[&](const auto& region){
        return region.target==GetDlgItem(view.window(),error_id)&&
            region.source_text==failure;
    }),"The filter's native error was not available to narration");

    click(view,frequency_filter_id);
    const auto candidates_key=key();
    check(view.step_index()==7&&text(view,error_id).empty()&&
        candidates_key.find("/frequencies/candidates")!=std::string::npos&&
        native_text(filter)=="Mostrar todos los grupos"&&
        name(bars).find("Frecuencias de 1 grupo candidato entre 2 grupos terminados")!=std::string::npos&&
        text(view,output_id)==initial_output&&spec==authored,
        "The filter did not recover after a late native rejection");

    // A callback failure happens after the filter and accessible view have
    // committed. It must not be reported as a rejected filter operation.
    throw_on_notify=true;
    click(view,frequency_filter_id);
    const auto notice=text(view,error_id);
    check(!throw_on_notify&&notifications>=3&&view.step_index()==7&&
        key()==all_key&&name(bars)==all_name&&
        native_text(filter)=="Mostrar solo candidatos"&&
        text(view,output_id)==initial_output&&
        notice.find("Filtro actualizado; falló la notificación del cambio.")!=std::string::npos&&
        notice.find("Fallo QA de aviso del filtro")!=std::string::npos&&
        notice.find("No se pudo cambiar el filtro de frecuencias.")==std::string::npos&&
        spec==authored,
        "A throwing observer rolled back an already accepted frequency filter");
    check(std::ranges::any_of(view.reading_regions(),[&](const auto& region){
        return region.target==GetDlgItem(view.window(),error_id)&&
            region.source_text==notice;
    }),"The committed filter notification warning was not narratable");

    click(view,frequency_filter_id);
    check(text(view,error_id).empty()&&key()==candidates_key&&
        native_text(filter)=="Mostrar todos los grupos"&&spec==authored,
        "The valid filter retry retained the callback warning or wrong mode");
}

void candidate_frequency_filter(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    const auto authored=spec;
    SimulationView view(host,spec,"es");resize(view,850);
    const auto bars=GetDlgItem(view.window(),frequencies_id);
    const auto filter=GetDlgItem(view.window(),frequency_filter_id);
    check(bars&&filter&&!control_shown(filter),
        "The filter is visible before any completed groups exist");
    check(view.go_to_step(2)&&!control_shown(filter),
        "A one-group chart presented a redundant candidate filter");
    check(view.go_to_step(7),"Cannot reach the second completed group");
    const auto original=name(bars);
    check(control_shown(filter)&&native_text(filter)=="Mostrar solo candidatos"&&
        original.find("Frecuencias de 2 grupos terminados")!=std::string::npos,
        "A completed losing group should allow comparing all bars with the leaders");
    const auto reading=[&](const SimulationView& current)->std::string{
        for(const auto& region:current.reading_regions())
            if(region.key.find("/frequencies")!=std::string::npos)return region.source_text;
        return {};
    };
    const auto reading_key=[&](const SimulationView& current)->std::string{
        for(const auto& region:current.reading_regions())
            if(region.key.find("/frequencies/")!=std::string::npos)return region.key;
        return {};
    };
    const auto original_key=reading_key(view);
    check(original_key.find("/frequencies/all")!=std::string::npos,
        "Full-histogram narration has no explicit mode identity");
    const auto output=text(view,output_id);
    const auto step=view.step_index();
    click(view,frequency_filter_id);
    const auto only=name(bars);
    const auto candidate_key=reading_key(view);
    check(candidate_key.find("/frequencies/candidates")!=std::string::npos&&
        candidate_key!=original_key,
        "Filtering the same model step reused the full-histogram narration identity");
    check(view.step_index()==step&&text(view,output_id)==output&&
        native_text(filter)=="Mostrar todos los grupos"&&
        only.find("Frecuencias de 1 grupo candidato entre 2 grupos terminados")!=std::string::npos&&
        only.find("Grupo 1:")==std::string::npos&&
        only.find("Grupo 2: 3, frecuencia 4, candidato al máximo actual")!=std::string::npos&&
        only.find("Grupo 3:")==std::string::npos&&reading(view)==only,
        "Filtering candidates showed a losing/future group or changed the trace state");
    click(view,frequency_filter_id);
    check(name(bars)==original&&native_text(filter)=="Mostrar solo candidatos"&&
        view.step_index()==step&&text(view,output_id)==output&&
        reading_key(view)==original_key,
        "Showing all groups did not restore the same computed bars and reading identity");

    check(view.go_to_step(9),"Cannot complete the third group");
    click(view,frequency_filter_id);
    const auto third=name(bars);
    check(reading_key(view).find("/frequencies/candidates")!=std::string::npos&&
        reading_key(view)!=candidate_key,
        "Candidate mode at a new step reused the previous step's narration identity");
    check(third.find("Frecuencias de 1 grupo candidato entre 3 grupos terminados")!=std::string::npos&&
        third.find("Grupo 1:")==std::string::npos&&
        third.find("Grupo 2: 3, frecuencia 4")!=std::string::npos&&
        third.find("Grupo 3:")==std::string::npos,
        "Candidate-only mode did not account for the last completed losing group");
    check(view.go_to_step(0)&&!control_shown(bars)&&reading(view).empty()&&
        view.step_index()==0,"Returning to the beginning leaked future candidate bars");
    check(view.go_to_step(2)&&name(bars).find("Grupo 2:")==std::string::npos,
        "Returning to an earlier decision leaked a later candidate");
    click(view,frequency_filter_id);
    check(native_text(filter)=="Mostrar solo candidatos",
        "The filter could not be disabled after navigating backwards");
    const auto selector=GetDlgItem(view.window(),scenario_id);
    SendMessageW(selector,CB_SETCURSEL,1,0);
    SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(scenario_id,CBN_SELCHANGE),
        reinterpret_cast<LPARAM>(selector));pump();
    check(view.step_index()==0&&!control_shown(filter),
        "Changing the scenario did not reset the candidate filter");
    check(view.go_to_step(6),"Cannot reach the tie decision");
    const auto tie=name(bars);
    check(tie.find("Grupo 1: 4, frecuencia 2, candidato al máximo actual")!=std::string::npos&&
        tie.find("Grupo 2: 9, frecuencia 2, candidato al máximo actual")!=std::string::npos&&
        !control_shown(filter),
        "A tie incorrectly hid a candidate or offered an ineffective filter");

    SendMessageW(selector,CB_SETCURSEL,2,0);
    SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(scenario_id,CBN_SELCHANGE),
        reinterpret_cast<LPARAM>(selector));pump();
    check(!control_shown(filter)&&!control_shown(bars)&&reading(view).empty(),
        "An empty scenario retained a previous candidate filter");
    check(spec==authored,"Exploring frequency filters mutated authored lesson data");

    auto summary=fixture(SimulationViewMode::summary);
    SimulationView final(host,summary,"es");resize(final,850);
    const auto summary_bars=GetDlgItem(final.window(),frequencies_id);
    const auto summary_filter=GetDlgItem(final.window(),frequency_filter_id);
    check(control_shown(summary_filter),"Summary with losing groups has no candidate filter");
    const auto summary_full_key=reading_key(final);
    click(final,frequency_filter_id);
    check(reading_key(final)!=summary_full_key&&
        reading_key(final).find("/frequencies/candidates")!=std::string::npos,
        "Static summary reused the full-histogram reading identity after filtering");
    check(final.step_index()==0&&name(summary_bars).find("Frecuencias de 1 grupo candidato")!=std::string::npos&&
        name(summary_bars).find("Grupo 1:")==std::string::npos&&
        name(summary_bars).find("Grupo 3:")==std::string::npos,
        "Filtering a static summary changed a step or included losing groups");

    auto labels=fixture(SimulationViewMode::summary);
    labels.text_values=true;labels.scenarios.clear();
    labels.values={std::string(""),std::string(" "),std::string(" ")};
    SimulationView text_view(host,labels,"es");resize(text_view,850);
    click(text_view,frequency_filter_id);
    const auto text_chart=name(GetDlgItem(text_view.window(),frequencies_id));
    check(text_chart.find("Grupo 1:")==std::string::npos&&
        text_chart.find("Grupo 2: \" \" (1 espacio), frecuencia 2")!=std::string::npos&&
        text_chart.find("Frecuencias de 1 grupo candidato")!=std::string::npos,
        "A whitespace-only candidate was confused with an empty string when filtering");

    auto many=fixture(SimulationViewMode::summary);many.scenarios.clear();
    many.values.clear();
    for(std::int64_t value=0;value<62;++value)many.values.emplace_back(value);
    many.values.emplace_back(std::int64_t{0});
    SimulationView scaled(host,many,"es");scaled.set_text_scale(150);
    resize(scaled,340);bounds(scaled,"many histogram candidates at narrow zoom");
    const auto many_bars=GetDlgItem(scaled.window(),frequencies_id);
    SCROLLINFO before{sizeof(before),SIF_ALL};
    check(GetScrollInfo(many_bars,SB_VERT,&before)&&
        before.nMax+1>static_cast<int>(before.nPage),
        "The unfiltered 62-group chart does not have an internal scroll range");
    click(scaled,frequency_filter_id);
    RECT filtered_viewport{};GetClientRect(many_bars,&filtered_viewport);
    check(name(many_bars).find("Frecuencias de 1 grupo candidato entre 62 grupos terminados")!=std::string::npos&&
        name(many_bars).find("Grupo 2:")==std::string::npos&&
        !(GetWindowLongPtrW(many_bars,GWL_STYLE)&WS_TABSTOP)&&
        filtered_viewport.bottom>0&&filtered_viewport.bottom<=MulDiv(MulDiv(440,
            static_cast<int>(GetDpiForWindow(many_bars)),96),150,100),
        "Filtering the long chart failed to shrink its viewport and drop the scroll focus");
    click(scaled,frequency_filter_id);
    SCROLLINFO after{sizeof(after),SIF_ALL};
    check(GetScrollInfo(many_bars,SB_VERT,&after)&&after.nPos==0&&
        after.nMax+1>static_cast<int>(after.nPage)&&
        name(many_bars).find("Grupo 62: 61, frecuencia 1")!=std::string::npos,
        "Restoring all 62 groups lost the full scroll range or the last group");
}
void calculated_step_changes(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    const auto authored=spec;
    const auto trace=build_simulation_trace(spec);
    SimulationView view(host,spec,"es");resize(view,820);
    const auto delta=GetDlgItem(view.window(),transition_id);
    check(delta&&!control_shown(delta)&&text(view,transition_id).empty(),
        "An initial frame fabricated a previous state");
    const auto delta_key=[&](const SimulationView& current){
        for(const auto& region:current.reading_regions())
            if(region.key.find("/transition")!=std::string::npos)return region.key;
        return std::string{};
    };
    check(delta_key(view).empty(),"The reader exposed a delta before the first observation");
    check(view.go_to_step(1),"The first counted frame is missing");
    const auto first=text(view,transition_id);
    check(control_shown(delta)&&first.find("Cambios desde el estado anterior:")!=std::string::npos&&
        first.find("grupo: 0 → 1")!=std::string::npos&&
        first.find("fin: 0 → 1")!=std::string::npos&&
        first.find("frecuencia: 0 → 1")!=std::string::npos&&
        first.find("Salida:") == std::string::npos,
        "The first count does not show its exact changed variables");
    check(first.find("Dato contado: índice 0 = -8")!=std::string::npos&&
        first.find("Comparación:")==std::string::npos,
        "The first count lost the value and index actually observed");
    const auto first_key=delta_key(view);
    check(!first_key.empty(),"The current-step changes are missing from narration");
    const auto spoken=[&]{
        for(const auto& region:view.reading_regions())
            if(region.key.find("/transition")!=std::string::npos)return region.source_text;
        return std::string{};
    };
    check(first.find(
        "Recuento de este grupo: fin exclusivo 1 - inicio 0 = 1 elemento contado.")!=std::string::npos&&
        first.find("índice 1 =") == std::string::npos&&spoken()==first,
        "The first observation did not justify the exclusive bound, or narration diverged");
    check(view.go_to_step(2),"Cannot inspect a completed group decision");
    const auto maximum=text(view,transition_id);
    check(maximum.find("máxima: 0 → 1")!=std::string::npos&&
        maximum.find("mayores: ninguno → -8")!=std::string::npos&&
        maximum.find("Salida: +1 línea")!=std::string::npos&&
        maximum.find("10:1")==std::string::npos&&delta_key(view)!=first_key,
        "A decision delta omitted the new maximum or exposed future output");
    check(maximum.find("Recuento de este grupo:")==std::string::npos,
        "A group decision pretended to count another element");
    check(maximum.find("Comparación: frecuencia 1 > máxima anterior 0. Nuevo máximo: reemplaza candidatos.")!=std::string::npos&&
        maximum.find("Dato contado:")==std::string::npos,
        "The first decision used a future maximum or incorrectly counted a new element");
    check(view.go_to_step(4),"Cannot select a later count directly");
    const auto progress=text(view,transition_id);
    check(progress.find("fin: 2 → 3")!=std::string::npos&&
        progress.find("frecuencia: 1 → 2")!=std::string::npos&&
        progress.find("máxima:")==std::string::npos&&
        progress.find("Salida:")==std::string::npos,
        "A direct jump compared the last visited frame instead of adjacent model states");
    check(progress.find("Dato contado: índice 2 = 3")!=std::string::npos&&
        progress.find("Comparación:")==std::string::npos,
        "Jumping to a count used another frame's observed element");
    check(progress.find(
        "Recuento de este grupo: fin exclusivo 3 - inicio 1 = 2 elementos contados.")!=std::string::npos&&
        spoken()==progress,
        "A repeated value used the overall array length instead of the current group's range");
    check(view.go_to_step(7),"Cannot inspect a later maximum");
    const auto new_max=text(view,transition_id);
    check(new_max.find("máxima: 1 → 4")!=std::string::npos&&
        new_max.find("mayores: -8 → 3")!=std::string::npos&&
        new_max.find("Salida: +1 línea")!=std::string::npos&&
        trace.frames[7].output=="-8:1\n3:4\n",
        "A later decision changed candidates or accumulated output incorrectly");
    check(new_max.find("Comparación: frecuencia 4 > máxima anterior 1. Nuevo máximo: reemplaza candidatos.")!=std::string::npos,
        "The larger group did not explain its verified strict comparison");
    check(new_max.find("Recuento de este grupo:")==std::string::npos,
        "A new-maximum decision counted an element twice");
    check(view.go_to_step(9),"Cannot inspect the losing group");
    const auto below=text(view,transition_id);
    check(below.find("Comparación: frecuencia 1 < máxima anterior 4. No supera el máximo: conserva los candidatos.")!=std::string::npos&&
        below.find("máxima:")==std::string::npos&&
        below.find("mayores:")==std::string::npos,
        "The losing group wrongly changed the maximum or concealed the comparison");
    check(view.go_to_step(view.step_count()-1),"The terminal frame is missing");
    check(text(view,transition_id).find("frecuencia: 1 → 0")!=std::string::npos&&
        text(view,transition_id).find("Salida:")==std::string::npos,
        "The final frame invented another emitted line");
    check(text(view,transition_id).find("Recuento de este grupo:")==std::string::npos,
        "The terminal frame invented another counted element");
    check(view.go_to_step(0)&&!control_shown(delta)&&delta_key(view).empty(),
        "Reset leaked a completed transition to the initial frame");
    check(spec==authored,"Navigating transitions modified the authored lesson");
    set_edit_text(GetDlgItem(view.window(),input_id),"2147483648");
    click(view,apply_id);
    check(!text(view,error_id).empty()&&text(view,transition_id).empty(),
        "Invalid edited data fabricated a transition despite rejection");
    check(spoken().empty(),"A rejected draft narrated a nonexistent group count");
    set_edit_text(GetDlgItem(view.window(),input_id),"1\n3\n1");
    click(view,apply_id);
    // Sorting produces {1,1,3}: two counted elements precede the decision.
    check(view.go_to_step(3)&&text(view,transition_id).find("mayores: ninguno → 1")!=std::string::npos,
        "The transition still uses the old data after applying a new valid array");
    check(view.go_to_step(2)&&text(view,transition_id).find(
        "Recuento de este grupo: fin exclusivo 2 - inicio 0 = 2 elementos contados.")!=std::string::npos,
        "The edited trace did not recalculate its count from the exclusive bound");
    click(view,restore_id);
    check(view.step_index()==0&&!control_shown(delta)&&
        view.go_to_step(2)&&text(view,transition_id)==maximum,
        "Restoration did not reconstruct the original verified transition");

    const auto tie_scenario=GetDlgItem(view.window(),scenario_id);
    SendMessageW(tie_scenario,CB_SETCURSEL,1,0);
    SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(scenario_id,CBN_SELCHANGE),
        reinterpret_cast<LPARAM>(tie_scenario));pump();
    check(view.go_to_step(6),"The tie scenario lacks its equality decision");
    const auto tie=text(view,transition_id);
    check(tie.find("Comparación: frecuencia 2 = máxima anterior 2. Empate: agrega el valor a los candidatos.")!=std::string::npos&&
        tie.find("mayores: 4 → 4, 9")!=std::string::npos,
        "Equal frequencies were not explained as a tie with both candidates");
    const auto scenario=GetDlgItem(view.window(),scenario_id);
    SendMessageW(scenario,CB_SETCURSEL,2,0);
    SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(scenario_id,CBN_SELCHANGE),
        reinterpret_cast<LPARAM>(scenario));pump();
    check(view.step_count()==1&&text(view,transition_id).empty()&&!control_shown(delta)&&
        delta_key(view).empty(),"An empty scenario retained a previous data transition");
    check(spoken().empty(),"An empty array invented a narrated frequency computation");

    for(const auto mode:{SimulationViewMode::groups,SimulationViewMode::candidates}) {
        auto derived=fixture(mode);derived.editable=false;
        SimulationView other(host,derived,"es");resize(other,850);
        const auto current=text(other,transition_id);
        check(current.find("grupo: 0 → 1")!=std::string::npos&&
            current.find("Salida: +1 línea")!=std::string::npos,
            "A completed-group view did not compare its first group with the empty state");
        check(other.go_to_step(1),"Cannot inspect the next completed group");
        const auto next=text(other,transition_id);
        check(current.find("Comparación: frecuencia 1 > máxima anterior 0. Nuevo máximo: reemplaza candidatos.")!=std::string::npos&&
            next.find("Comparación: frecuencia 4 > máxima anterior 1. Nuevo máximo: reemplaza candidatos.")!=std::string::npos,
            "Group decisions did not use each preceding completed group");
        check(next.find("grupo: 1 → 2")!=std::string::npos&&
            next.find("máxima: 1 → 4")!=std::string::npos&&
            next.find("Salida: +1 línea")!=std::string::npos,
            "Group navigation does not compare adjacent completed groups");
        check(next.find("Recuento de este grupo:")==std::string::npos,
            "A completed-group-only view invented an intermediate element read");
    }
    for(const auto mode:{SimulationViewMode::array,SimulationViewMode::summary}) {
        auto static_spec=fixture(mode);
        SimulationView still(host,static_spec,"es");resize(still,820);
        check(!control_shown(GetDlgItem(still.window(),transition_id))&&
            text(still,transition_id).empty(),
            "A static simulation fabricated an intermediate transition");
    }
    auto texts=fixture(SimulationViewMode::walkthrough);
    texts.text_values=true;texts.scenarios.clear();
    texts.values={std::string(""),std::string(" "),std::string(" ")};
    SimulationView quoted(host,texts,"es");resize(quoted,820);
    check(quoted.go_to_step(1)&&
        text(quoted,transition_id).find("Dato contado: índice 0 = \"\" (cadena vacía)")!=std::string::npos,
        "An empty text value was confused with no observed element");
    check(text(quoted,transition_id).find(
        "Recuento de este grupo: fin exclusivo 1 - inicio 0 = 1 elemento contado.")!=std::string::npos,
        "The empty text element did not count as one real element");
    check(quoted.go_to_step(2)&&
        text(quoted,transition_id).find("mayores: ninguno → \"\" (cadena vacía)")!=std::string::npos,
        "An empty text candidate was confused with no candidate");
    check(quoted.go_to_step(3)&&
        text(quoted,transition_id).find("Dato contado: índice 1 = \" \" (1 espacio)")!=std::string::npos,
        "The observation discarded the significant space in a text value");
    check(quoted.go_to_step(5)&&
        text(quoted,transition_id).find("mayores: \"\" (cadena vacía) → \" \" (1 espacio)")!=std::string::npos,
        "Significant spaces were discarded from a candidate change");
    check(quoted.go_to_step(4)&&text(quoted,transition_id).find(
        "Recuento de este grupo: fin exclusivo 3 - inicio 1 = 2 elementos contados.")!=std::string::npos,
        "Two identical space-only text values did not count as two");

    auto multiline=fixture(SimulationViewMode::walkthrough);
    multiline.scenarios.clear();multiline.output_template="Valor {value}\nFrecuencia {frequency}";
    SimulationView lines(host,multiline,"es");resize(lines,820);
    check(lines.go_to_step(2)&&
        text(lines,transition_id).find("Salida: +2 líneas")!=std::string::npos,
        "Multiple output lines were incorrectly counted as one");
    auto long_labels=fixture(SimulationViewMode::walkthrough);
    long_labels.scenarios.clear();
    long_labels.labels.leaders=std::string(80,'L');
    long_labels.values.clear();
    for(int value=0;value<64;++value)long_labels.values.emplace_back(static_cast<std::int64_t>(value));
    SimulationView narrow(host,long_labels,"es");narrow.set_text_scale(150);
    resize(narrow,340);bounds(narrow,"long transition labels at 150 percent");
    check(narrow.go_to_step(2)&&
        !text(narrow,transition_id).empty(),"Long changed-variable labels were clipped or hidden");
}
void neighboring_values_explain_group_boundaries(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    const auto authored=spec;
    SimulationView view(host,spec,"es");resize(view,820);
    const auto current=[&]{return text(view,transition_id);};
    const auto reading=[&]{
        for(const auto& region:view.reading_regions())
            if(region.key.find("/transition")!=std::string::npos)
                return region.source_text;
        return std::string{};
    };
    check(view.step_index()==0&&current().empty()&&reading().empty(),
        "The initial frame invented a previous-element comparison");
    check(view.go_to_step(1)&&
        current().find("Dato contado: índice 0 = -8 (origen índice 2)")!=std::string::npos&&
        current().find("Primera posición: el índice 0 no tiene un elemento anterior.")!=std::string::npos&&
        current().find("Relación con el anterior:")==std::string::npos,
        "The first element tried to read the preceding index -1");
    check(view.go_to_step(2)&&
        current().find("Relación con el anterior:")==std::string::npos,
        "A completed-group decision falsely compared another pair of elements");

    check(view.go_to_step(3),"Missing the first element of the second group");
    const auto boundary=current();
    check(boundary.find("Dato contado: índice 1 = 3 (origen índice 1)")!=std::string::npos&&
        boundary.find("Relación con el anterior: índice 0 = -8; índice 1 = 3. Son diferentes: comienza un grupo nuevo.")!=std::string::npos&&
        boundary.find("índice 2 =")==std::string::npos&&
        reading()==boundary,
        "The second group did not explain the distinct previous observed value");
    check(boundary.find(
        "Procedencia de la comparación: posición ordenada 0 ← posición original 2; posición ordenada 1 ← posición original 1.")!=std::string::npos,
        "A moved boundary does not identify both original neighbors");
    check(view.go_to_step(4),"Missing the repeated value");
    const auto equal=current();
    check(equal.find("Dato contado: índice 2 = 3 (origen índice 3)")!=std::string::npos&&
        equal.find("Relación con el anterior: índice 1 = 3; índice 2 = 3. Son iguales: continúa el grupo.")!=std::string::npos&&
        equal.find("índice 3 =")==std::string::npos,
        "Repeated neighbors did not explain why the group continues");
    check(equal.find(
        "Procedencia de la comparación: posición ordenada 1 ← posición original 1; posición ordenada 2 ← posición original 3.")!=std::string::npos&&
        reading()==equal,
        "Repeated data lost separate stable origins in its visible or spoken comparison");
    check(view.go_to_step(6)&&
        current().find("Relación con el anterior: índice 3 = 3; índice 4 = 3. Son iguales: continúa el grupo.")!=std::string::npos,
        "The last repeated value compared a future neighbor or wrong index");
    check(view.go_to_step(8)&&
        current().find("Relación con el anterior: índice 4 = 3; índice 5 = 10. Son diferentes: comienza un grupo nuevo.")!=std::string::npos&&
        current().find("índice 6 =")==std::string::npos,
        "The final group compared a past visited frame rather than adjacent values");
    for(const auto stage:{7,9,10}){
        check(view.go_to_step(static_cast<std::size_t>(stage))&&
            current().find("Relación con el anterior:")==std::string::npos&&
            current().find("Primera posición:")==std::string::npos,
            "Decision or final frames fabricated a new comparison of neighbors");
        // Origins belong only to the already-observed comparison step, never to
        // a group decision or the end of the trace.
        check(current().find("Procedencia de la comparación:")==std::string::npos,
            "A decision or terminal step exposed source positions from another frame");
    }
    check(view.go_to_step(3)&&current()==boundary&&
        view.go_to_step(4)&&current()==equal,
        "Direct jumps rewrote neighboring-element comparisons");

    const auto selector=GetDlgItem(view.window(),scenario_id);
    SendMessageW(selector,CB_SETCURSEL,1,0);
    SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(scenario_id,CBN_SELCHANGE),
        reinterpret_cast<LPARAM>(selector));pump();
    check(view.step_index()==0&&current().empty(),
        "A scenario change retained a previous neighboring comparison");
    check(view.go_to_step(4)&&
        current().find("Dato contado: índice 2 = 9 (origen índice 0)")!=std::string::npos&&
        current().find("Relación con el anterior: índice 1 = 4; índice 2 = 9. Son diferentes: comienza un grupo nuevo.")!=std::string::npos,
        "The tie scenario used old array values for the group boundary");
    check(current().find(
        "Procedencia de la comparación: posición ordenada 1 ← posición original 3; posición ordenada 2 ← posición original 0.")!=std::string::npos,
        "Switching scenarios did not recalculate the neighbor source positions");

    set_edit_text(GetDlgItem(view.window(),input_id),"1\n1\n2");
    click(view,apply_id);
    check(view.step_index()==0&&current().empty(),
        "Applying new data kept the previous comparison visible");
    check(view.go_to_step(2)&&
        current().find("origen índice")==std::string::npos&&
        current().find("Relación con el anterior: índice 0 = 1; índice 1 = 1. Son iguales: continúa el grupo.")!=std::string::npos,
        "Newly applied equal values did not recalculate the comparison");
    check(current().find("Procedencia de la comparación:")==std::string::npos,
        "An ordered edited array invented extra source positions");
    check(view.go_to_step(4)&&
        current().find("Relación con el anterior: índice 1 = 1; índice 2 = 2. Son diferentes: comienza un grupo nuevo.")!=std::string::npos,
        "Newly applied distinct values reused an older boundary");
    const auto saved=current();
    set_edit_text(GetDlgItem(view.window(),input_id),"2147483648");
    click(view,apply_id);
    check(!text(view,error_id).empty()&&current()==saved,
        "Rejected input incorrectly replaced the applied neighbor comparison");
    click(view,restore_id);
    check(view.step_index()==0&&current().empty()&&
        view.go_to_step(4)&&
        current().find("Dato contado: índice 2 = 9 (origen índice 0)")!=std::string::npos&&
        current().find("Relación con el anterior: índice 1 = 4; índice 2 = 9.")!=std::string::npos,
        "Restoring a scenario did not recover its own neighbor values");

    SendMessageW(selector,CB_SETCURSEL,2,0);
    SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(scenario_id,CBN_SELCHANGE),
        reinterpret_cast<LPARAM>(selector));pump();
    check(view.step_count()==1&&current().empty()&&reading().empty(),
        "An empty array fabricated predecessor comparisons");

    auto text_spec=fixture(SimulationViewMode::walkthrough);
    text_spec.text_values=true;text_spec.scenarios.clear();
    text_spec.values={std::string(""),std::string(" "),std::string(" ")};
    SimulationView words(host,text_spec,"es");resize(words,820);
    check(words.go_to_step(3)&&
        text(words,transition_id).find(
            "Relación con el anterior: índice 0 = \"\" (cadena vacía); índice 1 = \" \" (1 espacio). Son diferentes: comienza un grupo nuevo.")!=std::string::npos,
        "An empty text value was confused with a significant space at the boundary");
    check(words.go_to_step(4)&&
        text(words,transition_id).find(
            "Relación con el anterior: índice 1 = \" \" (1 espacio); índice 2 = \" \" (1 espacio). Son iguales: continúa el grupo.")!=std::string::npos,
        "Two space-only text values were incorrectly treated as distinct");
    check(text(words,transition_id).find("Procedencia de la comparación:")==std::string::npos,
        "Already ordered empty and space-only labels invented a reordering");

    // Text values keep the same calculated source-index narration, including
    // an empty first sorted value and two equal labels from distinct origins.
    auto shifted=fixture(SimulationViewMode::walkthrough);
    shifted.text_values=true;shifted.scenarios.clear();
    shifted.values={std::string("patio"),std::string(""),std::string("patio")};
    SimulationView reordered_words(host,shifted,"es");resize(reordered_words,820);
    check(reordered_words.go_to_step(1)&&
        text(reordered_words,transition_id).find(
            "Dato contado: índice 0 = \"\" (cadena vacía) (origen índice 1)")!=std::string::npos,
        "A reordered empty label lost its source index in the dynamic explanation");
    check(reordered_words.go_to_step(3)&&
        text(reordered_words,transition_id).find(
            "Dato contado: índice 1 = \"patio\" (origen índice 0)")!=std::string::npos&&
        reordered_words.go_to_step(4)&&
        text(reordered_words,transition_id).find(
            "Dato contado: índice 2 = \"patio\" (origen índice 2)")!=std::string::npos,
        "Repeated text values reported an earlier duplicate as their source");
    check(reordered_words.go_to_step(3)&&
        text(reordered_words,transition_id).find(
            "Procedencia de la comparación: posición ordenada 0 ← posición original 1; posición ordenada 1 ← posición original 0.")!=std::string::npos&&
        reordered_words.go_to_step(4)&&
        text(reordered_words,transition_id).find(
            "Procedencia de la comparación: posición ordenada 1 ← posición original 0; posición ordenada 2 ← posición original 2.")!=std::string::npos,
        "Reordered empty and repeated text labels lost the true comparison origins");
    const auto spoken_transition=text(reordered_words,transition_id);
    const auto regions=reordered_words.reading_regions();
    check(std::ranges::any_of(regions,[&](const auto& region){
        return region.key.find("/transition")!=std::string::npos&&
            region.source_text==spoken_transition;
    }), "The accessible narration disagreed with the source-index explanation");

    auto unchanged=fixture(SimulationViewMode::walkthrough);
    unchanged.scenarios.clear();unchanged.sort=false;
    unchanged.values=numbers({-8,0,0});
    SimulationView already_sorted(host,unchanged,"es");resize(already_sorted,820);
    check(already_sorted.go_to_step(3)&&
        text(already_sorted,transition_id).find(
            "Relación con el anterior: índice 0 = -8; índice 1 = 0. Son diferentes: comienza un grupo nuevo.")!=std::string::npos,
        "Neighbor comparisons should work without sorting a copy");
    check(text(already_sorted,transition_id).find("Procedencia de la comparación:")==std::string::npos,
        "A preordered array showed a non-existent source permutation");
    for(const auto mode:{SimulationViewMode::array,SimulationViewMode::summary,
                         SimulationViewMode::groups,SimulationViewMode::candidates}){
        auto other_spec=fixture(mode);
        SimulationView other(host,other_spec,"es");resize(other,820);
        check(text(other,transition_id).find("Relación con el anterior:")==std::string::npos,
            "Non-walkthrough views incorrectly claimed to count a new element");
    }
    view.set_text_scale(150);resize(view,340);
    bounds(view,"empty-neighbor scenario at 150 percent");
    check(spec==authored,"Neighbor-comparison exploration modified the authored lesson");
}
void completed_scenario_comparison(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    const auto authored=spec;
    SimulationView view(host,spec,"es");resize(view,850);
    const auto comparison=GetDlgItem(view.window(),result_comparison_id);
    const auto reading_key=[&](const SimulationView& current) {
        for(const auto& region:current.reading_regions())
            if(region.key.find("/result-comparison")!=std::string::npos)return region.key;
        return std::string{};
    };
    check(comparison&&!control_shown(comparison)&&
        text(view,result_comparison_id).empty()&&reading_key(view).empty(),
        "Authored input must not compare itself with itself");

    const auto selector=GetDlgItem(view.window(),scenario_id);
    SendMessageW(selector,CB_SETCURSEL,1,0);
    SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(scenario_id,CBN_SELCHANGE),
        reinterpret_cast<LPARAM>(selector));pump();
    check(view.step_count()==8&&view.step_index()==0&&!control_shown(comparison)&&
        text(view,result_comparison_id).empty()&&reading_key(view).empty(),
        "Selecting a scenario exposed future final results before its walkthrough");
    check(view.go_to_step(6)&&text(view,output_id)=="4:2\n9:2\n"&&
        text(view,result_comparison_id).empty()&&!control_shown(comparison),
        "A final group decision revealed the scenario comparison before Done");
    check(view.go_to_step(7),"Cannot reach the completed scenario");
    const auto tie=text(view,result_comparison_id);
    check(control_shown(comparison)&&
        tie.find("Comparación de resultados: datos iniciales → datos aplicados")!=std::string::npos&&
        tie.find("Cantidad de datos: 6 → 4")!=std::string::npos&&
        tie.find("Cantidad de grupos: 3 → 2")!=std::string::npos&&
        tie.find("máxima: 4 → 2")!=std::string::npos&&
        tie.find("mayores: 3 → 4, 9")!=std::string::npos&&
        !reading_key(view).empty()&&spec==authored,
        "The complete scenario comparison changed authored data or final statistics");
    const auto tie_key=reading_key(view);
    check(view.go_to_step(0)&&text(view,result_comparison_id).empty()&&
        !control_shown(comparison)&&reading_key(view).empty(),
        "Going backwards leaked a final comparison into the first step");
    check(view.go_to_step(7)&&reading_key(view)==tie_key&&
        text(view,result_comparison_id)==tie,
        "Returning to the final step did not recover the deterministic comparison");

    set_edit_text(GetDlgItem(view.window(),input_id),"2147483648");
    click(view,apply_id);
    check(!text(view,error_id).empty()&&text(view,result_comparison_id)==tie,
        "Rejected input replaced the applied comparison with an invalid draft");

    set_edit_text(GetDlgItem(view.window(),input_id),"7\n7\n7");
    click(view,apply_id);
    check(view.step_index()==0&&!control_shown(comparison)&&
        reading_key(view).empty(),"A newly applied array displayed its result too early");
    check(view.go_to_step(view.step_count()-1),"Cannot complete an edited scenario");
    const auto edited=text(view,result_comparison_id);
    check(edited.find("Cantidad de datos: 6 → 3")!=std::string::npos&&
        edited.find("Cantidad de grupos: 3 → 1")!=std::string::npos&&
        edited.find("máxima: 4 → 3")!=std::string::npos&&
        edited.find("mayores: 3 → 7")!=std::string::npos&&
        reading_key(view)!=tie_key,
        "Applying edited values retained the previous scenario result");

    click(view,restore_id);
    check(view.step_index()==0&&!control_shown(comparison)&&
        text(view,result_comparison_id).empty()&&reading_key(view).empty(),
        "Restoring a scenario kept the old comparison");
    SendMessageW(selector,CB_SETCURSEL,0,0);
    SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(scenario_id,CBN_SELCHANGE),
        reinterpret_cast<LPARAM>(selector));pump();
    check(view.go_to_step(view.step_count()-1)&&!control_shown(comparison)&&
        spec==authored,"Returning to authored values displayed a redundant comparison");

    SendMessageW(selector,CB_SETCURSEL,2,0);
    SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(scenario_id,CBN_SELCHANGE),
        reinterpret_cast<LPARAM>(selector));pump();
    const auto empty=text(view,result_comparison_id);
    check(view.step_count()==1&&control_shown(comparison)&&
        empty.find("Cantidad de datos: 6 → 0")!=std::string::npos&&
        empty.find("Cantidad de grupos: 3 → 0")!=std::string::npos&&
        empty.find("máxima: 4 → 0")!=std::string::npos&&
        empty.find("mayores: 3 → ninguno")!=std::string::npos,
        "An empty scenario failed to explain its terminal outcome");

    for(const auto mode:{SimulationViewMode::groups,SimulationViewMode::candidates}) {
        auto other_spec=fixture(mode);
        SimulationView other(host,other_spec,"es");resize(other,850);
        const auto scenario=GetDlgItem(other.window(),scenario_id);
        SendMessageW(scenario,CB_SETCURSEL,1,0);
        SendMessageW(other.window(),WM_COMMAND,MAKEWPARAM(scenario_id,CBN_SELCHANGE),
            reinterpret_cast<LPARAM>(scenario));pump();
        check(!control_shown(GetDlgItem(other.window(),result_comparison_id))&&
            other.step_count()==2,
            "A group-level view revealed a future scenario outcome");
        check(other.go_to_step(1)&&
            text(other,result_comparison_id).find("mayores: 3 → 4, 9")!=std::string::npos,
            "The last completed group did not reveal its scenario comparison");
    }
    {
        auto summary=fixture(SimulationViewMode::summary);
        SimulationView view_summary(host,summary,"es");resize(view_summary,850);
        set_edit_text(GetDlgItem(view_summary.window(),input_id),"3\n3\n3\n3\n10\n-8");
        click(view_summary,apply_id);
        const auto equivalent=text(view_summary,result_comparison_id);
        check(control_shown(GetDlgItem(view_summary.window(),result_comparison_id))&&
            equivalent.find("Cantidad de datos: 6 → 6 (sin cambio)")!=std::string::npos&&
            equivalent.find("Cantidad de grupos: 3 → 3 (sin cambio)")!=std::string::npos&&
            equivalent.find("máxima: 4 → 4 (sin cambio)")!=std::string::npos&&
            equivalent.find("mayores: 3 → 3 (sin cambio)")!=std::string::npos,
            "A reordered input with the same result should explain what stayed equal");
    }
    {
        auto strings=fixture(SimulationViewMode::summary);
        strings.scenarios.clear();strings.text_values=true;
        strings.values={std::string(""),std::string(" "),std::string(" ")};
        SimulationView view_strings(host,strings,"es");resize(view_strings,850);
        set_edit_text(GetDlgItem(view_strings.window(),input_id),"[\"\", \"\"]");
        click(view_strings,apply_id);
        const auto comparison_text=text(view_strings,result_comparison_id);
        check(comparison_text.find("máxima: 2 → 2 (sin cambio)")!=std::string::npos&&
            comparison_text.find("mayores: \" \" (1 espacio) → \"\" (cadena vacía)")!=std::string::npos,
            "Comparison confused an empty text candidate with a significant space");
    }
    {
        auto static_spec=fixture(SimulationViewMode::array);
        SimulationView static_view(host,static_spec,"es");resize(static_view,850);
        const auto scenario=GetDlgItem(static_view.window(),scenario_id);
        SendMessageW(scenario,CB_SETCURSEL,1,0);
        SendMessageW(static_view.window(),WM_COMMAND,MAKEWPARAM(scenario_id,CBN_SELCHANGE),
            reinterpret_cast<LPARAM>(scenario));pump();
        check(!control_shown(GetDlgItem(static_view.window(),result_comparison_id))&&
            text(static_view,result_comparison_id).empty(),
            "An array-only view disclosed final candidates without a terminal step");
    }
}
void decision_navigation(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    const auto authored=spec;
    const auto computed=build_simulation_trace(spec);
    check(computed.candidate_frames==std::vector<std::size_t>({2,7,9}),
        "Fixture no longer exposes three independently calculated decisions");
    int changes=0,layouts=0;
    SimulationView view(host,spec,"es",{
        [&]{++changes;},[&]{++layouts;}
    });
    resize(view,850);
    const auto previous=GetDlgItem(view.window(),previous_decision_id);
    const auto next=GetDlgItem(view.window(),next_decision_id);
    check(previous&&next&&control_shown(previous)&&control_shown(next)&&
        !IsWindowEnabled(previous)&&IsWindowEnabled(next),
        "Walkthrough decision controls are absent or have wrong initial bounds");
    const auto pick=[&](std::size_t index,std::string_view output) {
        check(view.step_index()==index&&text(view,output_id)==output&&
            text(view,explanation_id)==computed.frames[index].explanation&&
            SendMessageW(GetDlgItem(view.window(),step_selector_id),CB_GETCURSEL,0,0)==static_cast<LRESULT>(index),
            "Decision navigation did not select the exact model state and current narration");
    };
    click(view,next_decision_id);pick(2,"-8:1\n");
    check(!IsWindowEnabled(previous)&&IsWindowEnabled(next),
        "First decision is not the earliest available decision");
    click(view,next_decision_id);pick(7,"-8:1\n3:4\n");
    click(view,next_decision_id);pick(9,"-8:1\n3:4\n10:1\n");
    check(!IsWindowEnabled(next)&&IsWindowEnabled(previous),
        "Final decision incorrectly allows jumping past its last comparison");
    click(view,previous_decision_id);pick(7,"-8:1\n3:4\n");
    click(view,previous_decision_id);pick(2,"-8:1\n");
    check(!IsWindowEnabled(previous),"First decision has a nonexistent previous comparison");
    check(view.go_to_step(8)&&IsWindowEnabled(previous)&&IsWindowEnabled(next),
        "Between two decisions the controls did not offer both directions");
    click(view,previous_decision_id);pick(7,"-8:1\n3:4\n");
    check(view.go_to_step(8),"Unable to inspect the state before the last decision");
    click(view,next_decision_id);pick(9,"-8:1\n3:4\n10:1\n");
    check(view.go_to_step(10)&&IsWindowEnabled(previous)&&!IsWindowEnabled(next),
        "The terminal state invented another future decision");
    click(view,previous_decision_id);pick(9,"-8:1\n3:4\n10:1\n");
    click(view,reset_id);pick(0,"");
    check(!IsWindowEnabled(previous)&&IsWindowEnabled(next),
        "Reset retained navigation history instead of current model decisions");
    check(changes>=10&&layouts==changes&&spec==authored,
        "Decision jumps modified authored input or failed to refresh the reader");

    set_edit_text(GetDlgItem(view.window(),input_id),"5\n5\n5");
    click(view,apply_id);
    check(view.step_count()==6&&!IsWindowEnabled(previous)&&IsWindowEnabled(next),
        "Replacing the array retained decision targets from the previous trace");
    click(view,next_decision_id);
    check(view.step_index()==4&&text(view,output_id)=="5:3\n"&&
        !IsWindowEnabled(previous)&&!IsWindowEnabled(next),
        "A single group introduced a second decision or reused previous outputs");
    click(view,restore_id);pick(0,"");
    click(view,next_decision_id);pick(2,"-8:1\n");
    check(IsWindowEnabled(next)&&spec==authored,
        "Restoration did not rebuild all original decision targets");

    const auto selector=GetDlgItem(view.window(),scenario_id);
    SendMessageW(selector,CB_SETCURSEL,1,0);
    SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(scenario_id,CBN_SELCHANGE),
        reinterpret_cast<LPARAM>(selector));pump();
    check(view.step_index()==0&&view.step_count()==8&&IsWindowEnabled(next),
        "Scenario change retained previous group count or jump position");
    click(view,next_decision_id);
    check(view.step_index()==3&&text(view,output_id)=="4:2\n",
        "First scenario decision was not derived from the selected input");
    click(view,next_decision_id);
    check(view.step_index()==6&&text(view,output_id)=="4:2\n9:2\n"&&
        !IsWindowEnabled(next),"Tie scenario skipped its equality decision");
    click(view,previous_decision_id);
    check(view.step_index()==3&&text(view,output_id)=="4:2\n",
        "Backward scenario jump retained a future candidate");

    SendMessageW(selector,CB_SETCURSEL,2,0);
    SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(scenario_id,CBN_SELCHANGE),
        reinterpret_cast<LPARAM>(selector));pump();
    check(view.step_count()==1&&view.step_index()==0&&
        !control_shown(previous)&&!control_shown(next)&&
        !IsWindowEnabled(previous)&&!IsWindowEnabled(next),
        "An empty array exposed nonexistent decision navigation");
    for(const auto mode:{SimulationViewMode::array,SimulationViewMode::groups,
                         SimulationViewMode::candidates,SimulationViewMode::summary}) {
        auto different=fixture(mode);
        SimulationView other(host,different,"es");resize(other,850);
        check(!control_shown(GetDlgItem(other.window(),previous_decision_id))&&
            !control_shown(GetDlgItem(other.window(),next_decision_id)),
            "Decision shortcuts appeared outside a step-by-step walkthrough");
    }
}
void navigation(HWND host,const std::filesystem::path& captures) {
    auto spec=fixture(SimulationViewMode::walkthrough);const auto authored=spec;const auto trace=build_simulation_trace(spec);
    int changes=0,layouts=0;SimulationView view(host,spec,"es",{[&]{++changes;},[&]{++layouts;}});
    resize(view,1050);bounds(view,"initial walkthrough");plain_ink(GetDlgItem(view.window(),input_id));
    check(view.step_index()==0&&view.step_count()==trace.frames.size(),"The view did not select the calculated initial frame");
    check(!IsWindowEnabled(GetDlgItem(view.window(),previous_id))&&IsWindowEnabled(GetDlgItem(view.window(),next_id)),"Initial step navigation limits are wrong");
    const auto initial=text(view,explanation_id),initial_array=name(GetDlgItem(view.window(),array_id));
    check(initial_array.find("índice 0: -8")!=initial_array.npos&&initial_array.find("índice 5: 10")!=initial_array.npos,
        "The accessible array differs from its sorted data");
    auto regions=view.reading_regions();check(regions.size()>=4&&regions.front().key=="title"&&regions[1].key=="description", "Stable authored reading regions disappeared");
    check(std::ranges::none_of(regions,[](const auto& r){return r.source_text.find("-8:1\n")!=r.source_text.npos;}),"A future output was exposed to narration");
    const auto first_dynamic=regions[2].key;
    const auto step_selector=GetDlgItem(view.window(),step_selector_id);
    check(step_selector&&SendMessageW(step_selector,CB_GETCOUNT,0,0)==static_cast<LRESULT>(trace.frames.size())&&
        SendMessageW(step_selector,CB_GETCURSEL,0,0)==0,
        "The native step selector does not expose every computed frame");
    const auto middle=trace.candidate_frames[1];
    SendMessageW(step_selector,CB_SETCURSEL,static_cast<WPARAM>(middle),0);
    SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(step_selector_id,CBN_SELCHANGE),reinterpret_cast<LPARAM>(step_selector));pump();
    check(view.step_index()==middle&&text(view,explanation_id)==trace.frames[middle].explanation&&
        text(view,output_id)==trace.frames[middle].output,
        "Direct step selection lost the phase explanation or accumulated output");
    SendMessageW(step_selector,CB_SETCURSEL,0,0);
    SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(step_selector_id,CBN_SELCHANGE),reinterpret_cast<LPARAM>(step_selector));pump();
    check(view.step_index()==0&&text(view,explanation_id)==initial&&
        view.reading_regions()[2].key==first_dynamic,
        "Returning to the first step retained stale narration or changed the reading identity");
    click(view,next_id);check(view.step_index()==1&&text(view,explanation_id)==trace.frames[1].explanation,"A native Next button did not select the next calculated frame");
    SendMessageW(GetDlgItem(view.window(),next_id),WM_KEYDOWN,VK_RETURN,1);
    SendMessageW(GetDlgItem(view.window(),next_id),WM_KEYDOWN,VK_RETURN,LPARAM{1}<<30);
    SendMessageW(GetDlgItem(view.window(),next_id),WM_KEYUP,VK_RETURN,1);pump();
    check(view.step_index()==2,"One physical Enter activated more than one step");
    check(text(view,output_id)==trace.frames[2].output,"The public output did not match the selected frame");
    plain_ink(GetDlgItem(view.window(),output_id));
    click(view,previous_id);check(view.step_index()==1&&text(view,output_id)==trace.frames[1].output,"Previous did not restore the exact prior output");
    click(view,reset_id);check(view.step_index()==0&&text(view,explanation_id)==initial&&name(GetDlgItem(view.window(),array_id))==initial_array,
        "Reset changed the data or failed to restore the original frame");
    check(view.reading_regions()[2].key==first_dynamic&&spec==authored,"Replay changed the authored model or its initial region identity");
    check(!view.go_to_step(view.step_count())&&view.step_index()==0,"An invalid step changed the view");
    check(view.go_to_step(trace.candidate_frames[1]),"Cannot select the calculated middle group");
    resize(view,1050);bounds(view,"wide walkthrough");if(!captures.empty())capture(view.window(),captures/"walkthrough-wide.bmp");
    view.set_text_scale(150);resize(view,360);bounds(view,"narrow walkthrough");if(!captures.empty())capture(view.window(),captures/"walkthrough-narrow-150.bmp");
    check(view.go_to_step(view.step_count()-1),"Cannot reach the final step");
    check(!IsWindowEnabled(GetDlgItem(view.window(),next_id))&&text(view,output_id)==trace.frames.back().output,
        "The final native view has incorrect output or enables another step");
    check(name(GetDlgItem(view.window(),array_id)).find("inicio = 6; fin = 6")!=std::string::npos,
        "The past-end marker was mistaken for an actual array cell");
    view.set_text_scale(100);resize(view,1050);if(!captures.empty())capture(view.window(),captures/"walkthrough-end-boundary.bmp");
    check(changes>=6&&layouts==changes,"UI changes did not refresh layout and current narration together");
}
// Inspect the rendered footer of a particular cell using the native
// WM_PRINT path; no desktop input or visible QA window is required.
std::vector<COLORREF> counted_cell_footer_pixels(SimulationView& view,std::size_t index) {
    const auto region=view.cell_bounds_in_canvas(index);
    check(region.has_value(),"Cannot sample a cell outside the applied data");
    const auto canvas=GetDlgItem(view.window(),array_id);
    RECT client{};GetClientRect(canvas,&client);
    const auto screen=GetDC(canvas);
    check(screen!=nullptr,"Cannot access the native array paint surface");
    const auto dc=CreateCompatibleDC(screen);
    const auto bitmap=CreateCompatibleBitmap(screen,std::max(1L,client.right),std::max(1L,client.bottom));
    check(dc&&bitmap,"Cannot create a native array pixel snapshot");
    const auto old=SelectObject(dc,bitmap);
    SendMessageW(canvas,WM_PRINT,reinterpret_cast<WPARAM>(dc),PRF_CLIENT|PRF_ERASEBKGND);
    const int dpi=static_cast<int>(GetDpiForWindow(canvas));
    const int inset=std::max(2,MulDiv(3,dpi,96));
    const int footer=std::max(8,MulDiv(19,dpi,96));
    std::vector<COLORREF> pixels;
    for(int y=std::max(region->top+inset,region->bottom-inset-footer);
            y<region->bottom-inset;y+=2){
        for(int x=region->left+inset;x<region->right-inset;x+=2)
            pixels.push_back(GetPixel(dc,x,y));
    }
    SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);ReleaseDC(canvas,screen);
    check(!pixels.empty(),"The counted-cell footer was clipped to an empty rectangle");
    return pixels;
}
void walkthrough_processed_progress(HWND host,const std::filesystem::path& captures) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    const auto authored=spec;
    SimulationView view(host,spec,"es");resize(view,850);
    const auto progress=GetDlgItem(view.window(),progress_id);
    const auto label=GetDlgItem(view.window(),progress_label_id);
    check(progress&&label&&control_shown(progress)&&control_shown(label),
        "The walkthrough lacks its native processed-element progress");
    wchar_t klass[96]{};GetClassNameW(progress,klass,96);
    check(std::wstring_view(klass)==PROGRESS_CLASSW,
        "The processed-element display is not a native Windows progress control");
    const auto progress_value=[&]{
        return SendMessageW(progress,PBM_GETPOS,0,0);
    };
    const auto progress_reading=[&](const SimulationView& current){
        for(const auto& region:current.reading_regions())
            if(region.key.find("/progress")!=std::string::npos)return region.source_text;
        return std::string{};
    };
    const auto check_stage=[&](std::size_t index,int expected,std::string_view caption){
        check(view.go_to_step(index),"Cannot reach a computed progress frame");
        check(progress_value()==expected&&text(view,progress_label_id)==caption&&
            progress_reading(view)==caption,
            "The progress bar, native label and current narration disagree");
    };
    check(SendMessageW(progress,PBM_GETRANGE,FALSE,0)==6&&
        !(GetWindowLongPtrW(progress,GWL_STYLE)&WS_TABSTOP),
        "A progress bar has an incorrect range or consumes a keyboard tab stop");
    check_stage(0,0,"Elementos recorridos: 0 de 6");
    check_stage(1,1,"Elementos recorridos: 1 de 6");
    check_stage(2,1,"Elementos recorridos: 1 de 6");
    check_stage(4,3,"Elementos recorridos: 3 de 6");
    check_stage(7,5,"Elementos recorridos: 5 de 6");
    check_stage(8,6,"Elementos recorridos: 6 de 6");
    check(text(view,output_id)=="-8:1\n3:4\n"&&
        text(view,progress_label_id)=="Elementos recorridos: 6 de 6",
        "Reading the last element accidentally completed the final group decision");
    check_stage(9,6,"Elementos recorridos: 6 de 6");
    check_stage(view.step_count()-1,6,"Elementos recorridos: 6 de 6");
    check_stage(3,2,"Elementos recorridos: 2 de 6");
    check_stage(0,0,"Elementos recorridos: 0 de 6");
    if(!captures.empty())capture(view.window(),captures/"processed-progress-initial.bmp");

    view.set_text_scale(150);resize(view,340);
    bounds(view,"processed progress at 150 percent");
    check(control_shown(progress)&&progress_value()==0&&
        text(view,progress_label_id)=="Elementos recorridos: 0 de 6",
        "Narrow zoom clipped or reset the native progress values");
    click_array_cell(view,4);
    check(view.step_index()==6&&progress_value()==5&&
        text(view,progress_label_id)=="Elementos recorridos: 5 de 6",
        "Selecting a rendered cell did not update progress to its exclusive end");
    if(!captures.empty())capture(view.window(),captures/"processed-progress-zoom-150.bmp");

    const auto scenario=GetDlgItem(view.window(),scenario_id);
    SendMessageW(scenario,CB_SETCURSEL,1,0);
    SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(scenario_id,CBN_SELCHANGE),
        reinterpret_cast<LPARAM>(scenario));pump();
    check(SendMessageW(progress,PBM_GETRANGE,FALSE,0)==4&&
        progress_value()==0&&text(view,progress_label_id)=="Elementos recorridos: 0 de 4",
        "Changing scenario retained the previous array's progress range");
    check_stage(3,2,"Elementos recorridos: 2 de 4");
    check_stage(6,4,"Elementos recorridos: 4 de 4");
    const auto good=text(view,progress_label_id);
    set_edit_text(GetDlgItem(view.window(),input_id),"2147483648");
    click(view,apply_id);
    check(!text(view,error_id).empty()&&progress_value()==4&&
        text(view,progress_label_id)==good,
        "A rejected edit corrupted the last valid processed-element progress");
    set_edit_text(GetDlgItem(view.window(),input_id),"5\n5");
    click(view,apply_id);
    check(view.step_index()==0&&
        SendMessageW(progress,PBM_GETRANGE,FALSE,0)==2&&progress_value()==0,
        "Applying new valid values retained the old progress range or position");
    check_stage(view.step_count()-1,2,"Elementos recorridos: 2 de 2");
    click(view,restore_id);
    check(view.step_index()==0&&
        SendMessageW(progress,PBM_GETRANGE,FALSE,0)==4&&progress_value()==0,
        "Restoring current scenario did not reset the native progress");

    SendMessageW(scenario,CB_SETCURSEL,2,0);
    SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(scenario_id,CBN_SELCHANGE),
        reinterpret_cast<LPARAM>(scenario));pump();
    check(view.step_count()==1&&!control_shown(progress)&&
        !control_shown(label)&&progress_reading(view).empty()&&
        progress_value()==0,
        "An empty scenario exposed a misleading progress indicator");
    SendMessageW(scenario,CB_SETCURSEL,0,0);
    SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(scenario_id,CBN_SELCHANGE),
        reinterpret_cast<LPARAM>(scenario));pump();
    check(view.step_index()==0&&control_shown(progress)&&
        SendMessageW(progress,PBM_GETRANGE,FALSE,0)==6&&progress_value()==0,
        "Restoring original authored input did not recover its progress range");
    check(spec==authored,"Visual progress modified the authored simulation contract");

    for(const auto mode:{SimulationViewMode::array,SimulationViewMode::groups,
                         SimulationViewMode::candidates,SimulationViewMode::summary}) {
        auto other_spec=fixture(mode);
        SimulationView other(host,other_spec,"es");resize(other,840);
        check(!control_shown(GetDlgItem(other.window(),progress_id))&&
            !control_shown(GetDlgItem(other.window(),progress_label_id))&&
            progress_reading(other).empty(),
            "A non-walkthrough view invented a processed-element progress");
    }

    auto text_spec=fixture(SimulationViewMode::walkthrough);
    text_spec.text_values=true;text_spec.scenarios.clear();
    text_spec.values={std::string(""),std::string(" "),std::string(" ")};
    SimulationView text_view(host,text_spec,"es");resize(text_view,820);
    check(text_view.go_to_step(1)&&
        SendMessageW(GetDlgItem(text_view.window(),progress_id),PBM_GETPOS,0,0)==1&&
        text(text_view,progress_label_id)=="Elementos recorridos: 1 de 3",
        "Counting an empty text value changed the total element count");
    check(text_view.go_to_step(3)&&
        text(text_view,progress_label_id)=="Elementos recorridos: 2 de 3",
        "Counting a space-only value skipped an array position");
}
void counted_cell_emphasis(HWND host,const std::filesystem::path& captures) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    const auto authored=spec;
    SimulationView view(host,spec,"es");resize(view,1050);
    const auto canvas=GetDlgItem(view.window(),array_id);
    const auto initial=name(canvas);
    check(initial.find("Casilla contada ahora:")==std::string::npos,
        "The initial model state fabricated a counted element");

    check(view.go_to_step(4),"Cannot reach a calculated advance frame");
    const auto second_count=name(canvas);
    check(second_count.find("Casilla contada ahora: índice 2 = 3.")!=std::string::npos&&
        second_count.find("Casilla contada ahora: índice 3") ==std::string::npos,
        "The highlighted cell does not identify the current observation");
    const auto footer_when_counted=counted_cell_footer_pixels(view,2);
    const auto regions=view.reading_regions();
    const auto found=std::ranges::find_if(regions,[](const auto& region){
        return GetDlgCtrlID(region.target)==array_id;
    });
    check(found!=regions.end()&&found->source_text==second_count,
        "The counted-cell explanation is missing from native narration");
    if(!captures.empty())capture(view.window(),captures/"counted-cell-index-2.bmp");

    check(view.go_to_step(5),"Cannot reach the next calculated advance frame");
    const auto third_count=name(canvas);
    check(third_count.find("Casilla contada ahora: índice 3 = 3.")!=std::string::npos&&
        third_count.find("Casilla contada ahora: índice 2") ==std::string::npos,
        "Advancing kept the previous cell marked as the newly counted one");
    const auto footer_when_previous=counted_cell_footer_pixels(view,2);
    check(footer_when_counted!=footer_when_previous,
        "The counted-cell outline and non-color footer were not painted");
    if(!captures.empty())capture(view.window(),captures/"counted-cell-index-3.bmp");

    check(view.go_to_step(7)&&name(canvas).find("Casilla contada ahora:")==std::string::npos,
        "The new-maximum comparison pretended to count another element");
    check(view.go_to_step(9)&&name(canvas).find("Casilla contada ahora:")==std::string::npos,
        "A below-maximum decision pretended to count the last element again");
    check(view.go_to_step(view.step_count()-1)&&
        name(canvas).find("Casilla contada ahora:")==std::string::npos,
        "The terminal model state retained a stale counted-cell label");
    check(view.go_to_step(8)&&
        name(canvas).find("Casilla contada ahora: índice 5 = 10.")!=std::string::npos,
        "A new group's first observation did not focus its actual cell");

    view.set_text_scale(150);resize(view,360);
    bounds(view,"counted cell with zoom and multiple array rows");
    click_array_cell(view,4);
    check(view.step_index()==6&&
        name(canvas).find("Casilla contada ahora: índice 4 = 3.")!=std::string::npos,
        "Zoomed cell click did not show the correct current observation");
    if(!captures.empty())capture(view.window(),captures/"counted-cell-narrow-150.bmp");

    const auto scenario=GetDlgItem(view.window(),scenario_id);
    SendMessageW(scenario,CB_SETCURSEL,1,0);
    SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(scenario_id,CBN_SELCHANGE),
        reinterpret_cast<LPARAM>(scenario));pump();
    check(name(canvas).find("Casilla contada ahora:")==std::string::npos,
        "Scenario replacement kept the previous input's highlighted cell");
    click_array_cell(view,3);
    check(name(canvas).find("Casilla contada ahora: índice 3 = 9.")!=std::string::npos,
        "The tie scenario used a stale observed value or sorted index");
    SendMessageW(scenario,CB_SETCURSEL,2,0);
    SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(scenario_id,CBN_SELCHANGE),
        reinterpret_cast<LPARAM>(scenario));pump();
    check(name(canvas).find("Casilla contada ahora:")==std::string::npos&&
        !view.cell_bounds_in_canvas(0),
        "An empty scenario kept the last observation or a stale cell");

    auto words=fixture(SimulationViewMode::walkthrough);
    words.text_values=true;words.scenarios.clear();
    words.values={std::string(""),std::string(" "),std::string(" ")};
    SimulationView text_view(host,words,"es");resize(text_view,820);
    check(text_view.go_to_step(1)&&
        name(GetDlgItem(text_view.window(),array_id)).find(
            "Casilla contada ahora: índice 0 = \"\" (cadena vacía).")!=std::string::npos,
        "An empty text observation lost its unambiguous accessible value");
    check(text_view.go_to_step(3)&&
        name(GetDlgItem(text_view.window(),array_id)).find(
            "Casilla contada ahora: índice 1 = \" \" (1 espacio).")!=std::string::npos,
        "A space-only observation was confused with an empty string");

    for(const auto mode:{SimulationViewMode::array,SimulationViewMode::summary,
                         SimulationViewMode::groups,SimulationViewMode::candidates}){
        auto other=fixture(mode);
        SimulationView other_view(host,other,"es");resize(other_view,820);
        check(name(GetDlgItem(other_view.window(),array_id)).find(
            "Casilla contada ahora:")==std::string::npos,
            "A non-walkthrough view fabricated a newly read cell");
    }
    check(spec==authored,"Highlighting a counted cell modified authored curriculum");
}
void walkthrough_cell_selection(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    const auto authored=spec;
    const auto expected=build_simulation_trace(spec);
    int changes=0,layouts=0;
    SimulationCallbacks gestures{};
    gestures.changed=[&]{++changes;};
    gestures.layout_changed=[&]{++layouts;};
    gestures.passive_gesture=[](HWND,UINT message,WPARAM,LPARAM)->std::optional<LRESULT>{
        if(message==WM_LBUTTONDOWN||message==WM_LBUTTONUP)return LRESULT{0};
        return std::nullopt;
    };
    SimulationView view(host,spec,"es",gestures);
    resize(view,1050);
    check(view.step_index()==0&&view.cell_bounds_in_canvas(5).has_value()&&
        !view.cell_bounds_in_canvas(6).has_value(),
        "Walkthrough did not expose exact rectangles for its current data");
    const auto initial_key=view.reading_regions()[2].key;
    click_array_cell(view,3);
    check(view.step_index()==5&&expected.frames[5].phase==SimulationPhase::advance&&
        text(view,explanation_id)==expected.frames[5].explanation&&
        text(view,variables_id).find("inicio: 1\nfin (exclusivo): 4\nfrecuencia: 3")!=std::string::npos&&
        text(view,output_id)=="-8:1\n",
        "Index 3 must show its third observation, not a completed future decision");
    check(SendMessageW(GetDlgItem(view.window(),step_selector_id),CB_GETCURSEL,0,0)==5,
        "Click selection and keyboard step selector disagree");
    click_array_cell(view,5);
    check(view.step_index()==8&&expected.frames[8].phase==SimulationPhase::start&&
        text(view,output_id)=="-8:1\n3:4\n",
        "Last cell did not show its own start frame and prior output");
    click_array_cell(view,0,true);click_array_cell(view,0,false,true);
    check(view.step_index()==8,"Drag or Ctrl+click navigated the walkthrough");
    click_array_cell(view,0);
    check(view.step_index()==1&&expected.frames[1].phase==SimulationPhase::start&&
        text(view,output_id).empty(),"First cell retained future output");
    check(view.go_to_step(0)&&view.reading_regions()[2].key==initial_key,
        "Returning to initial frame did not restore its reading identity");
    view.set_text_scale(150);resize(view,360);bounds(view,"wrapped walkthrough selection");
    click_array_cell(view,4);
    check(view.step_index()==6&&text(view,explanation_id)==expected.frames[6].explanation&&
        text(view,variables_id).find("frecuencia: 4")!=std::string::npos&&
        text(view,output_id)=="-8:1\n",
        "Zoomed multirow cell selected another element or revealed future output");
    check(changes>=4&&changes==layouts&&spec==authored,
        "Cell exploration failed to update narration or mutated the authored model");
    const auto scenario=GetDlgItem(view.window(),scenario_id);
    SendMessageW(scenario,CB_SETCURSEL,1,0);
    SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(scenario_id,CBN_SELCHANGE),reinterpret_cast<LPARAM>(scenario));pump();
    check(view.step_index()==0&&view.cell_bounds_in_canvas(3).has_value()&&
        !view.cell_bounds_in_canvas(4).has_value(),
        "A shorter scenario retained stale cell geometry");
    click_array_cell(view,3);
    check(view.step_index()==5&&text(view,output_id)=="4:2\n"&&
        text(view,variables_id).find("frecuencia: 2")!=std::string::npos,
        "New scenario clicks used stale frames from the previous input");
    SendMessageW(scenario,CB_SETCURSEL,2,0);
    SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(scenario_id,CBN_SELCHANGE),reinterpret_cast<LPARAM>(scenario));pump();
    check(view.step_count()==1&&!view.cell_bounds_in_canvas(0).has_value(),
        "The empty array kept a clickable stale cell");
    const auto before=view.reading_regions();
    const auto canvas=GetDlgItem(view.window(),array_id);
    SendMessageW(canvas,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(10,10));
    SendMessageW(canvas,WM_LBUTTONUP,0,MAKELPARAM(10,10));pump();
    const auto after=view.reading_regions();
    check(view.step_index()==0&&after.size()==before.size()&&
        std::equal(before.begin(),before.end(),after.begin(),[](const auto& a,const auto& b){
            return a.key==b.key&&a.source_text==b.source_text;}),
        "An empty-array click fabricated a step or changed reading state");
}
// The author may describe a counted item using its index in the sorted copy
// and its index in the original input. Exercise the actual Win32 explanation,
// reading regions, mouse/keyboard navigation, scenarios and edited data.
void counted_source_origin_explanation(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    spec.values=numbers({7,3,7,2});
    spec.scenarios={{"empty","Sin datos",{}},
        {"reordered","Otra procedencia",numbers({3,1,3})}};
    spec.explanations.initial="Antes de contar {countedIndex}|{originIndex}.";
    spec.explanations.start="Se contó {countedIndex} desde {originIndex}: {value}.";
    spec.explanations.advance="Se contó {countedIndex} desde {originIndex}: {value}.";
    spec.explanations.new_maximum="Decisión {countedIndex}|{originIndex}.";
    spec.explanations.tie="Empate {countedIndex}|{originIndex}.";
    spec.explanations.below_maximum="Debajo {countedIndex}|{originIndex}.";
    spec.explanations.done="Fin {countedIndex}|{originIndex}.";
    spec.explanations.empty="Vacío {countedIndex}|{originIndex}.";
    const auto authored=spec;
    SimulationView view(host,spec,"es");resize(view,820);
    const auto narrated=[&](std::string_view expected) {
        const auto target=GetDlgItem(view.window(),explanation_id);
        check(target&&text(view,explanation_id)==expected,
            "The visible counted/origin explanation differs from the selected trace");
        bool found=false;
        for(const auto& region:view.reading_regions())
            if(region.target==target) {
                check(!found&&region.source_text==expected,
                    "The spoken explanation uses a stale counted/source index");
                found=true;
            }
        check(found,"The native reader cannot narrate the counted/source explanation");
    };
    check(view.step_index()==0&&view.step_count()==9,
        "The four original items did not produce the expected count/decision frames");
    narrated("Antes de contar |.");
    click(view,next_id);
    check(view.step_index()==1,"The first counted element is not an actual native step");
    narrated("Se contó 0 desde 3: 2.");
    check(name(GetDlgItem(view.window(),array_id)).find(
        "índice 0: 2 (origen índice 3)")!=std::string::npos,
        "The visible array index and its spoken original position disagree");
    check(view.go_to_step(2),"Cannot navigate to the first group decision");
    narrated("Decisión |.");
    check(view.go_to_step(5),"Cannot reach the first repeated value");
    narrated("Se contó 2 desde 0: 7.");
    click_array_cell(view,3);
    check(view.step_index()==6,
        "Clicking the next repeated element did not select its counting frame");
    narrated("Se contó 3 desde 2: 7.");
    check(view.go_to_step(7),"Cannot select the completed group decision");
    narrated("Decisión |.");
    check(view.go_to_step(8),"Cannot select the finished traversal");
    narrated("Fin |.");
    click(view,previous_id);
    check(view.step_index()==7,"Previous did not return to the completed decision");
    narrated("Decisión |.");
    click(view,previous_id);
    check(view.step_index()==6,"Previous did not recover the last counted element");
    narrated("Se contó 3 desde 2: 7.");

    const auto scenario=GetDlgItem(view.window(),scenario_id);
    check(scenario,"The scenario selector is missing");
    const auto choose=[&](int at) {
        check(SendMessageW(scenario,CB_SETCURSEL,at,0)!=CB_ERR,
            "The selected source-index scenario does not exist");
        SendMessageW(view.window(),WM_COMMAND,
            MAKEWPARAM(scenario_id,CBN_SELCHANGE),
            reinterpret_cast<LPARAM>(scenario));pump();
    };
    choose(1);
    check(view.step_index()==0&&view.step_count()==1,
        "An empty scenario retained another traversal's frame positions");
    narrated("Vacío |.");
    choose(2);
    check(view.step_index()==0&&view.step_count()==7,
        "A shorter scenario retained frames from the authored input");
    narrated("Antes de contar |.");
    check(view.go_to_step(1),"Cannot observe the first cell of a scenario");
    narrated("Se contó 0 desde 1: 1.");
    check(view.go_to_step(3),"Cannot observe a repeated scenario value");
    narrated("Se contó 1 desde 0: 3.");
    check(view.go_to_step(4),"Cannot observe the other repeated scenario value");
    narrated("Se contó 2 desde 2: 3.");

    const auto editor=GetDlgItem(view.window(),input_id);
    check(editor,"The source-index simulation has no editable input");
    set_edit_text(editor,"4\n2\n4");
    click(view,apply_id);
    check(view.step_index()==0&&view.step_count()==7,
        "Applying another valid array retained the old scenario's step");
    narrated("Antes de contar |.");
    check(view.go_to_step(1),"Cannot observe the first edited input");
    narrated("Se contó 0 desde 1: 2.");
    check(view.go_to_step(4),"Cannot observe the last edited repeated value");
    narrated("Se contó 2 desde 2: 4.");
    // Restore always belongs to the CURRENT selected scenario. Returning
    // to the initial authored dataset requires selecting scenario zero.
    click(view,restore_id);
    check(view.step_index()==0&&view.step_count()==7&&spec==authored,
        "Restore failed to recover the currently selected scenario's data");
    narrated("Antes de contar |.");
    check(view.go_to_step(4),"Restore did not recover the selected scenario's source mapping");
    narrated("Se contó 2 desde 2: 3.");
    choose(0);
    check(view.step_index()==0&&view.step_count()==9&&spec==authored,
        "Selecting initial data retained a previous scenario's source positions");
    narrated("Antes de contar |.");
    check(view.go_to_step(6),"Selecting initial data did not recover its source mapping");
    narrated("Se contó 3 desde 2: 7.");

    auto labeled=authored;
    labeled.text_values=true;
    labeled.values={std::string("patio"),std::string(""),std::string("patio")};
    labeled.scenarios.clear();
    SimulationView words(host,labeled,"es");resize(words,820);
    check(words.go_to_step(1)&&
        text(words,explanation_id)=="Se contó 0 desde 1: \"\" (cadena vacía)." &&
        words.go_to_step(4)&&
        text(words,explanation_id)=="Se contó 2 desde 2: \"patio\".",
        "A real text view confused an empty value or repeated label's source position");
}

// Progress is computed from the observed half-open range, not from the
// number of button presses. The same counts must appear in the RichEdit
// explanation, its narration source, and the output at each group decision.
void processed_remaining_progress_in_reader(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    spec.values=numbers({5,2,5});
    spec.scenarios={{"vacio","Colección vacía",{}}};
    spec.explanations.initial="Contados {processedCount}; quedan {remainingCount}.";
    spec.explanations.start="Contados {processedCount}; quedan {remainingCount}.";
    spec.explanations.advance="Contados {processedCount}; quedan {remainingCount}.";
    spec.explanations.new_maximum="Decisión: contados {processedCount}; quedan {remainingCount}; máximo previo {previousMaximum}.";
    spec.explanations.tie=spec.explanations.new_maximum;
    spec.explanations.below_maximum=spec.explanations.new_maximum;
    spec.explanations.done="Fin: contados {processedCount}; quedan {remainingCount}.";
    spec.explanations.empty="Vacío: contados {processedCount}; quedan {remainingCount}.";
    spec.output_template="{value}:{processedCount}/{remainingCount}";
    const auto authored=spec;
    SimulationView view(host,spec,"es");resize(view,820);
    const auto check_step=[&](std::size_t index,std::string_view explanation,
                              std::string_view output) {
        check(view.go_to_step(index),"Cannot select the calculated progress step");
        const auto target=GetDlgItem(view.window(),explanation_id);
        check(target&&text(view,explanation_id)==explanation&&
            text(view,output_id)==output,
            "The visible progress or stdout differs from the actual counted range");
        bool found=false;
        for(const auto& region:view.reading_regions())
            if(region.target==target){
                check(!found&&region.source_text==explanation,
                    "Narration reported a different processed/remaining count");
                found=true;
            }
        check(found,"The calculated progress has no reading region");
    };
    check(view.step_count()==7,
        "The three-element dataset lost its count and decision frames");
    check_step(0,"Contados 0; quedan 3.","");
    check_step(1,"Contados 1; quedan 2.","");
    check_step(2,"Decisión: contados 1; quedan 2; máximo previo 0.","2:1/2\n");
    check_step(3,"Contados 2; quedan 1.","2:1/2\n");
    check_step(4,"Contados 3; quedan 0.","2:1/2\n");
    check_step(5,"Decisión: contados 3; quedan 0; máximo previo 1.","2:1/2\n5:3/0\n");
    check_step(6,"Fin: contados 3; quedan 0.","2:1/2\n5:3/0\n");
    click(view,previous_id);
    check(view.step_index()==5,"Previous did not recover the completed group");
    check_step(4,"Contados 3; quedan 0.","2:1/2\n");

    const auto selector=GetDlgItem(view.window(),scenario_id);
    check(selector&&SendMessageW(selector,CB_SETCURSEL,1,0)!=CB_ERR,
        "The empty scenario is unavailable");
    SendMessageW(view.window(),WM_COMMAND,
        MAKEWPARAM(scenario_id,CBN_SELCHANGE),reinterpret_cast<LPARAM>(selector));
    pump();
    check(view.step_count()==1,
        "The empty scenario retained a count from a previous input");
    check_step(0,"Vacío: contados 0; quedan 0.","");

    check(SendMessageW(selector,CB_SETCURSEL,0,0)!=CB_ERR,
        "Cannot return to the original progress dataset");
    SendMessageW(view.window(),WM_COMMAND,
        MAKEWPARAM(scenario_id,CBN_SELCHANGE),reinterpret_cast<LPARAM>(selector));
    pump();
    check(view.step_count()==7,"The original dataset did not restore its count frames");
    const auto editor=GetDlgItem(view.window(),input_id);
    check(editor,"The progress fixture has no editable array input");
    set_edit_text(editor,"4\n4");
    click(view,apply_id);
    check(view.step_count()==5&&view.step_index()==0,
        "Applying a smaller dataset retained the previous group count");
    check_step(1,"Contados 1; quedan 1.","");
    check_step(2,"Contados 2; quedan 0.","");
    check_step(3,"Decisión: contados 2; quedan 0; máximo previo 0.","4:2/0\n");
    check_step(4,"Fin: contados 2; quedan 0.","4:2/0\n");
    click(view,restore_id);
    check(view.step_index()==0&&view.step_count()==7&&spec==authored,
        "Restore modified the authored values or retained edited progress");
    check_step(1,"Contados 1; quedan 2.","");
    check_step(6,"Fin: contados 3; quedan 0.","2:1/2\n5:3/0\n");
}

void array_count_caption_uses_correct_number(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    spec.values=numbers({8});
    spec.scenarios={{"empty","Sin elementos",{}},
        {"reorder","Dos valores",numbers({8,2})}};
    const auto authored=spec;
    SimulationView view(host,spec,"es");resize(view,820);
    const auto caption=[&]{return text(view,array_label_id);};
    const auto narrated_caption=[](const SimulationView& current,std::string_view caption) {
        const auto label=GetDlgItem(current.window(),array_label_id);
        const auto regions=current.reading_regions();
        return label&&std::ranges::any_of(regions,[&](const auto& region){
            return region.target==label&&region.source_text==caption;
        });
    };
    check(caption()=="Datos ordenados · 1 elemento" &&
        narrated_caption(view,caption()),
        "A single item retained a plural caption or a different narrated label");
    const auto selector=GetDlgItem(view.window(),scenario_id);
    check(selector,"The array-count caption lost its scenario selector");
    const auto choose=[&](int index) {
        check(SendMessageW(selector,CB_SETCURSEL,index,0)!=CB_ERR,
            "The array-count scenario is missing");
        SendMessageW(view.window(),WM_COMMAND,
            MAKEWPARAM(scenario_id,CBN_SELCHANGE),
            reinterpret_cast<LPARAM>(selector));
        pump();
    };
    choose(1);
    check(caption()=="Datos ordenados · 0 elementos"&&view.step_count()==1,
        "An empty scenario retained a nonzero array count");
    choose(2);
    check(caption()=="Datos ordenados · copia ordenada · 2 elementos",
        "A sorted two-item scenario lost its copied-array label or plural");
    set_edit_text(GetDlgItem(view.window(),input_id),"8");
    click(view,apply_id);
    check(caption()=="Datos ordenados · 1 elemento"&&view.step_count()==4,
        "Applying a single item left the earlier scenario count visible");
    click(view,restore_id);
    check(caption()=="Datos ordenados · copia ordenada · 2 elementos",
        "Restoring the scenario failed to recover the two-item caption");
    choose(0);
    check(caption()=="Datos ordenados · 1 elemento"&&spec==authored,
        "Returning to the authored dataset changed its single-item count");

    auto labels=fixture(SimulationViewMode::walkthrough);
    labels.text_values=true;labels.scenarios.clear();
    labels.values={std::string("")};
    SimulationView words(host,labels,"es");resize(words,820);
    check(text(words,array_label_id)=="Datos ordenados · 1 elemento"&&
        narrated_caption(words,text(words,array_label_id)),
        "The empty text value was confused with zero elements or a plural count");
}

void original_order_comparison(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    const auto authored=spec;
    SimulationView view(host,spec,"es");resize(view,820);
    const auto preview=GetDlgItem(view.window(),original_order_id);
    check(preview&&control_shown(preview),"Sorting did not expose the source input");
    const auto initial=text(view,original_order_id);
    check(initial.find("Entrada aplicada antes de ordenar")!=std::string::npos&&
        initial.find("índice 0: 10")!=std::string::npos&&
        initial.find("índice 1: 3")!=std::string::npos&&
        initial.find("índice 2: -8")!=std::string::npos&&
        name(GetDlgItem(view.window(),array_id)).find("índice 0: -8 (origen índice 2)")!=std::string::npos&&
        name(GetDlgItem(view.window(),array_id)).find("índice 1: 3 (origen índice 1)")!=std::string::npos&&
        name(GetDlgItem(view.window(),array_id)).find("índice 2: 3 (origen índice 3)")!=std::string::npos&&
        name(GetDlgItem(view.window(),array_id)).find("índice 3: 3 (origen índice 4)")!=std::string::npos&&
        name(GetDlgItem(view.window(),array_id)).find("índice 4: 3 (origen índice 5)")!=std::string::npos&&
        name(GetDlgItem(view.window(),array_id)).find("índice 5: 10 (origen índice 0)")!=std::string::npos,
        "Stable sorting failed to preserve source positions for equal values");
    const auto reading_key=[&](const SimulationView& current) {
        for(const auto& region:current.reading_regions())
            if(region.key.find("/original-order")!=std::string::npos)return region.key;
        return std::string{};
    };
    const auto initial_key=reading_key(view);
    check(!initial_key.empty(),"The source comparison is absent from current narration");
    check(view.go_to_step(view.step_count()-1)&&reading_key(view)==initial_key&&
        text(view,original_order_id)==initial,
        "Stepping changed the applied source or reidentified its narration");
    resize(view,360);bounds(view,"narrow source order");
    set_edit_text(GetDlgItem(view.window(),input_id),"1\n2\n3");
    click(view,apply_id);resize(view,360);
    check(!control_shown(preview)&&text(view,original_order_id).empty()&&
        reading_key(view).empty()&&
        name(GetDlgItem(view.window(),array_id)).find("índice 0: 1")!=std::string::npos&&
        name(GetDlgItem(view.window(),array_id)).find("origen índice")==std::string::npos,
        "Already sorted input retained a redundant source comparison or mapping");
    set_edit_text(GetDlgItem(view.window(),input_id),"3\n1\n3");
    click(view,apply_id);resize(view,820);
    const auto edited=text(view,original_order_id);
    check(control_shown(preview)&&edited.find("índice 0: 3")!=std::string::npos&&
        edited.find("índice 1: 1")!=std::string::npos&&
        name(GetDlgItem(view.window(),array_id)).find("índice 0: 1 (origen índice 1)")!=std::string::npos&&
        name(GetDlgItem(view.window(),array_id)).find("índice 1: 3 (origen índice 0)")!=std::string::npos&&
        name(GetDlgItem(view.window(),array_id)).find("índice 2: 3 (origen índice 2)")!=std::string::npos&&
        reading_key(view)!=initial_key,
        "Edited source positions or comparison did not update with applied input");
    click(view,restore_id);resize(view,820);
    check(text(view,original_order_id)==initial&&reading_key(view)==initial_key&&spec==authored&&
        name(GetDlgItem(view.window(),array_id)).find("índice 0: -8 (origen índice 2)")!=std::string::npos,
        "Restore did not recover the original comparison or stable source positions");
    const auto scenario=GetDlgItem(view.window(),scenario_id);
    SendMessageW(scenario,CB_SETCURSEL,1,0);
    SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(scenario_id,CBN_SELCHANGE),
        reinterpret_cast<LPARAM>(scenario));pump();
    check(text(view,original_order_id).find("índice 0: 9")!=std::string::npos&&
        text(view,original_order_id).find("índice 1: 4")!=std::string::npos&&
        name(GetDlgItem(view.window(),array_id)).find("índice 0: 4 (origen índice 1)")!=std::string::npos&&
        name(GetDlgItem(view.window(),array_id)).find("índice 1: 4 (origen índice 3)")!=std::string::npos&&
        name(GetDlgItem(view.window(),array_id)).find("índice 2: 9 (origen índice 0)")!=std::string::npos&&
        name(GetDlgItem(view.window(),array_id)).find("índice 3: 9 (origen índice 2)")!=std::string::npos,
        "The scenario selector retained a previous stable-sort mapping");
    SendMessageW(scenario,CB_SETCURSEL,2,0);
    SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(scenario_id,CBN_SELCHANGE),
        reinterpret_cast<LPARAM>(scenario));pump();
    check(!control_shown(preview)&&reading_key(view).empty()&&
        view.step_count()==1&&
        name(GetDlgItem(view.window(),array_id)).find("origen índice")==std::string::npos,
        "Empty data retained an obsolete source comparison or cell mapping");

    auto strings=fixture(SimulationViewMode::summary);
    strings.text_values=true;strings.editable=false;strings.scenarios.clear();
    strings.values={std::string(" "),std::string(""),std::string("patio")};
    SimulationView text_view(host,strings,"es");resize(text_view,650);
    check(control_shown(GetDlgItem(text_view.window(),original_order_id))&&
        text(text_view,original_order_id).find("índice 0: \" \" (1 espacio)")!=std::string::npos&&
        text(text_view,original_order_id).find("índice 1: \"\" (cadena vacía)")!=std::string::npos&&
        name(GetDlgItem(text_view.window(),array_id)).find("índice 0: \"\" (cadena vacía) (origen índice 1)")!=std::string::npos&&
        name(GetDlgItem(text_view.window(),array_id)).find("índice 1: \" \" (1 espacio) (origen índice 0)")!=std::string::npos,
        "Text sorting lost original positions for empty or whitespace-only values");

    auto no_sort=fixture(SimulationViewMode::array);no_sort.sort=false;
    no_sort.values=numbers({-8,3,3,10});no_sort.scenarios.clear();
    SimulationView unchanged(host,no_sort,"es");resize(unchanged,650);
    check(!control_shown(GetDlgItem(unchanged.window(),original_order_id))&&
        text(unchanged,original_order_id).empty()&&
        name(GetDlgItem(unchanged.window(),array_id)).find("origen índice")==std::string::npos,
        "Unsorted mode fabricated an ordering comparison or source mapping");

    auto many=fixture(SimulationViewMode::summary);many.scenarios.clear();
    many.values.clear();for(std::int64_t value=63;value>=0;--value)many.values.emplace_back(value);
    SimulationView long_view(host,many,"es");resize(long_view,360);bounds(long_view,"long original comparison");
    const auto long_preview=GetDlgItem(long_view.window(),original_order_id);
    check(control_shown(long_preview)&&
        (GetWindowLongPtrW(long_preview,GWL_STYLE)&WS_TABSTOP)!=0&&
        text(long_view,original_order_id).find("índice 63: 0")!=std::string::npos&&
        name(GetDlgItem(long_view.window(),array_id)).find("índice 0: 0 (origen índice 63)")!=std::string::npos&&
        name(GetDlgItem(long_view.window(),array_id)).find("índice 63: 63 (origen índice 0)")!=std::string::npos,
        "Long source comparison or its per-cell source mapping is incomplete");
}

void original_order_reading_session(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    spec.values.clear();
    for(std::int64_t value=63;value>=0;--value)
        spec.values.emplace_back(value);
    spec.scenarios={{"identical","Mismo origen, otro escenario",spec.values}};
    const auto authored=spec;
    SimulationView view(host,spec,"es");
    resize(view,800);
    const auto original=GetDlgItem(view.window(),original_order_id);
    const auto selector=GetDlgItem(view.window(),scenario_id);
    const auto editor=GetDlgItem(view.window(),input_id);
    check(original&&selector&&editor,"Missing source comparison controls");
    const auto expected=text(view,original_order_id);
    check(expected.find("índice 63: 0")!=std::string::npos,
        "The long source comparison is incomplete");

    int rewrites=0;
    const auto probe=[](HWND control,UINT message,WPARAM wp,LPARAM lp,
            UINT_PTR,DWORD_PTR raw)->LRESULT {
        if(message==EM_STREAMIN)++*reinterpret_cast<int*>(raw);
        return DefSubclassProc(control,message,wp,lp);
    };
    constexpr UINT_PTR probe_id=0x53494d4f;
    check(SetWindowSubclass(original,probe,probe_id,
        reinterpret_cast<DWORD_PTR>(&rewrites))!=FALSE,
        "Cannot inspect original-order RichEdit document streaming");
    struct ProbeGuard {
        HWND control;SUBCLASSPROC callback;UINT_PTR id;
        ~ProbeGuard(){if(IsWindow(control))RemoveWindowSubclass(control,callback,id);}
    } guard{original,probe,probe_id};

    const CHARRANGE selected{0,4};
    SendMessageW(original,EM_EXSETSEL,0,reinterpret_cast<LPARAM>(&selected));
    SendMessageW(original,WM_VSCROLL,MAKEWPARAM(SB_BOTTOM,0),0);
    const auto earlier=scroll_state(original);
    check(earlier.position.y>0&&earlier.first>0&&
        earlier.selection.cpMin==selected.cpMin&&
        earlier.selection.cpMax==selected.cpMax,
        "Cannot prepare a selected earlier source with a scrolled original-order panel");
    // Advancing or reviewing decisions changes the trace's current output,
    // but it never changes the original input's order or source indices.
    check(view.go_to_step(1)&&view.go_to_step(2)&&
          view.go_to_step(3)&&view.go_to_step(1),
        "Cannot navigate the same source trace for original-order preservation");
    const auto kept=scroll_state(original);
    check(rewrites==0&&kept.position.y==earlier.position.y&&
        kept.selection.cpMin==selected.cpMin&&
        kept.selection.cpMax==selected.cpMax&&
        text(view,original_order_id)==expected,
        "Stepping reconstructed the source RichEdit or lost the learner's selection");

    // A learner may read the middle of the source rather than its final
    // line. Step changes must not snap that reading position to the top or end.
    SendMessageW(original,WM_VSCROLL,MAKEWPARAM(SB_TOP,0),0);
    SendMessageW(original,EM_LINESCROLL,0,10);
    const auto middle=scroll_state(original);
    check(middle.position.y>0&&middle.position.y<earlier.position.y&&
        middle.selection.cpMin==selected.cpMin&&middle.selection.cpMax==selected.cpMax,
        "Cannot prepare a mid-document original-order reading position");
    check(view.go_to_step(4)&&view.go_to_step(5),
        "Cannot move between two frames of the same source");
    const auto retained_middle=scroll_state(original);
    check(retained_middle.position.y==middle.position.y&&
        retained_middle.first==middle.first&&
        retained_middle.selection.cpMin==selected.cpMin&&
        retained_middle.selection.cpMax==selected.cpMax&&rewrites==0,
        "A step update moved a mid-document source reader without new data");
    SendMessageW(original,WM_VSCROLL,MAKEWPARAM(SB_BOTTOM,0),0);

    // Font, DPI and width changes must independently preserve the long
    // original-order panel, not only the calculated stdout RichEdit.
    const auto still_at_end=[&](const char* reason){
        const auto now=scroll_state(original);
        const bool retained=now.has_range&&now.vertical.nPage>0&&
            now.vertical.nPos>=std::max(now.vertical.nMin,
                now.vertical.nMax-static_cast<int>(now.vertical.nPage))&&
            now.selection.cpMin==selected.cpMin&&
            now.selection.cpMax==selected.cpMax&&
            text(view,original_order_id)==expected&&rewrites==0;
        if(!retained)std::cerr<<"ORIGINAL_ORDER "<<reason<<": "<<scroll_description(now)
            <<" expectedSelection=["<<selected.cpMin<<','<<selected.cpMax<<"] rewrites="<<rewrites<<'\n';
        check(retained,reason);
    };
    view.set_text_scale(150);resize(view,800);
    still_at_end("Zoom lost the selected bottom of the original-order preview");
    resize(view,420);
    still_at_end("Narrow reflow moved the original-order preview away from its end");
    resize(view,800);
    still_at_end("Widening the reader lost the original-order preview");
    SendMessageW(view.window(),WM_DPICHANGED_AFTERPARENT,0,0);pump();
    resize(view,800);
    still_at_end("A DPI rebase lost the original-order selection or reading position");
    view.set_text_scale(100);resize(view,800);
    still_at_end("Restoring the original zoom changed its reading context");

    // Re-selecting an equivalent scenario is still a different reading
    // session. Identical displayed source text must not inherit old scroll.
    check(SendMessageW(selector,CB_SETCURSEL,1,0)!=CB_ERR,
        "The duplicate source scenario is unavailable");
    SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(scenario_id,CBN_SELCHANGE),
        reinterpret_cast<LPARAM>(selector));pump();
    const auto reset=scroll_state(original);
    check(rewrites==1&&text(view,original_order_id)==expected&&
        reset.first==0&&reset.position.y==0&&
        reset.selection.cpMin==0&&reset.selection.cpMax==0&&
        view.step_index()==0&&spec==authored,
        "A separate scenario retained the previous original-source reading session");

    // A rejected editor draft never becomes a new source. Its error
    // message may update the page, but it must not reset source reading.
    SendMessageW(original,EM_EXSETSEL,0,reinterpret_cast<LPARAM>(&selected));
    SendMessageW(original,WM_VSCROLL,MAKEWPARAM(SB_BOTTOM,0),0);
    const auto before_rejection=scroll_state(original);
    set_edit_text(editor,"no_es_entero");
    click(view,apply_id);
    const auto after_rejection=scroll_state(original);
    check(!text(view,error_id).empty()&&rewrites==1&&
        after_rejection.position.y==before_rejection.position.y&&
        after_rejection.selection.cpMin==selected.cpMin&&
        after_rejection.selection.cpMax==selected.cpMax&&
        text(view,original_order_id)==expected&&spec==authored,
        "Rejected input rebuilt the original source or lost its reading position");

    // Reapply exactly the same values and source order. Its data fingerprint
    // and scenario are unchanged, but Apply starts a new reading session.
    // Unlike a failed attempt, it must not inherit an old RichEdit viewport.
    set_edit_text(editor,simulation_input_text(spec.values));
    click(view,apply_id);
    const auto reapplied=scroll_state(original);
    check(rewrites==2&&text(view,error_id).empty()&&
        text(view,original_order_id)==expected&&
        reapplied.first==0&&reapplied.position.y==0&&
        reapplied.selection.cpMin==0&&reapplied.selection.cpMax==0&&
        view.step_index()==0&&spec==authored,
        "Reapplying identical data inherited a previous original-order reading session");

    // The same requirement holds for Restore, not just the Apply button.
    SendMessageW(original,EM_EXSETSEL,0,reinterpret_cast<LPARAM>(&selected));
    SendMessageW(original,WM_VSCROLL,MAKEWPARAM(SB_BOTTOM,0),0);
    click(view,restore_id);
    const auto restored=scroll_state(original);
    check(rewrites==3&&restored.first==0&&restored.position.y==0&&
        restored.selection.cpMin==0&&restored.selection.cpMax==0&&
        text(view,original_order_id)==expected&&spec==authored,
        "Restoring identical authored data inherited the previous source selection");
}


void repeated_step_explanation_preserves_native_reading(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    // Two different computed frames can intentionally explain the same
    // operation. Their native text must not be streamed again just because
    // the model's step index advances.
    std::string repeated;
    for(int i=0;i<40;++i)
        repeated+="Lectura estable del grupo, línea "+std::to_string(i)+".\n";
    spec.explanations.start=repeated;
    spec.explanations.advance=repeated;
    const auto authored=spec;
    SimulationView view(host,spec,"es");resize(view,820);
    check(view.go_to_step(3),
        "Cannot prepare the first step of a group with repeated explanation");
    const auto explanation=GetDlgItem(view.window(),explanation_id);
    check(explanation&&text(view,explanation_id)==repeated,
        "The authored repeated explanation was not presented");
    int streams=0;
    const auto probe=[](HWND child,UINT message,WPARAM wp,LPARAM lp,
            UINT_PTR,DWORD_PTR raw)->LRESULT{
        if(message==EM_STREAMIN)++*reinterpret_cast<int*>(raw);
        return DefSubclassProc(child,message,wp,lp);
    };
    constexpr UINT_PTR hook_id=0x53494558;
    check(SetWindowSubclass(explanation,probe,hook_id,
        reinterpret_cast<DWORD_PTR>(&streams))!=FALSE,
        "Cannot count native explanation text replacements");
    struct Unhook {
        HWND child;SUBCLASSPROC callback;UINT_PTR id;
        ~Unhook(){if(IsWindow(child))RemoveWindowSubclass(child,callback,id);}
    } guard{explanation,probe,hook_id};

    const CHARRANGE selection{4,15};
    SendMessageW(explanation,EM_EXSETSEL,0,reinterpret_cast<LPARAM>(&selection));
    SendMessageW(explanation,WM_VSCROLL,MAKEWPARAM(SB_TOP,0),0);
    SendMessageW(explanation,EM_LINESCROLL,0,8);
    const auto earlier=scroll_state(explanation);
    check(earlier.first>0&&
        earlier.selection.cpMin==selection.cpMin&&
        earlier.selection.cpMax==selection.cpMax,
        "Cannot establish a separately selected and scrolled explanation");
    for(const std::size_t step:std::array<std::size_t,3>{4,5,6}){
        check(view.go_to_step(step),"Cannot advance through the repeated group explanation");
        const auto current=scroll_state(explanation);
        check(streams==0&&text(view,explanation_id)==repeated&&
            current.first==earlier.first&&
            current.selection.cpMin==selection.cpMin&&
            current.selection.cpMax==selection.cpMax,
            "An unchanged explanation was retransmitted or moved its reading selection");
    }
    check(view.go_to_step(7)&&streams==1&&
        text(view,explanation_id)!=repeated,
        "A changed computed explanation was not rendered");
    check(view.go_to_step(3)&&streams==2&&
        text(view,explanation_id)==repeated,
        "Returning to earlier explanation did not restore its content");
    check(view.go_to_step(4)&&streams==2,
        "Revisiting an identical explanation sent another native text stream");

    // A zoom or DPI rebase has to re-stream the explanation's formatting.
    // Unlike step changes, the text and its current reading position still
    // belong to the same passage. Keep the selected characters and the
    // logical line being examined, even after a narrow-width wrap.
    const CHARRANGE reading_selection{4,15};
    SendMessageW(explanation,EM_EXSETSEL,0,
        reinterpret_cast<LPARAM>(&reading_selection));
    SendMessageW(explanation,WM_VSCROLL,MAKEWPARAM(SB_TOP,0),0);
    SendMessageW(explanation,EM_LINESCROLL,0,9);
    const auto reading_start=scroll_state(explanation);
    const auto first_visible_character=[&]{
        const auto first=SendMessageW(explanation,EM_GETFIRSTVISIBLELINE,0,0);
        return SendMessageW(explanation,EM_LINEINDEX,static_cast<WPARAM>(first),0);
    };
    const auto reading_character=first_visible_character();
    check(reading_start.first>0&&reading_character>0&&
        reading_start.selection.cpMin==reading_selection.cpMin&&
        reading_start.selection.cpMax==reading_selection.cpMax,
        "Cannot prepare a selected, separately scrolled explanation before reflow");
    const auto remains_visible=[&](const char* failure){
        const auto current=scroll_state(explanation);
        const auto anchor_line=SendMessageW(explanation,EM_EXLINEFROMCHAR,0,
            static_cast<LPARAM>(reading_character));
        const bool preserved=current.first>0&&anchor_line>=current.first&&
            anchor_line<=current.first+1&&
            current.selection.cpMin==reading_selection.cpMin&&
            current.selection.cpMax==reading_selection.cpMax&&
            text(view,explanation_id)==repeated&&spec==authored;
        if(!preserved)
            std::cerr<<"Explanation reflow: "<<failure
                <<"; anchor_char="<<reading_character
                <<"; anchor_line="<<anchor_line
                <<"; before="<<scroll_description(reading_start)
                <<"; after="<<scroll_description(current)<<'\n';
        check(preserved,failure);
    };

    // A real typography change must invalidate the content cache even when
    // the explanation string is identical to its previous value.
    view.set_text_scale(125);resize(view,820);
    check(streams==3&&rich_edit_scale(explanation)==125&&
        text(view,explanation_id)==repeated&&spec==authored,
        "A real zoom failed to refresh the explanation's native formatting");
    remains_visible("Zooming repeated explanation lost its selected or visible text");
    check(view.go_to_step(5)&&streams==3,
        "The post-zoom step re-streamed an unchanged explanation");
    remains_visible("Revisiting an unchanged explanation after zoom moved its reading");
    SendMessageW(view.window(),WM_DPICHANGED_AFTERPARENT,0,0);pump(host);
    resize(view,820);
    check(streams==4&&rich_edit_scale(explanation)==125&&
        text(view,explanation_id)==repeated&&spec==authored,
        "A DPI rebase did not invalidate the explanation's text-format cache");
    remains_visible("DPI rebase lost the explanation's selected or visible line");
    resize(view,340);
    remains_visible("Narrow-width reflow lost the explanation's reading context");
    resize(view,820);
    remains_visible("Restoring wide layout lost the explanation's reading context");
}

void static_simulation_text_is_not_restreamed(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    const auto original=spec;
    SimulationView view(host,spec,"es");resize(view,820);
    constexpr int static_title_id=100,static_description_id=101;
    const auto title=GetDlgItem(view.window(),static_title_id);
    const auto description=GetDlgItem(view.window(),static_description_id);
    const auto editor=GetDlgItem(view.window(),input_id);
    check(title&&description&&editor,"Static simulation prose controls are missing");
    const auto title_text=text(view,static_title_id);
    const auto description_text=text(view,static_description_id);
    struct Counts {int title=0,description=0;} streams;
    const auto probe=[](HWND control,UINT message,WPARAM wp,LPARAM lp,
            UINT_PTR,DWORD_PTR data)->LRESULT{
        if(message==EM_STREAMIN)++*reinterpret_cast<int*>(data);
        return DefSubclassProc(control,message,wp,lp);
    };
    constexpr UINT_PTR title_probe=0x53495431,description_probe=0x53495432;
    check(SetWindowSubclass(title,probe,title_probe,
        reinterpret_cast<DWORD_PTR>(&streams.title))!=FALSE,
        "Cannot observe the native simulation title");
    struct Guard {HWND title,description;SUBCLASSPROC callback;UINT_PTR title_id,description_id;
        ~Guard(){if(IsWindow(title))RemoveWindowSubclass(title,callback,title_id);
            if(IsWindow(description))RemoveWindowSubclass(description,callback,description_id);}
    } guard{title,description,probe,title_probe,description_probe};
    check(SetWindowSubclass(description,probe,description_probe,
        reinterpret_cast<DWORD_PTR>(&streams.description))!=FALSE,
        "Cannot observe the native simulation description");
    CHARRANGE selection{1,4},after{};
    SendMessageW(description,EM_EXSETSEL,0,reinterpret_cast<LPARAM>(&selection));
    const auto unchanged=[&](const char* reason){
        SendMessageW(description,EM_EXGETSEL,0,reinterpret_cast<LPARAM>(&after));
        check(streams.title==0&&streams.description==0&&
            after.cpMin==selection.cpMin&&after.cpMax==selection.cpMax&&
            text(view,static_title_id)==title_text&&
            text(view,static_description_id)==description_text&&spec==original,reason);
    };
    check(view.go_to_step(1)&&view.go_to_step(2)&&view.go_to_step(3)&&
        view.go_to_step(0),"Cannot navigate the native walkthrough");
    unchanged("Navigating the model re-streamed static prose or lost selection");
    set_edit_text(editor,"no_es_un_entero");
    click(view,apply_id);
    check(!text(view,error_id).empty(),"Could not trigger an invalid edit");
    unchanged("A rejected draft re-streamed static authored prose");
    set_edit_text(editor,"1\n2\n3");click(view,apply_id);
    check(text(view,error_id).empty()&&view.step_index()==0,
        "Cannot apply a valid source after an invalid draft");
    unchanged("A changed model input re-streamed unchanged static prose");

    // The cache is invalidated for real typographic changes. It does not
    // merely suppress every future update or freeze the initial zoom.
    view.set_text_scale(125);resize(view,820);
    check(streams.title==1&&streams.description==1&&
        rich_edit_scale(title)==125&&rich_edit_scale(description)==125,
        "A confirmed new scale did not refresh static RichEdit formatting");
    check(view.go_to_step(1)&&view.go_to_step(2),
        "Cannot resume the model at the new text scale");
    check(streams.title==1&&streams.description==1,
        "Static prose was re-streamed on each step after a zoom");
    SendMessageW(view.window(),WM_DPICHANGED_AFTERPARENT,0,0);pump(host);
    resize(view,820);
    check(streams.title==2&&streams.description==2&&
        rich_edit_scale(title)==125&&rich_edit_scale(description)==125,
        "A native DPI rebase did not refresh the static text once");
    if(!reader_theme::palette(view.window()).high_contrast){
        const auto base_accent=reader_theme::palette(view.window()).accent;
        const COLORREF changed_accent=base_accent==RGB(1,2,3)?RGB(3,2,1):RGB(1,2,3);
        reader_theme::set_accent(view.window(),changed_accent);
        check(view.go_to_step(3)&&streams.title==3&&streams.description==3,
            "A confirmed appearance change failed to refresh static prose");
        check(view.go_to_step(4)&&streams.title==3&&streams.description==3,
            "A normal step re-streamed prose after the appearance change");
        reader_theme::set_accent(view.window(),std::nullopt);
        check(view.go_to_step(0)&&streams.title==4&&streams.description==4,
            "Restoring the inherited appearance did not refresh static prose");
    }
}


void silent_richedit_explanation_stream_cannot_commit_step(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    const auto authored=spec;
    SimulationView view(host,spec,"es");resize(view,820);
    const auto explanation=GetDlgItem(view.window(),explanation_id);
    const auto error_control=GetDlgItem(view.window(),error_id);
    check(explanation&&error_control,
        "Missing native explanation and error controls for silent stream rejection");
    const auto previous_text=text(view,explanation_id);
    const auto expected_next=build_simulation_trace(spec).frames.at(1).explanation;
    check(previous_text!=expected_next,
        "A silent RichEdit replacement needs genuinely different frame explanations");
    const auto previous_array=name(GetDlgItem(view.window(),array_id));
    const auto previous_output=text(view,output_id);
    const auto previous_steps=view.step_count();
    const auto previous_regions=view.reading_regions();

    struct StreamProbe {int streams=0,skipped=0;} probe;
    const auto skip_once=[](HWND child,UINT message,WPARAM wp,LPARAM lp,
            UINT_PTR,DWORD_PTR raw)->LRESULT{
        auto& state=*reinterpret_cast<StreamProbe*>(raw);
        if(message==EM_STREAMIN){
            ++state.streams;
            if(!state.skipped){++state.skipped;return 0;}
        }
        return DefSubclassProc(child,message,wp,lp);
    };
    constexpr UINT_PTR hook_id=0x53495354;
    check(SetWindowSubclass(explanation,skip_once,hook_id,
        reinterpret_cast<DWORD_PTR>(&probe))!=FALSE,
        "Cannot intercept the simulation explanation RichEdit stream");
    struct Unhook {
        HWND child;SUBCLASSPROC proc;UINT_PTR id;
        ~Unhook(){if(IsWindow(child))RemoveWindowSubclass(child,proc,id);}
    } guard{explanation,skip_once,hook_id};

    // An EM_STREAMIN that silently leaves the old document in place must
    // reject the new computed step. The recovery may stream the previous
    // explanation, but it may not claim that a different explanation is shown.
    const auto accepted=view.go_to_step(1);
    const auto diagnostic=text(view,error_id);
    check(!accepted&&probe.skipped==1&&probe.streams>=2&&
        view.step_index()==0&&view.step_count()==previous_steps&&
        text(view,explanation_id)==previous_text&&
        text(view,output_id)==previous_output&&
        name(GetDlgItem(view.window(),array_id))==previous_array&&
        diagnostic.find("No se pudo cambiar el paso.")!=std::string::npos&&
        diagnostic.find("RichEdit no conservó el texto de presentación.")!=std::string::npos&&
        spec==authored,
        "A silently rejected RichEdit explanation stream was committed or hid its cause");
    check(std::ranges::any_of(view.reading_regions(),[&](const auto& region){
        return region.target==error_control&&region.source_text==diagnostic;
    }),"A silently rejected explanation was not reported to accessible narration");
    for(const auto& old:previous_regions){
        if(old.target==error_control)continue;
        const auto regions=view.reading_regions();
        const auto current=std::ranges::find_if(regions,[&](const auto& item){
            return item.target==old.target;
        });
        check(current!=regions.end()&&current->key==old.key&&
            current->source_text==old.source_text,
            "A rejected explanation changed an unrelated calculated narration");
    }

    // The one-shot fault is gone. The next navigation must present the exact
    // new explanation and clear only the transient error.
    check(view.go_to_step(1)&&probe.streams>=3&&
        view.step_index()==1&&text(view,explanation_id)==expected_next&&
        text(view,error_id).empty()&&spec==authored,
        "After a silent RichEdit rejection, a valid retry did not refresh its explanation");
}

void silent_richedit_stdout_stream_cannot_commit_step(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    const auto authored=spec;
    SimulationView view(host,spec,"es");resize(view,820);
    check(view.go_to_step(6),
        "Cannot prepare the completed group boundary for a silent stdout rejection");
    const auto previous_step=view.step_index(),previous_count=view.step_count();
    const auto previous_output=text(view,output_id);
    const auto previous_array=name(GetDlgItem(view.window(),array_id));
    const auto output=GetDlgItem(view.window(),output_id);
    const auto warning=GetDlgItem(view.window(),error_id);
    check(output&&warning&&previous_output=="-8:1\n",
        "The native stdout rejection needs an already applied line");

    const CHARRANGE selection{0,4};
    SendMessageW(output,EM_EXSETSEL,0,reinterpret_cast<LPARAM>(&selection));
    struct StreamFault {int streams=0,ignored=0;} fault;
    const auto skip_once=[](HWND child,UINT message,WPARAM wp,LPARAM lp,
            UINT_PTR,DWORD_PTR raw)->LRESULT{
        auto& state=*reinterpret_cast<StreamFault*>(raw);
        if(message==EM_STREAMIN){
            ++state.streams;
            if(!state.ignored){++state.ignored;return 0;}
        }
        return DefSubclassProc(child,message,wp,lp);
    };
    constexpr UINT_PTR hook_id=0x53534F54;
    check(SetWindowSubclass(output,skip_once,hook_id,
        reinterpret_cast<DWORD_PTR>(&fault))!=FALSE,
        "Cannot inject a silent RichEdit stdout rejection");
    struct Unhook {
        HWND window;SUBCLASSPROC proc;UINT_PTR id;
        ~Unhook(){if(IsWindow(window))RemoveWindowSubclass(window,proc,id);}
    } guard{output,skip_once,hook_id};

    const bool accepted=view.go_to_step(7);
    const auto diagnostic=text(view,error_id);
    CHARRANGE after{};
    SendMessageW(output,EM_EXGETSEL,0,reinterpret_cast<LPARAM>(&after));
    check(!accepted&&fault.ignored==1&&fault.streams==1&&
        view.step_index()==previous_step&&view.step_count()==previous_count&&
        text(view,output_id)==previous_output&&
        name(GetDlgItem(view.window(),array_id))==previous_array&&
        after.cpMin==selection.cpMin&&after.cpMax==selection.cpMax&&
        diagnostic.find("No se pudo cambiar el paso.")!=std::string::npos&&
        diagnostic.find("RichEdit no conservó la salida calculada.")!=std::string::npos&&
        spec==authored,
        "A silent stdout stream committed a false step or re-streamed the intact prior output");
    check(std::ranges::any_of(view.reading_regions(),[&](const auto& region){
        return region.target==warning&&region.source_text==diagnostic;
    }),"A silently rejected stdout update omitted its current accessible warning");

    check(view.go_to_step(7)&&fault.streams==2&&
        view.step_index()==7&&text(view,output_id)=="-8:1\n3:4\n"&&
        text(view,error_id).empty()&&spec==authored,
        "The valid retry did not publish the calculated stdout after a silent rejection");
}

void calculated_stdout_accepts_crlf_template(HWND host) {
    auto spec=fixture(SimulationViewMode::summary);
    spec.output_template="{value}:{frequency}\r\n";
    const auto authored=spec;
    const auto expected=build_simulation_trace(spec).frames.back().output;
    check(expected=="-8:1\r\n\n3:4\r\n\n10:1\r\n\n",
        "The authored CRLF template was normalized in the calculated core trace");
    SimulationView view(host,spec,"es");resize(view,820);
    const auto output=GetDlgItem(view.window(),output_id);
    check(output&&edit_text(output)=="-8:1\n\n3:4\n\n10:1\n\n"&&
        view.step_count()==1&&view.step_index()==0&&
        text(view,error_id).empty()&&spec==authored,
        "The native readback rejected valid CRLF authored output or changed its source");
    const auto editor=GetDlgItem(view.window(),input_id);
    check(editor,"Missing native editor for the CRLF output retry");
    set_edit_text(editor,"1\n1\n2");
    click(view,apply_id);
    check(edit_text(output)=="1:2\n\n2:1\n\n"&&
        view.step_count()==1&&view.step_index()==0&&
        text(view,error_id).empty()&&spec==authored,
        "Applying new data with an authored CRLF template failed the native output check");
}

void step_navigation_rolls_back_native_presentation_failure(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    const auto authored=spec;
    SimulationView view(host,spec,"es");resize(view,820);
    // After four members of the middle group, the next frame adds its
    // completed frequency to stdout. A late RichEdit zoom failure must
    // recover the earlier output and *all* of that earlier step's state.
    check(view.go_to_step(6),"Cannot prepare the middle-group decision boundary");
    const auto earlier=view.step_index();
    const auto old_count=view.step_count();
    const auto old_output=text(view,output_id);
    const auto old_variables=text(view,variables_id);
    const auto old_progress=text(view,progress_label_id);
    const auto old_height=view.height_for_width(820);
    const auto old_array=name(GetDlgItem(view.window(),array_id));
    const auto old_regions=view.reading_regions();
    const auto output=GetDlgItem(view.window(),output_id);
    check(output&&old_output=="-8:1\n",
        "The fixture does not expose the expected uncommitted group result");
    const CHARRANGE selected{0,4};
    SendMessageW(output,EM_EXSETSEL,0,reinterpret_cast<LPARAM>(&selected));
    int failures_left=1;
    const auto reject_once=[](HWND child,UINT message,WPARAM wp,LPARAM lp,
            UINT_PTR,DWORD_PTR raw)->LRESULT {
        auto& remaining=*reinterpret_cast<int*>(raw);
        if(message==EM_SETZOOM&&remaining>0){--remaining;return FALSE;}
        return DefSubclassProc(child,message,wp,lp);
    };
    constexpr UINT_PTR hook_id=0x53494e56;
    check(SetWindowSubclass(output,reject_once,hook_id,
        reinterpret_cast<DWORD_PTR>(&failures_left))!=FALSE,
        "Cannot inject the late native rejection when advancing one step");
    struct Unhook {
        HWND child;SUBCLASSPROC callback;UINT_PTR id;
        ~Unhook(){if(IsWindow(child))RemoveWindowSubclass(child,callback,id);}
    } guard{output,reject_once,hook_id};
    click(view,next_id);
    CHARRANGE actual{};
    SendMessageW(output,EM_EXGETSEL,0,reinterpret_cast<LPARAM>(&actual));
    const auto diagnostic=text(view,error_id);
    check(failures_left==0&&
        diagnostic.find("No se pudo cambiar el paso.")!=std::string::npos&&
        diagnostic.find("RichEdit rechazó la escala de la salida.")!=std::string::npos&&
        view.step_index()==earlier&&view.step_count()==old_count&&
        text(view,output_id)==old_output&&
        text(view,variables_id)==old_variables&&
        text(view,progress_label_id)==old_progress&&
        name(GetDlgItem(view.window(),array_id))==old_array&&
        actual.cpMin==selected.cpMin&&actual.cpMax==selected.cpMax&&
        spec==authored,
        "A rejected native step advanced a model or displaced the current reading");
    const auto restored_regions=view.reading_regions();
    for(const auto& previous:old_regions){
        const auto current=std::ranges::find_if(restored_regions,[&](const auto& region){
            return region.target==previous.target;
        });
        check(current!=restored_regions.end()&&
            current->key==previous.key&&current->source_text==previous.source_text,
            "A rejected step silently modified a model narration region");
    }
    check(std::ranges::any_of(restored_regions,[&](const auto& region){
        return region.target==GetDlgItem(view.window(),error_id)&&
            region.source_text==diagnostic;
    }),"The step-navigation error was missing from accessible narration");
    // Native error display must invalidate a previously cached, error-free
    // height. After reflow the new diagnosis is inside the actual host.
    const auto warning_height=view.height_for_width(820);
    check(warning_height>old_height,
        "The native error text did not invalidate the previous lesson height");
    resize(view,820);
    const auto warning=GetDlgItem(view.window(),error_id);
    RECT error_bounds{},host_bounds{};
    GetWindowRect(warning,&error_bounds);
    GetWindowRect(view.window(),&host_bounds);
    check(control_shown(warning)&&error_bounds.bottom<=host_bounds.bottom&&
        error_bounds.top>=host_bounds.top&&error_bounds.bottom>error_bounds.top,
        "The visible native navigation diagnosis was not fitted into the lesson");

    // The same button may be used immediately after the one-shot failure.
    // Successful replay clears the transient native notice and publishes
    // only the newly completed group's actual stdout.
    click(view,next_id);
    check(view.step_index()==earlier+1&&
        text(view,output_id)=="-8:1\n3:4\n"&&
        text(view,error_id).empty()&&spec==authored,
        "A valid retry retained a rejected navigation notice or wrong model");

    // A canvas cell invokes go() from a child WndProc, not the parent's
    // WM_COMMAND exception boundary. The native failure must remain local:
    // no exception is allowed to cross the operating-system callback.
    const auto completed_step=view.step_index();
    const auto completed_stdout=text(view,output_id);
    const auto completed_variables=text(view,variables_id);
    failures_left=1;
    click_array_cell(view,0);
    check(failures_left==0&&view.step_index()==completed_step&&
        text(view,output_id)==completed_stdout&&
        text(view,variables_id)==completed_variables&&
        text(view,error_id).find("No se pudo cambiar el paso.")!=std::string::npos,
        "An array-cell navigation error escaped Win32 or partially advanced the model");
    click_array_cell(view,0);
    check(view.step_index()==1&&text(view,output_id).empty()&&
        text(view,error_id).empty()&&spec==authored,
        "The array-cell retry failed after the first native presentation rejection");
}

void reentrant_navigation_keeps_newer_native_error(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    const auto authored=spec;
    struct NativeFault {bool armed=false;int rejected=0;} fault;
    bool nest_next_notification=false;
    bool nested_accepted=true;
    int notifications=0;
    SimulationView* active=nullptr;
    SimulationCallbacks callbacks{};
    callbacks.changed=[&] {
        ++notifications;
        if(!nest_next_notification)return;
        nest_next_notification=false;
        // The outer navigation to step 1 was successful. While publishing
        // that result, the listener requests step 2. Its native output zoom
        // fails, so only the inner attempt must keep an outstanding warning.
        fault.armed=true;
        nested_accepted=active->go_to_step(2);
        // The outer callback itself also throws. It must never override
        // the newer failure originating inside the nested navigation.
        throw std::runtime_error("Excepción tardía del observador exterior");
    };
    SimulationView view(host,spec,"es",callbacks);
    active=&view;
    resize(view,820);
    const auto output=GetDlgItem(view.window(),output_id);
    check(output,"Missing Win32 RichEdit for reentrant navigation");
    const auto reject_armed=[](HWND child,UINT message,WPARAM wp,LPARAM lp,
            UINT_PTR,DWORD_PTR context)->LRESULT{
        auto& state=*reinterpret_cast<NativeFault*>(context);
        if(message==EM_SETZOOM&&state.armed){
            state.armed=false;++state.rejected;return FALSE;
        }
        return DefSubclassProc(child,message,wp,lp);
    };
    constexpr UINT_PTR hook_id=0x5349524e;
    check(SetWindowSubclass(output,reject_armed,hook_id,
        reinterpret_cast<DWORD_PTR>(&fault))!=FALSE,
        "Cannot inject an inner RichEdit failure in the changed callback");
    struct Unhook {
        HWND window;SUBCLASSPROC callback;UINT_PTR id;
        ~Unhook(){if(IsWindow(window))RemoveWindowSubclass(window,callback,id);}
    } guard{output,reject_armed,hook_id};

    nest_next_notification=true;
    check(view.go_to_step(1),
        "The outer navigation must succeed even when its listener later fails");
    const auto warning=text(view,error_id);
    check(!nested_accepted&&fault.rejected==1&&notifications>=2&&
        view.step_index()==1&&view.step_count()>2&&
        text(view,output_id).empty()&&
        warning.find("No se pudo cambiar el paso.")!=std::string::npos&&
        warning.find("RichEdit rechazó la escala de la salida.")!=std::string::npos&&
        spec==authored,
        "The reentrant native rejection displaced the last committed step");
    check(std::ranges::any_of(view.reading_regions(),[&](const auto& region){
        return region.target==GetDlgItem(view.window(),error_id)&&
            region.source_text==warning;
    }),"The nested failure was omitted from the accessible reading region");

    // The outer publish has already returned. It must NOT have cleared the
    // inner go()'s transient-error bookkeeping. A later valid retry removes
    // only that transient notice and accepts the next calculation.
    check(view.go_to_step(2)&&view.step_index()==2&&
        text(view,output_id)=="-8:1\n"&&text(view,error_id).empty()&&
        spec==authored,
        "Outer publish discarded the inner failure identity before retry");
}

void navigation_callback_failure_keeps_committed_steps(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    const auto authored=spec;
    bool throw_next=false;
    int notifications=0;
    SimulationCallbacks listeners{};
    listeners.changed=[&] {
        ++notifications;
        if(throw_next){
            throw_next=false;
            throw std::runtime_error("Excepción de prueba del observador");
        }
    };
    SimulationView view(host,spec,"es",listeners);resize(view,820);
    throw_next=true;
    check(view.go_to_step(2),"A valid model navigation must not fail due to its observer");
    const auto warning=text(view,error_id);
    check(notifications>=1&&view.step_index()==2&&
        text(view,output_id)=="-8:1\n"&&
        warning.find("No se pudo notificar el cambio de paso.")!=std::string::npos&&
        warning.find("Excepción de prueba del observador")!=std::string::npos&&
        spec==authored,
        "Observer failure rolled back an already committed simulation frame");
    check(std::ranges::any_of(view.reading_regions(),[&](const auto& region){
        return region.target==GetDlgItem(view.window(),error_id)&&
            region.source_text==warning;
    }),"The committed-step observer failure was not accessible to narration");
    check(view.go_to_step(3)&&view.step_index()==3&&
        text(view,output_id)=="-8:1\n"&&text(view,error_id).empty()&&
        spec==authored,
        "After an observer exception, normal navigation could not clear the warning");
}

void reentrant_success_survives_outer_observer_exception(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    const auto authored=spec;
    bool reenter=false,nested_ok=false;
    int notifications=0;
    SimulationView* instance=nullptr;
    SimulationCallbacks listeners{};
    listeners.changed=[&]{
        ++notifications;
        if(!reenter)return;
        reenter=false;
        nested_ok=instance->go_to_step(2);
        throw std::runtime_error("Fallo posterior a la navegación anidada");
    };
    SimulationView view(host,spec,"es",listeners);instance=&view;
    resize(view,820);
    reenter=true;
    check(view.go_to_step(1),
        "The outer navigation should commit despite its observer exception");
    const auto warning=text(view,error_id);
    check(nested_ok&&notifications>=2&&view.step_index()==2&&
        text(view,output_id)=="-8:1\n"&&
        warning.find("No se pudo notificar el cambio de paso.")!=std::string::npos&&
        warning.find("Fallo posterior a la navegación anidada")!=std::string::npos&&
        spec==authored,
        "An outer observer exception overwrote an already committed inner step");
    check(view.go_to_step(3)&&view.step_index()==3&&
        text(view,error_id).empty()&&spec==authored,
        "A valid retry did not clear the outer observer's transient warning");
}

void repeated_invalid_draft_diagnostic_preserves_reading(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    const auto authored=spec;
    SimulationView view(host,spec,"es");resize(view,820);
    check(view.go_to_step(6),
        "Cannot prepare a visited simulation frame for unchanged diagnostics");
    const auto editor=GetDlgItem(view.window(),input_id);
    const auto error_window=GetDlgItem(view.window(),error_id);
    const auto output=GetDlgItem(view.window(),output_id);
    check(editor&&error_window&&output,
        "Missing data editor, diagnostic RichEdit or calculated output");

    set_edit_text(editor,"2147483648");
    click(view,apply_id);
    const auto original_warning=text(view,error_id);
    check(original_warning.find("No se aplicaron los datos.")!=std::string::npos,
        "Cannot prepare a rejected draft with visible diagnostic feedback");
    int streams=0;
    const auto count_streams=[](HWND child,UINT message,WPARAM wp,LPARAM lp,
            UINT_PTR,DWORD_PTR raw)->LRESULT{
        if(message==EM_STREAMIN)++*reinterpret_cast<int*>(raw);
        return DefSubclassProc(child,message,wp,lp);
    };
    constexpr UINT_PTR stream_id=0x53494453;
    check(SetWindowSubclass(error_window,count_streams,stream_id,
        reinterpret_cast<DWORD_PTR>(&streams))!=FALSE,
        "Cannot observe the native diagnostic RichEdit streams");
    struct Unhook {
        HWND window;SUBCLASSPROC callback;UINT_PTR id;
        ~Unhook(){if(IsWindow(window))RemoveWindowSubclass(window,callback,id);}
    } error_guard{error_window,count_streams,stream_id};
    const CHARRANGE selection{2,9};
    SendMessageW(error_window,EM_EXSETSEL,0,reinterpret_cast<LPARAM>(&selection));
    const auto unchanged=[&](const char* reason,const std::string& expected){
        CHARRANGE after{};
        SendMessageW(error_window,EM_EXGETSEL,0,reinterpret_cast<LPARAM>(&after));
        check(text(view,error_id)==expected&&
            after.cpMin==selection.cpMin&&after.cpMax==selection.cpMax&&
            std::ranges::any_of(view.reading_regions(),[&](const auto& region){
                return region.target==error_window&&region.source_text==expected;
            })&&spec==authored,reason);
    };
    for(const std::size_t step:std::array<std::size_t,4>{7,8,7,6}){
        check(view.go_to_step(step),"Cannot navigate with an existing rejected draft");
        unchanged("Identical feedback changed its native selection during navigation",original_warning);
    }
    check(streams==0,
        "A repeated invalid-data diagnostic was unnecessarily re-streamed on a model step");

    set_edit_text(editor,"no_es_un_entero");
    click(view,apply_id);
    const auto replacement_warning=text(view,error_id);
    check(streams==1&&replacement_warning!=original_warning&&
        replacement_warning.find("No se aplicaron los datos.")!=std::string::npos,
        "Changing the diagnostic did not replace the previously cached text exactly once");
    SendMessageW(error_window,EM_EXSETSEL,0,reinterpret_cast<LPARAM>(&selection));
    check(view.go_to_step(7)&&streams==1,
        "Navigating with the newly corrected feedback still re-streamed the same warning");
    unchanged("A changed diagnostic lost its selection after a later step",replacement_warning);

    view.set_text_scale(125);resize(view,820);
    check(streams==2&&rich_edit_scale(error_window)==125,
        "A real reader zoom did not refresh the diagnostic formatting");
    check(view.go_to_step(6)&&streams==2,
        "After zoom, an unchanged diagnostic was re-streamed again");

    // The fallback bypasses the normal RichEdit formatter. Its next ordinary
    // update must not reuse a stale formatting stamp from the previous error.
    int rejected=1;
    const auto reject_output_zoom=[](HWND child,UINT message,WPARAM wp,LPARAM lp,
            UINT_PTR,DWORD_PTR raw)->LRESULT{
        auto& remaining=*reinterpret_cast<int*>(raw);
        if(message==EM_SETZOOM&&remaining>0){--remaining;return FALSE;}
        return DefSubclassProc(child,message,wp,lp);
    };
    constexpr UINT_PTR reject_id=0x53494446;
    check(SetWindowSubclass(output,reject_output_zoom,reject_id,
        reinterpret_cast<DWORD_PTR>(&rejected))!=FALSE,
        "Cannot inject a late RichEdit rejection for diagnostic recovery");
    struct OutputUnhook {
        HWND window;SUBCLASSPROC callback;UINT_PTR id;
        ~OutputUnhook(){if(IsWindow(window))RemoveWindowSubclass(window,callback,id);}
    } output_guard{output,reject_output_zoom,reject_id};
    set_edit_text(editor,"2147483648");
    click(view,apply_id);
    const auto fallback_warning=text(view,error_id);
    check(rejected==0&&streams==2&&
        fallback_warning.find("No se pudo presentar el aviso con RichEdit:")!=std::string::npos&&
        fallback_warning.find("El entero está fuera del intervalo de 32 bits")!=std::string::npos&&
        fallback_warning!=replacement_warning&&
        name(error_window)==fallback_warning&&spec==authored,
        "The direct native warning failed to preserve the original input diagnosis");
    check(view.go_to_step(7)&&streams==3&&text(view,error_id)==fallback_warning,
        "The direct Win32 fallback retained a stale rich-text formatting stamp");
    // This first redraw deliberately formats a NEW diagnostic, so it may
    // reset the selection. Once formatted, identical feedback must not do so.
    SendMessageW(error_window,EM_EXSETSEL,0,reinterpret_cast<LPARAM>(&selection));
    check(view.go_to_step(6)&&streams==3,
        "The formatted fallback warning was unnecessarily re-streamed again");
    unchanged("The recovered warning lost its selection on a later step",fallback_warning);
    set_edit_text(editor,"1\n2\n3");
    click(view,apply_id);
    check(text(view,error_id).empty()&&spec==authored,
        "Applying corrected data left the rejected diagnostic on the screen");
}

void navigation_retry_preserves_previous_invalid_draft(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    const auto authored=spec;
    SimulationView view(host,spec,"es");resize(view,820);
    check(view.go_to_step(6),
        "Cannot prepare a simulation frame before rejecting a pending draft");
    const auto previous_output=text(view,output_id);
    const auto editor=GetDlgItem(view.window(),input_id);
    const auto output=GetDlgItem(view.window(),output_id);
    check(editor&&output,"Missing native editor and output");
    set_edit_text(editor,"2147483648");
    click(view,apply_id);
    const auto prior_error=text(view,error_id);
    check(!prior_error.empty()&&
        prior_error.find("No se aplicaron los datos.")!=std::string::npos&&
        view.step_index()==6&&text(view,output_id)==previous_output,
        "An invalid pending editor draft was accepted or the applied trace changed");

    int remaining=1;
    const auto reject_once=[](HWND child,UINT message,WPARAM wp,LPARAM lp,
            UINT_PTR,DWORD_PTR raw)->LRESULT{
        auto& count=*reinterpret_cast<int*>(raw);
        if(message==EM_SETZOOM&&count>0){--count;return FALSE;}
        return DefSubclassProc(child,message,wp,lp);
    };
    constexpr UINT_PTR hook_id=0x53494e49;
    check(SetWindowSubclass(output,reject_once,hook_id,
        reinterpret_cast<DWORD_PTR>(&remaining))!=FALSE,
        "Cannot install native fault for an invalid draft");
    struct Unhook {
        HWND window;SUBCLASSPROC callback;UINT_PTR id;
        ~Unhook(){if(IsWindow(window))RemoveWindowSubclass(window,callback,id);}
    } guard{output,reject_once,hook_id};
    click(view,next_id);
    const auto temporary_error=text(view,error_id);
    check(remaining==0&&view.step_index()==6&&
        temporary_error.find("No se pudo cambiar el paso.")!=std::string::npos&&
        text(view,input_id)=="2147483648"&&
        text(view,output_id)==previous_output,
        "A transient native error erased the rejected draft or advanced the state");
    check(std::ranges::any_of(view.reading_regions(),[&](const auto& region){
        return region.target==GetDlgItem(view.window(),error_id)&&
            region.source_text==temporary_error;
    }),"The transient navigation error was not available to the narrator");

    // A successful Next clears only the native incident. The original
    // invalid-data diagnosis still belongs to the pending editor draft,
    // even though the applied simulation advances by one frame.
    click(view,next_id);
    check(view.step_index()==7&&text(view,error_id)==prior_error&&
        text(view,input_id)=="2147483648"&&
        text(view,output_id)=="-8:1\n3:4\n"&&spec==authored,
        "A successful retry discarded the previously rejected input feedback");
    check(std::ranges::any_of(view.reading_regions(),[&](const auto& region){
        return region.target==GetDlgItem(view.window(),error_id)&&
            region.source_text==prior_error;
    }),"The original draft feedback lost its accessible reading after retry");
}

void rejected_apply_preserves_diagnostic_when_richedit_rejects_feedback(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    spec.scenarios.clear();
    const auto authored=spec;
    SimulationView view(host,spec,"es");resize(view,820);
    check(view.go_to_step(view.step_count()-1),
        "Cannot prepare the applied trace for a rejected-input warning failure");
    const auto old_step=view.step_index(),old_count=view.step_count();
    const auto old_output=text(view,output_id);
    const auto old_array=name(GetDlgItem(view.window(),array_id));
    const auto old_identity=view.reading_regions()[2].key;
    const auto editor=GetDlgItem(view.window(),input_id);
    const auto output=GetDlgItem(view.window(),output_id);
    check(editor&&output,"Missing input/output RichEdit controls");
    set_edit_text(editor,"2147483648");
    const CHARRANGE selection{1,4};
    SendMessageW(editor,EM_EXSETSEL,0,reinterpret_cast<LPARAM>(&selection));
    int failures_left=1;
    const auto reject_zoom=[](HWND child,UINT message,WPARAM wp,LPARAM lp,
            UINT_PTR,DWORD_PTR raw)->LRESULT{
        auto& remaining=*reinterpret_cast<int*>(raw);
        if(message==EM_SETZOOM&&remaining>0){--remaining;return FALSE;}
        return DefSubclassProc(child,message,wp,lp);
    };
    constexpr UINT_PTR hook_id=0x53494144;
    check(SetWindowSubclass(output,reject_zoom,hook_id,
        reinterpret_cast<DWORD_PTR>(&failures_left))!=FALSE,
        "Cannot reject late RichEdit presentation for an invalid Apply");
    struct Unhook {
        HWND window;SUBCLASSPROC callback;UINT_PTR id;
        ~Unhook(){if(IsWindow(window))RemoveWindowSubclass(window,callback,id);}
    } guard{output,reject_zoom,hook_id};
    click(view,apply_id);
    const auto warning=text(view,error_id);
    CHARRANGE after{};
    SendMessageW(editor,EM_EXGETSEL,0,reinterpret_cast<LPARAM>(&after));
    check(failures_left==0&&
        warning.find("No se aplicaron los datos.")!=std::string::npos&&
        warning.find("El entero está fuera del intervalo de 32 bits con signo.")!=std::string::npos&&
        warning.find("No se pudo presentar el aviso con RichEdit: ")!=std::string::npos&&
        warning.find("RichEdit rechazó la escala de la salida.")!=std::string::npos&&
        warning.find("No se pudo actualizar la simulación.")==std::string::npos&&
        view.step_index()==old_step&&view.step_count()==old_count&&
        text(view,input_id)=="2147483648"&&
        text(view,output_id)==old_output&&
        name(GetDlgItem(view.window(),array_id))==old_array&&
        view.reading_regions()[2].key==old_identity&&
        after.cpMin==selection.cpMin&&after.cpMax==selection.cpMax&&
        control_shown(GetDlgItem(view.window(),error_id))&&spec==authored,
        "A RichEdit feedback rejection hid the original invalid input or changed the applied trace");
    check(std::ranges::any_of(view.reading_regions(),[&](const auto& region){
        return region.target==GetDlgItem(view.window(),error_id)&&
            region.source_text==warning;
    }),"The preserved invalid-input explanation was missing from accessible narration");

    // Correcting the draft must continue to use the original valid trace
    // as predecessor. The one-shot native fault may not block later Apply.
    set_edit_text(editor,"1\n2\n3");
    click(view,apply_id);
    check(text(view,error_id).empty()&&view.step_index()==0&&
        view.step_count()!=old_count&&
        view.go_to_step(view.step_count()-1)&&
        text(view,output_id)=="1:1\n2:1\n3:1\n"&&spec==authored,
        "RichEdit warning fallback prevented correcting and applying valid data");
}

void rejected_apply_observer_cannot_hide_input_diagnostic(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    spec.scenarios.clear();
    // Only the test's local copy is edited. The model given to the view
    // remains immutable throughout the rejection and retry.
    const auto reviewed=spec;
    bool throw_on_rejection=false;
    int notifications=0;
    SimulationCallbacks callbacks{};
    SimulationView* active=nullptr;
    callbacks.changed=[&]{
        ++notifications;
        if(!throw_on_rejection)return;
        throw_on_rejection=false;
        check(text(*active,error_id).find("No se aplicaron los datos.")!=std::string::npos,
            "Invalid-data feedback was not rendered before observer notification");
        throw std::runtime_error("Fallo QA al notificar rechazo de datos");
    };
    SimulationView view(host,spec,"es",callbacks);active=&view;resize(view,820);
    check(view.go_to_step(view.step_count()-1),
        "Cannot prepare the previously applied trace for an invalid Apply");
    const auto prior_position=view.step_index();
    const auto prior_count=view.step_count();
    const auto prior_output=text(view,output_id);
    const auto prior_array=name(GetDlgItem(view.window(),array_id));
    const auto prior_reading=view.reading_regions()[2].key;
    const auto editor=GetDlgItem(view.window(),input_id);
    check(editor,"Missing native simulation editor");
    set_edit_text(editor,"2147483648");
    const CHARRANGE selected{1,4};
    SendMessageW(editor,EM_EXSETSEL,0,reinterpret_cast<LPARAM>(&selected));
    throw_on_rejection=true;
    click(view,apply_id);
    const auto diagnostic=text(view,error_id);
    CHARRANGE retained{};
    SendMessageW(editor,EM_EXGETSEL,0,reinterpret_cast<LPARAM>(&retained));
    check(!throw_on_rejection&&notifications>=1&&
        diagnostic.find("No se aplicaron los datos.")!=std::string::npos&&
        diagnostic.find("No se pudo actualizar la simulación.")==std::string::npos&&
        diagnostic.find("Fallo QA al notificar rechazo de datos")==std::string::npos&&
        view.step_index()==prior_position&&view.step_count()==prior_count&&
        text(view,input_id)=="2147483648"&&
        text(view,output_id)==prior_output&&
        name(GetDlgItem(view.window(),array_id))==prior_array&&
        view.reading_regions()[2].key==prior_reading&&
        retained.cpMin==selected.cpMin&&retained.cpMax==selected.cpMax&&
        spec==reviewed,
        "A throwing observer hid rejected-input feedback or changed the applied trace");
    check(std::ranges::any_of(view.reading_regions(),[&](const auto& region){
        return region.target==GetDlgItem(view.window(),error_id)&&
            region.source_text==diagnostic;
    }),"The original invalid-Apply diagnostic was not accessible to narration");

    set_edit_text(editor,"1\n2\n3");
    click(view,apply_id);
    check(text(view,error_id).empty()&&view.step_index()==0&&
        view.step_count()!=prior_count&&
        view.go_to_step(view.step_count()-1)&&
        text(view,output_id)=="1:1\n2:1\n3:1\n"&&spec==reviewed,
        "A later valid Apply failed after an observer exception on invalid data");
}

void reentrant_invalid_input_outweighs_observer_failure(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    spec.scenarios.clear();
    const auto authored=spec;
    bool inject_invalid_on_commit=false;
    bool throw_after_step=false;
    bool nested_rejected=false;
    int notifications=0;
    SimulationView* current=nullptr;
    SimulationCallbacks callbacks{};
    callbacks.changed=[&]{
        ++notifications;
        if(inject_invalid_on_commit){
            inject_invalid_on_commit=false;
            // The outer Apply has already committed. A listener then edits
            // the pending draft and rejects its own input from the SAME real
            // Win32 command path, before throwing an unrelated exception.
            const auto editor=GetDlgItem(current->window(),input_id);
            const auto apply=GetDlgItem(current->window(),apply_id);
            check(editor&&apply,"Missing editor during nested invalid-data test");
            set_edit_text(editor,"2147483648");
            SendMessageW(current->window(),WM_COMMAND,
                MAKEWPARAM(apply_id,BN_CLICKED),reinterpret_cast<LPARAM>(apply));
            nested_rejected=text(*current,error_id).find("No se aplicaron los datos.")!=std::string::npos;
            throw std::runtime_error("Error exterior tras rechazar el borrador");
        }
        if(throw_after_step){
            throw_after_step=false;
            throw std::runtime_error("Error exterior con borrador inválido previo");
        }
    };
    SimulationView view(host,spec,"es",callbacks);current=&view;resize(view,820);
    const auto original_count=view.step_count();
    const auto editor=GetDlgItem(view.window(),input_id);
    check(editor,"Cannot locate the input editor for nested-invalid regression");
    set_edit_text(editor,"1\n2\n3");
    inject_invalid_on_commit=true;
    click(view,apply_id);
    const auto rejected=text(view,error_id);
    check(nested_rejected&&notifications>=2&&view.step_index()==0&&
        view.step_count()!=original_count&&text(view,input_id)=="2147483648"&&
        rejected.find("No se aplicaron los datos.")!=std::string::npos&&
        rejected.find("Datos aplicados; falló la notificación")==std::string::npos&&
        rejected.find("Error exterior tras rechazar el borrador")==std::string::npos&&
        spec==authored,
        "The outer Apply observer hid the nested invalid-data error");
    const auto error_is_accessible=[&](const std::string& expected) {
        return std::ranges::any_of(view.reading_regions(),[&](const auto& region){
            return region.target==GetDlgItem(view.window(),error_id)&&
                region.source_text==expected;
        });
    };
    check(error_is_accessible(rejected),
        "Nested input rejection did not retain its accessible reading");

    // An exception from a later step observer must not displace the
    // pending invalid-draft feedback that was already displayed.
    throw_after_step=true;
    check(view.go_to_step(view.step_count()-1)&&
        view.step_index()==view.step_count()-1&&
        text(view,output_id)=="1:1\n2:1\n3:1\n"&&
        text(view,input_id)=="2147483648"&&
        text(view,error_id)==rejected&&error_is_accessible(rejected)&&
        spec==authored,
        "A step observer replaced the active invalid-draft diagnosis");

    // Reentering correct data clears only the relevant error and starts a
    // fresh session. The old observer failures never turn into achievements.
    set_edit_text(editor,"1\n2\n3");
    click(view,apply_id);
    check(view.step_index()==0&&text(view,error_id).empty()&&
        text(view,input_id)=="1\n2\n3"&&spec==authored,
        "Corrected input could not clear its original validation warning");
}

void applied_data_survive_observer_exception(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    spec.scenarios.clear();
    const auto authored=spec;
    bool throw_on_commit=false;
    int notifications=0;
    SimulationCallbacks callbacks{};
    callbacks.changed=[&]{
        ++notifications;
        if(!throw_on_commit)return;
        throw_on_commit=false;
        throw std::runtime_error("Fallo QA posterior a Aplicar");
    };
    SimulationView view(host,spec,"es",callbacks);resize(view,820);
    const auto previous_frames=view.step_count();
    const auto editor=GetDlgItem(view.window(),input_id);
    check(editor,"Missing native editor for Apply observer-failure test");

    set_edit_text(editor,"1\n2\n3");
    throw_on_commit=true;
    click(view,apply_id);
    const auto warning=text(view,error_id);
    check(notifications>0&&view.step_index()==0&&
        view.step_count()!=previous_frames&&text(view,input_id)=="1\n2\n3"&&
        warning.find("Datos aplicados; falló la notificación del cambio.")!=std::string::npos&&
        warning.find("Fallo QA posterior a Aplicar")!=std::string::npos&&
        warning.find("No se aplicaron los datos.")==std::string::npos&&
        spec==authored,
        "A throwing Apply observer reverted the committed trace or reported false rejection");
    check(std::ranges::any_of(view.reading_regions(),[&](const auto& region){
        return region.target==GetDlgItem(view.window(),error_id)&&
            region.source_text==warning;
    }),"An Apply observer warning was not available to the narrator");
    check(view.go_to_step(view.step_count()-1)&&
        text(view,output_id)=="1:1\n2:1\n3:1\n"&&
        text(view,error_id).empty()&&spec==authored,
        "A committed Apply could not continue after a notification failure");
}

void scenario_observer_reentry_keeps_committed_data(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    const auto authored=spec;
    bool enter_on_scenario=false,nested_ok=false;
    int notifications=0;
    SimulationView* current=nullptr;
    SimulationCallbacks callbacks{};
    callbacks.changed=[&]{
        ++notifications;
        if(!enter_on_scenario)return;
        enter_on_scenario=false;
        nested_ok=current->go_to_step(current->step_count()-1);
        throw std::runtime_error("Fallo QA después del paso anidado");
    };
    SimulationView view(host,spec,"es",callbacks);current=&view;
    resize(view,820);
    const auto scenario=GetDlgItem(view.window(),scenario_id);
    check(scenario&&SendMessageW(scenario,CB_GETCURSEL,0,0)==0,
        "Missing authored scenario selector");
    enter_on_scenario=true;
    check(SendMessageW(scenario,CB_SETCURSEL,1,0)!=CB_ERR,
        "Cannot select alternate scenario");
    SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(scenario_id,CBN_SELCHANGE),
        reinterpret_cast<LPARAM>(scenario));pump();

    const auto warning=text(view,error_id);
    check(nested_ok&&notifications>=2&&
        SendMessageW(scenario,CB_GETCURSEL,0,0)==1&&
        view.step_index()==view.step_count()-1&&
        text(view,output_id)=="4:2\n9:2\n"&&
        warning.find("Datos aplicados; falló la notificación del cambio.")!=std::string::npos&&
        warning.find("Fallo QA después del paso anidado")!=std::string::npos&&
        spec==authored,
        "An outer scenario callback replaced a committed nested step or prior trace");
    check(std::ranges::any_of(view.reading_regions(),[&](const auto& region){
        return region.target==GetDlgItem(view.window(),error_id)&&
            region.source_text==warning;
    }),"The scenario observer failure was absent from accessible narration");

    // A valid next scenario does not reuse that transient error or the
    // previous scenario's reading session.
    check(SendMessageW(scenario,CB_SETCURSEL,0,0)!=CB_ERR,
        "Cannot restore the original authored scenario");
    SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(scenario_id,CBN_SELCHANGE),
        reinterpret_cast<LPARAM>(scenario));pump();
    check(SendMessageW(scenario,CB_GETCURSEL,0,0)==0&&
        view.step_index()==0&&text(view,error_id).empty()&&spec==authored,
        "A scenario observer failure left stale model or error state");
}

void applying_valid_data_is_atomic_after_native_failure(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    spec.scenarios.clear();
    const auto authored=spec;
    SimulationView view(host,spec,"es");resize(view,820);
    check(view.go_to_step(view.step_count()-1),
        "Cannot prepare the last successfully applied simulation frame");
    const auto previous_step=view.step_index();
    const auto previous_count=view.step_count();
    const auto previous_output=text(view,output_id);
    const auto previous_array=name(GetDlgItem(view.window(),array_id));
    const auto prior_identity=view.reading_regions()[2].key;
    const auto output=GetDlgItem(view.window(),output_id);
    const auto editor=GetDlgItem(view.window(),input_id);
    check(output&&editor&&previous_output.find("10:1\n")!=std::string::npos,
        "Missing the original output or editable source for atomic Apply");
    CHARRANGE selection{0,4};
    SendMessageW(output,EM_EXSETSEL,0,reinterpret_cast<LPARAM>(&selection));

    // Force one genuine late native failure, after the candidate trace has
    // already been staged. A second EM_SETZOOM must work for rollback.
    int failures_left=1;
    const auto reject_once=[](HWND child,UINT message,WPARAM wp,LPARAM lp,
            UINT_PTR,DWORD_PTR data)->LRESULT {
        auto& remaining=*reinterpret_cast<int*>(data);
        if(message==EM_SETZOOM&&remaining>0){--remaining;return FALSE;}
        return DefSubclassProc(child,message,wp,lp);
    };
    constexpr UINT_PTR reject_id=0x53494150;
    check(SetWindowSubclass(output,reject_once,reject_id,
        reinterpret_cast<DWORD_PTR>(&failures_left))!=FALSE,
        "Cannot inject a single failing output RichEdit zoom");
    struct Unhook {
        HWND window;SUBCLASSPROC callback;UINT_PTR id;
        ~Unhook(){if(IsWindow(window))RemoveWindowSubclass(window,callback,id);}
    } guard{output,reject_once,reject_id};

    set_edit_text(editor,"1\n2\n3");
    click(view,apply_id);
    CHARRANGE retained{};
    SendMessageW(output,EM_EXGETSEL,0,reinterpret_cast<LPARAM>(&retained));
    check(failures_left==0&&
        text(view,error_id).find("No se aplicaron los datos.")!=std::string::npos&&
        text(view,input_id)=="1\n2\n3"&&
        view.step_index()==previous_step&&view.step_count()==previous_count&&
        text(view,output_id)==previous_output&&
        name(GetDlgItem(view.window(),array_id))==previous_array&&
        view.reading_regions()[2].key==prior_identity&&
        retained.cpMin==selection.cpMin&&retained.cpMax==selection.cpMax&&
        spec==authored,
        "A rejected Win32 presentation left the candidate model partly applied");
    const auto diagnostic=text(view,error_id);
    const auto warning=GetDlgItem(view.window(),error_id);
    check(warning&&diagnostic.find("No se aplicaron los datos.")!=std::string::npos&&
        name(warning)==diagnostic&&
        std::ranges::any_of(view.reading_regions(),[&](const auto& region){
            return region.target==warning&&region.source_text==diagnostic;
        }),"A rejected Apply did not synchronize visible and accessible diagnostic text");

    // The learner can correct/retry immediately; a successful second Apply
    // starts a new session rather than remaining stuck in the failed model.
    click(view,apply_id);
    check(text(view,error_id).empty()&&view.step_index()==0&&
        view.step_count()!=previous_count&&
        view.reading_regions()[2].key!=prior_identity,
        "A valid retry could not leave the rolled-back model");
    check(name(warning,true).empty()&&
        std::ranges::none_of(view.reading_regions(),[&](const auto& region){
            return region.target==warning;
        }),"A successful Apply left the earlier rejection in accessible narration");
    check(view.go_to_step(view.step_count()-1)&&
        text(view,output_id)=="1:1\n2:1\n3:1\n"&&spec==authored,
        "The retried Apply did not compute the newly submitted input");
}


void applying_rejection_survives_repeated_native_presentation_failure(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    spec.scenarios.clear();
    const auto authored=spec;
    SimulationView view(host,spec,"es");resize(view,820);
    check(view.go_to_step(view.step_count()-1),
        "Cannot prepare the previous simulation for repeated Apply failures");
    const auto old_step=view.step_index(),old_count=view.step_count();
    const auto old_output=text(view,output_id);
    const auto old_array=name(GetDlgItem(view.window(),array_id));
    const auto old_reading=view.reading_regions()[2].key;
    const auto output=GetDlgItem(view.window(),output_id);
    const auto editor=GetDlgItem(view.window(),input_id);
    const auto warning_control=GetDlgItem(view.window(),error_id);
    check(output&&editor&&warning_control,
        "Missing native controls for repeated Apply rejection");

    // Reject the new trace, the restoration redraw and the error redraw.
    // The final failure must use the native accessible-warning fallback.
    int failures_left=3;
    const auto reject_zoom=[](HWND child,UINT message,WPARAM wp,LPARAM lp,
            UINT_PTR,DWORD_PTR raw)->LRESULT {
        auto& pending=*reinterpret_cast<int*>(raw);
        if(message==EM_SETZOOM&&pending>0){--pending;return FALSE;}
        return DefSubclassProc(child,message,wp,lp);
    };
    constexpr UINT_PTR hook_id=0x53494152;
    check(SetWindowSubclass(output,reject_zoom,hook_id,
        reinterpret_cast<DWORD_PTR>(&failures_left))!=FALSE,
        "Cannot inject repeated native Apply presentation failures");
    struct Unhook {
        HWND child;SUBCLASSPROC callback;UINT_PTR id;
        ~Unhook(){if(IsWindow(child))RemoveWindowSubclass(child,callback,id);}
    } guard{output,reject_zoom,hook_id};

    set_edit_text(editor,"1\n2\n3");
    click(view,apply_id);
    const auto warning=text(view,error_id);
    check(failures_left==0&&
        warning.find("No se aplicaron los datos.")!=std::string::npos&&
        warning.find("RichEdit rechazó la escala de la salida.")!=std::string::npos&&
        warning.find("No se pudo presentar el aviso con RichEdit: ")!=std::string::npos&&
        warning.find("No se pudo actualizar la simulación.")==std::string::npos&&
        view.step_index()==old_step&&view.step_count()==old_count&&
        text(view,input_id)=="1\n2\n3"&&text(view,output_id)==old_output&&
        name(GetDlgItem(view.window(),array_id))==old_array&&
        view.reading_regions()[2].key==old_reading&&
        control_shown(warning_control)&&spec==authored,
        "Repeated native Apply failures hid the original diagnostic or changed the applied trace");
    check(name(warning_control)==warning&&
        std::ranges::any_of(view.reading_regions(),[&](const auto& region){
            return region.target==warning_control&&region.source_text==warning;
        }),"Repeated native Apply failures lost the accessible diagnostic");

    // The same valid draft can be applied after the native faults stop.
    click(view,apply_id);
    check(failures_left==0&&text(view,error_id).empty()&&
        name(warning_control,true).empty()&&
        std::ranges::none_of(view.reading_regions(),[&](const auto& region){
            return region.target==warning_control;
        })&&view.step_index()==0&&view.step_count()!=old_count&&
        view.go_to_step(view.step_count()-1)&&
        text(view,output_id)=="1:1\n2:1\n3:1\n"&&spec==authored,
        "Valid Apply retry failed or announced the prior rejection");
}


void scenario_change_is_atomic_after_native_failure(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    const auto authored=spec;
    SimulationView view(host,spec,"es");resize(view,820);
    check(view.go_to_step(view.step_count()-1),
        "Cannot prepare the original applied scenario for atomic rollback");
    const auto previous_step=view.step_index();
    const auto previous_count=view.step_count();
    const auto previous_output=text(view,output_id);
    const auto previous_editor=text(view,input_id);
    const auto previous_array=name(GetDlgItem(view.window(),array_id));
    const auto previous_identity=view.reading_regions()[2].key;
    const auto scenario=GetDlgItem(view.window(),scenario_id);
    const auto output=GetDlgItem(view.window(),output_id);
    check(scenario&&output&&SendMessageW(scenario,CB_GETCURSEL,0,0)==0,
        "Cannot inspect the original native scenario selection");

    int failures_left=1;
    const auto reject_once=[](HWND child,UINT message,WPARAM wp,LPARAM lp,
            UINT_PTR,DWORD_PTR raw)->LRESULT{
        auto& pending=*reinterpret_cast<int*>(raw);
        if(message==EM_SETZOOM&&pending>0){--pending;return FALSE;}
        return DefSubclassProc(child,message,wp,lp);
    };
    constexpr UINT_PTR reject_id=0x53495343;
    check(SetWindowSubclass(output,reject_once,reject_id,
        reinterpret_cast<DWORD_PTR>(&failures_left))!=FALSE,
        "Cannot simulate a late native rejection when changing scenario");
    struct Unhook {
        HWND window;SUBCLASSPROC callback;UINT_PTR id;
        ~Unhook(){if(IsWindow(window))RemoveWindowSubclass(window,callback,id);}
    } guard{output,reject_once,reject_id};

    const CHARRANGE selection{0,4};
    SendMessageW(output,EM_EXSETSEL,0,reinterpret_cast<LPARAM>(&selection));
    check(SendMessageW(scenario,CB_SETCURSEL,1,0)!=CB_ERR,
        "The alternative authored scenario is missing");
    SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(scenario_id,CBN_SELCHANGE),
        reinterpret_cast<LPARAM>(scenario));pump();
    CHARRANGE after{};
    SendMessageW(output,EM_EXGETSEL,0,reinterpret_cast<LPARAM>(&after));
    check(failures_left==0&&SendMessageW(scenario,CB_GETCURSEL,0,0)==0&&
        previous_output==text(view,output_id)&&
        previous_array==name(GetDlgItem(view.window(),array_id))&&
        previous_editor==text(view,input_id)&&
        view.step_index()==previous_step&&view.step_count()==previous_count&&
        view.reading_regions()[2].key==previous_identity&&
        after.cpMin==selection.cpMin&&after.cpMax==selection.cpMax&&
        spec==authored,
        "A rejected native scenario switch left the previous model or selector inconsistent");
    const auto diagnostic=text(view,error_id);
    check(diagnostic.find("No se pudo cambiar el escenario.")!=std::string::npos&&
        std::ranges::any_of(view.reading_regions(),[&](const auto& region){
            return region.target==GetDlgItem(view.window(),error_id)&&
                region.source_text==diagnostic;
        }),"A visible Win32 scenario error was absent from its current narration");
    check(SendMessageW(scenario,CB_SETCURSEL,1,0)!=CB_ERR,
        "Cannot retry the alternate authored scenario");
    SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(scenario_id,CBN_SELCHANGE),
        reinterpret_cast<LPARAM>(scenario));pump();
    check(SendMessageW(scenario,CB_GETCURSEL,0,0)==1&&
        view.step_index()==0&&view.go_to_step(view.step_count()-1)&&
        text(view,output_id)=="4:2\n9:2\n"&&spec==authored,
        "A valid scenario retry retained the rejected model or old output");
}


void scenario_rejection_survives_repeated_native_presentation_failure(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    const auto authored=spec;
    SimulationView view(host,spec,"es");resize(view,820);
    check(view.go_to_step(view.step_count()-1),
        "Cannot prepare an applied scenario for repeated native presentation failure");
    const auto old_step=view.step_index(),old_count=view.step_count();
    const auto old_output=text(view,output_id);
    const auto old_input=text(view,input_id);
    const auto old_array=name(GetDlgItem(view.window(),array_id));
    const auto old_reading=view.reading_regions()[2].key;
    const auto selector=GetDlgItem(view.window(),scenario_id);
    const auto output=GetDlgItem(view.window(),output_id);
    const auto warning_control=GetDlgItem(view.window(),error_id);
    check(selector&&output&&warning_control&&
        SendMessageW(selector,CB_GETCURSEL,0,0)==0,
        "Missing scenario selector, output or warning control");

    // Reject the candidate's presentation, then both redraw attempts after
    // restoring the old trace. The original failure must remain accessible
    // even when the normal RichEdit error update cannot complete.
    int failures_left=3;
    const auto reject_zoom=[](HWND child,UINT message,WPARAM wp,LPARAM lp,
            UINT_PTR,DWORD_PTR raw)->LRESULT {
        auto& pending=*reinterpret_cast<int*>(raw);
        if(message==EM_SETZOOM&&pending>0){--pending;return FALSE;}
        return DefSubclassProc(child,message,wp,lp);
    };
    constexpr UINT_PTR hook_id=0x53495346;
    check(SetWindowSubclass(output,reject_zoom,hook_id,
        reinterpret_cast<DWORD_PTR>(&failures_left))!=FALSE,
        "Cannot inject consecutive native scenario presentation failures");
    struct Unhook {
        HWND child;SUBCLASSPROC callback;UINT_PTR id;
        ~Unhook(){if(IsWindow(child))RemoveWindowSubclass(child,callback,id);}
    } guard{output,reject_zoom,hook_id};

    check(SendMessageW(selector,CB_SETCURSEL,1,0)!=CB_ERR,
        "Cannot select the alternate authored scenario");
    SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(scenario_id,CBN_SELCHANGE),
        reinterpret_cast<LPARAM>(selector));pump();
    const auto warning=text(view,error_id);
    check(failures_left==0&&
        SendMessageW(selector,CB_GETCURSEL,0,0)==0&&
        warning.find("No se pudo cambiar el escenario.")!=std::string::npos&&
        warning.find("RichEdit rechazó la escala de la salida.")!=std::string::npos&&
        warning.find("No se pudo actualizar la simulación.")==std::string::npos&&
        text(view,input_id)==old_input&&text(view,output_id)==old_output&&
        name(GetDlgItem(view.window(),array_id))==old_array&&
        view.step_index()==old_step&&view.step_count()==old_count&&
        view.reading_regions()[2].key==old_reading&&
        control_shown(warning_control)&&spec==authored,
        "Repeated scenario presentation failures masked the source error or changed the applied state");
    check(name(warning_control)==warning&&
        std::ranges::any_of(view.reading_regions(),[&](const auto& region){
            return region.target==warning_control&&region.source_text==warning;
        }),"Repeated scenario presentation failures lost accessible diagnostic narration");

    // Exhausted faults must not poison a later, legitimate selection.
    check(SendMessageW(selector,CB_SETCURSEL,1,0)!=CB_ERR,
        "Cannot retry the authored scenario after native failures");
    SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(scenario_id,CBN_SELCHANGE),
        reinterpret_cast<LPARAM>(selector));pump();
    check(SendMessageW(selector,CB_GETCURSEL,0,0)==1&&
        view.step_index()==0&&view.go_to_step(view.step_count()-1)&&
        text(view,output_id)=="4:2\n9:2\n"&&spec==authored,
        "A valid scenario retry failed after repeated native presentation rejections");
}

void rejected_scenario_notification_keeps_newer_navigation(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    const auto authored=spec;
    SimulationView* current=nullptr;
    bool reenter=false,nested_navigation=false;
    SimulationCallbacks callbacks{};
    callbacks.changed=[&]{
        if(reenter){
            reenter=false;
            nested_navigation=current->go_to_step(0);
        }
    };
    SimulationView view(host,spec,"es",callbacks);
    current=&view;resize(view,820);
    check(view.go_to_step(view.step_count()-1),
        "Cannot prepare the prior completed scenario for a reentrant rollback");
    const auto old_count=view.step_count();
    const auto old_input=text(view,input_id);
    const auto selector=GetDlgItem(view.window(),scenario_id);
    const auto output=GetDlgItem(view.window(),output_id);
    check(selector&&output&&SendMessageW(selector,CB_GETCURSEL,0,0)==0,
        "Cannot inspect the old scenario before a reentrant notification");

    int rejected=1;
    const auto reject_zoom=[](HWND child,UINT message,WPARAM wp,LPARAM lp,
            UINT_PTR,DWORD_PTR raw)->LRESULT{
        auto& remaining=*reinterpret_cast<int*>(raw);
        if(message==EM_SETZOOM&&remaining>0){--remaining;return FALSE;}
        return DefSubclassProc(child,message,wp,lp);
    };
    constexpr UINT_PTR hook_id=0x53495352;
    check(SetWindowSubclass(output,reject_zoom,hook_id,
        reinterpret_cast<DWORD_PTR>(&rejected))!=FALSE,
        "Cannot inject a rejected scenario before nested reader navigation");
    struct Unhook {
        HWND window;SUBCLASSPROC proc;UINT_PTR id;
        ~Unhook(){if(IsWindow(window))RemoveWindowSubclass(window,proc,id);}
    } guard{output,reject_zoom,hook_id};

    reenter=true;
    check(SendMessageW(selector,CB_SETCURSEL,1,0)!=CB_ERR,
        "Cannot select the alternate scenario for reentrant recovery");
    SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(scenario_id,CBN_SELCHANGE),
        reinterpret_cast<LPARAM>(selector));pump();
    check(rejected==0&&nested_navigation&&!reenter&&
        SendMessageW(selector,CB_GETCURSEL,0,0)==0&&
        view.step_index()==0&&view.step_count()==old_count&&
        text(view,input_id)==old_input&&text(view,output_id).empty()&&
        text(view,error_id).empty()&&spec==authored,
        "The old scenario's rejected update overwrote a newer completed reader action");

    check(SendMessageW(selector,CB_SETCURSEL,1,0)!=CB_ERR,
        "Cannot retry the alternate scenario after nested navigation");
    SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(scenario_id,CBN_SELCHANGE),
        reinterpret_cast<LPARAM>(selector));pump();
    check(SendMessageW(selector,CB_GETCURSEL,0,0)==1&&
        view.step_index()==0&&view.go_to_step(view.step_count()-1)&&
        text(view,output_id)=="4:2\n9:2\n"&&spec==authored,
        "A reentrant rollback left a rejected scenario pending for the next action");
}

void scenario_change_keeps_origin_error_when_editor_rollback_fails(HWND host,bool silent_rollback=false) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    const auto authored=spec;
    SimulationView view(host,spec,"es");resize(view,820);
    check(view.go_to_step(view.step_count()-1),
        "Cannot prepare the original trace for double native failure");
    const auto old_step=view.step_index();
    const auto old_count=view.step_count();
    const auto old_output=text(view,output_id);
    // A rejected scenario must recover a user's unsubmitted plain-text draft,
    // even when the characters look like the beginning of an RTF document.
    set_edit_text(GetDlgItem(view.window(),input_id),
        R"({\rtf1\ansi\b texto})" "\nárbol");
    const auto old_editor=text(view,input_id);
    check(old_editor==std::string(R"({\rtf1\ansi\b texto})")+"\nárbol",
        "Cannot prepare a literal RichEdit-like draft before the rollback");
    const auto old_array=name(GetDlgItem(view.window(),array_id));
    const auto old_reading=view.reading_regions()[2].key;
    const auto selector=GetDlgItem(view.window(),scenario_id);
    const auto output=GetDlgItem(view.window(),output_id);
    const auto editor=GetDlgItem(view.window(),input_id);
    check(selector&&output&&editor,"Missing scenario, output or input editor");

    // The candidate is first streamed successfully into the editor. A later
    // output zoom rejects the whole scenario transaction. Then its second,
    // rollback-only editor stream fails too: this must not replace the original
    // diagnostic or prevent recovery of the previously applied trace.
    struct Rejections {
        bool silent_rollback=false;
        int editor_streams=0,editor_failure=0,silent_failure=0,zoom_failure=0;
        int literal_replacements=0,editor_fallbacks=0;
    } errors;
    errors.silent_rollback=silent_rollback;
    const auto reject_editor=[](HWND child,UINT message,WPARAM wp,LPARAM lp,
            UINT_PTR,DWORD_PTR raw)->LRESULT{
        auto& state=*reinterpret_cast<Rejections*>(raw);
        if(message==EM_STREAMIN&&++state.editor_streams==2){
            if(state.silent_rollback){
                // The previous candidate really was written. A silent failure
                // leaves those new bytes in the draft during rollback.
                ++state.silent_failure;
            }else{
                auto* stream=reinterpret_cast<EDITSTREAM*>(lp);
                if(stream)stream->dwError=ERROR_WRITE_FAULT;
                ++state.editor_failure;
            }
            return 0;
        }
        if(message==EM_REPLACESEL)++state.literal_replacements;
        if(message==WM_SETTEXT)++state.editor_fallbacks;
        return DefSubclassProc(child,message,wp,lp);
    };
    const auto reject_output=[](HWND child,UINT message,WPARAM wp,LPARAM lp,
            UINT_PTR,DWORD_PTR raw)->LRESULT{
        auto& state=*reinterpret_cast<Rejections*>(raw);
        if(message==EM_SETZOOM&&state.zoom_failure==0){
            ++state.zoom_failure;return FALSE;
        }
        return DefSubclassProc(child,message,wp,lp);
    };
    constexpr UINT_PTR editor_hook=0x53495245,output_hook=0x5349524f;
    check(SetWindowSubclass(editor,reject_editor,editor_hook,
        reinterpret_cast<DWORD_PTR>(&errors))!=FALSE,
        "Cannot intercept native scenario editor streams");
    struct Unhook {
        HWND editor,output;SUBCLASSPROC editor_proc,output_proc;
        UINT_PTR editor_id,output_id;
        ~Unhook(){if(IsWindow(editor))RemoveWindowSubclass(editor,editor_proc,editor_id);
            if(IsWindow(output))RemoveWindowSubclass(output,output_proc,output_id);}
    } guard{editor,output,reject_editor,reject_output,editor_hook,output_hook};
    check(SetWindowSubclass(output,reject_output,output_hook,
        reinterpret_cast<DWORD_PTR>(&errors))!=FALSE,
        "Cannot intercept the subsequent output zoom");

    check(SendMessageW(selector,CB_SETCURSEL,1,0)!=CB_ERR,
        "The replacement scenario is missing");
    SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(scenario_id,CBN_SELCHANGE),
        reinterpret_cast<LPARAM>(selector));pump();
    const auto diagnostic=text(view,error_id);
    check(errors.editor_streams>=2&&
        errors.editor_failure==(silent_rollback?0:1)&&
        errors.silent_failure==(silent_rollback?1:0)&&errors.zoom_failure==1&&
        errors.literal_replacements==1&&text(view,input_id)==old_editor&&
        diagnostic.find("RichEdit rechazó la escala de la salida.")!=std::string::npos&&
        SendMessageW(selector,CB_GETCURSEL,0,0)==0&&
        view.step_index()==old_step&&view.step_count()==old_count&&
        text(view,output_id)==old_output&&
        name(GetDlgItem(view.window(),array_id))==old_array&&
        view.reading_regions()[2].key==old_reading&&spec==authored,
        "Rollback editor failure masked the originating Win32 error, old input or applied model");
    check(std::ranges::any_of(view.reading_regions(),[&](const auto& region){
        return region.target==GetDlgItem(view.window(),error_id)&&
            region.source_text==diagnostic;
    }),"The originating error was not available to the narrator");

    // A later native retry works once the rejected operations are gone.
    check(SendMessageW(selector,CB_SETCURSEL,1,0)!=CB_ERR,
        "Cannot reselect the scenario after dual native failures");
    SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(scenario_id,CBN_SELCHANGE),
        reinterpret_cast<LPARAM>(selector));pump();
    check(SendMessageW(selector,CB_GETCURSEL,0,0)==1&&
        view.step_index()==0&&view.go_to_step(view.step_count()-1)&&
        text(view,output_id)=="4:2\n9:2\n"&&spec==authored,
        "A retry did not recover after the previous two native rejections");
}


void scenario_change_reports_unrecoverable_draft(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    const auto authored=spec;
    SimulationView view(host,spec,"es");resize(view,820);
    check(view.go_to_step(view.step_count()-1),
        "Cannot prepare the applied trace for a failed scenario draft recovery");
    const auto old_step=view.step_index(),old_count=view.step_count();
    const auto old_output=text(view,output_id);
    const auto old_array=name(GetDlgItem(view.window(),array_id));
    const auto old_reading=view.reading_regions()[2].key;
    const auto editor=GetDlgItem(view.window(),input_id);
    const auto selector=GetDlgItem(view.window(),scenario_id);
    const auto output=GetDlgItem(view.window(),output_id);
    check(editor&&selector&&output,"Missing scenario editor and output controls");
    const std::string draft="Borrador no aplicado: árbol";
    set_edit_text(editor,draft);
    check(text(view,input_id)==draft,"Cannot prepare the pending user draft");

    struct Failures {int streams=0,zoom=0,replacements=0,window_texts=0;} failure;
    const auto reject_editor=[](HWND child,UINT message,WPARAM wp,LPARAM lp,
            UINT_PTR,DWORD_PTR raw)->LRESULT{
        auto& state=*reinterpret_cast<Failures*>(raw);
        if(message==EM_STREAMIN&&++state.streams==2){
            auto* data=reinterpret_cast<EDITSTREAM*>(lp);
            if(data)data->dwError=ERROR_WRITE_FAULT;
            return 0;
        }
        if(message==EM_REPLACESEL){++state.replacements;return 0;}
        if(message==WM_SETTEXT){++state.window_texts;return FALSE;}
        return DefSubclassProc(child,message,wp,lp);
    };
    const auto reject_zoom=[](HWND child,UINT message,WPARAM wp,LPARAM lp,
            UINT_PTR,DWORD_PTR raw)->LRESULT{
        auto& state=*reinterpret_cast<Failures*>(raw);
        if(message==EM_SETZOOM&&state.zoom++==0)return FALSE;
        return DefSubclassProc(child,message,wp,lp);
    };
    {
        constexpr UINT_PTR editor_hook_id=0x53495553,output_hook_id=0x5349554c;
        check(SetWindowSubclass(editor,reject_editor,editor_hook_id,
            reinterpret_cast<DWORD_PTR>(&failure))!=FALSE,
            "Cannot intercept editor recovery writes");
        struct Unhook {
            HWND child;SUBCLASSPROC callback;UINT_PTR id;
            ~Unhook(){if(IsWindow(child))RemoveWindowSubclass(child,callback,id);}
        } editor_guard{editor,reject_editor,editor_hook_id};
        check(SetWindowSubclass(output,reject_zoom,output_hook_id,
            reinterpret_cast<DWORD_PTR>(&failure))!=FALSE,
            "Cannot intercept late output presentation");
        Unhook output_guard{output,reject_zoom,output_hook_id};

        check(SendMessageW(selector,CB_SETCURSEL,1,0)!=CB_ERR,
            "Cannot prepare the alternate scenario");
        SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(scenario_id,CBN_SELCHANGE),
            reinterpret_cast<LPARAM>(selector));pump();
        const auto warning=text(view,error_id);
        check(failure.streams==2&&failure.zoom>=1&&
            failure.replacements>=1&&failure.window_texts>=1&&
            warning.find("RichEdit rechazó la escala de la salida.")!=std::string::npos&&
            warning.find("No se pudo restaurar el borrador anterior.")!=std::string::npos&&
            warning.find("Revisa el texto visible antes de aplicar datos.")!=std::string::npos&&
            SendMessageW(selector,CB_GETCURSEL,0,0)==0&&
            view.step_index()==old_step&&view.step_count()==old_count&&
            text(view,output_id)==old_output&&
            name(GetDlgItem(view.window(),array_id))==old_array&&
            view.reading_regions()[2].key==old_reading&&
            text(view,input_id)==simulation_input_text(spec.scenarios.front().values)&&
            spec==authored,
            "Scenario native recovery failed without a clear warning or changed applied data");
        check(std::ranges::any_of(view.reading_regions(),[&](const auto& region){
            return region.target==GetDlgItem(view.window(),error_id)&&
                region.source_text==warning;
        }),"The incomplete scenario recovery was absent from accessible narration");
    }
    // Restore manually and verify that the original scenario can be selected
    // without a lingering native fault or a silently committed stale trace.
    set_edit_text(editor,draft);
    check(SendMessageW(selector,CB_SETCURSEL,1,0)!=CB_ERR,
        "Cannot retry scenario selection after incomplete recovery");
    SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(scenario_id,CBN_SELCHANGE),
        reinterpret_cast<LPARAM>(selector));pump();
    check(SendMessageW(selector,CB_GETCURSEL,0,0)==1&&
        view.step_index()==0&&view.go_to_step(view.step_count()-1)&&
        text(view,output_id)=="4:2\n9:2\n"&&spec==authored,
        "A correct retry did not recover after incomplete scenario rollback");
}

void scenario_change_rejects_silent_editor_stream(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    const auto authored=spec;
    SimulationView view(host,spec,"es");resize(view,820);
    check(view.go_to_step(view.step_count()-1),
        "Cannot prepare an applied trace before a silent editor failure");
    const auto old_step=view.step_index();
    const auto old_count=view.step_count();
    const auto old_output=text(view,output_id);
    const auto old_array=name(GetDlgItem(view.window(),array_id));
    const auto old_reading=view.reading_regions()[2].key;
    const auto selector=GetDlgItem(view.window(),scenario_id);
    const auto editor=GetDlgItem(view.window(),input_id);
    check(selector&&editor,"Cannot inspect scenario and text editor");

    // Keep an unsubmitted, scrollable draft independent from the applied
    // trace. A rejected scenario must not displace its selection or reading.
    std::string draft;
    for(int i=0;i<64;++i)draft+="linea_"+std::to_string(i)+"\n";
    draft+="árbol";
    set_edit_text(editor,draft);
    // Insert a genuine native edit after the initial stream, so a needless
    // rollback stream can be detected by the loss of Undo history.
    const CHARRANGE at_end{-1,-1};
    SendMessageW(editor,EM_EXSETSEL,0,reinterpret_cast<LPARAM>(&at_end));
    SendMessageW(editor,EM_REPLACESEL,TRUE,reinterpret_cast<LPARAM>(L"X"));
    draft+="X";
    check(text(view,input_id)==draft&&SendMessageW(editor,EM_CANUNDO,0,0)!=FALSE,
        "Cannot prepare an undoable native edit in the previous draft");
    const CHARRANGE selected{10,17};
    SendMessageW(editor,EM_EXSETSEL,0,reinterpret_cast<LPARAM>(&selected));
    SendMessageW(editor,WM_VSCROLL,MAKEWPARAM(SB_BOTTOM,0),0);
    const auto original_reading=scroll_state(editor);
    check(original_reading.has_range&&original_reading.first>0&&
        original_reading.selection.cpMin==selected.cpMin&&
        original_reading.selection.cpMax==selected.cpMax,
        "Cannot prepare a selected, scrolled draft before a scenario failure");

    struct SilentStreams {int streamed=0,literal_fallbacks=0;} failures;
    const auto skip_first_two=[](HWND child,UINT message,WPARAM wp,LPARAM lp,
            UINT_PTR,DWORD_PTR raw)->LRESULT{
        auto& state=*reinterpret_cast<SilentStreams*>(raw);
        if(message==EM_STREAMIN&&++state.streamed<=2){
            // The candidate stream does not write anything. A second stream
            // would be unnecessary and would discard the draft's Undo history.
            return 0;
        }
        if(message==EM_REPLACESEL)++state.literal_fallbacks;
        return DefSubclassProc(child,message,wp,lp);
    };
    constexpr UINT_PTR hook_id=0x5349534e;
    check(SetWindowSubclass(editor,skip_first_two,hook_id,
        reinterpret_cast<DWORD_PTR>(&failures))!=FALSE,
        "Cannot inject silent native text-stream rejections");
    struct Unhook {
        HWND window;SUBCLASSPROC callback;UINT_PTR id;
        ~Unhook(){if(IsWindow(window))RemoveWindowSubclass(window,callback,id);}
    } guard{editor,skip_first_two,hook_id};

    check(SendMessageW(selector,CB_SETCURSEL,1,0)!=CB_ERR,
        "Cannot select the alternative scenario");
    SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(scenario_id,CBN_SELCHANGE),
        reinterpret_cast<LPARAM>(selector));pump();
    const auto after=scroll_state(editor);
    const auto diagnostic=text(view,error_id);
    // The candidate did not write anything, so rollback must not stream or
    // replace the already-intact document, selection or Undo history.
    check(failures.streamed==1&&failures.literal_fallbacks==0&&
        SendMessageW(editor,EM_CANUNDO,0,0)!=FALSE&&
        diagnostic.find("RichEdit no conservó los datos del escenario.")!=std::string::npos&&
        SendMessageW(selector,CB_GETCURSEL,0,0)==0&&
        view.step_index()==old_step&&view.step_count()==old_count&&
        text(view,output_id)==old_output&&
        name(GetDlgItem(view.window(),array_id))==old_array&&
        view.reading_regions()[2].key==old_reading&&
        text(view,input_id)==draft&&
        after.selection.cpMin==selected.cpMin&&
        after.selection.cpMax==selected.cpMax&&after.first>0&&
        spec==authored,
        "Silent editor rejection committed another model or lost draft reading");
    check(std::ranges::any_of(view.reading_regions(),[&](const auto& region){
        return region.target==GetDlgItem(view.window(),error_id)&&
            region.source_text==diagnostic;
    }),"The silent editor rejection did not publish an accessible error");

    // End fault injection before testing recovery. The first attempt kept
    // the old draft intact, so it correctly consumed only one blocked stream.
    check(RemoveWindowSubclass(editor,skip_first_two,hook_id)!=FALSE,
        "Cannot stop the silent stream rejection before retrying");
    // No permanent fault was installed: the next selection must work.
    check(SendMessageW(selector,CB_SETCURSEL,1,0)!=CB_ERR,
        "Cannot retry the scenario after silent rejection");
    SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(scenario_id,CBN_SELCHANGE),
        reinterpret_cast<LPARAM>(selector));pump();
    check(SendMessageW(selector,CB_GETCURSEL,0,0)==1&&
        view.step_index()==0&&view.go_to_step(view.step_count()-1)&&
        text(view,output_id)=="4:2\n9:2\n"&&spec==authored,
        "The scenario did not succeed after a silent native editor rejection");
}

void editable_data(HWND host,const std::filesystem::path& captures) {
    auto spec=fixture(SimulationViewMode::walkthrough);SimulationView view(host,spec,"es");resize(view,820);
    check(view.go_to_step(view.step_count()-1),"Cannot prepare an edited data test");
    const auto previous_output=text(view,output_id),previous_array=name(GetDlgItem(view.window(),array_id));const auto previous_step=view.step_index();
    set_edit_text(GetDlgItem(view.window(),input_id),"1\n2147483648\n");click(view,apply_id);
    check(view.step_index()==previous_step&&text(view,output_id)==previous_output&&name(GetDlgItem(view.window(),array_id))==previous_array,
        "An invalid edited integer partially replaced the last valid trace");
    check(!text(view,error_id).empty()&&text(view,input_id)=="1\n2147483648\n","Rejected input or its visible error was discarded");
    const auto rejected=text(view,error_id);click(view,previous_id);
    check(text(view,error_id)==rejected&&text(view,input_id)=="1\n2147483648\n",
        "Navigating the last valid trace hid the unresolved edited-data error");
    click(view,next_id);check(text(view,error_id)==rejected&&text(view,output_id)==previous_output,
        "Returning to a frame silently accepted the rejected input");
    set_edit_text(GetDlgItem(view.window(),input_id),"7\r\n-2\r\n7\r\n");click(view,apply_id);
    check(SendMessageW(GetDlgItem(view.window(),step_selector_id),CB_GETCOUNT,0,0)==static_cast<LRESULT>(view.step_count()),
        "Applying input left old entries in the step selector");
    check(view.step_index()==0&&text(view,error_id).empty()&&view.go_to_step(view.step_count()-1)&&text(view,output_id)=="-2:1\n7:2\n",
        "Applying valid input retained authored results instead of recalculating");
    const auto changed_identity=view.reading_regions()[2].key;
    click(view,restore_id);check(view.step_index()==0&&view.go_to_step(view.step_count()-1)&&text(view,output_id)==previous_output,
        "Restoring data did not return to the active scenario");
    check(view.reading_regions()[2].key!=changed_identity,"Different data borrowed a dynamic reading identity");
    const auto selector=GetDlgItem(view.window(),scenario_id);SendMessageW(selector,CB_SETCURSEL,1,0);
    SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(scenario_id,CBN_SELCHANGE),reinterpret_cast<LPARAM>(selector));pump();
    check(view.step_index()==0&&view.go_to_step(view.step_count()-1)&&text(view,output_id)=="4:2\n9:2\n"&&
        text(view,variables_id).find("mayores: 4, 9")!=std::string::npos,"Selecting a native scenario did not calculate its tie");
    resize(view,820);if(!captures.empty())capture(view.window(),captures/"edited-scenario-tie.bmp");
    SendMessageW(selector,CB_SETCURSEL,2,0);SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(scenario_id,CBN_SELCHANGE),reinterpret_cast<LPARAM>(selector));pump();
    check(view.step_count()==1&&view.step_index()==0&&text(view,output_id).empty()&&
        SendMessageW(GetDlgItem(view.window(),step_selector_id),CB_GETCOUNT,0,0)==1&&
        SendMessageW(GetDlgItem(view.window(),step_selector_id),CB_GETCURSEL,0,0)==0&&
        !IsWindowEnabled(GetDlgItem(view.window(),next_id)),"The empty scenario fabricated another step or output");
    check(name(GetDlgItem(view.window(),array_id)).find("No hay valores")!=std::string::npos,"Empty accessible array is ambiguous");
}
void modes(HWND host,const std::filesystem::path& captures) {
    for(const auto [mode,file]:std::array{
            std::pair{SimulationViewMode::array,"array-wide.bmp"},std::pair{SimulationViewMode::groups,"groups-wide.bmp"},
            std::pair{SimulationViewMode::candidates,"candidates-wide.bmp"},std::pair{SimulationViewMode::summary,"summary-wide.bmp"}}){
        auto spec=fixture(mode);spec.editable=false;
        // The lesson reader handles canvas mouse messages for its drag gestures.
        // Simulate a consuming parent handler to protect the click interaction.
        SimulationCallbacks gestures{};
        gestures.passive_gesture=[](HWND,UINT message,WPARAM,LPARAM)->std::optional<LRESULT>{
            if(message==WM_LBUTTONDOWN||message==WM_LBUTTONUP)return LRESULT{0};
            return std::nullopt;
        };
        SimulationView view(host,spec,"es",gestures);resize(view,960);
        const auto navigation_selector=GetDlgItem(view.window(),step_selector_id);
        check(navigation_selector&&bool(GetWindowLongPtrW(navigation_selector,GWL_STYLE)&WS_VISIBLE)==
            (mode==SimulationViewMode::candidates),
            "Static and group views should not show the step selector");
        if(mode==SimulationViewMode::groups){
            const auto group=GetDlgItem(view.window(),group_first_id);check(group&&SendMessageW(group,BM_GETCHECK,0,0)==BST_CHECKED,"The group selector lacks its initial checked state");
            SendMessageW(group,WM_KEYDOWN,VK_RIGHT,1);pump();
            check(view.step_index()==1&&SendMessageW(GetDlgItem(view.window(),group_first_id+1),BM_GETCHECK,0,0)==BST_CHECKED,
                "Keyboard group navigation did not update the radio state");
            check(text(view,variables_id).find("inicio: 1\nfin (exclusivo): 5")!=std::string::npos&&text(view,variables_id).find("frecuencia: 4")!=std::string::npos,
                "Group selection showed another group's interval or frequency");
            check(name(GetDlgItem(view.window(),array_id)).find("[1, 5)")!=std::string::npos,"The selected interval has no non-color description");
            click_array_cell(view,5);
            check(view.step_index()==2&&SendMessageW(GetDlgItem(view.window(),group_first_id+2),BM_GETCHECK,0,0)==BST_CHECKED&&
                text(view,variables_id).find("frecuencia: 1")!=std::string::npos,
                "Clicking a rendered cell did not select its group after the parent consumed mouse events");
            click_array_cell(view,0,true);
            check(view.step_index()==2,"Dragging from a cell was incorrectly treated as a click");
            click_array_cell(view,0,false,true);
            check(view.step_index()==2,"Ctrl+click on an array cell changed the selected group");
            click_array_cell(view,0);
            check(view.step_index()==0&&SendMessageW(GetDlgItem(view.window(),group_first_id),BM_GETCHECK,0,0)==BST_CHECKED&&
                text(view,variables_id).find("frecuencia: 1")!=std::string::npos,
                "Clicking the first cell did not restore its group or radio selection");
            RECT selector{},array{};GetWindowRect(group,&selector);GetWindowRect(GetDlgItem(view.window(),array_id),&array);
            check(selector.bottom<=array.top,"The native group selector is not before the array");
            wchar_t statistics_class[96]{};GetClassNameW(GetDlgItem(view.window(),variables_id),statistics_class,96);
            check(std::wstring_view(statistics_class)==L"LearnGameAndEngineDev.SimulationStatistics",
                "Statistics fell back to a paragraph instead of the real value cards");
            const auto reading=view.reading_regions();check(std::ranges::any_of(reading,[](const auto& region){
                return region.target&&GetDlgCtrlID(region.target)==variables_id&&region.passive_label&&region.source_text.find("frecuencia: 1")!=std::string::npos;}),
                "The current large value cards lack their accessible narration summary");
        }else if(mode==SimulationViewMode::candidates){
            check(view.step_count()==3&&text(view,step_id)=="Grupo 1 de 3","Candidates mode did not count completed groups correctly");
            check(text(view,variables_id).find("Valor examinado: -8")!=std::string::npos,"Candidates mode did not identify its first examined value");click(view,next_id);
            check(text(view,variables_id).find("Valor examinado: 3")!=std::string::npos&&text(view,variables_id).find("Valor examinado: -8")==std::string::npos,
                "Advancing retained the previous examined candidate");
            check(text(view,step_id)=="Grupo 2 de 3","The completed-group counter did not advance with its examined value");
            check(text(view,variables_id).find("máxima: 4")!=std::string::npos&&text(view,output_id)=="-8:1\n3:4\n","Candidate state was not derived from its completion frame");
            check(SendMessageW(navigation_selector,CB_GETCOUNT,0,0)==static_cast<LRESULT>(view.step_count()),
                "Candidate selector does not contain each computed group");
            SendMessageW(navigation_selector,CB_SETCURSEL,2,0);
            SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(step_selector_id,CBN_SELCHANGE),
                reinterpret_cast<LPARAM>(navigation_selector));pump();
            check(view.step_index()==2&&text(view,output_id)=="-8:1\n3:4\n10:1\n",
                "Jumping to a candidate group did not refresh the complete trace");
            click_array_cell(view,2);
            check(view.step_index()==1&&text(view,output_id)=="-8:1\n3:4\n"&&
                SendMessageW(navigation_selector,CB_GETCURSEL,0,0)==1,
                "Clicking a member of the middle group did not select its completed candidate frame");
        }else{
            click_array_cell(view,0);
            check(view.step_index()==0,"Static array or summary reacted to a cell click");
            check(view.step_count()==1&&!(GetWindowLongPtrW(GetDlgItem(view.window(),next_id),GWL_STYLE)&WS_VISIBLE),"A static mode has visible step controls");
            if(mode==SimulationViewMode::summary)check(text(view,variables_id)=="máxima: 4\nmayores: 3","Summary values were not calculated");
            else {check(name(GetDlgItem(view.window(),array_id)).find("Grupo 2: índices 1 a 4")!=std::string::npos,
                "Colored groups have no corresponding non-color group identity");group_colors_are_visible(GetDlgItem(view.window(),array_id));}
        }
        // This isolated host has no layout_changed callback to apply the
        // new height after navigation, unlike the production lesson parent.
        resize(view,960);
        bounds(view,file);if(!captures.empty())capture(view.window(),captures/file);
        view.set_text_scale(150);resize(view,340);bounds(view,file);
        if(mode==SimulationViewMode::groups&&!captures.empty())capture(view.window(),captures/"groups-narrow-150.bmp");
        if(mode==SimulationViewMode::groups||mode==SimulationViewMode::candidates){const auto selector=GetDlgItem(view.window(),scenario_id);
            SendMessageW(selector,CB_SETCURSEL,2,0);SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(scenario_id,CBN_SELCHANGE),reinterpret_cast<LPARAM>(selector));pump();
            check(view.step_index()==0&&view.step_count()==1&&name(GetDlgItem(view.window(),array_id)).find("No hay valores")!=std::string::npos,
                "An empty group/candidate scenario reused a prior group's state");
            if(mode==SimulationViewMode::groups)check(!GetDlgItem(view.window(),group_first_id),"An empty group view retained a stale radio option");}
    }
}
void text_and_independent_views(HWND host,const std::filesystem::path& captures) {
    auto spec=fixture(SimulationViewMode::summary);spec.text_values=true;spec.scenarios.clear();
    spec.values={std::string("patio"),std::string("sol"),std::string("faro"),std::string("patio"),std::string("sol")};
    SimulationView first(host,spec,"es"),second(host,spec,"es");resize(first,800);resize(second,800);
    check(text(first,output_id)=="faro:1\npatio:2\nsol:2\n"&&text(first,variables_id)=="máxima: 2\nmayores: \"patio\", \"sol\"",
        "Text array maxima and ties differ from their input");
    set_edit_text(GetDlgItem(first.window(),input_id)," sitio \n sitio \nsol");click(first,apply_id);
    check(text(first,output_id)==" sitio :2\nsol:1\n"&&text(second,output_id)=="faro:1\npatio:2\nsol:2\n",
        "Editing text lost meaningful spaces or modified another view");
    const auto long_input=std::string(120,'x')+"\n😀";
    set_edit_text(GetDlgItem(first.window(),input_id),long_input);click(first,apply_id);
    const auto long_trace=build_simulation_trace(spec,simulation_parse_input(spec,long_input));
    check(text(first,explanation_id)==long_trace.frames.back().explanation&&text(first,explanation_id).find("😀")!=std::string::npos,
        "The native explanation lost the literal Unicode surrogate pair");
    const auto literal_text=rich_edit_contents(first),original_fonts=rich_edit_fonts(first,100);
    const auto apply_scale=[&](int percentage){
        const auto before=layout_snapshot(first);first.set_text_scale(percentage);
        const auto before_pump=layout_snapshot(first);
        try{
            resize(first,340);bounds(first,"narrow long edited text after zoom");
            check(rich_edit_contents(first)==literal_text,"Zoom changed literal simulation text, including its Unicode or final newline");
            check(rich_edit_fonts(first,percentage)==original_fonts,"Zoom changed the base or first-character font");
            check(text(first,explanation_id)==long_trace.frames.back().explanation&&text(first,input_id)==long_input,
                "Zoom changed the calculated explanation or edited source data");
        }catch(...){
            report_layout_difference("immediately after zoom",before,before_pump);
            report_layout_difference("after measurement and pump",before_pump,layout_snapshot(first));
            if(!captures.empty())capture(first.window(),captures/"text-restored-zoom-failure.bmp");throw;
        }
        return first.height_for_width(340);
    };
    const auto narrow=apply_scale(150);
    if(!captures.empty())capture(first.window(),captures/"text-narrow-long-value.bmp");
    const auto original_layout=layout_snapshot(first);resize(first,800);
    check(first.height_for_width(800)<narrow,"Widening long text retained the previous narrow height");
    resize(first,340);check(first.height_for_width(340)==narrow,"Returning to the same narrow layout changed its height");
    check(apply_scale(100)<narrow,"Reducing text scale retained the enlarged layout");
    const auto restored=apply_scale(150);const auto normalized_layout=layout_snapshot(first);
    // RichEdit may normalize its final empty line on the first restoration.
    // The actual contract is preserved content, fitted text and a stable layout
    // thereafter; every subsequent restoration must match exactly.
    if(restored!=narrow){std::cout<<"INFO first zoom restoration height "<<narrow<<" -> "<<restored<<'\n';
        report_layout_difference("first restoration",original_layout,normalized_layout);}
    for(int cycle=1;cycle<=3;++cycle){
        check(apply_scale(100)<restored,"A repeated zoom reduction retained the enlarged layout");
        const auto repeated=apply_scale(150);
        if(repeated!=restored){report_layout_difference("unstable repeated restoration",normalized_layout,layout_snapshot(first));
            if(!captures.empty())capture(first.window(),captures/"text-restored-zoom-failure.bmp");
            throw std::runtime_error("Zoom restoration cycle "+std::to_string(cycle)+" changed the normalized height from "+
                std::to_string(restored)+" to "+std::to_string(repeated));}
    }
    check(text(second,output_id)=="faro:1\npatio:2\nsol:2\n"&&rich_edit_scale(GetDlgItem(second.window(),input_id))==100,
        "Repeated zoom altered another simulation's data or scale");
    if(!captures.empty())capture(first.window(),captures/"text-restored-zoom-150.bmp");
}
void input_format_conversion_rejects_native_failures(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    spec.text_values=true;
    spec.values={std::string("patio"),std::string("patio")};
    spec.scenarios.clear();
    const auto authored=spec;
    SimulationView view(host,spec,"es");resize(view,820);
    check(view.go_to_step(view.step_count()-1),
        "Cannot prepare the applied text trace for input-format failures");
    const auto step=view.step_index(),steps=view.step_count();
    const auto output_before=text(view,output_id);
    const auto editor=GetDlgItem(view.window(),input_id);
    const auto format=GetDlgItem(view.window(),input_format_id);
    const auto output=GetDlgItem(view.window(),output_id);
    check(editor&&format&&output&&SendMessageW(format,CB_GETCURSEL,0,0)==0,
        "Missing native controls for editable text format conversion");
    const auto select=[&](int index){
        check(SendMessageW(format,CB_SETCURSEL,index,0)!=CB_ERR,
            "Cannot select the requested editable input format");
        SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(input_format_id,CBN_SELCHANGE),
            reinterpret_cast<LPARAM>(format));pump();
    };
    const auto current_error_is_accessible=[&]{
        const auto diagnostic=text(view,error_id);
        check(std::ranges::any_of(view.reading_regions(),[&](const auto& region){
            return region.target==GetDlgItem(view.window(),error_id)&&
                region.source_text==diagnostic;
        }),"Input-format rejection did not expose the visible error to narration");
    };

    set_edit_text(editor,"sol\nluna");
    const CHARRANGE selection{1,3};
    SendMessageW(editor,EM_EXSETSEL,0,reinterpret_cast<LPARAM>(&selection));
    int stream_attempts=0;
    const auto skip_once=[](HWND child,UINT message,WPARAM wp,LPARAM lp,
            UINT_PTR,DWORD_PTR raw)->LRESULT{
        auto& count=*reinterpret_cast<int*>(raw);
        if(message==EM_STREAMIN&&++count==1)return 0;
        return DefSubclassProc(child,message,wp,lp);
    };
    constexpr UINT_PTR input_hook_id=0x53494653;
    check(SetWindowSubclass(editor,skip_once,input_hook_id,
        reinterpret_cast<DWORD_PTR>(&stream_attempts))!=FALSE,
        "Cannot inject a silent conversion stream rejection");
    struct Unhook {
        HWND window;SUBCLASSPROC callback;UINT_PTR id;
        ~Unhook(){if(IsWindow(window))RemoveWindowSubclass(window,callback,id);}
    } input_guard{editor,skip_once,input_hook_id};
    select(1);
    CHARRANGE returned{};
    SendMessageW(editor,EM_EXGETSEL,0,reinterpret_cast<LPARAM>(&returned));
    check(stream_attempts==1&&SendMessageW(format,CB_GETCURSEL,0,0)==0&&
        text(view,input_id)=="sol\nluna"&&
        returned.cpMin==selection.cpMin&&returned.cpMax==selection.cpMax&&
        text(view,error_id).find("RichEdit no conservó el formato solicitado.")!=std::string::npos&&
        text(view,output_id)==output_before&&view.step_index()==step&&
        view.step_count()==steps&&spec==authored,
        "Silent conversion wrote or committed an unconfirmed format");
    current_error_is_accessible();

    // Retrying a valid conversion changes only the pending draft, never the
    // already calculated trace. The native input format reflects the switch.
    select(1);
    check(stream_attempts==2&&SendMessageW(format,CB_GETCURSEL,0,0)==1&&
        text(view,input_id)=="[\"sol\", \"luna\"]"&&
        text(view,error_id).empty()&&view.step_index()==step&&
        text(view,output_id)==output_before&&spec==authored,
        "Valid conversion could not follow a silently rejected attempt");

    // This time the editor accepts the new text, but RichEdit rejects a
    // later output zoom while the UI is being updated. Format and draft must
    // both roll back before showing the failure and enabling another retry.
    const auto original_json=text(view,input_id);
    const CHARRANGE json_selection{2,5};
    SendMessageW(editor,EM_EXSETSEL,0,reinterpret_cast<LPARAM>(&json_selection));
    int remaining=1;
    const auto fail_zoom=[](HWND child,UINT message,WPARAM wp,LPARAM lp,
            UINT_PTR,DWORD_PTR raw)->LRESULT{
        auto& count=*reinterpret_cast<int*>(raw);
        if(message==EM_SETZOOM&&count>0){--count;return FALSE;}
        return DefSubclassProc(child,message,wp,lp);
    };
    constexpr UINT_PTR output_hook_id=0x5349465a;
    check(SetWindowSubclass(output,fail_zoom,output_hook_id,
        reinterpret_cast<DWORD_PTR>(&remaining))!=FALSE,
        "Cannot inject late failure when presenting a format change");
    Unhook output_guard{output,fail_zoom,output_hook_id};
    select(0);
    SendMessageW(editor,EM_EXGETSEL,0,reinterpret_cast<LPARAM>(&returned));
    check(remaining==0&&SendMessageW(format,CB_GETCURSEL,0,0)==1&&
        text(view,input_id)==original_json&&
        returned.cpMin==json_selection.cpMin&&returned.cpMax==json_selection.cpMax&&
        text(view,error_id).find("RichEdit rechazó la escala de la salida.")!=std::string::npos&&
        text(view,output_id)==output_before&&view.step_index()==step&&
        view.step_count()==steps&&spec==authored,
        "Late native conversion failure discarded the previous draft or input format");
    current_error_is_accessible();

    select(0);
    check(SendMessageW(format,CB_GETCURSEL,0,0)==0&&
        text(view,input_id)=="sol\nluna"&&text(view,error_id).empty()&&
        view.step_index()==step&&text(view,output_id)==output_before&&
        spec==authored,
        "Input-format conversion did not recover after a late native failure");
}

void input_format_rejection_survives_repeated_richedit_failure(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    spec.text_values=true;
    spec.values={std::string("patio"),std::string("patio")};
    spec.scenarios.clear();
    const auto authored=spec;
    SimulationView view(host,spec,"es");resize(view,820);
    check(view.go_to_step(view.step_count()-1),
        "Cannot prepare a completed text trace for repeated RichEdit failures");
    const auto old_step=view.step_index(),old_count=view.step_count();
    const auto old_output=text(view,output_id);
    const auto editor=GetDlgItem(view.window(),input_id);
    const auto format=GetDlgItem(view.window(),input_format_id);
    const auto output=GetDlgItem(view.window(),output_id);
    const auto warning_control=GetDlgItem(view.window(),error_id);
    check(editor&&format&&output&&warning_control,
        "Missing native controls for repeated format-warning failures");
    set_edit_text(editor,"sol\nluna");
    const CHARRANGE selection{1,3};
    SendMessageW(editor,EM_EXSETSEL,0,reinterpret_cast<LPARAM>(&selection));

    // First fault rejects the new format's presentation. The second rejects
    // even the rollback's attempt to redraw the warning with RichEdit.
    int zoom_rejections=2;
    const auto reject_zoom=[](HWND child,UINT message,WPARAM wp,LPARAM lp,
            UINT_PTR,DWORD_PTR raw)->LRESULT{
        auto& remaining=*reinterpret_cast<int*>(raw);
        if(message==EM_SETZOOM&&remaining>0){--remaining;return FALSE;}
        return DefSubclassProc(child,message,wp,lp);
    };
    constexpr UINT_PTR hook_id=0x53494657;
    check(SetWindowSubclass(output,reject_zoom,hook_id,
        reinterpret_cast<DWORD_PTR>(&zoom_rejections))!=FALSE,
        "Cannot inject two consecutive RichEdit zoom rejections");
    struct Unhook {
        HWND child;SUBCLASSPROC callback;UINT_PTR id;
        ~Unhook(){if(IsWindow(child))RemoveWindowSubclass(child,callback,id);}
    } guard{output,reject_zoom,hook_id};
    const auto select=[&]{
        check(SendMessageW(format,CB_SETCURSEL,1,0)!=CB_ERR,
            "Cannot request the JSON format");
        SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(input_format_id,CBN_SELCHANGE),
            reinterpret_cast<LPARAM>(format));pump();
    };
    select();
    const auto warning=text(view,error_id);
    CHARRANGE returned{};
    SendMessageW(editor,EM_EXGETSEL,0,reinterpret_cast<LPARAM>(&returned));
    check(zoom_rejections==0&&
        SendMessageW(format,CB_GETCURSEL,0,0)==0&&
        text(view,input_id)=="sol\nluna"&&
        warning.find("No se cambió el formato;")!=std::string::npos&&
        warning.find("RichEdit rechazó la escala de la salida.")!=std::string::npos&&
        warning.find("No se pudo presentar el aviso con RichEdit:")!=std::string::npos&&
        warning.find("No se pudo actualizar la simulación.")==std::string::npos&&
        returned.cpMin==selection.cpMin&&returned.cpMax==selection.cpMax&&
        text(view,output_id)==old_output&&
        view.step_index()==old_step&&view.step_count()==old_count&&
        control_shown(warning_control)&&spec==authored,
        "Repeated RichEdit failures hid the conversion error or committed an unconfirmed format");
    check(name(warning_control)==warning&&
        std::ranges::any_of(view.reading_regions(),[&](const auto& region){
            return region.target==warning_control&&region.source_text==warning;
        }),"The direct Win32 fallback did not update the accessible warning and narration");

    // The fault injection is exhausted. A normal retry must convert the
    // same pending draft without changing the applied model or its step.
    select();
    check(SendMessageW(format,CB_GETCURSEL,0,0)==1&&
        text(view,input_id)=="[\"sol\", \"luna\"]"&&
        text(view,error_id).empty()&&
        view.step_index()==old_step&&view.step_count()==old_count&&
        text(view,output_id)==old_output&&spec==authored,
        "A repeated warning failure prevented a later valid format conversion");
}

void input_format_callback_failure_keeps_converted_draft(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    spec.text_values=true;
    spec.values={std::string("patio"),std::string("patio")};
    spec.scenarios.clear();
    const auto authored=spec;
    bool nested_conversion=false,throw_on_rejected=false,nested_ok=false;
    int notifications=0;
    SimulationView* current=nullptr;
    SimulationCallbacks callbacks{};
    callbacks.changed=[&]{
        ++notifications;
        if(nested_conversion){
            nested_conversion=false;
            nested_ok=current->go_to_step(0);
            throw std::runtime_error("Fallo QA tras convertir la lista");
        }
        if(throw_on_rejected){
            throw_on_rejected=false;
            throw std::runtime_error("Fallo QA tras rechazo del formato");
        }
    };
    SimulationView view(host,spec,"es",callbacks);current=&view;
    resize(view,820);
    check(view.go_to_step(view.step_count()-1),
        "Cannot prepare the applied text trace before a format notification error");
    const auto previous_count=view.step_count();
    const auto editor=GetDlgItem(view.window(),input_id);
    const auto format=GetDlgItem(view.window(),input_format_id);
    check(editor&&format,"Missing editable input controls");
    const auto select=[&](int index){
        check(SendMessageW(format,CB_SETCURSEL,index,0)!=CB_ERR,
            "Cannot choose the requested text format");
        SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(input_format_id,CBN_SELCHANGE),
            reinterpret_cast<LPARAM>(format));pump();
    };
    set_edit_text(editor,"sol\nluna");
    nested_conversion=true;
    select(1);
    const auto warning=text(view,error_id);
    check(nested_ok&&notifications>=2&&
        SendMessageW(format,CB_GETCURSEL,0,0)==1&&
        text(view,input_id)=="[\"sol\", \"luna\"]"&&
        view.step_index()==0&&view.step_count()==previous_count&&
        text(view,output_id).empty()&&
        warning.find("Formato convertido; falló la notificación del cambio.")!=std::string::npos&&
        warning.find("Fallo QA tras convertir la lista")!=std::string::npos&&
        warning.find("No se cambió el formato")==std::string::npos&&
        spec==authored,
        "A conversion observer exception discarded the accepted format or a nested step");
    check(std::ranges::any_of(view.reading_regions(),[&](const auto& region){
        return region.target==GetDlgItem(view.window(),error_id)&&
            region.source_text==warning;
    }),"An accepted conversion's observer warning was absent from narration");

    // Now reject an actually malformed JSON draft, and throw from its
    // error-notification observer. The rejection is still the reason to
    // display, rather than a false native presentation failure.
    const std::string malformed="[\"sol\",]";
    set_edit_text(editor,malformed);
    throw_on_rejected=true;
    select(0);
    const auto rejected=text(view,error_id);
    check(SendMessageW(format,CB_GETCURSEL,0,0)==1&&
        text(view,input_id)==malformed&&
        rejected.find("No se cambió el formato; se conservaron los datos escritos.")!=std::string::npos&&
        rejected.find("No se pudo actualizar la simulación.")==std::string::npos&&
        view.step_index()==0&&view.step_count()==previous_count&&spec==authored,
        "A rejected format's observer exception hid the invalid-input diagnosis");

    set_edit_text(editor,"[\"sol\", \"luna\"]");
    select(0);
    check(SendMessageW(format,CB_GETCURSEL,0,0)==0&&
        text(view,input_id)=="sol\nluna"&&text(view,error_id).empty()&&
        view.step_index()==0&&view.step_count()==previous_count&&
        view.go_to_step(view.step_count()-1)&&
        text(view,output_id)=="patio:2\n"&&spec==authored,
        "A valid format retry changed the already-applied trace or retained stale warnings");
}

void input_format_conversion_reports_unrecoverable_draft(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    spec.text_values=true;
    spec.values={std::string("patio"),std::string("patio")};
    spec.scenarios.clear();
    const auto original=spec;
    SimulationView view(host,spec,"es");resize(view,820);
    check(view.go_to_step(view.step_count()-1),
        "Cannot prepare the applied trace for a failed editor recovery");
    const auto old_step=view.step_index();
    const auto old_count=view.step_count();
    const auto old_output=text(view,output_id);
    const auto editor=GetDlgItem(view.window(),input_id);
    const auto format=GetDlgItem(view.window(),input_format_id);
    const auto output=GetDlgItem(view.window(),output_id);
    check(editor&&format&&output,"Missing editable text conversion controls");
    const auto select=[&](int index){
        check(SendMessageW(format,CB_SETCURSEL,index,0)!=CB_ERR,
            "Cannot select the text input format in a native failure test");
        SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(input_format_id,CBN_SELCHANGE),
            reinterpret_cast<LPARAM>(format));pump();
    };

    set_edit_text(editor,"sol\nluna");
    select(1);
    const auto json=text(view,input_id);
    check(json=="[\"sol\", \"luna\"]"&&SendMessageW(format,CB_GETCURSEL,0,0)==1,
        "Cannot prepare the valid quoted-list draft before the native failure");
    struct Failures {int streams=0,zoom=0,replace=0,text=0;} failures;
    const auto reject_editor=[](HWND child,UINT message,WPARAM wp,LPARAM lp,
            UINT_PTR,DWORD_PTR raw)->LRESULT{
        auto& state=*reinterpret_cast<Failures*>(raw);
        if(message==EM_STREAMIN&&++state.streams==2){
            auto* stream=reinterpret_cast<EDITSTREAM*>(lp);
            if(stream)stream->dwError=ERROR_WRITE_FAULT;
            return 0;
        }
        if(message==EM_REPLACESEL){++state.replace;return 0;}
        if(message==WM_SETTEXT){++state.text;return FALSE;}
        return DefSubclassProc(child,message,wp,lp);
    };
    const auto reject_output=[](HWND child,UINT message,WPARAM wp,LPARAM lp,
            UINT_PTR,DWORD_PTR raw)->LRESULT{
        auto& state=*reinterpret_cast<Failures*>(raw);
        if(message==EM_SETZOOM&&state.zoom++==0)return FALSE;
        return DefSubclassProc(child,message,wp,lp);
    };
    {
        constexpr UINT_PTR editor_hook_id=0x53495545,output_hook_id=0x5349554f;
        check(SetWindowSubclass(editor,reject_editor,editor_hook_id,
            reinterpret_cast<DWORD_PTR>(&failures))!=FALSE,
            "Cannot reject all editor recovery routes");
        struct Unhook {
            HWND window;SUBCLASSPROC callback;UINT_PTR id;
            ~Unhook(){if(IsWindow(window))RemoveWindowSubclass(window,callback,id);}
        } editor_guard{editor,reject_editor,editor_hook_id};
        check(SetWindowSubclass(output,reject_output,output_hook_id,
            reinterpret_cast<DWORD_PTR>(&failures))!=FALSE,
            "Cannot inject the late presentation failure");
        Unhook output_guard{output,reject_output,output_hook_id};
        select(0);
        const auto notice=text(view,error_id);
        check(failures.streams==2&&failures.zoom>0&&failures.replace>=1&&failures.text>=1&&
            SendMessageW(format,CB_GETCURSEL,0,0)==1&&
            text(view,input_id)=="sol\nluna"&&
            notice.find("no se pudo restaurar el borrador anterior")!=std::string::npos&&
            notice.find("RichEdit rechazó la escala de la salida.")!=std::string::npos&&
            notice.find("se conservaron los datos escritos")==std::string::npos&&
            view.step_index()==old_step&&view.step_count()==old_count&&
            text(view,output_id)==old_output&&spec==original,
            "An unrecoverable native draft was falsely reported as preserved");
        check(std::ranges::any_of(view.reading_regions(),[&](const auto& region){
            return region.target==GetDlgItem(view.window(),error_id)&&
                region.source_text==notice;
        }),"The unrecoverable-draft warning was not exposed to narration");
    }

    // Recovery is still available: the learner can reenter the previous
    // quoted list without altering the already applied model and retry.
    set_edit_text(editor,json);
    select(0);
    check(SendMessageW(format,CB_GETCURSEL,0,0)==0&&
        text(view,input_id)=="sol\nluna"&&text(view,error_id).empty()&&
        view.step_index()==old_step&&view.step_count()==old_count&&
        text(view,output_id)==old_output&&spec==original,
        "Manual draft recovery did not allow the next format conversion");
}

void explicit_blank_label_button_prepares_but_does_not_apply(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    spec.text_values=true;spec.sort=false;spec.scenarios.clear();
    spec.values={std::string("patio"),std::string("sol")};
    const auto published=spec;
    SimulationView view(host,spec,"es");resize(view,820);
    const auto editor=GetDlgItem(view.window(),input_id);
    const auto format=GetDlgItem(view.window(),input_format_id);
    const auto insert=GetDlgItem(view.window(),add_empty_id);
    check(insert&&control_shown(insert)&&
          text(view,input_id)=="patio\nsol"&&
          SendMessageW(format,CB_GETCURSEL,0,0)==0,
        "The empty-label action is missing from a normal text editor");
    check(view.go_to_step(2),"The old traversal cannot be inspected");
    const auto prior_step=view.step_index(),prior_count=view.step_count();
    const auto prior_output=text(view,output_id);
    click(view,add_empty_id);
    check(text(view,input_id)=="[\"\", \"patio\", \"sol\"]"&&
          SendMessageW(format,CB_GETCURSEL,0,0)==1&&
          text(view,error_id).empty()&&
          view.step_index()==prior_step&&view.step_count()==prior_count&&
          text(view,output_id)==prior_output,
        "Preparing an empty label unexpectedly applied data or changed traversal");
    click(view,apply_id);
    check(view.step_index()==0&&view.step_count()>prior_count&&
          text(view,error_id).empty(),
        "Explicitly applying a prepared empty label did not create its own trace");
    const auto current_count=view.step_count();
    set_edit_text(editor,"[\"\",]");
    click(view,add_empty_id);
    check(text(view,input_id)=="[\"\",]"&&
          SendMessageW(format,CB_GETCURSEL,0,0)==1&&
          !text(view,error_id).empty()&&view.step_count()==current_count,
        "A rejected empty-label insertion erased invalid input or replaced the trace");
    click(view,restore_id);
    check(view.step_index()==0&&text(view,input_id)=="patio\nsol"&&
          SendMessageW(format,CB_GETCURSEL,0,0)==0&&spec==published,
        "Restoring after a blank-label edit corrupted the original authored data");
    auto numbers=fixture(SimulationViewMode::walkthrough);
    SimulationView numeric(host,numbers,"es");resize(numeric,820);
    check(!control_shown(GetDlgItem(numeric.window(),add_empty_id)),
        "A numeric editor exposed the text-only insertion action");
}

void empty_text_values(HWND host,const std::filesystem::path& captures) {
    const std::string empty_label="\"\" (cadena vacía)",space_label="\" \" (1 espacio)";
    const auto select=[](SimulationView& view,int id,int index) {
        const auto control=GetDlgItem(view.window(),id);
        check(control&&SendMessageW(control,CB_SETCURSEL,index,0)!=CB_ERR,"Cannot select the real simulation dropdown");
        SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(id,CBN_SELCHANGE),reinterpret_cast<LPARAM>(control));pump();
    };
    auto grouped=fixture(SimulationViewMode::groups);grouped.text_values=true;
    grouped.values={std::string(""),std::string("patio"),std::string("patio")};
    grouped.scenarios={{"empty","Colección vacía",{}},{"empty-label","Una etiqueta vacía",{std::string("")}},
        {"space","Vacía y espacio",{std::string(""),std::string(" ")}}};
    const auto authored=grouped;
    {
        SimulationView view(host,grouped,"es");resize(view,820);
        check(name(GetDlgItem(view.window(),array_id)).find("índice 0: "+empty_label)!=std::string::npos&&
            name(GetDlgItem(view.window(),group_first_id)).find(empty_label)!=std::string::npos,
            "An empty label has no unambiguous array or group-selector representation");
        check(text(view,variables_id)=="inicio: 0\nfin (exclusivo): 1\nfrecuencia: 1",
            "The empty label was omitted from its group interval");
        click(view,group_first_id+1);
        check(text(view,variables_id)=="inicio: 1\nfin (exclusivo): 3\nfrecuencia: 2"&&text(view,output_id)==":1\npatio:2\n",
            "Selecting patio changed raw values or reused the empty label's frequency");
        click(view,group_first_id);
        check(view.step_index()==0&&text(view,output_id)==":1\n","Returning to the empty group did not restore its raw output");
        select(view,scenario_id,1);
        check(view.step_count()==1&&!GetDlgItem(view.window(),group_first_id)&&
            name(GetDlgItem(view.window(),array_id)).find("No hay valores")!=std::string::npos&&text(view,output_id).empty(),
            "An empty collection retained an empty-label group");
        select(view,scenario_id,2);
        check(GetDlgItem(view.window(),group_first_id)&&!GetDlgItem(view.window(),group_first_id+1)&&
            text(view,variables_id)=="inicio: 0\nfin (exclusivo): 1\nfrecuencia: 1"&&text(view,output_id)==":1\n",
            "A scenario with one empty label became an empty collection");
        select(view,scenario_id,3);
        check(name(GetDlgItem(view.window(),group_first_id)).find(empty_label)!=std::string::npos&&
            name(GetDlgItem(view.window(),group_first_id+1)).find(space_label)!=std::string::npos,
            "Empty and space-only labels have indistinguishable native selectors");
        click(view,group_first_id+1);
        check(text(view,variables_id)=="inicio: 1\nfin (exclusivo): 2\nfrecuencia: 1"&&text(view,output_id)==":1\n :1\n",
            "A space-only label was trimmed or merged with the empty label");
        view.set_text_scale(150);resize(view,340);bounds(view,"empty-label selectors at narrow width");
        if(!captures.empty())capture(view.window(),captures/"empty-label-groups-narrow-150.bmp");
    }
    {
        // A label of one or two spaces must not begin as an invisible line
        // when the learner opens a new authored array-runs simulation.
        auto spaces=grouped;spaces.view=SimulationViewMode::walkthrough;
        spaces.values={std::string(" "),std::string("  ")};spaces.scenarios.clear();
        const auto authored_spaces=spaces;
        SimulationView view(host,spaces,"es");resize(view,820);
        const auto editor=GetDlgItem(view.window(),input_id);
        const auto format=GetDlgItem(view.window(),input_format_id);
        const auto visible=name(GetDlgItem(view.window(),array_id));
        check(format&&SendMessageW(format,CB_GETCURSEL,0,0)==1&&
            text(view,input_id)==R"([" ", "  "])"&&
            visible.find("\" \" (1 espacio)")!=std::string::npos&&
            visible.find("\"  \" (2 espacios)")!=std::string::npos&&
            spaces==authored_spaces,
            "Whitespace-only authored labels opened as invisible lines");
        set_edit_text(editor,R"(["", " "])");click(view,apply_id);
        check(text(view,error_id).empty()&&
            text(view,input_id)==R"(["", " "])"&&
            SendMessageW(format,CB_GETCURSEL,0,0)==1,
            "Applying empty and one-space values changed the explicit input format");
        click(view,restore_id);
        check(text(view,error_id).empty()&&
            text(view,input_id)==R"([" ", "  "])"&&
            SendMessageW(format,CB_GETCURSEL,0,0)==1&&
            spaces==authored_spaces,
            "Restoring whitespace-only authored data lost its JSON editor representation");
    }
    {
        auto candidates=grouped;candidates.view=SimulationViewMode::candidates;
        candidates.values={std::string(""),std::string(" ")};candidates.scenarios.clear();
        SimulationView view(host,candidates,"es");resize(view,820);
        check(view.step_count()==2&&text(view,variables_id)=="Etiqueta examinada: "+empty_label+
            "\nfrecuencia: 1\nmáxima: 1\nmayores: "+empty_label,
            "The empty string was presented as no candidate");
        const auto first=text(view,variables_id),output=text(view,output_id);const auto reading=view.reading_regions();
        click(view,next_id);
        check(text(view,variables_id)=="Etiqueta examinada: "+space_label+
            "\nfrecuencia: 1\nmáxima: 1\nmayores: "+empty_label+", "+space_label&&
            text(view,output_id)==":1\n :1\n","The tie lost or conflated the empty and space-only candidates");
        const auto regions=view.reading_regions();
        check(std::ranges::any_of(regions,[&](const auto& region){return region.source_text.find(
            "mayores: "+empty_label+", "+space_label)!=std::string::npos;}),
            "Current narration omitted one of the visibly distinct candidates");
        click(view,previous_id);const auto reversed=view.reading_regions();
        check(text(view,variables_id)==first&&text(view,output_id)==output&&reading.size()==reversed.size(),
            "Previous did not restore the empty-label candidate state");
        for(std::size_t i=0;i<reading.size();++i)
            check(reading[i].key==reversed[i].key&&reading[i].source_text==reversed[i].source_text,
                "Previous changed an empty-label reading identity or its text");
    }
    {
        auto spec=grouped;spec.view=SimulationViewMode::walkthrough;spec.values={std::string("")};spec.scenarios.clear();
        SimulationView view(host,spec,"es");resize(view,820);
        const auto editor=GetDlgItem(view.window(),input_id),format=GetDlgItem(view.window(),input_format_id);
        check(format&&SendMessageW(format,CB_GETCURSEL,0,0)==1&&text(view,input_id)=="[\"\"]",
            "An authored empty label did not open in the explicit list editor");
        const auto finish=[&] {
            while(view.step_index()+1<view.step_count()){
                const auto previous=view.step_index();click(view,next_id);
                check(view.step_index()==previous+1,"Next did not advance the empty-label traversal");}
        };
        finish();
        check(text(view,output_id)==":1\n"&&text(view,variables_id).find("máxima: 1\nmayores: "+empty_label)!=std::string::npos,
            "The complete traversal lost its empty-label maximum or changed the raw output");
        const auto original_step=view.step_index(),original_count=view.step_count();
        const auto original_array=name(GetDlgItem(view.window(),array_id)),original_output=text(view,output_id);
        select(view,input_format_id,0);
        check(SendMessageW(format,CB_GETCURSEL,0,0)==1&&text(view,input_id)=="[\"\"]"&&!text(view,error_id).empty()&&
            view.step_index()==original_step&&view.step_count()==original_count&&text(view,output_id)==original_output&&
            name(GetDlgItem(view.window(),array_id))==original_array,
            "Switching an empty label to line format silently discarded a value or applied data");
        set_edit_text(editor,"[\"\",]");click(view,apply_id);
        check(text(view,input_id)=="[\"\",]"&&!text(view,error_id).empty()&&view.step_index()==original_step&&
            text(view,output_id)==original_output,"Malformed list input partially replaced the last valid traversal");
        select(view,input_format_id,0);
        check(SendMessageW(format,CB_GETCURSEL,0,0)==1&&text(view,input_id)=="[\"\",]"&&
            view.step_index()==original_step&&text(view,output_id)==original_output,
            "Changing format discarded an invalid draft or applied it to the simulation");
        set_edit_text(editor,"[]");click(view,apply_id);
        check(view.step_index()==0&&view.step_count()==1&&text(view,error_id).empty()&&text(view,output_id).empty()&&
            text(view,variables_id).find("máxima: 0\nmayores: ninguno")!=std::string::npos,
            "Applying an empty collection fabricated an empty-string candidate");
        set_edit_text(editor,"[\"\", \" \"]");click(view,apply_id);finish();
        check(text(view,output_id)==":1\n :1\n"&&text(view,variables_id).find(
            "máxima: 1\nmayores: "+empty_label+", "+space_label)!=std::string::npos,
            "The list editor failed to preserve two distinct invisible text values");
        // Format conversion changes the pending draft only. It must not apply
        // that draft, restart the traversal or reinterpret legacy line syntax.
        set_edit_text(editor,"[\"patio\", \"patio\"]");
        const auto before_conversion=view.step_index();const auto before_output=text(view,output_id);
        select(view,input_format_id,0);
        check(SendMessageW(format,CB_GETCURSEL,0,0)==0&&text(view,input_id)=="patio\npatio"&&text(view,error_id).empty()&&
            view.step_index()==before_conversion&&text(view,output_id)==before_output,
            "Changing to line format applied the pending draft or reset the step");
        set_edit_text(editor,"[\"patio\"]");click(view,apply_id);finish();
        check(text(view,output_id)=="[\"patio\"]:1\n","Legacy line input was reinterpreted as a JSON list");
        const auto literal_step=view.step_index();const auto literal_output=text(view,output_id);
        select(view,input_format_id,1);
        check(SendMessageW(format,CB_GETCURSEL,0,0)==1&&text(view,input_id)=="[\"[\\\"patio\\\"]\"]"&&
            view.step_index()==literal_step&&text(view,output_id)==literal_output,
            "Converting a legacy bracketed label changed its value or the active traversal");
        click(view,apply_id);finish();check(text(view,output_id)==literal_output,"Applying the converted list changed a literal bracketed label");
        click(view,restore_id);
        check(view.step_index()==0&&SendMessageW(format,CB_GETCURSEL,0,0)==1&&text(view,input_id)=="[\"\"]",
            "Restore did not recover the authored empty label with a lossless editor format");
        finish();check(text(view,output_id)==":1\n","Restore retained edited data instead of the original empty label");
    }
    {
        // U+00A0 and zero-width/break controls are data, not empty strings.
        // Their visible names must survive Win32 accessible labels and the
        // editor's JSON round trip without applying a new candidate value.
        auto invisible=grouped;
        invisible.values={std::string{},std::string("\xC2\xA0"),
            std::string("\xE2\x80\x8B"),std::string("\xE2\x80\xA8")};
        invisible.scenarios.clear();
        const auto source=invisible;
        SimulationView view(host,invisible,"es");resize(view,820);
        const auto array_name=name(GetDlgItem(view.window(),array_id));
        const auto editable=text(view,input_id);
        check(array_name.find(R"("" (cadena vacía))")!=std::string::npos&&
            array_name.find(R"("\u00a0")")!=std::string::npos&&
            array_name.find(R"("\u200b")")!=std::string::npos&&
            array_name.find(R"("\u2028")")!=std::string::npos&&
            editable.find(R"("\u00a0")")!=std::string::npos&&
            editable.find(R"("\u200b")")!=std::string::npos&&
            editable.find(R"("\u2028")")!=std::string::npos&&
            name(GetDlgItem(view.window(),group_first_id+1)).find(R"("\u00a0")")!=std::string::npos&&
            invisible==source,
            "Invisible Unicode became an ambiguous native label or a literal editor line break");
    }

    {
        // Visually blank glyphs are not empty strings and not ASCII spaces.
        // A real native editor must show their reversible scalar values rather
        // than presenting five apparently empty rows.
        auto blank_glyphs=grouped;blank_glyphs.view=SimulationViewMode::walkthrough;
        const std::array<std::string,5> raw{
            "\xE1\x85\x9F", "\xE1\x85\xA0", "\xE2\xA0\x80",
            "\xE3\x85\xA4", "\xEF\xBE\xA0"};
        blank_glyphs.values.assign(raw.begin(),raw.end());
        blank_glyphs.scenarios.clear();
        const auto published=blank_glyphs;
        SimulationView view(host,blank_glyphs,"es");resize(view,820);
        const auto input=GetDlgItem(view.window(),input_id);
        const auto format=GetDlgItem(view.window(),input_format_id);
        const auto initial=R"(["\u115f", "\u1160", "\u2800", "\u3164", "\uffa0"])";
        const auto accessible_array=name(GetDlgItem(view.window(),array_id));
        check(format&&SendMessageW(format,CB_GETCURSEL,0,0)==1&&
            text(view,input_id)==initial&&
            accessible_array.find(R"("\u115f")")!=std::string::npos&&
            accessible_array.find(R"("\u1160")")!=std::string::npos&&
            accessible_array.find(R"("\u2800")")!=std::string::npos&&
            accessible_array.find(R"("\u3164")")!=std::string::npos&&
            accessible_array.find(R"("\uffa0")")!=std::string::npos&&
            blank_glyphs==published,
            "Blank-looking Unicode glyphs were hidden rather than shown as scalars");
        const auto edited=R"(["\u2800", "\u3164"])";
        set_edit_text(input,edited);click(view,apply_id);
        check(text(view,error_id).empty()&&text(view,input_id)==edited&&
            SendMessageW(format,CB_GETCURSEL,0,0)==1,
            "Applying escaped blank glyphs changed the editor's JSON mode");
        while(view.step_index()+1<view.step_count())click(view,next_id);
        check(text(view,output_id)==raw[2]+":1\n"+raw[3]+":1\n",
            "Applying blank glyphs changed their byte-exact calculated output");
        click(view,restore_id);
        check(text(view,error_id).empty()&&text(view,input_id)==initial&&
            SendMessageW(format,CB_GETCURSEL,0,0)==1&&
            blank_glyphs==published,
            "Restoring blank-looking authored values lost their JSON representation");
    }
    {
        // No empty string: the last version opened invisible-only authored
        // values in line mode despite having a reversible JSON spelling.
        auto invisible_only=grouped;
        invisible_only.values={std::string("\xE2\x80\x8B"),
            std::string("\xE2\x80\xA8"),std::string("\xEF\xB8\x8F"),
            std::string("\xF3\xA0\x84\x80")};
        invisible_only.scenarios.clear();
        const auto authored_invisible=invisible_only;
        SimulationView view(host,invisible_only,"es");resize(view,820);
        const auto format=GetDlgItem(view.window(),input_format_id);
        check(format&&SendMessageW(format,CB_GETCURSEL,0,0)==1&&
            text(view,input_id)==R"(["\u200b", "\u2028", "\ufe0f", "\udb40\udd00"])"&&
            name(GetDlgItem(view.window(),array_id)).find(R"("\u200b")")!=std::string::npos&&
            name(GetDlgItem(view.window(),array_id)).find(R"("\u2028")")!=std::string::npos&&
            name(GetDlgItem(view.window(),array_id)).find(R"("\ufe0f")")!=std::string::npos&&
            name(GetDlgItem(view.window(),array_id)).find(R"("\udb40\udd00")")!=std::string::npos&&
            invisible_only==authored_invisible,
            "Invisible-only text opened as ambiguous lines instead of reversible JSON");
        // Apply an edited pair of supplementary selectors, inspect the
        // untouched raw output and then restore the authored invisible set.
        // This exercises the real RichEdit JSON path, not a model-only parse.
        const auto selector=GetDlgItem(view.window(),group_first_id+1);
        check(selector!=nullptr,"The original Unicode group selector was lost");
        const std::string earliest="\xF3\xA0\x84\x80";
        const std::string latest="\xF3\xA0\x87\xAF";
        const auto edited=R"(["\udb40\udd00", "\udb40\uddef"])";
        set_edit_text(GetDlgItem(view.window(),input_id),edited);
        click(view,apply_id);
        check(text(view,error_id).empty() &&
            text(view,input_id)==edited &&
            SendMessageW(format,CB_GETCURSEL,0,0)==1 &&
            name(GetDlgItem(view.window(),array_id)).find(
                R"("\udb40\udd00")")!=std::string::npos &&
            name(GetDlgItem(view.window(),array_id)).find(
                R"("\udb40\uddef")")!=std::string::npos,
            "Applying supplementary selectors lost their reversible JSON identities");
        click(view,group_first_id+1);
        check(text(view,output_id)==earliest+":1\n"+latest+":1\n",
            "Applying Unicode edits changed the actual byte-exact model output");
        click(view,restore_id);
        check(text(view,error_id).empty() &&
            text(view,input_id)==R"(["\u200b", "\u2028", "\ufe0f", "\udb40\udd00"])" &&
            SendMessageW(format,CB_GETCURSEL,0,0)==1 &&
            invisible_only==authored_invisible,
            "Restoring Unicode data lost the original JSON editor or authored values");
    }
    {
        // Scenario changes start a fresh input session. Their own contents
        // decide the safe starting format, without reparsing the old draft.
        auto choices=grouped;
        choices.values={std::string("patio")};
        choices.scenarios={{"unicode","Invisibles",{std::string("\xE2\x80\x8B")}}};
        const auto original_choices=choices;
        SimulationView view(host,choices,"es");resize(view,820);
        const auto format=GetDlgItem(view.window(),input_format_id);
        check(format&&SendMessageW(format,CB_GETCURSEL,0,0)==0&&
            text(view,input_id)=="patio",
            "Ordinary authored text unexpectedly started in JSON mode");
        select(view,scenario_id,1);
        check(SendMessageW(format,CB_GETCURSEL,0,0)==1&&
            text(view,input_id)==R"(["\u200b"])"&&
            text(view,output_id)==std::string("\xE2\x80\x8B")+":1\n"&&
            name(GetDlgItem(view.window(),array_id)).find(R"("\u200b")")!=std::string::npos&&
            choices==original_choices,
            "Choosing a Unicode scenario failed to change the input format without changing data");
        click(view,restore_id);
        check(SendMessageW(format,CB_GETCURSEL,0,0)==1&&
            text(view,input_id)==R"(["\u200b"])"&&choices==original_choices,
            "Restoring the Unicode scenario lost its editable JSON representation");
        // Every new authored-data session chooses its OWN default. The
        // invisible scenario must not force JSON on a subsequent ordinary one.
        select(view,scenario_id,0);
        check(SendMessageW(format,CB_GETCURSEL,0,0)==0&&
            text(view,input_id)=="patio"&&
            text(view,output_id)=="patio:1\n"&&
            text(view,error_id).empty()&&choices==original_choices,
            "Returning from an invisible scenario retained its unnecessary JSON mode");
        // A deliberate format change affects the pending draft only.
        select(view,input_format_id,1);
        check(SendMessageW(format,CB_GETCURSEL,0,0)==1&&
            text(view,input_id)==R"(["patio"])"&&
            text(view,output_id)=="patio:1\n",
            "Manually selecting JSON unexpectedly changed the current model");
        set_edit_text(GetDlgItem(view.window(),input_id),R"(["jardin"])");
        click(view,apply_id);
        check(SendMessageW(format,CB_GETCURSEL,0,0)==1&&
            text(view,input_id)==R"(["jardin"])"&&
            text(view,output_id)=="jardin:1\n"&&
            choices==original_choices,
            "Applying an edit discarded the student's chosen JSON format");
        click(view,restore_id);
        check(SendMessageW(format,CB_GETCURSEL,0,0)==0&&
            text(view,input_id)=="patio"&&
            text(view,output_id)=="patio:1\n"&&
            choices==original_choices,
            "Restoring ordinary authored text retained the edited session's JSON mode");
        // A later scenario switch can still select JSON again for data that
        // genuinely need a visible escape. Neither navigation nor applying
        // user data permanently changes the authored scenarios.
        select(view,scenario_id,1);
        check(SendMessageW(format,CB_GETCURSEL,0,0)==1&&
            text(view,input_id)==R"(["\u200b"])"&&
            choices==original_choices,
            "Returning to Unicode after an ordinary edit failed to choose JSON");
    }
    check(grouped==authored,"Exploration mutated the authored text values or scenarios");
}

void interactive_simulation_feedback_narration_ids(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    spec.text_values=true;
    spec.values={std::string("patio"),std::string("patio")};
    spec.scenarios.clear();
    const auto authored=spec;
    SimulationView view(host,spec,"es");resize(view,810);
    const auto editor=GetDlgItem(view.window(),input_id);
    const auto format=GetDlgItem(view.window(),input_format_id);
    const auto help=GetDlgItem(view.window(),input_label_id);
    const auto feedback=GetDlgItem(view.window(),error_id);
    check(editor&&format&&help&&feedback,
        "Missing controls for dynamic simulation narration checks");
    const auto region=[&](HWND target) {
        for(const auto& item:view.reading_regions())
            if(item.target==target)
                return std::pair{item.key,item.source_text};
        return std::pair<std::string,std::string>{};
    };
    const auto choose=[&](int mode) {
        check(SendMessageW(format,CB_SETCURSEL,mode,0)!=CB_ERR,
            "The requested data input format is unavailable");
        SendMessageW(view.window(),WM_COMMAND,
            MAKEWPARAM(input_format_id,CBN_SELCHANGE),
            reinterpret_cast<LPARAM>(format));
        pump();
    };
    const auto line=region(help);
    check(line.first=="input-label"&&
        line.second.find("un texto por línea")!=std::string::npos,
        "The original line-input narration identity was not preserved");
    // A static help panel is still a real selectable RichEdit. Navigating a
    // trace must not re-stream it and erase the student's selected text.
    int help_streams=0;
    const auto help_stream_probe=[](HWND window,UINT message,WPARAM wp,LPARAM lp,
            UINT_PTR,DWORD_PTR context)->LRESULT {
        if(message==EM_STREAMIN)++*reinterpret_cast<int*>(context);
        return DefSubclassProc(window,message,wp,lp);
    };
    constexpr UINT_PTR help_probe_id=0x53494850;
    check(SetWindowSubclass(help,help_stream_probe,help_probe_id,
        reinterpret_cast<DWORD_PTR>(&help_streams))!=FALSE,
        "Cannot inspect the real input-help RichEdit");
    struct HelpStreamGuard {
        HWND window;SUBCLASSPROC callback;UINT_PTR id;
        ~HelpStreamGuard(){if(IsWindow(window))RemoveWindowSubclass(window,callback,id);}
    } guard{help,help_stream_probe,help_probe_id};
    const CHARRANGE selected{1,4};
    CHARRANGE actual{};
    SendMessageW(help,EM_EXSETSEL,0,reinterpret_cast<LPARAM>(&selected));
    check(view.go_to_step(1)&&view.go_to_step(2)&&view.go_to_step(0),
        "Cannot navigate the original simulation steps");
    SendMessageW(help,EM_EXGETSEL,0,reinterpret_cast<LPARAM>(&actual));
    check(help_streams==0&&actual.cpMin==selected.cpMin&&
        actual.cpMax==selected.cpMax&&region(help)==line,
        "Unchanged help was re-streamed and lost its selection during a step");
    choose(1);
    const auto quoted=region(help);
    check(quoted.first=="input-format/json"&&quoted.first!=line.first&&
        quoted.second.find("lista de textos entre comillas")!=std::string::npos&&
        region(feedback).first.empty()&&spec==authored,
        "JSON input help reused the line-format narration identity");
    check(help_streams==1,"Switching to JSON did not refresh input help once");
    choose(0);
    check(help_streams==2,"Switching back to lines did not refresh input help once");
    check(region(help)==line&&spec==authored,
        "Returning to line input changed its stable narration identity");
    choose(1);
    check(help_streams==3,"Returning to JSON unexpectedly skipped or duplicated its help");
    check(region(help)==quoted&&
        view.step_index()==0&&spec==authored,
        "Reopening JSON input did not recover the same authored help");

    set_edit_text(editor,"[\"\",]");
    click(view,apply_id);
    const auto trailing_comma=region(feedback);
    check(!trailing_comma.first.empty()&&
        trailing_comma.first.find("/error/")!=std::string::npos&&
        trailing_comma.second.find("No se aplicaron los datos")!=std::string::npos,
        "A rejected JSON list did not create independent spoken feedback");
    set_edit_text(editor,"{}");
    click(view,apply_id);
    const auto wrong_kind=region(feedback);
    check(!wrong_kind.first.empty()&&
        wrong_kind.first!=trailing_comma.first&&
        wrong_kind.second!=trailing_comma.second&&
        wrong_kind.first.find("{}")==std::string::npos,
        "Different diagnostics at the same step reused stale narrated feedback");
    set_edit_text(editor,"[\"\",]");
    click(view,apply_id);
    check(region(feedback)==trailing_comma,
        "Repeating an identical error created an unstable reading identity");

    set_edit_text(editor,"[\"patio\"]");
    click(view,apply_id);
    check(region(feedback).first.empty()&&
        region(help)==quoted&&view.step_index()==0&&spec==authored,
        "Applying corrected input retained old diagnostic narration");
    check(help_streams==3,
        "A diagnostic or corrected model input needlessly rebuilt static input help");
    view.set_text_scale(125);resize(view,810);
    check(help_streams==4&&rich_edit_scale(help)==125,
        "A real reader scale change did not reformat the input help exactly once");
    check(view.go_to_step(1)&&help_streams==4,
        "The help was re-streamed during a step at the new reader scale");
    SendMessageW(view.window(),WM_DPICHANGED_AFTERPARENT,0,0);pump(host);
    resize(view,810);
    check(help_streams==5&&rich_edit_scale(help)==125&&
        region(help)==quoted&&spec==authored,
        "A DPI font rebase lost the input help or caused redundant RichEdit streaming");
}

void editable_input_keyboard_focus(HWND host) {
    // Use the real dialog message pump: a multiline RichEdit must not trap
    // Tab, insert whitespace, or replace a student's pending data.
    for(const bool texts:{false,true}) {
        auto spec=fixture(SimulationViewMode::walkthrough);
        spec.text_values=texts;
        if(texts)spec.values={std::string(""),std::string("patio"),std::string("patio")};
        spec.scenarios.clear();
        SimulationView view(host,spec,"es");
        resize(view,820);
        const auto editor=GetDlgItem(view.window(),input_id);
        const auto apply=GetDlgItem(view.window(),apply_id);
        check(editor&&apply&&control_shown(editor)&&control_shown(apply)&&
            IsWindowEnabled(editor)&&IsWindowEnabled(apply),
            "The editable simulation lacks a tab-navigable input or apply button");
        const auto before=edit_text(editor);
        const auto step=view.step_index();
        SetFocus(editor);
        check(GetFocus()==editor,"Cannot focus the native simulation input");
        key(host,VK_TAB);
        check(GetFocus()==apply&&edit_text(editor)==before&&view.step_index()==step,
            "Tab inserted text or failed to reach Apply from the multiline editor");
        key(host,VK_TAB,false,true);
        check(GetFocus()==editor&&edit_text(editor)==before&&view.step_index()==step,
            "Shift+Tab did not return to the editor without changing its data");
        SetFocus(nullptr);
    }
}
void late_reader_zoom_update_failure_restores_native_scale(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    const auto authored=spec;
    SimulationView view(host,spec,"es");resize(view,820);
    check(view.go_to_step(6),
        "Cannot prepare the calculated walkthrough before a late reader zoom failure");
    const auto editor=GetDlgItem(view.window(),input_id);
    const auto title=GetDlgItem(view.window(),100);
    const auto output=GetDlgItem(view.window(),output_id);
    check(editor&&title&&output,"Missing native controls for late reader zoom rollback");
    const auto old_step=view.step_index(),old_count=view.step_count();
    const auto old_content=rich_edit_contents(view);
    const auto old_output=text(view,output_id);
    const auto old_array=name(GetDlgItem(view.window(),array_id));
    control_wheel(host,editor,2*WHEEL_DELTA);
    check(rich_edit_scale(editor)==120&&rich_edit_scale(title)==100,
        "Cannot prepare the editor's independent Ctrl+wheel zoom");
    control_wheel(host,editor,WHEEL_DELTA/2);
    check(rich_edit_scale(editor)==120,
        "A partial Ctrl+wheel notch changed the local zoom before the failed scale");

    const CHARRANGE chosen_input{1,3};
    const CHARRANGE chosen_output{0,3};
    SendMessageW(editor,EM_EXSETSEL,0,reinterpret_cast<LPARAM>(&chosen_input));
    SendMessageW(output,EM_EXSETSEL,0,reinterpret_cast<LPARAM>(&chosen_output));
    SetFocus(editor);check(GetFocus()==editor,"Cannot focus native editor before scale failure");

    // The first 125% EM_SETZOOM belongs to fonts() and must succeed.
    // The second belongs to the later update() of the title and fails.
    // A fonts-only rollback is insufficient after the new fonts commit.
    struct Fault {int requested=0,rejected=0;} fault;
    const auto reject_second=[](HWND child,UINT message,WPARAM wp,LPARAM lp,
            UINT_PTR,DWORD_PTR raw)->LRESULT{
        auto& state=*reinterpret_cast<Fault*>(raw);
        if(message==EM_SETZOOM&&wp==5&&lp==4){
            ++state.requested;
            if(state.requested==2){++state.rejected;return FALSE;}
        }
        return DefSubclassProc(child,message,wp,lp);
    };
    constexpr UINT_PTR hook_id=0x53495a55;
    check(SetWindowSubclass(title,reject_second,hook_id,
        reinterpret_cast<DWORD_PTR>(&fault))!=FALSE,
        "Cannot intercept a title zoom rejected after the font transaction");
    struct Unhook {
        HWND child;SUBCLASSPROC callback;UINT_PTR id;
        ~Unhook(){if(IsWindow(child))RemoveWindowSubclass(child,callback,id);}
    } unhook{title,reject_second,hook_id};

    bool failed=false;
    try{view.set_text_scale(125);}
    catch(const std::runtime_error& problem){
        failed=std::string(problem.what()).find("RichEdit rechazó la escala del texto")!=
            std::string::npos;
    }
    CHARRANGE input_after{},output_after{};
    SendMessageW(editor,EM_EXGETSEL,0,reinterpret_cast<LPARAM>(&input_after));
    SendMessageW(output,EM_EXGETSEL,0,reinterpret_cast<LPARAM>(&output_after));
    check(failed&&fault.requested==2&&fault.rejected==1&&
        rich_edit_scale(title)==100&&rich_edit_scale(editor)==120&&
        input_after.cpMin==chosen_input.cpMin&&
        input_after.cpMax==chosen_input.cpMax&&
        output_after.cpMin==chosen_output.cpMin&&
        output_after.cpMax==chosen_output.cpMax&&
        GetFocus()==editor&&view.step_index()==old_step&&
        view.step_count()==old_count&&text(view,output_id)==old_output&&
        name(GetDlgItem(view.window(),array_id))==old_array&&
        rich_edit_contents(view)==old_content&&spec==authored,
        "A late rejected zoom retained mixed font sizes, changed the model or lost native selection");
    for(auto child=GetWindow(view.window(),GW_CHILD);child;
            child=GetWindow(child,GW_HWNDNEXT)){
        wchar_t kind[48]{};
        GetClassNameW(child,kind,48);
        if(std::wstring_view(kind)!=MSFTEDIT_CLASS||child==editor)continue;
        check(rich_edit_scale(child)==100,
            "A different RichEdit kept the rejected reader zoom after recovery");
    }

    // The rejected reader zoom is not a new editor zoom session. Resume
    // the half-notch that existed before it without losing that gesture.
    control_wheel(host,editor,WHEEL_DELTA/2);
    check(rich_edit_scale(editor)==130,
        "A failed reader zoom discarded the pending editor wheel fraction");
    // Once the one-shot fault has cleared, normal reader zoom must still
    // override the editor's local zoom and then return cleanly to 100%.
    view.set_text_scale(110);resize(view,820);
    check(rich_edit_scale(title)==110&&rich_edit_scale(editor)==110&&
        view.step_index()==old_step&&text(view,output_id)==old_output,
        "A failed update poisoned the next valid reader zoom");
    view.set_text_scale(100);resize(view,820);
    check(rich_edit_scale(title)==100&&rich_edit_scale(editor)==100&&
        rich_edit_contents(view)==old_content&&spec==authored,
        "The subsequent reader zoom could not return to the original scale");
    SetFocus(nullptr);
}

void scale_limits_and_local_control_wheel(HWND host) {
    auto spec=fixture(SimulationViewMode::summary);SimulationView first(host,spec,"es"),second(host,spec,"es");
    resize(first,800);resize(second,800);
    const auto first_contents=rich_edit_contents(first),second_contents=rich_edit_contents(second);
    first.set_text_scale(900);resize(first,800);bounds(first,"maximum simulation zoom");
    (void)rich_edit_fonts(first,150);(void)rich_edit_fonts(second,100);
    first.set_text_scale(100);resize(first,800);
    // Exact native zoom factors must not depend on an accidental 150/100
    // fraction: the RichEdit API bounds both numerator and denominator to 64.
    (void)rich_edit_fonts(first,100);
    first.set_text_scale(125);resize(first,800);
    (void)rich_edit_fonts(first,125);
    // 101/100 cannot be sent directly to RichEdit: each fraction component
    // is bounded to 64. The nearest legal ratio must still be accepted.
    first.set_text_scale(101);resize(first,800);
    for(auto child=GetWindow(first.window(),GW_CHILD);child;
            child=GetWindow(child,GW_HWNDNEXT)){
        wchar_t kind[48]{};
        GetClassNameW(child,kind,48);
        if(!(GetWindowLongPtrW(child,GWL_STYLE)&WS_VISIBLE)||
            std::wstring_view(kind)!=MSFTEDIT_CLASS)continue;
        int numerator=0,denominator=0;
        check(SendMessageW(child,EM_GETZOOM,reinterpret_cast<WPARAM>(&numerator),
            reinterpret_cast<LPARAM>(&denominator))!=FALSE&&
            numerator>=1&&numerator<=64&&denominator>=1&&denominator<=64,
            "A non-round reader scale produced an invalid RichEdit fraction");
        check(std::abs(MulDiv(numerator,100,denominator)-101)<=1,
            "The closest native zoom ratio does not represent a 101 percent reader scale");
    }
    first.set_text_scale(100);resize(first,800);
    const auto input=GetDlgItem(first.window(),input_id);
    // Fail the last RichEdit after earlier controls and the editable input
    // accepted their next zoom. Restore the input's independent 120% zoom,
    // not merely the global reader scale of 100%.
    control_wheel(host,input,WHEEL_DELTA);
    control_wheel(host,input,WHEEL_DELTA);
    check(rich_edit_scale(input)==120,
        "Cannot prepare the editor's independent scale before rollback");
    // Seed a real native Redo history without changing the final input.
    // A font/zoom transaction must never clear this history, selection
    // or caret focus when a later RichEdit rejects its scale.
    const auto draft_before=edit_text(input);
    SendMessageW(input,EM_SETSEL,0,0);
    SendMessageW(input,EM_REPLACESEL,TRUE,reinterpret_cast<LPARAM>(L"x"));
    check(SendMessageW(input,EM_UNDO,0,0)!=FALSE&&
        SendMessageW(input,EM_CANREDO,0,0)!=FALSE&&
        edit_text(input)==draft_before,
        "Cannot prepare real native undo/redo evidence for the zoom transaction");
    CHARRANGE selected{1,3},selection_after{};
    SendMessageW(input,EM_EXSETSEL,0,reinterpret_cast<LPARAM>(&selected));
    SendMessageW(input,EM_EXGETSEL,0,reinterpret_cast<LPARAM>(&selection_after));
    const auto undo_before=SendMessageW(input,EM_CANUNDO,0,0);
    const auto redo_before=SendMessageW(input,EM_CANREDO,0,0);
    const auto modified_before=SendMessageW(input,EM_GETMODIFY,0,0);
    POINT scroll_before{};
    SendMessageW(input,EM_GETSCROLLPOS,0,reinterpret_cast<LPARAM>(&scroll_before));
    const auto focus_before=GetFocus();
    const auto rejected_panel=GetDlgItem(first.window(),progress_label_id);
    check(rejected_panel,"Missing late RichEdit for a transactional scale test");
    const auto fail_zoom=[](HWND child,UINT message,WPARAM wp,LPARAM lp,
            UINT_PTR,DWORD_PTR)->LRESULT{
        if(message==EM_SETZOOM&&wp==5&&lp==4)return FALSE;
        return DefSubclassProc(child,message,wp,lp);
    };
    check(SetWindowSubclass(rejected_panel,fail_zoom,75,0)!=FALSE,
        "Cannot intercept a late native simulation zoom failure");
    bool rejected_reader_scale=false;
    try {first.set_text_scale(125);}
    catch(const std::runtime_error&){rejected_reader_scale=true;}
    RemoveWindowSubclass(rejected_panel,fail_zoom,75);
    check(rejected_reader_scale&&rich_edit_scale(input)==120,
        "Rejected reader zoom was committed or erased the editor-local scale");
    CHARRANGE selection_restored{};
    POINT scroll_restored{};
    SendMessageW(input,EM_EXGETSEL,0,reinterpret_cast<LPARAM>(&selection_restored));
    SendMessageW(input,EM_GETSCROLLPOS,0,reinterpret_cast<LPARAM>(&scroll_restored));
    check(GetFocus()==focus_before&&
        selection_restored.cpMin==selection_after.cpMin&&
        selection_restored.cpMax==selection_after.cpMax&&
        undo_before==SendMessageW(input,EM_CANUNDO,0,0)&&
        redo_before==SendMessageW(input,EM_CANREDO,0,0)&&
        modified_before==SendMessageW(input,EM_GETMODIFY,0,0)&&
        scroll_before.x==scroll_restored.x&&scroll_before.y==scroll_restored.y,
        "Rejected reader zoom changed editor caret, selection, Undo/Redo, modification or scroll");
    for(auto child=GetWindow(first.window(),GW_CHILD);child;
            child=GetWindow(child,GW_HWNDNEXT)){
        wchar_t kind[48]{};GetClassNameW(child,kind,48);
        if(std::wstring_view(kind)!=MSFTEDIT_CLASS||child==input)continue;
        check(rich_edit_scale(child)==100,
            "A rejected reader zoom left one RichEdit at a mixed scale");
    }
    check(rich_edit_contents(first)==first_contents&&
        rich_edit_contents(second)==second_contents,
        "Rolling back native zoom modified simulation text or another view");
    control_wheel(host,input,-WHEEL_DELTA);
    control_wheel(host,input,-WHEEL_DELTA);
    check(rich_edit_scale(input)==100,
        "The editor could not resume ordinary Ctrl+wheel after a rejected zoom");
    first.set_text_scale(125);resize(first,800);
    (void)rich_edit_fonts(first,125);
    first.set_text_scale(100);resize(first,800);
    const auto original_step=first.step_index();const auto original_array=name(GetDlgItem(first.window(),array_id));
    for(int step=0;step<40&&rich_edit_scale(input)<150;++step){
        const auto before=rich_edit_scale(input);control_wheel(host,input,WHEEL_DELTA);const auto after=rich_edit_scale(input);
        check(after>before&&after<=150,"Ctrl+wheel did not enlarge the local data editor within its 150 percent limit");
    }
    check(rich_edit_scale(input)==150,"Ctrl+wheel did not reach the native 150 percent limit");
    control_wheel(host,input,WHEEL_DELTA);check(rich_edit_scale(input)==150,"An extra Ctrl+wheel event exceeded 150 percent");
    control_wheel(host,input,-WHEEL_DELTA);check(rich_edit_scale(input)==140,
        "Ctrl+wheel did not reduce the local data editor's scale by one step");
    control_wheel(host,input,WHEEL_DELTA/2);
    check(rich_edit_scale(input)==140,
        "Half a high-resolution wheel notch prematurely changed the editor zoom");
    control_wheel(host,input,WHEEL_DELTA/2);
    check(rich_edit_scale(input)==150,
        "Two high-resolution half-notches did not produce one zoom step");
    control_wheel(host,input,-WHEEL_DELTA);
    check(rich_edit_scale(input)==140,
        "Ctrl+wheel failed to resume below the maximum after reaching it");
    control_wheel(host,input,WHEEL_DELTA/2);
    SendMessageW(input,WM_MOUSEWHEEL,MAKEWPARAM(0,static_cast<WORD>(WHEEL_DELTA)),0);
    control_wheel(host,input,WHEEL_DELTA/2);
    check(rich_edit_scale(input)==140,
        "Ordinary scrolling improperly changed zoom or carried a stale Ctrl+wheel fraction");
    SendMessageW(input,WM_MOUSEWHEEL,MAKEWPARAM(0,static_cast<WORD>(WHEEL_DELTA)),0);
    for(int step=0;step<20;++step)control_wheel(host,input,-WHEEL_DELTA);
    check(rich_edit_scale(input)==100,
        "Ctrl+wheel passed below the curricular reading scale");
    control_wheel(host,input,-WHEEL_DELTA);
    check(rich_edit_scale(input)==100,
        "Ctrl+wheel did not stop at the curricular reading scale");
    const auto short_explanation=GetDlgItem(first.window(),explanation_id);
    const auto short_output=GetDlgItem(first.window(),output_id);
    control_wheel(host,short_explanation,WHEEL_DELTA);
    control_wheel(host,short_output,-WHEEL_DELTA);
    check(rich_edit_scale(short_explanation)==100&&rich_edit_scale(short_output)==100,
        "A read-only simulation text control changed its own zoom after Ctrl+wheel");
    (void)rich_edit_fonts(second,100);
    check(rich_edit_contents(first)==first_contents&&rich_edit_contents(second)==second_contents&&
        first.step_index()==original_step&&name(GetDlgItem(first.window(),array_id))==original_array,
        "Ctrl+wheel changed simulation data, replay position or another view");
}
void input_wheel_session_boundaries(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    SimulationView view(host,spec,"es");
    resize(view,820);
    const auto input=GetDlgItem(view.window(),input_id);
    const auto apply=GetDlgItem(view.window(),apply_id);
    const auto selector=GetDlgItem(view.window(),scenario_id);
    check(input&&apply&&selector,"Missing editor controls for fractional wheel checks");
    const auto initial_text=edit_text(input);
    const auto initial_step=view.step_index();
    const auto initial_array=name(GetDlgItem(view.window(),array_id));
    SetFocus(input);
    check(GetFocus()==input,"Cannot focus the data editor before wheel test");
    control_wheel(host,input,WHEEL_DELTA/2);
    check(rich_edit_scale(input)==100,"Half a wheel notch changed the initial zoom");
    SetFocus(apply);
    check(GetFocus()==apply,"Could not leave the data editor with a partial wheel delta");
    SetFocus(input);
    check(GetFocus()==input,"Could not restore focus to the data editor");
    control_wheel(host,input,WHEEL_DELTA/2);
    check(rich_edit_scale(input)==100,"A partial delta survived a real focus change");
    control_wheel(host,input,WHEEL_DELTA/2);
    check(rich_edit_scale(input)==110,"A fresh pair of high-resolution deltas was discarded");

    // Applying a new array must not carry half of an old gesture to its new editor.
    control_wheel(host,input,WHEEL_DELTA/2);
    set_edit_text(input,"4\n4\n2");
    click(view,apply_id);
    check(view.step_index()==0&&text(view,error_id).empty()&&
        rich_edit_scale(input)==110,"Applying valid data lost the editor zoom or model reset");
    control_wheel(host,input,WHEEL_DELTA/2);
    check(rich_edit_scale(input)==110,"Applying new data retained an earlier half-notch");
    control_wheel(host,input,WHEEL_DELTA/2);
    check(rich_edit_scale(input)==120,"The updated editor stopped accepting complete wheel notches");

    control_wheel(host,input,WHEEL_DELTA/2);
    SendMessageW(selector,CB_SETCURSEL,1,0);
    SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(scenario_id,CBN_SELCHANGE),
        reinterpret_cast<LPARAM>(selector));pump();
    check(view.step_index()==0&&rich_edit_scale(input)==120&&
        edit_text(input)=="9\n4\n9\n4",
        "Selecting another scenario did not preserve zoom and replace the edit data");
    control_wheel(host,input,WHEEL_DELTA/2);
    check(rich_edit_scale(input)==120,"Scenario selection reused a previous wheel fraction");
    control_wheel(host,input,WHEEL_DELTA/2);
    check(rich_edit_scale(input)==130,"A new scenario cannot accumulate a fresh wheel notch");
    check(initial_text=="10\n3\n-8\n3\n3\n3"&&initial_step==0&&
        initial_array.find("índice")!=std::string::npos,
        "A wheel gesture altered the initial simulation fixture");
    SetFocus(nullptr);
}
void reader_scale_wheel_session_boundaries(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    SimulationView view(host,spec,"es");
    SimulationView untouched(host,spec,"es");
    resize(view,820);resize(untouched,820);
    const auto editor=GetDlgItem(view.window(),input_id);
    const auto explanation=GetDlgItem(view.window(),explanation_id);
    const auto draft=edit_text(editor);
    const auto position=view.step_index();
    const auto other_contents=rich_edit_contents(untouched);
    SetFocus(editor);
    check(GetFocus()==editor,"Cannot focus the editor for reader-scale wheel transition");

    // Half a high-resolution wheel turn at 100% must not be inherited by
    // a new global reader scale. Only two NEW halves form one new notch.
    control_wheel(host,editor,WHEEL_DELTA/2);
    check(rich_edit_scale(editor)==100,"First partial wheel delta already changed the editor");
    view.set_text_scale(125);resize(view,820);
    check(rich_edit_scale(editor)==125&&rich_edit_scale(explanation)==125,
        "Applying the reader scale did not update both native text controls");
    control_wheel(host,editor,WHEEL_DELTA/2);
    check(rich_edit_scale(editor)==125,
        "Reader zoom reused an earlier partial Ctrl+wheel delta");
    control_wheel(host,editor,WHEEL_DELTA/2);
    check(rich_edit_scale(editor)==135,
        "New reader scale cannot accumulate a fresh high-resolution wheel notch");

    // A second change of global scale must also discard the half-notch
    // left by the preceding editor session.
    control_wheel(host,editor,WHEEL_DELTA/2);
    view.set_text_scale(100);resize(view,820);
    control_wheel(host,editor,WHEEL_DELTA/2);
    check(rich_edit_scale(editor)==100&&rich_edit_scale(explanation)==100,
        "Returning to the base reader scale inherited an obsolete wheel fraction");
    control_wheel(host,editor,WHEEL_DELTA/2);
    check(rich_edit_scale(editor)==110,
        "Returning to the base reader scale disabled new wheel accumulation");
    check(view.step_index()==position&&edit_text(editor)==draft&&
        rich_edit_contents(untouched)==other_contents&&
        rich_edit_scale(GetDlgItem(untouched.window(),input_id))==100,
        "Reader-scale transitions changed the active model, draft or another simulation");
    SetFocus(nullptr);
}
void dpi_rebase_preserves_local_editor_zoom(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    SimulationView view(host,spec,"es"),other(host,spec,"es");
    resize(view,820);resize(other,820);
    const auto editor=GetDlgItem(view.window(),input_id);
    const auto explanation=GetDlgItem(view.window(),explanation_id);
    check(editor&&explanation,"DPI rebase fixture lacks the editor or reader text");
    const auto original=rich_edit_contents(view),other_original=rich_edit_contents(other);
    const auto step=view.step_index();
    SetFocus(editor);
    check(GetFocus()==editor,"DPI rebase fixture cannot focus its data editor");
    control_wheel(host,editor,2*WHEEL_DELTA);
    check(rich_edit_scale(editor)==120&&rich_edit_scale(explanation)==100,
        "Preparing a local editor scale changed the surrounding reader");
    control_wheel(host,editor,WHEEL_DELTA/2);
    check(rich_edit_scale(editor)==120,
        "A partial local wheel delta changed zoom before the DPI rebase");

    // Send only to the isolated child, as Windows does after its parent DPI
    // transition. No physical monitor or desktop window is modified by QA.
    SendMessageW(view.window(),WM_DPICHANGED_AFTERPARENT,0,0);
    pump(host);
    check(rich_edit_scale(editor)==120&&rich_edit_scale(explanation)==100,
        "A DPI font rebase erased independent editor zoom or changed reader scale");
    control_wheel(host,editor,WHEEL_DELTA/2);
    check(rich_edit_scale(editor)==120,
        "DPI rebase reused half a wheel notch from the former DPI session");
    control_wheel(host,editor,WHEEL_DELTA/2);
    check(rich_edit_scale(editor)==130,
        "DPI rebase disabled the new high-resolution wheel session");
    check(view.step_index()==step&&rich_edit_contents(view)==original&&
        rich_edit_contents(other)==other_original&&
        rich_edit_scale(GetDlgItem(other.window(),input_id))==100,
        "DPI rebase changed the simulation model, draft, narration or another view");

    // An explicit reader scale change is different: it deliberately sets
    // both controls to the requested scale and starts a fresh wheel session.
    view.set_text_scale(150);resize(view,820);
    check(rich_edit_scale(editor)==150&&rich_edit_scale(explanation)==150&&
        rich_edit_contents(view)==original&&view.step_index()==step,
        "An explicit reader-scale change incorrectly retained local DPI zoom");
    SetFocus(nullptr);
}
void parent_width_changes(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);int layouts=0,changes=0;
    SimulationView view(host,spec,"es",{[&]{++changes;},[&]{++layouts;}});resize(view,800);
    const auto wide_height=view.height_for_width(800);
    MoveWindow(view.window(),0,0,340,wide_height,FALSE);pump();
    check(layouts==1&&changes==0,"A physical width change did not request layout only");
    const auto narrow_height=view.height_for_width(340);check(narrow_height>wide_height,"The changed width did not compute its new required height");
    resize(view,340);bounds(view,"parent width change");
    check(layouts==1&&changes==0,"Applying the requested height reentered parent reflow or changed narration");
    const auto initial_array_height=window_height(GetDlgItem(view.window(),array_id));
    check(!view.cell_bounds_in_canvas(6),"The original fixture unexpectedly has a seventh cell");
    set_edit_text(GetDlgItem(view.window(),input_id),"1\n2\n3\n4\n5\n6\n7\n8\n9\n10\n11\n12");click(view,apply_id);
    // The ordered replacement removes the original-order preview. Its total
    // height need not grow, but all twelve cells need newly measured rows.
    check(text(view,error_id).empty()&&view.cell_bounds_in_canvas(11).has_value()&&
        window_height(GetDlgItem(view.window(),array_id))>initial_array_height,
        "Edited array data reused a stale layout cache");
    resize(view,340);bounds(view,"edited data at fixed width");
}
void long_labels_and_literal_values(HWND host,const std::filesystem::path& captures) {
    auto spec=fixture(SimulationViewMode::groups);spec.scenarios.clear();spec.text_values=true;spec.editable=false;
    spec.values={std::string("a&b"),std::string("x")};
    SimulationView baseline(host,spec,"es");baseline.set_text_scale(150);resize(baseline,340);
    const auto short_array=window_height(GetDlgItem(baseline.window(),array_id));
    const auto short_cards=window_height(GetDlgItem(baseline.window(),variables_id));
    const auto short_radio=window_height(GetDlgItem(baseline.window(),group_first_id+1));
    spec.values[1]=std::string(128,'x');spec.labels.start=std::string(80,'S');spec.labels.end=std::string(80,'E');
    spec.labels.frequency=std::string(80,'F');
    SimulationView view(host,spec,"es");view.set_text_scale(150);resize(view,340);bounds(view,"narrow long group labels");
    const auto first=GetDlgItem(view.window(),group_first_id),second=GetDlgItem(view.window(),group_first_id+1);
    check(native_text(first).find("a&&b")!=std::string::npos&&name(first).find("a&b")!=std::string::npos,
        "A literal ampersand became a radio-button mnemonic or changed the accessible value");
    check(native_text(second).find('\n')!=std::string::npos&&window_height(second)>short_radio,
        "A long group value was not physically wrapped in its native selector");
    check(window_height(GetDlgItem(view.window(),array_id))>short_array+50&&
        window_height(GetDlgItem(view.window(),variables_id))>short_cards+50,
        "Long markers or card labels retained a clipping-height layout");
    const auto caption=wide(native_text(second));const auto dc=GetDC(second);
    const auto old=SelectObject(dc,reinterpret_cast<HFONT>(SendMessageW(second,WM_GETFONT,0,0)));
    RECT button{};GetClientRect(second,&button);const auto inset=MulDiv(MulDiv(28,static_cast<int>(GetDpiForWindow(second)),96),150,100);
    for(std::size_t at=0;at<caption.size();){const auto newline=caption.find(L'\n',at);const auto end=newline==caption.npos?caption.size():newline;
        SIZE extent{};GetTextExtentPoint32W(dc,caption.data()+at,static_cast<int>(end-at),&extent);
        check(extent.cx<=button.right-inset,"A native radio line is wider than its allotted text region");at=end+1;}
    SelectObject(dc,old);ReleaseDC(second,dc);
    if(!captures.empty())capture(view.window(),captures/"groups-long-labels-narrow-150.bmp");
}
struct WheelEdgeProbe {int parent_messages=0;};
LRESULT CALLBACK wheel_edge_probe(HWND window,UINT message,WPARAM wp,LPARAM lp,
        UINT_PTR,DWORD_PTR context) {
    if(message==WM_MOUSEWHEEL) {
        ++reinterpret_cast<WheelEdgeProbe*>(context)->parent_messages;
        return 0;
    }
    if(message==WM_NCDESTROY)RemoveWindowSubclass(window,wheel_edge_probe,31);
    return DefSubclassProc(window,message,wp,lp);
}
void histogram_wheel_fraction_step_sessions(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    spec.scenarios.clear();spec.values.clear();
    for(std::int64_t value=0;value<64;++value)spec.values.emplace_back(value);
    const auto authored=spec;
    SimulationView view(host,spec,"es");resize(view,340);
    const auto chart=GetDlgItem(view.window(),frequencies_id);
    check(chart&&view.go_to_step(40),
        "Cannot prepare 20 completed histogram groups");
    const auto scroll=[&]{
        SCROLLINFO state{sizeof(state),SIF_RANGE|SIF_PAGE|SIF_POS};
        check(GetScrollInfo(chart,SB_VERT,&state)&&state.nPage>0,
            "Cannot inspect the native histogram scroll position");
        return state;
    };
    const auto pixels_per_notch=MulDiv(75,
        static_cast<int>(GetDpiForWindow(chart)),96);
    SendMessageW(chart,WM_VSCROLL,MAKEWPARAM(SB_TOP,0),0);
    const auto first=scroll();
    check(first.nPos==0&&first.nMax+1>static_cast<int>(first.nPage),
        "The walkthrough does not have an overflowing 20-group chart");
    const auto tiny=[&]{
        SendMessageW(chart,WM_MOUSEWHEEL,
            MAKEWPARAM(0,static_cast<WORD>(-1)),0);
    };
    tiny();
    // Counting the next group's first element does not add a bar. Its
    // visual wheel session must retain a subpixel fraction.
    check(view.go_to_step(41),"Cannot count the next group's first element");
    tiny();
    const auto same_cards=scroll();
    check(same_cards.nPos==2*pixels_per_notch/WHEEL_DELTA&&
        spec==authored,
        "The unchanged histogram discarded a partial wheel gesture across steps");

    // Completing the group changes the visible card set; a fractional
    // movement from its old geometry must not leak to the next chart.
    check(view.go_to_step(42),"Cannot complete the next group");
    const auto before=scroll();
    check(before.nPos<before.nMax-
        std::max(0,static_cast<int>(before.nPage)-1),
        "The new group unexpectedly moved the chart to its last row");
    for(int i=0;i<3;++i)tiny();
    const auto after=scroll();
    check(after.nPos-before.nPos==3*pixels_per_notch/WHEEL_DELTA&&
        spec==authored,
        "The new group's histogram inherited an obsolete wheel fraction");
}

void wheel_edges_resume_reader(HWND host) {
    // The parent is a hidden QA window, not the user's real study viewport.
    // Count only real Win32 wheel messages forwarded by the child.
    auto spec=fixture(SimulationViewMode::summary);
    spec.values.clear();
    for(std::int64_t value=0;value<64;++value)spec.values.emplace_back(value);
    SimulationView view(host,spec,"es");
    resize(view,720);
    const auto output=GetDlgItem(view.window(),output_id);
    const auto chart=GetDlgItem(view.window(),frequencies_id);
    check(output&&chart,"An overflow child of the simulation is missing");
    WheelEdgeProbe probe;
    check(SetWindowSubclass(view.window(),wheel_edge_probe,31,
        reinterpret_cast<DWORD_PTR>(&probe))!=FALSE,
        "Cannot observe the simulated reader wheel messages");
    struct Unhook {
        HWND hwnd;
        ~Unhook() {if(IsWindow(hwnd))RemoveWindowSubclass(hwnd,wheel_edge_probe,31);}
    } unhook{view.window()};
    const auto scroll=[&](HWND item){
        SCROLLINFO info{sizeof(info),SIF_RANGE|SIF_PAGE|SIF_POS};
        check(GetScrollInfo(item,SB_VERT,&info)!=FALSE,
            "Cannot inspect a native simulation scrollbar");
        return info;
    };
    const auto wheel=[&](HWND item,int delta){
        SendMessageW(item,WM_MOUSEWHEEL,
            MAKEWPARAM(0,static_cast<WORD>(delta)),0);
    };
    for(const auto item:{output,chart}) {
        auto info=scroll(item);
        check(info.nPage>0&&
            info.nMax-info.nMin+1>static_cast<int>(info.nPage),
            "The long read-only output or histogram has no actual overflow");
        SendMessageW(item,WM_VSCROLL,MAKEWPARAM(SB_TOP,0),0);
        info=scroll(item);
        check(info.nPos==info.nMin,
            "Could not position an overflow child at the beginning");
        probe.parent_messages=0;
        wheel(item,WHEEL_DELTA);
        check(probe.parent_messages==1,
            "Scrolling upward at the first line trapped the lesson in its child");
        wheel(item,-WHEEL_DELTA);
        // RichEdit animates ordinary wheel scrolling through queued/timer
        // messages. Observe the actual movement instead of its synchronous
        // pre-animation position; the histogram can move immediately.
        const auto scroll_deadline=GetTickCount64()+1000;
        while(scroll(item).nPos<=info.nPos&&GetTickCount64()<scroll_deadline){
            pump();
            MsgWaitForMultipleObjectsEx(0,nullptr,5,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
        }
        const auto moved=scroll(item);
        if(moved.nPos<=info.nPos){
            int numerator=0,denominator=0;
            const auto has_zoom=SendMessageW(item,EM_GETZOOM,
                reinterpret_cast<WPARAM>(&numerator),reinterpret_cast<LPARAM>(&denominator));
            std::cerr<<"WHEEL_EDGE control="<<GetDlgCtrlID(item)
                <<" before=[pos:"<<info.nPos<<",page:"<<info.nPage<<",max:"<<info.nMax
                <<"] moved=[pos:"<<moved.nPos<<",page:"<<moved.nPage<<",max:"<<moved.nMax
                <<"] controlKey="<<GetKeyState(VK_CONTROL)<<" focus="<<GetFocus()
                <<" zoom=[available:"<<has_zoom<<",ratio:"<<numerator<<'/'<<denominator<<"]\n";
        }
        check(moved.nPos>info.nPos,
            "Scrolling toward hidden content failed to move the child scrollbar");
        SendMessageW(item,WM_VSCROLL,MAKEWPARAM(SB_BOTTOM,0),0);
        const auto bottom=scroll(item);
        // RichEdit's native SB_BOTTOM stops at nMax-nPage. The custom
        // histogram follows the standard inclusive scrollbar range.
        const int last=std::max(bottom.nMin,bottom.nMax-
            std::max(0,static_cast<int>(bottom.nPage)-(item==output?0:1)));
        check(bottom.nPos==last,
            "Could not position an overflow child at its final scroll limit");
        probe.parent_messages=0;
        wheel(item,-WHEEL_DELTA);
        check(probe.parent_messages==1,
            "Scrolling downward at the last line trapped the lesson in its child");
        check(scroll(item).nPos==bottom.nPos,
            "A wheel movement past the edge corrupted the scrollbar position");
    }
    // Very small high-resolution deltas must accumulate to real scroll
    // pixels, not disappear at each individual integer division.
    SendMessageW(chart,WM_VSCROLL,MAKEWPARAM(SB_TOP,0),0);
    probe.parent_messages=0;
    const auto pixels_per_notch=MulDiv(75,
        static_cast<int>(GetDpiForWindow(chart)),96);
    for(int i=0;i<8;++i)wheel(chart,-1);
    const auto expected=8*pixels_per_notch/WHEEL_DELTA;
    check(expected>0&&scroll(chart).nPos==expected&&
        probe.parent_messages==0,
        "Small native trackpad wheel movements were discarded or forwarded prematurely");

    // A scrollbar navigation is a new wheel session. The remainder left
    // by the preceding eight events must never affect its first pixels.
    SendMessageW(chart,WM_VSCROLL,MAKEWPARAM(SB_TOP,0),0);
    wheel(chart,-1);
    SendMessageW(chart,WM_VSCROLL,MAKEWPARAM(SB_TOP,0),0);
    for(int i=0;i<8;++i)wheel(chart,-1);
    check(scroll(chart).nPos==expected,
        "The histogram retained a fractional wheel delta after native scrollbar navigation");

    // Returning to the top and scrolling past its edge also discards a
    // pending fraction, while preserving the lesson's delegated wheel.
    SendMessageW(chart,WM_VSCROLL,MAKEWPARAM(SB_TOP,0),0);
    wheel(chart,-1);
    SendMessageW(chart,WM_VSCROLL,MAKEWPARAM(SB_TOP,0),0);
    probe.parent_messages=0;
    wheel(chart,1);
    check(probe.parent_messages==1,
        "The first-line wheel gesture was not delegated to the lesson");
    for(int i=0;i<8;++i)wheel(chart,-1);
    check(scroll(chart).nPos==expected,
        "A wheel gesture past the histogram edge leaked its fraction into the next scroll");
}

void accumulated_output_scroll_follows_new_groups(HWND host) {
    auto spec=fixture(SimulationViewMode::walkthrough);
    spec.scenarios.clear();
    spec.values.clear();
    for(std::int64_t value=0;value<64;++value)spec.values.emplace_back(value);
    SimulationView view(host,spec,"es");
    resize(view,800);
    const auto output=GetDlgItem(view.window(),output_id);
    check(output,"The accumulated output RichEdit is missing");
    int stream_rewrites=0;
    const auto stream_probe=[](HWND edit,UINT message,WPARAM wp,LPARAM lp,
            UINT_PTR,DWORD_PTR raw)->LRESULT {
        if(message==EM_STREAMIN)++*reinterpret_cast<int*>(raw);
        return DefSubclassProc(edit,message,wp,lp);
    };
    check(SetWindowSubclass(output,stream_probe,39,
        reinterpret_cast<DWORD_PTR>(&stream_rewrites))!=FALSE,
        "Cannot observe the real output document streaming");
    struct StreamProbeGuard {
        HWND window;SUBCLASSPROC proc;
        ~StreamProbeGuard(){if(IsWindow(window))RemoveWindowSubclass(window,proc,39);}
    } probe_guard{output,stream_probe};

    // Each distinct value contributes a start frame and a decision. At
    // decision 20 there are already 21 lines, overflowing the bounded
    // output panel. The next start frame does not change the output.
    check(view.go_to_step(42),"Cannot reach the long calculated output");
    const auto long_state=scroll_state(output);
    check(long_state.has_range&&long_state.vertical.nPage>0&&
        long_state.vertical.nMax-long_state.vertical.nMin+1>
            static_cast<int>(long_state.vertical.nPage),
        "The accumulated output fixture has no native vertical overflow");
    check(text(view,output_id).ends_with("20:1\n"),
        "The output fixture did not finish its twentieth group");
    // Ignore initial construction of the long viewport; count only the
    // subsequent start/decision transitions being verified.
    stream_rewrites=0;

    SendMessageW(output,WM_VSCROLL,MAKEWPARAM(SB_BOTTOM,0),0);
    const auto bottom=scroll_state(output);
    const bool reached_bottom=bottom.position.y>0&&
        bottom.vertical.nPos>=std::max(bottom.vertical.nMin,
            bottom.vertical.nMax-static_cast<int>(bottom.vertical.nPage));
    if(!reached_bottom)std::cerr<<"ACCUMULATED_OUTPUT bottom: "<<scroll_description(bottom)<<'\n';
    check(reached_bottom,
        "Could not reach the last visible line of the output");
    const auto unchanged=text(view,output_id);
    check(view.go_to_step(43)&&text(view,output_id)==unchanged,
        "Counting the next element changed output before deciding its group");
    check(stream_rewrites==0,
        "Counting without a new completed group unnecessarily streamed stdout");
    const auto still_bottom=scroll_state(output);
    check(still_bottom.position.y==bottom.position.y,
        "An unchanged output was rewritten or lost its existing scroll");

    // When the learner is already reading the end, the next completed
    // group should be brought into view without changing the raw stdout.
    check(view.go_to_step(44)&&text(view,output_id).ends_with("21:1\n"),
        "The next completed group did not append its expected result");
    check(stream_rewrites==1,
        "Appending a completed group did not stream stdout exactly once");
    const auto extended=scroll_state(output);
    check(extended.position.y>=bottom.position.y&&
        extended.vertical.nPos>=std::max(extended.vertical.nMin,
            extended.vertical.nMax-static_cast<int>(extended.vertical.nPage)),
        "A new output line remained hidden despite a bottom-pinned viewport");

    // If the learner scrolls back to an older result, a new group must
    // not yank their focus to the bottom again. Preserve a genuine native
    // selection as the next group reconstructs the output document.
    CHARRANGE selected{0,3};
    SendMessageW(output,EM_EXSETSEL,0,reinterpret_cast<LPARAM>(&selected));
    SendMessageW(output,WM_VSCROLL,MAKEWPARAM(SB_TOP,0),0);
    const auto top=scroll_state(output);
    check(top.first==0&&top.position.y==0,
        "Could not return to the beginning of the output");
    check(view.go_to_step(45)&&view.go_to_step(46)&&
        text(view,output_id).ends_with("22:1\n"),
        "The next completed output group was lost");
    check(stream_rewrites==2,
        "A count/decision pair streamed more output than its one new result");
    const auto retained=scroll_state(output);
    check(retained.first==0&&retained.position.y==top.position.y,
        "Appending output stole the learner's manually selected earlier lines");
    check(retained.selection.cpMin==selected.cpMin&&
        retained.selection.cpMax==selected.cpMax,
        "Streaming another group erased a selection of earlier output text");
    check(view.go_to_step(44),"Cannot return to the preceding completed group");
    const auto shortened=scroll_state(output);
    check(shortened.selection.cpMin==selected.cpMin&&
        shortened.selection.cpMax==selected.cpMax,
        "Returning to a shorter output erased a selection of retained text");
}
void output_scenario_reading_isolated(HWND host) {
    auto spec=fixture(SimulationViewMode::summary);
    spec.values.clear();
    for(std::int64_t value=0;value<64;++value)spec.values.emplace_back(value);
    std::vector<SimulationValue> reversed=spec.values;
    std::ranges::reverse(reversed);
    spec.scenarios={{"reversed","Mismos datos en orden inverso",reversed}};
    SimulationView view(host,spec,"es");
    resize(view,800);
    const auto output=GetDlgItem(view.window(),output_id);
    const auto selector=GetDlgItem(view.window(),scenario_id);
    check(output&&selector,"A new-output-session fixture is missing its native controls");
    const auto original_output=text(view,output_id);
    const auto initial=scroll_state(output);
    check(initial.has_range&&initial.vertical.nPage>0&&
        initial.vertical.nMax-initial.vertical.nMin+1>
            static_cast<int>(initial.vertical.nPage),
        "The scenario output fixture has no internal scroll range");
    SendMessageW(output,WM_VSCROLL,MAKEWPARAM(SB_BOTTOM,0),0);
    const auto bottom=scroll_state(output);
    check(bottom.position.y>0,"Cannot prepare a manually scrolled output session");
    // Native selection indices count RichEdit paragraph marks once, whereas
    // GetWindowTextLengthW includes the CRLF expansion of those marks.
    GETTEXTLENGTHEX length_query{GTL_NUMCHARS|GTL_PRECISE,1200};
    const LONG length=static_cast<LONG>(SendMessageW(output,EM_GETTEXTLENGTHEX,
        reinterpret_cast<WPARAM>(&length_query),0));
    CHARRANGE last{std::max<LONG>(0,length-5),length};
    SendMessageW(output,EM_EXSETSEL,0,reinterpret_cast<LPARAM>(&last));
    const auto selected=scroll_state(output);
    check(selected.selection.cpMin==last.cpMin&&
        selected.selection.cpMax==last.cpMax,
        "Cannot prepare a native selection of the prior scenario");

    // Both inputs sort to the SAME computed output. A different scenario
    // still deserves a new reading session, not the previous scenario's
    // scroll or caret associated with different original source positions.
    check(SendMessageW(selector,CB_SETCURSEL,1,0)!=CB_ERR,
        "The alternate scenario is unavailable");
    SendMessageW(view.window(),WM_COMMAND,
        MAKEWPARAM(scenario_id,CBN_SELCHANGE),
        reinterpret_cast<LPARAM>(selector));
    pump(host);
    const auto updated=scroll_state(output);
    check(text(view,output_id)==original_output,
        "Changing only source order changed the correctly sorted raw stdout");
    check(updated.first==0&&updated.position.y==0&&
        updated.selection.cpMin==0&&updated.selection.cpMax==0,
        "A new scenario reused the old output scroll or caret despite equal stdout");
    check(text(view,error_id).empty()&&
        view.step_index()==0,
        "Switching to the independent output session changed the model state");
}

void output_applied_data_reading_isolated(HWND host) {
    auto spec=fixture(SimulationViewMode::summary);
    spec.scenarios.clear();
    spec.values.clear();
    for(std::int64_t value=0;value<64;++value)spec.values.emplace_back(value);
    SimulationView view(host,spec,"es");
    resize(view,800);
    const auto output=GetDlgItem(view.window(),output_id);
    const auto editor=GetDlgItem(view.window(),input_id);
    check(output&&editor&&GetDlgItem(view.window(),apply_id),
        "An applied-output-session fixture is missing native controls");
    const auto expected=text(view,output_id);
    const auto original=scroll_state(output);
    check(original.has_range&&original.vertical.nPage>0&&
        original.vertical.nMax-original.vertical.nMin+1>
            static_cast<int>(original.vertical.nPage),
        "The applied-output fixture needs a genuinely scrollable output");

    // Reordering the source changes its trace and source positions, but
    // stable sorting deliberately leaves stdout byte-for-byte identical.
    // The learner's prior output selection must not leak into that new trace.
    SendMessageW(output,WM_VSCROLL,MAKEWPARAM(SB_BOTTOM,0),0);
    GETTEXTLENGTHEX length_query{GTL_NUMCHARS|GTL_PRECISE,1200};
    const LONG length=static_cast<LONG>(SendMessageW(output,EM_GETTEXTLENGTHEX,
        reinterpret_cast<WPARAM>(&length_query),0));
    const CHARRANGE last{std::max<LONG>(LONG{0},length-LONG{5}),length};
    SendMessageW(output,EM_EXSETSEL,0,reinterpret_cast<LPARAM>(&last));
    SendMessageW(output,WM_VSCROLL,MAKEWPARAM(SB_BOTTOM,0),0);
    const auto old_reading=scroll_state(output);
    check(old_reading.position.y>0&&
        old_reading.selection.cpMin==last.cpMin&&
        old_reading.selection.cpMax==last.cpMax,
        "Could not prepare the prior applied-data reading position");

    std::string reversed;
    for(std::int64_t value=63;value>=0;--value){
        if(!reversed.empty())reversed+='\n';
        reversed+=std::to_string(value);
    }
    set_edit_text(editor,reversed);
    click(view,apply_id);
    pump(host);
    const auto fresh=scroll_state(output);
    check(text(view,error_id).empty()&&text(view,output_id)==expected&&
        view.step_index()==0,
        "Applying a reordered source changed computed stdout or model validity");
    check(fresh.first==0&&fresh.position.y==0&&
        fresh.selection.cpMin==0&&fresh.selection.cpMax==0,
        "Applying new data with equal stdout retained an old output selection or scroll");
    check(name(GetDlgItem(view.window(),array_id)).find("origen índice 63")!=std::string::npos,
        "Applying reordered input lost the origin of the sorted first element");

    // A rejected draft does not become a new trace and must preserve the
    // active output, including the learner's own scroll and selection.
    SendMessageW(output,WM_VSCROLL,MAKEWPARAM(SB_BOTTOM,0),0);
    SendMessageW(output,EM_EXSETSEL,0,reinterpret_cast<LPARAM>(&last));
    SendMessageW(output,WM_VSCROLL,MAKEWPARAM(SB_BOTTOM,0),0);
    const auto retained=scroll_state(output);
    check(retained.position.y>0&&
        retained.selection.cpMin==last.cpMin&&
        retained.selection.cpMax==last.cpMax,
        "Could not prepare selection before the rejected edit");
    set_edit_text(editor,"no_es_un_entero");
    click(view,apply_id);
    pump(host);
    const auto after_rejection=scroll_state(output);
    check(!text(view,error_id).empty()&&text(view,output_id)==expected&&
        after_rejection.position.y==retained.position.y&&
        after_rejection.selection.cpMin==retained.selection.cpMin&&
        after_rejection.selection.cpMax==retained.selection.cpMax,
        "A rejected input discarded the valid output reading session");
}


void output_zoom_preserves_reading_anchor(HWND host) {
    auto spec=fixture(SimulationViewMode::summary);
    spec.scenarios.clear();
    spec.values.clear();
    for(std::int64_t value=0;value<64;++value)spec.values.emplace_back(value);
    const auto original=spec;
    SimulationView view(host,spec,"es");
    resize(view,800);
    const auto output=GetDlgItem(view.window(),output_id);
    check(output,"No RichEdit output for the scale-reading regression");
    const auto stdout_before=text(view,output_id);
    const auto source_before=name(GetDlgItem(view.window(),array_id));
    const auto first_character=[&] {
        const auto first=SendMessageW(output,EM_GETFIRSTVISIBLELINE,0,0);
        return SendMessageW(output,EM_LINEINDEX,static_cast<WPARAM>(first),0);
    };
    const auto initial=scroll_state(output);
    check(initial.has_range&&initial.vertical.nPage>0&&
        initial.vertical.nMax-initial.vertical.nMin+1>
            static_cast<int>(initial.vertical.nPage),
        "Output must overflow before its reading position can be tested");
    const CHARRANGE selected{0,3};
    SendMessageW(output,EM_EXSETSEL,0,reinterpret_cast<LPARAM>(&selected));
    SendMessageW(output,WM_VSCROLL,MAKEWPARAM(SB_TOP,0),0);
    SendMessageW(output,EM_LINESCROLL,0,12);
    const auto before=scroll_state(output);
    const auto character=first_character();
    check(before.first>0&&before.position.y>0&&character>0&&
        before.selection.cpMin==selected.cpMin&&
        before.selection.cpMax==selected.cpMax,
        "Cannot establish an earlier text selection with a separately scrolled viewport");
    const auto remains_anchored=[&](const char* reason){
        const auto current=scroll_state(output);
        check(first_character()==character&&
            current.selection.cpMin==selected.cpMin&&
            current.selection.cpMax==selected.cpMax&&
            text(view,output_id)==stdout_before&&
            name(GetDlgItem(view.window(),array_id))==source_before&&
            spec==original,reason);
    };
    // RichEdit changes its physical text coordinates at each scale.
    // Preserve the uppermost readable character, not the previous pixel y.
    view.set_text_scale(150);resize(view,800);
    remains_anchored("Reader zoom displaced stdout's visible line or selection");
    SendMessageW(view.window(),WM_DPICHANGED_AFTERPARENT,0,0);
    pump(host);resize(view,800);
    remains_anchored("A native DPI font rebase lost stdout's reading anchor");
    view.set_text_scale(100);resize(view,800);
    remains_anchored("Returning to the original reader scale lost the output anchor");
    // The parent can reflow before its subsequent WM_SIZE notification.
    // The same logical result should stay in view at both widths.
    resize(view,540);
    remains_anchored("Narrow parent width moved stdout to another result");
    resize(view,800);
    remains_anchored("Restoring the parent width moved stdout to another result");

    // Simulate a late rejection, after RichEdit has accepted earlier
    // controls. The same rollback that preserves the editor's Undo/Redo
    // must preserve the currently selected and visible stdout line.
    const auto rejected=GetDlgItem(view.window(),progress_label_id);
    check(rejected,"Missing late RichEdit for rejected-zoom reading test");
    const auto reject_zoom=[](HWND child,UINT message,WPARAM wp,LPARAM lp,
            UINT_PTR,DWORD_PTR)->LRESULT {
        if(message==EM_SETZOOM&&wp==5&&lp==4)return FALSE;
        return DefSubclassProc(child,message,wp,lp);
    };
    constexpr UINT_PTR reject_id=0x53494d52;
    check(SetWindowSubclass(rejected,reject_zoom,reject_id,0)!=FALSE,
        "Cannot intercept a late RichEdit zoom to inspect output rollback");
    bool failed=false;
    try{view.set_text_scale(125);}
    catch(const std::runtime_error&){failed=true;}
    RemoveWindowSubclass(rejected,reject_zoom,reject_id);
    check(failed&&rich_edit_scale(output)==100,
        "A deliberately rejected zoom was committed to stdout");
    remains_anchored("Rejected reader zoom lost stdout's selected and visible earlier line");
    // A rejected zoom must not make subsequent ordinary zoom unusable.
    view.set_text_scale(110);resize(view,800);
    remains_anchored("Reader zoom after recovery lost stdout's reading anchor");
    view.set_text_scale(100);resize(view,800);
    remains_anchored("Returning after a rejected zoom lost stdout's reading anchor");

    // The student already at the end should remain at the end, rather than
    // being pinned to a stale top-line character after a new scale.
    SendMessageW(output,WM_VSCROLL,MAKEWPARAM(SB_BOTTOM,0),0);
    const auto bottom=scroll_state(output);
    check(bottom.position.y>0,"Cannot pin the current output to its final line");
    view.set_text_scale(140);resize(view,800);
    const auto after=scroll_state(output);
    check(after.vertical.nPage>0&&
        after.vertical.nPos>=std::max(after.vertical.nMin,
            after.vertical.nMax-static_cast<int>(after.vertical.nPage))&&
        text(view,output_id)==stdout_before&&spec==original,
        "Reader zoom left the last output line hidden or altered the trace");
}


void wrapped_output_reflow_keeps_text_visible(HWND host) {
    auto spec=fixture(SimulationViewMode::summary);
    spec.scenarios.clear();
    spec.values.clear();
    for(std::int64_t value=0;value<64;++value)spec.values.emplace_back(value);
    // A 190-character output line must wrap differently at 800 and 360 px.
    // Short one-line examples cannot exercise reflow of the same text.
    spec.output_template="Grupo {group} valor {value}: "+std::string(160,'x');
    SimulationView view(host,spec,"es");
    resize(view,800);
    const auto output=GetDlgItem(view.window(),output_id);
    check(output,"Missing RichEdit output for wrapped-line reflow");
    const auto authored=spec;
    const auto stdout_before=text(view,output_id);
    const auto line_count=[&] {
        return SendMessageW(output,EM_GETLINECOUNT,0,0);
    };
    const auto first_character=[&] {
        const auto first=SendMessageW(output,EM_GETFIRSTVISIBLELINE,0,0);
        return SendMessageW(output,EM_LINEINDEX,static_cast<WPARAM>(first),0);
    };
    const auto wide_lines=line_count();
    check(wide_lines>64,"The long output did not wrap at the wide size");
    CHARRANGE selected{0,4};
    SendMessageW(output,EM_EXSETSEL,0,reinterpret_cast<LPARAM>(&selected));
    SendMessageW(output,WM_VSCROLL,MAKEWPARAM(SB_TOP,0),0);
    SendMessageW(output,EM_LINESCROLL,0,35);
    const auto anchor=first_character();
    check(anchor>0,"Could not scroll into the middle of wrapped output");
    const auto keep_context=[&](const char* reason) {
        const auto current=scroll_state(output);
        const auto first_line=SendMessageW(output,EM_GETFIRSTVISIBLELINE,0,0);
        const auto anchor_line=SendMessageW(output,EM_EXLINEFROMCHAR,0,
            static_cast<LPARAM>(anchor));
        check(anchor_line>=first_line&&anchor_line<=first_line+1&&
            current.selection.cpMin==selected.cpMin&&
            current.selection.cpMax==selected.cpMax&&
            text(view,output_id)==stdout_before&&spec==authored,reason);
    };
    resize(view,360);
    check(line_count()>wide_lines,"The narrow output did not produce additional wrapped lines");
    keep_context("Narrow reflow moved the previously visible output beyond the viewport");
    view.set_text_scale(150);resize(view,360);
    keep_context("Zooming wrapped output displaced the prior reading context");
    resize(view,800);
    keep_context("Widening zoomed output lost the prior text context");
    view.set_text_scale(100);resize(view,800);
    keep_context("Restoring the scale drifted away from the prior output context");
}

void scrollable_text_keyboard(HWND host,const std::filesystem::path& captures) {
    auto spec=fixture(SimulationViewMode::summary);spec.values.clear();
    for(std::int64_t value=0;value<64;++value)spec.values.emplace_back(value);
    spec.explanations.done.clear();for(int line=0;line<70;++line)spec.explanations.done+="Explicación de este paso.\n";
    SimulationView view(host,spec,"es");resize(view,800);bounds(view,"scrollable explanation/output");
    const auto explanation=GetDlgItem(view.window(),explanation_id),output=GetDlgItem(view.window(),output_id);
    check((GetWindowLongPtrW(explanation,GWL_STYLE)&WS_TABSTOP)&&(GetWindowLongPtrW(output,GWL_STYLE)&WS_TABSTOP),
        "Scrollable read-only content cannot be reached with Tab");
    KeyboardProbe explanation_probe(explanation),output_probe(output);
    const auto original_contents=rich_edit_contents(view);
    // Long read-only text has genuine native overflow. Ctrl+wheel must go
    // through the parent reader rather than zoom its RichEdit in isolation.
    control_wheel(host,explanation,WHEEL_DELTA);
    control_wheel(host,output,-WHEEL_DELTA);
    check(rich_edit_scale(explanation)==100&&rich_edit_scale(output)==100&&
        rich_edit_contents(view)==original_contents,
        "Ctrl+wheel changed independently scaled, scrollable read-only text");
    if(!captures.empty())capture(view.window(),captures/"keyboard-scroll-initial.bmp");
    const auto selector=GetDlgItem(view.window(),scenario_id);SetFocus(selector);
    check(GetFocus()==selector,"Cannot focus the isolated native scenario control");
    bool visited_explanation=false,visited_output=false;std::vector<std::string> failures;
    for(int attempt=0;attempt<20&&(!visited_explanation||!visited_output);++attempt){
        const auto explanation_before=scroll_state(explanation),output_before=scroll_state(output);
        key(host,VK_TAB);const auto focused=GetFocus();
        if(focused!=explanation&&focused!=output)continue;
        if((focused==explanation&&visited_explanation)||(focused==output&&visited_output))continue;
        const auto id=GetDlgCtrlID(focused);auto& delivered=focused==explanation?explanation_probe.delivered:output_probe.delivered;
        auto history="before Tab: "+scroll_description(focused==explanation?explanation_before:output_before);
        const auto observe=[&](const char* phase){const auto state=scroll_state(focused);history+="; "+std::string(phase)+": "+scroll_description(state);return state;};
        (void)observe("after Tab");
        try{
            // Tab may select the document or retain its previous caret. Set a
            // known starting point through the same real keyboard route before
            // requiring PageDown to reveal text below that point.
            key(host,VK_HOME,true);const auto origin=observe("after Ctrl+Home");
            check(GetFocus()==focused&&origin.first==0&&origin.position.y==0,"Ctrl+Home did not reach the start of the focused read-only content");
            check(origin.has_range&&origin.vertical.nMax-origin.vertical.nMin+1>static_cast<int>(origin.vertical.nPage),
                "The bounded read-only content has no native overflow range");
            key(host,VK_NEXT);const auto down=observe("after PageDown");
            check(GetFocus()==focused&&down.first>origin.first&&down.position.y>origin.position.y,
                "PageDown did not reveal hidden read-only simulation content from its verified origin");
            if(!captures.empty())capture(view.window(),captures/("keyboard-control-"+std::to_string(id)+"-pagedown.bmp"));
            key(host,VK_PRIOR);const auto up=observe("after PageUp");
            check(GetFocus()==focused&&up.first<down.first&&up.position.y<down.position.y,
                "PageUp did not return toward the start of the read-only simulation content");
            check(delivered.home==1&&delivered.page_down==1&&delivered.page_up==1,"The queued navigation keys did not reach the actual focused RichEdit");
            check(rich_edit_contents(view)==original_contents,"Keyboard scrolling changed the literal simulation content");
        }catch(const std::exception& error){
            (void)observe("at failure");
            failures.push_back("control "+std::to_string(id)+": "+error.what()+"; "+history+
                "; delivered=[home:"+std::to_string(delivered.home)+",down:"+std::to_string(delivered.page_down)+",up:"+
                std::to_string(delivered.page_up)+"] focus="+std::to_string(GetDlgCtrlID(GetFocus())));
            if(!captures.empty())try{capture(view.window(),captures/("keyboard-control-"+std::to_string(id)+"-failure.bmp"));}
                catch(const std::exception& capture_error){std::cerr<<"Cannot capture keyboard failure: "<<capture_error.what()<<'\n';}
        }
        std::cout<<"KEYBOARD control "<<id<<' '<<history<<"; delivered=[home:"<<delivered.home<<",down:"<<delivered.page_down<<",up:"<<delivered.page_up<<"]\n";
        if(focused==explanation)visited_explanation=true;else visited_output=true;
    }
    if(!visited_explanation||!visited_output)failures.push_back("Real IsDialogMessage Tab traversal skipped a scrollable control: explanation="+
        std::to_string(visited_explanation)+", output="+std::to_string(visited_output));
    const auto original_output=text(view,output_id);check(original_output.find("63:1\n")!=std::string::npos,"The scrolled output lost its last line");
    SendMessageW(selector,CB_SETCURSEL,2,0);SendMessageW(view.window(),WM_COMMAND,MAKEWPARAM(scenario_id,CBN_SELCHANGE),reinterpret_cast<LPARAM>(selector));pump(host);
    check(!(GetWindowLongPtrW(output,GWL_STYLE)&WS_TABSTOP)&&!(GetWindowLongPtrW(explanation,GWL_STYLE)&WS_TABSTOP),
        "Short replacement content retained unnecessary scrolling tab stops");
    SetFocus(nullptr);
    if(!failures.empty()){std::string report;for(const auto& failure:failures){if(!report.empty())report+='\n';report+=failure;}throw std::runtime_error(report);}
}
}

namespace {
void execution_step_card(HWND host,const std::filesystem::path& captures){
    SimulationSpec spec;spec.model="executionTraceV1";spec.view=SimulationViewMode::stepCard;
    spec.title="Simulación del bucle";spec.description="Sigue la instrucción activa, el contador y la consola.";
    auto& trace=spec.execution.emplace();trace.counter="i";
    trace.code="for (int i{0}; i < 4; ++i) {\n    std::cout << i << \":\";\n}\n\nstd::cout << \"Fin\";";
    trace.fragments={{"init","int i{0}","Inicialización",1,1,"init"},{"test","i < 4","Condición",1,1,"condition"},
        {"emit","std::cout << i << \":\";","Cuerpo",2,1,"body"},{"inc","++i","Incremento",1,1,"update"},
        {"end","std::cout << \"Fin\";","Salir del bucle",5,1,"exit"}};
    trace.steps.push_back({"init","El programa inicializa el contador i con el valor 0.","",{{"i",std::nullopt,"0"}}});
    std::string output;
    for(int i=0;i<=4;++i){
        const auto value=std::to_string(i),condition=value+" < 4";const bool passes=i<4;
        trace.steps.push_back({"test","El programa comprueba "+condition+". El resultado es "+
            (passes?"true y entra en el cuerpo.":"false y sale del bucle."),output,{{"i",value,value}},SimulationCondition{condition,passes}});
        if(!passes)break;
        output+=value+":";
        trace.steps.push_back({"emit","La consola muestra el número y los dos puntos.",output,{{"i",value,value}}});
        trace.steps.push_back({"inc","i pasa de "+value+" a "+std::to_string(i+1)+". El programa vuelve a i < 4.",output,
            {{"i",value,std::to_string(i+1)}}});
    }
    trace.steps.push_back({"end","Fuera del bucle, el programa imprime Fin. El contador local ha quedado fuera de alcance.",
        output+"Fin",{{"i","4",std::nullopt}}});
    SimulationView view(host,spec,"es");resize(view,900);
    const auto save=[&](const char* name){
        if(captures.empty())return;
        resize(view,900);capture(view.window(),captures/name);
    };
    const auto active=[&](int idx){
        const auto code=GetDlgItem(view.window(),1600);
        check(text(view,1600)==trace.code&&!(GetWindowLongPtrW(code,GWL_STYLE)&WS_VSCROLL),
            "The step card did not keep the entire source and its blank lines in the page");
        check(!control_shown(GetDlgItem(view.window(),136))&&!control_shown(GetDlgItem(view.window(),1601)),
            "A fragment row or active badge is still visible");
        const auto gutter=lgaed::windows::code_gutter_snapshot(code);
        check(gutter.active&&gutter.logical_lines==5,"Step card lost the editor's logical line numbers");
        POINTL origin{};
        SendMessageW(code,EM_POSFROMCHAR,reinterpret_cast<WPARAM>(&origin),0);
        check(origin.x>=gutter.width,"The gutter masks the first character of the program");
        POINTL second{},third{};
        SendMessageW(code,EM_POSFROMCHAR,reinterpret_cast<WPARAM>(&second),1);
        SendMessageW(code,EM_POSFROMCHAR,reinterpret_cast<WPARAM>(&third),2);
        check(second.x>origin.x&&std::abs((second.x-origin.x)-(third.x-second.x))<=1,
            "The simulation source uses proportional glyphs");
        const auto& fragment=trace.fragments.at(idx);
        check(name(code).find(fragment.label)!=std::string::npos,"Missing the accessible active instruction");
        const auto source=wide(trace.code),snippet=wide(fragment.text);
        const auto first=source.find(snippet);
        check(first!=std::wstring::npos,"Active syntax is missing from the original loop");
        const auto c=step_card::colors(view.window());
        CHARRANGE saved{};SendMessageW(code,EM_EXGETSEL,0,reinterpret_cast<LPARAM>(&saved));
        for(std::size_t at=0;at<source.size();++at){
            if(source[at]==L'\n')continue;
            CHARRANGE single{static_cast<LONG>(at),static_cast<LONG>(at+1)};
            SendMessageW(code,EM_EXSETSEL,0,reinterpret_cast<LPARAM>(&single));
            CHARFORMAT2W style{};style.cbSize=sizeof(style);
            SendMessageW(code,EM_GETCHARFORMAT,SCF_SELECTION,reinterpret_cast<LPARAM>(&style));
            const auto selected=!(style.dwEffects&CFE_AUTOBACKCOLOR)&&style.crBackColor==c.active;
            check(selected==(at>=first&&at<first+snippet.size()),"Green highlight extends beyond the active expression or did not move");
        }
        SendMessageW(code,EM_EXSETSEL,0,reinterpret_cast<LPARAM>(&saved));
    };
    for(std::size_t index=0;index<trace.steps.size();++index){
        if(index)check(view.go_to_step(index),"Cannot select a loop step for narration QA");
        const auto& step=trace.steps[index];
        const auto& variable=step.variables.front();
        const auto prefix="execution/"+std::to_string(index)+"/";
        const auto visible_number="Paso "+std::to_string(index+1)+" de 15";
        check(text(view,step_id)==visible_number&&text(view,109)=="Salida acumulada en la consola",
            "A silent caption disappeared from the step card");
        auto value=variable.name+"\n"+variable.after.value_or("Fuera de alcance");
        if(variable.before&&variable.after&&variable.before!=variable.after)
            value+="\n"+*variable.before+" → "+*variable.after;
        std::vector<std::pair<std::string,std::string>> expected;
        if(index==0||variable.before!=variable.after)expected.emplace_back(prefix+"variable/"+variable.name,value);
        if(step.condition)expected.emplace_back(prefix+"condition",step.condition->expression+
            (step.condition->result?" → true":" → false"));
        expected.emplace_back(prefix+"explanation",step.explanation);
        check(text(view,output_id)==step.output,"A silent console lost its displayed accumulated output");
        std::vector<std::pair<std::string,std::string>> spoken;
        for(const auto& region:view.reading_regions()){
            if(region.key.starts_with("execution/"))spoken.emplace_back(region.key,region.source_text);
            if(region.key!=prefix+"variable/"+variable.name)continue;
            const auto displayed=wide(edit_text(region.target));
            std::wstring mapped;
            std::size_t end=0;
            for(const auto& [first,last]:region.spoken_ranges){
                check(end<=first&&first<last&&last<=displayed.size(),"Invalid variable highlight range");
                mapped+=displayed.substr(first,last-first);
                end=last;
            }
            check(mapped==wide(value),"Variable highlights did not select exactly the name, value and change");
        }
        check(spoken==expected,"Step narration repeated a caption or console, skipped a value or read another frame");
        const auto old=view.reading_regions(StepCardReadingScript::with_console_output);
        const auto old_output=std::ranges::find(old,prefix+"output",&SimulationReadingRegion::key);
        check(step.output.empty()?old_output==old.end():
            old_output!=old.end()&&old_output->source_text==step.output,
            "The preceding script lost its exact historical console output");
    }
    check(view.go_to_step(0),"Cannot restore the first loop step");
    active(0);check(text(view,step_id)=="Paso 1 de 15"&&text(view,output_id).empty(),"Wrong first card");
    save("step-card-01.bmp");click(view,next_id);active(1);
    check(text(view,134)=="0 < 4 → true"&&std::ranges::any_of(view.reading_regions(),[](const auto& region){
        return region.key=="execution/1/condition"&&region.source_text=="0 < 4 → true";}),
        "The true condition must show and narrate its concrete comparison");
    RECT condition_box{},prose_box{};
    GetWindowRect(GetDlgItem(view.window(),134),&condition_box);
    GetWindowRect(GetDlgItem(view.window(),explanation_id),&prose_box);
    check(prose_box.top-condition_box.top<80,"Revealing the first short condition left a blank panel before the explanation");
    save("step-card-02.bmp");
    click(view,next_id);active(2);check(text(view,output_id)=="0:","The body did not write exactly once");
    click(view,previous_id);check(text(view,output_id).empty(),"Previous did not restore an empty console");
    click(view,next_id);check(text(view,output_id)=="0:","Replaying duplicated the console");
    click(view,next_id);active(3);
    check(text(view,variables_id).find("0 → 1")!=std::string::npos,"The card lost the increment transition");
    save("step-card-04.bmp");
    for(int i=0;i<10;++i)click(view,next_id);
    active(1);check(text(view,variables_id).find("\n4\n")!=std::string::npos&&text(view,output_id)=="0:1:2:3:","Exit condition lost the counter or console");
    check(text(view,134)=="4 < 4 → false","The exit test lost the false condition");
    save("step-card-14.bmp");click(view,next_id);active(4);
    check(text(view,output_id)=="0:1:2:3:Fin"&&text(view,variables_id).find("Fuera de alcance")!=std::string::npos&&
        !IsWindowEnabled(GetDlgItem(view.window(),next_id)),"The terminal card lost the output, scope or button state");
    save("step-card-15.bmp");
    view.set_text_scale(150);resize(view,280);
    SetFocus(GetDlgItem(view.window(),reset_id));key(host,VK_RETURN);active(0);
    check(rich_edit_scale(GetDlgItem(view.window(),1600))==150&&!IsWindowEnabled(GetDlgItem(view.window(),previous_id)),
        "The narrow card lost scale or keyboard restart");
    SetFocus(nullptr);
    auto& long_test=spec.execution->steps[1].condition->expression;
    long_test="contadorPendiente < limiteDeTrabajo && contadorPendiente + tareasTerminadas < limiteDeTrabajo + margen && tareasTerminadas != 0";
    SimulationView narrow(host,spec,"es");narrow.set_text_scale(150);narrow.go_to_step(1);
    int wide_height=0;
    for(const int width:{390,280}){
        resize(narrow,width);bounds(narrow,"wrapped step card condition");
        const auto label=GetDlgItem(narrow.window(),134);const auto label_height=window_height(label);
        if(width==390)wide_height=label_height;
        check(label_height>80&&(width==390||label_height>wide_height),"A long comparison must wrap as the card narrows");
        const auto expected=long_test+" → true";
        check(text(narrow,134)==expected&&std::ranges::any_of(narrow.reading_regions(),[&](const auto& region){
            return region.target==label&&region.source_text==expected&&region.passive_label;}),
            "The complete wrapped comparison must be available to the lesson reader");
    }
}
void wrapped_step_card_code(HWND host){
    SimulationSpec spec;spec.model="executionTraceV1";spec.view=SimulationViewMode::stepCard;
    spec.title="Visitas";spec.description="Sigue el recorrido.";
    auto& trace=spec.execution.emplace();trace.counter="sala";
    const std::string body="std::cout << \"Sala \" << sala << \": \" << personas << \" personas de un total de \" << total << \" en \" << salas << \" salas\";";
    trace.code="for (int sala{1}; sala <= salas; ++sala) {\n    "+body+"\n}\n\nstd::cout << total;";
    trace.fragments={{"emit",body,"Salida",2,1,"body"},{"inc","++sala","Incremento",1,1,"update"}};
    trace.steps.push_back({"emit","Se muestra el total.","",{{"salas","2","2"},{"sala","1","1"},
        {"personas","7","7"},{"total","7","7"}}});
    auto update=trace.steps.front();update.fragment="inc";trace.steps.push_back(update);
    SimulationView view(host,spec,"es");
    const auto code=GetDlgItem(view.window(),1600);
    const auto rect=[&](int id){
        RECT r{};check(GetWindowRect(GetDlgItem(view.window(),id),&r),"Missing code or variable");return r;
    };
    const auto point=[&](std::size_t at){
        POINTL p{};SendMessageW(code,EM_POSFROMCHAR,reinterpret_cast<WPARAM>(&p),static_cast<LPARAM>(at));return p;
    };
    const auto first=trace.code.find(body),last=first+body.size()-1;
    const int dpi=static_cast<int>(GetDpiForWindow(host));
    for(const int scale:{100,150}){
        view.set_text_scale(scale);
        for(const int logical:{2700,1100,360,1100,2700}){
            resize(view,MulDiv(logical*scale,dpi,9600));
            const auto listing=rect(1600),a=rect(variables_id),b=rect(1801),c=rect(1802),d=rect(1803);
            if(logical>=1100)check(listing.right<=a.left&&a.right<=b.left&&a.bottom<=c.top&&b.bottom<=d.top&&
                c.left==a.left&&d.left==b.left,"Long source displaced the two-by-two variable grid");
            const auto gutter=lgaed::windows::code_gutter_snapshot(code);
            check(text(view,1600)==trace.code&&gutter.logical_lines==5&&
                !(GetWindowLongPtrW(code,GWL_STYLE)&(WS_HSCROLL|ES_AUTOHSCROLL)),
                "Wrapping changed the source, line numbers or horizontal scrolling");
            if(logical==1100){
                const auto continuation=SendMessageW(code,EM_LINEINDEX,2,0);
                check(continuation>static_cast<LRESULT>(first)&&continuation<=static_cast<LRESULT>(last)&&
                    point(continuation).x>point(first).x&&point(last).y>point(first).y,
                    "Long C++ instruction did not wrap with a continuation indent");
                const auto buttons=rect(next_id);
                click(view,next_id);click(view,previous_id);
                const auto after=rect(next_id);
                check(EqualRect(&buttons,&after),"Wrapped code moved the step controls");
            }
            if(logical==2700)check(point(first).y==point(last).y,"A wide editor retained a stale wrap");
            RECT client{};GetClientRect(code,&client);
            for(auto i=first;i<=last;++i){
                const auto p=point(i);
                check(p.x>=gutter.width&&p.x<client.right&&p.y>=0&&p.y<client.bottom,
                    "A wrapped character fell outside the editor");
            }
            CHARRANGE range{static_cast<LONG>(last),static_cast<LONG>(last+1)};
            SendMessageW(code,EM_EXSETSEL,0,reinterpret_cast<LPARAM>(&range));
            CHARFORMAT2W style{};style.cbSize=sizeof(style);
            SendMessageW(code,EM_GETCHARFORMAT,SCF_SELECTION,reinterpret_cast<LPARAM>(&style));
            check(!(style.dwEffects&CFE_AUTOBACKCOLOR)&&style.crBackColor==step_card::colors(view.window()).active,
                "The end of the wrapped expression lost its active highlight");
        }
    }
}
void compact_accumulator_step_cards(HWND host){
    // Independent two-variable trace matching the shape of U4L3, not an
    // assertion about the wording or inventory of a published lesson.
    SimulationSpec spec;spec.model="executionTraceV1";spec.view=SimulationViewMode::stepCard;
    spec.title="Acumular valores";spec.description="Sigue los valores en cada paso.";
    auto& trace=spec.execution.emplace();trace.counter="aporte";
    trace.code="int total{};\nfor (int aporte{4}; aporte <= 5; ++aporte) {\n    total += aporte;\n}";
    trace.fragments={{"total","int total{}","Total",1,1,"init"},
        {"ini","int aporte{4}","Aporte",2,1,"init"},
        {"cond","aporte <= 5","Condición",2,1,"condition"},
        {"inc","++aporte","Incremento",2,1,"update"},
        {"suma","total += aporte;","Suma",3,1,"body"}};
    trace.steps={{"total","El total empieza en cero.","",{{"total",std::nullopt,"0"}}},
        {"ini","El primer pedido aporta cuatro piezas.","",{{"total","0","0"},{"aporte",std::nullopt,"4"}}},
        {"cond","El programa compara los valores y entra en el cuerpo.","",
            {{"total","0","0"},{"aporte","4","4"}},SimulationCondition{"4 <= 5",true}},
        {"suma","El total aumenta cuatro piezas.\nLa siguiente línea conserva su texto completo.","",
            {{"total","0","4"},{"aporte","4","4"}}}};
    SimulationView view(host,spec,"es");
    const auto rect=[&](int id){
        const auto child=GetDlgItem(view.window(),id);RECT value{};
        check(control_shown(child)&&GetWindowRect(child,&value),"Missing visible step-card region");return value;
    };
    const auto dpi=static_cast<int>(GetDpiForWindow(view.window()));
    for(const int scale:{100,125,150}){
        view.set_text_scale(scale);
        for(const int logical_width:{320,1650,2000,320,1650}){
            const int width=MulDiv(logical_width,dpi,96);
            resize(view,width);
            for(const std::size_t step:{0u,1u,2u,3u,1u}){
                if(view.step_index()!=step)check(view.go_to_step(step),"Cannot mount the accumulator step");
                resize(view,width);
                const auto scaled=[&](int logical){return MulDiv(MulDiv(logical,dpi,96),scale,100);};
                const auto first=rect(variables_id),prose=rect(explanation_id);
                const auto line=std::max(1,MulDiv(rich_text_height()*scale,dpi,1440*100));
                check(first.bottom-first.top<=9*line+scaled(30),
                    "A short accumulator variable inherited an oversized text rectangle");
                if(logical_width>=1650)check(prose.bottom-prose.top<=6*line+scaled(30),
                    "A short explanation retained excessive vertical space");
                check(edit_text(GetDlgItem(view.window(),explanation_id))==trace.steps[step].explanation,
                    "Compacting a step card changed its authored explanation");
                if(step){
                    const auto second=rect(1801);
                    check(second.top>=first.bottom&&second.top-first.bottom<=scaled(70),
                        "Two short variables overlap or are separated by a large blank region");
                    check(second.bottom-second.top<=9*line+scaled(30),
                        "The second variable retained stale width measurements");
                    const auto code=rect(1600);
                    check(prose.top>=std::max(code.bottom,second.bottom)&&prose.left<=code.left&&
                        prose.right>=std::max(code.right,second.right),"Explanation is not below the entire row");
                    if(logical_width>=1650){
                        check(first.left>=code.right&&first.top<code.bottom&&second.left>=code.right,
                            "Wide card did not keep its variables alongside the editor");
                        check(prose.right-prose.left>=width-scaled(40),"Step card still caps the usable width");
                    }else check(first.top>=code.bottom,"Narrow card overlaps its source");
                    if(step==2)check(rect(134).top>=std::max(code.bottom,second.bottom)&&rect(134).bottom<=prose.top,
                        "The comparison overlaps another step-card field");
                }
                if(step==3)check(SendMessageW(GetDlgItem(view.window(),explanation_id),EM_GETLINECOUNT,0,0)>=2,
                    "Compacting the card discarded authored line breaks");
                const auto& current=trace.steps[step];
                const auto regions=view.reading_regions();
                for(const auto& variable:current.variables){
                    const auto key="execution/"+std::to_string(step)+"/variable/"+variable.name;
                    const bool announce=step==0||(step==1&&variable.name=="aporte")||(step==3&&variable.name=="total");
                    check(std::ranges::any_of(regions,[&](const auto& region){return region.key==key;})==announce,
                        "Browsing changed the new or updated variables in the narration");
                }
            }
        }
    }
}
void compact_reading_tables(HWND host){
    // A short case table must not retain a tall cell measured while the
    // RichEdit was still 1px wide or while a previous layout was stacked.
    // Exercise both the old four-column trace and the author-owned table.
    SimulationSpec legacy;
    legacy.model="executionTraceV1";legacy.view=SimulationViewMode::table;
    legacy.title="Comparar límites";legacy.description="Lee cada caso.";
    legacy.execution.emplace().steps={
        {"","Último panel solicitado: 2","Listo",{{"panel","3","3"}},SimulationCondition{"3 <= 2",false}},
        {"","Último panel solicitado: 3","3 Listo",{{"panel","3","4"}},SimulationCondition{"3 <= 3",true}},
        {"","Último panel solicitado: 5","3 4 5 Listo",{{"panel","3","6"}},SimulationCondition{"3 <= 5",true}}};
    SimulationSpec authored;
    authored.model="caseTableV1";authored.view=SimulationViewMode::table;
    authored.title="Comparar ejecuciones";authored.description="Lee cada fila.";
    auto& table=authored.case_table.emplace();
    table.columns={{"panel","Último panel"},{"condicion","Primera comparación"},{"vueltas","Total de vueltas"},{"salida","Salida final"}};
    table.rows={{"dos",{"2","3 <= 2 → false","0","Listo"}},
        {"tres",{"3","3 <= 3 → true","1","3 Listo"}},
        {"cinco",{"5","3 <= 5 → true","3","3 4 5 Listo"}}};
    for(const auto* model:{&legacy,&authored}){
        SimulationView view(host,*model,"es");
        for(const int scale:{100,125,150}){
            view.set_text_scale(scale);
            // First visit a narrow, stacked layout, then expand it to the
            // real reader width twice. This catches stale measurement both
            // at initial mount and after resizing.
            resize(view,320);
            const auto first=GetDlgItem(view.window(),1004);
            check(control_shown(first)&&!control_shown(GetDlgItem(view.window(),1000)),
                "The narrow table failed to stack under the column labels");
            const auto prefix=model==&legacy?"Caso · ":"Último panel · ";
            check(edit_text(first).starts_with(prefix),"The stacked data lost its header");
            for(const int width:{2000,1800}){
                resize(view,width);
                check(control_shown(GetDlgItem(view.window(),1000)),"The wide table kept hidden headers");
                const auto dpi=static_cast<int>(GetDpiForWindow(view.window()));
                const auto line=MulDiv(rich_text_height()*scale,dpi,1440*100);
                // Allow the native font's line box, padding and two wrapped
                // lines; reject the hundreds of empty pixels between cases.
                const auto upper=3*line+MulDiv(16,dpi,96);
                RECT preceding{};
                for(int row=0;row<4;++row){
                    RECT first_cell{};GetWindowRect(GetDlgItem(view.window(),1000+4*row),&first_cell);
                    check(first_cell.bottom-first_cell.top<=upper,
                        "A short reading-table row retained excessive vertical space");
                    if(row)check(first_cell.top>=preceding.bottom&&
                        first_cell.top-preceding.bottom<=MulDiv(6,dpi,96),
                        "Reading-table rows overlap or leave a large inter-row gap");
                    preceding=first_cell;
                    for(int col=0;col<4;++col){
                        RECT bounds{};GetWindowRect(GetDlgItem(view.window(),1000+4*row+col),&bounds);
                        check(bounds.top==first_cell.top&&bounds.bottom==first_cell.bottom,
                            "The table lost its common row height");
                    }
                }
                check(edit_text(first)==(model==&legacy?"Último panel solicitado: 2":"2"),
                    "Expanding the table changed its authored data");
            }
        }
    }
    // Do not compact by clipping real multiline cells. Exercise an edited
    // header, column count, empty value and a long cell in the same renderer.
    table.columns.insert(table.columns.begin(),{"zona","Zona"});
    for(auto& row:table.rows)row.cells.insert(row.cells.begin(),"");
    table.rows.front().cells.back()="Primera línea de salida.\nSegunda línea que conserva sus palabras.\nTercera línea.";
    SimulationView revised(host,authored,"es");
    for(const int width:{1800,320,1800}){
        resize(revised,width);
        const auto output=GetDlgItem(revised.window(),1009);
        const auto value=edit_text(output);
        check(value.ends_with(table.rows.front().cells.back()),
            "The edited table lost a multiline cell when changing its layout");
        check(SendMessageW(output,EM_GETLINECOUNT,0,0)>=3,
            "The edited table lost its explicit line breaks");
    }
}
void execution_trace_presentation(HWND host){
    SimulationSpec spec;
    spec.model="executionTraceV1";spec.title="Una segunda aparición";spec.description="Observa el incremento.";
    auto& execution=spec.execution.emplace();
    execution.code="// Área 📌\r\n++i; ++i;";
    execution.fragments={{"primero","++i","Primer incremento",2,1},{"segundo","++i","Segundo incremento",2,2}};
    execution.steps={{"primero","i pasa de cero a uno.","",{{"i","0","1"}},std::nullopt},
        {"segundo","i pasa de uno a dos.","2:",{{"i","1","2"}},std::nullopt}};
    const auto formatted=[&](HWND field,LONG offset){
        CHARRANGE selection{offset,offset+1};
        SendMessageW(field,EM_EXSETSEL,0,reinterpret_cast<LPARAM>(&selection));
        CHARFORMAT2W style{};style.cbSize=sizeof(style);
        SendMessageW(field,EM_GETCHARFORMAT,SCF_SELECTION,reinterpret_cast<LPARAM>(&style));
        return style;
    };
    SimulationView view(host,spec,"es");
    resize(view,740);
    const auto code=GetDlgItem(view.window(),133);
    const auto source=wide(edit_text(code));
    const auto first=static_cast<LONG>(source.find(L"++i")),second=static_cast<LONG>(source.rfind(L"++i"));
    check(first>0&&second>first,"Missing repeated fragment after Unicode/CRLF source");
    const auto highlighted=[&](LONG offset){
        const auto style=formatted(code,offset);
        return !(style.dwEffects&CFE_AUTOBACKCOLOR)&&style.crBackColor!=reader_theme::background(code);
    };
    const bool high_contrast=reader_theme::palette(code).high_contrast;
    const auto operator_ink=formatted(code,second).crTextColor;
    const auto variable_ink=formatted(code,second+2).crTextColor;
    const auto active_ink=[&](LONG at){
        if(high_contrast)return formatted(code,at).crBackColor==GetSysColor(COLOR_HIGHLIGHT)&&
            formatted(code,at).crTextColor==GetSysColor(COLOR_HIGHLIGHTTEXT);
        return operator_ink!=variable_ink&&formatted(code,at).crTextColor==operator_ink&&
            formatted(code,at+2).crTextColor==variable_ink;
    };
    check(active_ink(first),"The active source lost its C++ token colors or system selection colors");
    check(highlighted(first)&&highlighted(first+2)&&!highlighted(first+3)&&!highlighted(second),
        "The first visual focus includes punctuation or both occurrences");
    const auto next=GetDlgItem(view.window(),next_id);
    SetFocus(next);key(host,VK_RETURN);
    check(view.step_index()==1&&highlighted(second)&&active_ink(second)&&highlighted(second+2)&&!highlighted(first)&&!highlighted(second+3),
        "Enter did not move the exact active highlight to occurrence two");
    check(text(view,step_id).find("Segundo incremento")!=std::string::npos&&
        text(view,variables_id).find("actual: 2")!=std::string::npos&&text(view,output_id)=="2:",
        "The active text label, variables and console disagree");
    click(view,previous_id);check(text(view,output_id).empty(),"Previous retained future output");
    click(view,next_id);check(text(view,output_id)=="2:","Forward appended duplicate output");
    view.set_text_scale(150);resize(view,280);
    const auto style=formatted(code,second);
    check(highlighted(second)&&rich_edit_scale(code)==150&&style.yHeight>=rich_text_height(),
        "Reflow changed the fragment, its scale or its curricular size");
    click(view,reset_id);check(view.step_index()==0&&highlighted(first),"Restart failed to restore source focus");
    SetFocus(nullptr);
    for(const auto mode:{SimulationViewMode::table,SimulationViewMode::fragment,SimulationViewMode::variables}){
        spec.view=mode;SimulationView single(host,spec,"es");resize(single,940);
        const auto child=[&](int id){return GetDlgItem(single.window(),id);};
        if(mode==SimulationViewMode::table){
            check(text(single,1003)=="Consola acumulada"&&text(single,1011)=="2:"&&
                !child(133)&&!child(next_id),"A standalone table lost its column, exact output or independence");
            RECT first_cell{},second_cell{};GetWindowRect(child(1004),&first_cell);GetWindowRect(child(1005),&second_cell);
            check(second_cell.left>first_cell.left&&second_cell.top==first_cell.top,"A wide table did not align its columns");
            single.set_text_scale(150);resize(single,260);
            GetWindowRect(child(1004),&first_cell);GetWindowRect(child(1005),&second_cell);
            check(second_cell.left==first_cell.left&&second_cell.top>=first_cell.bottom&&
                text(single,1011).find("Consola acumulada · 2:")!=std::string::npos&&
                rich_edit_scale(child(1011))==150,"A narrow table clipped its cells or lost column labels at reading scale");
        }else{
            click(single,next_id);
            check(!child(output_id)&&((mode==SimulationViewMode::variables)==(child(variables_id)!=nullptr))&&
                ((mode==SimulationViewMode::fragment)==(child(133)!=nullptr)),"An independent resource mounted another type of panel");
        }
    }
    execution.code.clear();execution.fragments.clear();
    for(auto& step:execution.steps)step.fragment.clear();
    for(const auto mode:{SimulationViewMode::table,SimulationViewMode::variables}){
        spec.view=mode;SimulationView cases(host,spec,"es");resize(cases,760);
        if(mode==SimulationViewMode::table){
            check(text(cases,1000)=="Caso"&&text(cases,1004)==execution.steps.front().explanation,
                "Comparison cases without source lost their names");
        }else{
            click(cases,next_id);
            check(!GetDlgItem(cases.window(),133)&&text(cases,explanation_id)==execution.steps.back().explanation,
                "A standalone variable comparison requires unrelated source");
        }
    }
}
}

int main(int argc,char** argv)try {
    const bool card_only=argc>=2&&std::string_view(argv[1])=="--step-card";
    check(argc<=2||(card_only&&argc==3),"Expected a capture directory, --step-card [directory], --execution-trace or --blank-label");
    const bool blank_only=argc==2&&std::string_view(argv[1])=="--blank-label";
    const bool execution_only=argc==2&&std::string_view(argv[1])=="--execution-trace";
    const auto initialized=OleInitialize(nullptr);check(SUCCEEDED(initialized),"Cannot initialize native simulation accessibility");
    INITCOMMONCONTROLSEX common{sizeof(common),ICC_STANDARD_CLASSES};check(InitCommonControlsEx(&common),"Cannot initialize native controls");
    reader_theme::prepare_fonts();
    Window host{CreateWindowExW(WS_EX_CONTROLPARENT|WS_EX_NOACTIVATE,L"STATIC",L"Isolated simulation QA",WS_OVERLAPPEDWINDOW,
        0,0,1200,900,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr)};check(host.value,"Cannot create hidden simulation QA host");
    const auto captures=card_only&&argc==3?std::filesystem::path(wide(argv[2])):
        argc==2&&!blank_only&&!execution_only&&!card_only?std::filesystem::path(wide(argv[1])):std::filesystem::path{};
    failure_captures=captures;
    int failures=0;
    const auto run=[&](const char* label,const auto& scenario){
        try{scenario();std::cout<<"PASS simulation scenario: "<<label<<'\n';}
        catch(const std::exception& error){++failures;std::cerr<<"FAIL simulation scenario "<<label<<": "<<error.what()<<'\n';}
        catch(...){++failures;std::cerr<<"FAIL simulation scenario "<<label<<": unknown native failure\n";}
        pump(host.value);
    };
    if(card_only){
        run("execution_step_card",[&]{execution_step_card(host.value,captures);});
        run("wrapped_step_card_code",[&]{wrapped_step_card_code(host.value);});
        run("compact_accumulator_step_cards",[&]{compact_accumulator_step_cards(host.value);});return failures?1:0;
    }
    if(execution_only){
        run("execution_trace_presentation",[&]{execution_trace_presentation(host.value);});
        run("compact_reading_tables",[&]{compact_reading_tables(host.value);});
        run("compact_accumulator_step_cards",[&]{compact_accumulator_step_cards(host.value);});
        return failures?1:0;
    }
    if(blank_only) {
        run("explicit_blank_label_button_prepares_but_does_not_apply",[&]{
            explicit_blank_label_button_prepares_but_does_not_apply(host.value);});
        run("empty_text_values",[&]{empty_text_values(host.value,captures);});
        if(failures)return 1;
        std::cout<<"PASS native simulation: real Win32 empty-label insertion and existing empty-value interactions\n";
        return 0;
    }
    run("native_text_control_contract",[&]{native_text_control_contract(host.value);});
    run("execution_trace_presentation",[&]{execution_trace_presentation(host.value);});
    run("compact_reading_tables",[&]{compact_reading_tables(host.value);});
    run("execution_step_card",[&]{execution_step_card(host.value,captures);});
    run("wrapped_step_card_code",[&]{wrapped_step_card_code(host.value);});
    run("compact_accumulator_step_cards",[&]{compact_accumulator_step_cards(host.value);});
    run("current_frequency_decision",[&]{current_frequency_decision(host.value,captures);});
    run("layout_reflow_cancels_pending_histogram_and_array_click",[&]{layout_reflow_cancels_pending_histogram_and_array_click(host.value);});
    run("intervening_interaction_cancels_pending_mouse_press",[&]{intervening_interaction_cancels_pending_mouse_press(host.value);});
    run("reentrant_reader_gesture_does_not_override_newer_selection",[&]{reentrant_reader_gesture_does_not_override_newer_selection(host.value);});
    run("cancelled_passive_gesture_cannot_finish_click",[&]{cancelled_passive_gesture_cannot_finish_click(host.value);});
    run("passive_gesture_exceptions_are_isolated",[&]{passive_gesture_exceptions_are_isolated(host.value);});
    run("histogram_card_navigation",[&]{histogram_card_navigation(host.value);});
    run("progressive_frequency_bars",[&]{progressive_frequency_bars(host.value,captures);});
    run("histogram_follows_new_groups_only_at_end",[&]{histogram_follows_new_groups_only_at_end(host.value);});
    run("histogram_reflow_retains_visible_group",[&]{histogram_reflow_retains_visible_group(host.value);});
    run("histogram_first_overflow_does_not_jump_to_last_group",[&]{histogram_first_overflow_does_not_jump_to_last_group(host.value);});
    run("explicit_decision_jumps_reveal_histogram_bar",[&]{explicit_decision_jumps_reveal_histogram_bar(host.value);});
    run("candidate_filter_rejects_native_and_observer_failures",[&]{candidate_filter_rejects_native_and_observer_failures(host.value);});
    run("candidate_frequency_filter",[&]{candidate_frequency_filter(host.value);});
    run("neighboring_values_explain_group_boundaries",[&]{neighboring_values_explain_group_boundaries(host.value);});
    run("calculated_step_changes",[&]{calculated_step_changes(host.value);});
    run("completed_scenario_comparison",[&]{completed_scenario_comparison(host.value);});
    run("decision_navigation",[&]{decision_navigation(host.value);});
    run("navigation",[&]{navigation(host.value,captures);});
    run("walkthrough_processed_progress",[&]{walkthrough_processed_progress(host.value,captures);});
    run("counted_cell_emphasis",[&]{counted_cell_emphasis(host.value,captures);});
    run("walkthrough_cell_selection",[&]{walkthrough_cell_selection(host.value);});
    run("counted_source_origin_explanation",[&]{counted_source_origin_explanation(host.value);});
    run("array_count_caption_uses_correct_number",[&]{array_count_caption_uses_correct_number(host.value);});
    run("processed_remaining_progress_in_reader",[&]{processed_remaining_progress_in_reader(host.value);});
    run("original_order_comparison",[&]{original_order_comparison(host.value);});
    run("original_order_reading_session",[&]{original_order_reading_session(host.value);});
    run("static_simulation_text_is_not_restreamed",[&]{static_simulation_text_is_not_restreamed(host.value);});
    run("repeated_step_explanation_preserves_native_reading",[&]{repeated_step_explanation_preserves_native_reading(host.value);});
    run("editable_data",[&]{editable_data(host.value,captures);});
    run("step_navigation_rolls_back_native_presentation_failure",[&]{step_navigation_rolls_back_native_presentation_failure(host.value);});
    run("silent_richedit_stdout_stream_cannot_commit_step",[&]{silent_richedit_stdout_stream_cannot_commit_step(host.value);});
    run("calculated_stdout_accepts_crlf_template",[&]{calculated_stdout_accepts_crlf_template(host.value);});
    run("silent_richedit_explanation_stream_cannot_commit_step",[&]{silent_richedit_explanation_stream_cannot_commit_step(host.value);});
    run("reentrant_navigation_keeps_newer_native_error",[&]{reentrant_navigation_keeps_newer_native_error(host.value);});
    run("navigation_callback_failure_keeps_committed_steps",[&]{navigation_callback_failure_keeps_committed_steps(host.value);});
    run("reentrant_success_survives_outer_observer_exception",[&]{reentrant_success_survives_outer_observer_exception(host.value);});
    run("navigation_retry_preserves_previous_invalid_draft",[&]{navigation_retry_preserves_previous_invalid_draft(host.value);});
    run("repeated_invalid_draft_diagnostic_preserves_reading",[&]{repeated_invalid_draft_diagnostic_preserves_reading(host.value);});
    run("rejected_apply_preserves_diagnostic_when_richedit_rejects_feedback",[&]{rejected_apply_preserves_diagnostic_when_richedit_rejects_feedback(host.value);});
    run("rejected_apply_observer_cannot_hide_input_diagnostic",[&]{rejected_apply_observer_cannot_hide_input_diagnostic(host.value);});
    run("reentrant_invalid_input_outweighs_observer_failure",[&]{reentrant_invalid_input_outweighs_observer_failure(host.value);});
    run("applied_data_survive_observer_exception",[&]{applied_data_survive_observer_exception(host.value);});
    run("scenario_observer_reentry_keeps_committed_data",[&]{scenario_observer_reentry_keeps_committed_data(host.value);});
    run("applying_valid_data_is_atomic_after_native_failure",[&]{applying_valid_data_is_atomic_after_native_failure(host.value);});
    run("applying_rejection_survives_repeated_native_presentation_failure",[&]{applying_rejection_survives_repeated_native_presentation_failure(host.value);});
    run("scenario_change_is_atomic_after_native_failure",[&]{scenario_change_is_atomic_after_native_failure(host.value);});
    run("scenario_rejection_survives_repeated_native_presentation_failure",[&]{scenario_rejection_survives_repeated_native_presentation_failure(host.value);});
    run("rejected_scenario_notification_keeps_newer_navigation",[&]{rejected_scenario_notification_keeps_newer_navigation(host.value);});
    run("scenario_change_keeps_origin_error_when_editor_rollback_fails",[&]{scenario_change_keeps_origin_error_when_editor_rollback_fails(host.value);});
    run("scenario_change_keeps_origin_error_when_rollback_is_silent",[&]{scenario_change_keeps_origin_error_when_editor_rollback_fails(host.value,true);});
    run("scenario_change_reports_unrecoverable_draft",[&]{scenario_change_reports_unrecoverable_draft(host.value);});
    run("scenario_change_rejects_silent_editor_stream",[&]{scenario_change_rejects_silent_editor_stream(host.value);});
    run("modes",[&]{modes(host.value,captures);});
    run("text_and_independent_views",[&]{text_and_independent_views(host.value,captures);});
    run("input_format_conversion_rejects_native_failures",[&]{input_format_conversion_rejects_native_failures(host.value);});
    run("input_format_rejection_survives_repeated_richedit_failure",[&]{input_format_rejection_survives_repeated_richedit_failure(host.value);});
    run("input_format_callback_failure_keeps_converted_draft",[&]{input_format_callback_failure_keeps_converted_draft(host.value);});
    run("input_format_conversion_reports_unrecoverable_draft",[&]{input_format_conversion_reports_unrecoverable_draft(host.value);});
    run("empty_text_values",[&]{empty_text_values(host.value,captures);});
    run("explicit_blank_label_button_prepares_but_does_not_apply",[&]{
        explicit_blank_label_button_prepares_but_does_not_apply(host.value);});
    run("interactive_simulation_feedback_narration_ids",[&]{interactive_simulation_feedback_narration_ids(host.value);});
    run("editable_input_keyboard_focus",[&]{editable_input_keyboard_focus(host.value);});
    run("scale_limits_and_local_control_wheel",[&]{scale_limits_and_local_control_wheel(host.value);});
    run("late_reader_zoom_update_failure_restores_native_scale",[&]{late_reader_zoom_update_failure_restores_native_scale(host.value);});
    run("input_wheel_session_boundaries",[&]{input_wheel_session_boundaries(host.value);});
    run("reader_scale_wheel_session_boundaries",[&]{reader_scale_wheel_session_boundaries(host.value);});
    run("dpi_rebase_preserves_local_editor_zoom",[&]{dpi_rebase_preserves_local_editor_zoom(host.value);});
    run("parent_width_changes",[&]{parent_width_changes(host.value);});
    run("long_labels_and_literal_values",[&]{long_labels_and_literal_values(host.value,captures);});
    run("wheel_edges_resume_reader",[&]{wheel_edges_resume_reader(host.value);});
    run("histogram_wheel_fraction_step_sessions",[&]{histogram_wheel_fraction_step_sessions(host.value);});
    run("accumulated_output_scroll_follows_new_groups",[&]{accumulated_output_scroll_follows_new_groups(host.value);});
    run("output_scenario_reading_isolated",[&]{output_scenario_reading_isolated(host.value);});
    run("output_applied_data_reading_isolated",[&]{output_applied_data_reading_isolated(host.value);});
    run("output_zoom_preserves_reading_anchor",[&]{output_zoom_preserves_reading_anchor(host.value);});
    run("wrapped_output_reflow_keeps_text_visible",[&]{wrapped_output_reflow_keeps_text_visible(host.value);});
    run("scrollable_text_keyboard",[&]{scrollable_text_keyboard(host.value,captures);});
    check(!IsWindowVisible(host.value)&&GetAncestor(GetForegroundWindow(),GA_ROOT)!=host.value,"Simulation QA activated the desktop");
    if(failures){std::cerr<<"FAIL native simulation view: "<<failures<<" independent scenario(s) failed\n";return 1;}
    std::cout<<"PASS native simulation view: actual buttons, keyboard, exact replay, editable/scenario data, groups, candidates, summary, current narration and responsive controls\n";
    return 0;
}catch(const std::exception& error){std::cerr<<"FAIL native simulation view: "<<error.what()<<'\n';return 1;}
