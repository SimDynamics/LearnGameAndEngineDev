#include "presentation/windows/window_activation_focus.hpp"
#include <stdexcept>
#include <iostream>
#include <string>

namespace {
using lgaed::presentation::WindowActivationFocus;
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
struct Host {
    WindowActivationFocus focus;
    HWND window=nullptr,surface=nullptr;
    static LRESULT CALLBACK proc(HWND window,UINT message,WPARAM wp,LPARAM lp){
        auto* self=reinterpret_cast<Host*>(GetWindowLongPtrW(window,GWLP_USERDATA));
        if(message==WM_NCCREATE){
            self=static_cast<Host*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
            SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));
        }
        if(self){
            if(message==WM_ACTIVATE)return self->focus.activate(window,wp,lp,self->surface);
            if(message==WM_ACTIVATEAPP&&!wp)self->focus.remember(window);
        }
        return DefWindowProcW(window,message,wp,lp);
    }
    explicit Host(const wchar_t* name){
        window=CreateWindowExW(WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,name,L"Focus QA",
            WS_OVERLAPPEDWINDOW,-30000,-30000,400,250,nullptr,nullptr,GetModuleHandleW(nullptr),this);
        check(window,"Cannot create the off-screen QA activation root");
        ShowWindow(window,SW_SHOWNOACTIVATE);
    }
    ~Host(){if(window&&IsWindow(window))DestroyWindow(window);}
};
HWND child(HWND parent,const wchar_t* kind,const wchar_t* text,DWORD extra=0){
    const auto result=CreateWindowExW(0,kind,text,WS_CHILD|WS_VISIBLE|WS_TABSTOP|extra,
        0,0,220,80,parent,nullptr,GetModuleHandleW(nullptr),nullptr);
    check(result,"Cannot create the native QA focus control");return result;
}
std::wstring value(HWND control){
    std::wstring text(static_cast<std::size_t>(GetWindowTextLengthW(control))+1,L'\0');
    const auto n=GetWindowTextW(control,text.data(),static_cast<int>(text.size()));
    text.resize(static_cast<std::size_t>(n));return text;
}
void range(HWND control,LONG first,LONG last){
    DWORD a=0,b=0;SendMessageW(control,EM_GETSEL,reinterpret_cast<WPARAM>(&a),reinterpret_cast<LPARAM>(&b));
    check(a==static_cast<DWORD>(first)&&b==static_cast<DWORD>(last),"Caret/selection changed on activation");
}
void activate(HWND window){SetActiveWindow(window);check(GetActiveWindow()==window,"Cannot activate own QA window");}
LRESULT CALLBACK select_all_proc(HWND item,UINT message,WPARAM wp,LPARAM lp,UINT_PTR token,DWORD_PTR){
    const auto result=DefSubclassProc(item,message,wp,lp);
    if(message==WM_SETFOCUS)SendMessageW(item,EM_SETSEL,0,-1);
    if(message==WM_NCDESTROY)RemoveWindowSubclass(item,select_all_proc,token);
    return result;
}
void run(){
    constexpr wchar_t name[]=L"LGAED.ActivationFocus.QA";
    WNDCLASSW cls{};cls.lpfnWndProc=Host::proc;cls.hInstance=GetModuleHandleW(nullptr);cls.lpszClassName=name;
    check(RegisterClassW(&cls)!=0,"Cannot register the native QA window");
    Host app(name),other(name);
    const auto page=child(app.window,L"STATIC",L"");
    const auto alternate=child(app.window,L"STATIC",L"");
    app.surface=page;
    const auto edit=child(page,L"EDIT",L"abcdef",ES_MULTILINE);
    const auto rich=child(page,MSFTEDIT_CLASS,L"0123456789",ES_MULTILINE);
    const auto fresh=child(alternate,L"EDIT",L"otro");
    activate(app.window);
    SetFocus(edit);check(GetFocus()==edit,"Cannot focus the native edit");
    SendMessageW(edit,EM_SETSEL,2,4);
    activate(other.window);activate(app.window);
    check(GetFocus()==edit,"Returning to the application lost the original editor focus");
    range(edit,2,4);SendMessageW(GetFocus(),WM_CHAR,L'X',1);
    check(value(edit)==L"abXef","Typing after reactivation did not reach the original selected text");
    range(edit,3,3);

    SetFocus(rich);CHARRANGE selection{4,4};
    SendMessageW(rich,EM_EXSETSEL,0,reinterpret_cast<LPARAM>(&selection));
    for(int i=0;i<12;++i){
        activate(other.window);activate(app.window);
        check(GetFocus()==rich,"Repeated activation lost the nested RichEdit focus");
        CHARRANGE current{};SendMessageW(rich,EM_EXGETSEL,0,reinterpret_cast<LPARAM>(&current));
        check(current.cpMin==4&&current.cpMax==4,"Repeated activation moved the RichEdit caret");
    }
    SendMessageW(GetFocus(),WM_CHAR,L'x',1);
    check(value(rich)==L"0123x456789","The RichEdit lost the first keystroke after reactivation");

    SetFocus(edit);check(SetWindowSubclass(edit,select_all_proc,1,0)!=FALSE,"Cannot install the settings-like focus callback");
    SendMessageW(edit,EM_SETSEL,1,3);
    activate(other.window);activate(app.window);
    check(GetFocus()==edit,"The focus callback stole the saved editor");
    range(edit,1,3);

    // Cross-app activation may clear focus before the top-level WA_INACTIVE.
    SendMessageW(app.window,WM_ACTIVATEAPP,FALSE,0);
    SetFocus(nullptr);
    activate(other.window);activate(app.window);
    check(GetFocus()==edit,"The empty second deactivation lost the saved child");
    range(edit,1,3);

    // A new input selected by the user's click or navigation takes priority.
    SetFocus(rich);activate(other.window);activate(app.window);
    SetFocus(edit);SendMessageW(edit,EM_SETSEL,0,0);SendMessageW(GetFocus(),WM_CHAR,L'!',1);
    check(GetFocus()==edit&&value(edit)==L"!abXef","Explicit focus after reactivation was overwritten");

    // Never restore controls on a hidden, disabled, superseded or destroyed page.
    SetFocus(edit);activate(other.window);app.surface=alternate;
    activate(app.window);check(GetFocus()!=edit,"Reactivation targeted a superseded surface");
    SetFocus(fresh);activate(other.window);EnableWindow(alternate,FALSE);
    activate(app.window);check(GetFocus()!=fresh,"Reactivation targeted a disabled ancestor");
    EnableWindow(alternate,TRUE);
    SetFocus(fresh);activate(other.window);ShowWindow(alternate,SW_HIDE);
    activate(app.window);check(GetFocus()!=fresh,"Reactivation targeted a hidden ancestor");
    ShowWindow(alternate,SW_SHOWNA);
    SetFocus(fresh);activate(other.window);DestroyWindow(fresh);
    const auto replacement=child(alternate,L"EDIT",L"reemplazo");
    activate(app.window);check(GetFocus()!=replacement,"A destroyed editor's focus reference was reused");

    SetFocus(replacement);activate(other.window);activate(app.window);
    check(GetFocus()==replacement,"Restoring focus stopped working after a page rebuild");
    std::cout<<"PASS native activation: Edit/RichEdit caret and selection, first typed key, repeated and early focus loss, explicit new focus, hidden/disabled/superseded/destroyed controls\n";
}
}
int main(){
    INITCOMMONCONTROLSEX common{sizeof(common),ICC_STANDARD_CLASSES};InitCommonControlsEx(&common);
    const auto rich=LoadLibraryW(L"Msftedit.dll");if(!rich)return 2;
    int result=0;
    try{run();}catch(const std::exception& error){std::cerr<<"FAIL activation focus: "<<error.what()<<'\n';result=1;}
    FreeLibrary(rich);return result;
}
