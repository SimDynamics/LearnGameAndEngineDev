#pragma once
#include <windows.h>
#include <commctrl.h>
#include <richedit.h>
#include <cwchar>
#include <optional>

namespace lgaed::presentation {

// DefWindowProc gives a reactivated Win32 top-level window the focus itself.
// Remember the live child before this handover and return the keyboard to it
// only if it still belongs to the currently presented surface.
class WindowActivationFocus {
public:
    WindowActivationFocus()=default;
    ~WindowActivationFocus(){forget();}
    WindowActivationFocus(const WindowActivationFocus&)=delete;
    WindowActivationFocus& operator=(const WindowActivationFocus&)=delete;

    void remember(HWND root) noexcept {
        const auto target=GetFocus();
        // WM_ACTIVATEAPP and WM_ACTIVATE can arrive on either side of the
        // focus-loss notification. A second, empty snapshot must not erase
        // the earlier valid child.
        if(!eligible(root,root,target)||target==saved_)return;
        forget();
        if(SetWindowSubclass(target,watch,id(),reinterpret_cast<DWORD_PTR>(this)))saved_=target;
    }

    LRESULT activate(HWND root,WPARAM wp,LPARAM lp,HWND surface) noexcept {
        if(LOWORD(wp)==WA_INACTIVE) {
            remember(root);
            return DefWindowProcW(root,WM_ACTIVATE,wp,lp);
        }
        // Let the normal non-client activation/Win32 focus transition happen
        // first; restoring before DefWindowProc would lose the child again.
        const auto result=DefWindowProcW(root,WM_ACTIVATE,wp,lp);
        if(!HIWORD(wp))restore(root,surface?surface:root);
        return result;
    }

private:
    struct Selection { bool rich=false; LONG first=0,last=0; };
    HWND saved_=nullptr;

    UINT_PTR id()const noexcept{return reinterpret_cast<UINT_PTR>(this);}
    void forget() noexcept {
        const auto target=saved_;saved_=nullptr;
        if(target&&IsWindow(target))RemoveWindowSubclass(target,watch,id());
    }
    static LRESULT CALLBACK watch(HWND window,UINT message,WPARAM wp,LPARAM lp,UINT_PTR token,DWORD_PTR ref){
        if(message==WM_NCDESTROY){
            auto* self=reinterpret_cast<WindowActivationFocus*>(ref);
            if(self->saved_==window)self->saved_=nullptr;
            RemoveWindowSubclass(window,watch,token);
        }
        return DefSubclassProc(window,message,wp,lp);
    }
    static bool eligible(HWND root,HWND surface,HWND target)noexcept{
        if(!target||target==root||!IsWindow(target)||!IsChild(root,target)||
           !IsWindow(surface)||(target!=surface&&!IsChild(surface,target))||!IsWindowVisible(target))return false;
        for(auto ancestor=target;ancestor;ancestor=GetParent(ancestor)){
            if(!IsWindowEnabled(ancestor))return false;
            if(ancestor==root)return true;
        }
        return false;
    }
    static std::optional<Selection> selection(HWND target)noexcept{
        wchar_t kind[64]{};
        if(!GetClassNameW(target,kind,64))return {};
        if(_wcsnicmp(kind,L"RichEdit",8)==0){
            CHARRANGE range{};SendMessageW(target,EM_EXGETSEL,0,reinterpret_cast<LPARAM>(&range));
            return Selection{true,range.cpMin,range.cpMax};
        }
        if(lstrcmpiW(kind,L"Edit")==0){
            DWORD first=0,last=0;SendMessageW(target,EM_GETSEL,reinterpret_cast<WPARAM>(&first),reinterpret_cast<LPARAM>(&last));
            return Selection{false,static_cast<LONG>(first),static_cast<LONG>(last)};
        }
        return {};
    }
    static void retain_selection(HWND target,const Selection& before)noexcept{
        const auto after=selection(target);
        if(!after||after->rich!=before.rich||(after->first==before.first&&after->last==before.last))return;
        if(before.rich){
            CHARRANGE range{before.first,before.last};SendMessageW(target,EM_EXSETSEL,0,reinterpret_cast<LPARAM>(&range));
        }else SendMessageW(target,EM_SETSEL,static_cast<WPARAM>(before.first),static_cast<LPARAM>(before.last));
    }
    void restore(HWND root,HWND surface)noexcept{
        // No activation, foreground forcing, deferred timer or refocus while
        // minimized: a later explicit click/navigation always wins.
        if(!saved_||GetActiveWindow()!=root||IsIconic(root))return;
        const auto target=saved_;
        const auto current=GetFocus();
        if(eligible(root,surface,target)&&
           (current==target||current==surface||!eligible(root,surface,current))){
            if(current!=target){
                const auto before=selection(target);
                SetFocus(target);
                // Some edit subclasses select all on WM_SETFOCUS. Keep the
                // latest selection at the handover, unless that control was
                // destroyed or deliberately redirected focus in its callback.
                if(before&&saved_==target&&GetFocus()==target)
                    retain_selection(target,*before);
            }
        }
        forget();
    }
};

} // namespace lgaed::presentation
