#pragma once

#include "core/concept_diagram.hpp"
#include "presentation/windows/reader_theme.hpp"
#include "presentation/windows/rich_text.hpp"
#include <windows.h>
#include <richedit.h>
#include <algorithm>
#include <string>
#include <vector>

namespace lgaed::presentation {

// The labels are genuine reader fields. Only their frames and connections are drawn.
struct LessonFlowchart {
    struct Node {
        std::vector<HWND> fields;
        RECT box{};
        int field_width{};
        std::vector<int> heights;
    };
    struct Edge { HWND label{}; std::vector<POINT> path; };
    HWND window{};
    std::vector<Node> nodes;
    std::vector<Edge> edges;
    struct Colors { COLORREF fill, stroke; };
    static Colors colors(std::string_view kind, bool contrast) {
        if (contrast) return {GetSysColor(COLOR_WINDOW),GetSysColor(COLOR_WINDOWTEXT)};
        if (kind=="initialization") return {RGB(28,37,50),RGB(98,165,249)};
        if (kind=="condition") return {RGB(47,40,28),RGB(242,185,75)};
        if (kind=="body") return {RGB(25,40,33),RGB(104,221,160)};
        if (kind=="increment") return {RGB(40,33,49),RGB(190,151,242)};
        return {RGB(36,36,36),RGB(202,202,202)};
    }
    static COLORREF background(bool contrast) { return contrast?GetSysColor(COLOR_WINDOW):RGB(24,24,24); }
    static size_t index_of(const curriculum::ConceptDiagramSpec& spec, const std::string& id) {
        return static_cast<size_t>(std::ranges::find(spec.nodes,id,&curriculum::ConceptDiagramNode::id)-spec.nodes.begin());
    }
    static COLORREF edge_color(const curriculum::ConceptDiagramLink& link, bool contrast) {
        if (contrast) return GetSysColor(COLOR_WINDOWTEXT);
        if (link.when.has_value())
            return *link.when?RGB(87,206,139):RGB(240,106,104);
        return RGB(160,160,160);
    }
    static void style(HWND field,COLORREF fill,COLORREF ink,bool bold,bool mono) {
        SendMessageW(field,EM_SETBKGNDCOLOR,0,fill);
        CHARFORMAT2W fmt{sizeof(fmt)};
        fmt.dwMask=CFM_COLOR | (bold?CFM_BOLD:0);
        fmt.dwEffects=bold?CFE_BOLD:0;
        fmt.crTextColor=ink;
        if(mono){fmt.dwMask|=CFM_FACE;wcscpy_s(fmt.szFaceName,reader_theme::code_font_face());}
        SendMessageW(field,EM_SETCHARFORMAT,SCF_ALL,reinterpret_cast<LPARAM>(&fmt));

        const auto semantics = rich_text_semantics(field);
        if (!semantics || semantics->spans.empty()) return;
        // Flow fields display literal text. RichEdit stores one paragraph mark
        // for CRLF, while semantic spans address the original UTF-16 units.
        const auto source = wide(semantics->source);
        std::vector<std::size_t> native_offsets(source.size() + 1);
        for (std::size_t i = 0; i < source.size(); ++i) {
            const bool crlf = source[i] == L'\r' && i + 1 < source.size() && source[i + 1] == L'\n';
            native_offsets[i + 1] = native_offsets[i] + (crlf ? 0 : 1);
        }
        apply_rich_text_semantics(field, *semantics, native_offsets, RichTextRole::body, ink);
    }
    void apply_colors(const curriculum::ConceptDiagramSpec& spec) const {
        const bool contrast=reader_theme::palette(window).high_contrast;
        for(size_t n=0;n<nodes.size();++n){
            const auto c=colors(spec.nodes[n].kind,contrast);
            for(size_t f=0;f<nodes[n].fields.size();++f)
                style(nodes[n].fields[f],c.fill,f==0?c.stroke:(contrast?GetSysColor(COLOR_WINDOWTEXT):RGB(247,247,247)),
                    f==0,f==1&&!spec.nodes[n].value.empty());
        }
        for(size_t e=0;e<edges.size();++e)if(edges[e].label){
            const auto& l=spec.links[e];
            style(edges[e].label,background(contrast),edge_color(l,contrast),false,false);
        }
    }
    static void place(HWND field,int x,int y,int w,int h) {
        MoveWindow(field,x,y,w,h,TRUE);
        RECT format{0,0,w,h};SendMessageW(field,EM_SETRECTNP,0,reinterpret_cast<LPARAM>(&format));
        POINT start{};SendMessageW(field,EM_SETSCROLLPOS,0,reinterpret_cast<LPARAM>(&start));
    }
    template<class Scale,class Measure>
    int layout(const curriculum::ConceptDiagramSpec& spec,int width,bool move,Scale px,Measure measure) {
        const bool has_second=std::ranges::any_of(spec.nodes,[](const auto& n){return n.column==1;});
        const bool across=has_second && width>=px(470);
        const int gutter=std::max(2,std::min(px(38),width/12)),gap=px(20);
        const int available=std::max(2,width-gutter*2-gap*(across?1:0));
        const int left_width=across?available*55/100:available;
        std::vector<unsigned> bands;
        for(const auto& n:spec.nodes)bands.push_back(across?n.row:n.row*2+n.column);
        auto order=bands;
        std::ranges::sort(order);
        order.erase(std::unique(order.begin(),order.end()),order.end());
        std::vector<int> band_height(order.size()),edge_height(order.size(),px(22));
        std::vector<int> text_heights(edges.size()),label_widths(edges.size());
        for(size_t n=0;n<nodes.size();++n){
            auto& node=nodes[n];
            const auto& model=spec.nodes[n];
            bands[n]=static_cast<unsigned>(std::ranges::find(order,bands[n])-order.begin());
            const bool right=across && model.column;
            int w=right?available-left_width:left_width;
            int x=right?gutter+left_width+gap:gutter;
            if(model.kind=="end"){const int inset=w/8;x+=inset;w-=2*inset;}
            const bool diamond=model.kind=="condition";
            node.field_width=std::max(8,diamond?w*52/100:w-std::min(w/4,px(24)));
            node.heights.clear();
            int text_height=0;
            for(const auto field:node.fields){
                const int h=measure(field,node.field_width);
                node.heights.push_back(h);text_height+=h;
            }
            const int h=diamond?std::max(2*text_height+px(38),w*48/100):text_height+px(24);
            node.box={x,0,x+w,h};band_height[bands[n]]=std::max(band_height[bands[n]],h);
        }
        for(size_t e=0;e<edges.size();++e)if(edges[e].label){
            const auto source=index_of(spec,spec.links[e].from);
            const int max_label_width=std::max(12,(left_width-px(16))/2);
            const int w=label_widths[e]=std::min(max_label_width,px(16+13*GetWindowTextLengthW(edges[e].label)));
            text_heights[e]=measure(edges[e].label,w);
            edge_height[bands[source]]=std::max(edge_height[bands[source]],text_heights[e]+px(12));
        }
        int y=px(16);
        for(size_t b=0;b<order.size();++b){
            for(size_t n=0;n<nodes.size();++n)if(bands[n]==b){
                auto& node=nodes[n];
                OffsetRect(&node.box,0,y+(band_height[b]-node.box.bottom)/2);
                if(move){
                    int text_height=0;
                    for(auto h:node.heights)text_height+=h;
                    int top=(node.box.top+node.box.bottom-text_height)/2;
                    const int x=(node.box.left+node.box.right-node.field_width)/2;
                    for(size_t f=0;f<node.fields.size();++f){
                        place(node.fields[f],x,top,node.field_width,node.heights[f]);
                        top+=node.heights[f];
                    }
                }
            }
            y+=band_height[b]+edge_height[b]+px(18);
        }
        for(size_t e=0;e<edges.size();++e){
            const auto& link=spec.links[e];
            const auto a=index_of(spec,link.from),b=index_of(spec,link.to);
            const auto& s=nodes[a].box;const auto& t=nodes[b].box;
            const LONG sx=(s.left+s.right)/2,sy=(s.top+s.bottom)/2,tx=(t.left+t.right)/2,ty=(t.top+t.bottom)/2;
            auto& path=edges[e].path;
            int label_x=sx+px(3),label_y=s.bottom+px(2);
            if(bands[b]<=bands[a]){
                const LONG rail=std::max(1L,std::min(s.left,t.left)-gutter*2/3);
                if(a==b) path={{s.left,sy},{rail,sy},{rail,s.top-px(8)},{sx,s.top-px(8)},{sx,s.top}};
                else path={{s.left,sy},{rail,sy},{rail,ty},{t.left,ty}};
            }else if(across && spec.nodes[a].column!=spec.nodes[b].column){
                path={{tx>sx?s.right:s.left,sy},{tx,sy},{tx,t.top}};
                label_x=tx>sx?(s.right+tx-label_widths[e])/2:(tx+s.left-label_widths[e])/2;
                label_y=sy-text_heights[e]-px(2);
            }else if(bands[b]>bands[a]+1){
                const LONG rail=std::min<LONG>(width-1,std::max(s.right,t.right)+gutter*2/3);
                path={{s.right,sy},{rail,sy},{rail,ty},{t.right,ty}};
                label_x=s.left+px(4);
            }else path={{sx,s.bottom},{sx,(s.bottom+t.top)/2},{tx,(s.bottom+t.top)/2},{tx,t.top}};
            if(move && edges[e].label)
                place(edges[e].label,std::clamp(label_x,0,std::max(0,width-label_widths[e])),
                    label_y,label_widths[e],text_heights[e]);
        }
        if(move)InvalidateRect(window,nullptr,TRUE);
        return y-px(18)+px(6);
    }
    template<class Scale>
    void paint(HDC dc,const curriculum::ConceptDiagramSpec& spec,Scale px) const {
        const bool contrast=reader_theme::palette(window).high_contrast;
        const auto save=SaveDC(dc);
        const auto brush=GetStockObject(DC_BRUSH);
        SelectObject(dc,brush);
        RECT area{};GetClientRect(window,&area);
        SetDCBrushColor(dc,background(contrast));FillRect(dc,&area,static_cast<HBRUSH>(brush));
        auto stroke=[&](COLORREF color){return CreatePen(PS_SOLID,std::max(1,px(2)),color);};
        for(size_t e=0;e<edges.size();++e){
            const auto& path=edges[e].path;if(path.size()<2)continue;
            const auto& l=spec.links[e];
            const auto ink=edge_color(l,contrast);
            const auto pen=stroke(ink);const auto old=SelectObject(dc,pen);
            Polyline(dc,path.data(),static_cast<int>(path.size()));
            const auto tip=path.back();const auto prev=path[path.size()-2];
            const int dx=(tip.x>prev.x)-(tip.x<prev.x),dy=(tip.y>prev.y)-(tip.y<prev.y);
            const int h=px(6),w=px(3);
            POINT head[]={tip,{tip.x-dx*h-dy*w,tip.y-dy*h+dx*w},{tip.x-dx*h+dy*w,tip.y-dy*h-dx*w}};
            SetDCBrushColor(dc,ink);Polygon(dc,head,3);SelectObject(dc,old);DeleteObject(pen);
        }
        for(size_t i=0;i<nodes.size();++i){
            const auto& r=nodes[i].box;const auto& kind=spec.nodes[i].kind;
            const auto c=colors(kind,contrast);
            const auto pen=stroke(c.stroke);const auto old=SelectObject(dc,pen);
            SetDCBrushColor(dc,c.fill);
            if(kind=="condition"){
                const LONG cx=(r.left+r.right)/2,cy=(r.top+r.bottom)/2;
                POINT corners[]={{cx,r.top},{r.right,cy},{cx,r.bottom},{r.left,cy}};
                Polygon(dc,corners,4);
            }else{
                const int radius=kind=="end"?(r.bottom-r.top):px(18);
                RoundRect(dc,r.left,r.top,r.right,r.bottom,radius,radius);
            }
            SelectObject(dc,old);DeleteObject(pen);
        }
        RestoreDC(dc,save);
    }
};
}
