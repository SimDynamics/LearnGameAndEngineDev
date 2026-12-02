#pragma once
// Included beside the other focused reader tests, after the shared real-player
// helpers. This owns only a temporary profile and screenshots of native HWNDs.
namespace code_scope_reader_test {
constexpr std::string_view owner="u3l4_alcance_codigo_en_recuadros";
constexpr std::string_view reading_owner="u3l4_alcance_bolsas";
constexpr std::string_view note_owner="u3l4_limites_nombre_bolsas";
constexpr std::array<std::string_view,6> node_keys{"main","fichas","if","bolsas","salida","return"};
constexpr std::array<std::string_view,6> node_sources{"Cuerpo de main","const int fichas = 8;",
    "if (fichas >= 4)","const int bolsas = fichas / 4;","std::cout << bolsas;","return 0;"};

void reject_invalid_presentations(std::string_view source){
    using namespace winrt::Windows::Data::Json;
    const auto serialized=utf8(JsonObject::Parse(wide(source)).Stringify());
    // Prove the JSON serializer itself has not broken an existing curricular
    // contract before testing independent mutations of the new metadata.
    (void)windows::parse_lesson_json(serialized);(void)windows::parse_lesson_progress_metadata(serialized);
    const auto reject=[&](std::string_view name,const std::function<void(JsonObject)>& mutate,std::string_view reason){
        const auto root=JsonObject::Parse(wide(serialized));mutate(root.GetNamedObject(L"codeScopePresentations").GetNamedArray(L"entries").GetObjectAt(0));
        const auto bytes=utf8(root.Stringify());
        for(const bool metadata:{false,true}){bool rejected=false;
            try{if(metadata)(void)windows::parse_lesson_progress_metadata(bytes);else(void)windows::parse_lesson_json(bytes);}
            catch(const std::exception& error){rejected=std::string_view(error.what()).find(reason)!=std::string_view::npos;}
            check(rejected,"Invalid code-scope "+std::string(name)+(metadata?" survived the metadata loader":" survived the full loader"));
        }
    };
    reject("source fingerprint",[](JsonObject entry){entry.GetNamedObject(L"root").GetNamedArray(L"children").GetObjectAt(0)
        .Insert(L"sourceSha256",JsonValue::CreateStringValue(winrt::to_hstring(std::string(64,'0'))));},"Code scope source text fingerprint is stale");
    reject("foreign owner",[](JsonObject entry){entry.Insert(L"block",JsonValue::CreateStringValue(L"qa_foreign_scope_owner"));},"Code scope presentation requires an active block owner");
    reject("pointer outside representation",[](JsonObject entry){entry.GetNamedObject(L"root").GetNamedArray(L"children").GetObjectAt(0)
        .Insert(L"source",JsonValue::CreateStringValue(L"/responses/0/options/0/label"));},"Code scope source field does not exist");
    reject("duplicate node",[](JsonObject entry){entry.GetNamedObject(L"root").GetNamedArray(L"children").GetObjectAt(1)
        .Insert(L"id",JsonValue::CreateStringValue(L"fichas"));},"Code scope node IDs must be unique stable identifiers");
    reject("multiline node",[](JsonObject entry){entry.GetNamedObject(L"root").Insert(L"title",JsonValue::CreateStringValue(L"Cuerpo de main\nSegunda línea"));},
        "Code scope titles and instructions must be complete nonblank physical lines");
    std::cout<<"PASS code-scope loader boundaries: 5 independent malformed presentations rejected by full and metadata loading\n";
}

std::wstring window_class(HWND window){wchar_t name[128]{};GetClassNameW(window,name,128);return name;}
std::size_t canvases(HWND parent){std::size_t result=0;EnumChildWindows(parent,[](HWND item,LPARAM data)->BOOL{
    if(window_class(item)==L"LearnGameAndEngineDev.MathCanvas")++*reinterpret_cast<std::size_t*>(data);return TRUE;
},reinterpret_cast<LPARAM>(&result));return result;}
RECT bounds_in(HWND child,HWND parent){RECT result{};check(GetWindowRect(child,&result)!=0,"Cannot measure native code-scope HWND");
    MapWindowPoints(nullptr,parent,reinterpret_cast<POINT*>(&result),2);return result;}

void capture_png(HWND window,const std::filesystem::path& destination){
    RECT area{};GetClientRect(window,&area);check(area.right>0&&area.bottom>0,"Cannot capture an empty code scope");
    const auto screen=GetDC(window),dc=CreateCompatibleDC(screen);BITMAPINFO info{};
    info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=area.right;info.bmiHeader.biHeight=-area.bottom;
    info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;void* pixels=nullptr;
    const auto bitmap=CreateDIBSection(screen,&info,DIB_RGB_COLORS,&pixels,nullptr,0);ReleaseDC(window,screen);
    check(dc&&bitmap&&pixels,"Cannot allocate the native code-scope capture");const auto old=SelectObject(dc,bitmap);
    struct Cleanup{HDC dc;HBITMAP bitmap;HGDIOBJ old;~Cleanup(){SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);}} cleanup{dc,bitmap,old};
    FillRect(dc,&area,static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
    check(PrintWindow(window,dc,PW_CLIENTONLY)!=0,"PrintWindow failed for the real nested-code control");
    // Explicit child printing works for an off-screen hidden QA root as well;
    // the real RichEdit documents and container painters supply these pixels.
    SendMessageW(window,WM_PRINT,reinterpret_cast<WPARAM>(dc),PRF_CLIENT|PRF_CHILDREN|PRF_ERASEBKGND);
    const auto stride=static_cast<UINT>(area.right)*4,bytes=stride*static_cast<UINT>(area.bottom);
    auto* values=static_cast<BYTE*>(pixels);for(UINT at=3;at<bytes;at+=4)values[at]=255;
    const auto colors=std::span(static_cast<const std::uint32_t*>(pixels),bytes/4);
    check(std::ranges::any_of(colors,[&](std::uint32_t value){return value!=colors.front();}),"Native code-scope capture is blank");
    Microsoft::WRL::ComPtr<IWICImagingFactory> factory;Microsoft::WRL::ComPtr<IWICStream> stream;
    Microsoft::WRL::ComPtr<IWICBitmapEncoder> encoder;Microsoft::WRL::ComPtr<IWICBitmapFrameEncode> frame;
    winrt::check_hresult(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(factory.GetAddressOf())));
    winrt::check_hresult(factory->CreateStream(stream.GetAddressOf()));
    winrt::check_hresult(stream->InitializeFromFilename(destination.c_str(),GENERIC_WRITE));
    winrt::check_hresult(factory->CreateEncoder(GUID_ContainerFormatPng,nullptr,encoder.GetAddressOf()));
    winrt::check_hresult(encoder->Initialize(stream.Get(),WICBitmapEncoderNoCache));
    winrt::check_hresult(encoder->CreateNewFrame(frame.GetAddressOf(),nullptr));winrt::check_hresult(frame->Initialize(nullptr));
    winrt::check_hresult(frame->SetSize(area.right,area.bottom));WICPixelFormatGUID format=GUID_WICPixelFormat32bppBGRA;
    winrt::check_hresult(frame->SetPixelFormat(&format));check(IsEqualGUID(format,GUID_WICPixelFormat32bppBGRA),"PNG encoder changed native capture format");
    winrt::check_hresult(frame->WritePixels(area.bottom,stride,bytes,values));winrt::check_hresult(frame->Commit());winrt::check_hresult(encoder->Commit());
}

std::vector<LessonReadingRegion> scope_regions(HWND view,std::size_t block){
    std::vector<LessonReadingRegion> result;for(const auto& region:lesson_reading_regions(view))
        if(region.block_index==block&&region.key.find("/code-scope/0/")!=std::string::npos)result.push_back(region);
    check(result.size()==6,"Nested code must expose its title and five visible source lines exactly once");
    check(std::ranges::none_of(result,[](const auto& region){return region.key.find("/description")!=std::string::npos;}),
        "The alternate description was added to the visible code-scope reading script");
    for(std::size_t i=0;i<node_keys.size();++i){const auto& region=result[i];
        check(region.key.ends_with(std::string("/code-scope/0/")+std::string(node_keys[i]))&&region.source_text==node_sources[i]
            &&edit_text(region.target)==node_sources[i],"Nested code source or its native reading order changed");
        check(region.math_mode=="text"&&region.text_semantics&&region.text_semantics->source==node_sources[i],
            "A literal code scope entered mathematical inference or lost explicit source semantics");
        const auto& spans=region.text_semantics->spans;
        check(region.silent_code==(i>0),"A nested scope confused code with its audible title");
        if(i==0)check(spans.empty(),"The main caption stopped being ordinary prose");
        else check(spans.size()==1&&spans.front().start==0&&spans.front().end==wide(region.source_text).size()
            &&spans.front().text==node_sources[i]&&spans.front().role==curriculum::SemanticRole::cpp
            &&spans.front().reading==curriculum::SemanticReading::technical,"C++ scope nodes lost their complete technical spans");
    }
    return result;
}

