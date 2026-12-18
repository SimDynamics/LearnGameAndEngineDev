#include "presentation/windows/lesson_reader.hpp"
#include "presentation/windows/reader_shortcut_focus.hpp"
#include "core/narration_speed.hpp"
#include "presentation/windows/lesson_view.hpp"
#include "presentation/windows/reading_gate_policy.hpp"
#include "presentation/windows/narration_legacy_policy.hpp"
#include "presentation/windows/narration_recording_identity.hpp"
#include "presentation/windows/bibliography_resume_policy.hpp"
#include "presentation/windows/reading_shade.hpp"
#include "presentation/windows/reader_theme.hpp"
#include "presentation/windows/ui_language.hpp"
#include "presentation/windows/icons.hpp"
#include "presentation/windows/rich_text.hpp"
#include "presentation/windows/programming_technical_ranges.hpp"
#include "platform/windows/narration_player.hpp"
#include "platform/windows/system_speech.hpp"
#include "platform/windows/state_store.hpp"
#include "platform/windows/narration_preferences.hpp"
#include "platform/windows/narration_file_access.hpp"
#include "platform/windows/content_loader.hpp"
#include "native_build_config.hpp"
#include "core/narration_state.hpp"
#include "core/publication_reading_resume.hpp"
#include <commctrl.h>
#include <objbase.h>
#include <bcrypt.h>
#include <windowsx.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cwchar>
#include <iterator>
#include <condition_variable>
#include <deque>
#include <limits>
#include <map>
#include <set>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

