#pragma once
// Actual native controls, loaders, navigation and isolated real reader.
namespace concept_diagram_reader_test {
using namespace winrt::Windows::Data::Json;

void rejects(const std::string& raw){
    for(const bool metadata:{false,true}){
        bool rejected=false;
        try{
            if(metadata)(void)windows::parse_lesson_progress_metadata(raw);
            else (void)windows::parse_lesson_json(raw);
        }catch(const std::exception&){rejected=true;}
        check(rejected,"A malformed conceptual diagram was accepted");
    }
}

void malformed(const std::string& example){
    const auto wrap=[](std::string_view block){
        return "{\"id\":\"cpp_fundamentals__qa__invalid_diagram\",\"title\":\"QA\",\"pages\":[{\"title\":\"QA\",\"blocks\":["+std::string(block)+"]}]}";
    };
    (void)windows::parse_lesson_json(wrap(example));
    (void)windows::parse_lesson_progress_metadata(wrap(example));
    for(const auto field:{L"explanation",L"reviewFeedback",L"responses"}){
        auto value=JsonObject::Parse(wide(example));
        value.Insert(field,JsonValue::CreateStringValue(L"forbidden"));
        rejects(wrap(utf8(value.Stringify())));
    }
    {
        auto value=JsonObject::Parse(wide(example));
        value.GetNamedArray(L"nodes").GetObjectAt(0).Insert(L"kind",JsonValue::CreateStringValue(L"unknown"));
        rejects(wrap(utf8(value.Stringify())));
    }
    {
        auto value=JsonObject::Parse(wide(example));
        value.GetNamedArray(L"nodes").GetObjectAt(1).Insert(L"id",JsonValue::CreateStringValue(L"tarifa"));
        rejects(wrap(utf8(value.Stringify())));
    }
    {
        auto value=JsonObject::Parse(wide(example));
        value.GetNamedArray(L"links").GetObjectAt(0).Insert(L"to",JsonValue::CreateStringValue(L"missing"));
        rejects(wrap(utf8(value.Stringify())));
    }
    {
        auto value=JsonObject::Parse(wide(example));
        value.GetNamedArray(L"nodes").GetObjectAt(0).Insert(L"value",JsonValue::CreateStringValue(L" "));
        rejects(wrap(utf8(value.Stringify())));
    }
    const auto start=example.find('{');
    check(start!=std::string::npos,"Missing example object");
    auto duplicate=example;
    duplicate.insert(start+1,"\"schemaVersion\":1,");
    rejects(wrap(duplicate));
    auto decimal=example;
    const auto version=decimal.find("\"schemaVersion\": 1");
    check(version!=std::string::npos,"Missing exact version fixture");
    decimal.insert(version+std::string_view("\"schemaVersion\": 1").size(),".0");
    rejects(wrap(decimal));
}

// Measure the actual native RichEdit ink and the pixels painted by the
// existing owner-drawn STATIC. Do not toggle machine-wide accessibility or
// DPI settings; the test observes the palette and DPI of this QA window.
double contrast(COLORREF foreground,COLORREF background){
    const auto luminance=[](COLORREF value){
        const auto channel=[](BYTE byte){const double s=byte/255.;
            return s<=.04045?s/12.92:std::pow((s+.055)/1.055,2.4);};
        return .2126*channel(GetRValue(value))+.7152*channel(GetGValue(value))+.0722*channel(GetBValue(value));
    };
    const auto a=luminance(foreground),b=luminance(background);
    return (std::max(a,b)+.05)/(std::min(a,b)+.05);
}

void verify_text_ink(const MathReadingRegion& region){
    const auto native=wide(edit_text(region.target));
    // EM_GETRECT reports unzoomed insets, whereas EM_POSFROMCHAR reports
    // physical client pixels. Use the native TextServices viewport, just
    // as the production RichEdit hint renderer does at non-default zoom.
    RECT format_area{},client{};
    SendMessageW(region.target,EM_GETRECT,0,reinterpret_cast<LPARAM>(&format_area));
    check(GetClientRect(region.target,&client)!=0,"Cannot measure diagram RichEdit client");
    int numerator=0,denominator=0;
    SendMessageW(region.target,EM_GETZOOM,reinterpret_cast<WPARAM>(&numerator),reinterpret_cast<LPARAM>(&denominator));
    if(!numerator||!denominator){numerator=1;denominator=1;}
    RECT viewport{MulDiv(format_area.left,numerator,denominator),MulDiv(format_area.top,numerator,denominator),
        client.right-MulDiv(client.right-format_area.right,numerator,denominator),
        client.bottom-MulDiv(client.bottom-format_area.bottom,numerator,denominator)};
    Microsoft::WRL::ComPtr<IRichEditOle> ole;
    SendMessageW(region.target,EM_GETOLEINTERFACE,0,reinterpret_cast<LPARAM>(ole.GetAddressOf()));
    Microsoft::WRL::ComPtr<ITextDocument2> document;
    bool measured=false;
    if(ole&&SUCCEEDED(ole.As(&document))){
        RECT actual{};
        if(document->GetClientRect(tomClientCoord|tomIncludeInset,&actual.left,&actual.top,&actual.right,&actual.bottom)==S_OK){
            viewport=actual;measured=true;
        }
    }
    RECT text_area{};
    check(IntersectRect(&text_area,&client,&viewport)!=0,"Diagram has no visible native text viewport: "+region.key);
    const auto rectangle=[](const RECT& r){return std::to_string(r.left)+","+std::to_string(r.top)+","+
        std::to_string(r.right)+","+std::to_string(r.bottom);};
    // Check every non-whitespace scalar's position BEFORE inspecting any
    // selection-based character formats. Selecting must not scroll a
    // clipped line into view and thereby conceal a layout regression.
    POINT original_scroll{};
    SendMessageW(region.target,EM_GETSCROLLPOS,0,reinterpret_cast<LPARAM>(&original_scroll));
    constexpr auto absent=std::numeric_limits<LONG>::min();
    for(std::size_t i=0;i<native.size();++i){
        if(std::iswspace(native[i])||IS_LOW_SURROGATE(native[i]))continue;
        POINTL point{absent,absent};
        SendMessageW(region.target,EM_POSFROMCHAR,reinterpret_cast<WPARAM>(&point),i);
        check(point.x>=text_area.left&&point.x<text_area.right&&
              point.y>=text_area.top&&point.y<text_area.bottom,
              "An authored diagram character is outside its physical RichEdit viewport: "+region.key+
              " unit="+std::to_string(i)+" point="+std::to_string(point.x)+","+std::to_string(point.y)+
              " zoom="+std::to_string(numerator)+"/"+std::to_string(denominator)+
              " format="+rectangle(format_area)+" viewport="+rectangle(text_area)+
              " client="+rectangle(client)+" TOM="+std::to_string(measured)+
              " scroll="+std::to_string(original_scroll.x)+","+std::to_string(original_scroll.y));
    }
    const auto surface=reader_theme::background(region.target);
    const auto palette=reader_theme::palette(region.target);
    for(std::size_t i=0;i<native.size();++i){
        if(std::iswspace(native[i])||IS_LOW_SURROGATE(native[i]))continue;
        const auto format=character_format(region.target,static_cast<LONG>(i));
        const auto ink=(format.dwEffects&CFE_AUTOCOLOR)?reader_theme::foreground(region.target):format.crTextColor;
        const auto background=(format.dwEffects&CFE_AUTOBACKCOLOR)?surface:format.crBackColor;
        if(palette.high_contrast)
            check(ink==palette.text&&background==surface,"Diagram text overrode system high-contrast ink or surface");
        else check(contrast(ink,background)>=4.5,"Diagram character lacks 4.5:1 contrast: "+region.key);
    }
    SendMessageW(region.target,EM_SETSCROLLPOS,0,reinterpret_cast<LPARAM>(&original_scroll));
}

void verify_arrow(HWND arrow,HWND view,bool horizontal){
    RECT area{};check(GetClientRect(arrow,&area)!=0&&area.right>0&&area.bottom>0,
                     "Diagram arrow has no drawable surface");
    const auto screen=GetDC(arrow);check(screen!=nullptr,"Cannot obtain arrow drawing context");
    const auto dc=CreateCompatibleDC(screen);BITMAPINFO info{};
    info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=area.right;
    info.bmiHeader.biHeight=-area.bottom;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;
    info.bmiHeader.biCompression=BI_RGB;void* pixels=nullptr;
    const auto bitmap=CreateDIBSection(screen,&info,DIB_RGB_COLORS,&pixels,nullptr,0);ReleaseDC(arrow,screen);
    if(!dc||!bitmap||!pixels){if(dc)DeleteDC(dc);if(bitmap)DeleteObject(bitmap);
        throw std::runtime_error("Cannot allocate actual diagram arrow capture");}
    const auto previous=SelectObject(dc,bitmap);
    struct Cleanup{HDC dc;HBITMAP bitmap;HGDIOBJ previous;
        ~Cleanup(){SelectObject(dc,previous);DeleteObject(bitmap);DeleteDC(dc);}} cleanup{dc,bitmap,previous};
    FillRect(dc,&area,static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
    DRAWITEMSTRUCT draw{};draw.CtlType=ODT_STATIC;draw.CtlID=static_cast<UINT>(GetDlgCtrlID(arrow));
    draw.itemAction=ODA_DRAWENTIRE;draw.hwndItem=arrow;draw.hDC=dc;draw.rcItem=area;
    check(SendMessageW(GetParent(arrow),WM_DRAWITEM,draw.CtlID,reinterpret_cast<LPARAM>(&draw))!=0,
          "Native diagram container did not paint its actual arrow");
    GdiFlush();
    const auto palette=reader_theme::palette(view);
    const auto ink=palette.high_contrast?palette.text:palette.muted;
    const auto background=palette.card;
    if(!palette.high_contrast)check(contrast(ink,background)>=3.,"Diagram connection lacks 3:1 contrast");
    const auto dpi=static_cast<int>(GetDpiForWindow(arrow));
    const auto wing=std::max(1,MulDiv(2,dpi,96));
    const auto* colors=static_cast<const DWORD*>(pixels);
    const auto cx=area.right/2,cy=area.bottom/2;
    int toward=0,away=0,shaft=0;
    for(LONG y=0;y<area.bottom;++y)for(LONG x=0;x<area.right;++x){
        const auto pixel=colors[static_cast<std::size_t>(y)*static_cast<std::size_t>(area.right)+static_cast<std::size_t>(x)];
        if(RGB((pixel>>16)&255,(pixel>>8)&255,pixel&255)!=ink)continue;
        const auto along=horizontal?x-cx:y-cy;
        const auto across=horizontal?y-cy:x-cx;
        if(std::abs(across)>wing){if(along>0)++toward;else if(along<0)++away;}
        else if(along<0)++shaft;
    }
    check(shaft>0&&toward>0&&away==0,
          "Diagram arrow lacks its shaft or points away from the next node");
}

void verify_flow(const curriculum::ConceptDiagramSpec& spec,const std::vector<MathReadingRegion>& regions){
    const auto region=[&](const std::string& key){
        const auto it=std::ranges::find(regions,key,&MathReadingRegion::key);
        check(it!=regions.end(),"Missing labeled flow port: "+key);
        return it->target;
    };
    const HWND graph=GetParent(GetParent(region(spec.node_fields(0).front().key)));
    RECT bounds{};GetClientRect(graph,&bounds);
    const auto screen=GetDC(graph);
    const auto image=CreateCompatibleBitmap(screen,bounds.right,bounds.bottom);
    const auto dc=CreateCompatibleDC(screen);ReleaseDC(graph,screen);
    const auto old=SelectObject(dc,image);
    struct Cleanup {HDC dc;HBITMAP image;HGDIOBJ old;
        ~Cleanup(){SelectObject(dc,old);DeleteObject(image);DeleteDC(dc);}} cleanup{dc,image,old};
    SendMessageW(graph,WM_PRINTCLIENT,reinterpret_cast<WPARAM>(dc),PRF_CLIENT);
    const auto palette=reader_theme::palette(graph);
    const auto ink=palette.high_contrast?palette.text:palette.muted;
    for(std::size_t edge=0;edge<spec.links.size();++edge){
        const auto from=region(spec.link_field(edge)->key);
        const auto to=region("concept-diagram/node/"+spec.links[edge].to+"/label");
        const auto field_center=[&](HWND item){
            const auto r=code_scope_reader_test::bounds_in(item,graph);
            return (r.top+r.bottom)/2;
        };
        const auto y1=field_center(from),y2=field_center(to);
        const auto left=code_scope_reader_test::bounds_in(GetParent(to),graph).left;
        check(y1!=y2&&left>2,"Flow arrow has no space for its directed route");
        bool connected=false;
        for(int x=0;x<left-1&&!connected;++x){
            if(GetPixel(dc,x,y1)!=ink||GetPixel(dc,x,y2)!=ink)continue;
            connected=true;
            for(auto y=std::min(y1,y2);y<=std::max(y1,y2)&&connected;++y)
                connected=GetPixel(dc,x,y)==ink;
            for(auto p=x;p<left-1&&connected;++p)
                connected=GetPixel(dc,p,y1)==ink&&GetPixel(dc,p,y2)==ink;
        }
        check(connected,"No drawn connection from "+spec.links[edge].from+" to "+spec.links[edge].to);
    }
}

// WM_PRINTCLIENT paints the diagram frame and connectors without the RichEdit
// children. Sample each shaft where it crosses its own branch label.
void verify_branch_ink(HWND chart, HWND condition, HWND expression, HWND pass_label, HWND fail_label) {
    const auto bounds=[&](HWND field){return code_scope_reader_test::bounds_in(field,chart);};
    const auto title=bounds(condition), code=bounds(expression), pass=bounds(pass_label), fail=bounds(fail_label);
    RECT size{};GetClientRect(chart,&size);
    const auto screen=GetDC(chart), dc=CreateCompatibleDC(screen);
    const auto bitmap=CreateCompatibleBitmap(screen,size.right,size.bottom);ReleaseDC(chart,screen);
    check(dc&&bitmap,"Cannot inspect the real loop diagram connectors");
    const auto previous=SelectObject(dc,bitmap);
    struct Cleanup{HDC dc;HBITMAP bitmap;HGDIOBJ previous;
        ~Cleanup(){SelectObject(dc,previous);DeleteObject(bitmap);DeleteDC(dc);}} cleanup{dc,bitmap,previous};
    SendMessageW(chart,WM_PRINTCLIENT,reinterpret_cast<WPARAM>(dc),PRF_CLIENT);
    const auto shaft=[&](LONG x,LONG y,COLORREF ink){
        for(int dy=-2;dy<=2;++dy)for(int dx=-2;dx<=2;++dx)
            if(GetPixel(dc,x+dx,y+dy)==ink)return true;
        return false;
    };
    const bool hc=reader_theme::palette(chart).high_contrast;
    check(shaft((title.left+title.right)/2,(pass.top+pass.bottom)/2,
                hc?GetSysColor(COLOR_WINDOWTEXT):RGB(87,206,139)) &&
          shaft((fail.left+fail.right)/2,(title.top+code.bottom)/2,
                hc?GetSysColor(COLOR_WINDOWTEXT):RGB(240,106,104)),
          "The true and false connectors lost their branch colors");
}

// Compare the actual RichEdit runs with the editable C++ formatter, including
// neutral punctuation. The reference and the lesson controls share the same theme.
void compare_editor_ink(HWND editor, HWND field, LONG field_start, LONG editor_start, LONG length, bool active=false) {
    const bool selected=active && reader_theme::palette(field).high_contrast;
    for(LONG i=0;i<length;++i) {
        const auto expected=selected?GetSysColor(COLOR_HIGHLIGHTTEXT):color(editor,editor_start+i);
        check(color(field,field_start+i)==expected,
              "Editor ink differs at UTF-16 offset "+std::to_string(editor_start+i)+" in "+edit_text(editor));
    }
}

void verify_cpp_ink(HWND editor, HWND field, LONG start, std::string_view snippet, bool active = false) {
    const auto source = wide(snippet);
    check(wide(edit_text(field)).substr(static_cast<std::size_t>(start), source.size()) == source,
          "The diagram or simulation changed the source fragment");
    set_edit_text(editor, snippet);
    style_cpp(editor);
    compare_editor_ink(editor,field,start,0,static_cast<LONG>(source.size()),active);
}

void verify_annotated_header(HWND editor, HWND page, const curriculum::SimulationSpec& header) {
    const auto& source=header.execution->code;
    const auto regions=lesson_reading_regions(page);
    const auto group=std::ranges::find_if(regions,[&](const auto& region){
        return region.block_index==4 && region.passive_label && region.key.ends_with("/simulation/header/code") &&
               region.source_text==source;
    });
    check(group!=regions.end(),"Missing the complete grouped code line of the annotated header");
    set_edit_text(editor,source);
    style_cpp(editor);
    std::string assembled;
    LONG offset=0;
    for(int id=4000;const auto part=GetDlgItem(group->target,id);++id) {
        const auto text=edit_text(part);
        const auto length=static_cast<LONG>(wide(text).size());
        compare_editor_ink(editor,part,0,offset,length);
        assembled+=text;
        offset+=length;
    }
    check(assembled==source,"Header chips lost or reordered literal code");
}

void verify_step_card(HWND editor, HWND page, const curriculum::SimulationSpec& card) {
    const auto& trace = *card.execution;
    const auto regions = lesson_reading_regions(page);
    const auto explanation = std::ranges::find_if(regions, [](const auto& region) {
        return region.block_index == 3 && region.key.ends_with("/simulation/execution/0/explanation");
    });
    check(explanation != regions.end(), "The lesson did not expose the first step's explanation");
    const auto simulation = GetParent(explanation->target);
    const auto next = GetDlgItem(simulation,112);
    check(next != nullptr, "The mounted step card has no Next control");
    const auto code=GetDlgItem(simulation,1600);
    check(code&&edit_text(code)==trace.code,"The native step card changed the original C++ listing");
    set_edit_text(editor,trace.code);
    style_cpp(editor);
    for (std::size_t step = 0; step < trace.steps.size(); ++step) {
        check(edit_text(code)==trace.code,"A step rewrote the code under the active expression");
        for(const auto& fragment:trace.fragments){
            const auto first=curriculum::execution_fragment_offset(trace,fragment);
            const auto offset=static_cast<LONG>(wide(std::string_view(trace.code).substr(0,first)).size());
            compare_editor_ink(editor,code,offset,offset,static_cast<LONG>(wide(fragment.text).size()),
                trace.steps[step].fragment==fragment.id);
        }
        if (step + 1 < trace.steps.size()) {
            check(IsWindowEnabled(next), "The loop simulation stopped before the final step");
            SendMessageW(next,BM_CLICK,0,0);
            pump();
        }
    }
}

void visual(HWND parent,HWND editor,const curriculum::Block& block,const std::filesystem::path& artifacts,std::string_view name){
    check(block.concept_diagram.has_value(),"The full native loader lost its typed diagram");
    MathPuzzleView view(parent,block.raw_json,"es","{}",{},block.text_semantics,{},block.concept_diagram);
    const auto expected=block.concept_diagram->reading_fields();
    const auto count=block.concept_diagram->nodes.size();
    check(count>=2,"QA must exercise connected diagrams");
    const auto dpi=static_cast<int>(GetDpiForWindow(parent));
    const auto px=[&](int n){return MulDiv(n,dpi,96);};
    for(const auto scale:{75,100,150}){
        view.set_text_scale(scale);
        for(const auto width:{1120,280}){
            view.layout(0,0,px(width));
            // Keep actual pixels for every scale before asserting geometry.
            code_scope_reader_test::capture_png(view.window(),artifacts/
                (std::string(name)+"-"+std::to_string(width)+"-"+std::to_string(scale)+".png"));
            const auto regions=view.reading_regions();
            check(regions.size()==expected.size(),"A diagram duplicated or omitted its authored reading fields");
            RECT bounds{};GetClientRect(view.window(),&bounds);
            for(std::size_t i=0;i<regions.size();++i){
                const auto& region=regions[i];
                check(region.key==expected[i].key&&region.source_text==expected[i].text&&
                      region.math_mode=="text"&&region.target&&IsWindow(region.target),
                      "Responsive layout changed the exact authored reading source");
                check(edit_text(region.target)==expected[i].text,
                      "Diagram display hid or replaced literal authored characters");
                check(region.text_semantics&&rich_text_semantics(region.target)==region.text_semantics,
                      "The visible control lost its explicit semantic source");
                const auto area=code_scope_reader_test::bounds_in(region.target,view.window());
                check(area.left>=0&&area.top>=0&&area.right<=bounds.right&&area.bottom<=bounds.bottom&&
                      area.right>area.left&&area.bottom>area.top,"Diagram text is clipped or lacks a native control");
                check((GetWindowLongPtrW(region.target,GWL_STYLE)&ES_READONLY)!=0,
                      "A reading-only diagram exposed an editable response");
                verify_text_ink(region);
            }
            if(block.concept_diagram->version==3){
                const auto field=[&](std::string_view key) {
                    const auto item=std::ranges::find(regions,key,&MathReadingRegion::key);
                    check(item!=regions.end(),"A loop diagram lost an authored field");
                    return item->target;
                };
                const auto& chart=*block.concept_diagram;
                const auto label=field(chart.node_fields(0).front().key);
                SendMessageW(GetParent(label),WM_THEMECHANGED,0,0);
                constexpr auto identifier = static_cast<LONG>(std::wstring_view(L"Contador ").size());
                verify_cpp_ink(editor,label,identifier,"i");
                if(!reader_theme::palette(label).high_contrast)
                    check(color(label,0)!=color(label,identifier),"A marked identifier recolored the surrounding phase label");
                for(std::size_t n=0;n<chart.nodes.size();++n){
                    if(!chart.nodes[n].value.empty())
                        verify_cpp_ink(editor,field(chart.node_fields(n)[1].key),0,chart.nodes[n].value);
                }
                for(std::size_t e=0;e<chart.links.size();++e){
                    if(chart.links[e].when.has_value())
                        verify_cpp_ink(editor,field(chart.link_field(e)->key),0,chart.links[e].label);
                }
                if(width==1120 && scale==100)
                    verify_branch_ink(GetParent(label),field("concept-diagram/node/prueba/label"),
                        field("concept-diagram/node/prueba/value"),field("concept-diagram/link/prueba/cuerpo/label"),
                        field("concept-diagram/link/prueba/salida/label"));
                const auto port=[&](std::string_view id) {
                    const auto node=std::ranges::find(regions,"concept-diagram/node/"+std::string(id)+"/label",&MathReadingRegion::key);
                    check(node!=regions.end(),"Missing colored node");
                    return code_scope_reader_test::bounds_in(node->target,view.window());
                };
                auto body=port("cuerpo"),exit=port("salida"),condition=port("prueba"),update=port("incremento");
                check(condition.bottom<=body.top&&body.bottom<=update.top,"Loop phases changed vertical order");
                if(width==1120)check(body.right<=exit.left,"False branch overlaps the loop body");
                else check(body.bottom<=exit.top,"Narrow flowchart overlaps its branch labels");
                continue;
            }
            if(block.concept_diagram->version==2){
                verify_flow(*block.concept_diagram,regions);
                check(JsonObject::Parse(wide(view.answers_json())).Size()==0,"Flowchart created an answer");
                continue;
            }
            const auto first=code_scope_reader_test::bounds_in(regions[1].target,view.window());
            const auto last_key=block.concept_diagram->node_fields(count-1).front().key;
            const auto last=std::ranges::find(regions,last_key,&MathReadingRegion::key);
            check(last!=regions.end(),"Missing last node");
            const auto end=code_scope_reader_test::bounds_in(last->target,view.window());
            if(width==1120)check(end.left>=first.right,"Wide diagram did not arrange its connected nodes horizontally");
            else check(end.top>=first.bottom,"Narrow diagram did not stack its connected nodes vertically");
            for(std::size_t node=0;node<count;++node){
                const auto surface=block.concept_diagram->nodes[node].kind=="console"
                    ?reader_theme::Surface::compiler_output:reader_theme::Surface::card;
                LOGBRUSH brush{};
                check(GetObjectW(reader_theme::brush(surface),sizeof(brush),&brush)==sizeof(brush),
                      "Cannot inspect native diagram surface");
                for(const auto& field:block.concept_diagram->node_fields(node)){
                    const auto item=std::ranges::find(regions,field.key,&MathReadingRegion::key);
                    check(item!=regions.end()&&reader_theme::background(item->target)==brush.lbColor,
                          "Diagram node did not use its authored native surface");
                }
            }
            std::vector<HWND> arrows;
            EnumChildWindows(view.window(),[](HWND item,LPARAM data)->BOOL{
                if(_wcsicmp(code_scope_reader_test::window_class(item).c_str(),L"Static")==0&&
                    (GetWindowLongPtrW(item,GWL_STYLE)&SS_TYPEMASK)==SS_OWNERDRAW)
                    reinterpret_cast<std::vector<HWND>*>(data)->push_back(item);
                return TRUE;
            },reinterpret_cast<LPARAM>(&arrows));
            check(arrows.size()==block.concept_diagram->links.size(),"Missing or duplicate native diagram arrows");
            const bool horizontal=width==1120;
            std::ranges::sort(arrows,[&](HWND a,HWND b){
                const auto first=code_scope_reader_test::bounds_in(a,view.window());
                const auto second=code_scope_reader_test::bounds_in(b,view.window());
                return horizontal?first.left<second.left:first.top<second.top;
            });
            for(std::size_t i=0;i<arrows.size();++i){
                const auto source_key=block.concept_diagram->node_fields(i).front().key;
                const auto next_key=block.concept_diagram->node_fields(i+1).front().key;
                const auto source=std::ranges::find(regions,source_key,&MathReadingRegion::key);
                const auto next=std::ranges::find(regions,next_key,&MathReadingRegion::key);
                check(source!=regions.end()&&next!=regions.end(),"Connection lost an authored endpoint");
                const auto before=code_scope_reader_test::bounds_in(GetParent(source->target),view.window());
                const auto after=code_scope_reader_test::bounds_in(GetParent(next->target),view.window());
                const auto connection=code_scope_reader_test::bounds_in(arrows[i],view.window());
                check(horizontal?(connection.left>=before.right&&connection.right<=after.left):
                                 (connection.top>=before.bottom&&connection.bottom<=after.top),
                      "Native arrow does not lie between its consecutive authored nodes");
                verify_arrow(arrows[i],view.window(),horizontal);
            }
            check(JsonObject::Parse(wide(view.answers_json())).Size()==0,"Diagram created a response");

        }
    }
    std::cout<<"PASS real diagram geometry, character bounds, contrast, directed arrows and read-only controls "
        <<name<<" at 75/100/150 percent, dpi="<<dpi<<" high_contrast="<<reader_theme::palette(parent).high_contrast<<"\n";
}

void run(const std::shared_ptr<windows::NarrationWorker>& backend,const std::filesystem::path& fixture_path,
         const std::filesystem::path& artifacts){
    std::filesystem::create_directories(artifacts);
    const auto bytes=state::read_bytes(std::filesystem::path(build::source_root)/"docs/examples/concept_diagram_memory_console.json");
    malformed({reinterpret_cast<const char*>(bytes.data()),bytes.size()});
    const auto lesson=windows::load_lesson(fixture_path);
    const auto metadata=windows::load_lesson_progress_metadata(fixture_path);
    check(lesson.pages.size()==3&&metadata.pages.size()==3,"QA diagram lesson has unexpected pages");
    for(std::size_t p=0;p<2;++p){
        const auto& block=lesson.pages[p].blocks.front();
        const auto& progress=metadata.pages[p].blocks.front();
        check(block.type==curriculum::BlockType::concept_diagram&&progress.type==block.type&&
              block.concept_diagram&&progress.concept_diagram==block.concept_diagram&&
              progress.stable_id==block.stable_id,"Full and progress loaders disagree on a diagram");
    }
    // Keep this test's window and state isolated from every published lesson.
    Fixture f(backend,false,true,true,"es",lesson,true,0,true);
    // The host destroys the editable comparison field with its other children.
    const auto editor=CreateWindowExW(0,MSFTEDIT_CLASS,L"",WS_CHILD|ES_MULTILINE,
        0,0,400,80,f.host,nullptr,GetModuleHandleW(nullptr),nullptr);
    check(editor!=nullptr,"Cannot create the native C++ editor color reference");
    reader_theme::apply(editor,reader_theme::Surface::compiler_editor);
    visual(f.host,editor,lesson.pages[0].blocks[0],artifacts,"memoria");
    visual(f.host,editor,lesson.pages[1].blocks[0],artifacts,"flujo");
    visual(f.host,editor,lesson.pages[2].blocks[1],artifacts,"ramas-for");
    visual(f.host,editor,lesson.pages[2].blocks[2],artifacts,"flujo-con-rombo");
    check(lesson_page_state(f.view).can_next,"The example is being treated as a required puzzle");
    const auto first_fields=lesson.pages[0].blocks[0].concept_diagram->reading_fields();
    auto regions=lesson_reading_regions(f.view);
    std::vector<std::string> actual;
    for(const auto& region:regions)if(region.key.find("/concept-diagram/")!=std::string::npos){
        check(!region.is_exercise&&region.solved&&region.target,"Diagram region incorrectly participates in a puzzle");
        actual.push_back(region.source_text);
    }
    std::vector<std::string> expected;
    for(const auto& field:first_fields)expected.push_back(field.text);
    check(actual==expected,"The lesson reader changed authored diagram order or repeated a decorative label");
    f.page(1);
    check(!lesson_page_state(f.view).can_next,"A diagram bypassed the real adjacent unanswered puzzle");
    SendMessageW(child(f.view,1120),BM_CLICK,0,0);
    SendMessageW(child(f.view,1103),BM_CLICK,0,0);
    const auto& puzzle=lesson.pages[1].blocks[1];
    wait([&]{const auto response=state::get_response(read_lesson_state(f.view),lesson,puzzle);
        return response&&response->correct;},"real adjacent choice answer");
    f.reader->pause();
    const auto saved=state::get_response(read_lesson_state(f.view),lesson,puzzle);
    check(saved&&saved->correct&&lesson_page_state(f.view).can_next,"The real choice did not unlock the page");
    check(navigate_lesson_view(f.view,2),"The solved choice did not open the loop example");
    verify_step_card(editor,f.view,*lesson.pages[2].blocks.at(3).simulation);
    verify_annotated_header(editor,f.view,*lesson.pages[2].blocks.at(4).simulation);
    f.page(0);
    f.reader->toggle();
    wait([&]{const auto s=f.snapshot();return s.playing&&s.index<s.segments.size()&&
        s.segments[s.index].region.find("/concept-diagram/")!=std::string::npos&&s.offset>80;},
        "real diagram narration playback",180000);
    f.reader->pause();
    const auto paused=f.snapshot();
    check(!paused.playing&&!paused.allocated,"Diagram reader pause did not release playback");
    f.reader.reset();
    check(flush_lesson_view(f.view),"Cannot flush isolated diagram lesson");
    DestroyWindow(f.view);f.view=nullptr;
    f.view=create_lesson_view(f.host,f.environment,lesson);
    check(f.view!=nullptr,"Cannot reopen isolated diagram lesson");
    MoveWindow(f.view,0,0,980,720,TRUE);
    f.reader=std::make_unique<LessonReader>(f.view,f.environment,backend,[]{});
    f.ready();
    const auto restored=f.snapshot();
    const auto retained=state::get_response(read_lesson_state(f.view),lesson,puzzle);
    check(!restored.playing&&!restored.allocated&&restored.key==paused.key&&
          restored.index==paused.index&&restored.offset==paused.offset,
          "Diagram reading bookmark was not restored without autoplay");
    check(retained&&retained->correct&&retained->raw_json==saved->raw_json&&
          retained->selected==saved->selected,"Reopening the diagram altered the adjacent real response");
    check(lesson_page_state(f.view).can_next,"The restored diagram blocked navigation");
    std::cout<<"PASS full/progress loader rejection, exact native reading order, real choice gate, audio pause/reopen and response preservation\n";
}
} // namespace concept_diagram_reader_test
