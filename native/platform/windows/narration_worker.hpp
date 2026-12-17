#pragma once
#include "platform/windows/narration_cpu_policy.hpp"
#include "core/text_semantics.hpp"
#include <filesystem>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <stop_token>
#include <stdexcept>
#include <string>
#include <vector>

namespace lgaed::windows {
class NarrationPreempted:public std::runtime_error {
public:NarrationPreempted():std::runtime_error("Background narration yielded to interactive work"){}
};
struct SpeechRange {std::size_t start=0,end=0;};
struct NarrationSegment {
    std::string text,prepared;std::size_t start=0,end=0;
    // Paired offsets use UTF-16, as on Android. Displayed ranges address text;
    // spoken ranges address the annotation-free spoken text actually supplied
    // to a native system voice. A source token can own several spoken words.
    std::string spoken;
    std::vector<SpeechRange> spoken_ranges,displayed_ranges;
    // Empty selects the historical sentence cache. A curricular page keeps
    // its PCM scope across edits; the recording key selects the utterance.
    std::string cache_namespace;
    // Exact unsalted PCM identity returned by the selected-voice frontend.
    // Empty is permitted only by older/controlled transports and never proves
    // that two different prepared payloads share a recording.
    std::string recording_key;
};
[[nodiscard]] std::string scoped_narration_pcm_key(const std::string& cache_namespace,const std::string& pcm_key);
struct NarrationPagePlan {
    std::string page_id,revision;
    std::vector<NarrationSegment> segments;
    // Manifest indices for synthesis only. Batch 0 owns the page title,
    // batch n+1 belongs to block n. Never use these to select playback.
    std::vector<std::vector<std::size_t>> synthesis_order;
    // Per-block references include aliases of an earlier guide. Only the
    // foreground queue rotates these around the restored reading position.
    std::vector<std::vector<std::size_t>> synthesis_uses;
    std::vector<bool> guide_slots;
    // Per-block, per-frame uses of the same manifest slots. Queue metadata
    // only. A repeated condition may belong to several steps.
    std::vector<std::vector<std::vector<std::size_t>>> step_uses;
};
// These historical policies authenticate existing bookmarks only. Their
// prepared texts retain their original recording keys without synthesizing.
enum class NarrationOutputDataPolicy { current,b42,original };
// Authentication of saved semantic-v1 page proofs only. Not a curricular
// option, synthesizer setting or alternative cache identity.
enum class NarrationSemanticPolicy { current,original };
struct NarrationTiming {std::size_t start=0,end=0;double start_ms=0,end_ms=0;};
struct NarrationAudio {
    std::string key,source,spoken,provider;
    std::filesystem::path wav;
    std::vector<NarrationTiming> timings;
    double duration_ms=0;bool cache_hit=false;
    std::string cache_namespace;
    unsigned synthesis_threads=0;
    std::string cpu_class;
    std::string prepared;
};
// One immutable page revision. Cancellation and publication are shared across
// foreground/background callers of the same app-owned worker. Old sessions can
// finish unwinding but cannot publish the current page manifest.
class NarrationPageSession {
public:
    NarrationPageSession()=default;
    [[nodiscard]] const std::string& cache_namespace()const;
    [[nodiscard]] std::stop_token stop_token()const;
    [[nodiscard]] bool current()const;
    // Only a complete, ordered canonical plan may publish a completion proof.
    [[nodiscard]] bool commit(std::span<const NarrationAudio>)const;
private:
    struct Impl;std::shared_ptr<Impl> impl_;
    explicit NarrationPageSession(std::shared_ptr<Impl> value):impl_(std::move(value)){}
    friend class NarrationWorker;
};
class NarrationPriorityLease {
public:
    NarrationPriorityLease()=default;
    ~NarrationPriorityLease();
    NarrationPriorityLease(NarrationPriorityLease&&) noexcept;
    NarrationPriorityLease& operator=(NarrationPriorityLease&&) noexcept;
    NarrationPriorityLease(const NarrationPriorityLease&)=delete;
    NarrationPriorityLease& operator=(const NarrationPriorityLease&)=delete;
private:
    explicit NarrationPriorityLease(std::function<void()> release):release_(std::move(release)){}
    std::function<void()> release_;
    friend class NarrationWorker;
};
// Only inference and the shared linguistic pipeline live in the host worker.
// Playback, state ownership and user interaction remain native Win32.
class NarrationWorker {
public:
    explicit NarrationWorker(std::filesystem::path runtime);
    ~NarrationWorker();
    NarrationWorker(const NarrationWorker&)=delete;NarrationWorker& operator=(const NarrationWorker&)=delete;
    // Terminal app shutdown, before joining any producer/reader that uses us.
    // Interrupts only this worker's job, wakes callers and never waits for RPC
    // cancellation acknowledgement. Repeated calls do not restart the service.
    void shutdown() noexcept;
    // Reserve before planning a current page; retain until all needed audio is
    // ready, never until playback finishes. Background work is cancelled and
    // must acknowledge completion before the lease is granted. Cancellable wait.
    [[nodiscard]] NarrationPriorityLease current_page_lease(std::stop_token={});
    // Compilation/heavy rendering excludes synthesis even when a page keeps
    // its preparation lease. In-flight inference acknowledges cancellation;
    // foreground preparation resumes automatically when this lease is released.
    [[nodiscard]] NarrationPriorityLease heavy_work_lease(std::stop_token={});
    // Explicit cache maintenance can reserve an already idle worker. Unlike
    // heavy work this never cancels or waits for an active reading operation.
    [[nodiscard]] std::optional<NarrationPriorityLease> try_idle_maintenance_lease();
    // Only cache misses are limited. Existing recordings remain reusable.
    void set_storage_budget(std::uint64_t bytes);
    // Inherited effective eligibility captured before narrowing background
    // work. Zero before this worker starts; independent of machine-wide counts.
    [[nodiscard]] unsigned available_processors()const;
    // cpp_previous_parentheses reconstructs one historical C++ speech policy
    // solely for bookmark authentication. It is not a curricular mathMode.
    // B42 and original reconstruct both historical displayed-output policies
    // for identity only; historical plans are never synthesized.
    // previous_prose_inference reconstructs the immediately preceding prose
    // reader, including unmarked text, solely for existing-key authentication.
    [[nodiscard]] std::vector<NarrationSegment> plan(std::string_view text,std::string_view language,std::stop_token={},
        std::string_view reading_context="auto",std::string_view math_mode="auto",NarrationOutputDataPolicy=NarrationOutputDataPolicy::current,
        const std::optional<curriculum::TextSemantics>& semantics={},NarrationSemanticPolicy=NarrationSemanticPolicy::current,
        bool previous_prose_inference=false,std::string_view recording_voice={});
    // Preserve the old bool API exactly: true means pre-B42; false is current.
    [[nodiscard]] std::vector<NarrationSegment> plan(std::string_view text,std::string_view language,std::stop_token,
        std::string_view reading_context,std::string_view math_mode,bool previous_output_data);
    [[nodiscard]] std::string curriculum_plan(std::string_view raw_lesson,std::size_t page,
        std::string_view language,std::string_view voice,std::string_view ui_language,std::stop_token={},
        std::string_view reading_context="auto",std::string_view content_language={});
    [[nodiscard]] NarrationPagePlan page_plan(std::string_view raw_lesson,std::size_t page,
        std::string_view language,std::string_view voice,std::string_view ui_language,std::stop_token={},
        std::string_view reading_context="auto",std::string_view content_language={},
        NarrationCpuClass work=NarrationCpuClass::current_page);
    [[nodiscard]] std::optional<NarrationPageSession> begin_page(const std::filesystem::path& cache,
        std::string_view page_id,std::string_view language,std::string_view voice,std::string_view engine,
        const NarrationPagePlan&,NarrationCpuClass,std::stop_token={});
    // Read-only inspection never claims or cancels a page. A completion proof
    // checks owner/namespace and recorded artifact sizes without rehashing PCM.
    [[nodiscard]] std::optional<std::string> published_page_revision(const std::filesystem::path& cache,
        std::string_view page_id,std::string_view language,std::string_view voice,std::string_view engine)const;
    // Read an existing PCM salt without creating, cancelling or publishing the page.
    [[nodiscard]] std::optional<std::string> existing_page_cache_namespace(const std::filesystem::path& cache,
        std::string_view page_id,std::string_view language,std::string_view voice,std::string_view engine)const;
    [[nodiscard]] std::string page_cache_namespace(const std::filesystem::path& cache,const NarrationPagePlan&,std::string_view language,
        std::string_view voice,std::string_view engine)const;
    [[nodiscard]] NarrationAudio prepare(const NarrationSegment&,std::string_view language,std::string_view voice,
        const std::filesystem::path& output,unsigned threads,std::stop_token={},
        NarrationCpuClass work=NarrationCpuClass::current_page,bool audio_only=false);
    // System speech advance generation shares the same cancellable background
    // reservation as Kokoro, and runs in its own hard-affinity native child.
    [[nodiscard]] NarrationAudio prepare_system(const NarrationSegment&,std::string_view language,std::string_view voice,
        const std::filesystem::path& output,std::stop_token={});
    [[nodiscard]] std::string identity(std::string_view page,std::string_view language,std::string_view voice,
        const std::vector<NarrationSegment>&,std::stop_token={},std::string_view engine="KOKORO");
    // Raw curricular JSON travels as a string: WinRT's floating-point JSON
    // representation must not round exact decimal/integer answer contracts.
    [[nodiscard]] std::string describe_math(std::string_view raw_block,std::string_view language,std::stop_token={});
    [[nodiscard]] std::string validate_math(std::string_view raw_block,std::string_view raw_responses,
        std::string_view language,std::stop_token={});
    [[nodiscard]] std::string math_editor(std::string_view request_json,std::stop_token={});
    [[nodiscard]] std::string math_keyboard(std::string_view request_json,std::stop_token={});
    [[nodiscard]] std::string math_calculate(std::string_view request_json,std::stop_token={});
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
