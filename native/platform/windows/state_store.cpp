#include "platform/windows/state_store.hpp"
#include "platform/windows/compiler_completion.hpp"
#include "core/lesson.hpp"
#include "platform/windows/winrt_apartment.hpp"

#include <windows.h>
#include <bcrypt.h>
#include <roapi.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <fstream>
#include <array>
#include <limits>
#include <memory>
#include <stdexcept>
#include <algorithm>
#include <set>
#include <cmath>

namespace lgaed::state {
namespace {
using namespace winrt::Windows::Data::Json;
struct Handle {
    HANDLE value = INVALID_HANDLE_VALUE;
    ~Handle() { if (value != INVALID_HANDLE_VALUE) CloseHandle(value); }
};
std::wstring wide(std::string_view value) {
    if (value.empty()) return {};
    if (value.size() > static_cast<std::size_t>(INT_MAX)) throw std::runtime_error("Texto demasiado largo.");
    const auto size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), static_cast<int>(value.size()), nullptr, 0);
    if (!size) throw std::runtime_error("Texto UTF-8 no valido.");
    std::wstring result(static_cast<std::size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), static_cast<int>(value.size()), result.data(), size);
    return result;
}
std::string utf8(const winrt::hstring& text) { return winrt::to_string(text); }
JsonObject object(std::string_view value) { return JsonObject::Parse(wide(value)); }
std::string json_string(const JsonObject& value, std::wstring_view key, std::string fallback = {}) {
    if (!value.HasKey(key)) return fallback;
    return utf8(value.GetNamedString(key));
}
std::int64_t json_integer(double value) {
    // UI indices/UTF-16 offsets are bounded far below the exact-integer range of JSON doubles.
    if (!std::isfinite(value) || std::trunc(value) != value || value < -2147483648.0 || value > 2147483647.0)
        throw std::runtime_error("Indice JSON no valido.");
    return static_cast<std::int64_t>(value);
}
void write_file(const std::filesystem::path& path, std::span<const std::uint8_t> bytes, bool physical_io) {
    Handle file{CreateFileW(native_io_path(path).c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                            FILE_ATTRIBUTE_NORMAL | FILE_FLAG_WRITE_THROUGH, nullptr)};
    if (file.value == INVALID_HANDLE_VALUE) throw std::runtime_error("No se pudo crear el estado pendiente.");
    if (physical_io) require_unredirected_handle(file.value, path);
    std::size_t cursor = 0;
    while (cursor < bytes.size()) {
        DWORD written = 0;
        const auto count = static_cast<DWORD>((std::min)(bytes.size() - cursor, std::size_t{1024 * 1024}));
        if (!WriteFile(file.value, bytes.data() + cursor, count, &written, nullptr) || written != count)
            throw std::runtime_error("No se pudo escribir el estado completo.");
        cursor += written;
    }
    if (!FlushFileBuffers(file.value)) throw std::runtime_error("No se pudo confirmar el estado en disco.");
}
std::optional<std::string> file_hash(const std::filesystem::path& path) {
    if (!std::filesystem::exists(native_io_path(path))) return std::nullopt;
    return sha256(read_bytes(path));
}
}

std::filesystem::path native_io_path(const std::filesystem::path& path) {
    const auto native = path.native();
    if (native.starts_with(L"\\\\?\\")) return path;
    const auto absolute = std::filesystem::absolute(path).lexically_normal().native();
    if (absolute.starts_with(L"\\\\")) return std::filesystem::path(L"\\\\?\\UNC\\" + absolute.substr(2));
    return std::filesystem::path(L"\\\\?\\" + absolute);
}
void require_unredirected_handle(void* handle, const std::filesystem::path& requested) {
    const auto size = GetFinalPathNameByHandleW(handle, nullptr, 0, FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
    if (!size) throw std::runtime_error("No se pudo comprobar la ruta real del progreso.");
    std::wstring actual(size, L'\0');
    const auto copied = GetFinalPathNameByHandleW(handle, actual.data(), size, FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
    if (!copied || copied >= size) throw std::runtime_error("La ruta real del progreso no es valida.");
    actual.resize(copied);
    const auto expected = native_io_path(std::filesystem::absolute(requested).lexically_normal()).native();
    if (CompareStringOrdinal(actual.c_str(), -1, expected.c_str(), -1, TRUE) != CSTR_EQUAL)
        throw std::runtime_error("Windows ha redirigido la carpeta de progreso a los datos privados de otra aplicacion. Cierra esta copia y abre LearnGameAndEngineDev desde su acceso instalado. No se ha trasladado el progreso.");
}
void require_safe_path(const std::filesystem::path& path) {
    auto cursor = std::filesystem::absolute(path).lexically_normal();
    while (!cursor.empty()) {
        const auto attributes = GetFileAttributesW(native_io_path(cursor).c_str());
        if (attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_REPARSE_POINT))
            throw std::runtime_error("El estado no admite enlaces ni puntos de redireccion.");
        const auto parent = cursor.parent_path();
        if (parent == cursor) break;
        cursor = parent;
    }
}
std::vector<std::uint8_t> read_bytes(const std::filesystem::path& path, std::size_t limit) {
    require_safe_path(path);
    const auto size = std::filesystem::file_size(native_io_path(path));
    if (size > limit) throw std::runtime_error("El archivo supera el limite de seguridad.");
    std::ifstream input(native_io_path(path), std::ios::binary);
    if (!input) throw std::runtime_error("No se pudo leer el estado.");
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
    if (!bytes.empty() && !input.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size())))
        throw std::runtime_error("El archivo de estado esta incompleto.");
    return bytes;
}
std::string sha256(std::span<const std::uint8_t> bytes) {
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0)
        throw std::runtime_error("SHA-256 no disponible.");
    std::array<std::uint8_t, 32> digest{};
    const auto result = BCryptHash(algorithm, nullptr, 0, const_cast<PUCHAR>(bytes.data()),
                                   static_cast<ULONG>(bytes.size()), digest.data(), static_cast<ULONG>(digest.size()));
    BCryptCloseAlgorithmProvider(algorithm, 0);
    if (result < 0) throw std::runtime_error("No se pudo calcular SHA-256.");
    constexpr char hex[] = "0123456789abcdef";
    std::string encoded; encoded.reserve(64);
    for (auto byte : digest) { encoded += hex[byte >> 4]; encoded += hex[byte & 15]; }
    return encoded;
}
std::string sha256(std::string_view value) {
    return sha256(std::span(reinterpret_cast<const std::uint8_t*>(value.data()), value.size()));
}
StateStore::StateStore(std::filesystem::path profile_root) : root_(std::move(profile_root) / "state") {
    if (!root_.is_absolute()) throw std::runtime_error("El perfil debe tener una ruta absoluta independiente del directorio actual.");
    root_ = root_.lexically_normal();
    require_safe_path(root_);
    const auto profile = root_.parent_path();
    physical_io_ = profile.parent_path().filename() == L"LearnGameAndEngineDev" &&
        (profile.filename() == L"Work" || profile.filename() == L"Codex");
}
bool StateStore::empty() const { return !std::filesystem::exists(native_io_path(root_ / "active")); }
StateData StateStore::load() {
    const auto file = root_ / "active" / "state.bin";
    loaded_ = false;
    require_safe_path(file); const auto hash = file_hash(file);
    if (!hash) {
        if (std::filesystem::exists(native_io_path(root_ / "active"))) throw std::runtime_error("El estado activo esta incompleto; no se ha reemplazado.");
        expected_hash_ = hash; loaded_ = true;
        return {};
    }
    if (physical_io_) {
        Handle input{CreateFileW(native_io_path(file).c_str(), GENERIC_READ,
            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL, nullptr)};
        if (input.value == INVALID_HANDLE_VALUE) throw std::runtime_error("No se pudo abrir el progreso guardado.");
        require_unredirected_handle(input.value, file);
    }
    auto bytes = read_bytes(file);
    if (bytes.size() < 64) throw std::runtime_error("Estado Windows incompleto.");
    const std::string checksum(bytes.end() - 64, bytes.end()); bytes.resize(bytes.size() - 64);
    if (sha256(bytes) != checksum) throw std::runtime_error("La integridad del estado no coincide; se conserva el archivo.");
    auto result = decode(bytes); expected_hash_ = hash; loaded_ = true;
    return result;
}
void StateStore::save(const StateData& state) {
    if (!loaded_) throw std::runtime_error("Lee el estado antes de guardarlo.");
    require_safe_path(root_); std::filesystem::create_directories(native_io_path(root_));
    Handle lock{CreateFileW(native_io_path(root_ / "writer.lock").c_str(), GENERIC_READ | GENERIC_WRITE, 0,
                            nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr)};
    if (lock.value == INVALID_HANDLE_VALUE) throw std::runtime_error("Otra instancia esta guardando este perfil.");
    if (physical_io_) require_unredirected_handle(lock.value, root_ / "writer.lock");
    const auto active = root_ / "active";
    const auto final_file = active / "state.bin";
    if (file_hash(final_file) != expected_hash_) throw std::runtime_error("El perfil cambio en otra instancia; vuelve a abrirlo antes de guardar.");
    auto bytes = encode(state); const auto checksum = sha256(bytes);
    bytes.insert(bytes.end(), checksum.begin(), checksum.end());
    const auto token = L"write-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64());
    const bool initial = !std::filesystem::exists(native_io_path(active));
    const auto pending_directory = root_ / (token + L".pending");
    const auto pending_file = initial ? pending_directory / "state.bin" : active / (token + L".pending");
    try {
        if (initial) std::filesystem::create_directory(native_io_path(pending_directory));
        write_file(pending_file, bytes, physical_io_);
        if (initial) {
            if (!MoveFileExW(native_io_path(pending_directory).c_str(), native_io_path(active).c_str(), MOVEFILE_WRITE_THROUGH))
                throw std::runtime_error("No se pudo publicar el estado inicial.");
        } else if (!ReplaceFileW(native_io_path(final_file).c_str(), native_io_path(pending_file).c_str(), nullptr, REPLACEFILE_IGNORE_MERGE_ERRORS, nullptr, nullptr))
            throw std::runtime_error("No se pudo actualizar el estado; la version anterior se conserva.");
        expected_hash_ = sha256(bytes);
    } catch (...) {
        std::error_code error; std::filesystem::remove(native_io_path(pending_file), error);
        if (initial) std::filesystem::remove(native_io_path(pending_directory), error);
        throw;
    }
}