void inspect_layout(HWND view,HWND host,const curriculum::Lesson& lesson,std::size_t block,
                    int width_dip,int height_dip,int scale,const std::filesystem::path& png){
    const auto dpi=GetDpiForWindow(host);check(dpi>0,"Windows returned no native DPI");
    const auto px=[&](int dip){return MulDiv(dip,static_cast<int>(dpi),96);};
    // The hidden QA host has no window chrome or overlapped tracking limits.
    // Size its actual client directly; the lesson and its child controls are real HWNDs.
    check(SetWindowPos(host,nullptr,0,0,px(width_dip),px(height_dip),SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE)!=0,
        "Cannot resize the native QA window");
    RECT client{};check(GetClientRect(host,&client)!=0,"Cannot read the native QA client");
    std::cout<<"CODE_SCOPE_VIEWPORT requested_logical="<<width_dip<<'x'<<height_dip
        <<" requested_pixels="<<px(width_dip)<<'x'<<px(height_dip)<<" actual_client="<<client.right<<'x'<<client.bottom
        <<" measured_dpi="<<dpi<<" style="<<static_cast<DWORD>(GetWindowLongPtrW(host,GWL_STYLE))
        <<" ex_style="<<static_cast<DWORD>(GetWindowLongPtrW(host,GWL_EXSTYLE))<<'\n';
    check(client.right==px(width_dip)&&client.bottom==px(height_dip),"Native QA client has unexpected physical dimensions");
    const auto course=lesson.id.substr(0,lesson.id.find("__"));
    update_lesson_preferences(view,[&](state::StateData& data){appearance::save_course_text_scale(data,course,false,scale);});
    MoveWindow(view,0,0,client.right,client.bottom,TRUE);pump();
    const auto regions=scope_regions(view,block);const auto root=GetParent(regions[0].target),inner=GetParent(regions[2].target);
    RECT root_area{};check(IsWindow(root)&&GetClientRect(root,&root_area)!=0&&root_area.right>0&&root_area.bottom>0,
        "Cannot capture an empty or detached native code scope");
    std::cout<<"CODE_SCOPE_LAYOUT logical="<<width_dip<<'x'<<height_dip<<" text_scale="<<scale<<" measured_dpi="<<dpi
        <<" client_pixels="<<client.right<<'x'<<client.bottom<<" scope_pixels="<<root_area.right<<'x'<<root_area.bottom
        <<" reference_4k_250_equivalent="<<(width_dip==1536)<<" physical_240dpi_observed="<<(dpi==240)
        <<" screenshot="<<png.string()<<" human_visual_acceptance=false\n";
    // Preserve the actual pixels before asserting layout, font or border details.
    capture_png(root,png);
    check(window_class(root)==L"LearnGameAndEngineDev.MathContent"&&window_class(inner)==L"LearnGameAndEngineDev.MathContent"
        &&GetParent(inner)==root&&GetParent(regions[1].target)==root&&GetParent(regions[5].target)==root
        &&GetParent(regions[3].target)==inner&&GetParent(regions[4].target)==inner,
        "Native code HWNDs no longer express main/if containment without color");
    check(GetParent(regions.front().target)==root&&canvases(child(view,1005+static_cast<int>(block)*100))==0,
        "The explicit code scope retained a geometric canvas or detached its title");
    const auto in_view=bounds_in(root,view),inner_area=bounds_in(inner,root);
    check(in_view.left>=0&&in_view.right<=client.right,"The code scope extends beyond the minimum reader width");
    const auto first_outer=bounds_in(regions[1].target,root),last_outer=bounds_in(regions[5].target,root);
    check(first_outer.left==last_outer.left,"The instructions before and after if lost their common main-body alignment");
    if(width_dip==1536){RECT available{};GetClientRect(child(view,1005+static_cast<int>(block)*100),&available);
        check(root_area.right*2<available.right,"The short authored code scope still expands across the wide reader instead of fitting its content");
    }
    check(inner_area.left>0&&inner_area.top>0&&inner_area.right<root_area.right&&inner_area.bottom<root_area.bottom,
        "The inner code scope touches or escapes the outer border");
    LONG previous_bottom=0,total_text_height=0;
    for(std::size_t i=0;i<regions.size();++i){const auto& region=regions[i];const auto parent=GetParent(region.target);
        RECT parent_area{};GetClientRect(parent,&parent_area);const auto local=bounds_in(region.target,parent),absolute=bounds_in(region.target,root);
        check(local.left>0&&local.top>0&&local.right<parent_area.right&&local.bottom<parent_area.bottom,
            "A native scope source touches or clips its container border");
        check(absolute.top>=previous_bottom,"Nested code lines overlap or appear in another visual order");previous_bottom=absolute.bottom;
        total_text_height+=local.bottom-local.top;
        if(i>0){
            check(SendMessageW(region.target,EM_GETLINECOUNT,0,0)==1,"A requested code instruction is clipped or wraps in the required viewport");
            const auto format=character_format(region.target,0);check(std::wstring_view(format.szFaceName)==reader_theme::code_font_face(),
                "A code-scope line lost the code reader's monospace font");
            int numerator=0,denominator=0;SendMessageW(region.target,EM_GETZOOM,reinterpret_cast<WPARAM>(&numerator),reinterpret_cast<LPARAM>(&denominator));
            check((scale==100&&numerator==0&&denominator==0)||(denominator>0&&numerator*100==scale*denominator),
                "A nested source ignored the actual reader text-scale preference");
            const auto source=wide(region.source_text);POINTL last{},after{};SendMessageW(region.target,EM_POSFROMCHAR,reinterpret_cast<WPARAM>(&last),source.size()-1);
            SendMessageW(region.target,EM_POSFROMCHAR,reinterpret_cast<WPARAM>(&after),source.size());
            RECT text_area{};SendMessageW(region.target,EM_GETRECT,0,reinterpret_cast<LPARAM>(&text_area));
            check(last.x>=text_area.left&&last.x<text_area.right&&last.y>=text_area.top&&last.y<text_area.bottom&&after.x<=text_area.right,
                "The last character of a complete code instruction is outside its native text viewport");
        }
    }
    check(root_area.bottom<=total_text_height+px(160),"The code scope retained a large geometry-sized empty canvas");
    for(const auto container:{root,inner}){RECT area{};GetClientRect(container,&area);const auto screen=GetDC(container),dc=CreateCompatibleDC(screen);
        const auto bitmap=CreateCompatibleBitmap(screen,area.right,area.bottom);ReleaseDC(container,screen);check(dc&&bitmap,"Cannot measure native scope border ink");
        const auto old=SelectObject(dc,bitmap);SendMessageW(container,WM_PRINTCLIENT,reinterpret_cast<WPARAM>(dc),PRF_CLIENT);
        const auto border=GetPixel(dc,area.right/2,0);SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);
        check(border==reader_theme::palette(container).outline,"Nested scope border no longer uses neutral reader outline ink");
    }
}

void verify_editorial_feedback_origins(){
    const std::map<std::string,EditorialFeedbackField> fields{
        {"/feedback/correct",{"Correcto original.","Correcto actual: 🧰 conserva la posición."}},
        {"/feedback/incorrect",{"Incorrecto original.","Revisa el alcance actual."}}
    };
    for(const auto& [path,field]:fields){
        // The same phrase outside its authenticated field remains dynamic text.
        const auto prefix=field.original+" | ";const auto whole=prefix+field.original;
        const std::array<SemanticFieldOrigin,1> origins{{{path,wide(prefix).size(),wide(whole).size()}}};
        const auto result=present_editorial_feedback(whole,origins,fields);
        check(result.text==prefix+field.current&&result.origins.size()==1&&result.origins.front().path==path&&
            result.origins.front().start==wide(prefix).size()&&result.origins.front().end==wide(result.text).size(),
            "Editorial feedback changed an unowned repeated phrase or lost exact UTF-16 origins");
    }
    const auto generated=present_editorial_feedback("Incorrecto original.",{},fields);
    check(generated.text=="Incorrecto original."&&generated.origins.empty(),
        "A global editorial field replaced generated guidance without any authenticated source origin");
    const auto rejects=[&](std::string_view source,const SemanticFieldOrigin& origin){
        bool rejected=false;const std::array<SemanticFieldOrigin,1> origins{{origin}};
        try{(void)present_editorial_feedback(source,origins,fields);}
        catch(const std::invalid_argument&){rejected=true;}
        check(rejected,"Editorial feedback accepted a misattributed source or a split surrogate range");
    };
    rejects("Incorrecto original.",{ "/feedback/correct",0,wide("Incorrecto original.").size()});
    rejects("x🧰y",{"/feedback/correct",2,3});
    std::cout<<"PASS editorial feedback origins: current correct/incorrect wording, untouched dynamic repeats, UTF-16 relocation and malformed-origin rejection\n";
}

std::string alternate_description(HWND window){
    Microsoft::WRL::ComPtr<IAccessible> accessible;
    winrt::check_hresult(AccessibleObjectFromWindow(window,static_cast<DWORD>(OBJID_CLIENT),
        IID_IAccessible,reinterpret_cast<void**>(accessible.GetAddressOf())));
    VARIANT child_id{};child_id.vt=VT_I4;child_id.lVal=CHILDID_SELF;
    BSTR description=nullptr;const auto result=accessible->get_accDescription(child_id,&description);
    const auto source=description?utf8(std::wstring_view(description,SysStringLen(description))):std::string{};
    SysFreeString(description);winrt::check_hresult(result);return source;
}

void verify_single_scope_plan(const LessonReaderSnapshot& planned,std::size_t block){
    std::vector<const LessonReaderSegmentSnapshot*> visible;
    for(const auto& segment:planned.segments)
        if(segment.block==block&&segment.region.find("/code-scope/0/")!=std::string::npos)visible.push_back(&segment);
    check(visible.size()==1&&visible.front()->region.ends_with("/code-scope/0/main")&&visible.front()->source==node_sources[0],
        "The exercise scope must narrate its title once and omit all five visible program lines");
}

HWND optional_child(HWND parent,int id){
    struct Search{int id;HWND result=nullptr;} value{id};
    EnumChildWindows(parent,[](HWND item,LPARAM data)->BOOL{auto& search=*reinterpret_cast<Search*>(data);
        if(GetDlgCtrlID(item)==search.id){search.result=item;return FALSE;}return TRUE;
    },reinterpret_cast<LPARAM>(&value));return value.result;
}

