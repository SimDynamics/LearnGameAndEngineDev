#include "presentation/windows/execution_visual_view.hpp"
#include "presentation/windows/reader_theme.hpp"
#include "presentation/windows/rich_text.hpp"
#include "presentation/windows/simulation_step_card_style.hpp"

#include <algorithm>
#include <array>
#include <commctrl.h>
#include <richedit.h>
#include <stdexcept>
#include <utility>

namespace lgaed::presentation {
namespace {
using curriculum::SimulationViewMode;
enum class Ink { plain,muted,init,condition,body,update,exit,good,bad };
enum class Surface { canvas,table,tile,outside,console };

Ink role_ink(const std::string& role) {
    if(role=="init") return Ink::init;
    if(role=="condition") return Ink::condition;
    if(role=="body") return Ink::body;
    if(role=="update") return Ink::update;
    if(role=="exit") return Ink::exit;
    return Ink::plain;
}
COLORREF ink(Ink tone,const step_card::Colors& c) {
    if(c.high_contrast)return c.text;
    switch(tone){
        case Ink::muted:return c.muted;
        case Ink::init:return c.blue;
        case Ink::condition:return c.yellow;
        case Ink::bad:return RGB(255,113,111);
        case Ink::update:case Ink::exit:return c.violet;
        case Ink::body:case Ink::good:return c.green;
        default:return c.text;
    }
}
COLORREF surface(Surface layer,const step_card::Colors& c) {
    if(c.high_contrast)return c.card;
    switch(layer){
        case Surface::table:return c.card;
        case Surface::tile:return RGB(26,37,32);
        case Surface::outside:return RGB(39,34,47);
        case Surface::console:return c.terminal;
        default:return RGB(24,24,24);
    }
}
COLORREF tint(COLORREF base,COLORREF hue) {
    return RGB((GetRValue(base)*6+GetRValue(hue))/7,(GetGValue(base)*6+GetGValue(hue))/7,
        (GetBValue(base)*6+GetBValue(hue))/7);
}
struct OwnedWindow {
    HWND hwnd{};
    ~OwnedWindow(){if(IsWindow(hwnd))DestroyWindow(hwnd);}
};
struct TextCell {
    HWND hwnd{};
    std::string key,text;
    Ink color=Ink::plain;
    Surface fill=Surface::canvas;
    bool mono=false,bold=false,center=false;
    int size=curricular_body_sp;
    bool chip=false;
};
struct CodeRun {std::size_t cell;bool chip;};
struct ChipBox {RECT bounds;Ink tone;};
struct HeadingAnnotation {std::size_t label,description;Ink color;};
struct OutputTile {std::size_t value,label;Surface fill;};
struct Decoration {RECT bounds;Surface fill;bool frame=false;};
struct Arrow {int x,y;Ink color;};
}

bool is_execution_visual(SimulationViewMode mode) {
    return mode==SimulationViewMode::annotatedHeader||mode==SimulationViewMode::iterationTable||
        mode==SimulationViewMode::outputTiles;
}

struct ExecutionVisualView::Impl {
    const curriculum::SimulationExecution& execution;
    SimulationViewMode mode;
    SimulationCallbacks callbacks;
    std::vector<TextCell> cells;
    std::vector<HeadingAnnotation> annotations;
    // The condition and its truth value have separate, visible native text.
    std::vector<std::array<std::size_t,5>> rows;
    std::array<std::size_t,4> headers{};
    std::vector<OutputTile> tiles;
    HWND source_group{};
    std::vector<CodeRun> code_runs;
    std::vector<ChipBox> chip_boxes;
    std::size_t console_label{},console_value{};
    std::vector<Decoration> panels;
    std::vector<RECT> separators;
    std::vector<Arrow> arrows;
    HWND measuring{};
    int measured=0,scale=100,last_width=0,last_height=0;
    UINT last_dpi=0;
    bool high_contrast=false;
    // Destroy native windows while callbacks, text inventories and paint state are alive.
    OwnedWindow host;
    Impl(HWND parent,const curriculum::SimulationSpec& spec,SimulationCallbacks hooks)
        :execution(spec.execution.value()),mode(spec.view),callbacks(std::move(hooks)) {
        host.hwnd=CreateWindowExW(0,L"STATIC",L"",WS_CHILD|WS_VISIBLE|WS_CLIPCHILDREN|SS_NOTIFY,
            0,0,1,1,parent,nullptr,GetModuleHandleW(nullptr),nullptr);
        if(!host.hwnd||!SetWindowSubclass(host.hwnd,procedure,1,reinterpret_cast<DWORD_PTR>(this)))
            throw std::runtime_error("No se pudo crear el recurso visual.");
        high_contrast=reader_theme::palette(parent).high_contrast;
        if(mode==SimulationViewMode::annotatedHeader)build_header();
        else if(mode==SimulationViewMode::iterationTable)build_table();
        else build_output();
    }
    int sp(int value) const {
        return std::max(1,MulDiv(value*scale,static_cast<int>(GetDpiForWindow(host.hwnd)),96*100));
    }
    std::size_t add(std::string key,std::string text,Ink tone,Surface fill,
                    bool mono=false,bool bold=false,bool center=false,int size=curricular_body_sp,
                    HWND parent=nullptr,bool chip=false) {
        const auto index=cells.size();
        HWND child=CreateWindowExW(0,MSFTEDIT_CLASS,L"",WS_CHILD|WS_VISIBLE|ES_READONLY|ES_MULTILINE|
            ES_NOHIDESEL|(center?ES_CENTER:ES_LEFT),0,0,1,1,parent?parent:host.hwnd,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(4000+index)),GetModuleHandleW(nullptr),nullptr);
        if(!child||!SetWindowSubclass(child,procedure,1,reinterpret_cast<DWORD_PTR>(this)))
            throw std::runtime_error("No se pudo crear el texto del recurso visual.");
        SendMessageW(child,EM_SETEVENTMASK,0,ENM_REQUESTRESIZE);
        SendMessageW(child,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,0);
        cells.push_back({child,std::move(key),std::move(text),tone,fill,mono,bold,center,size,chip});
        if(source_group&&parent==source_group)reader_theme::apply(child,reader_theme::Surface::compiler_editor);
        set_edit_text(child,cells[index].text);
        set_rich_text_paragraph_layout(child,center);
        style(cells[index]);
        return index;
    }
    void style(const TextCell& cell) const {
        const auto c=step_card::colors(host.hwnd);
        const auto base=surface(cell.fill,c);
        const auto bg=cell.chip&&!c.high_contrast?tint(base,ink(cell.color,c)):base;
        SendMessageW(cell.hwnd,EM_SETBKGNDCOLOR,0,bg);
        CHARFORMAT2W f{};f.cbSize=sizeof(f);f.dwMask=CFM_COLOR|CFM_FACE|CFM_SIZE|CFM_BOLD|CFM_BACKCOLOR;
        f.dwEffects=cell.bold?CFE_BOLD:0;
        f.crTextColor=ink(cell.color,c);f.crBackColor=bg;f.yHeight=cell.size*15;
        wcscpy_s(f.szFaceName,cell.mono?reader_theme::code_font_face():L"Segoe UI");
        SendMessageW(cell.hwnd,EM_SETCHARFORMAT,SCF_ALL,reinterpret_cast<LPARAM>(&f));
        if(!set_rich_text_zoom(cell.hwnd,scale))throw std::runtime_error("Escala de texto inválida.");
    }
    void style_header_code() const {
        if(code_runs.empty()||reader_theme::palette(host.hwnd).high_contrast)return;
        const auto source=wide(execution.code);
        const auto syntax=cpp_syntax_ink(cells[code_runs.front().cell].hwnd,source);
        std::size_t first=0;
        for(const auto& run:code_runs){
            const auto& cell=cells[run.cell];
            const auto last=first+wide(cell.text).size();
            style_cpp_slice(cell.hwnd,syntax,first,last);
            first=last;
        }
    }
    void build_header(){
        // One accessible source line preserves its exact punctuation and narration
        // boundaries. Every visible token is actual selectable native text.
        source_group=CreateWindowExW(0,L"STATIC",wide(execution.code).c_str(),
            WS_CHILD|WS_VISIBLE|WS_CLIPCHILDREN|SS_NOTIFY,0,0,1,1,host.hwnd,nullptr,GetModuleHandleW(nullptr),nullptr);
        if(!source_group||!SetWindowSubclass(source_group,procedure,1,reinterpret_cast<DWORD_PTR>(this)))
            throw std::runtime_error("No se pudo crear el encabezado de código.");
        const auto run=[&](std::string text,Ink tone,bool chip){
            if(text.empty())return;
            const auto index=add({},std::move(text),tone,Surface::canvas,true,chip,false,curricular_body_sp,source_group,chip);
            code_runs.push_back({index,chip});
        };
        std::size_t previous=0;
        for(const auto& frag:execution.fragments){
            const auto start=curriculum::execution_fragment_offset(execution,frag);
            run(execution.code.substr(previous,start-previous),Ink::plain,false);
            run(frag.text,role_ink(frag.role),true);
            previous=start+frag.text.size();
        }
        run(execution.code.substr(previous),Ink::plain,false);
        style_header_code();
        for(const auto& frag:execution.fragments){
            const auto tone=role_ink(frag.role);
            const auto prefix="header/"+frag.id+"/";
            const auto label=add(prefix+"label",frag.label,tone,Surface::canvas,false,true,true);
            const auto desc=add(prefix+"description",frag.description,Ink::plain,Surface::canvas,false,false,true);
            annotations.push_back({label,desc,tone});
        }
    }
    void build_table(){
        const std::array<std::string,4> names{"Valor de "+execution.counter,"Condición","Escribe","Nuevo "+execution.counter};
        for(std::size_t j=0;j<names.size();++j)
            headers[j]=add("iterations/header/"+std::to_string(j),names[j],Ink::plain,Surface::table,false,true);
        for(const auto& row:curriculum::simulation_iterations(execution)){
            const auto base="iterations/"+std::to_string(rows.size())+"/";
            rows.push_back({add(base+"value",row.value,Ink::plain,Surface::table,true),
                add(base+"condition",row.condition.expression,Ink::plain,Surface::table,true),
                add(base+"result",row.condition.result?"true":"false",row.condition.result?Ink::good:Ink::bad,Surface::table,true),
                add(base+"written",row.written.empty()?"Nada":row.written,Ink::plain,Surface::table,!row.written.empty()),
                add(base+"next",row.next.value_or("Sin incremento"),Ink::plain,Surface::table,row.next.has_value())});
        }
    }
    void build_output(){
        for(const auto& part:curriculum::simulation_output_tiles(execution)){
            const auto bg=part.iteration?Surface::tile:Surface::outside;
            const auto base="tiles/"+std::to_string(tiles.size())+"/";
            const auto value=add(base+"output",part.text,part.iteration?Ink::good:Ink::exit,bg,true,true,true,30);
            const auto label=add(base+"label",part.iteration?"Vuelta "+std::to_string(part.iteration):"Fuera",
                Ink::muted,bg,false,false,true);
            tiles.push_back({value,label,bg});
        }
        console_label=add("tiles/console-label","Consola",Ink::muted,Surface::console);
        console_value=add("tiles/console",execution.steps.back().output,Ink::good,Surface::console,true,true,false,30);
    }
    static LRESULT CALLBACK procedure(HWND child,UINT message,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR data) noexcept {
        auto* self=reinterpret_cast<Impl*>(data);
        try {
            if(message==WM_NCDESTROY){RemoveWindowSubclass(child,procedure,1);return DefSubclassProc(child,message,wp,lp);}
            if(message==WM_MOUSEWHEEL)return SendMessageW(GetParent(self->host.hwnd),message,wp,lp);
            if(self->callbacks.passive_gesture&&(message==WM_LBUTTONDOWN||message==WM_LBUTTONUP||
                message==WM_LBUTTONDBLCLK||message==WM_MOUSEMOVE||message==WM_CAPTURECHANGED||message==WM_CANCELMODE)){
                if(auto reply=self->callbacks.passive_gesture(child,message,wp,lp))return *reply;
                if(!IsWindow(child))return 0;
            }
            if(child==self->host.hwnd||child==self->source_group){
                if(message==WM_NOTIFY&&lp){
                    const auto* notice=reinterpret_cast<const NMHDR*>(lp);
                    if(notice->code==EN_REQUESTRESIZE&&notice->hwndFrom==self->measuring){
                        const auto& rc=reinterpret_cast<const REQRESIZE*>(lp)->rc;
                        self->measured=rc.bottom-rc.top;return 0;
                    }
                }
                if(message==WM_ERASEBKGND)return 1;
                const auto draw=[&](HDC dc){if(child==self->source_group)self->paint_chips(dc);else self->paint(dc);};
                if(message==WM_PRINTCLIENT){draw(reinterpret_cast<HDC>(wp));return 0;}
                if(message==WM_PAINT){PAINTSTRUCT ps{};auto dc=BeginPaint(child,&ps);draw(dc);EndPaint(child,&ps);return 0;}
            }
        }catch(...){OutputDebugStringW(L"Error al mostrar el recurso visual de ejecución.\n");return 0;}
        return DefSubclassProc(child,message,wp,lp);
    }
    int height(std::size_t index,int width){
        auto child=cells.at(index).hwnd;measuring=child;measured=0;
        SetWindowPos(child,nullptr,0,0,std::max(1,width),sp(30),SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
        SendMessageW(child,EM_SETRECTNP,0,0);
        SendMessageW(child,EM_SETTARGETDEVICE,0,0);
        measured=0;SendMessageW(child,EM_REQUESTRESIZE,0,0);measuring=nullptr;
        return std::max(sp(cells[index].size+5),measured+2);
    }
    void place(std::size_t i,int x,int y,int width,int h){
        SetWindowPos(cells.at(i).hwnd,nullptr,x,y,std::max(1,width),h,SWP_NOZORDER|SWP_NOACTIVATE);
    }
    int whole(std::size_t i,int x,int y,int width){
        const int h=height(i,width);place(i,x,y,width,h);return h;
    }
    template<typename Row> int grid(std::size_t count,int w,int min_width,int gap,int top,Row render){
        const int padding=sp(12),inner=std::max(1,w-padding*2);
        const int columns=std::min(static_cast<int>(count),std::max(1,(inner+gap)/(min_width+gap)));
        for(std::size_t start=0;start<count;){
            const int n=std::min(columns,static_cast<int>(count-start));
            const int usable=std::max(n,inner-gap*(n-1));
            int row_height=0;
            for(int col=0;col<n;++col){
                const int x=padding+col*gap+usable*col/n;
                const int width=usable*(col+1)/n-usable*col/n;
                row_height=std::max(row_height,render(start+col,x,top,width));
            }
            top+=row_height+gap;start+=n;
        }
        return top;
    }
    int arrange_chips(int available) {
        struct Slot {std::size_t cell;int w,h,padding;};
        std::vector<Slot> row;
        chip_boxes.clear();
        int top=0,used=0,tall=0;
        const int gap=sp(3),vertical=sp(6);
        const auto finish=[&]{
            int x=std::max(0,(available-used)/2);
            for(const auto& slot:row){
                const auto& cell=cells[slot.cell];
                if(cell.chip)chip_boxes.push_back({{x,top,x+slot.w,top+tall},cell.color});
                place(slot.cell,x+slot.padding,top+(tall-slot.h)/2,slot.w-2*slot.padding,slot.h);
                x+=slot.w+gap;
            }
            top+=tall+gap;row.clear();used=tall=0;
        };
        const auto dc=GetDC(source_group);
        for(const auto& run:code_runs){
            const auto& cell=cells[run.cell];const auto text=wide(cell.text);
            const auto font=CreateFontW(-sp(cell.size),0,0,0,cell.bold?FW_BOLD:FW_NORMAL,FALSE,FALSE,FALSE,
                DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,DEFAULT_QUALITY,DEFAULT_PITCH,reader_theme::code_font_face());
            const auto old=SelectObject(dc,font);SIZE extent{};
            GetTextExtentPoint32W(dc,text.c_str(),static_cast<int>(text.size()),&extent);
            SelectObject(dc,old);DeleteObject(font);
            const int padding=run.chip?std::min(sp(11),std::max(0,(available-1)/3)):0;
            const int w=std::min(available,std::max(1,static_cast<int>(extent.cx)+sp(5))+2*padding);
            if(!row.empty()&&used+gap+w>available)finish();
            const int h=height(run.cell,std::max(1,w-2*padding));
            used+=w+(row.empty()?0:gap);tall=std::max(tall,h+2*vertical);
            row.push_back({run.cell,w,h,padding});
        }
        ReleaseDC(source_group,dc);
        if(!row.empty())finish();
        return std::max(1,top-gap);
    }
    int header_layout(int w){
        const int pad=sp(12),inner=std::max(1,w-2*pad);
        const int code_height=arrange_chips(inner);
        SetWindowPos(source_group,nullptr,pad,pad,inner,code_height,SWP_NOZORDER|SWP_NOACTIVATE);
        InvalidateRect(source_group,nullptr,FALSE);
        int y=pad+code_height+sp(8);
        y=grid(annotations.size(),w,sp(132),sp(8),y,[&](std::size_t i,int x,int top,int width){
            const auto& a=annotations[i];
            arrows.push_back({x+width/2,top+sp(3),a.color});
            int h=sp(26);
            h+=whole(a.label,x,top+h,width)+sp(4);
            return h+whole(a.description,x,top+h,width);
        });
        const int bottom=y+pad;
        panels.push_back({{0,0,w,bottom},Surface::canvas,true});return bottom;
    }
    int table_layout(int w){
        const int pad=sp(12),inner=std::max(4,w-2*pad);
        int y=pad;
        // Very narrow lesson columns keep the four values in a labelled row,
        // with native RichEdit wrapping as needed; no inner scrolling surface.
        const bool narrow=inner<sp(425);
        const std::array<int,5> edges{pad,pad+inner*(narrow?23:24)/100,pad+inner*(narrow?51:49)/100,
            pad+inner*(narrow?71:68)/100,pad+inner};
        const auto area=[&](int col){return std::max(1,edges[col+1]-edges[col]-sp(4));};
        int rh=0;
        for(int col=0;col<4;++col)rh=std::max(rh,whole(headers[col],edges[col],y,area(col)));
        y+=rh+sp(7);
        for(const auto& row:rows){
            separators.push_back({pad,y,w-pad,y+1});y+=sp(8);int h=0;
            h=std::max(h,whole(row[0],edges[0],y,area(0)));
            const int expr=whole(row[1],edges[1],y,area(1))+sp(2);
            h=std::max(h,expr+whole(row[2],edges[1],y+expr,area(1)));
            h=std::max(h,whole(row[3],edges[2],y,area(2)));
            h=std::max(h,whole(row[4],edges[3],y,area(3)));
            y+=h+sp(8);
        }
        y+=sp(4);panels.push_back({{0,0,w,y},Surface::table,true});return y;
    }
    int preferred_line_width(std::size_t index) const {
        const auto& cell=cells.at(index);
        const auto text=wide(cell.text);
        const auto dc=GetDC(host.hwnd);
        const auto font=CreateFontW(-sp(cell.size),0,0,0,cell.bold?FW_BOLD:FW_NORMAL,FALSE,FALSE,FALSE,
            DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,DEFAULT_QUALITY,DEFAULT_PITCH,
            cell.mono?reader_theme::code_font_face():L"Segoe UI");
        const auto old=SelectObject(dc,font);
        int preferred=0;
        for(std::size_t first=0;first<text.size();){
            const auto end=text.find_first_of(L"\r\n",first);
            const auto last=end==text.npos?text.size():end;
            SIZE extent{};GetTextExtentPoint32W(dc,text.data()+first,static_cast<int>(last-first),&extent);
            preferred=std::max(preferred,static_cast<int>(extent.cx));
            first=last+1;
        }
        SelectObject(dc,old);DeleteObject(font);ReleaseDC(host.hwnd,dc);
        return preferred+sp(10);
    }
    int output_layout(int w){
        const int outer=std::min(sp(12),std::max(0,(w-1)/4)),gap=sp(6),inset=sp(8);
        const int x=outer,width=std::max(1,w-2*outer);
        std::vector<int> preferred;preferred.reserve(tiles.size());
        for(const auto& tile:tiles)
            preferred.push_back(std::min(width,std::max(sp(85),
                std::max(preferred_line_width(tile.value),preferred_line_width(tile.label))+2*inset)));
        int y=outer;
        for(std::size_t first=0;first<tiles.size();){
            std::size_t last=first+1;
            int used=preferred[first];
            while(last<tiles.size()&&preferred[last]<=width-used-gap){used+=gap+preferred[last];++last;}
            const int count=static_cast<int>(last-first),extra=width-used;
            struct Placement {int x,w,value,label;};
            std::vector<Placement> row;row.reserve(static_cast<std::size_t>(count));
            int left=x,value_height=0,label_height=0;
            for(int col=0;col<count;++col){
                const auto& tile=tiles[first+col];
                const int tw=preferred[first+col]+extra*(col+1)/count-extra*col/count;
                const int usable=std::max(1,tw-2*inset);
                const int vh=height(tile.value,usable),lh=height(tile.label,usable);
                row.push_back({left,tw,vh,lh});
                value_height=std::max(value_height,vh);label_height=std::max(label_height,lh);
                left+=tw+gap;
            }
            const int h=2*inset+value_height+sp(3)+label_height;
            for(int col=0;col<count;++col){
                const auto& tile=tiles[first+col];const auto& box=row[col];
                const int usable=std::max(1,box.w-2*inset);
                place(tile.value,box.x+inset,y+inset,usable,box.value);
                place(tile.label,box.x+inset,y+inset+value_height+sp(3),usable,box.label);
                panels.push_back({{box.x,y,box.x+box.w,y+h},tile.fill});
            }
            y+=h+gap;first=last;
        }
        const int top=y,usable=std::max(1,width-2*inset);
        y+=inset+whole(console_label,x+inset,y+inset,usable)+sp(4);
        y+=whole(console_value,x+inset,y,usable)+inset;
        panels.push_back({{x,top,x+width,y},Surface::console});
        y+=outer;panels.insert(panels.begin(),{{0,0,w,y},Surface::canvas,true});return y;
    }
    int layout(int width){
        const int w=std::max(1,width);
        const auto dpi=GetDpiForWindow(host.hwnd);
        if(last_width==w&&last_dpi==dpi&&last_height)return last_height;
        panels.clear();arrows.clear();separators.clear();
        int h=0;
        if(mode==SimulationViewMode::annotatedHeader)h=header_layout(w);
        else if(mode==SimulationViewMode::iterationTable)h=table_layout(w);
        else h=output_layout(w);
        last_width=w;last_height=h;last_dpi=dpi;InvalidateRect(host.hwnd,nullptr,FALSE);
        return h;
    }
    void paint_chips(HDC dc) const {
        const auto c=step_card::colors(host.hwnd);const auto saved=SaveDC(dc);
        const auto bg=surface(Surface::canvas,c);
        RECT rc{};GetClientRect(source_group,&rc);SetDCBrushColor(dc,bg);
        FillRect(dc,&rc,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
        for(const auto& chip:chip_boxes){
            const auto fg=ink(chip.tone,c),fill=c.high_contrast?bg:tint(bg,fg);
            step_card::rounded(dc,chip.bounds,sp(8),fill,c.high_contrast?fg:tint(fill,fg));
        }
        RestoreDC(dc,saved);
    }
    void paint(HDC dc) const {
        const auto c=step_card::colors(host.hwnd);const auto saved=SaveDC(dc);
        RECT outer{};GetClientRect(host.hwnd,&outer);
        const auto brush=static_cast<HBRUSH>(GetStockObject(DC_BRUSH));
        SetDCBrushColor(dc,reader_theme::palette(host.hwnd).card);FillRect(dc,&outer,brush);
        for(const auto& p:panels){
            const auto bg=surface(p.fill,c);
            step_card::rounded(dc,p.bounds,sp(p.frame?12:8),bg,p.frame||c.high_contrast?c.border:bg);
        }
        SetDCBrushColor(dc,c.border);for(const auto& rc:separators)FillRect(dc,&rc,brush);
        for(const auto& a:arrows){
            const auto pen=CreatePen(PS_SOLID,sp(2),ink(a.color,c));const auto old=SelectObject(dc,pen);
            POINT path[]{{a.x-sp(5),a.y+sp(5)},{a.x,a.y},{a.x+sp(5),a.y+sp(5)}};
            Polyline(dc,path,3);MoveToEx(dc,a.x,a.y,nullptr);LineTo(dc,a.x,a.y+sp(14));
            SelectObject(dc,old);DeleteObject(pen);
        }
        RestoreDC(dc,saved);
    }
    void zoom(int value){
        const bool hc=reader_theme::palette(host.hwnd).high_contrast;
        if(value==scale&&hc==high_contrast)return;
        const bool recolor=hc!=high_contrast;
        scale=value;high_contrast=hc;last_width=0;
        for(const auto& cell:cells){
            if(recolor)style(cell);
            else if(!set_rich_text_zoom(cell.hwnd,scale))throw std::runtime_error("Escala de texto inválida.");
        }
        if(recolor)style_header_code();
    }
};

ExecutionVisualView::ExecutionVisualView(HWND parent,const curriculum::SimulationSpec& spec,SimulationCallbacks callbacks)
    :impl_(std::make_unique<Impl>(parent,spec,std::move(callbacks))){}
ExecutionVisualView::~ExecutionVisualView()=default;
HWND ExecutionVisualView::window()const{return impl_->host.hwnd;}
int ExecutionVisualView::height_for_width(int width){return impl_->layout(width);}
void ExecutionVisualView::set_text_scale(int percentage){impl_->zoom(percentage);}
std::vector<SimulationReadingRegion> ExecutionVisualView::reading_regions()const{
    std::vector<SimulationReadingRegion> result;
    if(impl_->source_group)result.push_back({"header/code",impl_->execution.code,impl_->source_group,true});
    for(const auto& cell:impl_->cells)if(!cell.key.empty()&&!cell.text.empty())result.push_back({cell.key,cell.text,cell.hwnd,false});
    return result;
}
}