std::optional<Response> get_response(const StateData& state, std::string_view key) try {
    const auto stored = find(state, "learning_progress", key);
    if (!stored) return std::nullopt;
    windows::ensure_winrt_apartment();
    const auto raw = string_value(state, "learning_progress", key);
    const auto json = object(raw); Response response;
    response.raw_json = raw;
    response.answer = json_string(json, L"answer");
    response.correct = json.GetNamedBoolean(L"correct", false);
    response.reviewed_answer_identity = json_string(json, L"reviewedAnswerIdentity");
    if (json.HasKey(L"selectedIndex")) response.selected = json_integer(json.GetNamedNumber(L"selectedIndex"));
    if (json.HasKey(L"order")) for (const auto item : json.GetNamedArray(L"order"))
        response.order.push_back(json_integer(item.GetNumber()));
    return response;
} catch (const winrt::hresult_error&) {
    throw std::runtime_error("La respuesta guardada contiene JSON o tipos no compatibles; no se ha modificado.");
}
void put_response(StateData& state, std::string_view key, const Response& response) try {
    windows::ensure_winrt_apartment();
    // Preserve opaque metadata/partial answers on an unchanged imported response.
    auto json = response.raw_json.empty() ? JsonObject() : object(response.raw_json);
    json.Insert(L"answer", JsonValue::CreateStringValue(wide(response.answer)));
    json.Insert(L"correct", JsonValue::CreateBooleanValue(response.correct));
    json.Insert(L"selectedIndex", JsonValue::CreateNumberValue(static_cast<double>(response.selected)));
    JsonArray order;
    for (auto index : response.order) order.Append(JsonValue::CreateNumberValue(static_cast<double>(index)));
    json.Insert(L"order", order);
    if (response.reviewed_answer_identity.empty()) { if (json.HasKey(L"reviewedAnswerIdentity")) json.Remove(L"reviewedAnswerIdentity"); }
    else json.Insert(L"reviewedAnswerIdentity", JsonValue::CreateStringValue(wide(response.reviewed_answer_identity)));
    state.preferences["learning_progress"][std::string(key)] = utf8(json.Stringify());
} catch (const winrt::hresult_error&) {
    throw std::runtime_error("No se pudo codificar la respuesta; el estado anterior se conserva.");
}
namespace {
std::string quote_android_json(std::string_view text) {
    // Match JSONObject.quote/JSONStringer on Android, including escaped forward slashes.
    std::string result = "\""; constexpr char digits[] = "0123456789abcdef";
    for (unsigned char character : text) {
        switch (character) {
        case '"': result += "\\\""; break;
        case '\\': result += "\\\\"; break;
        case '/': result += "\\/"; break;
        case '\b': result += "\\b"; break;
        case '\f': result += "\\f"; break;
        case '\n': result += "\\n"; break;
        case '\r': result += "\\r"; break;
        case '\t': result += "\\t"; break;
        default:
            if (character < 32) {
                result += "\\u00"; result += digits[character >> 4]; result += digits[character & 15];
            } else result += static_cast<char>(character);
        }
    }
    result += '"'; return result;
}
std::string response_identity(const Response& response, const curriculum::Block& block) {
    std::string canonical;
    switch (block.type) {
    case curriculum::BlockType::math_puzzle: {
        const auto source=response.raw_json.empty()?JsonObject():object(response.raw_json);
        canonical=source.HasKey(L"responses")?utf8(source.GetNamedObject(L"responses").Stringify()):"{}";break;
    }
    case curriculum::BlockType::multiple_choice: canonical = std::to_string(response.selected); break;
    case curriculum::BlockType::order_code:
        canonical = "[";
        for (auto item : response.order) { if (canonical.size() > 1) canonical += ','; canonical += std::to_string(item); }
        canonical += ']'; break;
    case curriculum::BlockType::inline_fill_code:
    case curriculum::BlockType::drag_fill_code: {
        const auto source = response.raw_json.empty() ? JsonObject() : object(response.raw_json);
        const auto name = block.type == curriculum::BlockType::inline_fill_code ? L"answers" : L"slots";
        canonical = "[";
        if (source.HasKey(name)) for (const auto& item : source.GetNamedArray(name)) {
            if (canonical.size() > 1) canonical += ',';
            canonical += block.type == curriculum::BlockType::inline_fill_code ? quote_android_json(utf8(item.GetString())) : std::to_string(json_integer(item.GetNumber()));
        }
        canonical += ']'; break;
    }
    default: canonical = quote_android_json(response.answer); break;
    }
    return sha256(canonical);
}
}
bool response_reviewed(const Response& response, const curriculum::Block& block) {
    return !response.correct && !response.reviewed_answer_identity.empty() &&
        response_identity(response, block) == response.reviewed_answer_identity;
}
void mark_response_reviewed(Response& response, const curriculum::Block& block) {
    response.reviewed_answer_identity = response.correct ? std::string{} : response_identity(response, block);
}
void clear_response_review(Response& response) noexcept { response.reviewed_answer_identity.clear(); }
std::string selected_choice_text(const Response& response,const curriculum::Block& block) {
    if(block.type!=curriculum::BlockType::multiple_choice)return {};
    if(response.historical_choice&&!block.choice_revision)throw std::runtime_error("Falta el origen de la selección histórica.");
    const auto& options=response.historical_choice?block.choice_revision->original_options:block.options;
    if(response.selected<0)return {};
    if(static_cast<std::uint64_t>(response.selected)>=options.size())throw std::runtime_error("La selección no pertenece a esta edición.");
    return options[static_cast<std::size_t>(response.selected)];
}
std::string choice_correct_feedback(const Response& response,const curriculum::Block& block) {
    if(response.historical_choice) {
        if(!block.choice_revision)throw std::runtime_error("Falta la explicación de la respuesta histórica.");
        return block.choice_revision->original_explanation;
    }
    return block.explanation;
}
std::string choice_incorrect_feedback(const Response& response,const curriculum::Block& block) {
    if(response.historical_choice) {
        if(!block.choice_revision)throw std::runtime_error("Falta la guía de la respuesta histórica.");
        const auto& revision=*block.choice_revision;
        if(response.selected>=0&&static_cast<std::uint64_t>(response.selected)<revision.original_review_feedback_options.size())
            return revision.original_review_feedback_options[static_cast<std::size_t>(response.selected)];
        return revision.original_review_feedback;
    }
    return curriculum::incorrect_feedback(block,response.selected<0?std::nullopt:std::optional<std::size_t>(static_cast<std::size_t>(response.selected)));
}
namespace {
bool saved_text_answer_correct(const curriculum::Block& block,std::string_view answer) {
    if(curriculum::evaluate_text_answer(block,answer).correct)return true;
    if(block.type!=curriculum::BlockType::output_prediction)return false;
    for(const auto& revision:block.output_label_revisions) {
        auto previous=block;
        previous.answers=revision.original_answers;
        previous.output_label_revisions.clear();
        if(curriculum::evaluate_text_answer(previous,answer).correct)return true;
    }
    return false;
}
void validate_output_label_response(const Response& response,const curriculum::Block& block) {
    if(block.type!=curriculum::BlockType::output_prediction)
        throw std::runtime_error("El rótulo histórico no pertenece a una predicción de salida.");
    // Only an already accredited response may use an authenticated old label.
    // Drafts and errors retain their bytes/flags; new UI checks still call the
    // ordinary evaluate_text_answer against current answers exclusively.
    if(response.correct&&!saved_text_answer_correct(block,response.answer))
        throw std::runtime_error("El acierto guardado no corresponde a una salida publicada de esta actividad.");
}
curriculum::Block original_choice_block(const curriculum::Block& block) {
    const auto& revision=*block.choice_revision;auto original=block;
    original.options=revision.original_options;original.correct_index=revision.original_correct_index;
    original.question=revision.original_question;original.explanation=revision.original_explanation;
    original.review_feedback=revision.original_review_feedback;original.review_feedback_options=revision.original_review_feedback_options;
    original.raw_json=revision.raw_json;original.choice_revision.reset();return original;
}
void validate_choice_response(const Response& response,const curriculum::Block& block) {
    if(response.selected < -1 || (response.selected>=0&&static_cast<std::uint64_t>(response.selected)>=block.options.size()))
        throw std::runtime_error("La opción guardada no pertenece a esta edición; se conserva su origen.");
    if(response.correct&&(response.selected<0||!curriculum::evaluate_choice(block,static_cast<std::size_t>(response.selected)).correct))
        throw std::runtime_error("El acierto guardado no corresponde a esta edición; se conserva su origen.");
}
void validate_order_response(const Response& response, const curriculum::Block& block) {
    std::set<std::int64_t> seen;
    for (const auto index : response.order)
        if (index < 0 || static_cast<std::uint64_t>(index) >= block.fragments.size() || !seen.insert(index).second)
            throw std::runtime_error("El orden guardado contiene bloques ajenos o repetidos.");
    if (!response.order.empty() && response.order.size() != block.fragments.size())
        throw std::runtime_error("La cantidad de bloques guardados no coincide con esta actividad; se conserva el origen.");
    if (response.correct) {
        std::vector<std::size_t> order;
        for (const auto index : response.order) order.push_back(static_cast<std::size_t>(index));
        if (!curriculum::evaluate_order(block, order).correct)
            throw std::runtime_error("El acierto guardado no corresponde a este programa; sus datos se conservan.");
    }
}
curriculum::Block original_order_block(const curriculum::Block& block) {
    auto original = block;
    original.fragments = block.order_refinement->original_fragments;
    original.correct_order = block.order_refinement->original_correct_order;
    original.order_equivalence_groups.clear();
    original.order_refinement.reset();
    return original;
}
std::string published_response_key(const curriculum::Lesson& lesson,const curriculum::Block& block,std::size_t version){
    return "published-answer/v1/"+lesson.locale+'/'+std::to_string(version)+'/'+curriculum::exercise_key(lesson,block);
}
// Use the saved item's actual label when it changed position. An editorial
// rewrite can retain its slot when all surviving labels still occupy their
// original slots. Never substitute a different option after a deletion/move.
std::vector<std::int64_t> published_indices(const std::vector<std::string>& before,const std::vector<std::string>& after){
    std::map<std::string_view,std::vector<std::size_t>> old_slots,new_slots;
    for(std::size_t i=0;i<before.size();++i)old_slots[before[i]].push_back(i);
    for(std::size_t i=0;i<after.size();++i)new_slots[after[i]].push_back(i);
    bool same_slots=before.size()==after.size();
    std::size_t rewritten=0;
    for(const auto& [label,slots]:old_slots){
        const auto found=new_slots.find(label);
        if(found==new_slots.end())rewritten+=slots.size();
        else if(found->second!=slots)same_slots=false;
    }
    std::vector<std::int64_t> mapping(before.size(),-1);
    for(const auto& [label,slots]:old_slots){
        const auto found=new_slots.find(label);
        if(found!=new_slots.end()&&slots.size()==found->second.size()){
            for(std::size_t j=0;j<slots.size();++j)mapping[slots[j]]=static_cast<std::int64_t>(found->second[j]);
        }else if(same_slots&&rewritten==1&&found==new_slots.end()){
            for(const auto slot:slots)mapping[slot]=static_cast<std::int64_t>(slot);
        }
    }
    return mapping;
}
std::vector<std::int64_t> published_choice_indices(const curriculum::Block& before,const curriculum::Block& after){
    if(after.option_ids.empty()){
        if(!before.option_ids.empty())return std::vector<std::int64_t>(before.options.size(),-1);
        return published_indices(before.options,after.options);
    }
    // The loader authenticates identities against the entire publication
    // chain. Only the first explicit edge may name a legacy positional ID.
    std::map<std::string,std::size_t> positions;
    for(std::size_t i=0;i<after.option_ids.size();++i)positions.emplace(after.option_ids[i],i);
    std::vector<std::int64_t> result(before.options.size(),-1);
    for(std::size_t i=0;i<before.options.size();++i){
        const auto id=before.option_ids.empty()?curriculum::legacy_choice_option_id(i):before.option_ids.at(i);
        if(const auto match=positions.find(id);match!=positions.end())result[i]=static_cast<std::int64_t>(match->second);
    }
    return result;
}
std::int64_t published_index(std::int64_t index,const std::vector<std::int64_t>& mapping){
    return index>=0&&static_cast<std::uint64_t>(index)<mapping.size()?mapping[static_cast<std::size_t>(index)]:-1;
}
struct ProjectedAnswer {Response response;bool accepted=false,complete=false;};
ProjectedAnswer project_answer(const Response& saved,const curriculum::Block& before,const curriculum::Block& after){
    using namespace curriculum;
    ProjectedAnswer output{saved};
    auto& result=output.response;result.correct=false;result.historical_choice=false;clear_response_review(result);
    if(before.type!=after.type)return {};
    if(after.type==BlockType::multiple_choice){
        result.selected=published_index(saved.selected,published_choice_indices(before,after));
        output.complete=result.selected>=0;
        output.accepted=output.complete&&evaluate_choice(after,static_cast<std::size_t>(result.selected)).correct;
    }else if(after.type==BlockType::fill_code||after.type==BlockType::output_prediction){
        output.complete=true;output.accepted=evaluate_text_answer(after,result.answer).correct;
    }else if(after.type==BlockType::order_code){
        std::vector<std::size_t> order;
        std::set<std::size_t> seen;
        const auto mapping=published_indices(before.fragments,after.fragments);
        for(const auto index:saved.order){
            const auto corresponding=published_index(index,mapping);
            if(corresponding>=0&&seen.insert(static_cast<std::size_t>(corresponding)).second)
                order.push_back(static_cast<std::size_t>(corresponding));
        }
        output.complete=order.size()==after.fragments.size()&&order.size()==saved.order.size();
        output.accepted=output.complete&&evaluate_order(after,order).correct;
        if(!saved.order.empty())for(std::size_t i=0;i<after.fragments.size();++i)if(!seen.contains(i))order.push_back(i);
        result.order.assign(order.begin(),order.end());
    }else if(after.type==BlockType::inline_fill_code||after.type==BlockType::drag_fill_code){
        const auto inline_fill=after.type==BlockType::inline_fill_code;
        const auto field=inline_fill?L"answers":L"slots";
        auto raw=saved.raw_json.empty()?JsonObject():object(saved.raw_json);
        if(!raw.HasKey(field))return output;
        const auto values=raw.GetNamedArray(field);
        const auto count=inline_fill?after.answers.size():after.correct_order.size();
        JsonArray projected;
        output.complete=values.Size()==count;
        if(inline_fill){
            std::vector<std::string> answers;
            for(std::size_t i=0;i<count;++i){
                const auto value=i<values.Size()?values.GetStringAt(static_cast<std::uint32_t>(i)):winrt::hstring{};
                answers.push_back(utf8(value));projected.Append(JsonValue::CreateStringValue(value));
            }
            output.accepted=output.complete&&evaluate_hole_answers(after,answers).correct;
        }else{
            std::vector<std::size_t> slots;
            const auto mapping=published_indices(before.choices,after.choices);
            std::set<std::int64_t> used;
            for(std::size_t i=0;i<count;++i){
                auto slot=i<values.Size()?published_index(json_integer(values.GetNumberAt(static_cast<std::uint32_t>(i))),mapping):-1;
                if(slot<0||!used.insert(slot).second){output.complete=false;slot=-1;}
                slots.push_back(static_cast<std::size_t>(slot));
                projected.Append(JsonValue::CreateNumberValue(static_cast<double>(slot)));
            }
            output.accepted=output.complete&&evaluate_drag_answers(after,slots).correct;
        }
        raw.Insert(field,projected);result.raw_json=utf8(raw.Stringify());
    }
    return output;
}
Response revalidate_answer(const Response& saved,const curriculum::Block& before,const curriculum::Block& after){
    if(saved.historical_choice){
        auto original=saved;original.historical_choice=false;
        return revalidate_answer(original,original_choice_block(before),after);
    }
    const bool submitted=saved.correct||response_reviewed(saved,before);
    if(saved.correct&&!project_answer(saved,before,before).accepted&&
       !(before.type==curriculum::BlockType::output_prediction&&saved_text_answer_correct(before,saved.answer)))
        throw std::runtime_error("El acierto guardado no corresponde al criterio de su publicación original.");
    auto projection=project_answer(saved,before,after);
    if(submitted&&projection.complete){
        projection.response.correct=projection.accepted;
        mark_response_reviewed(projection.response,after);
    }
    return projection.response;
}
}
std::string response_storage_key(const curriculum::Lesson& lesson, const curriculum::Block& block) {
    if(!block.previous_assessments.empty())return published_response_key(lesson,block,block.previous_assessments.size());
    const auto historical = curriculum::exercise_key(lesson,block);
    if(block.type==curriculum::BlockType::multiple_choice&&block.choice_revision) {
        const auto signature=sha256(curriculum::choice_representation_frame(block));
        if(signature!=block.choice_revision->representation_signature)throw std::runtime_error("La representación de opciones cambió sin conservar su origen.");
        // A generic editorial correction changes wording only. Its authoring
        // validator proves the same correct index, every other option, and
        // the untouched answer contract, so the original receipt remains
        // valid at the same historical storage address.
        if(block.choice_revision->general_option_index)return historical;
        return "choice-options/v1/"+lesson.locale+'/'+signature+'/'+historical;
    }
    if (block.type != curriculum::BlockType::order_code || !block.order_refinement) return historical;
    const auto signature = sha256(curriculum::order_representation_frame(block));
    if (!block.order_refinement->representation_signature.empty() &&
        signature != block.order_refinement->representation_signature)
        throw std::runtime_error("La representación de las líneas no corresponde a su contrato.");
    return "order-lines/v1/" + lesson.locale + '/' + signature + '/' + historical;
}
std::optional<Response> get_response(const StateData& data, const curriculum::Lesson& lesson, const curriculum::Block& block) {
    if(!block.previous_assessments.empty()){
        if(auto latest=get_response(data,response_storage_key(lesson,block)))return latest;
        for(auto index=block.previous_assessments.size();index-- >0;){
            const auto& old=*block.previous_assessments[index];
            auto saved=index?get_response(data,published_response_key(lesson,block,index)):get_response(data,lesson,old);
            if(saved){
                if(old.type!=block.type)return {};
                // Mathematical evidence is authenticated asynchronously by the
                // math engine before its result can open a page or a catalog item.
                if(block.type==curriculum::BlockType::math_puzzle||block.type==curriculum::BlockType::cpp_compiler)return saved;
                if(block.type==curriculum::BlockType::multiple_choice&&!block.option_ids.empty()&&old.option_ids.empty()){
                    // Do not apply today's implicit legacy indices to a more
                    // remote, possibly reordered historical representation.
                    // First recover by the existing label-based policy into
                    // the actual predecessor of the first explicit ID edge.
                    const auto& versions=block.previous_assessments;
                    auto bridge=index;
                    while(bridge+1<versions.size()&&versions[bridge+1]->type==block.type&&versions[bridge+1]->option_ids.empty())
                        ++bridge;
                    if(bridge+1<versions.size()&&versions[bridge+1]->type!=block.type)
                        return {}; // A replaced activity cannot inherit another choice's legacy indices.
                    if(bridge>index){
                        const auto projected=revalidate_answer(*saved,old,*versions[bridge]);
                        return revalidate_answer(projected,*versions[bridge],block);
                    }
                }
                return revalidate_answer(*saved,old,block);
            }
        }
        return {};
    }
    if(!block.output_label_revisions.empty()) {
        auto preserved=get_response(data,curriculum::exercise_key(lesson,block));
        if(preserved)validate_output_label_response(*preserved,block);
        return preserved;
    }
    if(block.type==curriculum::BlockType::multiple_choice&&block.choice_revision) {
        if(block.choice_revision->general_option_index) {
            // Do not migrate an answer to a new sidecar or re-grade a valid
            // selection merely because one option was explained more clearly.
            // The historical answer remains current under the same owner.
            const auto verified_key=response_storage_key(lesson,block);
            auto preserved=get_response(data,verified_key);
            if(preserved)validate_choice_response(*preserved,block);
            return preserved;
        }
        auto historical=get_response(data,curriculum::exercise_key(lesson,block));
        if(historical)validate_choice_response(*historical,original_choice_block(block));
        if(auto current=get_response(data,response_storage_key(lesson,block))) {validate_choice_response(*current,block);return current;}
        if(historical)historical->historical_choice=true;
        return historical;
    }
    if (block.type != curriculum::BlockType::order_code || !block.order_refinement)
        return get_response(data,curriculum::exercise_key(lesson,block));
    const auto& refinement = *block.order_refinement;
    const auto original = original_order_block(block);
    const auto historical = get_response(data,curriculum::exercise_key(lesson,block));
    if (historical) validate_order_response(*historical,original);
    if (const auto saved = get_response(data,response_storage_key(lesson,block))) {
        validate_order_response(*saved,block);
        return saved;
    }
    if (!historical) return std::nullopt;
    auto projected = *historical;
    const bool reviewed = response_reviewed(projected,original);
    projected.order.clear();
    for (const auto group : historical->order) {
        if (static_cast<std::size_t>(group) >= refinement.groups.size())
            throw std::runtime_error("El grupo histórico no pertenece al refinamiento de líneas.");
        for (const auto line : refinement.groups.at(static_cast<std::size_t>(group)))
            projected.order.push_back(static_cast<std::int64_t>(line));
    }
    validate_order_response(projected,block);
    if (reviewed) mark_response_reviewed(projected,block);
    else clear_response_review(projected);
    // raw_json intentionally remains the original snapshot here. put_response
    // updates only the new sidecar's typed fields and keeps opaque metadata.
    return projected;
}
void put_response(StateData& data, const curriculum::Lesson& lesson, const curriculum::Block& block, const Response& response) {
    if(response.historical_choice)throw std::runtime_error("Una selección histórica necesita una elección o reinicio explícito antes de guardarse como actual.");
    if(block.type==curriculum::BlockType::multiple_choice&&block.choice_revision)validate_choice_response(response,block);
    if(!block.output_label_revisions.empty())validate_output_label_response(response,block);
    if (block.type == curriculum::BlockType::order_code && block.order_refinement)
        validate_order_response(response,block);
    put_response(data,response_storage_key(lesson,block),response);
}
std::vector<std::int64_t> indentation_units(std::string_view source, std::string_view metadata) try {
    if (metadata.empty()) return {};
    windows::ensure_winrt_apartment();
    const auto json = object(metadata);
    if (json.GetNamedNumber(L"version") != 1 || json_string(json, L"sha256") != sha256(source))
        throw std::runtime_error("La identidad de sangria no coincide con el codigo guardado.");
    const auto text = wide(source); std::vector<std::int64_t> starts;
    std::int64_t previous = -4;
    for (const auto value : json.GetNamedArray(L"starts")) {
        const auto number = value.GetNumber(); const auto offset = json_integer(number);
        if (number != static_cast<double>(offset) || offset < previous + 4 || offset < 0 ||
            static_cast<std::uint64_t>(offset) + 4 > text.size() || text.substr(static_cast<std::size_t>(offset), 4) != L"    ")
            throw std::runtime_error("La identidad de sangria contiene rangos invalidos.");
        const auto first = text.find_last_of(L"\r\n", static_cast<std::size_t>(offset));
        const auto line_start = first == text.npos ? 0 : first + 1;
        for (auto cursor = line_start; cursor < static_cast<std::size_t>(offset); ++cursor)
            if (text[cursor] != L' ' && text[cursor] != L'\t')
                throw std::runtime_error("La identidad de sangria esta fuera del prefijo de linea.");
        starts.push_back(offset); previous = offset;
    }
    return starts;
} catch (const winrt::hresult_error&) {
    throw std::runtime_error("Los datos de identidad de sangria no son compatibles; se conserva el borrador.");
}
std::string make_indentation_metadata(std::string_view source, const std::vector<std::int64_t>& starts) try {
    windows::ensure_winrt_apartment(); JsonObject json; JsonArray entries;
    json.Insert(L"version", JsonValue::CreateNumberValue(1));
    json.Insert(L"sha256", JsonValue::CreateStringValue(wide(sha256(source))));
    for (auto offset : starts) entries.Append(JsonValue::CreateNumberValue(static_cast<double>(offset)));
    json.Insert(L"starts", entries); const auto text = utf8(json.Stringify());
    (void)indentation_units(source, text); return text;
} catch (const winrt::hresult_error&) {
    throw std::runtime_error("No se pudo codificar la identidad de sangria.");
}
Draft get_draft(const StateData& data, std::string_view key, std::string_view code, std::string_view input) try {
    windows::ensure_winrt_apartment(); Draft result;
    const auto base = std::string(key);
    result.has_saved = find(data, "cpp_lesson_drafts", base + "/source") != nullptr;
    result.source = string_value(data, "cpp_lesson_drafts", base + "/source", code);
    result.input = string_value(data, "cpp_lesson_drafts", base + "/input", input);
    const auto decode_text = [&](std::string& text, std::string_view suffix, std::wstring_view field) {
        if (!find(data, "cpp_lesson_drafts", base + std::string(suffix))) return;
        const auto encoding = string_value(data, "cpp_lesson_drafts", base + std::string(suffix));
        if (encoding != "json-v1") throw std::runtime_error("Version del borrador Android no compatible.");
        const auto json = object(text);
        if (json.GetNamedNumber(L"version") != 1) throw std::runtime_error("Version del texto no compatible.");
        text = utf8(json.GetNamedString(field));
    };
    decode_text(result.source, "/sourceEncoding", L"code");
    decode_text(result.input, "/inputEncoding", L"input");
    result.indentation_json = string_value(data, "cpp_lesson_drafts", base + "/sourceIndentation_v2");
    // Only the independently stored pre-damage digest can prove old XML indentation damage.
    if (!result.indentation_json.empty()) {
        const auto meta = object(result.indentation_json);
        if (meta.GetNamedNumber(L"version") != 1) throw std::runtime_error("Version de identidad de sangria no compatible.");
        const auto expected = json_string(meta, L"sha256");
        // json-v1 already escapes LF and cannot acquire closing-tag indentation.
        // The Android decoder only applies this old repair to a source without encoding.
        if (!find(data, "cpp_lesson_drafts", base + "/sourceEncoding") &&
            sha256(result.source) != expected && result.source.ends_with("\n    ") &&
            sha256(std::string_view(result.source).substr(0, result.source.size() - 4)) == expected)
            result.source.resize(result.source.size() - 4);
        // CppIndentationUnits.loadedText keeps the exact source when an old sidecar
        // no longer belongs to it. Unproved spaces must not become tab units.
        if (sha256(result.source) != expected) result.indentation_json.clear();
        else (void)indentation_units(result.source, result.indentation_json);
    }
    const auto input_hash = string_value(data, "cpp_lesson_drafts", base + "/inputSha256");
    if (!input_hash.empty() && sha256(result.input) != input_hash && result.input.ends_with("\n    ") &&
        sha256(std::string_view(result.input).substr(0, result.input.size() - 4)) == input_hash)
        result.input.resize(result.input.size() - 4);
    result.selection_start = integer_value(data, "cpp_lesson_drafts", base + "/windowsSelectionStart");
    result.selection_end = integer_value(data, "cpp_lesson_drafts", base + "/windowsSelectionEnd");
    return result;
} catch (const winrt::hresult_error&) {
    throw std::runtime_error("El borrador contiene JSON o tipos no compatibles; sus datos se conservan.");
}
void put_draft(StateData& data, std::string_view key, const Draft& draft) try {
    windows::ensure_winrt_apartment();
    if (!draft.indentation_json.empty()) (void)indentation_units(draft.source, draft.indentation_json);
    const auto length = wide(draft.source).size();
    if (draft.selection_start < 0 || draft.selection_end < 0 ||
        static_cast<std::uint64_t>(draft.selection_start) > length || static_cast<std::uint64_t>(draft.selection_end) > length)
        throw std::runtime_error("Seleccion fuera del codigo.");
    auto& prefs = data.preferences["cpp_lesson_drafts"]; const auto base = std::string(key);
    const auto encoded = [&](std::wstring_view field, const std::string& text) {
        JsonObject object; object.Insert(L"version", JsonValue::CreateNumberValue(1));
        object.Insert(field, JsonValue::CreateStringValue(wide(text))); return utf8(object.Stringify());
    };
    prefs[base + "/source"] = encoded(L"code", draft.source);
    prefs[base + "/sourceEncoding"] = std::string("json-v1");
    prefs[base + "/input"] = encoded(L"input", draft.input);
    prefs[base + "/inputEncoding"] = std::string("json-v1");
    prefs[base + "/inputSha256"] = sha256(draft.input);
    prefs[base + "/sourceIndentation_v2"] = draft.indentation_json;
    prefs[base + "/windowsSelectionStart"] = draft.selection_start;
    prefs[base + "/windowsSelectionEnd"] = draft.selection_end;
} catch (const winrt::hresult_error&) {
    throw std::runtime_error("No se pudo codificar el borrador; el estado anterior se conserva.");
}