std::vector<const curriculum::CodeScopeNode*> flattened_scope(const curriculum::CodeScopeNode& root){
    std::vector<const curriculum::CodeScopeNode*> result;
    const std::function<void(const curriculum::CodeScopeNode&)> visit=[&](const auto& node){
        result.push_back(&node);for(const auto& child:node.children)visit(child);
    };visit(root);return result;
}

struct CodeInk {
    std::string key,source;std::vector<COLORREF> colors;
};
std::vector<CodeInk> code_ink(HWND view) {
    std::vector<CodeInk> result;std::set<COLORREF> palette;
    for(const auto& region:lesson_reading_regions(view))if(region.silent_code) {
        check(region.key.find("/code-scope/")!=std::string::npos&&region.target,
            "A silent code region is not an actual authored scope control");
        const auto visible=edit_text(region.target);const auto source=wide(visible);
        check(visible==region.source_text,"A scope changed its displayed code bytes or indentation");
        CodeInk ink{region.key,region.source_text,{}};
        for(std::size_t at=0;at<source.size();++at) {
            const auto format=character_format(region.target,static_cast<LONG>(at));
            ink.colors.push_back(format.crTextColor);
            if(!iswspace(source[at])) {
                check(std::wstring_view(format.szFaceName)==reader_theme::code_font_face(),
                    "A permanently colored scope line lost its code font");
                palette.insert(format.crTextColor);
            }
        }
        result.push_back(std::move(ink));
    }
    if(!result.empty())check(palette.size()>1,"Code scopes lost their syntax palette before narration starts");
    return result;
}
void unchanged_code_ink(HWND view,const std::vector<CodeInk>& expected,std::string_view phase) {
    const auto actual=code_ink(view);
    check(actual.size()==expected.size(),"A reader action removed or invented a silent code scope");
    for(std::size_t at=0;at<actual.size();++at)
        check(actual[at].key==expected[at].key&&actual[at].source==expected[at].source&&actual[at].colors==expected[at].colors,
            "Narration changed permanently lit syntax or indentation during "+std::string(phase));
}
void no_silent_cursor(HWND view,const LessonReaderSnapshot& planned) {
    const auto regions=lesson_reading_regions(view);
    for(const auto& part:planned.segments)check(std::ranges::none_of(regions,[&](const auto& region){
        return region.silent_code&&region.key==part.region;
    }),"A silent program line remained in the voice plan or cursor sequence");
}

