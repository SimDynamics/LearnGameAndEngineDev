#pragma once

#include "presentation/windows/reader_theme.hpp"
#include "presentation/windows/rich_text.hpp"
#include <richedit.h>

namespace lgaed::presentation::step_card {
struct Colors {
    COLORREF card,border,code,active,track,blue,green,yellow,violet,text,muted,terminal,primary,primary_ink;
    bool high_contrast;
};
inline Colors colors(HWND host) {
    const auto theme=reader_theme::palette(host);
    if(theme.high_contrast){
        const auto bg=GetSysColor(COLOR_WINDOW),ink=GetSysColor(COLOR_WINDOWTEXT);
        const auto selected=GetSysColor(COLOR_HIGHLIGHT),on_selected=GetSysColor(COLOR_HIGHLIGHTTEXT);
        return {bg,ink,bg,selected,bg,ink,ink,ink,ink,ink,ink,bg,selected,on_selected,true};
    }
    return {RGB(52,52,52),RGB(74,74,74),RGB(23,25,30),RGB(49,75,56),RGB(22,22,22),
        RGB(105,169,255),RGB(127,234,168),RGB(255,200,97),RGB(203,157,252),RGB(243,243,243),
        RGB(198,198,198),RGB(16,21,19),RGB(248,248,248),RGB(39,39,39),false};
}
inline void rounded(HDC dc,RECT box,int radius,COLORREF fill,COLORREF stroke) {
    if(box.right<=box.left||box.bottom<=box.top)return;
    const auto brush=SelectObject(dc,GetStockObject(DC_BRUSH)),pen=SelectObject(dc,GetStockObject(DC_PEN));
    SetDCBrushColor(dc,fill);SetDCPenColor(dc,stroke);
    RoundRect(dc,box.left,box.top,box.right,box.bottom,radius*2,radius*2);
    SelectObject(dc,pen);SelectObject(dc,brush);
}
inline HFONT condition_font(HFONT base) {
    LOGFONTW face{};if(!GetObjectW(base,sizeof(face),&face))return nullptr;
    face.lfWeight=FW_BOLD;wcscpy_s(face.lfFaceName,L"Consolas");
    return CreateFontIndirectW(&face);
}
inline void text_style(HWND field,CHARRANGE range,COLORREF ink,LONG twips=0,bool bold=false) {
    CHARRANGE old{};SendMessageW(field,EM_EXGETSEL,0,reinterpret_cast<LPARAM>(&old));
    SendMessageW(field,EM_EXSETSEL,0,reinterpret_cast<LPARAM>(&range));
    CHARFORMAT2W style{};style.cbSize=sizeof(style);style.dwMask=CFM_COLOR|CFM_BOLD;
    style.crTextColor=ink;style.dwEffects=bold?CFE_BOLD:0;
    if(twips){style.dwMask|=CFM_SIZE;style.yHeight=twips;}
    SendMessageW(field,EM_SETCHARFORMAT,SCF_SELECTION,reinterpret_cast<LPARAM>(&style));
    SendMessageW(field,EM_EXSETSEL,0,reinterpret_cast<LPARAM>(&old));
}
inline void pressable(const DRAWITEMSTRUCT& item,HFONT font,int previous,int next) {
    const auto c=colors(item.hwndItem);
    const bool enabled=IsWindowEnabled(item.hwndItem)!=FALSE;
    const bool advance=static_cast<int>(item.CtlID)==next;
    auto fill=advance&&enabled?c.primary:c.card,ink=advance&&enabled?c.primary_ink:c.text;
    auto border=advance&&enabled?c.primary:c.border;
    if(!enabled){
        fill=c.high_contrast?c.card:(advance?RGB(64,64,64):c.card);
        ink=c.high_contrast?GetSysColor(COLOR_GRAYTEXT):RGB(163,163,163);
    }else if(item.itemState&ODS_SELECTED)fill=c.high_contrast?fill:(advance?RGB(216,216,216):RGB(68,68,68));
    auto dc=item.hDC;const auto held=SaveDC(dc);
    SetDCBrushColor(dc,c.card);FillRect(dc,&item.rcItem,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    rounded(dc,item.rcItem,(item.rcItem.bottom-item.rcItem.top)/2,fill,border);
    wchar_t label[64]{};GetWindowTextW(item.hwndItem,label,64);
    std::wstring caption=advance?std::wstring(label)+L"  ›":
        static_cast<int>(item.CtlID)==previous?std::wstring(L"‹  ")+label:std::wstring(L"↶  ")+label;
    SelectObject(dc,font);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,ink);
    auto bounds=item.rcItem;DrawTextW(dc,caption.c_str(),-1,&bounds,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
    if((item.itemState&ODS_FOCUS)&&reader_theme::keyboard_focus_visible(item.hwndItem))
        reader_theme::paint_keyboard_focus(item.hwndItem,dc,bounds,ink);
    RestoreDC(dc,held);
}
} // namespace lgaed::presentation::step_card
