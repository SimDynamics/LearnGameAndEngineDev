#include "presentation/windows/lesson_view.hpp"
#include "presentation/windows/simulation_test_capture.hpp"
#include "presentation/windows/reader_theme.hpp"
#include "presentation/windows/rich_text.hpp"
#include "platform/windows/content_loader.hpp"
#include "platform/windows/environment.hpp"
#include "platform/windows/state_store.hpp"
#include "core/simulation.hpp"
#include "core/compiler_flow.hpp"

#include <commctrl.h>
#include <richedit.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Data.Json.h>
#include <algorithm>
#include <array>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace lgaed;
using namespace lgaed::presentation;
using namespace winrt::Windows::Data::Json;
void check(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
void pump() {MSG message{};while(PeekMessageW(&message,nullptr,0,0,PM_REMOVE))
    if(message.message!=WM_QUIT){TranslateMessage(&message);DispatchMessageW(&message);}}
struct Window {HWND value{};~Window(){if(IsWindow(value))DestroyWindow(value);}};
HWND descendant(HWND parent,int id) {
    struct Search {int id;HWND found{};} search{id};
    EnumChildWindows(parent,[](HWND item,LPARAM raw)->BOOL {
        auto& search=*reinterpret_cast<Search*>(raw);
        if(GetDlgCtrlID(item)==search.id){search.found=item;return FALSE;}return TRUE;
    },reinterpret_cast<LPARAM>(&search));
    return search.found;
}
HWND button_named(HWND parent,std::wstring_view name) {
    struct Search {std::wstring_view name;HWND found{};} search{name};
    EnumChildWindows(parent,[](HWND item,LPARAM raw)->BOOL {
        auto& search=*reinterpret_cast<Search*>(raw);wchar_t kind[32]{},label[128]{};
        GetClassNameW(item,kind,32);GetWindowTextW(item,label,128);
        if(std::wstring_view(kind)==L"Button"&&std::wstring_view(label)==search.name){search.found=item;return FALSE;}return TRUE;
    },reinterpret_cast<LPARAM>(&search));
    return search.found;
}
JsonObject simulation_block(JsonObject root) {
    return root.GetNamedArray(L"pages").GetObjectAt(0).GetNamedArray(L"blocks").GetObjectAt(1);
}
void rejected_text(std::string_view text) {
    bool full=false,metadata=false;
    try {(void)windows::parse_lesson_json(text);}catch(...){full=true;}
    try {(void)windows::parse_lesson_progress_metadata(text);}catch(...){metadata=true;}
    check(full&&metadata,"Simulation contract differs between full and metadata loaders");
}
void rejected(const JsonObject& root) {rejected_text(winrt::to_string(root.Stringify()));}
LRESULT CALLBACK preview_proc(HWND host,UINT message,WPARAM wp,LPARAM lp) {
    const auto lesson=reinterpret_cast<HWND>(GetWindowLongPtrW(host,GWLP_USERDATA));
    if(message==WM_SIZE&&lesson){MoveWindow(lesson,0,0,LOWORD(lp),HIWORD(lp),TRUE);return 0;}
    if(message==WM_DESTROY){PostQuitMessage(0);return 0;}
    return DefWindowProcW(host,message,wp,lp);
}
int preview_loop_lesson(){
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    check(SUCCEEDED(OleInitialize(nullptr)),"Cannot initialize the example preview");
    const auto edits=LoadLibraryW(L"Msftedit.dll");check(edits,"Missing native RichEdit");
    INITCOMMONCONTROLSEX common{sizeof(common),ICC_STANDARD_CLASSES};InitCommonControlsEx(&common);
    reader_theme::prepare_fonts();
    const auto environment=resolve_windows_environment({ProfileId::Codex,
        L"for-preview-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()),false});
    initialize_profile_directories(environment.paths);
    const auto lesson=windows::load_lesson(LGAED_FOR_PREVIEW,"es");
    WNDCLASSW wc{};wc.lpfnWndProc=preview_proc;wc.hInstance=GetModuleHandleW(nullptr);
    wc.lpszClassName=L"LGAED.VisualForPreview";wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    check(RegisterClassW(&wc)!=0,"Cannot register the example preview");
    RECT work{};SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);
    Window host{CreateWindowExW(WS_EX_CONTROLPARENT,wc.lpszClassName,L"Seguir un bucle for · Vista previa",
        WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,CW_USEDEFAULT,CW_USEDEFAULT,
        std::min(1160L,work.right-work.left),std::min(900L,work.bottom-work.top),nullptr,nullptr,wc.hInstance,nullptr)};
    check(host.value,"Cannot create the example preview");
    LessonViewHooks hooks;hooks.back_to_catalog=hooks.lesson_completed=[&](HWND){PostMessageW(host.value,WM_CLOSE,0,0);};
    const auto view=create_lesson_view(host.value,environment,lesson,hooks);
    check(view,"Cannot open the example lesson");
    SetWindowLongPtrW(host.value,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(view));
    RECT client{};GetClientRect(host.value,&client);MoveWindow(view,0,0,client.right,client.bottom,TRUE);
    ShowWindow(host.value,SW_SHOWNORMAL);UpdateWindow(host.value);SetFocus(view);
    MSG message{};BOOL result;
    while((result=GetMessageW(&message,nullptr,0,0))>0){
        if(dispatch_lesson_navigation(view,message)||dispatch_lesson_enter(message)||IsDialogMessageW(host.value,&message))continue;
        TranslateMessage(&message);DispatchMessageW(&message);
    }
    if(IsWindow(host.value))DestroyWindow(host.value);
    FreeLibrary(edits);OleUninitialize();return result<0?1:0;
}
void step_card_enter(const WindowsEnvironment& environment,const curriculum::Block& card) {
    auto mixed_card=JsonObject::Parse(winrt::to_hstring(card.raw_json));
    mixed_card.Insert(L"id",JsonValue::CreateStringValue(L"tarjeta_con_editor"));
    const auto lesson=windows::parse_lesson_json(std::string(R"({"id":"qa_step_card_enter","title":"Recorrido","pages":[{"blocks":[)")+
        card.raw_json+R"(]},{"blocks":[)"+winrt::to_string(mixed_card.Stringify())+
        R"(,{"type":"cpp_compiler","initialCode":"int main() { return 0; }"}]},{"blocks":[{"type":"paragraph","text":"Página siguiente."}]}]})","es");
    Window keyboard_host{CreateWindowExW(WS_EX_CONTROLPARENT,L"STATIC",L"Step card keyboard QA",
        WS_OVERLAPPEDWINDOW|WS_VISIBLE,0,0,1000,800,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr)};
    check(keyboard_host.value,"Cannot open a focusable Win32 keyboard host");
    Window page{create_lesson_view(keyboard_host.value,environment,lesson)};
    check(page.value,"Cannot open the mixed keyboard lesson");
    MoveWindow(page.value,0,0,980,720,TRUE);pump();
    const auto row=descendant(page.value,1600),simulation=GetParent(row);
    const auto label=GetDlgItem(simulation,106),previous=GetDlgItem(simulation,111),
        restart=GetDlgItem(simulation,113);
    check(row&&label&&previous&&restart,"The published step card is missing its controls");
    check(lesson_page_state(page.value).can_next,"The card-only page must already allow Continue");
    const auto counter=[&](int step){
        check(lesson_page_state(page.value).index==0&&
            edit_text(label)=="Paso "+std::to_string(step)+" de 15","Enter selected another step or left the page");
    };
    const auto press=[&](HWND control){
        SetFocus(control);
        check(GetFocus()==control,"Cannot focus the actual step card control");
        const auto dispatch=[&](UINT kind,LPARAM flags){
            MSG message{GetFocus(),kind,VK_RETURN,flags};
            if(!dispatch_lesson_enter(message)&&!IsDialogMessageW(keyboard_host.value,&message)){
                TranslateMessage(&message);DispatchMessageW(&message);
            }
            pump();
        };
        dispatch(WM_KEYDOWN,1);
        dispatch(WM_KEYDOWN,(LPARAM{1}<<30)|1);
        dispatch(WM_KEYUP,(LPARAM{3}<<30)|1);
    };
    counter(1);
    press(row);counter(2);
    press(row);counter(3);
    press(previous);counter(2);
    press(restart);counter(1);
    for(int step=2;step<=15;++step){press(row);counter(step);}
    press(row);counter(15);
    check(!IsWindowEnabled(GetDlgItem(simulation,112)),"The final card offered a sixteenth step");

    check(navigate_lesson_view(page.value,1),"Cannot open the page with the editor and step card");
    pump();
    const auto mixed_row=descendant(page.value,1600),mixed_label=GetDlgItem(GetParent(mixed_row),106);
    const auto editor=descendant(page.value,1110);
    check(mixed_row&&mixed_label&&editor,"Cannot find both the step card and the C++ editor on the mixed page");
    check(!lesson_page_state(page.value).can_next,"An unchecked C++ editor must keep the following page locked");
    press(mixed_row);
    check(edit_text(mixed_label)=="Paso 2 de 15","The card did not advance beside the pending editor");
    SetFocus(editor);
    check(GetFocus()==editor,"Cannot focus the C++ editor beside the active step card");
    const auto before=edit_text(editor);
    SendMessageW(editor,EM_SETSEL,static_cast<WPARAM>(-1),-1);
    MSG enter{editor,WM_KEYDOWN,VK_RETURN,1};
    check(!dispatch_lesson_enter(enter),"The step card stole the editor's newline");
    SendMessageW(editor,WM_KEYDOWN,VK_RETURN,1);
    SendMessageW(editor,WM_CHAR,L'\r',1);
    SendMessageW(editor,WM_KEYUP,VK_RETURN,(LPARAM{3}<<30)|1);pump();
    check(edit_text(editor)==before+'\n',"Enter did not insert exactly one newline in the C++ editor");
    check(lesson_page_state(page.value).index==1&&edit_text(mixed_label)=="Paso 2 de 15",
        "Typing a newline moved the neighboring card or navigated away");
    const auto revisit=[&](std::size_t destination,const char* expected){
        check(navigate_lesson_view(page.value,destination),"Could not revisit the simulation page");
        pump();
        const auto mounted=GetParent(descendant(page.value,1600));
        check(mounted&&edit_text(GetDlgItem(mounted,106))==expected,"Page switch lost the selected simulation step");
        return mounted;
    };
    const auto first=revisit(0,"Paso 15 de 15");
    SendMessageW(GetDlgItem(first,113),BM_CLICK,0,0);
    revisit(1,"Paso 2 de 15");
    revisit(0,"Paso 1 de 15");
}
void visual_loop_lesson(HWND host,const WindowsEnvironment& environment,const std::filesystem::path& example,
                        const std::filesystem::path& captures) {
    const auto lesson=windows::load_lesson(example,"es");
    const auto metadata=windows::load_lesson_progress_metadata(example,"es");
    const auto& blocks=lesson.pages.at(0).blocks;
    const auto card=std::ranges::find_if(blocks,[](const auto& block){
        return block.simulation&&block.simulation->view==curriculum::SimulationViewMode::stepCard;
    });
    check(card!=blocks.end(),"The published keyboard example has no step card");
    step_card_enter(environment,*card);
    Window page{create_lesson_view(host,environment,lesson)};
    check(page.value,"Cannot open the published five-resource lesson");
    MoveWindow(page.value,0,0,1040,860,TRUE);pump();
    std::vector<std::string> table{"Valor de i","Condición","Escribe","Nuevo i"};
    for(int i=0;i<=4;++i){
        const auto value=std::to_string(i);
        for(auto field:{value,value+" < 4",std::string(i<4?"true":"false"),
            i<4?value+":":std::string("Nada"),i<4?std::to_string(i+1):std::string("Sin incremento")})
            table.push_back(std::move(field));
    }
    const auto check_visual=[&](std::size_t block,const std::vector<std::string>& expected,const char* filename){
        const auto& spec=*lesson.pages.at(0).blocks.at(block).simulation;
        check(metadata.pages.at(0).blocks.at(block).simulation==spec,"The metadata and production loader disagree on a visual resource");
        std::vector<std::string> spoken;HWND visual=nullptr;
        for(const auto& region:lesson_reading_regions(page.value)){
            if(region.block_index!=block||!region.target)continue;
            const auto parent=GetParent(region.target);
            if(GetDlgCtrlID(parent)!=135)continue;
            visual=parent;
            const bool grouped_code=region.passive_label&&block==0&&region.source_text==spec.execution->code;
            auto visible_text=std::string{};
            if(grouped_code){
                std::wstring name(static_cast<std::size_t>(GetWindowTextLengthW(region.target))+1,L'\0');
                name.resize(GetWindowTextW(region.target,name.data(),static_cast<int>(name.size())));
                check(utf8(name)==spec.execution->code,"The segmented header lost its full accessible source line");
                for(int id=4000;;++id){
                    const auto piece=GetDlgItem(region.target,id);if(!piece)break;
                    check(GetWindowLongPtrW(piece,GWL_STYLE)&WS_VISIBLE,"A token of the annotated header was hidden");
                    visible_text+=edit_text(piece);
                }
            } else visible_text=edit_text(region.target);
            check((GetWindowLongPtrW(region.target,GWL_STYLE)&WS_VISIBLE)&&
                 visible_text==region.source_text&&!region.is_exercise&&!region.required_compiler,
                 "The visual narrator included hidden content, a grade or text different from the visible resource");
            RECT rc{},bounds{};GetWindowRect(region.target,&rc);GetWindowRect(visual,&bounds);
            check(rc.right>rc.left&&rc.bottom>rc.top&&rc.left>=bounds.left&&rc.right<=bounds.right&&
                  rc.top>=bounds.top&&rc.bottom<=bounds.bottom,"Resource text was outside its visual surface");
            if(!grouped_code){
                POINTL last{};const auto length=wide(region.source_text).size();
                SendMessageW(region.target,EM_POSFROMCHAR,reinterpret_cast<WPARAM>(&last),static_cast<LPARAM>(length-1));
                check(last.x>=0&&last.x<rc.right-rc.left&&last.y>=0&&last.y<rc.bottom-rc.top,
                      "A wrapped visual cell clipped the last line of its actual text");
            }
            spoken.push_back(region.source_text);
        }
        check(visual&&spoken==expected,"Visual resource narration omitted or reordered its visible texts");
        if(!captures.empty())lgaed::test::capture(GetParent(visual),captures/filename);
    };
    const std::vector<std::string> header{"for (int i{0}; i < 4; ++i)","Inicialización",
        "Crea el contador con valor cero. Se ejecuta una sola vez.","Condición","Comprueba si debe ejecutarse el cuerpo.",
        "Incremento","Aumenta el contador después de ejecutar el cuerpo."};
    const std::vector<std::string> output{"0:","Vuelta 1","1:","Vuelta 2","2:","Vuelta 3","3:","Vuelta 4",
        "Fin","Fuera","Consola","0:1:2:3:Fin"};
    check_visual(0,header,"for-annotated-header.bmp");
    check_visual(6,table,"for-iterations.bmp");
    check_visual(8,output,"for-output-tiles.bmp");
    MoveWindow(page.value,0,0,390,760,TRUE);pump();
    check_visual(0,header,"for-annotated-header-narrow.bmp");
    check_visual(6,table,"for-iterations-narrow.bmp");
    check_visual(8,output,"for-output-tiles-narrow.bmp");
}
void execution_trace_lesson(HWND host,const WindowsEnvironment& environment,const std::filesystem::path& example,
                           const std::filesystem::path& captures) {
    const auto lesson=windows::load_lesson(example,"es");
    const auto metadata=windows::load_lesson_progress_metadata(example,"es");
    check(lesson.pages.size()==2&&metadata.pages.size()==2&&lesson.state_layout.version==2,
          "Expected both published loop variants and their stable semantic owners");
    std::size_t updates=0;
    LessonViewHooks hooks;hooks.content_changed=[&](HWND){++updates;};
    Window view{create_lesson_view(host,environment,lesson,hooks)};
    check(view.value,"Couldn't open the worked example in the native reader");
    MoveWindow(view.value,0,0,1000,800,TRUE);pump();

    for(const int limit:{4,0}) {
        const unsigned page=limit==4?0:1;
        if(page)check(navigate_lesson_view(view.value,page),"The ungraded first simulation blocked normal navigation");
        const auto& blocks=lesson.pages.at(page).blocks;
        check(blocks.size()==3&&blocks[0].type==curriculum::BlockType::paragraph&&
              blocks[1].simulation&&blocks[1].simulation==metadata.pages.at(page).blocks.at(1).simulation&&
              blocks[2].type==curriculum::BlockType::paragraph,"The copyable worked example lost its surrounding prose or its parsed model");
        const auto authored=JsonObject::Parse(winrt::to_hstring(blocks[1].raw_json)).GetNamedObject(L"simulation");
        const auto steps=authored.GetNamedArray(L"steps");
        auto simulation=descendant(view.value,1105);
        check(simulation,"The worked example didn't mount the production simulator");
        const auto previous=button_named(simulation,L"Anterior"),next=button_named(simulation,L"Siguiente"),
            restart=button_named(simulation,L"Reiniciar"),output=descendant(simulation,110);
        check(previous&&next&&restart&&output,"Missing native loop controls");
        const auto saved=state::encode(read_lesson_state(view.value));
        std::vector<std::string> outputs;
        std::string stdout_so_far;
        outputs.push_back(stdout_so_far); // declaration
        for(int i=0;i<limit;++i) {
            outputs.push_back(stdout_so_far); // condition
            stdout_so_far+=std::to_string(i)+":";
            outputs.push_back(stdout_so_far); // body
            outputs.push_back(stdout_so_far); // increment
        }
        outputs.push_back(stdout_so_far); // false condition
        outputs.push_back(stdout_so_far+"Fin");
        check(steps.Size()==outputs.size(),"The exercise skipped or invented a condition, body, increment or exit");
        const auto& execution=*blocks[1].simulation->execution;
        const std::string marked_path="/simulation/steps/3/explanation";
        if(limit==4){
            const auto& marked=blocks[1].text_semantics.at(marked_path);
            check(marked.spans.size()==1&&marked.spans[0].text=="i"&&marked.spans[0].role==curriculum::SemanticRole::cpp&&
                  metadata.pages.at(page).blocks[1].text_semantics.at(marked_path)==marked,
                  "Full and progress loading lost the first increment's declared C++ span");
        }
        const auto check_step=[&](std::size_t stage) {
            check(edit_text(output)==outputs.at(stage),"The visible console is ahead of or behind the actual instruction");
            const auto& step=execution.steps.at(stage);
            const auto fragment=std::ranges::find(execution.fragments,step.fragment,&curriculum::SimulationFragment::id);
            const auto active=edit_text(descendant(simulation,106)),values=edit_text(descendant(simulation,108)),
                       condition=edit_text(descendant(simulation,134));
            check(fragment!=execution.fragments.end()&&active.find(fragment->label)!=active.npos&&active.find(fragment->text)!=active.npos,
                  "A visible step lost its active instruction or its role");
            const auto& counter=step.variables.at(0);
            check(values.find(counter.name)!=values.npos&&values.find("anterior: "+counter.before.value_or("fuera de alcance"))!=values.npos&&
                  values.find("actual: "+counter.after.value_or("fuera de alcance"))!=values.npos,
                  "The displayed counter belongs to a different point in the loop");
            check(step.condition?(condition.find(step.condition->expression)!=condition.npos&&
                  condition.find(step.condition->result?"true":"false")!=condition.npos):condition.empty(),
                  "A loop condition has an incorrect expression, result or stale value");
            if(fragment->text=="++i")check(edit_text(descendant(simulation,123)).find("i < "+std::to_string(limit))!=std::string::npos,
                  "The increment did not point back to the next condition check");
            const auto explanation=winrt::to_string(steps.GetObjectAt(static_cast<unsigned>(stage)).GetNamedString(L"explanation"));
            const auto regions=lesson_reading_regions(view.value);
            const auto before=std::ranges::find(regions,blocks.front().text,&LessonReadingRegion::source_text);
            const auto current=std::ranges::find_if(regions,[&](const auto& region) {
                return region.block_index==1&&region.source_text.find(explanation)!=std::string::npos;
            });
            const auto after=std::ranges::find(regions,blocks.back().text,&LessonReadingRegion::source_text);
            check(before!=regions.end()&&current!=regions.end()&&after!=regions.end()&&before<current&&current<after,
                  "The reader did not narrate the active instruction between its two paragraphs");
            if(limit==4){
                const auto& marked=blocks[1].text_semantics.at(marked_path);
                const auto scoped=std::ranges::count_if(regions,[&](const auto& region){
                    return region.text_semantics==marked;
                });
                check(scoped==(stage==3?1:0)&&(stage!=3||current->text_semantics==marked),
                      "A future or previous step's semantics leaked into the visible narration");
            }
            check(std::ranges::none_of(regions,[](const auto& region) {
                return region.block_index==1&&(region.is_exercise||region.required_compiler);
            }),"The walkthrough became a required exercise in the narrator");
            check(static_cast<bool>(IsWindowEnabled(previous))==(stage>0)&&
                  static_cast<bool>(IsWindowEnabled(next))==(stage+1<outputs.size()),"Incorrect navigation at a loop boundary");
            return current->key;
        };
        const auto initial_key=check_step(0);
        for(std::size_t stage=1;stage<outputs.size();++stage) {
            const auto prior_updates=updates;
            if(stage==1) {
                MSG enter{next,WM_KEYDOWN,VK_RETURN,1};
                check(!dispatch_lesson_enter(enter),"Enter in a simulation left the page");
                SendMessageW(next,WM_KEYDOWN,VK_RETURN,1);
                SendMessageW(next,WM_KEYDOWN,VK_RETURN,LPARAM{1}<<30);
                SendMessageW(next,WM_KEYUP,VK_RETURN,1);
            } else SendMessageW(next,BM_CLICK,0,0);
            pump();
            const auto current_key=check_step(stage);
            check(updates==prior_updates+1&&lesson_page_state(view.value).index==page,
                  "A step failed to notify the reader once or navigated to another page");
            if(limit==4&&(stage==2||stage==3)&&!captures.empty())
                lgaed::test::capture(view.value,captures/(stage==2?"for-first-output.bmp":"for-first-increment.bmp"));
            if(limit==4&&stage==2) {
                SendMessageW(previous,BM_CLICK,0,0);pump();(void)check_step(1);
                SendMessageW(next,BM_CLICK,0,0);pump();
                check(check_step(2)==current_key,"Replaying the first body changed its narration identity");
            }
        }
        SendMessageW(restart,BM_CLICK,0,0);pump();
        check(check_step(0)==initial_key&&state::encode(read_lesson_state(view.value))==saved,
              "Restart or exploration changed narration identity, the lesson response or progress");
    }
    DestroyWindow(view.value);view.value=nullptr;

    // Insert the standalone table block into ordinary prose, exactly as an
    // author would. Both rows must be available without advancing a walkthrough.
    const auto table_bytes=state::read_bytes(example.parent_path()/"for_case_table.json");
    auto table_page=JsonObject::Parse(winrt::to_hstring(lesson.raw_json));
    table_page.Remove(L"stateLayout");table_page.Remove(L"textSemantics");
    table_page.Insert(L"id",JsonValue::CreateStringValue(L"qa_standalone_comparison_table"));
    auto table_pages=table_page.GetNamedArray(L"pages");
    table_pages.RemoveAtEnd();
    table_pages.GetObjectAt(0).GetNamedArray(L"blocks").SetAt(1,JsonObject::Parse(
        winrt::to_hstring(std::string(table_bytes.begin(),table_bytes.end()))));
    const auto table_lesson=windows::parse_lesson_json(winrt::to_string(table_page.Stringify()),"es");
    view.value=create_lesson_view(host,environment,table_lesson);pump();
    check(view.value,"The native lesson could not mount the standalone table");
    const auto comparison=lesson_reading_regions(view.value);
    std::string comparison_text;
    for(const auto& region:comparison)if(region.block_index==1) {
        check(!region.is_exercise,"A read-only comparison table was marked as an exercise");
        comparison_text+=region.source_text+'\n';
    }
    const auto first=comparison_text.find("Límite de cuatro");
    const auto second=comparison_text.find("Límite de cero");
    check(first!=std::string::npos&&second!=std::string::npos&&first<second&&
          comparison_text.find("0:1:2:3:Fin",first)<second&&comparison_text.find("Fin",second)!=std::string::npos,
          "The standalone table failed to narrate both cases and their outputs in row order");
    DestroyWindow(view.value);view.value=nullptr;

    // Work can use the following page for a solution to a prediction. Check
    // the real page selector, controls and narration before and after grading.
    auto guarded=JsonObject::Parse(winrt::to_hstring(lesson.raw_json));
    guarded.Remove(L"stateLayout");guarded.Remove(L"textSemantics");
    guarded.Insert(L"id",JsonValue::CreateStringValue(L"qa_prediction_before_worked_loop"));
    guarded.GetNamedArray(L"pages").InsertAt(0,JsonObject::Parse(
        LR"({"blocks":[{"type":"output_prediction","question":"Predice la salida acumulada antes de explorar el recorrido.","answers":["0:1:2:3:Fin"]}]})"));
    const auto prediction=windows::parse_lesson_json(winrt::to_string(guarded.Stringify()),"es");
    Window exercise{create_lesson_view(host,environment,prediction)};
    check(exercise.value,"Couldn't open the prediction in the native reader");
    MoveWindow(exercise.value,0,0,1000,800,TRUE);pump();
    const auto locked=[&] {
        const auto regions=lesson_reading_regions(exercise.value);
        check(!navigate_lesson_view(exercise.value,1)&&!descendant(exercise.value,1105)&&
              !lesson_page_state(exercise.value).can_next&&
              std::ranges::none_of(regions,[](const auto& region) {
                  return region.key.find("/simulation/")!=std::string::npos||
                         region.source_text.find("0:1:2:3:Fin")!=std::string::npos;
              }),"The prediction disclosed the console or its walkthrough before a correct attempt");
    };
    locked();
    const auto answer=descendant(exercise.value,1002),submit=descendant(exercise.value,1003);
    check(answer&&submit,"The native output prediction has no answer or check button");
    const auto attempt=[&](const wchar_t* text) {
        SendMessageW(answer,EM_SETSEL,0,-1);
        SendMessageW(answer,EM_REPLACESEL,TRUE,reinterpret_cast<LPARAM>(text));pump();
        check(IsWindowEnabled(submit),"The completed prediction cannot be submitted");
        SendMessageW(submit,BM_CLICK,0,0);pump();
    };
    attempt(L"0:");locked();
    attempt(L"0:1:2:3:Fin");
    check(lesson_page_state(exercise.value).can_next&&navigate_lesson_view(exercise.value,1)&&
          descendant(exercise.value,1105),"The correctly answered prediction did not reveal the worked walkthrough");
}
void empty_text_contracts(std::string_view source) {
    struct Case {
        const wchar_t* json;
        std::vector<curriculum::SimulationValue> values;
    };
    const std::vector<Case> cases{
        {L"[]",{}},
        {L"[\"\"]",{std::string("")}},
        {L"[\"\",\"patio\",\"patio\"]",{std::string(""),std::string("patio"),std::string("patio")}},
        {L"[\"\",\" \"]",{std::string(""),std::string(" ")}}
    };
    for(const auto& sample:cases) {
        auto root=JsonObject::Parse(winrt::to_hstring(source));
        auto simulation=simulation_block(root).GetNamedObject(L"simulation");
        simulation.Insert(L"valueType",JsonValue::CreateStringValue(L"text"));
        simulation.Insert(L"values",JsonArray::Parse(sample.json));
        JsonObject scenario;
        scenario.Insert(L"id",JsonValue::CreateStringValue(L"empty-labels"));
        scenario.Insert(L"label",JsonValue::CreateStringValue(L"Etiquetas vacías y espacios"));
        scenario.Insert(L"values",JsonArray::Parse(sample.json));
        JsonArray scenarios;scenarios.Append(scenario);simulation.Insert(L"scenarios",scenarios);
        const auto authored=winrt::to_string(root.Stringify());
        const auto full=windows::parse_lesson_json(authored,"es");
        const auto progress=windows::parse_lesson_progress_metadata(authored,"es");
        const auto& spec=full.pages.at(0).blocks.at(1).simulation;
        check(spec&&progress.pages.at(0).blocks.at(1).simulation==spec,
            "Empty-label data has different full/progress loading contracts");
        check(spec->text_values&&spec->values==sample.values&&spec->scenarios.size()==1&&
            spec->scenarios.front().values==sample.values,
            "Loading changed empty labels, meaningful spaces or the number of values");
    }
}
void invalid_contracts(std::string_view source) {
    for(const auto id:{L"",L" \t\r\n",L"\u0085",L"\u2003"}) {
        auto root=JsonObject::Parse(winrt::to_hstring(source));
        simulation_block(root).Insert(L"id",JsonValue::CreateStringValue(id));rejected(root);
    }
    for(const auto path:{L"model",L"view",L"valueType"}) {
        auto root=JsonObject::Parse(winrt::to_hstring(source));
        simulation_block(root).GetNamedObject(L"simulation").Insert(path,JsonValue::CreateStringValue(L"unknown"));rejected(root);
    }
    for(const auto number:{-2147483649.0,2147483648.0,1.5}) {
        auto root=JsonObject::Parse(winrt::to_hstring(source));auto values=JsonArray{};
        values.Append(JsonValue::CreateNumberValue(number));
        simulation_block(root).GetNamedObject(L"simulation").Insert(L"values",values);rejected(root);
    }
    for(const auto payload:{L"[true]",L"[\"7\"]",L"{}"}) {
        auto root=JsonObject::Parse(winrt::to_hstring(source));
        simulation_block(root).GetNamedObject(L"simulation").Insert(L"values",JsonValue::Parse(payload));rejected(root);
    }
    for(const auto payload:{L"{unknown}",L"{value",L"value}",
            L"{countedIndex}",L"{originIndex}",L"{value}:{originIndex}"}) {
        auto root=JsonObject::Parse(winrt::to_hstring(source));
        simulation_block(root).GetNamedObject(L"simulation").Insert(L"outputTemplate",JsonValue::CreateStringValue(payload));rejected(root);
    }
    for(const auto invalid:{"\\ud800","\\udc00"}) {
        // Keep the malformed escape in the source bytes: converting an actual
        // lone UTF-16 surrogate to UTF-8 here could replace it before loading.
        const auto reject_surrogate=[&](const JsonObject& root) {
            auto raw=winrt::to_string(root.Stringify());
            const std::string marker="QA_INVALID_SURROGATE";const auto position=raw.find(marker);
            check(position!=raw.npos,"Missing malformed Unicode fixture marker");
            raw.replace(position,marker.size(),invalid);rejected_text(raw);
        };
        const auto surrogate=JsonValue::CreateStringValue(L"QA_INVALID_SURROGATE");
        for(const auto field:{L"title",L"description",L"id"}) {
            auto root=JsonObject::Parse(winrt::to_hstring(source));
            simulation_block(root).Insert(field,surrogate);
            reject_surrogate(root);
        }
        auto root=JsonObject::Parse(winrt::to_hstring(source));
        auto value=simulation_block(root).GetNamedObject(L"simulation");
        value.Insert(L"valueType",JsonValue::CreateStringValue(L"text"));
        value.Remove(L"scenarios");auto values=JsonArray{};
        values.Append(surrogate);value.Insert(L"values",values);reject_surrogate(root);
        root=JsonObject::Parse(winrt::to_hstring(source));
        simulation_block(root).GetNamedObject(L"simulation").GetNamedObject(L"explanations").Insert(
            L"initial",surrogate);reject_surrogate(root);
    }
    auto root=JsonObject::Parse(winrt::to_hstring(source));
    auto simulation=simulation_block(root).GetNamedObject(L"simulation");
    simulation.Insert(L"sort",JsonValue::CreateBooleanValue(false));
    simulation.Insert(L"values",JsonArray::Parse(L"[3,2]"));rejected(root);
    root=JsonObject::Parse(winrt::to_hstring(source));
    simulation_block(root).Insert(L"correctIndex",JsonValue::CreateNumberValue(0));rejected(root);
    root=JsonObject::Parse(winrt::to_hstring(source));
    simulation_block(root).GetNamedObject(L"simulation").GetNamedObject(L"labels").Remove(L"end");rejected(root);
    root=JsonObject::Parse(winrt::to_hstring(source));
    simulation_block(root).GetNamedObject(L"simulation").Insert(L"scenarios",JsonArray::Parse(
        LR"([{"id":"same","label":"Uno","values":[1]},{"id":"same","label":"Dos","values":[2]}])"));rejected(root);
}
// Exercise the actual published U4L10 step-card contract without any
// curricular prerequisites, audio synthesis or real student state.
int step_card_hover_wheel(const std::filesystem::path& source) {
    check(SUCCEEDED(OleInitialize(nullptr)),"Cannot initialize step-card wheel QA");
    struct OleScope{~OleScope(){OleUninitialize();}} ole;
    INITCOMMONCONTROLSEX common{sizeof(common),ICC_STANDARD_CLASSES};
    check(InitCommonControlsEx(&common)!=FALSE,"Cannot initialize native controls");
    reader_theme::prepare_fonts();

    const auto original=windows::load_lesson(source,"es");
    const curriculum::Block* card=nullptr;
    for(const auto& page:original.pages)for(const auto& block:page.blocks)
        if(block.id=="aporte_final_de_la_recarga"&&block.simulation&&
            block.simulation->view==curriculum::SimulationViewMode::stepCard)card=&block;
    check(card&&card->simulation->execution,"The current U4L10 recharge card was not found");
    const auto& trace=*card->simulation->execution;
    const auto charge=std::ranges::find_if(trace.steps,[](const auto& step){return step.fragment=="carga";});
    check(charge!=trace.steps.end(),"The recharge trace has no charge step");
    const auto output=std::ranges::find_if(trace.steps,[](const auto& step){return !step.output.empty();});
    check(output!=trace.steps.end(),"The recharge trace has no visible console step");

    // Use the complete published block, not hard-coded narration text.
    // Add space on both sides so even the first source row can be centered
    // with enough scroll distance for a full notch in either direction.
    std::string prefix,tail;
    for(int i=0;i<14;++i)
        prefix+=R"({"type":"paragraph","text":"Texto previo para comprobar el desplazamiento."},)";
    for(int i=0;i<35;++i)
        tail+=R"(,{"type":"paragraph","text":"Texto posterior para comprobar el desplazamiento."})";
    const auto lesson=windows::parse_lesson_json(
        std::string(R"({"id":"qa_step_card_wheel","title":"Desplazamiento","pages":[{"blocks":[)")+
        prefix+card->raw_json+tail+R"(]}]})","es");
    const auto environment=resolve_windows_environment({ProfileId::Codex,
        L"step-card-wheel-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()),false});
    check(!std::filesystem::exists(environment.paths.root),"Step-card wheel QA profile already exists");
    initialize_profile_directories(environment.paths);
    {
        state::StateStore store(environment.paths.root);auto data=store.load();
        data.preferences["native_windows"]["ui_language"]=std::string("es");
        data.preferences["qa_step_card_wheel"]["keep"]=std::string("Datos ajenos intactos.");
        store.save(data);
    }
    Window host{CreateWindowExW(WS_EX_CONTROLPARENT|WS_EX_NOACTIVATE,L"STATIC",
        L"Isolated step-card wheel QA",WS_OVERLAPPEDWINDOW,0,0,1200,850,
        nullptr,nullptr,GetModuleHandleW(nullptr),nullptr)};
    check(host.value,"Cannot create the isolated lesson host");
    std::size_t notifications=0;LessonViewHooks hooks;
    hooks.content_changed=[&](HWND){++notifications;};
    Window page{create_lesson_view(host.value,environment,lesson,hooks)};
    check(page.value,"Cannot open the isolated lesson view");
    std::array<BYTE,256> previous_keys{};
    check(GetKeyboardState(previous_keys.data())!=FALSE,"Cannot preserve QA keyboard state");
    struct RestoreKeys{std::array<BYTE,256>& keys;~RestoreKeys(){SetKeyboardState(keys.data());}} restore{previous_keys};
    auto keys=previous_keys;
    for(const int key:{VK_CONTROL,VK_LCONTROL,VK_RCONTROL,VK_SHIFT,VK_LSHIFT,VK_RSHIFT,VK_MENU,VK_LMENU,VK_RMENU})keys[key]=0;
    check(SetKeyboardState(keys.data())!=FALSE,"Cannot clear QA keyboard modifiers");

    const auto script=[&]{
        std::vector<std::pair<std::string,std::string>> result;
        for(const auto& region:lesson_reading_regions(page.value))
            result.emplace_back(region.key,region.source_text);
        return result;
    };
    const auto logical=[&](int value){return MulDiv(value,static_cast<int>(GetDpiForWindow(page.value)),96);};
    for(const int scale:{100,150}) {
        const int width=scale==100?1200:640;
        update_lesson_preferences(page.value,[scale](state::StateData& data){
            data.preferences["lesson_text_size_settings"]["global_scale"]=std::int64_t{scale};
        });
        MoveWindow(page.value,0,0,logical(width),logical(680),TRUE);pump();
        HWND simulation=nullptr;
        EnumChildWindows(page.value,[](HWND child,LPARAM raw)->BOOL{
            wchar_t type[96]{};GetClassNameW(child,type,96);
            if(std::wstring_view(type)!=L"LearnGameAndEngineDev.Simulation")return TRUE;
            *reinterpret_cast<HWND*>(raw)=child;return FALSE;
        },reinterpret_cast<LPARAM>(&simulation));
        check(simulation,"Missing native simulation");
        const auto row=GetDlgItem(simulation,1600),pane=GetParent(simulation);
        check(row&&pane,"Missing actual source row or lesson viewport");
        const auto button=GetDlgItem(simulation,112),reset=GetDlgItem(simulation,113);
        const auto explanation=GetDlgItem(simulation,107),variable=GetDlgItem(simulation,108),
            console=GetDlgItem(simulation,110);
        check(button&&reset&&explanation&&variable&&console,"Missing step-card controls");

        const auto select_step=[&](std::size_t index){
            if(IsWindowEnabled(reset))SendMessageW(reset,BM_CLICK,0,0);
            for(std::size_t n=0;n<index;++n){
                check(IsWindowEnabled(button)!=FALSE,"Cannot reach the published step");
                SendMessageW(button,BM_CLICK,0,0);pump();
            }
            check(edit_text(explanation)==trace.steps[index].explanation,
                "The visible explanation does not match the selected published step");
            check(std::ranges::any_of(lesson_reading_regions(page.value),[&](const auto& region){
                return region.target==explanation&&region.source_text==trace.steps[index].explanation;
            }),"The selected explanation is missing from narration");
        };
        const auto position=[&]{
            SCROLLINFO info{sizeof(info),SIF_RANGE|SIF_PAGE|SIF_POS};
            check(GetScrollInfo(pane,SB_VERT,&info)!=FALSE,"Cannot inspect the lesson scrollbar");
            return info;
        };
        const auto viewport=[&]{
            RECT rect{};GetClientRect(pane,&rect);
            MapWindowPoints(pane,nullptr,reinterpret_cast<POINT*>(&rect),2);return rect;
        };
        const auto align=[&](HWND target){
            // Bring the actual hovered control inside the lesson viewport
            // without clicking, moving the physical cursor or taking focus.
            SendMessageW(page.value,WM_VSCROLL,SB_TOP,0);pump();
            for(int pass=0;pass<500;++pass){
                RECT bounds{};GetWindowRect(target,&bounds);const auto visible=viewport();
                const auto center=(bounds.top+bounds.bottom)/2;
                const auto middle=(visible.top+visible.bottom)/2;
                if(std::abs(center-middle)<=logical(40))return;
                const auto old=position().nPos;
                SendMessageW(page.value,WM_VSCROLL,center>middle?SB_LINEDOWN:SB_LINEUP,0);pump();
                if(position().nPos==old)break;
            }
            throw std::runtime_error("Cannot position the hovered step-card control");
        };
        const auto wheel=[&](HWND target,int delta){
            RECT bounds{},visible{};GetWindowRect(target,&bounds);const auto outer=viewport();
            check(IntersectRect(&visible,&bounds,&outer)!=FALSE,"Wheel target is outside the viewport");
            POINT screen{(visible.left+visible.right)/2,(visible.top+visible.bottom)/2};
            auto client=screen;ScreenToClient(target,&client);
            SendMessageW(target,WM_MOUSEMOVE,0,MAKELPARAM(client.x,client.y));
            SendMessageW(target,WM_MOUSEWHEEL,MAKEWPARAM(0,static_cast<WORD>(delta)),
                MAKELPARAM(screen.x,screen.y));pump();
        };
        const auto test=[&](HWND target){
            check((GetWindowLongPtrW(target,GWL_STYLE)&WS_VSCROLL)==0,
                "A fully expanded step-card field still owns a native vertical scrollbar");
            align(target);
            const auto before=position().nPos,notch=logical(100);
            const auto range=position();
            check(before>=notch&&range.nMax-static_cast<int>(range.nPage)-before>=notch,
                "The step-card wheel regression would be clamped");
            const auto prior_text=edit_text(target);const auto prior_script=script();
            const auto focus=GetFocus(),capture=GetCapture();
            const auto prior_notifications=notifications;
            const auto prior_page=lesson_page_state(page.value);
            CHARRANGE selection{};POINT offset{};
            SendMessageW(target,EM_EXGETSEL,0,reinterpret_cast<LPARAM>(&selection));
            SendMessageW(target,EM_GETSCROLLPOS,0,reinterpret_cast<LPARAM>(&offset));
            const auto unchanged=[&]{
                CHARRANGE now{};POINT inner{};
                SendMessageW(target,EM_EXGETSEL,0,reinterpret_cast<LPARAM>(&now));
                SendMessageW(target,EM_GETSCROLLPOS,0,reinterpret_cast<LPARAM>(&inner));
                const auto state=lesson_page_state(page.value);
                check(GetFocus()==focus&&GetCapture()==capture&&
                    edit_text(target)==prior_text&&script()==prior_script&&
                    selection.cpMin==now.cpMin&&selection.cpMax==now.cpMax&&
                    offset.x==inner.x&&offset.y==inner.y&&
                    notifications==prior_notifications&&state.index==prior_page.index&&state.can_next==prior_page.can_next,
                    "Wheel movement changed the selected step, narration, selection, focus or navigation");
            };
            wheel(target,-WHEEL_DELTA);
            check(position().nPos==before+notch,"A downward wheel notch was swallowed or duplicated by the step card");
            unchanged();
            wheel(target,WHEEL_DELTA);
            check(position().nPos==before,"An upward wheel notch failed to return to the original lesson position");
            unchanged();
            wheel(target,-WHEEL_DELTA/2);wheel(target,-WHEEL_DELTA/2);
            const auto half=MulDiv(WHEEL_DELTA/2,notch,WHEEL_DELTA);
            check(position().nPos==before+2*half,"Two partial wheel gestures did not reach the lesson");
            unchanged();
        };
        select_step(static_cast<std::size_t>(charge-trace.steps.begin()));
        test(explanation);test(variable);test(row);
        select_step(static_cast<std::size_t>(output-trace.steps.begin()));
        test(console);
        const auto back=GetDlgItem(simulation,111);
        const auto bounds=[](HWND target){
            RECT result{};check(GetWindowRect(target,&result)!=FALSE,"Missing simulation bounds");
            return result;
        };
        const auto verify_navigation=[&]{
            const auto initial=position();
            const auto code=bounds(row),next_rect=bounds(button),previous_rect=bounds(back);
            const auto click=[&](HWND target){
                check(IsWindowEnabled(target)!=FALSE,"Missing step button");
                SendMessageW(target,BM_CLICK,0,0);pump();
                const auto after=position();
                const auto fixed=[&](HWND control,const RECT& before){
                    const auto now=bounds(control);return EqualRect(&now,&before)!=FALSE;
                };
                check(after.nPos==initial.nPos&&after.nMax==initial.nMax&&fixed(row,code)&&
                    fixed(button,next_rect)&&fixed(back,previous_rect),"Step navigation moved the lesson, source or buttons");
            };
            for(std::size_t i=1;i<trace.steps.size();++i)click(button);
            for(std::size_t i=1;i<trace.steps.size();++i)click(back);
        };
        select_step(0);align(button);verify_navigation();
        SendMessageW(pane,WM_VSCROLL,SB_BOTTOM,0);pump();verify_navigation();
        check(!IsWindowVisible(host.value),"QA exposed its hidden host");
        std::cout<<"PASS published recharge step card, scale "<<scale
            <<": explanation, variable, source and console forward the wheel without a click or narration change\n";
    }
    check(flush_lesson_view(page.value),"Cannot flush the isolated QA profile");
    const auto saved=state::StateStore(environment.paths.root).load();
    check(state::string_value(saved,"qa_step_card_wheel","keep")=="Datos ajenos intactos.",
        "The unrelated QA preference changed");
    return 0;
}

}

int main(int argc,char** argv)try {
    if(argc==2&&std::string_view(argv[1])=="--preview-for")return preview_loop_lesson();
    if(argc==3&&std::string_view(argv[1])=="--step-card-wheel")
        return step_card_hover_wheel(std::filesystem::path(wide(argv[2])));
    check(argc==5||argc==6,"Expected array, text and execution-trace examples, stateLayout and an optional captures directory");
    const auto bytes=state::read_bytes(std::filesystem::path(wide(argv[1])));
    const std::string example(bytes.begin(),bytes.end());
    // The documentation example is loaded verbatim. Only the surrounding QA
    // lesson is synthetic; no current lesson or student state is rewritten.
    const std::string source=std::string(R"({"id":"qa_simulation_lesson","title":"Simulación nativa","pages":[{"blocks":[{"type":"paragraph","text":"Este párrafo conserva su propia lectura y su pausa."},)")+example+
        R"(]},{"blocks":[{"type":"paragraph","text":"Página posterior sin ejercicio artificial."}]}]})";
    const auto lesson=windows::parse_lesson_json(source,"es");
    const auto metadata=windows::parse_lesson_progress_metadata(source,"es");
    const auto& block=lesson.pages.at(0).blocks.at(1);
    check(block.type==curriculum::BlockType::simulation&&block.simulation&&
        metadata.pages.at(0).blocks.at(1).simulation==block.simulation,
        "Full and read-only loading disagree on the simulation contract");
    check(!block.output_check&&!block.compile_check,
        "Exploration unexpectedly became a graded compiler activity");
    const auto trace=curriculum::build_simulation_trace(*block.simulation);
    check(trace.frames.size()>2&&!trace.groups.empty(),"The authored example has no real computed traversal");
    check(trace.frames.front().explanation.find("Datos pendientes por contar: 9.")!=std::string::npos &&
          trace.frames[1].explanation.find("Progreso: 1 de 9; posiciones pendientes: 8.")!=std::string::npos &&
          trace.frames[3].explanation.find("Después de decidir, posiciones pendientes: 7.")!=std::string::npos &&
          trace.frames.back().explanation.find("Posiciones pendientes: 0.")!=std::string::npos,
        "The documented numeric explanation lost dynamic processed/remaining counts");
    const std::vector<std::string> numeric_decisions{
        "supera el máximo anterior de 0.",
        "supera el máximo anterior de 2.",
        "iguala el máximo anterior de 3.",
        "es menor que el máximo anterior de 3."
    };
    check(trace.candidate_frames.size()==numeric_decisions.size(),
        "The documented numeric example changed its number of group decisions");
    for(std::size_t i=0;i<numeric_decisions.size();++i)
        check(trace.frames.at(trace.candidate_frames[i]).explanation.find(
            numeric_decisions[i])!=std::string::npos,
            "A numeric group compared its new maximum with itself");
    check(trace.source_indices==std::vector<std::size_t>{2,6,1,4,7,0,3,8,5} &&
          trace.frames[1].explanation.find("casilla 0 de la copia ordenada, que procede del índice original 2")!=std::string::npos &&
          trace.frames[2].explanation.find("casilla 1, procedente del índice original 6")!=std::string::npos &&
          trace.frames[3].phase==curriculum::SimulationPhase::new_maximum &&
          trace.frames[3].explanation.find("casilla") == std::string::npos,
        "The documented numeric example lost the calculated counted/origin indices");
    // Work can also use the previous maximum in outputTemplate, which is
    // evaluated BEFORE storing the decision frame. Both native loader paths
    // must retain that same prior maximum, not accidentally print the new one.
    auto comparison_root=JsonObject::Parse(winrt::to_hstring(source));
    simulation_block(comparison_root).GetNamedObject(L"simulation").Insert(
        L"outputTemplate",JsonValue::CreateStringValue(
            L"{value}:{frequency}/{previousMaximum}"));
    const auto comparison_source=winrt::to_string(comparison_root.Stringify());
    const auto full_comparison=windows::parse_lesson_json(comparison_source,"es");
    const auto progress_comparison=windows::parse_lesson_progress_metadata(comparison_source,"es");
    const auto& compared=*full_comparison.pages.at(0).blocks.at(1).simulation;
    check(progress_comparison.pages.at(0).blocks.at(1).simulation==compared &&
        curriculum::build_simulation_trace(compared).frames.back().output==
            "2:2/0\n3:3/2\n7:3/3\n9:1/3\n",
        "A group output borrowed the new maximum or differed between native loaders");
    invalid_contracts(source);
    empty_text_contracts(source);

    // Consume the exact documented text example, not a hand-transcribed
    // approximation. Neither the lesson parser nor QA may normalize empty
    // strings into absent items or spaces into the empty string.
    const auto text_bytes=state::read_bytes(std::filesystem::path(wide(argv[3])));
    const std::string text_example(text_bytes.begin(),text_bytes.end());
    const auto original_position=source.find(example);
    check(original_position!=std::string::npos,
        "Cannot locate the numeric example inside its synthetic lesson");
    const auto text_source=source.substr(0,original_position)+text_example+
        source.substr(original_position+example.size());
    const auto text_lesson=windows::parse_lesson_json(text_source,"es");
    const auto text_metadata=windows::parse_lesson_progress_metadata(text_source,"es");
    const auto& text_block=text_lesson.pages.at(0).blocks.at(1);
    check(text_block.type==curriculum::BlockType::simulation&&text_block.simulation&&
        text_metadata.pages.at(0).blocks.at(1).simulation==text_block.simulation&&
        text_block.simulation->text_values,
        "Actual text example differs between full and progress loading");
    const auto& text_spec=*text_block.simulation;
    struct TextExampleCase {
        const char* scenario;
        std::size_t groups,maximum;
        std::vector<std::string> leaders;
        std::string output;
    };
    const std::vector<TextExampleCase> text_example_cases{
        {"initial",2,2,{"patio"},"[]=1\n[patio]=2\n"},
        {"coleccion_vacia",0,0,{},""},
        {"cadena_vacia",1,1,{""},"[]=1\n"},
        {"patio_repetido",2,2,{"patio"},"[]=1\n[patio]=2\n"},
        {"vacia_y_espacio",2,1,{""," "},"[]=1\n[ ]=1\n"},
        {"empate_y_espacios",3,1,{""," ","casa"},"[]=1\n[ ]=1\n[casa]=1\n"},
        {"desorden_y_repeticiones",3,2,{"sol"},"[]=1\n[ ]=1\n[sol]=2\n"}
    };
    check(text_spec.scenarios.size()+1==text_example_cases.size(),
        "The documented text example lost a scenario");
    // Published source-independent group oracles: first group starts at
    // maximum zero; subsequent ties and increases compare to the maximum
    // already observed BEFORE their decision, never the newly written one.
    const std::vector<std::vector<std::size_t>> prior_maxima{
        {0,1},{},{0},{0,1},{0,1},{0,1,1},{0,1,1}
    };
    check(prior_maxima.size()==text_example_cases.size(),
        "The maximum oracle no longer covers every authored text scenario");
    for(std::size_t i=0;i<text_example_cases.size();++i){
        const auto& expected=text_example_cases[i];
        const auto& applied=i==0?text_spec.values:text_spec.scenarios[i-1].values;
        check(i==0||text_spec.scenarios[i-1].id==expected.scenario,
            "A documented text example scenario changed its identity/order");
        const auto computed=curriculum::build_simulation_trace(text_spec,applied);
        const auto& final=computed.frames.back();
        std::vector<std::string> leaders;
        for(const auto& value:final.leaders){
            check(std::holds_alternative<std::string>(value),
                "A text example candidate became a numeric value");
            leaders.push_back(std::get<std::string>(value));
        }
        check(computed.groups.size()==expected.groups&&
            final.maximum==expected.maximum&&
            final.output==expected.output&&leaders==expected.leaders,
            "The real text example's groups, empty/space candidates or stdout changed");
        check(computed.candidate_frames.size()==prior_maxima[i].size(),
            "A text scenario has an unexpected number of comparison frames");
        for(std::size_t j=0;j<prior_maxima[i].size();++j){
            const auto& decision=computed.frames.at(computed.candidate_frames[j]);
            const auto previous=std::to_string(prior_maxima[i][j]);
            const bool exact =
                (decision.phase==curriculum::SimulationPhase::new_maximum &&
                 decision.explanation.find("Supera el máximo anterior de "+previous+":")!=std::string::npos)||
                (decision.phase==curriculum::SimulationPhase::tie &&
                 decision.explanation.find("Iguala el máximo anterior de "+previous)!=std::string::npos)||
                (decision.phase==curriculum::SimulationPhase::below_maximum &&
                 decision.explanation.find("por debajo del máximo anterior de "+previous+".")!=std::string::npos);
            check(exact,"The real text scenario narrated a stale maximum at a group decision");
        }
        if(applied.empty()) {
            check(computed.frames.size()==1&&
                computed.frames.front().explanation.find(
                    "Etiquetas procesadas: 0; pendientes: 0.")!=std::string::npos,
                "The documented empty scenario invented a processed item");
        } else {
            const auto first_progress="Progreso: 1 de "+std::to_string(applied.size())+
                "; etiquetas pendientes: "+std::to_string(applied.size()-1)+".";
            check(computed.frames[1].explanation.find(first_progress)!=std::string::npos&&
                final.explanation.find("Etiquetas pendientes: 0.")!=std::string::npos,
                "The documented text scenario lost the dynamic pending count");
        }
        if(std::string_view(expected.scenario)=="desorden_y_repeticiones")
            check(computed.source_indices==std::vector<std::size_t>{3,1,0,2} &&
                computed.frames[1].explanation.find("casilla 0 de la copia ordenada, procedente del índice original 3")!=std::string::npos &&
                computed.frames[6].explanation.find("casilla 3, procedente del índice original 2")!=std::string::npos &&
                computed.frames[6].phase==curriculum::SimulationPhase::advance,
                "The documented text scenario confused repeated labels or empty-string origin indices");
    }

    // Stable publications keep integer JSON tokens exactly, as required by
    // the pre-existing fingerprint scanner. The isolated block adapter can
    // accept a numerically integral JSON value, but a v2 lesson cannot.
    const auto layout_bytes=state::read_bytes(std::filesystem::path(wide(argv[2])));
    const auto stable_root=JsonObject::Parse(winrt::to_hstring(source));
    stable_root.Insert(L"stateLayout",JsonObject::Parse(winrt::to_hstring(std::string(layout_bytes.begin(),layout_bytes.end()))));
    const auto stable_source=winrt::to_string(stable_root.Stringify());
    check(windows::parse_lesson_json(stable_source,"es").state_layout.version==2&&
        windows::parse_lesson_progress_metadata(stable_source,"es").state_layout.version==2,
        "The authored stable simulation fixture is invalid");
    const auto decimal_token=[](std::string text,std::string_view suffix) {
        const auto values=text.find("\"values\":[");check(values!=text.npos,"Missing numeric fixture values");
        const auto end=text.find_first_of(",]",values+10);check(end!=text.npos,"Missing numeric fixture delimiter");
        text.insert(end,suffix);return text;
    };
    for(const auto suffix:{".0","e0"}) {
        const auto standalone=decimal_token(winrt::to_string(JsonObject::Parse(winrt::to_hstring(source)).Stringify()),suffix);
        check(windows::parse_lesson_json(standalone,"es").pages[0].blocks[1].simulation==block.simulation&&
            windows::parse_lesson_progress_metadata(standalone,"es").pages[0].blocks[1].simulation==block.simulation,
            "An integral standalone numeric token changed the model");
        rejected_text(decimal_token(stable_source,suffix));
    }

    // A reference keeps the same ordinary gate, without treating the simulator
    // as an exercise or accepting an invented simulation response.
    auto reference_lesson=lesson;
    curriculum::Block compiler;compiler.type=curriculum::BlockType::cpp_compiler;
    compiler.stable_id="qa_compiler";compiler.output_check=curriculum::OutputCheck{};
    compiler.output_check->cases.push_back({"",{"7"}});
    reference_lesson.state_layout.version=1;
    reference_lesson.pages.at(0).blocks.insert(reference_lesson.pages.at(0).blocks.begin()+1,compiler);
    reference_lesson.reference_after.push_back({"qa_compiler",{block.stable_id}});
    curriculum::validate_reference_relationships(reference_lesson);
    const auto& reference=reference_lesson.pages[0].blocks[2];
    check(!curriculum::compiler_reference_available(reference_lesson,0,reference,
        {{"qa_compiler",false}},[](const auto&){return false;}),"A simulation reference ignored its prerequisite");
    check(curriculum::compiler_reference_available(reference_lesson,0,reference,
        {{"qa_compiler",true}},[](const auto&){return true;}),"A completed prerequisite cannot reveal its simulation reference");

    check(SUCCEEDED(OleInitialize(nullptr)),"Cannot initialize the native simulation host");
    const auto edits=LoadLibraryW(L"Msftedit.dll");check(edits,"Missing native RichEdit");
    INITCOMMONCONTROLSEX common{sizeof(common),ICC_STANDARD_CLASSES};InitCommonControlsEx(&common);
    reader_theme::prepare_fonts();
    Window host{CreateWindowExW(WS_EX_NOACTIVATE,L"STATIC",L"Isolated simulation lesson QA",
        WS_OVERLAPPEDWINDOW,0,0,1000,800,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr)};
    check(host.value,"Cannot create a native lesson host");
    // The actual native reader, its console captions and the simulation all
    // share this RichEdit zoom helper. Verify Win32 accepts the fractions;
    // neither zooming nor approximating 101% may rewrite student text.
    {
        Window zoom_field{CreateWindowExW(0,MSFTEDIT_CLASS,L"",
            WS_CHILD|WS_VISIBLE|ES_MULTILINE,0,0,320,120,host.value,
            nullptr,GetModuleHandleW(nullptr),nullptr)};
        check(zoom_field.value,"Cannot create native RichEdit zoom test");
        constexpr std::string_view sample="borrador conservado\nsegunda línea";
        set_edit_text(zoom_field.value,sample);
        for(const int requested:{25,50,100,101,110,125,150}){
            check(set_rich_text_zoom(zoom_field.value,requested),
                "The shared zoom helper was rejected by native RichEdit");
            int numerator=0,denominator=0;
            check(SendMessageW(zoom_field.value,EM_GETZOOM,
                reinterpret_cast<WPARAM>(&numerator),
                reinterpret_cast<LPARAM>(&denominator))!=FALSE&&
                numerator>=1&&numerator<=64&&denominator>=1&&denominator<=64,
                "The shared zoom helper produced an invalid native fraction");
            check(std::abs(MulDiv(numerator,100,denominator)-requested)<=1,
                "RichEdit accepted the zoom but rendered a different percentage");
            check(edit_text(zoom_field.value)==sample,
                "Applying native zoom changed the student's original text");
        }
        check(!set_rich_text_zoom(nullptr,150),
            "The shared zoom helper accepted a nonexistent native window");
    }
    const auto environment=resolve_windows_environment({ProfileId::Codex,
        L"simulation-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()),false});
    initialize_profile_directories(environment.paths);
    execution_trace_lesson(host.value,environment,std::filesystem::path(wide(argv[4])),
                         argc==6?std::filesystem::path(wide(argv[5])):std::filesystem::path{});
    visual_loop_lesson(host.value,environment,std::filesystem::path(wide(argv[4])).parent_path()/"for_visual_lesson.json",
                       argc==6?std::filesystem::path(wide(argv[5])):std::filesystem::path{});
    state::Draft draft;draft.source="int conserva = 7;\r\n";draft.input="valor\t7\n";
    {
        state::StateStore store(environment.paths.root);auto data=store.load();
        data.preferences["qa_simulation_unrelated"]["keep"]=std::string("Conserva mis datos.");
        state::put_draft(data,"qa_simulation_unrelated_editor",draft);store.save(data);
    }
    std::size_t changed=0;
    LessonViewHooks hooks;hooks.content_changed=[&](HWND){++changed;};
    auto loaded=lesson;
    loaded.pages.at(0).blocks.at(1).text_semantics["/description"]={block.simulation->description,{}};
    Window view{create_lesson_view(host.value,environment,loaded,hooks)};
    check(view.value,"Cannot create the integrated simulation lesson");
    MoveWindow(view.value,0,0,1000,800,TRUE);pump();
    const auto simulator=descendant(view.value,1105);
    check(simulator,"The actual lesson did not create its SimulationView child");
    const auto before=lesson_reading_regions(view.value);
    const auto paragraph=std::ranges::find_if(before,[](const auto& region){return region.block_index==0;});
    check(paragraph!=before.end(),"The preceding paragraph disappeared");
    for(const auto& region:before)if(region.block_index==1)
        check(!region.is_exercise&&!region.required_compiler,"Simulation narration was assigned a grade gate");
    const auto described=std::ranges::find_if(before,[&](const auto& region){return region.source_text==block.simulation->description;});
    check(described!=before.end()&&described->text_semantics==loaded.pages[0].blocks[1].text_semantics.at("/description"),
        "Authored simulation description semantics were not preserved");
    const auto next=button_named(simulator,L"Siguiente"),previous=button_named(simulator,L"Anterior");
    check(next&&previous&&IsWindowEnabled(next)&&!IsWindowEnabled(previous),"Initial native simulation buttons are inconsistent");
    // Opening a lesson in an established profile may schedule its initial
    // page/coverage migration. Finish that ordinary persistence before
    // taking the strict no-mutation baseline for simulation interactions.
    check(flush_lesson_view(view.value),"Cannot settle initial simulation lesson state");
    const auto previous_state=read_lesson_state(view.value);
    const auto previous_disk=state::StateStore(environment.paths.root).load();
    check(previous_disk==previous_state,"Initial simulation state was not saved");
    const auto notifications=changed;
    SendMessageW(next,BM_CLICK,0,0);pump();
    const auto after=lesson_reading_regions(view.value);
    const auto preserved=std::ranges::find_if(after,[&](const auto& region){return region.key==paragraph->key;});
    check(preserved!=after.end()&&preserved->source_text==paragraph->source_text&&
        preserved->anchor==paragraph->anchor&&preserved->text_semantics==paragraph->text_semantics,
        "A simulation step changed the preceding paragraph's pause identity");
    check(changed==notifications+1&&lesson_page_state(view.value).index==0&&IsWindowEnabled(previous),
        "A simulation step failed to publish exactly one new narration inventory");
    check(state::encode(previous_state)==state::encode(read_lesson_state(view.value)),
        "Exploring a simulation changed progress, responses or drafts");
    const auto forward_notifications=changed;
    SendMessageW(previous,BM_CLICK,0,0);pump();
    check(changed==forward_notifications+1,
        "Returning to a simulation step emitted duplicate or missing narration updates");
    const auto reversed=lesson_reading_regions(view.value);
    check(reversed.size()==before.size(),"Previous did not restore the visible narration inventory");
    for(std::size_t i=0;i<before.size();++i)
        check(reversed[i].key==before[i].key&&reversed[i].source_text==before[i].source_text,
            "Previous did not restore the exact state text and its identity");
    // A native control consumes Enter; the page-level shortcut must stand down.
    MSG key{};key.hwnd=next;key.message=WM_KEYDOWN;key.wParam=VK_RETURN;
    check(!dispatch_lesson_enter(key)&&lesson_page_state(view.value).index==0,
        "Enter in the simulator was intercepted by lesson navigation");
    check(lesson_page_state(view.value).can_next,
        "Exploration made the ungraded next page inaccessible");
    check(flush_lesson_view(view.value),"Cannot save isolated simulation state");
    const auto saved=read_lesson_state(view.value);
    check(saved==previous_state&&state::StateStore(environment.paths.root).load()==previous_disk,
        "Exploring a simulation changed memory or disk state after flushing");
    const auto restored=state::get_draft(saved,"qa_simulation_unrelated_editor","","");
    check(restored.has_saved&&restored.source==draft.source&&restored.input==draft.input,
        "Simulation exploration altered another editor's saved draft");
    check(!state::get_response(saved,loaded,loaded.pages[0].blocks[1]),
        "Simulation controls generated a curricular response");
    DestroyWindow(view.value);view.value=nullptr;
    view.value=create_lesson_view(host.value,environment,loaded,hooks);pump();
    check(view.value&&flush_lesson_view(view.value),"Cannot reopen the simulation lesson");
    const auto reopened=read_lesson_state(view.value);
    check(saved.preferences==reopened.preferences,"Reopening the simulator changed preserved state");
    check(!IsWindowVisible(host.value),"Simulation QA activated a user desktop window");
    DestroyWindow(view.value);view.value=nullptr;

    // Exercise the exact lesson-reader mount, not only the JSON adapter and
    // stand-alone view. Each disposable case gets its own lesson identity,
    // including one empty string that must never become a missing element.
    struct EmptyLabelCase {
        const wchar_t* json;
        std::vector<curriculum::SimulationValue> values;
    };
    const std::vector<EmptyLabelCase> empty_cases{
        {L"[]",{}},
        {L"[\"\"]",{std::string("")}},
        {L"[\"\",\"patio\",\"patio\"]",{std::string(""),std::string("patio"),std::string("patio")}},
        {L"[\"\",\" \"]",{std::string(""),std::string(" ")}}
    };
    const auto native_caption=[](HWND target) {
        check(target!=nullptr,"Missing native control in the empty-label reader");
        std::wstring buffer(static_cast<std::size_t>(GetWindowTextLengthW(target))+1,L'\0');
        buffer.resize(static_cast<std::size_t>(GetWindowTextW(target,buffer.data(),
            static_cast<int>(buffer.size()))));
        return utf8(buffer);
    };
    for(std::size_t index=0;index<empty_cases.size();++index) {
        const auto& sample=empty_cases[index];
        auto empty_root=JsonObject::Parse(winrt::to_hstring(source));
        empty_root.Insert(L"id",JsonValue::CreateStringValue(winrt::to_hstring(
            "qa_simulation_empty_label_reader_"+std::to_string(index))));
        auto simulation=simulation_block(empty_root).GetNamedObject(L"simulation");
        simulation.Insert(L"valueType",JsonValue::CreateStringValue(L"text"));
        simulation.Insert(L"values",JsonArray::Parse(sample.json));
        JsonObject scenario;
        scenario.Insert(L"id",JsonValue::CreateStringValue(L"qa_empty"));
        scenario.Insert(L"label",JsonValue::CreateStringValue(L"Escenario vacío"));
        scenario.Insert(L"values",JsonArray::Parse(L"[]"));
        JsonArray scenarios;scenarios.Append(scenario);
        simulation.Insert(L"scenarios",scenarios);
        const auto json=winrt::to_string(empty_root.Stringify());
        const auto empty_lesson=windows::parse_lesson_json(json,"es");
        const auto empty_metadata=windows::parse_lesson_progress_metadata(json,"es");
        const auto& spec=empty_lesson.pages[0].blocks[1].simulation;
        check(spec&&spec->text_values&&spec->values==sample.values&&
            empty_metadata.pages[0].blocks[1].simulation==spec,
            "Empty string, significant space or zero elements changed at lesson load");
        const auto expected=curriculum::build_simulation_trace(*spec);
        Window mounted{create_lesson_view(host.value,environment,empty_lesson,hooks)};
        check(mounted.value,"Cannot mount a native lesson containing empty text labels");
        MoveWindow(mounted.value,0,0,1000,800,TRUE);pump();
        const auto child=descendant(mounted.value,1105);
        check(child,"Empty-label lesson did not mount the native simulation");
        const auto canvas=descendant(child,105),output=descendant(child,110),
            next_button=button_named(child,L"Siguiente"),
            previous_button=button_named(child,L"Anterior"),
            step_selector=descendant(child,121),input=descendant(child,115),
            format=descendant(child,120),apply=button_named(child,L"Aplicar datos"),
            select_scenario=descendant(child,103);
        check(canvas&&output&&next_button&&previous_button&&step_selector&&
            input&&format&&apply&&select_scenario,
            "Empty-label lesson omitted a required native simulation control");
        check(SendMessageW(step_selector,CB_GETCOUNT,0,0)==
                static_cast<LRESULT>(expected.frames.size())&&
            !IsWindowEnabled(previous_button),
            "Empty-label lesson exposed the wrong number of computed steps");
        const auto array_name=native_caption(canvas);
        check((array_name.find("No hay valores.")!=std::string::npos)==sample.values.empty(),
            "The array view confused [] with a nonempty array");
        if(!sample.values.empty()) {
            check(array_name.find("índice 0: \"\" (cadena vacía)")!=std::string::npos,
                "The first empty string was not represented as an actual indexed element");
            check(SendMessageW(format,CB_GETCURSEL,0,0)==1&&
                edit_text(input).find("[\"\"")!=std::string::npos,
                "An empty string was not editable in the explicit JSON text format");
        }
        // A deferred save from entering this new lesson is independent of
        // the simulation. Settle it first; afterwards every byte of state
        // must stay identical, including attempts, answers and drafts.
        check(flush_lesson_view(mounted.value),"Cannot settle the empty-label reader entry");
        const auto initial_state=state::encode(read_lesson_state(mounted.value));
        const auto initial_disk=state::encode(state::StateStore(environment.paths.root).load());
        check(initial_state==initial_disk,"Empty-label reader entry was not saved");
        check(!state::get_response(read_lesson_state(mounted.value),
            empty_lesson,empty_lesson.pages[0].blocks[1]),"An initial simulation has a graded response");
        for(std::size_t stage=0;stage<expected.frames.size();++stage) {
            check(edit_text(output)==expected.frames[stage].output&&
                SendMessageW(step_selector,CB_GETCURSEL,0,0)==
                    static_cast<LRESULT>(stage),
                "Native lesson exposed future output or another step's state");
            if(stage+1<expected.frames.size()) {
                check(IsWindowEnabled(next_button),
                    "A non-terminal empty-label state disabled Next");
                SendMessageW(next_button,BM_CLICK,0,0);pump();
            }
        }
        check(!IsWindowEnabled(next_button),
            "The final empty-label decision offered an invented next step");
        for(std::size_t stage=expected.frames.size();stage>1;--stage) {
            check(IsWindowEnabled(previous_button),
                "Empty-label lesson cannot revisit a previously calculated state");
            SendMessageW(previous_button,BM_CLICK,0,0);pump();
            check(edit_text(output)==expected.frames[stage-2].output,
                "Backwards navigation retained a later group's output");
        }
        check(!IsWindowEnabled(previous_button)&&
            state::encode(read_lesson_state(mounted.value))==initial_state,
            "Exploring empty-label groups changed the lesson's graded progress");

        SendMessageW(select_scenario,CB_SETCURSEL,1,0);
        SendMessageW(child,WM_COMMAND,MAKEWPARAM(103,CBN_SELCHANGE),
            reinterpret_cast<LPARAM>(select_scenario));pump();
        check(native_caption(canvas).find("No hay valores.")!=std::string::npos&&
            edit_text(output).empty()&&!IsWindowEnabled(next_button),
            "Selecting an empty scenario retained old text groups or output");

        // Explicit editing has to distinguish two text items ["", " "]
        // from both [] and [""], without creating a curricular response.
        SendMessageW(format,CB_SETCURSEL,1,0);
        SendMessageW(child,WM_COMMAND,MAKEWPARAM(120,CBN_SELCHANGE),
            reinterpret_cast<LPARAM>(format));pump();
        check(SetWindowTextW(input,L"[\"\", \" \"]"),
            "Cannot enter an explicit empty label and a significant space");
        SendMessageW(apply,BM_CLICK,0,0);pump();
        const auto edited=curriculum::build_simulation_trace(*spec,
            std::vector<curriculum::SimulationValue>{
                std::string(""),std::string(" ")});
        check(SendMessageW(step_selector,CB_GETCOUNT,0,0)==
                static_cast<LRESULT>(edited.frames.size())&&
            native_caption(canvas).find("índice 0: \"\" (cadena vacía)")!=std::string::npos&&
            native_caption(canvas).find("índice 1: \" \" (1 espacio)")!=std::string::npos,
            "Applying text data lost either an empty string or a significant space");
        for(std::size_t stage=0;stage<edited.frames.size();++stage) {
            check(edit_text(output)==edited.frames[stage].output,
                "Text input editor or native output changed the calculated empty-label trace");
            if(stage+1<edited.frames.size()) {
                SendMessageW(next_button,BM_CLICK,0,0);pump();
            }
        }
        check(!state::get_response(read_lesson_state(mounted.value),
            empty_lesson,empty_lesson.pages[0].blocks[1]),
            "Editing a simulation generated a graded response");
        check(state::encode(read_lesson_state(mounted.value))==initial_state,
            "Editing a simulation changed the settled reader state");
        check(flush_lesson_view(mounted.value),"Cannot flush the edited simulation reader");
        check(state::encode(read_lesson_state(mounted.value))==initial_state&&
            state::encode(state::StateStore(environment.paths.root).load())==initial_disk,
            "Simulation interactions changed memory or disk state after flushing");
    }

    // Exercise bookmark successor routing through the trusted model adapter.
    // Authenticated JSON retirement is covered separately by the authoring
    // tests; this fixture isolates the native visible-region contract.
    auto retirement=loaded;retirement.id="qa_simulation_retirement";
    curriculum::StateRetirementHistory history;history.pages=retirement.pages;
    for(const auto& page:history.pages) {
        curriculum::StatePage record;record.id=page.stable_id;
        for(const auto& item:page.blocks)record.blocks.push_back(item.stable_id);
        history.current.push_back(std::move(record));
    }
    const auto removed=retirement.pages[0].blocks[0];
    history.retired.push_back(removed.stable_id);
    retirement.state_layout.retirement_history.push_back(std::move(history));
    retirement.state_layout.retired.push_back({removed.stable_id,retirement.pages[0].stable_id,
        retirement.pages[0].blocks[1].stable_id,{},{}});
    retirement.pages[0].blocks.erase(retirement.pages[0].blocks.begin());
    view.value=create_lesson_view(host.value,environment,retirement);pump();
    check(view.value,"Cannot create the isolated retirement successor fixture");
    const auto current_regions=lesson_reading_regions(view.value);
    const auto archives=retired_lesson_reading_archives(view.value);
    check(archives.size()==1,"The pre-retirement narration inventory disappeared");
    const auto old=std::ranges::find_if(archives[0].regions,[&](const auto& region){return region.source_text==removed.text;});
    check(old!=archives[0].regions.end()&&!old->retired_successor.empty()&&
        std::ranges::any_of(current_regions,[&](const auto& region){return region.anchor.starts_with(old->retired_successor);}),
        "A retired paragraph cannot resume at its following simulation");
    for(const auto& region:archives[0].regions)if(region.block_index==1) {
        check(std::ranges::any_of(current_regions,[&](const auto& current){return current.key==region.key&&current.source_text==region.source_text;}),
            "An unchanged simulation title or description lost its archived identity");
    }
    DestroyWindow(view.value);view.value=nullptr;
    FreeLibrary(edits);OleUninitialize();
    std::cout<<"PASS simulation full/progress loaders, malformed contracts, gated reference, actual lesson controls, exact Previous, stable paragraph anchors, no grades, untouched drafts and physical reopen\n";
    return 0;
}catch(const std::exception& error){std::cerr<<"FAIL simulation lesson: "<<error.what()<<'\n';return 1;}