struct CurrentScope {
    std::string_view owner,title,legacy_code;std::size_t prose_nodes;
};
void verify_current_scope(HWND view,const curriculum::Lesson& lesson,const LessonReaderSnapshot& planned,
        const std::shared_ptr<windows::NarrationWorker>& backend,const CurrentScope& expected) {
    const auto position=identity_position(lesson,expected.owner);const auto& block=lesson.pages[position.page].blocks[position.block];
    check(block.code_scope_presentations.size()==1,"The current scope lost its unique published projection");
    const auto& scope=block.code_scope_presentations.front();const auto nodes=flattened_scope(scope.root);
    const auto all=lesson_reading_regions(view);std::vector<LessonReadingRegion> regions;
    for(const auto& region:all)if(region.block_index==position.block&&region.key.find("/code-scope/0/")!=std::string::npos)regions.push_back(region);
    check(nodes.size()==regions.size()&&nodes.front()->text==expected.title,
        "The current scope changed its authentic title or complete visual node order");
    std::size_t prose=0,segments=0,last=0;std::string complete_code;
    for(std::size_t at=0;at<nodes.size();++at) {
        const auto& node=*nodes[at];const auto& region=regions[at];
        check(region.key.ends_with("/code-scope/0/"+node.key)&&region.source_text==node.text&&region.silent_code==node.code,
            "A current scope changed a visible source or confused code with explanatory prose");
        std::vector<std::size_t> indices;
        for(std::size_t i=0;i<planned.segments.size();++i)if(planned.segments[i].region==region.key)indices.push_back(i);
        if(node.code) {
            check(indices.empty(),"A current program fragment was narrated despite its silent code role");
            if(scope.read_only){check(node.source_path=="/code","A current reading program borrowed another field");complete_code+=node.text;}
            continue;
        }
        const auto wanted=backend->plan(region.source_text,"es",{},region.reading_context,region.math_mode,
            windows::NarrationOutputDataPolicy::current,region.text_semantics);
        check(!wanted.empty()&&indices.size()==wanted.size()&&(!prose||indices.front()>last),
            "A current title or explanation was omitted, duplicated or read out of visible order");
        for(std::size_t i=0;i<wanted.size();++i) {
            const auto& have=planned.segments[indices[i]];
            check(have.source==wanted[i].text&&have.spoken==wanted[i].spoken&&have.start==wanted[i].start&&have.end==wanted[i].end,
                "A program mention inside a real explanation lost its source-bound narration");
        }
        ++prose;segments+=indices.size();last=indices.back();
    }
    check(prose==expected.prose_nodes,"The current scope lost its exact title-and-explanations count");
    if(scope.read_only)check(complete_code==block.code,"The silent code projection lost a brace, blank line or indentation");
    for(const auto& consumed:scope.consumed_blocks) {
        const auto note=identity_position(lesson,consumed);
        check(std::ranges::none_of(all,[&](const auto& region){return region.block_index==note.block;}),
            "An explanation remained duplicated outside its authored scope");
    }
    std::cout<<"PASS current code scope owner="<<expected.owner<<" prose_sources="<<prose
        <<" voice_segments="<<segments<<" code_narration=0 full_visual_sources=true\n";
}
void solve_scope_prerequisites(HWND view,const curriculum::Lesson& lesson,std::size_t page,std::size_t before) {
    check(lesson_page_state(view).index==page,"The scope prerequisite traversal skipped a page");
    for(std::size_t block=0;block<std::min(before,lesson.pages[page].blocks.size());++block) {
        const auto& goal=lesson.pages[page].blocks[block];
        if(goal.type==curriculum::BlockType::multiple_choice) {
            check(goal.correct_index.has_value(),"A current scope prerequisite lost its published answer");
            SendMessageW(child(view,1020+static_cast<int>(block)*100+static_cast<int>(*goal.correct_index)*2),BM_CLICK,0,0);
        }else if(goal.type==curriculum::BlockType::output_prediction||goal.type==curriculum::BlockType::fill_code) {
            check(!goal.answers.empty(),"A current scope prerequisite lost its published text answer");
            const auto edit=child(view,1002+static_cast<int>(block)*100);CHARRANGE range{0,-1};
            SendMessageW(edit,EM_EXSETSEL,0,reinterpret_cast<LPARAM>(&range));
            const auto answer=wide(goal.answers.front());SendMessageW(edit,EM_REPLACESEL,TRUE,reinterpret_cast<LPARAM>(answer.c_str()));
        }else continue;
        const auto action=child(view,1003+static_cast<int>(block)*100);
        check(IsWindowEnabled(action),"A real prerequisite answer did not enable Check");
        SendMessageW(action,BM_CLICK,0,0);pump();
        const auto response=state::get_response(read_lesson_state(view),lesson,goal);
        check(response&&response->correct,"A scope prerequisite was not solved through its native controls");
    }
}
state::StateData without_narration(state::StateData data) {
    data.preferences.erase(std::string(narration::resume_domain));return data;
}
void scope_reader_key(Fixture& fixture,UINT key) {
    // Dispatch only to this test's own HWND. It is visible off screen without
    // activation because production correctly rejects shortcuts to hidden UI.
    check(SetWindowPos(fixture.host,nullptr,-32000,-32000,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_SHOWWINDOW)!=FALSE,
        "Cannot expose the isolated off-screen reader to its own shortcuts");
    KeyboardStateScope keyboard;MSG message{};message.hwnd=fixture.view;message.message=WM_KEYDOWN;message.wParam=key;message.lParam=1;
    check(fixture.reader->dispatch_shortcut(message),"The actual current-scope reader rejected its native shortcut");
}
struct PreviousScopePart {LessonReadingRegion region;windows::NarrationSegment sentence;};
struct PreviousScopePlan {
    std::vector<PreviousScopePart> parts;std::string key,page;narration::SemanticPlanProof proof;
};
PreviousScopePlan previous_scope_plan(HWND view,const std::shared_ptr<windows::NarrationWorker>& backend) {
    PreviousScopePlan previous;previous.page=lesson_page_state(view).narration_page_identity;
    std::vector<windows::NarrationSegment> script;std::set<std::string> owners;
    // Reconstruct exactly f0's public-source planner. This is a compatibility
    // fixture, not a claim that an old binary played or heard these recordings.
    for(const auto& region:lesson_reading_regions(view)) {
        const auto sentences=backend->plan(region.source_text,"es",{},region.reading_context,region.math_mode,
            windows::NarrationOutputDataPolicy::current,region.text_semantics,windows::NarrationSemanticPolicy::current,false,"ef_dora");
        for(const auto& sentence:sentences){script.push_back(sentence);previous.parts.push_back({region,sentence});}
        const auto owner=region.anchor.empty()?region.key:region.anchor;
        if(!sentences.empty()&&owners.insert(owner).second)
            previous.proof.regions.push_back({owner,region.source_text,region.reading_context,region.math_mode,region.text_semantics});
    }
    check(!script.empty(),"The authenticated old scope script is empty");
    previous.key=backend->identity(previous.page,"es","ef_dora",script,{},"KOKORO");return previous;
}
narration::HeardPrefix previous_code_preview(HWND view,const PreviousScopePart& part,
        const std::shared_ptr<windows::NarrationWorker>& backend,const std::filesystem::path& cache) {
    const auto audio=backend->prepare(part.sentence,"es","ef_dora",cache/L"kokoro",0);
    LessonReaderSegmentSnapshot evidence;evidence.region=part.region.key;evidence.block=part.region.block_index;
    evidence.source=part.sentence.text;evidence.spoken=part.sentence.spoken;
    evidence.start=part.sentence.start;evidence.end=part.sentence.end;
    evidence.recording=audio.wav;evidence.duration_ms=audio.duration_ms;evidence.timings=audio.timings;
    const auto wav_hash=verify_feedback_recording(evidence);const auto page=lesson_page_state(view);
    const auto scope=(page.narration_scope.empty()?page.narration_page_identity:page.narration_scope)+
        '\0'+std::string("es")+'\0'+"ef_dora"+'\0'+"KOKORO";
    const auto identity=(part.region.anchor.empty()?part.region.key:part.region.anchor)+'\0'+part.sentence.prepared+'\0'+"0";
    std::string semantics=std::string(1,'\0')+(part.region.text_semantics?"semantic-v1":"unmarked");
    const auto semantic_field=[&](std::string_view value){semantics+=std::to_string(value.size())+':';semantics.append(value);};
    if(part.region.text_semantics) {
        const auto& value=*part.region.text_semantics;curriculum::validate_text_semantics(value);semantic_field(value.source);
        for(const auto& span:value.spans){semantic_field(std::to_string(span.start));semantic_field(std::to_string(span.end));
            semantic_field(span.text);semantic_field(curriculum::semantic_role_name(span.role));semantic_field(curriculum::semantic_reading_name(span.reading));}
    }
    // Exact f0 certificate framing, derived from this real PCM. Zero listened
    // microseconds describes an explicit preview, not fabricated playback.
    std::string material="lgaed-heard-passage-v2";
    const auto append=[&](std::string_view value){material+=std::to_string(value.size())+':';material.append(value);};
    append(scope);append(identity);append(part.region.source_text);append(part.region.reading_context);append(part.region.math_mode);
    append(semantics);append(part.sentence.text);append(part.sentence.spoken);append(std::to_string(part.sentence.start));
    append(std::to_string(part.sentence.end));append(audio.key);append(wav_hash);
    const auto duration=static_cast<std::int64_t>(std::floor(audio.duration_ms*1000.));
    check(duration>177000,"The authentic former code preview has no real offset to migrate");
    return {state::sha256(material),0,duration,std::string(narration::passage_binding)};
}
void reopen_scope_marker(Fixture& fixture,const curriculum::Lesson& lesson,const std::shared_ptr<windows::NarrationWorker>& backend,
        const PreviousScopePlan& previous,std::size_t old_index,bool with_proof,bool same_text,const std::vector<CodeInk>& ink) {
    check(old_index<previous.parts.size(),"The legacy scope bookmark is outside its exact former script");
    const auto current=fixture.snapshot();std::size_t destination=old_index;
    while(destination<previous.parts.size()&&previous.parts[destination].region.silent_code)++destination;
    check(destination<previous.parts.size(),"The legacy scope fixture has no surviving next text");
    const auto& expected=previous.parts[destination];
    const auto target=std::ranges::find_if(current.segments,[&](const auto& part){return part.region==expected.region.key&&
        part.source==expected.sentence.text&&part.start==expected.sentence.start&&part.end==expected.sentence.end;});
    check(target!=current.segments.end(),"The exact surviving legacy text is absent from the current plan");
    const auto target_index=static_cast<std::size_t>(target-current.segments.begin());
    const bool can_next=lesson_page_state(fixture.view).can_next;
    std::optional<narration::HeardPrefix> old_preview;
    if(with_proof&&!same_text&&previous.parts[old_index].region.key.ends_with("/code-scope/0/faltan_piezas")) {
        const auto& part=previous.parts[old_index];
        check(std::none_of(previous.parts.begin(),previous.parts.begin()+old_index,[&](const auto& candidate){return
            candidate.region.key==part.region.key&&candidate.sentence.prepared==part.sentence.prepared;}),
            "The real old code preview no longer names the first source occurrence");
        old_preview=previous_code_preview(fixture.view,part,backend,fixture.environment.paths.cache);
    }
    fixture.reader.reset();check(flush_lesson_view(fixture.view),"Cannot save the current scope before compatibility reopening");
    DestroyWindow(fixture.view);fixture.view=nullptr;
    state::StateStore store(fixture.environment.paths.root);auto data=store.load();const auto preserved=without_narration(data);
    auto history=narration::read_history(data);narration::Position position;
    position.segment=static_cast<std::int64_t>(old_index);position.milliseconds=177;position.heard_through=0;
    position.heard_prefix=old_preview;
    // An old cursor offset is navigation. The one real-WAV preview certificate
    // carries zero listened time; no successful response or heard PCM is invented.
    narration::Bookmark bookmark{previous.key,{},position,previous.page,with_proof?std::optional(previous.proof):std::nullopt};
    const auto slot=std::ranges::find(history.entries,previous.page,&narration::Bookmark::page);
    if(slot==history.entries.end())history.entries.push_back(bookmark);else *slot=bookmark;
    history.active_key=previous.key;history.active_owner.clear();narration::write_history(data,history);store.save(data);
    fixture.view=create_lesson_view(fixture.host,fixture.environment,lesson);check(fixture.view,"Cannot reopen a current scope from its old marker");
    MoveWindow(fixture.view,0,0,980,720,TRUE);LessonViewHooks hooks;
    hooks.before_page_change=[&](HWND){if(fixture.reader)fixture.reader->pause();};
    hooks.content_changed=[&](HWND){if(fixture.reader)fixture.reader->content_changed();};
    hooks.feedback_changed=[&](HWND,std::size_t block,bool correct){if(fixture.reader)fixture.reader->feedback(block,correct);};
    hooks.validate_math=[backend](std::string_view block,std::string_view answer,std::string_view locale,std::stop_token stop){return backend->validate_math(block,answer,locale,stop);};
    set_lesson_view_hooks(fixture.view,std::move(hooks));unchanged_code_ink(fixture.view,ink,"historical reopen before reader");
    fixture.reader=std::make_unique<LessonReader>(fixture.view,fixture.environment,backend,[]{});
    wait([&]{return fixture.snapshot().planned;},"authenticated previous code-scope marker migration",180000);
    const auto migrated=fixture.snapshot();
    check(migrated.key==current.key&&migrated.key!=previous.key&&migrated.index==target_index&&
        migrated.offset==(same_text?177:0)&&!migrated.playing&&!migrated.allocated&&!migrated.finished&&migrated.heard_through==0,
        "An old scope cursor skipped the next text, changed a compatible offset or invented playback credit");
    const auto actual=read_lesson_state(fixture.view);const auto adopted=narration::read_history(actual);
    const auto saved=std::ranges::find(adopted.entries,migrated.key,&narration::Bookmark::key);
    check(saved!=adopted.entries.end()&&!saved->position.heard_prefix&&adopted.entries.size()==history.entries.size()&&
        std::ranges::none_of(adopted.entries,[&](const auto& item){return item.key==previous.key;}),
        "A removed code passage retained listening evidence or duplicated the bounded bookmark");
    check(without_narration(actual)==preserved&&lesson_page_state(fixture.view).can_next==can_next,
        "Migrating an old code cursor changed answers, page gates or unrelated saved state");
    unchanged_code_ink(fixture.view,ink,"historical marker migration");no_silent_cursor(fixture.view,migrated);
    std::cout<<"PASS legacy scope marker proof="<<with_proof<<" same_text="<<same_text
        <<" source="<<previous.parts[old_index].region.key<<" destination="<<expected.region.key
        <<" offset="<<migrated.offset<<" real_zero_preview="<<old_preview.has_value()<<" credited_audio=false\n";
}
void current_scope_reading(const std::shared_ptr<windows::NarrationWorker>& backend,const std::filesystem::path& fixture_root,
        const std::filesystem::path& artifacts) {
    const auto directory=fixture_root/"current-reading/content/es/programming/cpp_fundamentals/edition_es_1__expresiones_y_decisiones";
    const std::array<std::string_view,2> names{"lesson_alternativas_y_fronteras.json","lesson_decisiones_compuestas_y_pruebas.json"};
    for(std::size_t item=0;item<names.size();++item) {
        const auto path=directory/names[item];const auto original=state::read_bytes(path);const auto lesson=windows::load_lesson(path);
        const std::vector<CurrentScope> scopes=item==0?std::vector<CurrentScope>{
            {reading_owner,"Alcance de fichas y bolsas","salida",3},{owner,"Cuerpo de main","fichas",1}}:
            std::vector<CurrentScope>{{"block_0002_0002","Los bloques del programa de entrega","faltan_piezas",5}};
        const auto target_page=item==0?1u:2u;std::vector<CodeInk> ink;
        Fixture fixture(backend,false,true,false,"es",lesson,false,0,true,false,[&](HWND view){
            for(std::size_t page=0;page<target_page;++page){solve_scope_prerequisites(view,lesson,page,lesson.pages[page].blocks.size());
                check(navigate_lesson_view(view,page+1),"Real scope prerequisites failed to unlock the next page");pump();}
            if(item==0)solve_scope_prerequisites(view,lesson,target_page,identity_position(lesson,owner).block);
            ink=code_ink(view);check(!ink.empty(),"The current scope has no initial syntax-colored source");
        },{}, {},true);
        wait([&]{const auto value=fixture.snapshot();return value.planned&&!value.segments.empty()&&value.segments[value.index].available;},
            "current published code-scope plan",180000);
        unchanged_code_ink(fixture.view,ink,"initial paused reader");
        auto planned=fixture.snapshot();check(!planned.playing&&!planned.allocated&&planned.heard_through==0,
            "A new prose-only scope credited or played audio before Play");
        for(const auto& scope:scopes)verify_current_scope(fixture.view,lesson,planned,backend,scope);
        no_silent_cursor(fixture.view,planned);
        for(const auto& scope:scopes){const auto position=identity_position(lesson,scope.owner);
            const auto regions=lesson_reading_regions(fixture.view);const auto root=std::ranges::find_if(regions,[&](const auto& region){return
                region.block_index==position.block&&region.key.ends_with("/code-scope/0/"+lesson.pages[position.page].blocks[position.block].code_scope_presentations.front().root.key);});
            check(root!=regions.end(),"Cannot capture the current scope title");
            capture_png(GetParent(root->target),artifacts/(std::string("current-")+std::string(scope.owner)+"-initial.png"));}
        fixture.reader->set_qa_playback_muted(true);scope_reader_key(fixture,VK_F1);
        wait([&]{const auto value=fixture.snapshot();return value.playing&&value.offset>180;},"current-scope native Play shortcut");
        scope_reader_key(fixture,VK_F1);const auto paused=fixture.snapshot();
        check(!paused.playing&&!paused.allocated&&paused.offset>0,"Current-scope Pause did not retain its real position");
        (void)verify_feedback_recording(paused.segments[paused.index]);unchanged_code_ink(fixture.view,ink,"native Pause");
        scope_reader_key(fixture,VK_F1);await_resumed_player([&]{return fixture.snapshot();},paused,"current-scope native Resume");
        unchanged_code_ink(fixture.view,ink,"native Resume");scope_reader_key(fixture,VK_F1);
        scope_reader_key(fixture,VK_F8);fixture.reader->pause();
        unchanged_code_ink(fixture.view,ink,"native forward shortcut");no_silent_cursor(fixture.view,fixture.snapshot());
        check(!lesson_page_state(fixture.view).can_next&&!navigate_lesson_view(fixture.view,target_page+1),
            "Prose-only reading bypassed the current page's unresolved exercises");
        const auto previous=previous_scope_plan(fixture.view,backend);
        for(const auto& scope:scopes) {
            const auto position=identity_position(lesson,scope.owner);
            const auto part=std::ranges::find_if(previous.parts,[&](const auto& candidate){return candidate.region.block_index==position.block&&
                candidate.region.silent_code&&candidate.region.key.ends_with("/code-scope/0/"+std::string(scope.legacy_code));});
            check(part!=previous.parts.end(),"The exact former code cursor is absent from its published source");
            for(const bool proof:{false,true})reopen_scope_marker(fixture,lesson,backend,previous,
                static_cast<std::size_t>(part-previous.parts.begin()),proof,false,ink);
        }
        if(item==1) {
            const auto prose=std::ranges::find_if(previous.parts,[](const auto& part){return part.region.key.ends_with("/code-scope/0/explica_interior");});
            check(prose!=previous.parts.end()&&!prose->region.silent_code,"The current explanation has no authentic former prose cursor");
            const auto audio=backend->prepare(prose->sentence,"es","ef_dora",fixture.environment.paths.cache/L"kokoro",0);
            check(audio.duration_ms>177,"The compatible prose offset exceeds its real recording");
            reopen_scope_marker(fixture,lesson,backend,previous,static_cast<std::size_t>(prose-previous.parts.begin()),true,true,ink);
            const auto resumed_region=prose->region.key;
            fixture.reader->set_qa_playback_muted(true);scope_reader_key(fixture,VK_F1);
            wait([&]{const auto value=fixture.snapshot();check(value.segments[value.index].region==resumed_region,
                "Resuming the migrated prose cursor selected a code line or another explanation");
                return value.playing&&value.offset>180;},"actual playback of the migrated U3L7 explanation");
            scope_reader_key(fixture,VK_F1);const auto heard=fixture.snapshot();
            check(heard.segments[heard.index].region==resumed_region&&!heard.playing&&!heard.allocated,
                "The migrated explanation did not pause on its real current phrase");
            (void)verify_feedback_recording(heard.segments[heard.index]);
            unchanged_code_ink(fixture.view,ink,"actual explanation playback and Pause");
            scope_reader_key(fixture,VK_F1);await_resumed_player([&]{return fixture.snapshot();},heard,
                "real recorded U3L7 explanation Resume");
            unchanged_code_ink(fixture.view,ink,"actual explanation Resume");scope_reader_key(fixture,VK_F1);
            scope_reader_key(fixture,VK_F8);fixture.reader->pause();
            unchanged_code_ink(fixture.view,ink,"forward from the actual explanation");no_silent_cursor(fixture.view,fixture.snapshot());
        }
        check(state::read_bytes(path)==original,"Native scope QA changed its authenticated publication");
    }
    std::cout<<"PASS three current published scopes: static syntax/indentation before Play and across native Pause/Resume/Forward, "
        <<"prose-only ordered plans, authenticated old-code markers with/without proofs, compatible prose offsets, "
        <<"unchanged responses and exercise gates; isolated QA profiles only\n";
}