namespace lgaed::presentation {
namespace {
constexpr wchar_t bar_class[]=L"LearnGameAndEngineDev.ReaderBar";
constexpr UINT tick_timer=901;
constexpr UINT layout_message=WM_APP+0x172;
constexpr UINT content_reload_message=WM_APP+0x173;
constexpr UINT current_step_card_message=WM_APP+0x174;
constexpr UINT table_formatted_message=WM_APP+0x175;
constexpr int button_base=6500;
constexpr int bar_width=344,bar_height=56;
bool promoted_pointer_mouse(){
    // Documented Win32 tablet signature: promoted pen/touch messages retain
    // this origin, while native mouse messages have no tablet signature.
    // https://learn.microsoft.com/windows/win32/tablet/system-events-and-mouse-messages
    return (static_cast<ULONG_PTR>(GetMessageExtraInfo())&0xffffff00u)==0xff515700u;
}
std::string guid(){GUID id{};CoCreateGuid(&id);wchar_t value[40]{};StringFromGUID2(id,value,40);return utf8(value);}
bool setting_bool(const state::StateData& data,const char* key,bool fallback){const auto value=state::find(data,"lesson_narration_settings",key);return value&&std::holds_alternative<bool>(*value)?std::get<bool>(*value):fallback;}
// Stop callbacks can write to the host's pipe. Temporary navigation must not
// run those callbacks or join an in-flight preparation on the UI thread.
class PreparationRetirement {
    std::mutex mutex;std::condition_variable changed;
    std::deque<std::jthread> pending;bool closing=false;
    std::condition_variable& generation_changed;
    std::jthread worker;
    void run(){for(;;){std::jthread task;
        {std::unique_lock lock(mutex);changed.wait(lock,[&]{return closing||!pending.empty();});
            if(pending.empty())return;task=std::move(pending.front());pending.pop_front();}
        task.request_stop();generation_changed.notify_all();task.join();
    }}
public:
    explicit PreparationRetirement(std::condition_variable& wake):generation_changed(wake),worker([this]{run();}){}
    ~PreparationRetirement(){{const std::lock_guard lock(mutex);closing=true;}changed.notify_all();if(worker.joinable())worker.join();}
    void retire(std::jthread& task){{const std::lock_guard lock(mutex);pending.emplace_back(std::move(task));}changed.notify_all();}
};
}
struct LessonReader::Impl {
    struct AudioReadLease{HANDLE file=INVALID_HANDLE_VALUE;std::shared_ptr<void> cache_guard;~AudioReadLease(){if(file!=INVALID_HANDLE_VALUE)CloseHandle(file);}};
    struct Part{LessonReadingRegion region;windows::NarrationSegment sentence;std::optional<windows::NarrationAudio> audio;std::size_t occurrence=0;std::string audio_fingerprint,wav_hash;std::shared_ptr<AudioReadLease> playback_lease;
        std::string feedback_admission_key;bool feedback_admitted=false;};
    struct LegacyPlan{std::string key;std::vector<Part> parts;bool editorial_formatting=false,previous_context_policy=false;std::vector<std::string> revised_regions;bool positional_page_identity=false,bibliography_only=false,general_revision=false;std::vector<Part> revision_proof;};
    using PublicationPlan=narration::publication::Plan<LessonPublicationPage,Part>;
    struct Result{std::uint64_t epoch=0;std::vector<Part> parts;std::vector<LegacyPlan> legacy;std::optional<windows::NarrationPagePlan> canonical;std::string key,error,audio_fingerprint,wav_hash;std::size_t index=0;std::optional<windows::NarrationAudio> audio;bool planned=false;
        bool playback_validation=false,recording_changed=false,page_completed=false,synthesis_observed=false;unsigned synthesis_threads=0;std::uint64_t validation_serial=0;std::shared_ptr<AudioReadLease> playback_lease;std::vector<PublicationPlan> publication;};
    // Android's answered-block priority is playback permission, not listening
    // evidence. It is reconstructed from the same bounded page bookmark.
    struct AnswerPriority{std::size_t block=0,allowed_through=0;};
    struct PriorityBoundary{std::size_t block=0;std::string part;bool after=false;};
    struct FeedbackDeparture{std::size_t block=0;std::vector<std::string> keys;};
    HWND view=nullptr,window=nullptr;WindowsEnvironment environment;std::shared_ptr<windows::NarrationWorker> backend;
    std::function<void()> settings;std::array<HWND,7> buttons{};HWND status=nullptr;HFONT font=nullptr;UINT font_dpi=0;
    std::vector<LessonReadingRegion> regions;std::vector<Part> parts;std::map<std::string,std::unique_ptr<ReadingShade>> shades;
    std::optional<windows::NarrationPagePlan> canonical_plan;
    std::vector<LessonPublicationPage> publication_pages;
    bool page_audio_complete=false;
    unsigned foreground_synthesis_threads=0;
    std::map<std::string,std::size_t> shaded_ends;
    std::string shaded_part;std::int64_t shaded_offset=0;
    std::string page_id,resume_page_id,recording_scope,signature,key,owner,language="es",voice="ef_dora",engine="KOKORO",error,configuration_error,ui_locale="es";
    std::string previous_part,previous_key;std::vector<std::string> previously_heard;double previous_offset=0;std::optional<std::size_t> feedback_target;
    std::vector<std::pair<std::string,double>> previous_positions;
    std::vector<std::string> previous_feedback_admissions;
    std::map<std::string,bool> previous_drag;
    std::optional<FeedbackDeparture> previous_feedback_departure;
    std::optional<AnswerPriority> answer_priority;
    std::optional<PriorityBoundary> previous_priority;
    narration::Position position;windows::NarrationPlayer player;bool enabled=true,wanted=false,planning=false,has_plan=false,finished=false,waiting_gate=false,visible=true;
    struct StepGroup {
        LessonReadingStep step;
        std::size_t first, last, heard;
        bool departed=false;
    };
    std::vector<StepGroup> step_groups;
    std::optional<LessonReadingStep> step_target, reopened_step;
    std::string step_prompt;
    bool manually_paused=true;
    bool awaiting_verified_plan=false;
    bool restored_bookmark=false,resume_needs_replay=false,explicit_resume_requested=false;
    double rate=1;std::uint64_t epoch=0,content_revision=0;std::atomic<std::size_t> priority{0};std::jthread generation;
    std::atomic<bool> advance_generation{true};std::condition_variable generation_changed;std::mutex generation_mutex;
    std::condition_variable_any cursor_changed;
    std::uint64_t cursor_epoch=0;
    void cursor_ready(){
        {const std::lock_guard lock(generation_mutex);cursor_epoch=epoch;}
        cursor_changed.notify_all();
    }
    bool preparation_suspended=false;
    std::unique_ptr<PreparationRetirement> retiring_preparation;
    std::mutex result_mutex;std::vector<Result> results;ULONGLONG checkpoint_at=0;
    std::map<std::string,std::vector<std::pair<double,double>>> listened;
    std::map<std::string,std::string> listened_recordings;
    double last_played_offset=0;
    std::jthread playback_verification;std::atomic<std::uint64_t> playback_validation_serial{0};bool validating_playback=false;
    POINT drag_start{},bar_start{},floating_position{};RECT floating_bounds{};
    std::optional<bool> painted_playing;
    double painted_rate=-1;
    std::string status_text;
    ULONGLONG drag_at=0;bool dragging=false,drag_moved=false,drag_requires_hold=false,drag_rejected=false,positioned=false;HWND pressed_button=nullptr;
    Impl(HWND target,const WindowsEnvironment& env,std::shared_ptr<windows::NarrationWorker> worker,std::function<void()> action):view(target),environment(env),backend(std::move(worker)),settings(std::move(action)){}
    ~Impl(){stop();if(status&&IsWindow(status))DestroyWindow(status);if(window&&IsWindow(window))DestroyWindow(window);shades.clear();if(font)DeleteObject(font);}
    int px(int value)const{return MulDiv(value,static_cast<int>(GetDpiForWindow(view)),96);}
    state::StateData data()const{return read_lesson_state(view);}
    bool verification_pending()const{return IsWindow(view)&&lesson_page_state(view).narration_verification_pending;}
    std::string tr(const char* es,const char* en,const char* fr)const{return ui_locale=="fr"?fr:ui_locale=="en"?en:es;}
    void mutate(const std::function<void(state::StateData&)>& update){if(IsWindow(view))update_lesson_preferences(view,update);}
    void configure(){const auto preferences=data();ui_locale=interface_language(preferences);enabled=setting_bool(preferences,"enabled",true);visible=setting_bool(preferences,"controls_visible",true);
        advance_generation.store(setting_bool(preferences,"kokoro_advance_generation",true));generation_changed.notify_all();
        engine=state::string_value(preferences,"lesson_narration_settings","engine","KOKORO");
        const auto page=lesson_page_state(view);
        language=windows::narration_language_tag(page.narration_language).value_or(
            windows::selected_narration_language(preferences,page.locale));
        configuration_error.clear();
        if(engine=="WINDOWS"||engine=="ANDROID")
            voice=state::string_value(preferences,"lesson_narration_settings","windows_voice:"+language);
        else {
            try{voice=windows::selected_kokoro_voice(preferences,language,std::filesystem::path(build::source_root)/L"out/narration/runtime.json");}
            catch(const std::exception& failure){
                voice.clear();
                configuration_error=tr("No se pudo cargar el catálogo de voces de Kokoro.","The Kokoro voice catalogue could not be loaded.","Impossible de charger le catalogue de voix Kokoro.");
                OutputDebugStringW(wide(failure.what()).c_str());
            }
        }
        if(engine=="WINDOWS"||engine=="ANDROID"){
            const auto installed=windows::system_voices();const auto selected=std::ranges::find_if(installed,[&](const auto& item){
                return (voice.empty()||item.id==voice)&&windows::system_voice_matches(item.language,language);});
            if(selected==installed.end())configuration_error=voice.empty()?tr("No hay una voz de Windows instalada para este idioma.","No Windows voice is installed for this language.","Aucune voix Windows n’est installée pour cette langue."):tr("La voz de Windows seleccionada no está disponible para este idioma.","The selected Windows voice is unavailable for this language.","La voix Windows sélectionnée n’est pas disponible pour cette langue.");
            else voice=selected->id;
        }
        const auto& scope=page.narration_scope.empty()?page.narration_page_identity:page.narration_scope;
        recording_scope=scope+'\0'+language+'\0'+voice+'\0'+(engine=="WINDOWS"||engine=="ANDROID"?"ANDROID":"KOKORO");
        const auto stored=state::find(preferences,"lesson_narration_settings","rate");rate=stored&&std::holds_alternative<double>(*stored)?narration::clamp_playback_rate(std::get<double>(*stored)):1;
        if(window){const std::array labels{tr("Retroceder 3 segundos","Back 3 seconds","Reculer de 3 secondes"),tr("Retroceder 5 segundos","Back 5 seconds","Reculer de 5 secondes"),tr("Adelantar 5 segundos","Forward 5 seconds","Avancer de 5 secondes"),tr("Adelantar 3 segundos","Forward 3 seconds","Avancer de 3 secondes"),tr("Reproducir o pausar","Play or pause","Lire ou mettre en pause"),tr("Velocidad de lectura","Playback speed","Vitesse de lecture"),tr("Reiniciar lectura","Restart reading","Recommencer la lecture")};for(std::size_t i=0;i<buttons.size();++i)if(buttons[i])SetWindowTextW(buttons[i],wide(labels[i]).c_str());ShowWindow(window,enabled&&visible?SW_SHOW:SW_HIDE);attach_lesson_reader_bar(view,window,enabled&&visible?bar_height:0);} }
    static narration::SemanticPlanProof semantic_proof(const std::vector<Part>& parts){
        narration::SemanticPlanProof proof;std::set<std::string> seen;
        for(const auto& part:parts){const auto& region=part.region;
            const auto owned_region=region.anchor.empty()?region.key:region.anchor;if(!seen.insert(owned_region).second)continue;
            proof.regions.push_back({owned_region,region.source_text,region.reading_context,region.math_mode,region.text_semantics});}
        return proof;
    }
    void attach_semantic_proof(narration::History& history)const{
        const auto found=std::ranges::find(history.entries,key,&narration::Bookmark::key);
        if(found!=history.entries.end()&&has_plan&&!parts.empty())found->semantic_plan=semantic_proof(parts);
    }
    void save(bool ended=false){if(key.empty()||owner.empty()||!has_plan||verification_pending())return;
        if(player.allocated())position.milliseconds=static_cast<std::int64_t>(std::llround(player.position()));position.finished=ended;
        mutate([&](state::StateData& preferences){
            auto history=narration::read_history(preferences);
            if(history.active_key==key&&history.active_owner==owner)remember_completed_frames(preferences);
            history=narration::checkpoint(std::move(history),key,owner,position);
            attach_semantic_proof(history);narration::write_history(preferences,history);
        });
        if(ended)owner.clear();}
    void acquire(){if(key.empty()||parts.empty()||verification_pending())return;owner=guid();mutate([&](state::StateData& preferences){
        auto history=narration::begin(narration::read_history(preferences),key,owner,position,{},resume_page_id);
        remember_completed_frames(preferences);attach_semantic_proof(history);narration::write_history(preferences,history);
    });}
    void prioritize(std::size_t index){if(priority.exchange(index)!=index)generation_changed.notify_all();}
    void cancel_generation(){if(generation.joinable()){generation.request_stop();generation_changed.notify_all();generation.join();}}
    void cancel_playback_verification(){
        ++playback_validation_serial;validating_playback=false;
        if(playback_verification.joinable()){
            // This file-only task installs no IPC cancellation callbacks.
            playback_verification.request_stop();
            if(!retiring_preparation)retiring_preparation=std::make_unique<PreparationRetirement>(generation_changed);
            retiring_preparation->retire(playback_verification);
        }
        {const std::lock_guard lock(result_mutex);std::erase_if(results,[](const auto& result){return result.playback_validation;});}
        if(!player.allocated())for(auto& part:parts)part.playback_lease.reset();
    }
    void release_player(){if(player.allocated()){const bool ready=player.ready();const auto offset=player.release();
        // One final playback clock owns both the real heard prefix and pause.
        // A second read after accounting must not create an artificial gap.
        if(ready)heard_until(offset);position.milliseconds=static_cast<std::int64_t>(std::llround(offset));}cancel_playback_verification();}
    void stop(){if(IsWindow(view)&&has_plan){try{release_player();save(finished);}catch(...) {}}
        try{(void)player.release();}catch(...){}cancel_playback_verification();
        wanted=false;cancel_generation();retiring_preparation.reset();}
    void pause(){release_player();wanted=false;manually_paused=true;save(finished);paint_progress();update_buttons();}
    void prepare_content_reload(){
        pause();
        // HWND values can be reused by the replacement controls. Restore the
        // original surface now, while it still belongs to this shade, rather
        // than matching a new lifetime merely by its equal text and ranges.
        shades.clear();shaded_ends.clear();shaded_part.clear();shaded_offset=0;
        // A failed view rebuild can restore the same source. Its replacement
        // HWNDs still need new shades, even though no revision was adopted.
        signature.clear();
    }
    void set_controls_visible(bool show){
        if(!enabled||visible==show)return;
        // Match the Android header action. Visibility does not select a new
        // engine, regenerate a plan or provide another playback mechanism.
        if(!show)pause();
        mutate([show](state::StateData& preferences){preferences.preferences["lesson_narration_settings"]["controls_visible"]=show;});
        visible=show;
        ShowWindow(status,show&&!status_text.empty()?SW_SHOWNOACTIVATE:SW_HIDE);
        if(!show){dragging=false;if(GetCapture()==window)ReleaseCapture();}
        if(window){ShowWindow(window,show?SW_SHOWNOACTIVATE:SW_HIDE);attach_lesson_reader_bar(view,window,show?bar_height:0);}
    }
    void update_font(){
        const auto dpi=GetDpiForWindow(view);if(font&&font_dpi==dpi)return;
        // Android's rate label is 16sp bold. Keep its DPI-scaled size when the
        // window moves monitors, just as the existing icons and bar already do.
        const auto next=CreateFontW(-MulDiv(16,static_cast<int>(dpi),96),0,0,0,FW_BOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Roboto");
        if(!next)return;const auto previous=font;font=next;font_dpi=dpi;
        for(const auto button:buttons)if(button)SendMessageW(button,WM_SETFONT,reinterpret_cast<WPARAM>(font),TRUE);
        if(status)SendMessageW(status,WM_SETFONT,reinterpret_cast<WPARAM>(font),TRUE);
        if(previous)DeleteObject(previous);
    }
    void initialize(){WNDCLASSEXW cls{sizeof(cls)};cls.lpfnWndProc=proc;cls.hInstance=GetModuleHandleW(nullptr);cls.lpszClassName=bar_class;cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);RegisterClassExW(&cls);
        window=CreateWindowExW(0,bar_class,L"Controles de lectura",WS_CHILD|WS_VISIBLE|WS_CLIPCHILDREN|WS_CLIPSIBLINGS,0,0,0,0,view,nullptr,cls.hInstance,this);
        if(!window)throw std::runtime_error("No se pudo abrir la barra de lectura.");
        update_font();
        static constexpr const wchar_t* labels[]{L"Retroceder 3 segundos",L"Retroceder 5 segundos",L"Adelantar 5 segundos",L"Adelantar 3 segundos",L"Reproducir o pausar",L"Velocidad de lectura",L"Reiniciar lectura"};
        for(std::size_t i=0;i<buttons.size();++i){buttons[i]=CreateWindowExW(0,L"BUTTON",labels[i],WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_OWNERDRAW,0,0,0,0,window,reinterpret_cast<HMENU>(static_cast<INT_PTR>(button_base+i)),cls.hInstance,nullptr);SendMessageW(buttons[i],WM_SETFONT,reinterpret_cast<WPARAM>(font),FALSE);SetWindowSubclass(buttons[i],button_proc,1,reinterpret_cast<DWORD_PTR>(this));}
        status=CreateWindowExW(0,L"STATIC",L"",WS_CHILD|SS_CENTER,0,0,0,0,view,nullptr,cls.hInstance,nullptr);SendMessageW(status,WM_SETFONT,reinterpret_cast<WPARAM>(font),FALSE);reader_theme::apply(status,reader_theme::Surface::card);
        SetTimer(window,tick_timer,30,nullptr);configure();changed();}
    void layout(){update_font();RECT area{};GetClientRect(window,&area);const int size=std::max(px(22),(static_cast<int>(area.right)-px(8))/7),width=size*7,left=std::max(0,(static_cast<int>(area.right)-width)/2);
        for(std::size_t i=0;i<buttons.size();++i)MoveWindow(buttons[i],left+static_cast<int>(i)*size,px(4),size,std::max(1,static_cast<int>(area.bottom)-px(8)),TRUE);
        const auto shape=CreateRoundRectRgn(0,0,area.right+1,area.bottom+1,area.bottom,area.bottom);
        if(shape&&!SetWindowRgn(window,shape,TRUE))DeleteObject(shape);}
    void place(const RECT& available){floating_bounds=available;const auto width=std::min<LONG>(px(bar_width),std::max<LONG>(1,available.right-available.left));
        const auto height=std::min<LONG>(px(bar_height),std::max<LONG>(1,available.bottom-available.top));
        auto point=positioned?floating_position:POINT{available.right-width,available.bottom-height};
        point.x=std::clamp<LONG>(point.x,available.left,std::max(available.left,available.right-width));
        point.y=std::clamp<LONG>(point.y,available.top,std::max(available.top,available.bottom-height));
        if(positioned)floating_position=point;
        RECT before{};GetWindowRect(window,&before);MapWindowPoints(nullptr,view,reinterpret_cast<POINT*>(&before),2);
        if(before.left!=point.x||before.top!=point.y||before.right-before.left!=width||before.bottom-before.top!=height)
            SetWindowPos(window,HWND_TOP,point.x,point.y,width,height,SWP_NOACTIVATE|SWP_NOCOPYBITS);
        else SetWindowPos(window,HWND_TOP,0,0,0,0,SWP_NOACTIVATE|SWP_NOMOVE|SWP_NOSIZE);
        // The lesson pane can be raised during a reflow. Keep the status
        // immediately behind the floating bar, never behind that pane.
        SetWindowPos(status,window,point.x,std::max<LONG>(available.top,point.y-px(32)),
            width,px(28),SWP_NOACTIVATE);
        ShowWindow(status,visible&&enabled&&!status_text.empty()?SW_SHOWNOACTIVATE:SW_HIDE);}
    void paint(){PAINTSTRUCT update{};const auto dc=BeginPaint(window,&update);RECT area{};GetClientRect(window,&area);const auto palette=reader_theme::palette(window);
        const auto fill=CreateSolidBrush(palette.card);const auto border=GetStockObject(NULL_PEN);
        const auto old_fill=SelectObject(dc,fill),old_pen=SelectObject(dc,border);
        RoundRect(dc,area.left,area.top,area.right,area.bottom,area.bottom,area.bottom);
        SelectObject(dc,old_fill);SelectObject(dc,old_pen);DeleteObject(fill);EndPaint(window,&update);}
    void update_buttons(){if(!window)return;
        if(!painted_playing||*painted_playing!=wanted){InvalidateRect(buttons[4],nullptr,FALSE);painted_playing=wanted;}
        if(painted_rate!=rate){InvalidateRect(buttons[5],nullptr,FALSE);painted_rate=rate;}
        const auto label=!error.empty()?error:!step_prompt.empty()?step_prompt:planning?tr("Preparando lectura…","Preparing narration…","Préparation de la lecture…"):finished?tr("Lectura finalizada","Reading complete","Lecture terminée"):resume_needs_replay&&!wanted?tr("Reproduce la explicación pendiente.","Play the remaining explanation.","Écoutez l’explication en attente."):waiting_gate?tr("Responde el ejercicio para continuar","Answer the exercise to continue","Répondez à l’exercice pour continuer"):wanted&&!player.ready()?tr("Preparando audio…","Preparing audio…","Préparation de l’audio…"):std::string{};
        if(label!=status_text){status_text=label;SetWindowTextW(status,wide(label).c_str());
            ShowWindow(status,enabled&&visible&&!label.empty()?SW_SHOWNOACTIVATE:SW_HIDE);}}
    void push(Result result){const std::lock_guard lock(result_mutex);results.push_back(std::move(result));}
    static bool audio_file(const windows::NarrationAudio& audio){std::error_code file_status_error;return std::filesystem::is_regular_file(audio.wav,file_status_error);}
    static std::string legacy_recording_fingerprint(std::string_view page,const Part& part,const windows::NarrationAudio& audio,std::string_view wav_hash){
        auto source=part.sentence.text;
        if(part.region.text_semantics&&!part.sentence.displayed_ranges.empty()){
            const auto decoded=wide(source);
            source=utf8(narration_recording::semantic_source_v1(std::wstring_view(decoded),part.sentence.displayed_ranges));
        }
        // Reconstruct the certificate issued by an older reader from the actual WAV.
        // Neither a cache filename nor a bookmark offset proves which PCM ran.
        return state::sha256(narration_recording::fingerprint_material_v1(page,part_id(part),source,audio.key,wav_hash));
    }
    static std::string recording_fingerprint(std::string_view scope,const Part& part,const windows::NarrationAudio& audio,std::string_view wav_hash){
        // Order belongs to the plan. Listening evidence belongs to this exact
        // source, occurrence, voice and recording, even if another block moves.
        std::string material="lgaed-heard-passage-v2";
        const auto append=[&](std::string_view value){material+=std::to_string(value.size())+':';material.append(value);};
        append(scope);append(part_id(part));append(part.region.source_text);
        append(part.region.reading_context);append(part.region.math_mode);append(semantic_signature(part.region.text_semantics));
        append(part.sentence.text);append(part.sentence.spoken);append(std::to_string(part.sentence.start));append(std::to_string(part.sentence.end));
        append(audio.key);append(wav_hash);
        return state::sha256(material);
    }
    static std::string locked_recording_hash(HANDLE file,std::stop_token stop){
        struct Hash{BCRYPT_ALG_HANDLE algorithm=nullptr;BCRYPT_HASH_HANDLE value=nullptr;
            ~Hash(){if(value)BCryptDestroyHash(value);if(algorithm)BCryptCloseAlgorithmProvider(algorithm,0);}} hash;
        if(BCryptOpenAlgorithmProvider(&hash.algorithm,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0
            ||BCryptCreateHash(hash.algorithm,&hash.value,nullptr,0,nullptr,0,0)<0)
            throw std::runtime_error("No se pudo comprobar la grabación de voz.");
        std::array<std::uint8_t,64*1024> buffer{};
        while(!stop.stop_requested()){
            DWORD count=0;if(!ReadFile(file,buffer.data(),static_cast<DWORD>(buffer.size()),&count,nullptr))
                throw std::runtime_error("No se pudo leer la grabación de voz.");
            if(!count)break;
            if(BCryptHashData(hash.value,buffer.data(),count,0)<0)throw std::runtime_error("No se pudo verificar la grabación de voz.");
        }
        if(stop.stop_requested())return {};
        std::array<std::uint8_t,32> bytes{};
        if(BCryptFinishHash(hash.value,bytes.data(),static_cast<ULONG>(bytes.size()),0)<0)
            throw std::runtime_error("No se pudo completar la comprobación de voz.");
        constexpr char digits[]="0123456789abcdef";std::string result;
        for(const auto byte:bytes){result+=digits[byte>>4];result+=digits[byte&15];}return result;
    }
    void validate_for_playback(std::size_t at){
        if(validating_playback||preparation_suspended||at>=parts.size()||!parts[at].audio)return;
        cancel_playback_verification();validating_playback=true;
        const auto serial=playback_validation_serial.load(),current_epoch=epoch;const auto scope=recording_scope;
        auto candidate=parts[at];candidate.playback_lease.reset();
        playback_verification=std::jthread([this,at,serial,current_epoch,scope,candidate=std::move(candidate)](std::stop_token stop){
            Result result;result.epoch=current_epoch;result.index=at;result.playback_validation=true;result.validation_serial=serial;
            result.audio_fingerprint=candidate.audio_fingerprint;
            try{
                state::require_safe_path(candidate.audio->wav);
                auto lease=std::make_shared<AudioReadLease>();
                lease->file=CreateFileW(state::native_io_path(candidate.audio->wav).c_str(),GENERIC_READ,FILE_SHARE_READ,
                    nullptr,OPEN_EXISTING,FILE_FLAG_SEQUENTIAL_SCAN,nullptr);
                if(lease->file==INVALID_HANDLE_VALUE){const auto code=GetLastError();
                    if(code==ERROR_FILE_NOT_FOUND||code==ERROR_PATH_NOT_FOUND)result.recording_changed=true;
                    else throw std::runtime_error("No se pudo abrir la grabación para comprobarla.");
                }else{
                    lease->cache_guard=windows::require_narration_recording_handle(lease->file,candidate.audio->wav,environment);
                    const auto hash=locked_recording_hash(lease->file,stop);if(stop.stop_requested())return;
                    result.recording_changed=recording_fingerprint(scope,candidate,*candidate.audio,hash)!=candidate.audio_fingerprint;
                    if(!result.recording_changed)result.playback_lease=std::move(lease);
                }
            }catch(const std::exception& failure){result.error=failure.what();}
            const std::lock_guard lock(result_mutex);
            if(!stop.stop_requested()&&playback_validation_serial.load()==serial)results.push_back(std::move(result));
        });
    }
    void retain_published_recordings(std::vector<Part>& planned,const std::vector<LessonPublicationPage>& pages,
            const std::string& lang,const std::string& selected_voice,bool system,std::stop_token stop){
        const auto cache=system?environment.paths.cache:environment.paths.cache/L"kokoro";
        if(std::ranges::none_of(pages,[](const auto& page){return page.owner_prefix!=page.target_prefix;}))return;
        std::map<std::string,std::optional<std::string>> namespaces;
        std::optional<windows::SystemVoice> sapi;
        for(const auto& page:pages){
            if(stop.stop_requested())return;
            // Publication epochs are oldest first. A block can move more than
            // once; prefer its original surviving recording, including a visible
            // simulation cell absent from the page's canonical speech plan.
            const auto owner=page.owner_prefix.substr(0,page.owner_prefix.size()-1);
            auto [cached,fresh]=namespaces.try_emplace(owner);
            if(fresh)cached->second=backend->existing_page_cache_namespace(cache,owner,lang,selected_voice,system?"WINDOWS":"KOKORO");
            if(!cached->second)continue;
            if(system&&!sapi){
                const auto voices=windows::system_voices();
                const auto found=std::ranges::find_if(voices,[&](const auto& v){
                    return (selected_voice.empty()||v.id==selected_voice)&&windows::system_voice_matches(v.language,lang);});
                if(found==voices.end())return;
                sapi=*found;
            }
            for(auto& part:planned){
                if(stop.stop_requested())return;
                auto& sentence=part.sentence;
                if(!sentence.cache_namespace.empty()||!narration::publication::prior_owner(page,part_owner(part)))continue;
                const auto pcm=system?windows::system_speech_pcm_key(lang,*sapi,sentence.spoken.empty()?sentence.text:sentence.spoken):sentence.recording_key;
                if(pcm.empty())continue;
                const auto key=windows::scoped_narration_pcm_key(*cached->second,pcm);
                const auto wav=system?cache/L"windows_tts"/key/L"audio.wav":cache/(key+".wav");
                state::require_safe_path(wav);
                std::error_code error;
                if(std::filesystem::is_regular_file(state::native_io_path(wav),error))sentence.cache_namespace=*cached->second;
            }
        }
    }
    void prepare_audio(std::vector<Part> planned,std::uint64_t current_epoch,const std::string& lang,const std::string& selected_voice,
            const std::string& selected_engine,const std::string& scope,std::stop_token stop,windows::NarrationPriorityLease page_priority,
            std::optional<windows::NarrationPagePlan> canonical={},std::optional<std::size_t> initial_feedback={},
            const std::function<windows::NarrationPagePlan()>& restore_inventory={}){
        const bool system=selected_engine=="WINDOWS"||selected_engine=="ANDROID";
        const auto output=system?environment.paths.cache:environment.paths.cache/L"kokoro";
        std::optional<windows::NarrationPageSession> session;
        bool published=false;
        if(canonical){
            session=backend->begin_page(output,canonical->page_id,lang,selected_voice,system?"WINDOWS":"KOKORO",
                *canonical,windows::NarrationCpuClass::current_page,stop);
            if(!session)return;
            stop=session->stop_token();
            for(auto& part:planned)if(part.sentence.cache_namespace.empty())part.sentence.cache_namespace=session->cache_namespace();}
        std::vector<bool> ready;ready.reserve(planned.size());for(const auto& part:planned)
            ready.push_back(part.audio&&(!session||part.audio->cache_namespace==part.sentence.cache_namespace)&&audio_file(*part.audio));
        const auto observe_synthesis=[&](const windows::NarrationAudio& audio){if(audio.synthesis_threads){Result result;
            result.epoch=current_epoch;result.synthesis_observed=true;result.synthesis_threads=audio.synthesis_threads;push(std::move(result));}};
        const auto prepare_visible=[&](std::size_t index){
            auto audio=system?windows::synthesize_system_speech(planned[index].sentence,lang,selected_voice,output,stop):
                backend->prepare(planned[index].sentence,lang,selected_voice,output,0,stop);
            if(stop.stop_requested())return;ready[index]=true;Result result;result.epoch=current_epoch;result.index=index;
            observe_synthesis(audio);
            result.wav_hash=state::sha256(state::read_bytes(audio.wav));
            result.audio_fingerprint=recording_fingerprint(scope,planned[index],audio,result.wav_hash);
            result.audio=std::move(audio);push(std::move(result));
        };
        // Only the preparation worker consumes this queue. Playback, gates,
        // bookmarks and highlighting still use the untouched visible script.
        const auto requested=std::min(initial_feedback.value_or(priority.load()),planned.size()-1);
        if(!ready[requested])prepare_visible(requested);
        if(initial_feedback){
            // A fresh result can contain a verdict and several explanations.
            // Finish its visible word maps before resuming speculative work.
            for(auto i=requested+1;i<planned.size()&&planned[i].region.feedback&&
                    planned[i].region.block_index==planned[requested].region.block_index;++i){
                if(stop.stop_requested())return;
                if(!ready[i])prepare_visible(i);
            }
        }else if(const auto& step=planned[requested].region.reading_step){
            // Keep all fields of the selected frame ahead of earlier frames
            // and disk inspection, without changing the playback cursor.
            for(auto i=requested+1;i<planned.size()&&planned[i].region.reading_step==step;++i){
                if(stop.stop_requested())return;
                if(!ready[i])prepare_visible(i);
            }
        }
        if(canonical&&session&&!stop.stop_requested()){
            // The requested sentence can play before checking the rest of a
            // published page. Older complete WAV sets may still lack guide timings.
            published=backend->published_page_revision(output,canonical->page_id,lang,selected_voice,
                system?"WINDOWS":"KOKORO")==canonical->revision;
            // A live change needs the new visible audio before a disk sweep.
            // If recordings were removed, register the inventory again before
            // using audio-only plans, which another page may have displaced.
            if(restore_inventory&&!published&&!system){
                auto restored=restore_inventory();
                if(restored.page_id!=canonical->page_id||restored.revision!=canonical->revision)
                    throw std::runtime_error("Cambió la revisión de audio durante la preparación");
                canonical=std::move(restored);
            }
            std::vector<windows::NarrationAudio> recordings;
            if(!published)recordings.resize(canonical->segments.size());
            const auto& batches=canonical->synthesis_uses.empty()?canonical->synthesis_order:canonical->synthesis_uses;
            // Build a preparation-only view. Associate matching manifest slots
            // with their visible sentence so a mid-block resume also skips the
            // beginning of that block. Hidden alternatives follow the prompt.
            struct Task{std::size_t index;bool visible;};
            std::vector<Task> tasks;
            std::vector<std::size_t> anchors(planned.size());
            std::vector<bool> done(canonical->segments.size());
            const auto append_visible=[&](std::size_t i){
                anchors[i]=tasks.size();tasks.push_back({i,true});
            };
            std::size_t next=0;
            for(std::size_t batch=0;batch<batches.size();++batch){
                const auto owner=batch==0?std::numeric_limits<std::size_t>::max():batch-1;
                const auto begin=next;
                while(next<planned.size()&&planned[next].region.block_index==owner)++next;
                if(restore_inventory&&published){
                    // Same verified page. Its hidden guides and timings completed
                    // on the preceding pass. Prepare only newly visible regions.
                    for(auto i=begin;i<next;++i)append_visible(i);
                    continue;
                }
                const auto append_group=[&](std::size_t first,std::size_t end,const auto& slots){
                    std::map<std::string,std::vector<std::size_t>> matches;
                    for(const auto slot:slots){
                        if(published&&(system||!canonical->guide_slots[slot]))continue;
                        matches[canonical->segments[slot].prepared].push_back(slot);
                    }
                    for(auto i=first;i<end;++i){
                        append_visible(i);
                        const auto found=matches.find(planned[i].sentence.prepared);
                        if(found!=matches.end()){
                            for(const auto slot:found->second)tasks.push_back({slot,false});
                            matches.erase(found);
                        }
                    }
                    for(const auto slot:slots)if(matches.contains(canonical->segments[slot].prepared))
                        tasks.push_back({slot,false});
                };
                auto body=begin;
                while(body<next&&!planned[body].region.reading_step)++body;
                if(body==next||batch>=canonical->step_uses.size()||
                        canonical->step_uses[batch].size()!=planned[body].region.reading_step->count){
                    append_group(begin,next,batches[batch]);continue;
                }
                // Put the visible step at its actual place among the hidden
                // frames. lower_bound starts at its cursor and wraps only after
                // the rest of the page. Shared slots remain eligible at each use.
                const auto& frames=canonical->step_uses[batch];
                std::set<std::size_t> internal;
                for(const auto& frame:frames)internal.insert(frame.begin(),frame.end());
                std::vector<std::size_t> heading;
                for(const auto slot:batches[batch])if(!internal.contains(slot))heading.push_back(slot);
                append_group(begin,body,heading);
                for(std::size_t i=0;i<frames.size();++i){
                    if(i==planned[body].region.reading_step->index)append_group(body,next,frames[i]);
                    else append_group(next,next,frames[i]);
                }
            }
            // Older workers can lack block metadata.
            while(next<planned.size())append_visible(next++);
            std::set<std::size_t> pending;
            for(std::size_t i=0;i<tasks.size();++i)pending.emplace_hint(pending.end(),i);
            while(!pending.empty()){
                if(stop.stop_requested()||!session->current())return;
                const auto active=std::min(priority.load(),planned.size()-1);
                auto it=pending.lower_bound(anchors[active]);
                if(it==pending.end())it=pending.begin();
                const auto task=tasks[*it];pending.erase(it);
                if(task.visible){
                    if(!ready[task.index])prepare_visible(task.index);
                    continue;
                }
                const auto slot=task.index;
                if(done[slot])continue;
                auto sentence=canonical->segments[slot];
                sentence.cache_namespace=session->cache_namespace();
                auto audio=system?windows::synthesize_system_speech(sentence,lang,selected_voice,output,stop):
                    backend->prepare(sentence,lang,selected_voice,output,0,stop,windows::NarrationCpuClass::current_page,true);
                observe_synthesis(audio);done[slot]=true;
                if(!published)recordings[slot]=std::move(audio);
            }
            if(stop.stop_requested()||!session->current()||(!published&&!session->commit(recordings)))return;
            Result completed;completed.epoch=current_epoch;completed.page_completed=true;push(std::move(completed));
        }
        while(!stop.stop_requested()){const auto requested=std::min(priority.load(),planned.size()-1);auto index=requested;
            if(ready[index]){auto found=std::find(ready.begin()+requested,ready.end(),false);
                if(found==ready.end())found=std::ranges::find(ready,false);
                if(found==ready.end())break;
                if(!advance_generation.load()){page_priority={};std::unique_lock lock(generation_mutex);generation_changed.wait(lock,[&]{return stop.stop_requested()||advance_generation.load()||!ready[std::min(priority.load(),planned.size()-1)];});
                    lock.unlock();if(!stop.stop_requested())page_priority=backend->current_page_lease(stop);continue;}
                index=static_cast<std::size_t>(found-ready.begin());}
            prepare_visible(index);}
    }
    void start_audio_preparation(){
        if(preparation_suspended||parts.empty())return;
        if(canonical_plan)page_audio_complete=false;
        const auto current_epoch=epoch;auto snapshot=parts;for(auto& part:snapshot)part.playback_lease.reset();
        const auto lang=language,selected_voice=voice,selected_engine=engine,scope=recording_scope;const auto canonical=canonical_plan;
        generation=std::jthread([this,current_epoch,snapshot,lang,selected_voice,selected_engine,scope,canonical](std::stop_token stop){
            try{prepare_audio(snapshot,current_epoch,lang,selected_voice,selected_engine,scope,stop,backend->current_page_lease(stop),canonical);}
            catch(const std::exception& failure){if(!stop.stop_requested()){Result result;result.epoch=current_epoch;result.error=failure.what();push(std::move(result));}}
        });
    }
    void suspend_preparation(bool suspended){
        if(preparation_suspended==suspended)return;
        preparation_suspended=suspended;
        if(suspended){
            cancel_playback_verification();
            ++epoch;planning=false;
            if(generation.joinable()){
                if(!retiring_preparation)retiring_preparation=std::make_unique<PreparationRetirement>(generation_changed);
                retiring_preparation->retire(generation);
            }
        }else if(enabled){
            if(!has_plan){signature.clear();changed();}
            else if((canonical_plan&&!page_audio_complete)||
                std::ranges::any_of(parts,[](const auto& part){return !part.audio||!audio_file(*part.audio);}))start_audio_preparation();
        }
        update_buttons();
    }
    void recover_audio(std::size_t at){
        // Settings can delete a course's recordings while the released reader
        // still has their metadata. Reuse its one preparation worker without
        // rebuilding the script, changing its key or moving its bookmark.
        parts[at].audio.reset();
        if(generation.joinable()){
            if(!retiring_preparation)retiring_preparation=std::make_unique<PreparationRetirement>(generation_changed);
            retiring_preparation->retire(generation);
        }
        ++epoch;prioritize(at);start_audio_preparation();update_buttons();
    }
    static std::string part_id(const Part& part){return (part.region.anchor.empty()?part.region.key:part.region.anchor)+'\0'+part.sentence.prepared+'\0'+std::to_string(part.occurrence);}
    // Headings, sources, targets and nested card text share a visual run.
    // Keep this traversal separate from evidence for feedback and step gates.
    struct DragRun{std::size_t first,end;};
    std::optional<DragRun> drag_run(std::size_t at)const{
        if(at>=parts.size()||parts[at].region.drag_group.empty())return {};
        const auto& region=parts[at].region;
        const auto same=[&](std::size_t i){
            return parts[i].region.block_index==region.block_index&&parts[i].region.drag_group==region.drag_group;
        };
        DragRun run{at,at+1};
        while(run.first&&same(run.first-1))--run.first;
        while(run.end<parts.size()&&same(run.end))++run.end;
        return run;
    }
    void remember_drag_progress(){
        previous_drag.clear();
        const auto at=current();const auto run=drag_run(at);if(!run)return;
        const auto& bits=position.drag_progress;
        for(auto i=run->first;i<run->end;++i){
            const bool passed=bits.empty()?i<at||(i==at&&(waiting_gate||finished)):bits[i-run->first]=='1';
            previous_drag.emplace(part_id(parts[i]),passed);
        }
    }
    void restore_drag_progress(bool exact_bookmark){
        const auto at=current();const auto run=drag_run(at);
        auto& bits=position.drag_progress;
        if(!run){bits.clear();return;}
        if(!previous_drag.empty()&&part_id(parts[at])==previous_part){
            bits.clear();
            for(auto i=run->first;i<run->end;++i){
                const auto prior=previous_drag.find(part_id(parts[i]));
                bits+=prior!=previous_drag.end()&&prior->second?'1':'0';
            }
            // Keep a paused live edit anchored through further drags, even
            // if the new plan has not acquired playback ownership yet.
            restored_bookmark=true;
        }else if(!exact_bookmark||bits.size()!=run->end-run->first){
            bits.clear();return;
        }
        const auto pending=bits.find('0');
        if(pending==std::string::npos){
            // The last sentence heard may no longer be the bottom row.
            position.segment=static_cast<std::int64_t>(run->end-1);
            if(current()!=at){position.milliseconds=0;position.heard_prefix.reset();}
            // Reused audio is already present. No later audio result will
            // align the new bottom row before this reorder is checkpointed.
            align_drag_end();
            waiting_gate=!parts[current()].region.solved&&prefix_blocker(run->end,false,current()).has_value();
            if(waiting_gate)wanted=false;
        }else if(position.milliseconds==0||bits[at-run->first]=='1'){
            // Do not interrupt a started sentence. At a boundary, take the
            // first pending sentence in the latest layout, even above at.
            position.segment=static_cast<std::int64_t>(run->first+pending);
            if(current()!=at){position.milliseconds=0;position.heard_prefix.reset();}
        }
    }
    std::size_t next_after_drag(std::size_t at){
        auto& bits=position.drag_progress;
        if(bits.empty())return at+1;
        const auto run=drag_run(at);
        if(!run||bits.size()!=run->end-run->first){bits.clear();return at+1;}
        bits[at-run->first]='1';
        const auto pending=bits.find('0');
        if(pending!=std::string::npos)return run->first+pending;
        return run->end;
    }
    void align_drag_end(){
        if(position.drag_progress.empty()||position.drag_progress.find('0')!=std::string::npos)return;
        const auto& part=parts[current()];
        if(part.audio)position.milliseconds=static_cast<std::int64_t>(std::llround(part.audio->duration_ms));
    }
    std::string seek_drag_progress(std::size_t before,std::size_t at,int seconds)const{
        const auto run=drag_run(before);
        if(!run||at<run->first||at>=run->end)return {};
        auto bits=position.drag_progress;
        if(bits.empty())return {};
        if(seconds<0)std::fill(bits.begin()+(at-run->first),bits.end(),'0');
        if(seconds>0){
            std::fill(bits.begin()+(before-run->first),bits.begin()+(at-run->first),'1');
            bits[at-run->first]='0';
        }
        return bits;
    }
    static bool same_revision_page(const narration::Bookmark& entry,std::string_view page,std::string_view owner){
        if(!entry.semantic_plan||entry.semantic_plan->regions.empty())return false;
        // A layout hash identifies one publication, while the complete prefix
        // owns its route, lesson, language family and course edition. Positional
        // pages still require their existing, explicitly authored archives.
        const auto separator=page.rfind('/');
        const auto hash=[](std::string_view value){return value.size()==64&&std::ranges::all_of(value,
            [](char c){return (c>='0'&&c<='9')||(c>='a'&&c<='f');});};
        if(separator==std::string_view::npos||page.find("/state-layout-v1/")==std::string_view::npos||
            !hash(page.substr(separator+1))||entry.page.size()!=page.size()||
            std::string_view(entry.page).substr(0,separator+1)!=page.substr(0,separator+1)||
            !hash(std::string_view(entry.page).substr(separator+1)))return false;
        const auto prefix=std::string(owner)+'/';
        // All pages share the lineage prefix. Every saved source owner must
        // also belong to this exact stable page, including its locale.
        return std::ranges::all_of(entry.semantic_plan->regions,[&](const auto& proof){return proof.owner.starts_with(prefix);});
    }
    static const std::string& part_owner(const Part& part){return part.region.anchor.empty()?part.region.key:part.region.anchor;}
    static bool same_revision_content(const Part& before,const Part& after){
        // Equal pronunciation alone cannot transfer a source position or
        // listening credit to a changed field, mode, annotation or owner.
        return before.occurrence==after.occurrence&&before.sentence.prepared==after.sentence.prepared&&
            before.region.source_text==after.region.source_text&&
            before.region.reading_context==after.region.reading_context&&before.region.math_mode==after.region.math_mode&&
            before.region.text_semantics==after.region.text_semantics&&before.sentence.text==after.sentence.text&&
            before.sentence.spoken==after.sentence.spoken&&before.sentence.start==after.sentence.start&&
            before.sentence.end==after.sentence.end;
    }
    static bool same_revision_part(const Part& before,const Part& after){
        return part_owner(before)==part_owner(after)&&same_revision_content(before,after);
    }
    narration::Position revision_prefix_position(const std::vector<Part>& previous,const narration::Position& saved,
            narration::Position mapped,std::optional<std::size_t> passive_completion_from={})const{
        const auto old_at=static_cast<std::size_t>(saved.segment);
        // Read newly inserted/revised prose before its new puzzle, rather than
        // mapping to a later old anchor and rewinding only as far as the gate.
        // A passage moved from beyond the old pause is still unread. Compatible
        // pauses preceding all changes retain their exact source and offset.
        const auto end=saved.finished?parts.size()-1:static_cast<std::size_t>(mapped.segment);
        for(std::size_t index=0;index<=end;++index){
            const auto old=std::ranges::find_if(previous,[&](const auto& part){return same_revision_part(part,parts[index]);});
            if(old!=previous.end()&&static_cast<std::size_t>(old-previous.begin())<=old_at)continue;
            // Specific archives already admit completion when the only new
            // suffix is a passive UI heading. Preserve that narrow exception.
            if(passive_completion_from&&mapped.finished&&index>=*passive_completion_from&&parts[index].region.passive_label)continue;
            mapped.segment=static_cast<std::int64_t>(index);mapped.milliseconds=0;mapped.finished=false;
            mapped.heard_through=std::min(mapped.heard_through,mapped.segment);mapped.heard_prefix.reset();break;
        }
        return mapped;
    }
    narration::Position revision_position(const std::vector<Part>& previous,const narration::Position& saved)const{
        const auto old_at=static_cast<std::size_t>(saved.segment);
        auto mapped=saved;bool found=false;
        for(auto prior=old_at+1;prior>0;--prior){
            const auto current=std::ranges::find_if(parts,[&](const auto& part){return same_revision_part(previous[prior-1],part);});
            if(current==parts.end())continue;
            const auto index=static_cast<std::size_t>(current-parts.begin());found=true;
            if(prior-1==old_at){mapped.segment=static_cast<std::int64_t>(index);
                if(index+1!=parts.size())mapped.finished=false;
            }else{mapped.segment=static_cast<std::int64_t>(std::min(index+1,parts.size()-1));
                mapped.milliseconds=0;mapped.finished=false;mapped.heard_prefix.reset();}
            break;
        }
        if(!found){mapped.segment=0;mapped.milliseconds=0;mapped.finished=false;mapped.heard_prefix.reset();}
        mapped.heard_through=0;
        for(std::size_t index=0;index<parts.size();++index)if(parts[index].region.feedback&&parts[index].region.correct){
            const auto old=std::ranges::find_if(previous,[&](const auto& part){return same_revision_part(part,parts[index]);});
            if(old==previous.end()||old-previous.begin()>=saved.heard_through)break;
            mapped.heard_through=static_cast<std::int64_t>(index+1);
        }
        return revision_prefix_position(previous,saved,mapped);
    }
    static std::string semantic_signature(const std::optional<curriculum::TextSemantics>& value){
        if(!value)return std::string(1,'\0')+"unmarked";
        curriculum::validate_text_semantics(*value);std::string result=std::string(1,'\0')+"semantic-v1";
        const auto append=[&](std::string_view text){result+=std::to_string(text.size())+':'+std::string(text);};
        append(value->source);
        for(const auto& span:value->spans){append(std::to_string(span.start));append(std::to_string(span.end));append(span.text);
            append(curriculum::semantic_role_name(span.role));append(curriculum::semantic_reading_name(span.reading));}
        return result;
    }
    void bind_feedback_admission_keys(std::vector<Part>& parts)const{
        // Compute exact source identities once per plan, never in the 30 ms
        // playback/gate loop. A newly edited field or another configuration
        // cannot inherit a manual navigation choice merely by sounding alike.
        std::map<std::string,std::string> contracts;
        const auto append=[](std::string& target,std::string_view value){target+=std::to_string(value.size())+':';target.append(value);};
        for(auto& part:parts){part.feedback_admission_key.clear();part.feedback_admitted=false;
            if(!part.region.feedback||!part.region.correct||!part.region.solved)continue;
            const auto region_owner=part.region.anchor.empty()?part.region.key:part.region.anchor;
            auto [contract,inserted]=contracts.try_emplace(region_owner);
            if(inserted){std::string source="lgaed-feedback-admission-source-v1";
                for(const std::string_view value:{std::string_view(region_owner),std::string_view(language),std::string_view(voice),
                    std::string_view(engine=="WINDOWS"||engine=="ANDROID"?"ANDROID":"KOKORO"),std::string_view(part.region.source_text),
                    std::string_view(part.region.reading_context),std::string_view(part.region.math_mode)})append(source,value);
                append(source,semantic_signature(part.region.text_semantics));contract->second=state::sha256(source);}
            std::string source="lgaed-feedback-admission-sentence-v1";append(source,contract->second);
            append(source,part.sentence.prepared);append(source,part.sentence.text);append(source,part.sentence.spoken);
            append(source,std::to_string(part.sentence.start));append(source,std::to_string(part.sentence.end));append(source,std::to_string(part.occurrence));
            part.feedback_admission_key=state::sha256(source);
        }
    }
    void refresh_feedback_admissions(){
        std::set<std::string> valid;
        for(const auto& part:parts)if(!part.feedback_admission_key.empty())valid.insert(part.feedback_admission_key);
        std::erase_if(position.feedback_admissions,[&](const auto& value){return !valid.contains(value);});
        std::ranges::sort(position.feedback_admissions);
        position.feedback_admissions.erase(std::unique(position.feedback_admissions.begin(),position.feedback_admissions.end()),position.feedback_admissions.end());
        if(position.feedback_admissions.size()>1024)position.feedback_admissions.resize(1024);
        for(auto& part:parts)part.feedback_admitted=!part.feedback_admission_key.empty()&&
            std::ranges::binary_search(position.feedback_admissions,part.feedback_admission_key);
    }
    void admit_feedback(std::size_t index){
        if(index>=parts.size())return;auto& part=parts[index];
        if(!part.region.feedback||!part.region.correct||!part.region.solved||part.feedback_admission_key.empty()||part.feedback_admitted)return;
        if(position.feedback_admissions.size()>=1024)return;
        position.feedback_admissions.push_back(part.feedback_admission_key);part.feedback_admitted=true;
    }
    // A selected step or a completed verdict can start beyond older solved
    // feedback without a seek through the page. Keep that forward traversal
    // across later sentences and reopens, independently of hearing receipts.
    void admit_earlier_solved_feedback(std::size_t at){
        const auto first=static_cast<std::size_t>(std::max<std::int64_t>(0,position.heard_through));
        for(auto i=first;i<at;++i)
            if(parts[i].region.block_index<parts[at].region.block_index)admit_feedback(i);
    }
    bool completed_feedback(std::size_t at)const{
        const auto& region=parts[at].region;
        if(!region.feedback||!region.correct||!region.solved)return false;
        if(at+1<parts.size()&&parts[at+1].region.block_index==region.block_index)return false;
        // A priority, bookmark or final sentence alone cannot stand in for
        // missing sentences of this explanation. Respect explicit previews.
        for(auto end=at+1;end>0;){
            const auto& part=parts[--end];
            if(part.region.block_index!=region.block_index)break;
            if(part.region.feedback&&(!part.region.correct||!part.region.solved||
                (!part.feedback_admitted&&static_cast<std::int64_t>(end)>=position.heard_through)))return false;
        }
        return true;
    }
    std::optional<FeedbackDeparture> observed_feedback_departure()const{
        if(!has_plan||parts.empty())return {};
        const auto at=current();const auto& part=parts[at];const auto id=part_id(part);
        const auto heard=listened.find(id);const auto recording=listened_recordings.find(id);
        const bool heard_recording=!part.audio_fingerprint.empty()&&heard!=listened.end()&&
            !heard->second.empty()&&recording!=listened_recordings.end()&&recording->second==part.audio_fingerprint;
        const auto block=reading_gate::observed_feedback_departure(parts,at,heard_recording,
            [](const auto& value)->const auto&{return value.region;});
        if(!block)return {};
        FeedbackDeparture departure{*block,{}};
        for(const auto& item:parts)if(item.region.block_index==*block&&item.region.feedback){
            if(item.feedback_admission_key.empty())return {};
            departure.keys.push_back(item.feedback_admission_key);
        }
        return departure;
    }
    void admit_explicit_feedback_departure(std::size_t block,bool correct){
        // A checked answer may arrive with the old plan still attached or
        // during a pending edit. Only an authenticated departure can be used.
        if(has_plan){
            previous_feedback_departure.reset();
            if(correct&&!parts.empty()&&parts[current()].region.block_index<block){
                release_player();
                previous_feedback_departure=observed_feedback_departure();
            }
        }
        if(correct&&previous_feedback_departure&&previous_feedback_departure->block<block){
            auto& admissions=has_plan?position.feedback_admissions:previous_feedback_admissions;
            for(const auto& key:previous_feedback_departure->keys)
                if(admissions.size()<1024&&std::ranges::find(admissions,key)==admissions.end())
                    admissions.push_back(key);
            if(has_plan)refresh_feedback_admissions();
        }
        // No heard-through boundary, recording interval or PCM certificate
        // is promoted. Changed speech will discard these exact source keys.
        previous_feedback_departure.reset();
    }
    static bool same_previous_context_passage(const Part& before,const Part& after){
        const auto passage=[](const Part& part) {
            return narration_legacy::Passage{part.region.anchor.empty()?part.region.key:part.region.anchor,
                part.region.source_text,part.region.reading_context,part.region.math_mode,part.sentence.prepared,
                part.sentence.start,part.sentence.end};
        };
        return narration_legacy::same_previous_passage(passage(before),passage(after));
    }
    // This alias is limited to authenticated pre-return reading archives. A
    // complete region must have exactly the same visible text; only inline
    // wrappers actually hidden by the renderer may differ. Partial sentence
    // strings are insufficient because a sentence may begin inside a wrapper.
    static bool same_editorial_passage(const Part& before,const Part& after){
        if(before.region.anchor.empty()||before.region.anchor!=after.region.anchor
            ||before.region.feedback||after.region.feedback||before.region.is_exercise||after.region.is_exercise)return false;
        struct Visible{std::wstring text;std::vector<std::size_t> positions;};
        const auto project=[](std::string_view source){
            const auto text=wide(source);const auto wrappers=technical_prose::inline_code_spans(text).wrappers;
            Visible result;result.positions.reserve(text.size()+1);std::size_t wrapper=0;
            for(std::size_t index=0;index<text.size();++index){
                result.positions.push_back(result.text.size());
                while(wrapper<wrappers.size()&&wrappers[wrapper].second<=index)++wrapper;
                if(wrapper<wrappers.size()&&wrappers[wrapper].first<=index&&index<wrappers[wrapper].second)continue;
                result.text+=text[index];
            }
            result.positions.push_back(result.text.size());return result;
        };
        const auto old=project(before.region.source_text),now=project(after.region.source_text);
        return old.text==now.text&&before.sentence.start<=before.sentence.end&&after.sentence.start<=after.sentence.end
            &&before.sentence.end<old.positions.size()&&after.sentence.end<now.positions.size()
            &&old.positions[before.sentence.start]==now.positions[after.sentence.start]
            &&old.positions[before.sentence.end]==now.positions[after.sentence.end];
    }
    static std::size_t heard_steps(const state::StateData& preferences,const LessonReadingStep& step) {
        const auto n=state::integer_value(preferences,"lesson_narration_steps",step.card_key+"/"+step.source_digest);
        return n>=0&&static_cast<std::size_t>(n)<=step.count?static_cast<std::size_t>(n):0;
    }
    // Permission to leave the last visible frame is independent of the
    // contiguous prefix of genuinely heard recordings. Old installations
    // may have already stored the final frame's individual hearing receipt
    // before the (now retired) automatic recovery sent them backwards.
    static bool step_departed(const state::StateData& preferences,const LessonReadingStep& step){
        if(!step.count)return false;
        if(heard_steps(preferences,step)==step.count)return true;
        const auto key=step.card_key+"/"+step.source_digest;
        const auto yes=[&](const std::string& id){
            const auto value=state::find(preferences,"lesson_narration_steps",id);
            return value&&std::get_if<bool>(value)&&std::get<bool>(*value);
        };
        return yes(key+"/departed-final")||yes(key+"/heard/"+std::to_string(step.count-1));
    }
    static void remember_completed_frame(state::StateData& preferences,const LessonReadingStep& step){
        auto& entries=preferences.preferences["lesson_narration_steps"];
        const auto key=step.card_key+"/"+step.source_digest+"/resume-frame";
        if(step.index+1==step.count)entries.erase(key);
        else entries[key]=static_cast<std::int64_t>(step.index);
    }
    void remember_completed_frames(state::StateData& preferences)const{
        for(const auto& group:step_groups)
            if(group.departed||group.heard==group.step.count)remember_completed_frame(preferences,group.step);
    }
    static std::size_t resume_step(const state::StateData& preferences,const LessonReadingStep& step,std::size_t heard){
        if(!step_departed(preferences,step)&&heard<step.count)return heard;
        const auto saved=state::integer_value(preferences,"lesson_narration_steps",
            step.card_key+"/"+step.source_digest+"/resume-frame",-1);
        return saved>=0&&static_cast<std::size_t>(saved)<step.count?static_cast<std::size_t>(saved):step.count-1;
    }
    static std::size_t record_heard_step(state::StateData& preferences,const LessonReadingStep& step){
        auto prefix=heard_steps(preferences,step);
        if(step.index<prefix)return prefix;
        const auto key=step.card_key+"/"+step.source_digest;
        const auto individual=key+"/heard/";
        auto& entries=preferences.preferences["lesson_narration_steps"];
        if(step.index>prefix){
            entries[individual+std::to_string(step.index)]=true;
            return prefix;
        }
        while(++prefix<step.count){
            const auto recorded=entries.find(individual+std::to_string(prefix));
            if(recorded==entries.end())break;
            const auto completed=std::get_if<bool>(&recorded->second);
            if(!completed||!*completed)break;
            entries.erase(recorded);
        }
        entries[key]=static_cast<std::int64_t>(prefix);
        if(prefix==step.count)remember_completed_frame(preferences,step);
        return prefix;
    }
    void bind_steps(const state::StateData& preferences) {
        step_groups.clear();
        for(std::size_t i=0;i<parts.size();++i){
            const auto& step=parts[i].region.reading_step;
            if(!step)continue;
            if(step_groups.empty()||step_groups.back().step.card_key!=step->card_key)
                step_groups.push_back({*step,i,i,heard_steps(preferences,*step),step_departed(preferences,*step)});
            else step_groups.back().last=i;
        }
    }
    StepGroup* pending_step_before(std::size_t destination) {
        for(auto& group:step_groups)
            if(!group.departed&&group.heard<group.step.count&&destination>group.last)return &group;
        return nullptr;
    }
    void select_step_part(std::size_t at) {
        position=narration::seek(position,static_cast<std::int64_t>(at),0);
        position.heard_prefix.reset();position.finished=false;finished=false;
        restored_bookmark=false;resume_needs_replay=false;prioritize(at);
    }
    // Until the final frame is reached, the visible card is a navigation
    // boundary. Never change the selected frame to an earlier hearing gap.
    // A released card cannot pull a later paragraph back into the simulation.
    void constrain_step_bookmark() {
        if(const auto* group=pending_step_before(position.finished?parts.size():current()))
            select_step_part(group->first);
    }
    // Keep a user-requested manual step change in the reader's new asynchronous
    // plan, including rapid changes before the first replacement plan arrives.
    void follow_step_change(const std::vector<LessonReadingRegion>& next) {
        std::string_view inspected;
        for(const auto& region:next){
            const auto& step=region.reading_step;
            if(!step||step->card_key==inspected)continue;
            inspected=step->card_key;
            // Reader-directed recovery already identifies its destination.
            // A newly mounted card or an ordinary layout update is not a click.
            if(step_target==step)continue;
            const auto previous=std::ranges::find_if(regions,[&](const auto& before){
                return before.reading_step&&before.reading_step->card_key==step->card_key&&
                    before.reading_step->source_digest==step->source_digest;
            });
            if(previous==regions.end()||previous->reading_step->index==step->index)continue;
            step_target=*step;
            if(!step_prompt.empty()&&!manually_paused)wanted=true;
            step_prompt.clear();
            return;
        }
    }
    void restore_visible_steps(std::vector<LessonReadingRegion>& next) {
        std::set<std::string> restored;
        bool changed=false;
        const auto prefs=data();
        for(const auto& region:next){
            const auto& step=region.reading_step;
            if(!step||!restored.insert(step->card_key).second)continue;
            const auto heard=heard_steps(prefs,*step);
            const bool departed=step_departed(prefs,*step);
            // The view restores the learner's explicit selection, even a reset
            // to frame zero. A hearing prefix is only a legacy fallback.
            if(step->selected_frame(prefs)){
                if(!departed&&heard<step->count&&!reopened_step)reopened_step=*step;
                continue;
            }
            if(!heard&&!departed)continue;
            // Preserve the final frame and following prose even when an older
            // reader stored a final receipt with holes in its listening prefix.
            const auto frame=resume_step(prefs,*step,heard);
            if(frame!=step->index&&show_lesson_reading_step(view,step->card_key,frame)){
                changed=true;
                if(!departed&&heard<step->count&&!reopened_step){reopened_step=*step;reopened_step->index=frame;}
            }
        }
        if(changed)next=lesson_reading_regions(view);
    }
    void changed(){if(!IsWindow(view))return;const auto page=lesson_page_state(view);const auto next_page=page.lesson_id+'/'+page.locale+'/'+page.page_id;
        const bool revised_source=page.content_revision!=content_revision;
        if(revised_source){
            // A validated file revision replaces the visible source, unlike a
            // learner answer that merely reveals feedback. Save the old script
            // before rebuilding and let its authenticated revision mapping find
            // the first new/unheard passage in today's order. The answer-only
            // anchors below must not overwrite that earlier pending position.
            release_player();wanted=false;manually_paused=true;save(finished);
            previous_part.clear();previous_key.clear();previous_positions.clear();previously_heard.clear();previous_feedback_admissions.clear();
            previous_offset=0;previous_priority.reset();answer_priority.reset();feedback_target.reset();previous_feedback_departure.reset();
            previous_drag.clear();content_revision=page.content_revision;signature.clear();
        }
        auto displayed_regions=lesson_reading_regions(view);
        if(next_page!=page_id||revised_source){
            step_target.reset();reopened_step.reset();step_prompt.clear();
            if(enabled&&std::ranges::any_of(displayed_regions,[](const auto& r){return r.reading_step.has_value();}))
                restore_visible_steps(displayed_regions);
        }else follow_step_change(displayed_regions);
        // Source code remains visible with its syntax palette. Only the
        // authored titles and prose enter playback, cursor positions or shades.
        auto next_regions=displayed_regions;
        std::erase_if(next_regions,[](const auto& region){return region.silent_code;});
        std::string next_signature=next_page;
        for(const auto& region:next_regions){
            next_signature+='\0'+region.key+'\0'+region.source_text
                +'\0'+region.reading_context+'\0'+region.math_mode+semantic_signature(region.text_semantics);
            for(const auto& [first,last]:region.spoken_ranges)
                next_signature+='\0'+std::to_string(first)+','+std::to_string(last);
        }
        if(next_signature==signature){
            if(awaiting_verified_plan&&!verification_pending()){
                signature.clear();changed();return;
            }
            if(!reading_gate::reconcile(parts,next_regions,[](auto& part)->auto&{return part.region;})){
                signature.clear();changed();return;
            }
            regions=next_regions;
            if((parts.empty()||!parts[current()].region.feedback)&&constrain_required_exercise_bookmark()){
                paint_progress();update_buttons();
            }
            return;
        }
        // An automatic partial plan during asynchronous answer restoration has
        // no user-owned position. It must not supersede the stored full-page
        // bookmark when the verified feedback finishes restoring.
        if(has_plan)previous_feedback_departure.reset();
        if(!revised_source&&has_plan&&(!owner.empty()||restored_bookmark||position.finished)&&static_cast<std::size_t>(position.segment)<parts.size()){previous_part=part_id(parts[static_cast<std::size_t>(position.segment)]);release_player();paint_progress();previous_offset=static_cast<double>(position.milliseconds);save(finished);previous_key=key;
            remember_drag_progress();
            previous_feedback_admissions=position.feedback_admissions;
            previous_feedback_departure=observed_feedback_departure();
            previous_positions.clear();for(std::size_t i=0;i<=current();++i)previous_positions.emplace_back(part_id(parts[i]),i==current()?previous_offset:parts[i].audio?parts[i].audio->duration_ms:0.);
            previously_heard.clear();for(std::size_t i=0;i<parts.size()&&i<static_cast<std::size_t>(position.heard_through);++i)if(parts[i].region.feedback&&parts[i].region.correct)previously_heard.push_back(part_id(parts[i]));}
        if(!revised_source&&has_plan&&answer_priority&&!parts.empty()){
            const auto boundary=std::min(answer_priority->allowed_through,parts.size()-1);
            previous_priority=PriorityBoundary{answer_priority->block,part_id(parts[boundary]),answer_priority->allowed_through>=parts.size()};
        }
        step_groups.clear();
        answer_priority.reset();const bool same_page=next_page==page_id;
        const bool pending_explicit_resume=explicit_resume_requested&&wanted&&same_page;
        if(!same_page){wanted=false;previous_drag.clear();previous_part.clear();previous_key.clear();previously_heard.clear();previous_positions.clear();previous_feedback_admissions.clear();previous_feedback_departure.reset();previous_priority.reset();previous_offset=0;feedback_target.reset();listened.clear();listened_recordings.clear();shades.clear();shaded_ends.clear();shaded_part.clear();shaded_offset=0;}
        // On a live interaction the active script already owns its cursor.
        // Only restoration and publication changes need historical scripts.
        const bool live_update=same_page&&!revised_source&&!awaiting_verified_plan&&
            !page.narration_verification_pending&&error.empty()&&(has_plan||!previous_key.empty());
        const auto prior_scope=recording_scope,prior_ui=ui_locale;
        auto warm_page=live_update&&page_audio_complete?std::move(canonical_plan):std::nullopt;
        auto reusable=live_update?std::move(parts):std::vector<Part>{};
        for(auto& part:reusable)part.playback_lease.reset();
        cancel_generation();++epoch;signature=next_signature;page_id=next_page;resume_page_id=page.narration_page_identity.empty()?next_page:page.narration_page_identity;regions=next_regions;parts.clear();key.clear();owner.clear();position={};finished=false;waiting_gate=false;has_plan=false;error.clear();planning=false;
        restored_bookmark=false;resume_needs_replay=false;explicit_resume_requested=pending_explicit_resume;canonical_plan.reset();page_audio_complete=false;foreground_synthesis_threads=0;awaiting_verified_plan=false;
        std::erase_if(shades,[&](const auto& item){return std::ranges::none_of(regions,[&](const auto& region){return item.first==region.key&&item.second->matches(region.target,region.source_text,region.spoken_ranges,region.column_prefix_length)
                &&!(feedback_target&&region.feedback&&region.block_index==*feedback_target);});});
        std::erase_if(shaded_ends,[&](const auto& item){return !shades.contains(item.first);});
        for(const auto& region:regions)if((!region.passive_label||region.column_prefix_length)&&!shades.contains(region.key))
            shade_region(region,0);
        configure();if(!enabled){for(auto& [id,shade]:shades)shade->restore();return;}
        if(!configuration_error.empty()){error=configuration_error;update_buttons();return;}
        if(engine!="KOKORO"&&engine!="AUTO"&&engine!="WINDOWS"&&engine!="ANDROID"){error="Motor de narración no reconocido.";update_buttons();return;}
        if(regions.empty()||preparation_suspended)return;planning=true;prioritize(0);const auto current_epoch=epoch;const auto snapshot=regions;const auto lang=language,selected_voice=voice;const auto current_page=resume_page_id;
        const auto selected_engine=engine;const auto source=lesson_narration_source(view);const auto selected_ui=ui_locale;
        const auto history=narration::read_history(data());
        if(!live_update)publication_pages=publication_lesson_reading_pages(view);
        auto retired_archives=live_update?std::vector<LessonReadingArchive>{}:retired_lesson_reading_archives(view);
        std::erase_if(retired_archives,[&](const auto& archived){return std::ranges::none_of(history.entries,[&](const auto& entry){return entry.page==archived.page_identity;});});
        const bool has_bookmark=!live_update&&std::ranges::any_of(history.entries,[&](const auto& entry){return entry.page==current_page;});
        auto editorial_archives=live_update?std::vector<LessonReadingArchive>{}:editorial_lesson_reading_archives(view);
        std::erase_if(editorial_archives,[&](const auto& archived){return std::ranges::none_of(history.entries,[&](const auto& entry){return entry.page==archived.page_identity;});});
        const auto legacy_title=page.index>0&&(has_bookmark||!retired_archives.empty()||!editorial_archives.empty())?page.lesson_title:std::string{};
        const auto legacy_snapshot=has_bookmark?legacy_lesson_reading_regions(view):std::vector<LessonReadingRegion>{};
        const auto pre_caption_snapshot=has_bookmark?pre_caption_lesson_reading_regions(view):std::vector<LessonReadingRegion>{};
        // Rebuild the preceding complete script only to authenticate an old
        // bookmark, including bookmarks saved before semantic proofs existed.
        // This private plan never produces audio or listening credit for code.
        const auto previous_scope_snapshot=has_bookmark&&std::ranges::any_of(displayed_regions,
            [](const auto& region){return region.silent_code;})?displayed_regions:std::vector<LessonReadingRegion>{};
        // A live step change already carries its current-policy position.
        // Reconstruct older labels only when restoring persisted state.
        std::vector<LessonReadingArchive> previous_step_card_scripts;
        if(has_bookmark&&previous_key.empty()&&std::ranges::any_of(snapshot,
            [](const auto& region){return region.reading_step.has_value();})){
            previous_step_card_scripts.push_back({current_page,previous_step_card_variable_lesson_reading_regions(view)});
            previous_step_card_scripts.push_back({current_page,previous_step_card_output_lesson_reading_regions(view)});
            previous_step_card_scripts.push_back({current_page,previous_step_card_lesson_reading_regions(view)});
        }
        const auto requested_feedback=feedback_target;
        // A live drag already has the current script's stable identities.
        // Do not migrate the old slot as an editorial revision before its
        // reordered cursor and visual marks can be checkpointed together.
        const bool live_drag=!previous_drag.empty();
        if(recording_scope!=prior_scope||prior_ui!=selected_ui){reusable.clear();warm_page.reset();}
        generation=std::jthread([this,current_epoch,snapshot,lang,selected_voice,current_page,next_page,selected_engine,legacy_title,legacy_snapshot,pre_caption_snapshot,previous_scope_snapshot,previous_step_card_scripts=std::move(previous_step_card_scripts),retired_archives,editorial_archives,publication=publication_pages,history,source,selected_ui,scope=recording_scope,requested_feedback,live_drag,live_update,warm_page=std::move(warm_page),reusable=std::move(reusable)](std::stop_token stop) mutable {
            try{auto page_priority=backend->current_page_lease(stop);
                const auto page_plan=[&]{
                    return backend->page_plan(source.raw_json,source.page,lang,selected_voice,selected_ui,stop,
                        source.reading_context,source.content_language,windows::NarrationCpuClass::current_page);
                };
                auto canonical=std::move(warm_page);
                const bool warm=canonical.has_value();
                if(!warm&&!source.raw_json.empty())canonical=page_plan();
                std::vector<Part> planned;std::vector<windows::NarrationSegment> sentences;
                // Rebind current controls and permissions. Never inherit an
                // answer's admission or a changed frame's display projection.
                std::map<std::string,std::vector<Part>> available;
                for(auto& part:reusable)available[part.region.key].push_back(std::move(part));
                for(const auto& region:snapshot){
                    if(stop.stop_requested())return;
                    const auto found=available.find(region.key);
                    if(found!=available.end()&&!found->second.empty()&&
                            !(requested_feedback&&region.feedback&&region.block_index==*requested_feedback)){
                        auto& old=found->second;
                        const auto& before=old.front().region;
                        if(before.source_text==region.source_text&&before.reading_context==region.reading_context&&
                                before.math_mode==region.math_mode&&semantic_signature(before.text_semantics)==semantic_signature(region.text_semantics)&&
                                std::ranges::all_of(old,[](const auto& part){return part.audio&&audio_file(*part.audio);})){
                            for(auto& part:old){
                                sentences.push_back(part.sentence);
                                planned.push_back({region,std::move(part.sentence),std::move(part.audio),part.occurrence,
                                    std::move(part.audio_fingerprint),std::move(part.wav_hash)});
                            }
                            old.clear();continue;
                        }
                    }
                    std::map<std::string,std::size_t> occurrences;
                    for(auto sentence:backend->plan(region.source_text,lang,stop,region.reading_context,region.math_mode,
                            windows::NarrationOutputDataPolicy::current,region.text_semantics,windows::NarrationSemanticPolicy::current,false,selected_voice)){
                        const auto occurrence=occurrences[sentence.prepared]++;
                        sentences.push_back(sentence);planned.push_back({region,std::move(sentence),{},occurrence});
                    }
                }
                if(planned.empty())throw std::runtime_error("No hay texto narrable en esta página.");
                // Pass the first fresh feedback index to preparation, not to
                // the visible playback gate. Never pre-admit another answer.
                std::optional<std::size_t> initial_feedback;
                if(requested_feedback){
                    const auto found=std::ranges::find_if(planned,[&](const auto& part){
                        return part.region.feedback&&part.region.block_index==*requested_feedback;});
                    if(found!=planned.end())initial_feedback=static_cast<std::size_t>(found-planned.begin());
                }
                const auto resume_key=backend->identity(current_page,lang,selected_voice,sentences,stop,selected_engine=="WINDOWS"||selected_engine=="ANDROID"?"ANDROID":"KOKORO");
                if(canonical&&!publication.empty())retain_published_recordings(planned,publication,lang,selected_voice,
                    selected_engine=="WINDOWS"||selected_engine=="ANDROID",stop);
                Result plan;plan.epoch=current_epoch;plan.parts=planned;plan.key=resume_key;plan.planned=true;plan.canonical=canonical;
                const auto exact=std::ranges::find(history.entries,resume_key,&narration::Bookmark::key);
                if(!live_drag&&!live_update&&!history.entries.empty()&&(exact==history.entries.end()||
                    (!publication.empty()&&exact->semantic_plan&&exact->semantic_plan->regions!=semantic_proof(planned).regions))){
                    const auto register_legacy=[&](std::vector<Part> old,const std::string& old_page,bool editorial_formatting,bool previous_context_policy,const std::vector<std::string>& revised_regions,bool positional_page_identity,bool semantic_policy=false,bool component_mode_policy=false,bool bibliography_only=false){
                        std::vector<windows::NarrationSegment> script;for(const auto& part:old)script.push_back(part.sentence);
                        const auto old_key=backend->identity(old_page,lang,selected_voice,script,stop,selected_engine=="WINDOWS"||selected_engine=="ANDROID"?"ANDROID":"KOKORO");
                        if(old_key!=resume_key&&std::ranges::none_of(plan.legacy,[&](const auto& legacy){return legacy.key==old_key;})
                            &&std::ranges::any_of(history.entries,[&](const auto& entry){return entry.key==old_key;}))
                        {
                            if(semantic_policy)for(auto& part:old)part.region.reading_context=std::string(narration_legacy::semantic_prefix)+part.region.reading_context;
                            if(component_mode_policy)for(auto& part:old)part.region.reading_context=std::string(narration_legacy::component_mode_prefix)+part.region.reading_context;
                            plan.legacy.push_back({old_key,std::move(old),editorial_formatting,previous_context_policy||semantic_policy||component_mode_policy,revised_regions,positional_page_identity,bibliography_only});
                        }
                    };
                    std::map<std::string,std::vector<windows::NarrationSegment>> previous_context_plans;
                    const auto add_legacy=[&](const std::vector<Part>& old,const std::string& old_page,bool editorial_formatting=false,const std::vector<std::string>& revised_regions=std::vector<std::string>{},bool positional_page_identity=false,bool semantic_policy=false,bool component_mode_policy=false,bool bibliography_only=false){
                        register_legacy(old,old_page,editorial_formatting,false,revised_regions,positional_page_identity,semantic_policy,component_mode_policy,bibliography_only);
                        const bool cpp_context=std::ranges::any_of(old,[](const auto& part){return part.region.reading_context=="cpp"&&part.region.math_mode=="auto";});
                        // Output and prose inference are independent. B42 and
                        // original already include the old prose reader; only
                        // old-current needs its additional plan-only selector.
                        using OutputPolicy=windows::NarrationOutputDataPolicy;
                        for(const auto output_policy:{OutputPolicy::current,OutputPolicy::b42,OutputPolicy::original})
                        for(const bool previous_prose:{false,true})for(const std::string_view context:{"","cpp_previous_parentheses","auto"}){
                            const bool previous_output=output_policy!=OutputPolicy::current;
                            if((previous_prose&&previous_output)||(!previous_output&&!previous_prose&&context.empty())||(!cpp_context&&!context.empty()))continue;
                            std::vector<Part> previous;
                            for(std::size_t i=0;i<old.size();){const auto& part=old[i];
                                const bool change_context=!context.empty()&&part.region.reading_context=="cpp"&&part.region.math_mode=="auto";
                                // Unmarked natural prose can change without a
                                // backtick. Explicit metadata never used the
                                // ambiguous prose-token inference.
                                const bool change_prose=previous_prose&&!part.region.text_semantics;
                                const bool change_output=previous_output&&(!part.region.text_semantics||part.region.source_text.find('`')!=std::string::npos);
                                if(!change_context&&!change_output&&!change_prose){previous.push_back(part);++i;continue;}
                                auto origin=part.region;const std::string source_context=change_context?std::string(context):origin.reading_context;
                                const auto output_prefix=output_policy==OutputPolicy::b42?narration_legacy::b42_output_prefix:narration_legacy::previous_output_prefix;
                                origin.reading_context=previous_output?std::string(output_prefix)+source_context:source_context;
                                if(change_prose)origin.reading_context=std::string(narration_legacy::prose_inference_prefix)+origin.reading_context;
                                const auto cache_key=origin.reading_context+'\0'+origin.math_mode+'\0'+origin.source_text+semantic_signature(origin.text_semantics);
                                auto [cached,inserted]=previous_context_plans.try_emplace(cache_key);
                                if(inserted)cached->second=backend->plan(origin.source_text,lang,stop,source_context,origin.math_mode,output_policy,
                                    origin.text_semantics,windows::NarrationSemanticPolicy::current,change_prose);
                                std::map<std::string,std::size_t> occurrences;
                                for(auto sentence:cached->second){
                                    const auto occurrence=occurrences[sentence.prepared]++;previous.push_back({origin,std::move(sentence),{},occurrence});}
                                do{++i;}while(i<old.size()&&old[i].region.key==part.region.key&&old[i].region.source_text==part.region.source_text);
                            }
                            register_legacy(std::move(previous),old_page,editorial_formatting,true,revised_regions,positional_page_identity,semantic_policy,component_mode_policy,bibliography_only);
                        }
                    };
                    add_legacy(planned,current_page);
                    if(std::ranges::any_of(snapshot,[](const auto& region){return region.previous_math_mode.has_value();})){
                        // Rebuild the immediately preceding whole-page script,
                        // not an approximate sentence alias. Registration still
                        // requires the exact existing saved key before mapping.
                        std::vector<Part> previous;
                        for(auto origin:snapshot){
                            if(!origin.previous_math_mode){for(const auto& part:planned)if(part.region.key==origin.key)previous.push_back(part);continue;}
                            origin.math_mode=*origin.previous_math_mode;origin.previous_math_mode.reset();
                            std::map<std::string,std::size_t> occurrences;
                            for(auto sentence:backend->plan(origin.source_text,lang,stop,origin.reading_context,origin.math_mode,windows::NarrationOutputDataPolicy::current,origin.text_semantics)){
                                const auto occurrence=occurrences[sentence.prepared]++;previous.push_back({origin,std::move(sentence),{},occurrence});}
                        }
                        add_legacy(previous,current_page,false,{},false,false,true);
                    }
                    if(std::ranges::any_of(snapshot,[](const auto& region){return region.text_semantics.has_value();})){
                        std::vector<Part> previous;
                        for(auto origin:snapshot){origin.text_semantics.reset();std::map<std::string,std::size_t> occurrences;
                            for(auto sentence:backend->plan(origin.source_text,lang,stop,origin.reading_context,origin.math_mode)){
                                const auto occurrence=occurrences[sentence.prepared]++;previous.push_back({origin,std::move(sentence),{},occurrence});}}
                        add_legacy(previous,current_page,false,{},false,true);
                    }
                    for(const auto& entry:history.entries)if(entry.page==current_page&&entry.semantic_plan)
                    for(const bool previous_prose:{false,true}){
                        if(previous_prose&&std::ranges::all_of(entry.semantic_plan->regions,[](const auto& proof){return proof.semantics.has_value();}))continue;
                        std::vector<Part> previous;bool exact=true,component_mode_policy=false;std::vector<std::string> revised_guides;
                        const auto semantic_policy=entry.semantic_plan->policy=="windows-semantic-v1"
                            ?windows::NarrationSemanticPolicy::original:windows::NarrationSemanticPolicy::current;
                        for(const auto& proof:entry.semantic_plan->regions){
                            const auto found=std::ranges::find_if(snapshot,[&](const auto& region){return narration_legacy::matches_saved_semantic_region(proof,region);});
                            if(found==snapshot.end()){exact=false;break;}
                            component_mode_policy=component_mode_policy||found->math_mode!=proof.math_mode;
                            if(found->source_text!=proof.source)revised_guides.push_back(found->key);
                            auto origin=*found;origin.source_text=proof.source;origin.math_mode=proof.math_mode;origin.text_semantics=proof.semantics;std::map<std::string,std::size_t> occurrences;
                            const bool change_prose=previous_prose&&!origin.text_semantics;
                            const auto source_context=origin.reading_context;
                            if(change_prose)origin.reading_context=std::string(narration_legacy::prose_inference_prefix)+source_context;
                            for(auto sentence:backend->plan(origin.source_text,lang,stop,source_context,origin.math_mode,windows::NarrationOutputDataPolicy::current,
                                origin.text_semantics,semantic_policy,change_prose)){
                                const auto occurrence=occurrences[sentence.prepared]++;previous.push_back({origin,std::move(sentence),{},occurrence});}
                        }
                        if(exact){std::vector<windows::NarrationSegment> planned_previous_sentences;for(const auto& part:previous)planned_previous_sentences.push_back(part.sentence);
                            const auto authenticated=backend->identity(current_page,lang,selected_voice,planned_previous_sentences,stop,selected_engine=="WINDOWS"||selected_engine=="ANDROID"?"ANDROID":"KOKORO");
                            if(authenticated==entry.key)register_legacy(std::move(previous),current_page,false,true,revised_guides,false,true,component_mode_policy);}
                    }
                    std::vector<Part> prefix;
                    if(!legacy_title.empty()){
                        LessonReadingRegion origin;origin.key=current_page+"/legacy-repeated-title";origin.source_text=legacy_title;
                        std::map<std::string,std::size_t> occurrences;for(auto sentence:backend->plan(legacy_title,lang,stop,origin.reading_context,origin.math_mode)){
                            const auto occurrence=occurrences[sentence.prepared]++;prefix.push_back({origin,std::move(sentence),{},occurrence});}
                        auto old=prefix;old.insert(old.end(),planned.begin(),planned.end());add_legacy(std::move(old),current_page);
                    }
                    auto prior_scripts=previous_step_card_scripts;
                    prior_scripts.push_back({current_page,pre_caption_snapshot});prior_scripts.push_back({current_page,legacy_snapshot});
                    prior_scripts.push_back({current_page,previous_scope_snapshot});
                    prior_scripts.insert(prior_scripts.end(),retired_archives.begin(),retired_archives.end());
                    const auto first_editorial=prior_scripts.size();
                    prior_scripts.insert(prior_scripts.end(),editorial_archives.begin(),editorial_archives.end());
                    for(std::size_t prior_index=0;prior_index<prior_scripts.size();++prior_index){const auto& prior=prior_scripts[prior_index];const auto& prior_snapshot=prior.regions;
                    if(prior_snapshot.empty())continue;
                    const bool old_programming=prior.page_identity!=current_page||prior_snapshot.size()!=snapshot.size()||!std::ranges::equal(prior_snapshot,snapshot,[](const auto& a,const auto& b){return reading_gate::same_script_region(a,b);});
                    if(old_programming&&!prior_snapshot.empty()){
                        const bool previous_step_card=prior_index<previous_step_card_scripts.size();
                        std::vector<Part> old;
                        for(const auto& region:prior_snapshot){
                            const auto current=std::ranges::find_if(snapshot,[&](const auto& item){return reading_gate::same_script_region(item,region);});
                            if(current!=snapshot.end()){for(const auto& part:planned)if(part.region.key==region.key)old.push_back(part);}
                            else{std::map<std::string,std::size_t> occurrences;for(auto sentence:backend->plan(region.source_text,lang,stop,region.reading_context,region.math_mode,windows::NarrationOutputDataPolicy::current,region.text_semantics,
                                windows::NarrationSemanticPolicy::current,false,previous_step_card?std::string_view(selected_voice):std::string_view{})){
                                const auto occurrence=occurrences[sentence.prepared]++;old.push_back({region,std::move(sentence),{},occurrence});}}
                        }
                        if(previous_step_card){
                            // Restore the exact preceding policy, including positional lessons.
                            // A removed heading resumes just after its last surviving predecessor.
                            register_legacy(std::move(old),current_page,false,false,{},false);
                            continue;
                        }
                        add_legacy(old,prior.page_identity,prior_index>=first_editorial,prior.revised_regions,prior.positional_page_identity,false,false,prior.bibliography_only);if(!prefix.empty()){auto with_title=prefix;with_title.insert(with_title.end(),old.begin(),old.end());add_legacy(std::move(with_title),prior.page_identity,prior_index>=first_editorial,prior.revised_regions,prior.positional_page_identity,false,false,prior.bibliography_only);}
                    }
                    }
                    // Closed authored archives keep their existing priority.
                    // Ordinary insertions/reordering and prose revisions also
                    // have an exact, bounded source proof in a saved bookmark.
                    // Reconstruct that private script in its former order only
                    // to authenticate its old key; the live plan stays current.
                    for(const auto& entry:history.entries){
                        if(!entry.semantic_plan)continue;
                        // Select the newest published layout that actually owns all the
                        // saved source fields. A shared lineage or equal wording alone
                        // cannot move a bookmark between pages.
                        const LessonPublicationPage* route=nullptr;
                        for(const auto& candidate:publication)if(candidate.page_identity==entry.page&&
                            narration::publication::owns_proof(candidate,*entry.semantic_plan)&&(!route||candidate.revision>route->revision))route=&candidate;
                        if(!route&&!same_revision_page(entry,current_page,next_page))continue;
                        const auto specific=std::ranges::find(plan.legacy,entry.key,&LegacyPlan::key);
                        if(!route&&specific!=plan.legacy.end()&&entry.page==current_page)continue;
                        for(const bool previous_prose:{false,true}){
                            if(previous_prose&&std::ranges::all_of(entry.semantic_plan->regions,[](const auto& proof){return proof.semantics.has_value();}))continue;
                            const auto semantic_policy=entry.semantic_plan->policy=="windows-semantic-v1"
                                ?windows::NarrationSemanticPolicy::original:windows::NarrationSemanticPolicy::current;
                            std::vector<Part> previous;std::vector<windows::NarrationSegment> script;
                            for(const auto& proof:entry.semantic_plan->regions){
                                const auto current=std::ranges::find_if(snapshot,[&](const auto& region){
                                    const auto& live_owner=region.anchor.empty()?region.key:region.anchor;
                                    if(!route)return live_owner==proof.owner;
                                    return narration::publication::prior_owner(*route,live_owner)==proof.owner;});
                                LessonReadingRegion origin;if(current!=snapshot.end())origin=*current;
                                origin.key=proof.owner;origin.anchor=proof.owner;origin.source_text=proof.source;
                                origin.reading_context=proof.context;origin.math_mode=proof.math_mode;origin.text_semantics=proof.semantics;
                                std::map<std::string,std::size_t> occurrences;
                                const auto append=[&](windows::NarrationSegment sentence){
                                    const auto occurrence=occurrences[sentence.prepared]++;
                                    script.push_back(sentence);previous.push_back({origin,std::move(sentence),{},occurrence});};
                                const bool unchanged=current!=snapshot.end()&&current->source_text==proof.source&&
                                    current->reading_context==proof.context&&current->math_mode==proof.math_mode&&
                                    current->text_semantics==proof.semantics;
                                if(unchanged&&!previous_prose&&semantic_policy==windows::NarrationSemanticPolicy::current){
                                    for(const auto& part:planned)if(part_owner(part)==(current->anchor.empty()?current->key:current->anchor))append(part.sentence);
                                }else for(auto sentence:backend->plan(proof.source,lang,stop,proof.context,proof.math_mode,
                                    windows::NarrationOutputDataPolicy::current,proof.semantics,semantic_policy,previous_prose&&!proof.semantics,selected_voice))append(std::move(sentence));
                            }
                            if(script.empty())continue;
                            const auto authenticated=backend->identity(entry.page,lang,selected_voice,script,stop,
                                selected_engine=="WINDOWS"||selected_engine=="ANDROID"?"ANDROID":"KOKORO");
                            if(authenticated!=entry.key)continue;
                            // A retirement can compose with an insertion. Keep
                            // its authored successor/alias mapping, then guard
                            // the resulting prefix with this authenticated proof.
                            if(route)plan.publication.push_back({*route,entry.key,std::move(previous)});
                            else if(specific!=plan.legacy.end())specific->revision_proof=std::move(previous);
                            else plan.legacy.push_back({entry.key,std::move(previous),false,false,{},false,false,true});
                            break;
                        }
                    }
                    // The bounded slots are newest first. A specific archive
                    // wins for its own key, never over a newer authenticated
                    // revision of this page merely by registration order.
                    std::stable_sort(plan.legacy.begin(),plan.legacy.end(),[&](const auto& first,const auto& second){
                        return std::ranges::find(history.entries,first.key,&narration::Bookmark::key)<
                            std::ranges::find(history.entries,second.key,&narration::Bookmark::key);});
                }
                push(std::move(plan));
                // Do not race the UI's bookmark, gate and drag restoration.
                // Cancellation also wakes a pending or superseded plan.
                {std::unique_lock lock(generation_mutex);
                    if(!cursor_changed.wait(lock,stop,[&]{return cursor_epoch==current_epoch;}))return;}
                prepare_audio(std::move(planned),current_epoch,lang,selected_voice,selected_engine,scope,stop,std::move(page_priority),std::move(canonical),initial_feedback,
                    warm?std::function<windows::NarrationPagePlan()>(page_plan):nullptr);
            }catch(const std::exception& failure){if(!stop.stop_requested()){Result result;result.epoch=current_epoch;result.error=failure.what();push(std::move(result));}}
        });update_buttons();}
    void receive(){std::vector<Result> pending;{const std::lock_guard lock(result_mutex);pending.swap(results);}if(pending.empty())return;for(auto& result:pending){if(result.epoch!=epoch)continue;
        if(result.synthesis_observed){foreground_synthesis_threads=std::max(foreground_synthesis_threads,result.synthesis_threads);continue;}
        if(result.page_completed){page_audio_complete=true;continue;}
        if(result.playback_validation){
            if(result.validation_serial!=playback_validation_serial.load()||result.index!=current())continue;
            validating_playback=false;
            if(playback_verification.joinable()){
                if(!retiring_preparation)retiring_preparation=std::make_unique<PreparationRetirement>(generation_changed);
                retiring_preparation->retire(playback_verification);
            }
            if(result.index>=parts.size()||parts[result.index].audio_fingerprint!=result.audio_fingerprint)continue;
            if(!result.error.empty()){error=result.error;wanted=false;cancel_playback_verification();update_buttons();continue;}
            if(result.recording_changed){recover_audio(result.index);continue;}
            parts[result.index].playback_lease=std::move(result.playback_lease);
            continue;
        }
        if(!result.error.empty()){error=result.error;planning=false;wanted=false;
            try{(void)player.release();}catch(...){}cancel_playback_verification();continue;}
        if(result.planned&&verification_pending()){
            // A transient script without restored feedback must not rekey a
            // bookmark or start filling audio from the top. Let the verified
            // plan restore the real cursor and release this worker's lease.
            planning=true;awaiting_verified_plan=true;generation.request_stop();continue;
        }
        if(result.planned){parts=std::move(result.parts);canonical_plan=std::move(result.canonical);
            // Preparation captures speech, not permission to pass an exercise.
            // Answers can change while the same spoken script is in flight.
            if(!reading_gate::reconcile(parts,regions,[](auto& part)->auto&{return part.region;})){
                signature.clear();changed();continue;
            }
            key=result.key;has_plan=true;planning=false;position={};
            bind_feedback_admission_keys(parts);
            restored_bookmark=false;resume_needs_replay=false;
            const auto preferences=data();
            bind_steps(preferences);
            const auto history=narration::read_history(preferences);
            const auto exact=std::ranges::find(history.entries,key,&narration::Bookmark::key);
            const auto saved=narration::restore(history,key,parts.size());
            const bool exact_bookmark=saved&&(publication_pages.empty()||!exact->semantic_plan||exact->semantic_plan->regions==semantic_proof(parts).regions);
            if(exact_bookmark){
                position=*saved;restored_bookmark=!position.finished;}
            else if(auto mapped=[&]{
                for(auto& prior:result.publication)bind_feedback_admission_keys(prior.parts);
                return narration::publication::resume(history,result.publication,parts,part_owner,same_revision_content,
                    [](const Part& part){return part.region.correct&&part.region.feedback;},
                    [](const Part& part)->const std::string&{return part.feedback_admission_key;});
            }()){
                // Keep the authenticated source slots. Another new page can own
                // the other half of a split. Explicit Play acquires the current
                // bookmark through the normal bounded history.
                position=std::move(*mapped);restored_bookmark=!position.finished;
            }
            else for(const auto& legacy:result.legacy)if(const auto legacy_saved=narration::restore(history,legacy.key,legacy.parts.size())){
                position=*legacy_saved;position.drag_progress.clear();restored_bookmark=!position.finished;
                std::optional<std::size_t> passive_completion_from;
                if(legacy.general_revision){
                    position=revision_position(legacy.parts,*legacy_saved);restored_bookmark=!position.finished;
                }else{
                const auto old_at=static_cast<std::size_t>(legacy_saved->segment);bool found_position=false,preserve_recording=false;
                const auto& old_region=legacy.parts[old_at].region;
                if(old_region.reading_step&&(old_region.key.ends_with("/output")||old_region.key.ends_with("/output-label"))){
                    // Console text was the last spoken field in a normal frame. A
                    // pause there belongs to this frame even if prose follows it.
                    const auto explanation=std::ranges::find_if(parts,[&](const auto& part){
                        return part.region.reading_step==old_region.reading_step&&part.region.key.ends_with("/explanation");
                    });
                    if(explanation!=parts.end()){
                        const bool complete=legacy_saved->finished&&parts.back().region.key==explanation->region.key&&
                            heard_steps(preferences,*old_region.reading_step)==old_region.reading_step->count;
                        position.segment=complete?static_cast<std::int64_t>(parts.size()-1):explanation-parts.begin();
                        position.milliseconds=0;position.finished=complete;position.heard_prefix.reset();
                        found_position=true;
                    }
                }
                if(!found_position&&old_region.reading_step){
                    // An existing state field can acquire a new spoken form.
                    // Keep its exact owner even when several variables changed together.
                    const auto changed_field=std::ranges::find_if(parts,[&](const auto& part){
                        return part.region.reading_step==old_region.reading_step&&part.region.key==old_region.key&&
                            (part.region.math_mode!=old_region.math_mode||part.region.source_text!=old_region.source_text);
                    });
                    if(changed_field!=parts.end()){
                        position.segment=changed_field-parts.begin();position.milliseconds=0;
                        position.finished=false;position.heard_prefix.reset();found_position=true;
                    }
                }
                if(!found_position&&!old_region.retired_successor.empty()){
                    const auto& successor=legacy.parts[old_at].region.retired_successor;
                    const auto active=std::ranges::find_if(parts,[&](const auto& part){return part.region.anchor.starts_with(successor);});
                    if(active!=parts.end()){position.segment=active-parts.begin();position.milliseconds=0;position.finished=false;found_position=true;}
                }
                for(std::size_t previous=found_position?0:old_at+1;previous>0;--previous){const auto& old_part=legacy.parts[previous-1];
                    auto found=std::ranges::find_if(parts,[&](const auto& part){return part_id(part)==part_id(old_part);});
                    if(found==parts.end()&&legacy.previous_context_policy)
                        found=std::ranges::find_if(parts,[&](const auto& part){return same_previous_context_passage(old_part,part);});
                    if(found==parts.end()&&legacy.editorial_formatting)
                        found=std::ranges::find_if(parts,[&](const auto& part){return same_editorial_passage(old_part,part);});
                    if(found==parts.end())continue;
                    const auto mapped=static_cast<std::size_t>(found-parts.begin());found_position=true;
                    if(part_id(*found)!=part_id(old_part))position.heard_prefix.reset();
                    if(previous-1==old_at){position.segment=static_cast<std::int64_t>(mapped);preserve_recording=part_id(*found)==part_id(old_part);}
                    else{position.segment=static_cast<std::int64_t>(std::min(mapped+1,parts.size()-1));position.milliseconds=0;position.finished=false;position.heard_prefix.reset();}
                    break;
                }
                if(!found_position){position.segment=0;position.milliseconds=0;position.finished=false;position.heard_prefix.reset();}
                if(legacy.previous_context_policy)position=narration_legacy::changed_speech_position(position,preserve_recording);
                if(position.finished&&static_cast<std::size_t>(position.segment)+1<parts.size()&&
                    std::ranges::all_of(parts.begin()+position.segment+1,parts.end(),[](const auto& part){return part.region.passive_label;})){
                    passive_completion_from=static_cast<std::size_t>(position.segment)+1;
                    // A previously completed page stays completed when only a
                    // missing spoken UI heading was appended. Keep the stored
                    // terminal position valid on a second restore; do not
                    // invent a recording offset for the newly added label.
                    position.segment=static_cast<std::int64_t>(parts.size()-1);position.milliseconds=0;
                }
                position.heard_through=0;
                for(std::size_t i=0;i<parts.size();++i)if(parts[i].region.feedback&&parts[i].region.correct){
                    const auto old=std::ranges::find_if(legacy.parts,[&](const auto& part){return part_id(part)==part_id(parts[i]);});
                    if(old==legacy.parts.end()||old-legacy.parts.begin()>=legacy_saved->heard_through)break;
                    position.heard_through=static_cast<std::int64_t>(i+1);
                }
                // A changed choice or mathematical card needs new speech.
                // Revisit its new speech only when the old pause reached or
                // passed that exact region. Earlier compatible offsets remain.
                std::optional<std::size_t> revised_boundary;
                for(const auto& region:legacy.revised_regions){
                    if(legacy.bibliography_only){
                        const auto boundary=bibliography_resume::first_changed_segment<Part>(legacy.parts,parts,region,old_at,legacy_saved->finished,
                            [](const Part& before,const Part& after){return bibliography_resume::same_recording_sentence(before,after);});
                        if(boundary&&(!revised_boundary||*boundary<*revised_boundary))revised_boundary=boundary;
                        continue;
                    }
                    const auto before=std::ranges::find_if(legacy.parts,[&](const auto& part){return part.region.key==region;});
                    if(before==legacy.parts.end()||static_cast<std::size_t>(before-legacy.parts.begin())>old_at)continue;
                    if(legacy.positional_page_identity&&legacy.parts[old_at].region.key!=region)continue;
                    const auto after=std::ranges::find_if(parts,[&](const auto& part){return part.region.key==region;});
                    if(after==parts.end())continue;
                    const auto boundary=static_cast<std::size_t>(after-parts.begin());
                    if(!revised_boundary||boundary<*revised_boundary)revised_boundary=boundary;
                }
                if(revised_boundary){
                    position.segment=static_cast<std::int64_t>(*revised_boundary);position.milliseconds=0;position.finished=false;
                    position.heard_through=std::min(position.heard_through,position.segment);position.heard_prefix.reset();
                    restored_bookmark=true;
                }
                if(legacy.positional_page_identity){
                    // A former positional page and a lineage page do not own
                    // the same source-bound recording certificate. Even an
                    // unchanged sentence resumes without a fabricated offset.
                    position.milliseconds=0;position.finished=false;position.heard_prefix.reset();
                    restored_bookmark=true;
                }
                if(legacy.previous_context_policy){
                    // A compatible later pause, finished or not, cannot skip
                    // changed successful feedback earlier in the page. Keep
                    // compatible pauses before it, but revisit its new audio
                    // without inheriting the old recording's listening credit.
                    const auto restored_at=static_cast<std::size_t>(position.segment);
                    for(std::size_t i=0;i<=restored_at&&i<parts.size();++i)if(parts[i].region.feedback&&parts[i].region.correct
                        &&std::ranges::any_of(legacy.parts,[&](const auto& old){return same_previous_context_passage(old,parts[i]);})){
                        position.segment=static_cast<std::int64_t>(i);position.milliseconds=0;position.finished=false;
                        position.heard_through=std::min(position.heard_through,position.segment);position.heard_prefix.reset();break;
                    }
                }
                if(legacy.previous_context_policy)restored_bookmark=!position.finished;
                }
                if(!legacy.revision_proof.empty()){
                    position=revision_prefix_position(legacy.revision_proof,*legacy_saved,position,passive_completion_from);
                    restored_bookmark=!position.finished;
                }
                const auto& prior=legacy.revision_proof.empty()?legacy.parts:legacy.revision_proof;
                if(position.heard_prefix&&position.heard_prefix->recording_binding.empty()&&
                    static_cast<std::size_t>(legacy_saved->segment)<prior.size()&&
                    same_revision_part(prior[static_cast<std::size_t>(legacy_saved->segment)],parts[static_cast<std::size_t>(position.segment)])){
                    // An older application may have issued a plan-bound proof.
                    // Retain its origin until the actual audio can authenticate it, including across a close.
                    position.heard_prefix->recording_binding=legacy.key;
                }
                // Relabel the verified old entry in place. Its recency and the
                // other two page slots are unchanged; no parallel history is kept.
                mutate([&](state::StateData& preferences){auto old=narration::read_history(preferences);
                    if(narration_legacy::rekey_authenticated_bookmark(old,legacy.key,key,position,resume_page_id))
                        attach_semantic_proof(old);narration::write_history(preferences,old);});break;
            }
            if(!previous_part.empty()){
                // An edited answer removes its old feedback from the visible
                // script. Restore the nearest surviving real segment rather
                // than falling through to position zero and replaying a page.
                for(auto candidate=previous_positions.rbegin();candidate!=previous_positions.rend();++candidate){
                    const auto found=std::ranges::find_if(parts,[&](const auto& part){return part_id(part)==candidate->first;});
                    if(found==parts.end())continue;
                    position.segment=found-parts.begin();position.milliseconds=static_cast<std::int64_t>(candidate->second);position.finished=false;
                    if(candidate->first!=previous_part&&!feedback_target&&!step_target)wanted=false;
                    break;
                }
            }
            restore_drag_progress(exact_bookmark&&previous_part.empty());
            previous_drag.clear();
            position.feedback_admissions.insert(position.feedback_admissions.end(),previous_feedback_admissions.begin(),previous_feedback_admissions.end());
            if(feedback_target)for(const auto& part:parts)if(part.region.feedback&&part.region.block_index==*feedback_target)
                std::erase(position.feedback_admissions,part.feedback_admission_key);
            refresh_feedback_admissions();
            if(!previous_key.empty()&&previous_key==key&&!position.drag_progress.empty()){
                // Swapping two equal spoken texts can leave the audio key unchanged.
                mutate([&](state::StateData& preferences){auto old=narration::read_history(preferences);
                    for(auto& entry:old.entries)if(entry.key==key)entry.position=position;
                    attach_semantic_proof(old);narration::write_history(preferences,old);});
            }
            if(!previous_key.empty()&&previous_key!=key){
                position.heard_through=0;for(std::size_t i=0;i<parts.size();++i)if(parts[i].region.feedback&&parts[i].region.correct){if(std::ranges::find(previously_heard,part_id(parts[i]))==previously_heard.end())break;position.heard_through=static_cast<std::int64_t>(i+1);}
                mutate([&](state::StateData& preferences){auto old=narration::read_history(preferences);const auto existing=std::ranges::find(old.entries,key,&narration::Bookmark::key);
                    if(existing!=old.entries.end())std::erase_if(old.entries,[&](const auto& entry){return entry.key==previous_key;});
                    else for(auto& entry:old.entries)if(entry.key==previous_key){entry.key=key;entry.position=position;}
                    if(old.active_key==previous_key)old.active_key=key;attach_semantic_proof(old);narration::write_history(preferences,old);});
            }
            if(previous_priority){if(const auto first=correct_feedback_start(previous_priority->block)){
                auto boundary=*first;
                if(const auto found=std::ranges::find_if(parts,[&](const auto& part){return part_id(part)==previous_priority->part;});found!=parts.end())
                    boundary=static_cast<std::size_t>(found-parts.begin())+(previous_priority->after?1:0);
                answer_priority=AnswerPriority{previous_priority->block,std::max(*first,boundary)};
            }}
            if(!feedback_target&&!answer_priority)restore_answered_priority();
            bool fresh_feedback_selected=false;
            if(feedback_target){const auto found=std::ranges::find_if(parts,[&](const auto& part){return part.region.feedback&&part.region.block_index==*feedback_target;});
                if(found!=parts.end()){
                    fresh_feedback_selected=true;waiting_gate=false;position.drag_progress.clear();
                    position.segment=found-parts.begin();position.milliseconds=0;position.finished=false;
                    position.heard_prefix.reset();restored_bookmark=false;resume_needs_replay=false;
                    // Reuse the recording, never listening credit from an older
                    // submission that happened to generate the same verdict.
                    position.heard_through=std::min(position.heard_through,position.segment);
                    for(const auto& part:parts)if(part.region.feedback&&part.region.block_index==*feedback_target){
                        listened.erase(part_id(part));listened_recordings.erase(part_id(part));}
                    if(found->region.correct&&found->region.solved)answer_priority=AnswerPriority{*feedback_target,static_cast<std::size_t>(position.segment)};
                    else if(answer_priority&&answer_priority->block==*feedback_target)answer_priority.reset();
                }if(!verification_pending())feedback_target.reset();}
            // At a step boundary closing the lesson can leave the bookmark in
            // the preceding frame's plan. A real exact-key pause takes precedence.
            if(reopened_step&&!step_target&&!restored_bookmark&&!position.finished)step_target=reopened_step;
            reopened_step.reset();
            if(step_target&&!fresh_feedback_selected){
                const auto group=std::ranges::find_if(step_groups,[this](const auto& g){
                    return g.step.card_key==step_target->card_key&&g.step.index==step_target->index&&
                           g.step.source_digest==step_target->source_digest;
                });
                if(group!=step_groups.end())select_step_part(group->first);
            }
            step_target.reset();
            constrain_step_bookmark();
            if(!fresh_feedback_selected)constrain_required_exercise_bookmark();
            previous_part.clear();previous_key.clear();previously_heard.clear();previous_positions.clear();previous_feedback_admissions.clear();previous_feedback_departure.reset();previous_priority.reset();finished=position.finished;prioritize(static_cast<std::size_t>(position.segment));
            // A fresh answer invalidates previous hearing even when the reader
            // stays paused and the learner closes before pressing Play.
            if(fresh_feedback_selected&&!verification_pending()){acquire();save(false);}
            else if(wanted&&!finished&&!verification_pending())acquire();
            cursor_ready();
        }else if(result.audio&&result.index<parts.size()){
            auto& part=parts[result.index];const bool replaced=!part.audio_fingerprint.empty()
                &&part.audio_fingerprint!=result.audio_fingerprint;
            if(replaced&&result.index==current()&&player.allocated())release_player();
            if(replaced){listened.erase(part_id(part));listened_recordings.erase(part_id(part));}
            part.audio=std::move(result.audio);part.wav_hash=std::move(result.wav_hash);part.audio_fingerprint=std::move(result.audio_fingerprint);
            if(result.index==current()){align_drag_end();restore_current_prefix(replaced);}
        }
        }paint_progress();update_buttons();}
    std::size_t current()const{return parts.empty()?0:std::min(static_cast<std::size_t>(std::max<std::int64_t>(0,position.segment)),parts.size()-1);}
    std::string current_step_card()const{
        if(!enabled||finished||!error.empty())return {};
        if(has_plan&&!parts.empty()){
            const auto& step=parts[current()].region.reading_step;
            return step?step->card_key:std::string{};
        }
        // A step change replaces the script asynchronously. Its known
        // destination still owns Enter while the new frame is being planned.
        return planning&&step_target&&!feedback_target?step_target->card_key:std::string{};
    }
    static std::int64_t duration_microseconds(const Part& part){
        if(!part.audio||!std::isfinite(part.audio->duration_ms)||part.audio->duration_ms<=0
            ||part.audio->duration_ms>=static_cast<double>(std::numeric_limits<std::int64_t>::max())/1000.)return 0;
        return static_cast<std::int64_t>(std::floor(part.audio->duration_ms*1000.));
    }
    std::optional<narration::HeardPrefix> empty_certificate(std::size_t at)const{
        if(at>=parts.size()||parts[at].audio_fingerprint.empty())return {};
        const auto duration=duration_microseconds(parts[at]);if(duration<=0)return {};
        return narration::HeardPrefix{parts[at].audio_fingerprint,0,duration,std::string(narration::passage_binding)};
    }
    void merge_heard(const Part& part,double start,double end){
        if(!std::isfinite(start)||!std::isfinite(end)||start<0||end<=start)return;
        if(part.audio_fingerprint.empty())return;const auto id=part_id(part);
        auto& recording=listened_recordings[id];if(recording!=part.audio_fingerprint){listened.erase(id);recording=part.audio_fingerprint;}
        auto& ranges=listened[id];ranges.push_back({start,end});std::ranges::sort(ranges);
        std::vector<std::pair<double,double>> merged;
        for(const auto& range:ranges){if(!merged.empty()&&range.first<=merged.back().second+1)
            merged.back().second=std::max(merged.back().second,range.second);else merged.push_back(range);}
        ranges=std::move(merged);
    }
    void restore_current_prefix(bool replaced=false){
        if(parts.empty())return;const auto& part=parts[current()];const auto certificate=empty_certificate(current());
        if(!certificate)return;
        if(position.heard_prefix&&position.heard_prefix->recording_binding!=narration::passage_binding){
            const auto& old_key=position.heard_prefix->recording_binding.empty()?key:position.heard_prefix->recording_binding;
            const auto legacy=legacy_recording_fingerprint(old_key,part,*part.audio,part.wav_hash);
            if(narration::heard_prefix_matches(position,legacy,certificate->duration_microseconds))
                position.heard_prefix->fingerprint=certificate->fingerprint;
        }
        if(position.heard_prefix&&!narration::heard_prefix_matches(position,certificate->fingerprint,certificate->duration_microseconds)){
            // The PCM, voice, full source and semantic descriptor must verify
            // under the recorded owner before a moved passage adopts its proof.
            for(const auto& route:publication_pages){
                const auto previous=narration::publication::prior_owner(route,part_owner(part));
                if(!previous||*previous==part_owner(part))continue;
                auto origin=part;origin.region.anchor=*previous;
                const auto& binding=position.heard_prefix->recording_binding;
                const auto fingerprint=binding==narration::passage_binding
                    ?recording_fingerprint(recording_scope,origin,*part.audio,part.wav_hash)
                    :legacy_recording_fingerprint(binding.empty()?key:binding,origin,*part.audio,part.wav_hash);
                if(narration::heard_prefix_matches(position,fingerprint,certificate->duration_microseconds)){
                    position.heard_prefix->fingerprint=certificate->fingerprint;break;
                }
            }
        }
        if(narration::heard_prefix_matches(position,certificate->fingerprint,certificate->duration_microseconds)){
            position.heard_prefix->recording_binding=narration::passage_binding;
            if(position.heard_prefix->microseconds>0)
                merge_heard(part,0,position.heard_prefix->microseconds/1000.);
            resume_needs_replay=false;
        }else if((restored_bookmark||replaced)&&part.region.feedback&&part.region.correct&&part.region.solved){
            // Keep the paused offset untouched. Only explicit Play can recover
            // an old/mismatched certificate by replaying missing explanation.
            resume_needs_replay=true;
        }else position.heard_prefix=certificate;
    }
    void bind_preview_certificate(){
        const auto certificate=empty_certificate(current());if(!certificate){position.heard_prefix.reset();return;}
        if(!narration::heard_prefix_matches(position,certificate->fingerprint,certificate->duration_microseconds))
            position.heard_prefix=certificate;
    }
    void recover_explicit_resume(){
        if(!explicit_resume_requested||parts.empty())return;
        if(!parts[current()].audio||!parts[current()].playback_lease)return;
        explicit_resume_requested=false;
        const auto& preview=parts[current()];const auto certificate=empty_certificate(current());
        // Old versions stored honest heard-prefix evidence and a separately
        // sought visual offset, but lost the permission to continue that
        // preview after another answer. Only explicit Play of the same actual
        // verified recording admits that current, already-correct sentence.
        // Missing/mismatched certificates and mere rounded clock offsets do
        // not authorize any other passage or manufacture listening credit.
        if(certificate&&preview.region.feedback&&preview.region.correct&&preview.region.solved&&
            narration::has_forward_preview_gap(position,certificate->fingerprint,certificate->duration_microseconds)){admit_feedback(current());save(false);}
        if(!resume_needs_replay)return;
        const auto& part=parts[current()];const auto first=correct_feedback_start(part.region.block_index);
        if(first){const auto missing=std::max(*first,static_cast<std::size_t>(std::max<std::int64_t>(0,position.heard_through)));
            if(missing<=current()&&missing<parts.size()&&parts[missing].region.block_index==part.region.block_index
                &&parts[missing].region.feedback&&parts[missing].region.correct){
                if(missing!=current())parts[current()].playback_lease.reset();
                position.segment=static_cast<std::int64_t>(missing);position.milliseconds=0;position.finished=false;
                position.heard_prefix.reset();bind_preview_certificate();prioritize(missing);save(false);
            }
        }
        restored_bookmark=false;resume_needs_replay=false;
    }
    bool constrain_required_exercise_bookmark(){
        // Until the saved mathematical verdict has been checked, the visible
        // script intentionally omits its feedback. Do not migrate a real saved
        // pause to that temporary partial script or turn Play into a user pause.
        if(verification_pending())return false;
        if(const auto first=reading_gate::exercise_rewind_target(parts,current(),position.finished,
                [](const auto& part)->const auto&{return part.region;})){
                // A new prerequisite can leave the exact same spoken script
                // and recording key. Its old finished/late bookmark is still
                // historical data, never permission to skip a pending puzzle.
                // Adjust only this in-memory position; opening the lesson must
                // not rewrite the student's three saved page slots.
                release_player();
                position.segment=static_cast<std::int64_t>(*first);position.milliseconds=0;position.finished=false;finished=false;
                position.heard_through=std::min(position.heard_through,position.segment);
                position.heard_prefix.reset();restored_bookmark=false;resume_needs_replay=false;
                position.drag_progress.clear();
                answer_priority.reset();wanted=false;waiting_gate=false;prioritize(*first);return true;
        }
        return false;
    }
    std::optional<std::size_t> correct_feedback_start(std::size_t block)const{
        for(std::size_t i=0;i<parts.size();++i)if(parts[i].region.block_index==block&&parts[i].region.feedback&&parts[i].region.correct&&parts[i].region.solved)return i;
        return {};
    }
    std::optional<reading_gate::PrefixBlocker> prefix_blocker(std::size_t destination,bool manual_forward=false,
            std::optional<std::size_t> playback_at={})const{
        const auto feedback_priority=answer_priority
            ?std::optional{reading_gate::FeedbackPriority{answer_priority->block,answer_priority->allowed_through}}
            :std::optional<reading_gate::FeedbackPriority>{};
        return reading_gate::prefix_blocker(parts,destination,position.heard_through,feedback_priority,manual_forward,
            [](const auto& part)->const auto&{return part.region;},[](const auto& part){return part.feedback_admitted;},playback_at);
    }
    bool can_enter(std::size_t destination,bool manual_forward=false){
        return destination<=current()||
            (!pending_step_before(destination)&&!prefix_blocker(destination,manual_forward,current()));
    }
    void restore_answered_priority(){
        const auto at=current();if(!prefix_blocker(at))return;
        std::optional<AnswerPriority> restored;
        for(std::size_t i=0;i<=at&&i<parts.size();++i){const auto& part=parts[i];
            if(part.region.feedback&&part.region.correct&&part.region.solved)restored=AnswerPriority{part.region.block_index,at};
            const bool last=i+1>=parts.size()||parts[i+1].region.block_index!=part.region.block_index;
            if(restored&&last&&part.region.is_exercise&&!part.region.solved&&i<at)restored.reset();
        }
        answer_priority=restored;
    }
    void play_current(){if(!wanted||!has_plan||finished||parts.empty()||player.allocated()||preparation_suspended)return;
        if(verification_pending())return;
        // A fresh answer may jump to its own feedback. Seeking back from that
        // feedback must not start prose located past another pending puzzle.
        if(!parts[current()].region.feedback&&constrain_required_exercise_bookmark()){
            paint_progress();update_buttons();return;
        }
        constrain_step_bookmark();
        auto at=current();prioritize(at);if(!parts[at].audio)return;
        // Resume from the exact end of a terminal recording left by an old
        // blocked bookmark or an explicit seek. Do not open a decoder at EOF,
        // which may never deliver another MediaEnded. This is navigation only:
        // no heard interval is invented for the skipped audio.
        if(!parts[at].region.drag_group.empty()&&static_cast<double>(position.milliseconds)+1>=parts[at].audio->duration_ms){
            advance_after_part(at);return;
        }
        const auto terminal=std::ranges::find(step_groups,at,&StepGroup::last);
        if(terminal!=step_groups.end()&&terminal->step.index+1==terminal->step.count&&
                static_cast<double>(position.milliseconds)+1>=parts[at].audio->duration_ms){
            advance_after_part(at);
            return;
        }
        if(!parts[at].playback_lease){validate_for_playback(at);return;}
        recover_explicit_resume();at=current();prioritize(at);if(!parts[at].audio)return;
        if(!parts[at].playback_lease){validate_for_playback(at);return;}
        last_played_offset=static_cast<double>(position.milliseconds);player.play(parts[at].audio->wav,last_played_offset,rate);update_buttons();}
    void heard_until(double end){if(parts.empty()||!std::isfinite(end)||end<last_played_offset)return;
        const auto& part=parts[current()];if(!part.audio)return;
        end=std::clamp(end,0.,part.audio->duration_ms);merge_heard(part,last_played_offset,end);last_played_offset=end;
        if(auto certificate=empty_certificate(current())){
            const auto known=listened.find(part_id(part));
            const auto recording=listened_recordings.find(part_id(part));
            if(known!=listened.end()&&recording!=listened_recordings.end()&&recording->second==part.audio_fingerprint
                &&!known->second.empty()&&known->second.front().first<=1)
                certificate->microseconds=std::min(certificate->duration_microseconds,
                    static_cast<std::int64_t>(std::floor(known->second.front().second*1000.)));
            position.heard_prefix=std::move(certificate);
        }
        restored_bookmark=false;
    }
    bool part_fully_heard(std::size_t at)const{const auto id=part_id(parts[at]);const auto found=listened.find(id);
        const auto recording=listened_recordings.find(id);
        return found!=listened.end()&&!found->second.empty()&&recording!=listened_recordings.end()&&recording->second==parts[at].audio_fingerprint
        &&parts[at].audio&&found->second.front().first<=1&&found->second.front().second+1>=parts[at].audio->duration_ms;}
    void credit_heard_feedback(){
        // This persisted boundary means every preceding correct-feedback part
        // has really played. A later heard part cannot cover an earlier seek.
        auto through=static_cast<std::size_t>(std::max<std::int64_t>(0,position.heard_through));
        while(through<parts.size()){
            if(parts[through].region.feedback&&parts[through].region.correct&&!part_fully_heard(through))break;
            ++through;
        }
        position.heard_through=static_cast<std::int64_t>(through);
    }
    bool finish_step(std::size_t at) {
        const auto found=std::ranges::find(step_groups,at,&StepGroup::last);
        if(found==step_groups.end())return false;
        const auto& step=found->step;
        const bool last=step.index+1==step.count;
        if(step.index>=found->heard){
            // Real receipts remain exact. A seek or a previously interrupted
            // sentence cannot create listening credit, nor should it reorder
            // the learner's playback or force a repeat.
            bool heard=true;
            for(auto i=found->first;i<=at;++i)if(!part_fully_heard(i)){heard=false;break;}
            if(heard||last){
                std::size_t saved=found->heard;
                mutate([&](state::StateData& prefs){
                    if(heard)saved=record_heard_step(prefs,step);
                    if(last){
                        prefs.preferences["lesson_narration_steps"][step.card_key+"/"+step.source_digest+"/departed-final"]=true;
                        remember_completed_frame(prefs,step);
                    }
                });
                found->heard=saved;
            }
        }
        if(last){
            // The end of the final visible frame is the only terminal
            // navigation event. Continue into the ordinary page script even
            // with historical gaps, and never move the simulation backwards.
            found->departed=true;
            step_prompt.clear();
            return false;
        }
        if(found->heard==step.count)return false;
        wanted=false;
        step_prompt=tr("Pulsa Siguiente","Press Next","Appuyez sur Suivant")+" · "+tr("Paso ","Step ","Étape ")+
            std::to_string(step.index+2)+tr(" de "," of "," sur ")+std::to_string(step.count);
        save(false);return true;
    }
    void advance_after_part(std::size_t at){
            credit_heard_feedback();
            // Once a real feedback sentence finishes, retain its navigation
            // admission even when an earlier manual preview leaves a genuine
            // hole in the independent contiguous listening boundary.
            if(parts[at].region.feedback&&parts[at].region.correct&&part_fully_heard(at))admit_feedback(at);
            if(parts[at].region.reading_step||completed_feedback(at))admit_earlier_solved_feedback(at);
            if(answer_priority&&parts[at].region.feedback&&parts[at].region.correct)
                answer_priority->allowed_through=std::max(answer_priority->allowed_through,at+1);
            const bool wrong=parts[at].region.feedback&&!parts[at].region.correct;
            const bool end_of_wrong=wrong&&(at+1==parts.size()||!parts[at+1].region.feedback||parts[at+1].region.block_index!=parts[at].region.block_index);
            if(finish_step(at)){paint_progress();update_buttons();return;}
            const auto next=next_after_drag(at);
            if(!position.drag_progress.empty()&&position.drag_progress.find('0')==std::string::npos&&next!=at+1){
                position.segment=static_cast<std::int64_t>(next-1);
                position.milliseconds=0;position.heard_prefix.reset();align_drag_end();
            }
            if(end_of_wrong){wanted=false;waiting_gate=false;save();}
            else if(const auto blocked=wrong?std::optional<reading_gate::PrefixBlocker>{}:prefix_blocker(next,false,current());blocked){
                if(blocked->reason==reading_gate::BlockerReason::answer&&blocked->block==parts[at].region.block_index){
                    // Its prompt and every option have already played. Wait
                    // only at the end of this actual unanswered activity.
                    wanted=false;waiting_gate=true;save();
                }else{
                    // A later fresh answer may interrupt an earlier gate to
                    // hear its own feedback. Afterwards return to the genuine
                    // pending prompt/guide, instead of asking for an answer
                    // while the displayed activity is already solved.
                    position=narration::seek(position,static_cast<std::int64_t>(blocked->index),0);
                    position.heard_prefix.reset();finished=false;waiting_gate=false;resume_needs_replay=false;restored_bookmark=false;
                    bind_preview_certificate();prioritize(blocked->index);save(false);play_current();
                }
            }
            else if(next==parts.size()){finished=true;wanted=false;save(true);}
            else{if(position.drag_progress.find('0')==std::string::npos)position.drag_progress.clear();
                position.segment=static_cast<std::int64_t>(next);position.milliseconds=0;position.heard_prefix.reset();
                bind_preview_certificate();save();play_current();}
            paint_progress();update_buttons();
    }

    void tick(){receive();if(!has_plan||!enabled)return;
        if(verification_pending()){if(player.allocated())release_player();update_buttons();return;}
        if(wanted&&!finished&&owner.empty())acquire();
        play_current();player.tick();if(player.ready()){
            const auto actual=player.position();heard_until(actual);position.milliseconds=static_cast<std::int64_t>(std::llround(actual));paint_progress();
            if(GetTickCount64()-checkpoint_at>1200){save();checkpoint_at=GetTickCount64();}}
        if(wanted&&player.ended()){
            const auto at=current();heard_until(parts[at].audio->duration_ms);position.milliseconds=static_cast<std::int64_t>(std::llround(parts[at].audio->duration_ms));(void)player.release();parts[at].playback_lease.reset();
            advance_after_part(at);
        }}
    void shade_region(const LessonReadingRegion& region,std::size_t heard){
        const bool step_variable=region.reading_step.has_value()&&!region.spoken_ranges.empty();
        auto shade=std::make_unique<ReadingShade>(region.target,region.source_text,region.spoken_ranges,
            region.column_prefix_length,step_variable);
        shade->read_through(heard);
        shades[region.key]=std::move(shade);
        shaded_ends[region.key]=heard;
    }
    void refresh_table(HWND table){
        for(const auto& region:regions){
            if(!region.column_prefix_length||!IsChild(table,region.target))continue;
            // The renderer has already supplied fresh original colors, even
            // when a DPI change rewrote exactly the same visible characters.
            if(const auto old=shades.find(region.key);old!=shades.end()){
                old->second->discard();
                shades.erase(old);
            }
            if(enabled)shade_region(region,shaded_ends[region.key]);
        }
    }
    void paint_progress(){if(!enabled||!has_plan)return;std::map<std::string,std::size_t> ends;for(const auto& region:regions)ends[region.key]=0;
        if(has_plan&&!parts.empty()){
            const auto at=current();
            // A segment can end before silent punctuation such as a closing
            // parenthesis or pipe. Fully heard regions restore their whole
            // original source, without changing historical sentence bounds.
            const auto region_end=[&](std::size_t i){
                return i+1==parts.size()||parts[i+1].region.key!=parts[i].region.key;
            };
            const auto complete_extent=[&](const Part& part){
                const auto shade=shades.find(part.region.key);
                return shade==shades.end()?part.sentence.end:shade->second->length();
            };
            const auto run=position.drag_progress.empty()?std::optional<DragRun>{}:drag_run(at);
            for(std::size_t i=0;i<(run?run->end:at);++i){
                if(run&&i>=run->first&&position.drag_progress[i-run->first]!='1')continue;
                const auto& previous=parts[i];
                const auto end=region_end(i)?complete_extent(previous):previous.sentence.end;
                ends[previous.region.key]=std::max(ends[previous.region.key],end);
            }
            const auto& part=parts[at];auto end=part.sentence.start;
            if(part.audio){const auto offset=static_cast<double>(position.milliseconds);
                for(const auto& timing:part.audio->timings)if(timing.start_ms<=offset)end=std::max(end,part.sentence.start+timing.end);
                if(finished||offset+1>=part.audio->duration_ms)
                    end=region_end(at)?complete_extent(part):part.sentence.end;}
            else if(position.milliseconds>0&&shaded_part==part_id(part)&&shaded_offset==position.milliseconds)
                if(const auto old=shaded_ends.find(part.region.key);old!=shaded_ends.end())
                end=std::max(end,std::min(old->second,part.sentence.end));
            ends[part.region.key]=std::max(ends[part.region.key],end);
            shaded_part=part_id(part);shaded_offset=position.milliseconds;
        }
        for(auto& [id,shade]:shades){shade->read_through(ends[id]);shaded_ends[id]=ends[id];}}
    void toggle(){if(!enabled)return;if(!step_prompt.empty()){manually_paused=false;update_buttons();return;}if(wanted){pause();return;}if(finished){update_buttons();return;}
        if(!error.empty()){signature.clear();changed();if(!error.empty())return;}wanted=true;manually_paused=false;waiting_gate=false;
        explicit_resume_requested=true;if(has_plan&&!verification_pending()){acquire();play_current();}update_buttons();}
    void seek(int seconds){if(!has_plan||parts.empty())return;
        if(!step_prompt.empty()&&seconds>=0)return;
        step_prompt.clear();
        const bool resume=wanted;release_player();
        const auto before=current();const auto before_offset=position.milliseconds;
        if(seconds>0&&parts[before].region.reading_step)admit_earlier_solved_feedback(before);
        auto at=current();double offset=static_cast<double>(position.milliseconds)+seconds*1000.;
        auto last=parts.size()-1;
        const bool guide=parts[at].region.feedback&&!parts[at].region.correct;
        if(guide){
            const auto block=parts[at].region.block_index;last=at;
            while(last+1<parts.size()&&parts[last+1].region.feedback&&parts[last+1].region.block_index==block)++last;
        }
        while(offset<0&&at>0){--at;if(!parts[at].audio){offset=0;break;}offset+=parts[at].audio->duration_ms;}
        while(at<parts.size()&&parts[at].audio&&offset>=parts[at].audio->duration_ms){if(at==last){offset=parts[at].audio->duration_ms;break;}
            if(!guide&&!can_enter(at+1,true)){offset=std::min(offset,parts[at].audio->duration_ms);break;}offset-=parts[at].audio->duration_ms;++at;}
        if(answer_priority&&seconds>0)answer_priority->allowed_through=std::max(answer_priority->allowed_through,at);
        const auto drag=seek_drag_progress(before,at,seconds);
        position=narration::seek(position,static_cast<std::int64_t>(at),static_cast<std::int64_t>(std::max(0.,offset)));finished=false;prioritize(at);wanted=resume;waiting_gate=false;
        position.drag_progress=drag;
        if(seconds>0)for(auto index=before;index<=at;++index)
            if(index<at||index>before||position.milliseconds>before_offset)admit_feedback(index);
        // Explicit preview cancels legacy recovery. A zero certificate records
        // known identity, never a prefix inferred from the new visual offset.
        restored_bookmark=false;resume_needs_replay=false;explicit_resume_requested=false;bind_preview_certificate();
        if(!parts[current()].region.feedback)constrain_required_exercise_bookmark();
        if(owner.empty())acquire();save();paint_progress();play_current();update_buttons();}
    void restart(){if(!has_plan)return;step_prompt.clear();step_target.reset();release_player();listened.clear();listened_recordings.clear();answer_priority.reset();previous_priority.reset();previous_feedback_departure.reset();position={};refresh_feedback_admissions();
        restored_bookmark=false;resume_needs_replay=false;explicit_resume_requested=false;bind_preview_certificate();
        finished=false;wanted=true;manually_paused=false;waiting_gate=false;acquire();save();paint_progress();play_current();update_buttons();}
    void feedback(std::size_t block,bool correct){
        const bool resume=!manually_paused&&!finished;
        admit_explicit_feedback_departure(block,correct);
        // An incorrect guide interrupts the original permission; it does not
        // revoke a different, previously answered block's valid priority.
        if(!correct){if(answer_priority&&answer_priority->block==block)answer_priority.reset();
            if(previous_priority&&previous_priority->block==block)previous_priority.reset();}
        feedback_target=block;wanted=resume;finished=false;signature.clear();changed();}
    void settings_changed(){const auto old_language=language,old_voice=voice,old_engine=engine;const auto old_enabled=enabled;configure();
        if(!enabled){pause();cancel_generation();for(auto& [id,shade]:shades)shade->restore();}
        else if(language!=old_language||voice!=old_voice||engine!=old_engine||!old_enabled){pause();cancel_generation();has_plan=false;parts.clear();previous_drag.clear();previous_key.clear();previous_part.clear();previously_heard.clear();previous_feedback_admissions.clear();previous_feedback_departure.reset();answer_priority.reset();previous_priority.reset();listened.clear();listened_recordings.clear();signature.clear();changed();}
        else if(player.allocated())player.set_rate(rate);update_buttons();}
    void change_playback_rate(double value){
        value=narration::clamp_playback_rate(value);if(rate==value)return;
        rate=value;mutate([&](state::StateData& preferences){preferences.preferences["lesson_narration_settings"]["rate"]=rate;});
        if(player.allocated())player.set_rate(rate);update_buttons();
    }
    void step_playback_rate(bool faster){
        const auto& values=narration::playback_rates;
        if(faster){const auto next=std::upper_bound(values.begin(),values.end(),rate);change_playback_rate(next==values.end()?values.front():*next);}
        else{const auto next=std::lower_bound(values.begin(),values.end(),rate);change_playback_rate(next==values.begin()?values.back():*std::prev(next));}
    }
    bool dispatch_shortcut(const MSG& message){
        const bool speed_key=message.wParam==VK_F9||message.wParam==VK_F10;
        const bool arrow_key=message.wParam==VK_LEFT||message.wParam==VK_UP||message.wParam==VK_DOWN||message.wParam==VK_RIGHT;
        const bool down=message.message==WM_KEYDOWN||message.message==WM_SYSKEYDOWN;
        const bool up=message.message==WM_KEYUP||message.message==WM_SYSKEYUP;
        if(speed_key){if(!down&&!up)return false;}
        // With no focused child, USER sends function keys to the active root
        // as WM_SYSKEYDOWN even without Alt. The modifier/context guards below
        // still reserve actual Alt combinations for their normal system action.
        else if(!down)return false;
        std::size_t index=0;switch(message.wParam){
        case VK_F1:index=4;break;case VK_F2:index=6;break;
        case VK_F5:case VK_LEFT:index=0;break;case VK_F6:case VK_UP:index=1;break;
        case VK_F7:case VK_DOWN:index=2;break;case VK_F8:case VK_RIGHT:index=3;break;
        case VK_F9:case VK_F10:index=5;break;
        default:return false;
        }
        for(const auto modifier:{VK_SHIFT,VK_CONTROL,VK_MENU,VK_LWIN,VK_RWIN})
            if(GetKeyState(modifier)&0x8000)return false;
        if((message.message==WM_SYSKEYDOWN||message.message==WM_SYSKEYUP)&&(message.lParam&(1LL<<29)))return false;
        const auto root=GetAncestor(view,GA_ROOT);
        if(!enabled||!visible||!IsWindowVisible(view)||!IsWindowVisible(window)||
            !IsWindowEnabled(root)||!IsWindowEnabled(view)||!IsWindowEnabled(window)||
            !message.hwnd||(message.hwnd!=root&&message.hwnd!=view&&!IsChild(view,message.hwnd)))return false;
        // Lesson prose is also RichEdit, but it is not an answer/code editor.
        // Only unselected live narration targets may yield their arrow keys;
        // native inputs, source viewers and interactive controls retain them.
        if(arrow_key){
            const auto reading_text=[&](HWND target){return std::ranges::any_of(regions,
                [target](const auto& region){return region.target==target;});};
            if(reader_shortcuts::owns_arrow_keys(GetFocus(),view,window,message,reading_text)||
                reader_shortcuts::owns_arrow_keys(message.hwnd,view,window,message,reading_text))return false;
        }
        if(speed_key){
            // F10's unmodified system-key release must not reach USER's menu
            // activation. Clicks and repeated keys share the same speed cycle.
            if(down&&IsWindowEnabled(buttons[5]))step_playback_rate(message.wParam==VK_F10);
            return true;
        }
        // Bit 30 distinguishes autorepeat from a new press. Consume repeats so
        // F1 cannot alternate play/pause or fall through to native Help handling.
        if(!(message.lParam&(1LL<<30))&&IsWindowEnabled(buttons[index]))
            SendMessageW(buttons[index],BM_CLICK,0,0);
        return true;
    }
    static LRESULT CALLBACK button_proc(HWND button,UINT message,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR context){
        auto& self=*reinterpret_cast<Impl*>(context);
        if(message==BM_CLICK){
            // The floating bar owns mouse capture, so the BUTTON never receives
            // the native pressed state used by BM_CLICK's simulated DOWN/UP.
            // Deliver its one normal activation without re-entering that stream.
            if(IsWindowEnabled(button)&&IsWindowEnabled(self.window))
                SendMessageW(self.window,WM_COMMAND,MAKEWPARAM(GetDlgCtrlID(button),BN_CLICKED),reinterpret_cast<LPARAM>(button));
            return 0;
        }
        if(message==WM_LBUTTONDOWN){POINT point{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};MapWindowPoints(button,self.window,&point,1);
            SendMessageW(self.window,message,wp,MAKELPARAM(point.x,point.y));self.pressed_button=button;return 0;}
        if(message==WM_NCDESTROY)RemoveWindowSubclass(button,button_proc,1);
        return DefSubclassProc(button,message,wp,lp);
    }
    static LRESULT CALLBACK proc(HWND window,UINT message,WPARAM wp,LPARAM lp){auto* self=reinterpret_cast<Impl*>(GetWindowLongPtrW(window,GWLP_USERDATA));
        if(message==WM_NCCREATE){self=static_cast<Impl*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));self->window=window;}
        if(!self)return DefWindowProcW(window,message,wp,lp);LRESULT themed{};if(reader_theme::control_color(message,wp,lp,themed))return themed;
        try{switch(message){
        case WM_SIZE:case WM_DPICHANGED_AFTERPARENT:self->layout();return 0;
        case layout_message:if(lp)self->place(*reinterpret_cast<const RECT*>(lp));return 0;
        case content_reload_message:self->prepare_content_reload();return 0;
        case table_formatted_message:self->refresh_table(reinterpret_cast<HWND>(lp));return 0;
        case current_step_card_message:
            if(lp)*reinterpret_cast<std::string*>(lp)=self->current_step_card();
            return 0;
        case WM_TIMER:if(wp==tick_timer)self->tick();return 0;
        case WM_ERASEBKGND:return 1;
        case WM_PAINT:self->paint();return 0;
        case WM_COMMAND:if(HIWORD(wp)==BN_CLICKED){const auto id=LOWORD(wp)-button_base;switch(id){case 0:self->seek(-3);break;case 1:self->seek(-5);break;case 2:self->seek(5);break;case 3:self->seek(3);break;case 4:self->toggle();break;
            case 5:self->step_playback_rate(true);break;
            case 6:self->restart();break;default:break;}return 0;}break;
        case WM_DRAWITEM:{const auto& item=*reinterpret_cast<DRAWITEMSTRUCT*>(lp);const auto index=static_cast<std::size_t>(item.CtlID-button_base);if(index>=self->buttons.size())return FALSE;
            auto bounds=item.rcItem;const auto palette=reader_theme::palette(window);FillRect(item.hDC,&bounds,reader_theme::brush(reader_theme::Surface::card));InflateRect(&bounds,-self->px(11),-self->px(11));
            static constexpr Icon icons[]{Icon::rewind3,Icon::rewind5,Icon::forward5,Icon::forward3,Icon::speaker,Icon::play,Icon::reset};
            if(index==5){const auto previous=SelectObject(item.hDC,self->font);SetBkMode(item.hDC,TRANSPARENT);SetTextColor(item.hDC,reader_theme::accent_ink(window,palette.card));wchar_t caption[32]{};std::swprintf(caption,std::size(caption),L"%gX",self->rate);auto caption_bounds=item.rcItem;DrawTextW(item.hDC,caption,-1,&caption_bounds,DT_SINGLELINE|DT_CENTER|DT_VCENTER);SelectObject(item.hDC,previous);}
            else draw_icon(item.hDC,bounds,icons[index],index==4?(self->wanted?palette.accent:RGB(255,255,255)):index==6?RGB(170,174,183):RGB(255,255,255));
            if(item.itemState&ODS_FOCUS)reader_theme::paint_keyboard_focus(item.hwndItem,item.hDC,item.rcItem,palette.muted);return TRUE;}
        case WM_LBUTTONDOWN:{self->drag_start={GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};ClientToScreen(window,&self->drag_start);RECT rect{};GetWindowRect(window,&rect);self->bar_start={rect.left,rect.top};ScreenToClient(self->view,&self->bar_start);self->drag_at=GetTickCount64();self->dragging=true;self->drag_moved=false;self->drag_rejected=false;self->drag_requires_hold=promoted_pointer_mouse();self->pressed_button=nullptr;SetCapture(window);return 0;}
        case WM_MOUSEMOVE:if(self->dragging&&(wp&MK_LBUTTON)){
            if(self->drag_rejected)return 0;
            if(promoted_pointer_mouse()!=self->drag_requires_hold){self->drag_rejected=true;return 0;}
            POINT point{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};ClientToScreen(window,&point);
            if(!self->drag_moved&&std::max(std::abs(point.x-self->drag_start.x),std::abs(point.y-self->drag_start.y))<self->px(6))return 0;
            if(self->drag_requires_hold&&GetTickCount64()-self->drag_at<90){self->drag_rejected=true;return 0;}
            self->drag_moved=true;RECT bar{};GetWindowRect(window,&bar);const auto x=self->bar_start.x+point.x-self->drag_start.x,y=self->bar_start.y+point.y-self->drag_start.y;
            const auto& area=self->floating_bounds;
            self->floating_position={std::clamp<LONG>(x,area.left,std::max<LONG>(area.left,area.right-(bar.right-bar.left))),std::clamp<LONG>(y,area.top,std::max<LONG>(area.top,area.bottom-(bar.bottom-bar.top)))};self->positioned=true;
            SetWindowPos(window,HWND_TOP,self->floating_position.x,self->floating_position.y,0,0,SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOCOPYBITS);}return 0;
        case WM_LBUTTONUP:{const auto button=self->pressed_button;const bool click=self->dragging&&!self->drag_moved&&!self->drag_rejected&&button;self->dragging=false;self->pressed_button=nullptr;if(GetCapture()==window)ReleaseCapture();
            if(click){POINT point{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};ClientToScreen(window,&point);RECT bounds{};GetWindowRect(button,&bounds);if(PtInRect(&bounds,point))SendMessageW(button,BM_CLICK,0,0);}return 0;}
        case WM_CANCELMODE:case WM_CAPTURECHANGED:self->dragging=false;self->pressed_button=nullptr;if(GetCapture()==window)ReleaseCapture();return 0;
        case WM_NCDESTROY:KillTimer(window,tick_timer);self->window=nullptr;SetWindowLongPtrW(window,GWLP_USERDATA,0);break;
        default:break;}}
        catch(const std::exception& failure){self->error=failure.what();self->wanted=false;try{(void)self->player.release();}catch(...){}
            self->cancel_playback_verification();self->update_buttons();}
        return DefWindowProcW(window,message,wp,lp);
    }
};
void layout_lesson_reader_bar(HWND bar,const RECT& available){if(IsWindow(bar))SendMessageW(bar,layout_message,0,reinterpret_cast<LPARAM>(&available));}
void prepare_lesson_reader_content_reload(HWND bar){if(IsWindow(bar))SendMessageW(bar,content_reload_message,0,0);}
void refresh_lesson_reader_table(HWND bar,HWND table){if(IsWindow(bar))SendMessageW(bar,table_formatted_message,0,reinterpret_cast<LPARAM>(table));}
std::string current_lesson_reader_step_card(HWND bar){
    std::string key;
    if(IsWindow(bar))SendMessageW(bar,current_step_card_message,0,reinterpret_cast<LPARAM>(&key));
    return key;
}
LessonReader::LessonReader(HWND view,const WindowsEnvironment& env,std::shared_ptr<windows::NarrationWorker> worker,std::function<void()> settings):impl_(std::make_unique<Impl>(view,env,std::move(worker),std::move(settings))){
    // Apply before initialization, including readers created by other QA
    // executables or recreated on reopen. Never set gain for a real profile.
    if(env.options.qa_instance)impl_->player.set_volume(windows::qa_narration_gain);
    impl_->initialize();
}
LessonReader::~LessonReader()=default;
void LessonReader::content_changed(){impl_->changed();}
void LessonReader::feedback(std::size_t block,bool correct){impl_->feedback(block,correct);}
void LessonReader::toggle(){impl_->toggle();}
void LessonReader::pause(){impl_->pause();}
void LessonReader::set_qa_playback_muted(bool muted){impl_->player.set_muted(muted);}
void LessonReader::set_qa_playback_volume(double volume){impl_->player.set_volume(volume);}
void LessonReader::set_controls_visible(bool show){impl_->set_controls_visible(show);}
void LessonReader::toggle_controls(){impl_->set_controls_visible(!impl_->visible);}
bool LessonReader::controls_visible()const{return impl_->enabled&&impl_->visible;}
void LessonReader::settings_changed(){impl_->settings_changed();}
void LessonReader::suspend_preparation(bool suspended){impl_->suspend_preparation(suspended);}
void LessonReader::seek_seconds(int seconds){impl_->seek(seconds);}
void LessonReader::restart(){impl_->restart();}
bool LessonReader::dispatch_shortcut(const MSG& message){return impl_->dispatch_shortcut(message);}
HWND LessonReader::bar()const{return impl_->window;}
LessonReaderSnapshot LessonReader::snapshot()const{
    const auto& self=*impl_;LessonReaderSnapshot value;
    value.playing=self.wanted&&self.player.ready();value.allocated=self.player.allocated();value.planned=self.has_plan;
    value.preparing=self.planning||self.validating_playback;value.finished=self.finished;value.waiting_gate=self.waiting_gate||!self.step_prompt.empty();value.status_text=self.status_text;value.index=self.current();
    value.preparation_suspended=self.preparation_suspended;
    value.waiting_verification=self.verification_pending();
    value.offset=self.player.allocated()?static_cast<std::int64_t>(std::llround(self.player.position())):self.position.milliseconds;
    value.rate=self.rate;value.playback_rate=self.player.ready()?self.player.playback_rate():0;
    value.heard_through=self.position.heard_through;value.error=self.error;value.key=self.key;
    if(self.canonical_plan)value.page_audio_revision=self.canonical_plan->revision;
    value.page_audio_complete=self.page_audio_complete;
    value.foreground_synthesis_threads=self.foreground_synthesis_threads;
    for(std::size_t index=0;index<self.parts.size();++index){const auto& part=self.parts[index];LessonReaderSegmentSnapshot segment;
        segment.region=part.region.key;segment.source=part.sentence.text;segment.spoken=part.sentence.spoken;segment.target=part.region.target;
        segment.block=part.region.block_index;segment.start=part.sentence.start;segment.end=part.sentence.end;
        segment.feedback=part.region.feedback;segment.correct=part.region.correct;segment.available=part.audio.has_value();
        segment.feedback_fully_played=part.region.feedback&&self.part_fully_heard(index);
        if(part.audio){segment.duration_ms=part.audio->duration_ms;segment.timings=part.audio->timings;segment.recording=part.audio->wav;}
        value.segments.push_back(std::move(segment));
    }
    return value;
}
}