namespace {
bool bool_value(const StateData& data, std::string_view key) {
    if (const auto value = find(data, "learning_progress", key)) {
        if (const auto boolean = std::get_if<bool>(value)) return *boolean;
        throw std::runtime_error("Tipo de estado de lectura no valido.");
    }
    return false;
}
std::vector<std::string> set_value(const StateData& data, const std::string& key) {
    if (const auto value = find(data, "learning_progress", key)) {
        if (const auto set = std::get_if<std::vector<std::string>>(value)) return *set;
        throw std::runtime_error("Cobertura de lectura no valida.");
    }
    throw std::runtime_error("Cobertura de lectura incompleta; se conserva el estado.");
}
std::string lineage_of(const std::vector<curriculum::StatePage>& pages) {
    std::string frame;
    for (const auto& page : pages) {
        if (!frame.empty()) frame += '|';
        frame += page.id + ':';
        bool first = true;
        for (const auto& id : page.blocks) { if (!first) frame += ','; first = false; frame += id; }
    }
    return sha256(frame);
}
struct SavedBlockCoverage {
    std::vector<std::string> known, unmapped;
};
SavedBlockCoverage classify_read_coverage(const curriculum::StateLayout& layout,
        const std::vector<std::string>& pages, const std::vector<std::string>& blocks,
        std::size_t saved_additions) {
    std::set<std::string> page_ids, block_ids;
    for (const auto& page : layout.origin) { page_ids.insert(page.id); for (const auto& id : page.blocks) block_ids.insert(id); }
    // A read receipt can only refer to the edition that issued it. A new
    // addition with the same name must still start unread.
    for (std::size_t i = 0; i < saved_additions; ++i) block_ids.insert(layout.additions.at(i).id);
    for (const auto& id : pages) if (!page_ids.contains(id)) throw std::runtime_error("Pagina guardada ajena a esta familia.");
    SavedBlockCoverage result;
    for (const auto& id : blocks) {
        if (block_ids.contains(id)) result.known.push_back(id);
        else result.unmapped.push_back(id);
    }
    return result;
}
JsonArray addition_record(std::string_view id, std::string_view signature, std::size_t page,
        std::size_t block, std::string_view progress_page) {
    JsonArray row; row.Append(JsonValue::CreateStringValue(wide(id)));
    row.Append(JsonValue::CreateStringValue(wide(signature)));
    row.Append(JsonValue::CreateNumberValue(static_cast<double>(page)));
    row.Append(JsonValue::CreateNumberValue(static_cast<double>(block)));
    row.Append(JsonValue::CreateStringValue(wide(progress_page)));
    return row;
}
JsonArray addition_records(const curriculum::StateLayout& layout, bool use_published_code = false) {
    JsonArray result;
    for (const auto& addition : layout.additions) {
        std::string_view signature = addition.sha256;
        if (use_published_code) {
            const auto found = layout.published_reading_code_signatures.find(result.Size());
            if (found != layout.published_reading_code_signatures.end()) signature = found->second;
        }
        result.Append(addition_record(addition.id, signature, addition.storage.page,
            addition.storage.block, addition.progress_page));
    }
    return result;
}

// A student may open Work while an addition is still being authored locally.
// Recover a reviewed reading-only replacement at the end of that saved manifest,
// not arbitrary ID/digest changes. Each approval binds both complete rows and
// the original lesson/locale. Addition response namespaces already include the
// stable ID; never transfer the old ID's reading evidence to the new one.
struct ReadingAdditionReplacement {
    std::string_view lesson, locale, previous_id, previous_sha, current_id, current_sha, progress_page;
    std::uint32_t ordinal;
    std::size_t page, block;
};
constexpr ReadingAdditionReplacement reading_addition_replacements[] = {
    // Exact discrepancy reported by the Work diagnostic: a provisional heading
    // (its text-independent heading contract) occupied the slot of the new table.
    // This is recovery of a local authoring version, not a claim that it was
    // ever committed to Git. The first 70 rows must still match independently.
    {"cpp_fundamentals__edition_es_1__repeticion_y_terminacion__for_y_limites_del_recorrido",
     "es", "u4l2_salida_segun_el_ultimo_panel",
     "a30d0555835b703d0dd5a90aabb0134813afd11904b5364f69f03b01695f6d7a",
     "u4l2_comparacion_de_paneles",
     "26ecb46d1a716a5919f94c05b1e13195af2aa54435d8066cf7552776eb5fb1db",
     "page_0002", 70, 13, 0}
};
std::optional<std::uint32_t> compatible_reading_replacement_prefix(
        const curriculum::Lesson& lesson, const JsonArray& previous, const JsonArray& current) {
    for (const auto& approval : reading_addition_replacements) {
        const auto index = approval.ordinal;
        if (lesson.id != approval.lesson || lesson.locale != approval.locale ||
                previous.Size() != index + 1 || current.Size() <= index ||
                lesson.state_layout.signatures.contains(std::string(approval.previous_id))) continue;
        const auto old_row = addition_record(approval.previous_id, approval.previous_sha,
            approval.page, approval.block, approval.progress_page);
        const auto new_row = addition_record(approval.current_id, approval.current_sha,
            approval.page, approval.block, approval.progress_page);
        if (previous.GetAt(index).Stringify() != old_row.Stringify() ||
                current.GetAt(index).Stringify() != new_row.Stringify()) continue;
        bool prefix_matches = true;
        for (std::uint32_t i = 0; i < index; ++i) {
            if (previous.GetAt(i).Stringify() != current.GetAt(i).Stringify()) {
                prefix_matches = false; break;
            }
        }
        if (prefix_matches) return index;
    }
    return std::nullopt;
}

JsonArray retirement_records(const curriculum::StateLayout& layout) {
    JsonArray result;
    for (const auto& retired : layout.retired) {
        JsonArray row;
        for (const auto* field : {&retired.id,&retired.page,&retired.next,&retired.sha256})
            row.Append(JsonValue::CreateStringValue(wide(*field)));
        result.Append(row);
    }
    return result;
}
std::string retirement_key(const curriculum::Lesson& lesson) {
    return "lesson_" + lesson.id + "_state_retired_v2_" + lesson.locale;
}
std::optional<std::string> retirement_state_update(const StateData& data, const curriculum::Lesson& lesson) {
    const auto& layout = lesson.state_layout;
    const auto key = retirement_key(lesson);
    const auto current = retirement_records(layout);
    if (find(data,"learning_progress",key)) {
        if (layout.version != 2) throw std::runtime_error("Falta el archivo historico de actividades retiradas.");
        const auto raw = string_value(data,"learning_progress",key);
        if (raw.empty()) throw std::runtime_error("El archivo de actividades retiradas no es valido.");
        const auto previous = JsonArray::Parse(wide(raw));
        if (previous.Size() > current.Size()) throw std::runtime_error("Se retiraron identidades del archivo historico.");
        for (std::uint32_t index = 0; index < previous.Size(); ++index)
            if (previous.GetAt(index).Stringify() != current.GetAt(index).Stringify())
                throw std::runtime_error("Cambio el contrato de una actividad retirada.");
        if (previous.Size() == current.Size()) return {};
    } else if (!current.Size()) return {};
    return utf8(current.Stringify());
}
std::string retirement_history_key(const curriculum::Lesson& lesson) {
    return "lesson_"+lesson.id+"_state_retirement_history_v2_"+lesson.locale;
}
std::optional<std::string> retirement_history_state_update(const StateData& data,const curriculum::Lesson& lesson) {
    const auto key=retirement_history_key(lesson);JsonArray current;
    for(const auto& snapshot:lesson.state_layout.retirement_history)
        current.Append(JsonValue::CreateStringValue(wide(snapshot.sha256)));
    if(find(data,"learning_progress",key)) {
        if(lesson.state_layout.version!=2)throw std::runtime_error("Falta el historial de lectura de las actividades retiradas.");
        const auto raw=string_value(data,"learning_progress",key);
        if(raw.empty())throw std::runtime_error("El historial de lectura retirado no es valido.");
        const auto previous=JsonArray::Parse(wide(raw));
        if(previous.Size()>current.Size())throw std::runtime_error("Se elimino una presentacion historica retirada.");
        for(std::uint32_t index=0;index<previous.Size();++index)
            if(previous.GetAt(index).Stringify()!=current.GetAt(index).Stringify())
                throw std::runtime_error("Cambio una presentacion historica retirada.");
        if(previous.Size()==current.Size())return {};
    } else if(!current.Size())return {};
    return utf8(current.Stringify());
}
std::string order_refinement_key(const curriculum::Lesson& lesson) {
    return "lesson_"+lesson.id+"_state_order_refinements_v1_"+lesson.locale;
}
std::optional<std::string> order_refinement_state_update(const StateData& data,const curriculum::Lesson& lesson) {
    const auto key=order_refinement_key(lesson);JsonArray current;
    for(const auto& refinement:lesson.state_layout.order_refinements) {
        JsonArray record;
        for(const auto* field:{&refinement.id,&refinement.sha256,&refinement.representation_signature})
            record.Append(JsonValue::CreateStringValue(wide(*field)));
        current.Append(record);
    }
    if(find(data,"learning_progress",key)) {
        if(lesson.state_layout.version!=2)throw std::runtime_error("Falta el mapa del refinamiento histórico de líneas.");
        const auto raw=string_value(data,"learning_progress",key);
        if(raw.empty())throw std::runtime_error("La procedencia de las líneas guardadas no es válida.");
        const auto previous=JsonArray::Parse(wide(raw));
        if(previous.Size()>current.Size())throw std::runtime_error("Se eliminó un refinamiento de líneas publicado.");
        for(std::uint32_t index=0;index<previous.Size();++index)
            if(previous.GetAt(index).Stringify()!=current.GetAt(index).Stringify())
                throw std::runtime_error("Cambió el origen o la representación de las líneas guardadas.");
        if(previous.Size()==current.Size())return {};
    } else if(!current.Size())return {};
    return utf8(current.Stringify());
}
std::string choice_revision_key(const curriculum::Lesson& lesson) {
    return "lesson_"+lesson.id+"_state_choice_revisions_v1_"+lesson.locale;
}
std::optional<std::string> choice_revision_state_update(const StateData& data,const curriculum::Lesson& lesson) {
    const auto key=choice_revision_key(lesson);JsonArray current;
    for(const auto& revision:lesson.state_layout.choice_revisions) {
        JsonArray row;for(const auto* field:{&revision.id,&revision.sha256,&revision.representation_signature})
            row.Append(JsonValue::CreateStringValue(wide(*field)));
        current.Append(row);
    }
    if(find(data,"learning_progress",key)) {
        if(lesson.state_layout.version!=2)throw std::runtime_error("Falta el mapa de las opciones históricas.");
        const auto raw=string_value(data,"learning_progress",key);
        if(raw.empty())throw std::runtime_error("La procedencia de las opciones guardadas no es válida.");
        const auto previous=JsonArray::Parse(wide(raw));
        if(previous.Size()>current.Size())throw std::runtime_error("Se eliminó una revisión publicada de opciones.");
        for(std::uint32_t index=0;index<previous.Size();++index)
            if(previous.GetAt(index).Stringify()!=current.GetAt(index).Stringify())throw std::runtime_error("Cambió la edición histórica de una opción guardada.");
        if(previous.Size()==current.Size())return {};
    }else if(!current.Size())return {};
    return utf8(current.Stringify());
}
std::string output_label_revision_key(const curriculum::Lesson& lesson) {
    return "lesson_"+lesson.id+"_state_output_label_revisions_v1_"+lesson.locale;
}
std::optional<std::string> output_label_revision_state_update(
        const StateData& data,const curriculum::Lesson& lesson) {
    const auto key=output_label_revision_key(lesson);JsonArray current;
    for(const auto& revision:lesson.state_layout.output_label_revisions) {
        JsonArray row;
        for(const auto* value:{&revision.id,&revision.before_sha256,
                &revision.after_sha256,&revision.history_sha256})
            row.Append(JsonValue::CreateStringValue(wide(*value)));
        row.Append(JsonValue::CreateNumberValue(static_cast<double>(revision.editorial_index)));
        current.Append(row);
    }
    if(find(data,"learning_progress",key)) {
        if(lesson.state_layout.version!=2)
            throw std::runtime_error("Falta el mapa de los rótulos de salida históricos.");
        const auto raw=string_value(data,"learning_progress",key);
        if(raw.empty())throw std::runtime_error("La procedencia de los rótulos guardados no es válida.");
        const auto previous=JsonArray::Parse(wide(raw));
        if(previous.Size()>current.Size())
            throw std::runtime_error("Se eliminó una revisión publicada de un rótulo de salida.");
        for(std::uint32_t index=0;index<previous.Size();++index)
            if(previous.GetAt(index).Stringify()!=current.GetAt(index).Stringify())
                throw std::runtime_error("Cambió la revisión histórica de un rótulo de salida guardado.");
        if(previous.Size()==current.Size())return {};
    }else if(!current.Size())return {};
    return utf8(current.Stringify());
}
std::string compile_check_key(const curriculum::Lesson& lesson) {
    return "lesson_"+lesson.id+"_state_compile_checks_v1_"+lesson.locale;
}
std::map<std::string,std::string> compile_check_contracts(const curriculum::Lesson& lesson) {
    std::map<std::string,std::string> contracts;
    // The append-only list protects adoption of historical, fixed recipes.
    // Authored projects use v2 publication history and a receipt keyed by the
    // full project, source selection and goal, independent of the explanation.
    const auto collect=[&](const curriculum::Block& block){if(block.compile_check&&!block.compile_check->project){
        JsonArray row;row.Append(JsonValue::CreateStringValue(wide(block.stable_id)));
        row.Append(JsonValue::CreateStringValue(wide(block.compile_check->diagnostic)));
        row.Append(JsonValue::CreateStringValue(wide(sha256(
            block.source_format_original_initial_code.value_or(block.initial_code)))));
        if(!contracts.emplace(block.stable_id,utf8(row.Stringify())).second)
            throw std::runtime_error("Una comprobación de diagnóstico tiene varios propietarios.");
    }};
    for(const auto& page:lesson.pages)for(const auto& block:page.blocks)collect(block);
    for(const auto& block:lesson.retired_blocks)collect(block);
    return contracts;
}
std::optional<std::string> compile_check_state_update(const StateData& data,const curriculum::Lesson& lesson) {
    const auto current=compile_check_contracts(lesson);const auto key=compile_check_key(lesson);
    if(const auto value=find(data,"learning_progress",key)){
        if(lesson.state_layout.version!=2||!std::holds_alternative<std::string>(*value))
            throw std::runtime_error("Falta la procedencia del diagnóstico de compilación; los datos se conservan.");
        const auto previous=JsonArray::Parse(wide(std::get<std::string>(*value)));std::set<std::string> seen;
        for(const auto& item:previous){
            if(item.ValueType()!=JsonValueType::Array)throw std::runtime_error("La procedencia del diagnóstico no es válida.");
            const auto row=item.GetArray();if(row.Size()!=3)throw std::runtime_error("La procedencia del diagnóstico está incompleta.");
            const auto id=utf8(row.GetStringAt(0));const auto found=current.find(id);
            if(!seen.insert(id).second||found==current.end()||found->second!=utf8(row.Stringify()))
                throw std::runtime_error("Cambió o se retiró un objetivo de diagnóstico publicado; los datos se conservan.");
        }
        if(seen.size()==current.size())return {};
    }else if(current.empty())return {};
    JsonArray result;for(const auto& [id,row]:current)result.Append(JsonArray::Parse(wide(row)));
    return utf8(result.Stringify());
}
std::string compiler_revision_key(const curriculum::Lesson& lesson) {
    return "lesson_"+lesson.id+"_state_compiler_revisions_v1_"+lesson.locale;
}
std::optional<std::string> compiler_revision_state_update(const StateData& data,const curriculum::Lesson& lesson) {
    const auto key=compiler_revision_key(lesson);JsonArray current;
    for(const auto& revision:lesson.state_layout.compiler_revisions) {
        JsonArray row;for(const auto* field:{&revision.id,&revision.sha256,&revision.current_payload})row.Append(JsonValue::CreateStringValue(wide(*field)));
        for(const auto& reference:revision.references)for(const auto* field:{&reference.id,&reference.sha256,&reference.current_payload})row.Append(JsonValue::CreateStringValue(wide(*field)));
        current.Append(row);
    }
    if(find(data,"learning_progress",key)) {
        if(lesson.state_layout.version!=2)throw std::runtime_error("Falta el mapa de las comprobaciones históricas del compilador.");
        const auto raw=string_value(data,"learning_progress",key);if(raw.empty())throw std::runtime_error("La procedencia del compilador no es válida.");
        const auto previous=JsonArray::Parse(wide(raw));if(previous.Size()>current.Size())throw std::runtime_error("Se eliminó una ampliación publicada del compilador.");
        for(std::uint32_t index=0;index<previous.Size();++index)if(previous.GetAt(index).Stringify()!=current.GetAt(index).Stringify())
            throw std::runtime_error("Cambió el contrato histórico de una comprobación del compilador.");
        if(previous.Size()==current.Size())return {};
    }else if(!current.Size())return {};
    return utf8(current.Stringify());
}
std::string compiler_case_order_key(const curriculum::Lesson& lesson) {
    return "lesson_"+lesson.id+"_state_compiler_case_order_revisions_v1_"+lesson.locale;
}
std::optional<std::vector<std::string>> compiler_case_order_state_update(
        const StateData& data,const curriculum::Lesson& lesson) {
    std::vector<std::string> current;
    for(const auto& revision:lesson.state_layout.compiler_case_order_revisions)
        current.push_back(revision.record_sha256);
    if(const auto stored=find(data,"learning_progress",compiler_case_order_key(lesson))) {
        const auto previous=std::get_if<std::vector<std::string>>(stored);
        if(lesson.state_layout.version!=2||!previous||previous->empty()||previous->size()>current.size())
            throw std::runtime_error("Falta la historia del orden de casos publicado; los datos se conservan.");
        if(!std::equal(previous->begin(),previous->end(),current.begin()))
            throw std::runtime_error("Cambió una permutación publicada de casos; los datos se conservan.");
        if(previous->size()==current.size())return {};
    }else if(current.empty())return {};
    return current;
}
std::string compiler_case_revision_key(const curriculum::Lesson& lesson) {
    return "lesson_"+lesson.id+"_state_compiler_case_revisions_v1_"+lesson.locale;
}
std::optional<std::vector<std::string>> compiler_case_revision_state_update(
        const StateData& data,const curriculum::Lesson& lesson) {
    std::vector<std::string> current;
    for(const auto& revision:lesson.state_layout.compiler_case_revisions)
        current.push_back(revision.record_sha256);
    if(const auto stored=find(data,"learning_progress",compiler_case_revision_key(lesson))) {
        const auto previous=std::get_if<std::vector<std::string>>(stored);
        if(lesson.state_layout.version!=2||!previous||previous->empty()||previous->size()>current.size())
            throw std::runtime_error("Falta la historia de los casos publicados; los datos se conservan.");
        if(!std::equal(previous->begin(),previous->end(),current.begin()))
            throw std::runtime_error("Cambió una revisión publicada de casos; los datos se conservan.");
        if(previous->size()==current.size())return {};
    }else if(current.empty())return {};
    return current;
}
std::string editorial_returns_key(const curriculum::Lesson& lesson) {
    return "lesson_"+lesson.id+"_state_editorial_returns_v1_"+lesson.locale;
}
bool has_editorial_return(const curriculum::Lesson& lesson) {
    return lesson.state_layout.has_editorial_returns;
}
// Same canonical framing as the content loader/Python fingerprint, including
// the complete previousBlock archive. Object property order is immaterial.
void editorial_edge_canonical(const IJsonValue& value,std::string& output,unsigned depth=0) {
    if(depth>64)throw std::runtime_error("La prueba del retorno editorial es demasiado profunda.");
    const auto string=[&](const winrt::hstring& text){const auto bytes=utf8(text);output+='s'+std::to_string(bytes.size())+':'+bytes;};
    if(value.ValueType()==JsonValueType::String)string(value.GetString());
    else if(value.ValueType()==JsonValueType::Null)output+='z';
    else if(value.ValueType()==JsonValueType::Boolean)output+=value.GetBoolean()?'t':'f';
    else if(value.ValueType()==JsonValueType::Array){
        output+='[';for(const auto& item:value.GetArray())editorial_edge_canonical(item,output,depth+1);output+=']';
    }
    else if(value.ValueType()==JsonValueType::Object){
        output+='{';std::map<std::wstring,IJsonValue> sorted;
        for(const auto& property:value.GetObject())sorted.emplace(std::wstring(property.Key()),property.Value());
        for(const auto& [name,item]:sorted){string(winrt::hstring(name));editorial_edge_canonical(item,output,depth+1);}output+='}';
    }else if(value.ValueType()==JsonValueType::Number){
        const auto number=value.GetNumber();
        if(!std::isfinite(number)||std::abs(number)>9007199254740991.0||std::trunc(number)!=number)
            throw std::runtime_error("La prueba editorial necesita números enteros exactos.");
        output+='n'+std::to_string(static_cast<std::int64_t>(number))+';';
    }else throw std::runtime_error("La prueba del retorno editorial contiene tipos no compatibles.");
}
std::optional<std::string> editorial_returns_state_update(const StateData& data,const curriculum::Lesson& lesson) {
    const auto key=editorial_returns_key(lesson);const auto stored=find(data,"learning_progress",key);
    if(!stored&&!has_editorial_return(lesson))return {};
    const auto& layout=lesson.state_layout;
    if(layout.version!=2||layout.locale!=lesson.locale||layout.raw_json.empty())
        throw std::runtime_error("Falta la historia del retorno editorial; los datos se conservan.");
    if(stored&&!find(data,"learning_progress","lesson_"+lesson.id+"_state_lineage_v2_"+lesson.locale))
        throw std::runtime_error("La procedencia del retorno editorial no tiene su familia de estado; los datos se conservan.");
    const auto proofs=object(layout.raw_json).GetNamedArray(L"editorial");
    if(proofs.Size()>100000)throw std::runtime_error("La historia editorial supera el límite permitido.");
    JsonArray current;std::optional<std::uint32_t> first_return;
    for(const auto& proof:proofs){
        if(!first_return&&proof.GetObject().HasKey(L"returnTo"))first_return=current.Size();
        std::string frame;editorial_edge_canonical(proof,frame);current.Append(JsonValue::CreateStringValue(wide(sha256(frame))));
    }
    if(!first_return)throw std::runtime_error("Se retiró el retorno editorial publicado; los datos se conservan.");
    if(stored){
        const auto raw=std::get_if<std::string>(stored);
        if(!raw||raw->empty())throw std::runtime_error("La procedencia guardada del retorno editorial no es válida.");
        const auto previous=JsonArray::Parse(wide(*raw));
        if(previous.Size()<=*first_return||previous.Size()>current.Size())
            throw std::runtime_error("La historia del retorno editorial está truncada o no corresponde a su publicación.");
        for(std::uint32_t index=0;index<previous.Size();++index){
            const auto value=previous.GetAt(index);
            if(value.ValueType()!=JsonValueType::String||value.GetString()!=current.GetStringAt(index))
                throw std::runtime_error("Cambió el orden o el contenido de una prueba editorial publicada; los datos se conservan.");
        }
        if(previous.Size()==current.Size())return {};
    }
    return utf8(current.Stringify());
}
}
static void prepare_lesson_state_staged(StateData& data, const curriculum::Lesson& lesson) try {
    windows::ensure_winrt_apartment();
    const auto& layout = lesson.state_layout; const auto base = "lesson_" + lesson.id;
    // Validate the archive before any lineage/adoption writes can take place.
    const auto retirement_update = retirement_state_update(data,lesson);
    const auto retirement_history_update = retirement_history_state_update(data,lesson);
    const auto order_refinement_update = order_refinement_state_update(data,lesson);
    const auto choice_revision_update = choice_revision_state_update(data,lesson);
    const auto output_label_revision_update = output_label_revision_state_update(data,lesson);
    const auto compiler_revision_update = compiler_revision_state_update(data,lesson);
    const auto compiler_case_order_update = compiler_case_order_state_update(data,lesson);
    const auto compiler_case_revision_update = compiler_case_revision_state_update(data,lesson);
    const auto compile_check_update = compile_check_state_update(data,lesson);
    const auto editorial_returns_update = editorial_returns_state_update(data,lesson);
    const auto old_pin_key = base + "_state_lineage_v1";
    const bool has_old_pin = find(data, "learning_progress", old_pin_key) != nullptr;
    const auto old_pin = string_value(data, "learning_progress", old_pin_key);
    const auto owner = string_value(data, "learning_progress", base + "_state_v1_owner_locale");
    if (layout.version != 2 && find(data, "learning_progress", base + "_state_lineage_v2_" + lesson.locale))
        throw std::runtime_error("Falta el mapa de estado de esta familia; no se usan posiciones visibles.");
    if (!layout.version) {
        if (has_old_pin && (!find(data, "learning_progress", base + "_state_v1_owner_locale") || owner == lesson.locale))
            throw std::runtime_error("Falta el mapa historico del progreso guardado.");
        return;
    }
    if (layout.version == 2 && has_old_pin && old_pin != layout.legacy_lineage) {
        const auto other = layout.family.find(owner);
        const bool proven_other = !owner.empty() && owner != lesson.locale && other != layout.family.end() &&
            lineage_of(other->second.origin) == old_pin;
        if (!proven_other) throw std::runtime_error("La familia historica del progreso no coincide.");
    }
    const auto suffix = layout.version == 2 ? "v2_" + layout.locale : "v1";
    const auto pin_key = base + "_state_lineage_" + suffix;
    const auto pages_key = base + "_read_pages_" + suffix;
    const auto blocks_key = base + "_read_blocks_" + suffix;
    const auto unmapped_key = base + "_unmapped_read_blocks_" + suffix;
    const auto additions_key = base + "_state_additions_v2_" + layout.locale;
    const auto pin = string_value(data, "learning_progress", pin_key);
    if (find(data, "learning_progress", pin_key)) {
        if (pin != layout.lineage) throw std::runtime_error("Las identidades originales del progreso cambiaron.");
        if (layout.version == 2) {
            const auto raw = string_value(data, "learning_progress", additions_key);
            if (raw.empty()) throw std::runtime_error("Faltan las identidades de actividades nuevas.");
            const auto previous = JsonArray::Parse(wide(raw));
            auto current = addition_records(layout);
            if (previous.Size() > current.Size()) throw std::runtime_error("Cambieron las actividades nuevas.");
            const auto matches_prefix = [&](const JsonArray& manifest) {
                for (std::uint32_t index = 0; index < previous.Size(); ++index)
                    if (previous.GetAt(index).Stringify() != manifest.GetAt(index).Stringify()) return false;
                return true;
            };
            std::size_t compatible_count = previous.Size();
            bool replaced_reading_addition = false;
            if (!matches_prefix(current)) {
                // Compare the whole prefix against one real publication. A
                // mixture of valid individual rows is not a valid manifest.
                const auto published = addition_records(layout, true);
                if (!layout.published_reading_code_signatures.empty() && matches_prefix(published)) {
                    current = published;
                } else if (const auto prefix = compatible_reading_replacement_prefix(lesson, previous, current)) {
                    compatible_count = *prefix;
                    replaced_reading_addition = true;
                } else {
                    throw std::runtime_error("Cambio la propiedad de una actividad nueva.");
                }
            }
            auto coverage = classify_read_coverage(layout, set_value(data, pages_key),
                set_value(data, blocks_key), compatible_count);
            auto archive = find(data, "learning_progress", unmapped_key)
                ? set_value(data, unmapped_key) : std::vector<std::string>{};
            // A reviewed replacement must persist even when the row count
            // is unchanged. Its previous read ID (if any) is archived above;
            // the replacement and later additions have not yet been read.
            const auto manifest = replaced_reading_addition || previous.Size() != current.Size()
                ? std::optional{utf8(current.Stringify())} : std::nullopt;
            auto& prefs = data.preferences["learning_progress"];
            if (!coverage.unmapped.empty()) {
                std::set<std::string> archived(archive.begin(), archive.end());
                for (const auto& id : coverage.unmapped)
                    if (archived.insert(id).second) archive.push_back(id);
                prefs[unmapped_key] = std::move(archive);
                prefs[blocks_key] = std::move(coverage.known);
            }
            if (manifest) prefs[additions_key] = *manifest;
        } else if (!classify_read_coverage(layout, set_value(data, pages_key), set_value(data, blocks_key), 0).unmapped.empty()) {
            throw std::runtime_error("Bloque guardado ajeno a esta familia.");
        }
        if (retirement_update) data.preferences["learning_progress"][retirement_key(lesson)] = *retirement_update;
        if (retirement_history_update) data.preferences["learning_progress"][retirement_history_key(lesson)] = *retirement_history_update;
        if (order_refinement_update) data.preferences["learning_progress"][order_refinement_key(lesson)] = *order_refinement_update;
        if (choice_revision_update) data.preferences["learning_progress"][choice_revision_key(lesson)] = *choice_revision_update;
        if (output_label_revision_update) data.preferences["learning_progress"][output_label_revision_key(lesson)] = *output_label_revision_update;
        if (compiler_revision_update) data.preferences["learning_progress"][compiler_revision_key(lesson)] = *compiler_revision_update;
        if (compiler_case_order_update) data.preferences["learning_progress"][compiler_case_order_key(lesson)] = *compiler_case_order_update;
        if (compiler_case_revision_update) data.preferences["learning_progress"][compiler_case_revision_key(lesson)] = *compiler_case_revision_update;
        if (compile_check_update) data.preferences["learning_progress"][compile_check_key(lesson)] = *compile_check_update;
        if (editorial_returns_update) data.preferences["learning_progress"][editorial_returns_key(lesson)] = *editorial_returns_update;
        return;
    }
    if (find(data, "learning_progress", pages_key) || find(data, "learning_progress", blocks_key) ||
        (layout.version == 2 && (find(data, "learning_progress", additions_key) || find(data,"learning_progress",unmapped_key) ||
                               find(data,"learning_progress",retirement_key(lesson)) ||
                               find(data,"learning_progress",retirement_history_key(lesson)) ||
                               find(data,"learning_progress",order_refinement_key(lesson)) ||
                               find(data,"learning_progress",choice_revision_key(lesson)) ||
                               find(data,"learning_progress",output_label_revision_key(lesson)) ||
                               find(data,"learning_progress",compiler_revision_key(lesson)) ||
                               find(data,"learning_progress",compiler_case_order_key(lesson)) ||
                               find(data,"learning_progress",compiler_case_revision_key(lesson)) ||
                               find(data,"learning_progress",compile_check_key(lesson)) ||
                               find(data,"learning_progress",editorial_returns_key(lesson)))))
        throw std::runtime_error("Migracion de estado incompleta; no se reemplaza el progreso.");
    std::vector<std::string> pages, blocks, unmapped;
    const bool started = bool_value(data, base + "_started");
    const bool adopt = layout.version == 2 && has_old_pin && old_pin == layout.legacy_lineage;
    auto reached = legacy_page_frontier(data,lesson,!adopt);
    if(started&&!reached&&!adopt)reached=0;
    if (reached) {
        for (std::size_t index = 0; index <= *reached; ++index) {
            pages.push_back(layout.origin[index].id);
            blocks.insert(blocks.end(), layout.origin[index].blocks.begin(), layout.origin[index].blocks.end());
        }
    }
    if (adopt) {
        const auto previous_pages=set_value(data,base+"_read_pages_v1"),previous_blocks=set_value(data,base+"_read_blocks_v1");
        auto coverage = classify_read_coverage(layout, previous_pages, previous_blocks, 0);
        unmapped = std::move(coverage.unmapped);
        // Union the preserved legacy arrival prefix with actual mapped visits;
        // adopting v2 cannot discard a later page merely because review moved
        // the current bookmark backwards before the migration.
        for(const auto& id:previous_pages)if(std::find(pages.begin(),pages.end(),id)==pages.end())pages.push_back(id);
        for(const auto& id:coverage.known)if(std::find(blocks.begin(),blocks.end(),id)==blocks.end())blocks.push_back(id);
    }
    auto& prefs = data.preferences["learning_progress"];
    prefs[pin_key] = layout.lineage; prefs[pages_key] = pages; prefs[blocks_key] = blocks;
    if (layout.version == 2) {
        if (!unmapped.empty()) prefs[unmapped_key]=std::move(unmapped);
        prefs[additions_key] = utf8(addition_records(layout).Stringify());
        if (adopt) prefs[base + "_state_v1_owner_locale"] = lesson.locale;
    }
    if (retirement_update) prefs[retirement_key(lesson)] = *retirement_update;
    if (retirement_history_update) prefs[retirement_history_key(lesson)] = *retirement_history_update;
    if (order_refinement_update) prefs[order_refinement_key(lesson)] = *order_refinement_update;
    if (choice_revision_update) prefs[choice_revision_key(lesson)] = *choice_revision_update;
    if (output_label_revision_update) prefs[output_label_revision_key(lesson)] = *output_label_revision_update;
    if (compiler_revision_update) prefs[compiler_revision_key(lesson)] = *compiler_revision_update;
    if (compiler_case_order_update) prefs[compiler_case_order_key(lesson)] = *compiler_case_order_update;
    if (compiler_case_revision_update) prefs[compiler_case_revision_key(lesson)] = *compiler_case_revision_update;
    if (compile_check_update) prefs[compile_check_key(lesson)] = *compile_check_update;
    if (editorial_returns_update) prefs[editorial_returns_key(lesson)] = *editorial_returns_update;
    if (started && !find(data, "learning_progress", base + "_page")) prefs[base + "_page"] = std::int64_t{0};
} catch (const winrt::hresult_error&) {
    throw std::runtime_error("Los metadatos del progreso no son compatibles; no se usan direcciones visibles.");
}
static void apply_publication_coverage(StateData& data,const curriculum::Lesson& lesson) {
    const auto& layout=lesson.state_layout;
    const auto base="lesson_"+lesson.id;
    const auto key=base+"_publication_"+lesson.locale;
    const auto* previous=find(data,"learning_progress",key);
    if(!previous&&!layout.has_publication_history)return;
    const auto* saved=previous?std::get_if<std::vector<std::string>>(previous):nullptr;
    if((previous&&!saved)||!layout.has_publication_history||
            (saved&&saved->size()>layout.publication_epochs.size()))
        throw std::runtime_error("El historial curricular guardado pertenece a una revisión diferente.");
    const auto known=saved?saved->size():0;
    std::vector<std::string> digests;
    for(const auto& epoch:layout.publication_epochs)digests.push_back(epoch.digest);
    if(saved&&!std::equal(saved->begin(),saved->end(),digests.begin()))
        throw std::runtime_error("La publicación ha sustituido el historial de lectura guardado.");
    if(known==digests.size())return;
    const auto page_key=base+"_read_pages_v2_"+lesson.locale,block_key=base+"_read_blocks_v2_"+lesson.locale;
    auto pages=set_value(data,page_key),blocks=set_value(data,block_key);
    std::set<std::string> reached(pages.begin(),pages.end()),read(blocks.begin(),blocks.end());
    for(auto i=known;i<layout.publication_epochs.size();++i) {
        const auto& epoch=layout.publication_epochs[i];
        for(const auto& id:epoch.changed_blocks)read.erase(id);
        for(const auto& page:epoch.pages)
            if(!page.blocks.empty()&&std::ranges::all_of(page.blocks,[&](const auto& id){return read.contains(id);}))
                reached.insert(page.id);
    }
    auto& prefs=data.preferences["learning_progress"];
    prefs[block_key]=std::vector<std::string>(read.begin(),read.end());
    prefs[page_key]=std::vector<std::string>(reached.begin(),reached.end());
    prefs[key]=std::move(digests);
}
void prepare_lesson_state(StateData& data,const curriculum::Lesson& lesson) {
    windows::ensure_winrt_apartment();
    if(!lesson.state_layout.has_publication_history&&!find(data,"learning_progress","lesson_"+lesson.id+"_publication_"+lesson.locale)
        &&lesson.state_layout.compiler_revisions.empty()&&!find(data,"learning_progress",compiler_revision_key(lesson))
        &&lesson.state_layout.compiler_case_order_revisions.empty()&&!find(data,"learning_progress",compiler_case_order_key(lesson))
        &&lesson.state_layout.compiler_case_revisions.empty()&&!find(data,"learning_progress",compiler_case_revision_key(lesson))
        &&std::ranges::none_of(lesson.pages,[](const auto& page){
            return std::ranges::any_of(page.blocks,[](const auto& block){return block.compile_check.has_value();});})
        &&std::ranges::none_of(lesson.retired_blocks,[](const auto& block){return block.compile_check.has_value();})
        &&!find(data,"learning_progress",compile_check_key(lesson))
        &&!find(data,"learning_progress",editorial_returns_key(lesson))&&!has_editorial_return(lesson)) {
        // Preserve legacy map-node lifetime when no compiler expansion,
        // case revision, editorial return or pinned rollback needs adoption.
        prepare_lesson_state_staged(data,lesson);return;
    }
    // All provenance and compiler receipt checks complete before publishing
    // any lineage, adoption marker or projected case. Errors preserve bytes.
    auto staged=data;prepare_lesson_state_staged(staged,lesson);
    apply_publication_coverage(staged,lesson);
    windows::prepare_compiler_puzzle_revisions(staged,lesson);
    for(const auto& page:lesson.pages)for(const auto& block:page.blocks)
        if(block.compile_check)windows::validate_compiler_puzzle_state(staged,lesson,block);
    for(const auto& block:lesson.retired_blocks)if(block.compile_check)windows::validate_compiler_puzzle_state(staged,lesson,block);
    data=std::move(staged);
}
StateData prepare_validated_lesson_state(const StateData& data, const curriculum::Lesson& lesson, std::string_view route_id) try {
    auto metadata = data;
    prepare_lesson_state(metadata, lesson);
    (void)current_page(metadata, lesson);
    std::vector<const curriculum::Block*> preserved_blocks;
    for (const auto& page : lesson.pages) for (const auto& block : page.blocks) preserved_blocks.push_back(&block);
    for (const auto& block : lesson.retired_blocks) preserved_blocks.push_back(&block);
    for (const auto* preserved : preserved_blocks) {
        const auto& block = *preserved;
        if (block.type == curriculum::BlockType::cpp_compiler) {
            windows::validate_compiler_puzzle_state(data,lesson,block);
            (void)get_draft(data, curriculum::draft_key(route_id, lesson, block),
                            block.initial_code, block.standard_input.value_or(""));
            continue;
        }
        if (block.type != curriculum::BlockType::multiple_choice && block.type != curriculum::BlockType::order_code &&
            block.type != curriculum::BlockType::output_prediction && block.type != curriculum::BlockType::fill_code &&
            block.type != curriculum::BlockType::inline_fill_code && block.type != curriculum::BlockType::drag_fill_code) continue;
        const auto response = get_response(data, lesson, block);
        if (!response) continue;
        bool correct = false;
        if (block.type == curriculum::BlockType::multiple_choice) {
            if (response->selected < -1 || (response->selected >= 0 &&
                static_cast<std::uint64_t>(response->selected) >= block.options.size()))
                throw std::runtime_error("Una opcion guardada no pertenece a esta actividad; la importacion no se ha publicado.");
            if (response->correct && response->selected >= 0)
                correct = curriculum::evaluate_choice(block, static_cast<std::size_t>(response->selected)).correct;
        } else if (block.type == curriculum::BlockType::order_code) {
            std::set<std::int64_t> seen;
            for (const auto index : response->order)
                if (index < 0 || static_cast<std::uint64_t>(index) >= block.fragments.size() || !seen.insert(index).second)
                    throw std::runtime_error("El orden guardado contiene bloques ajenos o repetidos.");
            if (!response->order.empty() && response->order.size() != block.fragments.size())
                throw std::runtime_error("La cantidad de bloques guardados no coincide con esta actividad; se conserva el origen.");
            if (response->correct) {
                std::vector<std::size_t> order;
                for (const auto index : response->order) order.push_back(static_cast<std::size_t>(index));
                correct = curriculum::evaluate_order(block, order).correct;
            }
        } else if (block.type == curriculum::BlockType::inline_fill_code || block.type == curriculum::BlockType::drag_fill_code) {
            const auto raw = response->raw_json.empty() ? JsonObject() : object(response->raw_json);
            const auto inline_fill = block.type == curriculum::BlockType::inline_fill_code;
            const auto field = inline_fill ? L"answers" : L"slots";
            const auto values = raw.HasKey(field) ? raw.GetNamedArray(field) : JsonArray{};
            const auto expected_count = inline_fill ? block.answers.size() : block.correct_order.size();
            if (values.Size() && values.Size() != expected_count)
                throw std::runtime_error("La cantidad de huecos guardados no coincide con esta actividad; se conserva el origen.");
            if (inline_fill) {
                std::vector<std::string> answers;
                for (const auto& item : values) answers.push_back(utf8(item.GetString()));
                if (response->correct) correct = curriculum::evaluate_hole_answers(block,answers).correct;
            } else {
                std::vector<std::size_t> selected; std::set<std::int64_t> used;
                for (const auto& item : values) {
                    const auto slot = json_integer(item.GetNumber());
                    if (slot < -1 || (slot >= 0 && (static_cast<std::uint64_t>(slot) >= block.choices.size() || !used.insert(slot).second)))
                        throw std::runtime_error("Los huecos guardados contienen fichas ajenas o repetidas; se conserva el origen.");
                    selected.push_back(slot < 0 ? std::numeric_limits<std::size_t>::max() : static_cast<std::size_t>(slot));
                }
                if (response->correct) correct = curriculum::evaluate_drag_answers(block,selected).correct;
            }
        } else if (response->correct) correct = saved_text_answer_correct(block,response->answer);
        if (response->correct && !correct)
            throw std::runtime_error("Una respuesta marcada correcta no es compatible con el contrato de esta actividad; sus datos no se han reemplazado.");
    }
    return metadata;
} catch (const winrt::hresult_error&) {
    throw std::runtime_error("La respuesta guardada contiene huecos o tipos incompatibles; sus datos se conservan.");
}
void validate_lesson_state(const StateData& data, const curriculum::Lesson& lesson, std::string_view route_id) {
    (void)prepare_validated_lesson_state(data, lesson, route_id);
}
void save_current_page(StateData& data, const curriculum::Lesson& lesson, std::size_t page) {
    prepare_lesson_state(data, lesson);
    (void)mark_page_reached(data,lesson,page);
    set_saved_page(data, lesson.id, curriculum::storage_page(lesson, page));
}
std::size_t current_page(const StateData& data, const curriculum::Lesson& lesson) {
    if (!find(data, "learning_progress", "lesson_" + lesson.id + "_page")) return 0;
    return curriculum::display_page(lesson, saved_page(data, lesson.id));
}
} // namespace lgaed::state