std::vector<std::string> inspect_reading_scope(HWND view,const curriculum::Lesson& lesson,
        const LessonReaderSnapshot& planned,const std::shared_ptr<windows::NarrationWorker>& backend,
        bool icon,const std::filesystem::path& capture){
    const auto position=identity_position(lesson,reading_owner),note_position=identity_position(lesson,note_owner);
    const auto& block=lesson.pages[position.page].blocks[position.block];
    const auto& note=lesson.pages[note_position.page].blocks[note_position.block];
    check(position.page==note_position.page&&block.type==curriculum::BlockType::code&&
        block.code_scope_presentations.size()==1&&block.code_scope_presentations.front().read_only,
        "The reading example is not an authenticated answer-free code projection");
    const auto& presentation=block.code_scope_presentations.front();
    const auto exercise_position=identity_position(lesson,owner);
    verify_single_scope_plan(planned,exercise_position.block);
    no_silent_cursor(view,planned);
    check(presentation.consumed_blocks==std::vector<std::string>{std::string(note_owner)},
        "The reading example consumed a different or extra paragraph");
    const auto nodes=flattened_scope(presentation.root);
    const std::array<std::string_view,12> expected_keys{"programa","cabecera","main","fichas","if","bolsas",
        "salida","nota_dentro","if_cierre","nota_fuera","return","main_cierre"};
    const auto all_regions=lesson_reading_regions(view);std::vector<LessonReadingRegion> regions;
    for(const auto& region:all_regions)if(region.block_index==position.block)regions.push_back(region);
    check(nodes.size()==expected_keys.size()&&regions.size()==nodes.size(),
        "The reading example duplicated, omitted or invented code/note reading regions");
    check(std::ranges::none_of(all_regions,[&](const auto& region){return region.block_index==note_position.block;}),
        "The two moved notes remained duplicated in the original paragraph's reading script");
    check(!optional_child(view,1003+static_cast<int>(position.block)*100),
        "An answer-free reading example unexpectedly exposes a Check action");
    const auto math=child(view,1005+static_cast<int>(position.block)*100);
    std::size_t buttons=0;EnumChildWindows(math,[](HWND item,LPARAM value)->BOOL{
        if(window_class(item)==L"Button")++*reinterpret_cast<std::size_t*>(value);return TRUE;
    },reinterpret_cast<LPARAM>(&buttons));
    check(buttons==1&&canvases(math)==0,"The reading example gained response/reset controls or a geometry canvas");
    // Compare with the real adjacent paragraph rather than a nominal
    // number. A nested container must never reduce base font or zoom.
    const auto& page=lesson.pages[position.page];
    const auto prose=std::ranges::find_if(all_regions,[&](const auto& region){
        return region.block_index<position.block&&region.block_index<page.blocks.size()&&
            page.blocks[region.block_index].type==curriculum::BlockType::paragraph&&region.target&&!region.source_text.empty();
    });
    check(prose!=all_regions.end(),"No external curricular paragraph for the nested typography comparison");
    const auto base_format=character_format(prose->target,0);
    const auto zoom_of=[](HWND item){int n=0,d=0;SendMessageW(item,EM_GETZOOM,reinterpret_cast<WPARAM>(&n),reinterpret_cast<LPARAM>(&d));return d?MulDiv(n,100,d):100;};
    for(const auto& region:regions){
        const auto source=wide(edit_text(region.target));
        check(!source.empty()&&zoom_of(region.target)==zoom_of(prose->target),
            "A nested code/note region uses a different reading scale");
        for(std::size_t at=0;at<source.size();++at)
            if(!iswspace(source[at]))check(character_format(region.target,static_cast<LONG>(at)).yHeight>=base_format.yHeight,
                "A source-bound nested code or note is smaller than the exterior paragraph");
    }
    std::string reconstructed;std::vector<std::string> voice_signature;
    std::size_t expected_segments=0,last_index=0;
    for(std::size_t index=0;index<nodes.size();++index){const auto& node=*nodes[index];const auto& region=regions[index];
        check(node.key==expected_keys[index]&&region.key.ends_with("/code-scope/0/"+node.key)&&
            region.source_text==node.text&&region.silent_code==node.code&&!region.is_exercise&&!region.feedback&&
            region.source_text.find("✓")==std::string::npos,
            "A reading source changed its exact order, text, role or silent-decoration boundary");
        if(node.code){reconstructed+=node.text;
            check(node.source_path=="/code"&&node.decorative_icon.empty(),"A code fragment borrowed note metadata");
        }
        if(index==7||index==9){
            check(!node.code&&node.source_block==note_owner&&node.source_path=="/text"&&
                node.decorative_icon==((icon&&index==7)?"check":"")&&region.text_semantics&&
                region.text_semantics->source==node.text,
                "A prose note lost its authentic source, exact semantics or optional decorative check");
        }
        std::vector<std::size_t> indices;
        for(std::size_t segment=0;segment<planned.segments.size();++segment)
            if(planned.segments[segment].block==position.block&&planned.segments[segment].region==region.key)indices.push_back(segment);
        if(node.code){check(indices.empty(),"A read-only code fragment remained in the voice plan");continue;}
        const auto expected=backend->plan(region.source_text,"es",{},region.reading_context,region.math_mode,
            windows::NarrationOutputDataPolicy::current,region.text_semantics);
        check(!expected.empty()&&indices.size()==expected.size()&&(!expected_segments||indices.front()>last_index),
            "The actual voice plan omitted, repeated or reordered an authenticated reading node");
        expected_segments+=expected.size();last_index=indices.back();
        for(std::size_t item=0;item<expected.size();++item){const auto& actual=planned.segments[indices[item]];const auto& wanted=expected[item];
            check(actual.source==wanted.text&&actual.spoken==wanted.spoken&&actual.start==wanted.start&&actual.end==wanted.end&&
                actual.source.find("✓")==std::string::npos&&actual.spoken.find("✓")==std::string::npos,
                "The reading voice plan differs from the source-bound code/prose plan or speaks decoration");
            voice_signature.push_back(actual.region+"/"+std::to_string(actual.start)+":"+std::to_string(actual.end)+"/"+actual.source+"/"+actual.spoken);
        }
    }
    check(reconstructed==block.code,"The native reading representation lost an include, brace, blank line or source order");
    check(nodes[7]->text+"\n\n"+nodes[9]->text==note.text,
        "The native reading notes no longer reconstruct the two exact authored paragraphs");
    check(static_cast<std::size_t>(std::ranges::count_if(planned.segments,[&](const auto& segment){
        return segment.block==position.block;}))==expected_segments,
        "An extra original code block, note, label or decoration remained in the actual voice plan");
    const auto main=GetParent(regions[2].target),inner=GetParent(regions[4].target),root=GetParent(regions[0].target);
    check(GetParent(main)==root&&GetParent(inner)==main&&GetParent(regions[7].target)==inner&&
        GetParent(regions[6].target)==inner&&GetParent(regions[8].target)==inner&&
        GetParent(regions[9].target)==main&&GetParent(regions[10].target)==main,
        "The inner/output note or post-if note lost its actual native scope containment");
    const auto output=bounds_in(regions[6].target,root),inside=bounds_in(regions[7].target,root),
        end_if=bounds_in(regions[8].target,root),outside=bounds_in(regions[9].target,root),
        return_line=bounds_in(regions[10].target,root);
    check(output.bottom<=inside.top&&inside.bottom<=end_if.top&&end_if.bottom<=outside.top&&outside.bottom<=return_line.top,
        "The two reading notes do not appear beside the output and after if/before return in visual order");
    capture_png(root,capture);
    std::cout<<"PASS source-bound reading notes: complete code bytes="<<reconstructed.size()<<" nodes="<<nodes.size()
        <<" voice_segments="<<voice_signature.size()<<" decorative_check="<<icon
        <<" notes_consumed_once=true unchanged_original_paragraph=true\n";
    return voice_signature;
}

// The original published block retains pretty JSON while its authenticated
// editorial archive uses compact JSON. Ignore only RFC JSON whitespace outside
// strings: key order, number tokens, escapes and every source character remain.
std::string evaluation_tokens(const curriculum::Block& block){
    std::string result;bool quoted=false,escaped=false;
    for(const auto value:curriculum::math_evaluation_source(block)){
        if(quoted){
            result+=value;
            if(escaped)escaped=false;
            else if(value=='\\')escaped=true;
            else if(value=='"')quoted=false;
        }else if(value=='"'){result+=value;quoted=true;}
        else if(value!=' '&&value!='\t'&&value!='\r'&&value!='\n')result+=value;
    }
    check(!quoted&&!escaped,"The authenticated evaluation source contains an unterminated JSON string");
    return result;
}

void run(const std::shared_ptr<windows::NarrationWorker>& backend,const std::filesystem::path& baseline_path,
         const std::filesystem::path& artifacts){
    using namespace winrt::Windows::Data::Json;
    verify_editorial_feedback_origins();
    const auto asset=std::filesystem::path(build::source_root)/
        "app/src/main/assets/content/es/programming/cpp_fundamentals/edition_es_1__expresiones_y_decisiones/lesson_alternativas_y_fronteras.json";
    const auto original_bytes=state::read_bytes(asset),baseline_bytes=state::read_bytes(baseline_path);
    auto fixture_root=baseline_path;for(int parent=0;parent<6;++parent)fixture_root=fixture_root.parent_path();
    const auto relative=std::filesystem::path("content/es/programming/cpp_fundamentals/edition_es_1__expresiones_y_decisiones/lesson_alternativas_y_fronteras.json");
    const auto published_path=fixture_root/"published-reading"/relative;
    const auto published_bytes=state::read_bytes(published_path);
    check(state::sha256(published_bytes)=="59262d6b7cb6721d3de2aff581a02722bb5d82a37402c1ceefdce66c991a9808",
        "The reading QA did not load the exact authenticated main publication");
    reject_invalid_presentations({reinterpret_cast<const char*>(published_bytes.data()),published_bytes.size()});
    const auto current=windows::load_lesson(published_path),baseline=windows::load_lesson(baseline_path);
    const auto position=identity_position(current,owner),old_position=identity_position(baseline,owner);
    const auto& goal=current.pages[position.page].blocks[position.block];const auto& old_goal=baseline.pages[old_position.page].blocks[old_position.block];
    check(current.id==baseline.id&&position.page==1&&old_position.page==1&&old_position.block==13,
        "Code-scope presentation changed its authentic lesson or page owner");
    check(goal.address.page==7&&goal.address.block==30&&goal.address.page==old_goal.address.page&&goal.address.block==old_goal.address.block
        &&goal.address.addition_namespace==old_goal.address.addition_namespace&&goal.address.progress_page==old_goal.address.progress_page,
        "Code-scope presentation changed its published storage address or progress page");
    check(evaluation_tokens(goal)==evaluation_tokens(old_goal),
        "The authenticated editorial archive changed original evaluation tokens or source text");
    check(curriculum::exercise_key(current,goal)==curriculum::exercise_key(baseline,old_goal)
        &&state::response_storage_key(current,goal)==state::response_storage_key(baseline,old_goal),
        "Code-scope presentation changed the exercise or answer-storage identity");
    check(old_goal.code_scope_presentations.empty()&&goal.code_scope_presentations.size()==1,
        "The published code-scope baseline or current presentation count changed");
    const auto source=JsonObject::Parse(wide(goal.raw_json));const auto description=utf8(source.GetNamedArray(L"representations").GetObjectAt(0).GetNamedString(L"description"));
    std::filesystem::create_directories(artifacts);
    auto environment=resolve_windows_environment({ProfileId::Codex,L"code-scope-reader-"+
        std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()),false});
    check(!std::filesystem::exists(environment.paths.root),"Nested-code QA requires its own new profile");
    environment.paths.cache=std::filesystem::path(build::source_root)/"out/qa/lesson-reader-audio";initialize_profile_directories(environment.paths);
    state::StateStore store(environment.paths.root);auto initial=store.load();state::prepare_lesson_state(initial,baseline);
    state::save_current_page(initial,baseline,0);initial.preferences["native_windows"]["ui_language"]=std::string("es");
    initial.preferences["code_scope_qa"]["opaque"]=std::string("Keep this unrelated value exactly.\n");
    auto& settings=initial.preferences["lesson_narration_settings"];settings["engine"]=std::string("KOKORO");settings["language"]=std::string("es");
    settings["kokoro_voice:es"]=std::string("ef_dora");settings["rate"]=3.;settings["kokoro_advance_generation"]=false;store.save(initial);
    const auto host=CreateWindowExW(WS_EX_CONTROLPARENT|WS_EX_NOACTIVATE,L"STATIC",L"Hidden native code-scope QA",
        WS_POPUP,0,0,1000,780,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    check(host&&!IsWindowVisible(host),"Cannot create a hidden native code-scope host");HWND view=nullptr;std::unique_ptr<LessonReader> reader;
    struct Cleanup{HWND host;HWND& view;std::unique_ptr<LessonReader>& reader;
        ~Cleanup(){reader.reset();if(view){(void)flush_lesson_view(view);DestroyWindow(view);}DestroyWindow(host);}} cleanup{host,view,reader};
    const auto snapshot=[&]{auto result=reader->snapshot();check(result.error.empty(),"Real code-scope reader error: "+result.error);return result;};
    const auto ready=[&]{wait([&]{const auto value=snapshot();return value.planned&&!value.segments.empty()&&value.segments[value.index].available;},"actual code-scope current recording",180000);};
    const auto open=[&](const curriculum::Lesson& lesson,bool prepare_initial_entry=false){
        check(!view&&!reader,"A code-scope reopen must use a new ordinary view lifetime");
        const auto displayed=identity_position(lesson,owner);
        const auto& entry_goal=lesson.pages[displayed.page].blocks[displayed.block];
        LessonViewHooks hooks;
        hooks.before_page_change=[&](HWND){if(reader)reader->pause();};hooks.content_changed=[&](HWND){if(reader)reader->content_changed();};
        hooks.feedback_changed=[&](HWND,std::size_t block,bool correct){if(reader)reader->feedback(block,correct);};
        hooks.validate_math=[&](std::string_view raw,std::string_view answer,std::string_view locale,std::stop_token stop){return backend->validate_math(raw,answer,locale,stop);};
        hooks.math_editor_request=[&](std::string_view request){return backend->math_editor(request);};
        view=create_lesson_view(host,environment,lesson,std::move(hooks));check(view!=nullptr,"Cannot mount the complete authentic code-scope lesson");
        MoveWindow(view,0,0,980,720,TRUE);
        if(prepare_initial_entry){
            // Reach the target through the authentic first-page prerequisite.
            // Reopens never run this setup: their saved answer must suffice.
            const auto prerequisite_position=identity_position(lesson,"block_0000_0004");
            const auto& prerequisite=lesson.pages[prerequisite_position.page].blocks[prerequisite_position.block];
            check(prerequisite_position.page==0&&prerequisite_position.block==4
                &&prerequisite.type==curriculum::BlockType::multiple_choice&&prerequisite.correct_index
                &&*prerequisite.correct_index==0&&lesson_page_state(view).index==0
                &&!state::get_response(read_lesson_state(view),lesson,prerequisite),
                "The authentic initial code-scope prerequisite is absent, already answered or not on the first page");
            SendMessageW(child(view,1020+static_cast<int>(prerequisite_position.block)*100+
                static_cast<int>(*prerequisite.correct_index)*2),BM_CLICK,0,0);
            const auto prerequisite_check=child(view,1003+static_cast<int>(prerequisite_position.block)*100);
            check(IsWindowEnabled(prerequisite_check),"The actual first-page choice did not enable Check");
            SendMessageW(prerequisite_check,BM_CLICK,0,0);pump();
            const auto response=state::get_response(read_lesson_state(view),lesson,prerequisite);
            check(response&&response->correct&&response->selected==static_cast<std::int64_t>(*prerequisite.correct_index),
                "The authentic first-page choice was not checked through its native controls");
            check(navigate_lesson_view(view,displayed.page)&&lesson_page_state(view).index==displayed.page,
                "The checked first-page choice did not unlock the authentic code-scope page");
            std::cout<<"PASS code-scope initial prerequisite: native choice/Check and ordinary page navigation\n";
        }
        // Restored mathematics is canonically checked before the deferred
        // page entry is complete. Wait for that real UI state before starting
        // its reader, rather than planning a temporary page/feedback snapshot.
        wait([&]{if(lesson_page_state(view).index!=displayed.page)return false;
            const auto response=state::get_response(read_lesson_state(view),lesson,entry_goal);if(!response||!response->correct)return true;
            const auto visible=lesson_reading_regions(view);return std::ranges::any_of(visible,[&](const auto& item){return item.block_index==displayed.block&&item.solved;});
        },"canonical page entry for the complete code-scope lesson",180000);
        reader=std::make_unique<LessonReader>(view,environment,backend,[]{});ready();
    };
    const auto close=[&]{reader.reset();check(flush_lesson_view(view),"Cannot persist actual code-scope state");DestroyWindow(view);view=nullptr;};
    const auto selected=[&](const curriculum::Lesson& lesson){
        const auto displayed=identity_position(lesson,owner);const auto& item=lesson.pages[displayed.page].blocks[displayed.block];
        const auto response=state::get_response(read_lesson_state(view),lesson,item);
        const auto visible=lesson_reading_regions(view);
        check(response&&response->correct&&std::ranges::any_of(visible,[&](const auto& region){
            return region.block_index==displayed.block&&region.feedback&&region.correct&&region.solved;
        }),"The actual before-return answer lacks its canonically verified native feedback");return *response;};
    open(baseline,true);check(canvases(child(view,1005+static_cast<int>(old_position.block)*100))==1,
        "An ordinary Euclidean diagram without an overlay stopped using its existing renderer");
    auto regions=lesson_reading_regions(view);const auto option=std::ranges::find_if(regions,[&](const auto& item){return item.block_index==old_position.block&&item.key.ends_with("/posicion/option/antes_de_return");});
    check(option!=regions.end(),"The authentic before-return response option is absent");
    SendMessageW(option->target,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(4,4));SendMessageW(option->target,WM_LBUTTONUP,0,MAKELPARAM(4,4));pump();
    const auto action=child(view,1003+static_cast<int>(old_position.block)*100);check(IsWindowEnabled(action),"The real complete choice did not enable Check");
    SendMessageW(action,BM_CLICK,0,0);reader->pause();
    wait([&]{const auto response=state::get_response(read_lesson_state(view),baseline,old_goal);const auto value=snapshot();return response&&response->correct
        &&value.planned&&!value.segments.empty()&&value.segments[value.index].feedback
        &&value.segments[value.index].block==old_position.block&&value.segments[value.index].available;},"canonical validation of the original Euclidean answer",180000);
    const auto saved_response=selected(baseline);reader->toggle();wait([&]{const auto value=snapshot();return value.playing&&value.segments[value.index].feedback&&value.offset>180;},"real original-scope bookmark");
    reader->pause();const auto historical=snapshot();(void)verify_feedback_recording(historical.segments[historical.index]);
    const auto old_history=narration::read_history(read_lesson_state(view));const auto old_slot=std::ranges::find(old_history.entries,historical.key,&narration::Bookmark::key);
    check(old_slot!=old_history.entries.end()&&old_slot->semantic_plan&&old_slot->position.milliseconds==historical.offset,"Original code-scope playback did not persist its genuine bookmark");
    const auto page_slot=old_slot->page;close();open(current);
    wait([&]{const auto current_regions=scope_regions(view,position.block);return std::ranges::all_of(current_regions,[](const auto& item){return item.solved;});},"canonical verification of the pre-existing answer after adopting code scopes",180000);ready();
    const auto restored_answer=selected(current);check(restored_answer.raw_json==saved_response.raw_json&&restored_answer.reviewed_answer_identity==saved_response.reviewed_answer_identity,
        "Adding a presentation rewrote the user's existing answer or its reviewed identity");
    const auto migrated=snapshot();const auto adopted_history=narration::read_history(read_lesson_state(view));
    const auto current_page_slot=lesson_page_state(view).narration_page_identity;
    check(current_page_slot!=page_slot,
        "The authenticated publication pair no longer exercises an actual page-layout revision");
    check(!migrated.playing&&!migrated.allocated&&!migrated.finished,
        "Adopting the new presentation started playback or marked the unread revision complete");
    check(adopted_history.entries.size()==old_history.entries.size(),
        "Adopting the new presentation added or removed a bounded history slot");
    check(std::ranges::count(adopted_history.entries,current_page_slot,&narration::Bookmark::page)==1&&
        std::ranges::count(adopted_history.entries,page_slot,&narration::Bookmark::page)==0&&
        std::ranges::find(adopted_history.entries,migrated.key,&narration::Bookmark::key)!=adopted_history.entries.end()&&
        std::ranges::find(adopted_history.entries,historical.key,&narration::Bookmark::key)==adopted_history.entries.end(),
        "The authenticated bookmark was not rekeyed exactly once to the current page and voice plan");
    for(std::size_t slot=0;slot<old_history.entries.size();++slot){
        if(old_history.entries[slot].key==historical.key){
            check(adopted_history.entries[slot].key==migrated.key&&adopted_history.entries[slot].page==current_page_slot,
                "Migrating the current page changed its bounded history recency");
        }else check(adopted_history.entries[slot]==old_history.entries[slot],
            "Migrating the current page changed another saved page slot");
    }
    std::cout<<"PASS authenticated reading-page migration: one current slot, no obsolete slot, unchanged history size/recency and no autoplay\n";
    inspect_layout(view,host,current,position.block,1536,864,100,artifacts/"code-scope-4k-250-logical.png");
    inspect_layout(view,host,current,position.block,640,390,150,artifacts/"code-scope-minimum-150.png");
    ready();
    regions=scope_regions(view,position.block);
    check(alternate_description(GetParent(regions.front().target))==description,
        "The silent alternate description is unavailable through the native accessibility API");
    const auto planned=snapshot();verify_single_scope_plan(planned,position.block);
    no_silent_cursor(view,planned);
    const auto title_plan=backend->plan(regions.front().source_text,"es",{},regions.front().reading_context,
        regions.front().math_mode,windows::NarrationOutputDataPolicy::current,regions.front().text_semantics);
    check(title_plan.size()==1,"The exact scope title unexpectedly changed its sentence plan");
    const auto title_part=std::ranges::find_if(planned.segments,[&](const auto& part){return part.region==regions.front().key;});
    check(title_part!=planned.segments.end()&&title_part->source==title_plan.front().text&&title_part->spoken==title_plan.front().spoken,
        "The scope title lost its actual typed semantic plan");
    // A current source-bound pause must reopen exactly; unlike a historical
    // plan transition it has no newly inserted region requiring new listening.
    reader->toggle();wait([&]{const auto value=snapshot();return value.playing&&value.offset>180;},"real current-presentation playback");reader->pause();
    const auto paused=snapshot();(void)verify_feedback_recording(paused.segments[paused.index]);const auto history=narration::read_history(read_lesson_state(view));
    close();open(current);wait([&]{const auto value=snapshot();return value.key==paused.key&&value.index==paused.index&&value.offset==paused.offset;},"exact current code-scope bookmark restoration",180000);
    const auto reopened=snapshot();check(!reopened.playing&&!reopened.allocated&&reopened.heard_through==paused.heard_through
        &&narration::read_history(read_lesson_state(view))==history&&selected(current).raw_json==saved_response.raw_json,
        "Current code-scope reopen lost the exact pause, listening boundary or preserved answer");
    const auto until=GetTickCount64()+150;wait([&]{const auto value=snapshot();check(!value.playing&&!value.allocated&&value.offset==paused.offset,"Code-scope reopen autoplays");return GetTickCount64()>=until;},"code-scope reopen remains paused",2000);
    check(state::string_value(read_lesson_state(view),"code_scope_qa","opaque")=="Keep this unrelated value exactly.\n"
        &&state::read_bytes(asset)==original_bytes&&state::read_bytes(baseline_path)==baseline_bytes,"Code-scope QA changed curriculum or unrelated profile state");
    close();
    const auto with_notes=windows::load_lesson(fixture_root/"reading-notes"/relative);
    const auto without_icon=windows::load_lesson(fixture_root/"reading-notes-no-icon"/relative);
    const auto revised_words=windows::load_lesson(fixture_root/"reading-notes-editorial"/relative);
    const auto code_position=identity_position(with_notes,reading_owner),note_position=identity_position(with_notes,note_owner);
    check(with_notes.pages[code_position.page].blocks[code_position.block].raw_json==current.pages[code_position.page].blocks[code_position.block].raw_json&&
        with_notes.pages[note_position.page].blocks[note_position.block].raw_json==current.pages[note_position.page].blocks[note_position.block].raw_json,
        "The QA overlay rewrote the complete program or its authored note source");
    open(with_notes);const auto note_plan=inspect_reading_scope(view,with_notes,snapshot(),backend,true,artifacts/"code-scope-reading-notes.png");
    check(selected(with_notes).raw_json==saved_response.raw_json,"Reading notes changed the saved before-return answer");
    close();open(without_icon);const auto no_icon_plan=inspect_reading_scope(view,without_icon,snapshot(),backend,false,artifacts/"code-scope-reading-no-icon.png");
    check(note_plan==no_icon_plan&&selected(without_icon).raw_json==saved_response.raw_json,
        "Removing a decorative check changed narration or the existing answer");
    close();open(revised_words);
    const auto revised_position=identity_position(revised_words,owner);const auto& revised_goal=revised_words.pages[revised_position.page].blocks[revised_position.block];
    check(curriculum::math_evaluation_source(revised_goal)==curriculum::math_evaluation_source(goal)&&
        evaluation_tokens(revised_goal)==evaluation_tokens(old_goal)&&
        state::response_storage_key(revised_words,revised_goal)==state::response_storage_key(baseline,old_goal)&&
        selected(revised_words).raw_json==saved_response.raw_json&&saved_response.raw_json.find("antes_de_return")!=std::string::npos,
        "Revising the three position labels and two feedback messages changed evaluation or the saved position");
    const auto revised_root=JsonObject::Parse(wide(revised_goal.raw_json));
    const std::array<std::string_view,3> labels{"En main, antes de la declaración de fichas",
        "Después del bloque del if, justo antes de return 0;",
        "Dentro del if, inmediatamente después de la declaración de bolsas"};
    const auto revised_options=revised_root.GetNamedArray(L"responses").GetObjectAt(0).GetNamedArray(L"options");
    const auto revised_regions=lesson_reading_regions(view);
    for(std::size_t option_index=0;option_index<labels.size();++option_index){const auto option=revised_options.GetObjectAt(static_cast<unsigned>(option_index));
        const auto id=utf8(option.GetNamedString(L"id"));
        check(utf8(option.GetNamedString(L"label"))==labels[option_index]&&
            std::ranges::any_of(revised_regions,[&](const auto& region){return region.block_index==revised_position.block&&
                region.key.ends_with("/posicion/option/"+id)&&region.source_text==labels[option_index];}),
            "The native option still shows a previous border label after its authenticated editorial revision");
    }
    check(std::ranges::any_of(revised_regions,[&](const auto& region){return region.block_index==revised_position.block&&region.feedback&&
        region.correct&&region.source_text.find("La posición antes_de_return conserva la respuesta original.")!=std::string::npos;}),
        "The preserved selected answer did not show its revised native feedback");
    const auto revised_plan=inspect_reading_scope(view,revised_words,snapshot(),backend,true,artifacts/"code-scope-reading-editorial.png");
    check(revised_plan==note_plan,"Editing exercise labels or feedback changed an unrelated code-and-notes voice plan");
    const auto check_editorial_feedback=[&](bool correct,std::string_view guide,std::string_view phase){
        std::cout<<"CODE_SCOPE_FEEDBACK phase="<<phase<<" expected_correct="<<correct<<'\n';
        wait([&]{const auto visible=lesson_reading_regions(view);
            const bool displayed=std::ranges::any_of(visible,[&](const auto& region){return
                region.block_index==revised_position.block&&region.feedback&&region.correct==correct&&
                (!correct||region.solved)&&region.source_text.find(guide)!=std::string::npos;});
            const auto actual=snapshot();
            const auto graded=state::get_response(read_lesson_state(view),revised_words,revised_goal);
            if(!correct&&displayed)check(std::ranges::any_of(visible,[&](const auto& region){return
                region.block_index==revised_position.block&&region.feedback&&!region.correct&&
                region.source_text==std::string("✗ Revisa tu respuesta e inténtalo de nuevo.\nRespuesta 1: ")+std::string(guide);}),
                "The current incorrect selection changed the evaluator's complete generated guidance");
            if(!correct&&displayed)check(std::ranges::none_of(visible,[&](const auto& region){return
                region.block_index==revised_position.block&&region.feedback&&
                region.source_text.find("Revisa el alcance de fichas antes de volver a elegir.")!=std::string::npos;}),
                "A global incorrect field replaced selection guidance without an authenticated feedback origin");
            // The private review seal certifies a checked incorrect attempt.
            // Correct answers clear that seal and carry their canonical verdict.
            return graded&&graded->correct==correct&&(correct||state::response_reviewed(*graded,revised_goal))&&
                displayed&&actual.planned&&std::ranges::any_of(actual.segments,[&](const auto& segment){return
                segment.block==revised_position.block&&segment.feedback&&segment.correct==correct&&
                segment.source.find(guide)!=std::string::npos;});
        },"native feedback after "+std::string(phase),180000);
        std::cout<<"PASS native editorial feedback phase="<<phase<<" correct="<<correct<<" visible_and_narrated=true\n";
    };
    const auto choose_editorial_option=[&](std::string_view id){
        const auto visible=lesson_reading_regions(view);
        const auto option=std::ranges::find_if(visible,[&](const auto& region){return region.block_index==revised_position.block&&
            region.key.ends_with("/posicion/option/"+std::string(id));});
        check(option!=visible.end()&&IsWindowEnabled(option->target),"The current authored position option is missing or not editable");
        SendMessageW(option->target,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(4,4));
        SendMessageW(option->target,WM_LBUTTONUP,0,MAKELPARAM(4,4));pump();
        const auto action=child(view,1003+static_cast<int>(revised_position.block)*100);
        check(IsWindowEnabled(action),"The actual revised position selection did not enable Check");
        SendMessageW(action,BM_CLICK,0,0);reader->pause();
    };
    // The preserved correct answer is intentionally locked. Exercise the
    // ordinary restart control in this isolated QA profile before a new attempt.
    HWND restart=nullptr;
    EnumChildWindows(child(view,1005+static_cast<int>(revised_position.block)*100),[](HWND item,LPARAM data)->BOOL{
        if(window_class(item)!=L"Button")return TRUE;
        wchar_t caption[64]{};GetWindowTextW(item,caption,64);
        if(std::wstring_view(caption)!=L"Reiniciar")return TRUE;
        *reinterpret_cast<HWND*>(data)=item;return FALSE;
    },reinterpret_cast<LPARAM>(&restart));
    check(restart&&IsWindowEnabled(restart),"The completed exercise has no enabled native Restart control");
    SendMessageW(restart,BM_CLICK,0,0);pump();
    choose_editorial_option("antes");
    // The unchanged evaluator uses selection-specific guidance here and
    // intentionally emits no global /feedback/incorrect origin. Its reviewed
    // verdict, actual guidance and saved wrong answer must survive reopening.
    constexpr std::string_view selection_guide=
        "Revisa qué afirma cada opción seleccionada y comprueba tu razonamiento con la definición o los datos del enunciado.";
    check_editorial_feedback(false,selection_guide,"incorrect Check");
    const auto incorrect_saved=state::get_response(read_lesson_state(view),revised_words,revised_goal);
    check(incorrect_saved&&!incorrect_saved->correct&&incorrect_saved->raw_json.find("\"antes\"")!=std::string::npos&&
        JsonObject::Parse(wide(incorrect_saved->raw_json)).GetNamedString(L"contentFingerprint")==
            JsonObject::Parse(wide(saved_response.raw_json)).GetNamedString(L"contentFingerprint"),
        "The real incorrect position was not persisted with the original evaluation fingerprint");
    close();open(revised_words);
    check_editorial_feedback(false,selection_guide,"incorrect reopen");
    const auto incorrect_reopened=state::get_response(read_lesson_state(view),revised_words,revised_goal);
    check(incorrect_reopened&&incorrect_reopened->raw_json==incorrect_saved->raw_json,
        "Physical reopen changed the checked incorrect position or its evaluation fingerprint");
    choose_editorial_option("antes_de_return");
    check_editorial_feedback(true,"La posición antes_de_return conserva la respuesta original.","correct Check");
    check(selected(revised_words).raw_json==saved_response.raw_json,
        "The current labels no longer submit the original before-return answer identity");
    close();open(revised_words);
    check_editorial_feedback(true,"La posición antes_de_return conserva la respuesta original.","correct reopen");
    check(selected(revised_words).raw_json==saved_response.raw_json&&
        state::string_value(read_lesson_state(view),"code_scope_qa","opaque")=="Keep this unrelated value exactly.\n"&&
        state::read_bytes(asset)==original_bytes&&state::read_bytes(baseline_path)==baseline_bytes&&
        state::read_bytes(published_path)==published_bytes,
        "Physical reopen after both revised verdicts changed original files, answer or unrelated state");
    close();current_scope_reading(backend,fixture_root,artifacts);
    std::cout<<"PASS native code scopes: titles and notes spoken once, all code retained visually and silent; accessible silent description; "
        <<"authentic complete main reading with two consumed notes, optional silent check and unchanged prose plan; "
        <<"real before-return selection survives prompt, labels, feedback and physical reopening.\n";
}
} // namespace code_scope_reader_test
