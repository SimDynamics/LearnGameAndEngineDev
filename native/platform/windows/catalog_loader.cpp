#include "platform/windows/catalog_loader.hpp"
#include "core/catalog_layout.hpp"
#include "platform/windows/catalog_resource_version.hpp"
#include "platform/windows/content_loader.hpp"
#include "platform/windows/published_math_restore.hpp"
#include "platform/windows/state_store.hpp"
#include "platform/windows/compiler_completion.hpp"
#include "platform/windows/winrt_apartment.hpp"

#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <stdexcept>

namespace lgaed::windows {
namespace {
using namespace winrt::Windows::Data::Json;
using namespace curriculum;
void require(bool condition, std::string_view message) { if (!condition) throw std::runtime_error("Catálogo: " + std::string(message)); }
std::string text(const JsonObject& object, const wchar_t* name) {
    const auto value = object.GetNamedValue(name); require(value.ValueType() == JsonValueType::String,"se esperaba texto.");
    return winrt::to_string(value.GetString());
}
struct Resolved { std::filesystem::path path; std::string locale; };
Resolved resolve(const std::filesystem::path& root, std::string_view locale, const std::filesystem::path& relative,
                 bool exact_locale = false) {
    for (const auto language : {std::string(locale),std::string("es")}) {
        if (exact_locale && language != locale) continue;
        const auto path = root / language / relative;
        state::require_safe_path(path);
        if (std::filesystem::is_regular_file(state::native_io_path(path))) return {path,language};
    }
    return {};
}
struct CatalogDocument { IJsonValue value; std::string source; };
CatalogDocument read(const std::filesystem::path& path, std::size_t maximum = 8 * 1024 * 1024) {
    const auto bytes = state::read_bytes(path,maximum);
    std::string source(reinterpret_cast<const char*>(bytes.data()),bytes.size());
    if (source.starts_with("\xEF\xBB\xBF")) source.erase(0,3);
    return {JsonValue::Parse(winrt::to_hstring(source)),std::move(source)};
}
struct EditionResourceIdentity {
    std::optional<CourseEdition> edition;
    std::string id, course_id, unit_id, title;
};
EditionResourceIdentity edition_resource_identity(const std::filesystem::path& asset,
                                                  std::string_view locale) {
    struct Cached {
        std::filesystem::file_time_type stamp;
        std::uintmax_t size = 0;
        std::int64_t change_time = 0;
        EditionResourceIdentity identity;
    };
    static std::mutex lock;
    static std::map<std::pair<std::filesystem::path,std::string>,Cached> entries;
    const auto path = state::native_io_path(asset);
    const auto stamp = std::filesystem::last_write_time(path);
    const auto size = std::filesystem::file_size(path);
    const auto change_time = catalog_resource_change_time(path);
    const auto cache_key = std::make_pair(asset,std::string(locale));
    {
        const std::lock_guard guard(lock);
        const auto found = entries.find(cache_key);
        if (found != entries.end() && found->second.stamp == stamp &&
            found->second.size == size && found->second.change_time == change_time)
            return found->second.identity;
    }
    const auto document = read(asset,32 * 1024 * 1024);
    const auto object = document.value.GetObject();
    EditionResourceIdentity result;
    result.edition = parse_course_edition_metadata(document.source,locale);
    if (object.HasKey(L"id")) result.id = text(object,L"id");
    if (object.HasKey(L"courseId")) result.course_id = text(object,L"courseId");
    if (object.HasKey(L"unitId")) result.unit_id = text(object,L"unitId");
    if (result.edition) {
        result.title = text(object,L"title");
        require(!result.title.empty(),"el recurso de edición necesita un título real.");
    }
    require(std::filesystem::last_write_time(path) == stamp &&
            std::filesystem::file_size(path) == size &&
            catalog_resource_change_time(path) == change_time,
        "el recurso de edición cambió durante la lectura.");
    {
        const std::lock_guard guard(lock);
        if (entries.size() >= 2048) entries.erase(entries.begin());
        entries[cache_key] = Cached{stamp,size,change_time,result};
    }
    return result;
}

std::shared_ptr<const CatalogLayout> authored_layout(const std::filesystem::path& root,std::string_view locale) {
    const auto file=root/std::string(locale)/"catalogLayout.json";
    validate_catalog_location(CatalogLocation{std::string(locale)});
    if(!std::filesystem::exists(state::native_io_path(file)))return {};
    validate_course_edition_physical_path(root,file);
    const auto stamp=catalog_resource_change_time(state::native_io_path(file));
    struct Cached {std::int64_t stamp;std::shared_ptr<const CatalogLayout> layout;};
    static std::mutex lock;
    static std::map<std::filesystem::path,Cached> cache;
    {
        const std::lock_guard guard(lock);
        const auto it=cache.find(file);if(it!=cache.end()&&it->second.stamp==stamp)return it->second.layout;
    }
    auto layout=std::make_shared<CatalogLayout>();
    const auto json=read(file).value.GetObject();
    require(json.GetNamedNumber(L"version")==1,"versión de catalogLayout no admitida");
    CatalogLocation home;home.authored=true;home.locale=locale;
    const wchar_t* collections[]={L"routes",L"courses",L"units",L"lessons"};
    const auto parse=[&](auto&& again,const JsonObject& section,const CatalogLocation& parent,std::size_t depth)->void{
        const auto rows=section.GetNamedArray(collections[depth]);
        require(rows.Size()>0&&rows.Size()<=10000,"lista curricular vacía o demasiado grande");
        for(const auto& row:rows){
            const auto item=row.GetObject();
            CatalogLayoutNode node;
            node.id=text(item,L"id");node.title=text(item,L"title");
            require(course_edition_identifier(node.id,256),"identidad curricular vacía o inválida");
            node.location=parent;
            if(depth==3){node.location.lesson=node.id;validate_catalog_location(node.location);}
            else node.location=catalog_child(parent,node.id);
            if(item.HasKey(L"prerequisites")){
                for(const auto& prerequisite:item.GetNamedArray(L"prerequisites"))
                    node.prerequisites.push_back(winrt::to_string(prerequisite.GetString()));
            }
            if(depth==3){
                node.asset=text(item,L"asset");
                const std::filesystem::path path=node.asset;
                const bool math=std::find(path.begin(),path.end(),std::filesystem::path("math_physics"))!=path.end();
                node.domain=item.HasKey(L"domain")?text(item,L"domain"):(math?"math_physics":"programming");
                require(node.domain=="math_physics"||node.domain=="programming","ámbito de lección inválido en "+node.id);
                require(node.asset.find('\\')==std::string::npos&&!path.empty()&&!path.is_absolute()&&!path.has_root_name()&&path.extension()==".json"&&
                    path.generic_string()==node.asset,"ruta de lección inválida en "+node.id);
                for(auto it=path.begin();it!=path.end();++it){
                    const auto name=std::next(it)==path.end()?it->stem():*it;
                    require(course_edition_identifier(name.string(),256),"componente de ruta inválido en "+node.id);
                }
            }
            const auto location=node.location;
            layout->append(std::move(node));
            if(depth<3)again(again,item,location,depth+1);
        }
    };
    parse(parse,json,home,0);
    if(json.HasKey(L"successors"))for(const auto& pair:json.GetNamedObject(L"successors")){
        auto id=winrt::to_string(pair.Key());
        require(course_edition_identifier(id,256),"identidad de continuación inválida");
        layout->successors.emplace(std::move(id),winrt::to_string(pair.Value().GetString()));
    }
    layout->validate();
    require(stamp==catalog_resource_change_time(state::native_io_path(file)),"el manifiesto cambió durante su lectura");
    const std::lock_guard guard(lock);
    if(cache.size()>=32)cache.clear();
    cache.insert_or_assign(file,Cached{stamp,layout});
    return layout;
}
CatalogEntry layout_entry(const std::filesystem::path& root,const CatalogLayoutNode& node){
    CatalogEntry entry{node.id,node.title,node.number,true,{},node.location.locale};
    if(node.asset.empty())return entry;
    entry.asset=root/node.location.locale/node.asset;
    entry.curriculum_root=root;entry.domain=node.domain;
    validate_course_edition_physical_path(root,entry.asset);
    const auto identity=edition_resource_identity(entry.asset,entry.asset_locale);
    require(identity.id==entry.id,"el recurso pertenece a otra lección: "+node.asset);
    return entry;
}
CatalogPage authored_page(const std::filesystem::path& root,const CatalogLayout& layout,CatalogLocation location){
    location.authored=true;validate_catalog_location(location);
    location.lesson.clear();
    const std::string id(CatalogLayout::last_id(location));
    if(!id.empty()){
        const auto it=layout.nodes.find(id);
        require(it!=layout.nodes.end()&&it->second.location==location,"la ubicación no está publicada en su índice padre: "+id);
    }
    CatalogPage page{location,id.empty()?"Rutas de aprendizaje":layout.nodes.at(id).title,{}};
    for(const auto& child:layout.children.at(id))page.entries.push_back(layout_entry(root,layout.nodes.at(child)));
    return page;
}

std::string route_title(std::string_view route, std::string_view locale) {
    if (route == "programming") return locale == "fr" ? "Programmation avancée et architecture des moteurs" : locale == "en" ? "Advanced Programming and Engine Architecture" : "Programación Avanzada y Arquitectura de Motores";
    return locale == "fr" ? "Mathématiques et physique" : locale == "en" ? "Mathematics and Physics" : "Matemáticas y Física";
}
std::shared_ptr<const Lesson> progress_metadata(const CatalogEntry& entry) {
    struct Cached {
        std::filesystem::file_time_type stamp;
        std::uintmax_t size = 0;
        std::int64_t change_time = 0;
        std::shared_ptr<const Lesson> lesson;
    };
    static std::mutex lock;
    static std::map<std::pair<std::filesystem::path,std::string>,Cached> entries;
    // Metadata may be served from the timestamp/size cache. Do not let a
    // late symlink/junction replacement bypass the physical-edition guard.
    if (!entry.curriculum_root.empty())validate_course_edition_physical_path(entry.curriculum_root,entry.asset);
    else if (uses_course_edition_namespace(entry.id)) {
        const auto root = entry.asset.parent_path().parent_path().parent_path()
            .parent_path().parent_path();
        validate_course_edition_physical_path(root, entry.asset);
    }
    const auto path = state::native_io_path(entry.asset);
    const auto stamp = std::filesystem::last_write_time(path);
    const auto size = std::filesystem::file_size(path);
    // Legacy lessons retain their existing cache contract. For new editions
    // also track the file-change timestamp so a same-length edit with an
    // explicitly restored LastWriteTime cannot borrow cached lesson credit.
    const auto change_time = (!entry.curriculum_root.empty()||uses_course_edition_namespace(entry.id)) ?
        catalog_resource_change_time(path) : std::int64_t{};
    const auto key = std::make_pair(entry.asset,entry.asset_locale);
    {
        const std::lock_guard guard(lock);
        const auto found = entries.find(key);
        if (found != entries.end() && found->second.stamp == stamp &&
            found->second.size == size && found->second.change_time == change_time &&
            found->second.lesson->catalog_domain==entry.domain) {
            require(found->second.lesson->id == entry.id,"el recurso de progreso pertenece a otra lección.");
            return found->second.lesson;
        }
    }
    auto lesson = std::make_shared<Lesson>(entry.curriculum_root.empty()?load_lesson_progress_metadata(path,entry.asset_locale):
        parse_lesson_progress_metadata(read(path,32*1024*1024).source,entry.asset_locale));
    lesson->source_path=entry.asset;lesson->catalog_domain=entry.domain;
    require(lesson->id == entry.id,"el recurso de progreso pertenece a otra lección.");
    require(std::filesystem::last_write_time(path) == stamp &&
            std::filesystem::file_size(path) == size &&
            (!change_time || catalog_resource_change_time(path) == change_time),
        "el contenido cambió durante la lectura del progreso.");
    {
        const std::lock_guard guard(lock);
        if (entries.size() >= 2048) entries.erase(entries.begin());
        entries[key] = Cached{stamp,size,change_time,lesson};
    }
    return lesson;
}
CatalogProgress lesson_progress(const CatalogEntry& entry,const state::StateData& data,
                               const CatalogMathCompletion& math_correct) {
    if (!entry.available) return {};
    const auto lesson = progress_metadata(entry);
    // Android initializes immutable state-layout ownership when loading the
    // lesson. Do the same on a private read-only projection; catalog rendering
    // never changes preferences or migrates the student's actual stored data.
    state::StateData metadata;
    if (const auto domain = data.preferences.find("learning_progress"); domain != data.preferences.end()) {
        const auto prefix = "lesson_" + lesson->id + '_';
        for (const auto& [key,value] : domain->second)
            if (key.starts_with(prefix)) metadata.preferences["learning_progress"].emplace(key,value);
    }
    if(lesson->state_layout.has_publication_history){
        const auto prefix="compiler-puzzle/v1/"+lesson->locale+'/'+lesson->id+'/';
        if(const auto domain=data.preferences.find("native_windows");domain!=data.preferences.end())
            for(auto it=domain->second.lower_bound(prefix);it!=domain->second.end()&&it->first.starts_with(prefix);++it)
                metadata.preferences["native_windows"].insert(*it);
    }
    state::prepare_lesson_state(metadata,*lesson);
    bool pending = false;
    auto result = catalog_lesson_page_progress(metadata,*lesson,[&](const Block& block) {
        if(block.type==BlockType::cpp_compiler)return compiler_puzzle_progress_completed(data,*lesson,block)||
            (!block.previous_assessments.empty()&&compiler_puzzle_progress_completed(metadata,*lesson,block));
        const auto saved = state::get_response(data,*lesson,block);
        if(!saved)return false;
        if(block.type!=BlockType::math_puzzle)return saved->correct;
        if(!math_completion_candidate(block,*saved))return false;
        if (!math_correct) { pending = true; return false; }
        const auto verified = math_correct(block,*saved,lesson->locale);
        if (!verified) { pending = true; return false; }
        return *verified;
    });
    result.pending_validation = pending;
    return result;
}
}
curriculum::CatalogPage load_catalog(const std::filesystem::path& content_root, const curriculum::CatalogLocation& location) {
    ensure_winrt_apartment(); state::require_safe_path(content_root);
    require(std::filesystem::is_directory(state::native_io_path(content_root)),"no existe la carpeta curricular.");
    try {
        if(const auto layout=authored_layout(content_root,location.locale))return authored_page(content_root,*layout,location);
        require(!location.authored,"no existe el manifiesto de la edición guardada");
        validate_catalog_location(location);
        CatalogPage result{location,{},{}};
        const auto level = catalog_level(location);
        std::optional<CourseEdition> parent_edition;
        if (level == CatalogLevel::routes) {
            result.title = location.locale == "fr" ? "Parcours" : location.locale == "en" ? "Learning paths" : "Rutas de aprendizaje";
            for (const auto id : {"programming","math_physics"}) {
                const auto asset = resolve(content_root,location.locale,catalog_index_path(catalog_child(location,id)));
                result.entries.push_back({id,route_title(id,location.locale),0,!asset.path.empty(),asset.path,asset.locale});
            }
            return result;
        }
        if (level == CatalogLevel::units || level == CatalogLevel::lessons) {
            const auto parent = load_catalog(content_root,catalog_parent(location));
            const auto& owner = level == CatalogLevel::units ? location.course : location.unit;
            require(std::ranges::any_of(parent.entries,[&](const auto& entry) { return entry.id == owner; }),
                "la ubicación no está publicada en su índice padre.");
        }
        if (level == CatalogLevel::lessons) {
            auto course = location; course.unit.clear(); course.lesson.clear();
            const auto owner = resolve(content_root,location.locale,catalog_index_path(course));
            require(!owner.path.empty(),"no existe el índice padre de la edición.");
            // A reserved unit namespace identifies an edition before its
            // JSON has been loaded, so reject a physical alias first.
            if (uses_course_edition_namespace(location.unit))
                validate_course_edition_physical_path(content_root, owner.path);
            const auto parent = read(owner.path);
            parent_edition = parse_course_edition_metadata(parent.source,owner.locale);
            if (parent_edition)
                validate_course_edition_physical_path(content_root, owner.path);
        }
        const auto asset = resolve(content_root,parent_edition ? parent_edition->locale : location.locale,
            catalog_index_path(location),parent_edition.has_value());
        require(!asset.path.empty(),"este índice todavía no contiene material instalado.");
        if (parent_edition)
            validate_course_edition_physical_path(content_root, asset.path);
        const auto document = read(asset.path);
        const auto& json = document.value;
        std::optional<CourseEdition> edition;
        JsonArray entries;
        if (level == CatalogLevel::courses) {
            entries = json.GetArray(); result.title = route_title(location.route,location.locale);
        } else {
            const auto object = json.GetObject(); result.title = text(object,L"title");
            edition = parse_course_edition_metadata(document.source,asset.locale);
            if (edition) {
                validate_course_edition_physical_path(content_root, asset.path);
                require(edition->course_id == location.course,"la edición pertenece a otro curso.");
            }
            if (level == CatalogLevel::units) {
                require(text(object,L"id") == location.course,"el índice pertenece a otro curso.");
                require(!uses_course_edition_namespace(location.course),"el ID del curso no puede usar un espacio de unidad reservado.");
                entries = object.GetNamedArray(L"units");
            } else {
                require(text(object,L"courseId") == location.course && text(object,L"unitId") == location.unit,"el índice pertenece a otra unidad.");
                require(edition == parent_edition,"la unidad no pertenece a la edición activa de su curso.");
                require(edition ? course_edition_unit_id(*edition,location.unit) :
                    !uses_course_edition_namespace(location.unit),"la unidad necesita la edición correspondiente.");
                entries = object.GetNamedArray(L"lessons");
            }
        }
        require(entries.Size() <= 10000,"demasiadas entradas.");
        std::set<std::string> ids;
        for (const auto& value : entries) {
            const auto item = value.GetObject(); CatalogEntry entry;
            entry.id = text(item,L"id"); entry.title = text(item,L"title");
            require(!entry.title.empty() && ids.insert(entry.id).second,"título vacío o identificador duplicado.");
            if (edition) require(level == CatalogLevel::units ? course_edition_unit_id(*edition,entry.id) :
                course_edition_lesson_id(*edition,entry.id),"la entrada mezcla identidades de otra edición.");
            else require(!uses_course_edition_namespace(entry.id),"un espacio de edición reservado necesita su descriptor.");
            const auto number = item.GetNamedValue(L"number");
            require(number.ValueType() == JsonValueType::Number,"número de entrada inválido.");
            const auto ordinal = number.GetNumber();
            require(std::isfinite(ordinal) && ordinal >= 1 && ordinal <= 1000000 && std::trunc(ordinal) == ordinal,"número de entrada inválido.");
            entry.number = static_cast<std::size_t>(ordinal);
            // IDs and persisted progress are stable even when a new course
            // shifts displayed ordinals. A malformed numbering sequence must
            // not be accepted as a second source of navigation order.
            // This single rule applies at course, unit and lesson levels.
            require(entry.number == result.entries.size() + 1,
                "Los índices curriculares deben numerarse desde 1 y sin huecos ni repeticiones.");
            const auto relative = level == CatalogLevel::lessons ? catalog_lesson_path(location,entry.id)
                : catalog_index_path(catalog_child(location,entry.id));
            const auto installed = resolve(content_root,edition ? edition->locale : location.locale,relative,edition.has_value());
            entry.asset = installed.path; entry.asset_locale = installed.locale; entry.available = !entry.asset.empty();
            if (edition) {
                require(entry.available,"la edición activa tiene una entrada sin recurso en su idioma.");
                validate_course_edition_physical_path(content_root, entry.asset);
                const auto child = edition_resource_identity(entry.asset,entry.asset_locale);
                require(child.edition == edition,"el recurso no declara la misma edición que su índice.");
                // An index may have the correct owner and generation yet
                // display a different lesson or unit title. Authenticate
                // what the student sees against the actual asset every time
                // metadata is refreshed; the cache retains the same title.
                require(child.title == entry.title,
                    "el título del índice no coincide con el recurso de edición.");
                if (level == CatalogLevel::units)
                    require(child.course_id == edition->course_id && child.unit_id == entry.id,
                        "el recurso de unidad pertenece a otro índice.");
                else require(child.id == entry.id,"el recurso de lección pertenece a otro índice.");
            }
            result.entries.push_back(std::move(entry));
        }
        return result;
    } catch (const winrt::hresult_error& error) {
        throw std::runtime_error("Índice curricular inválido: " + winrt::to_string(error.message()));
    }
}
curriculum::CatalogScope catalog_scope(const std::filesystem::path& root,const curriculum::CatalogLocation& location) {
    if(const auto layout=authored_layout(root,location.locale)){
        auto target=location;target.authored=true;validate_catalog_location(target);
        const auto id=CatalogLayout::last_id(target);
        if(!id.empty()){
            const auto it=layout->nodes.find(id);
            require(it!=layout->nodes.end()&&it->second.location==target,"ubicación de progreso ajena al manifiesto");
        }
        CatalogScope scope;
        for(const auto& lesson:layout->lessons){
            const auto& where=layout->nodes.at(lesson).location;
            if((target.route.empty()||target.route==where.route)&&(target.course.empty()||target.course==where.course)&&
               (target.unit.empty()||target.unit==where.unit)&&(target.lesson.empty()||target.lesson==lesson))scope.lessons.push_back(lesson);
        }
        return scope;
    }
    auto list_location = location; list_location.lesson.clear();
    const auto page = load_catalog(root,list_location); CatalogScope result;
    if (!location.course.empty()) result.courses.push_back(location.course);
    if (!location.unit.empty()) result.units.push_back(location.unit);
    if (!location.lesson.empty()) {
        // An announced legacy lesson can be listed without its material.
        // Keep that row in the unit catalog, but never authorize a targeted
        // progress/reset scope for a lesson the learner cannot open.
        require(std::ranges::any_of(page.entries,[&](const auto& entry) {
            return entry.id == location.lesson && entry.available;
        }),"la lección no está publicada con un recurso disponible.");
        result.lessons.push_back(location.lesson); return result;
    }
    for (const auto& entry : page.entries) {
        if (catalog_level(location) == CatalogLevel::lessons) { result.lessons.push_back(entry.id); continue; }
        if (!entry.available) continue;
        const auto child = catalog_scope(root,catalog_child(location,entry.id));
        for (const auto& id : child.courses) if (std::ranges::find(result.courses,id) == result.courses.end()) result.courses.push_back(id);
        for (const auto& id : child.units) if (std::ranges::find(result.units,id) == result.units.end()) result.units.push_back(id);
        result.lessons.insert(result.lessons.end(),child.lessons.begin(),child.lessons.end());
    }
    return result;
}
curriculum::CatalogProgress catalog_entry_progress(const std::filesystem::path& root,
    const curriculum::CatalogLocation& parent,const curriculum::CatalogEntry& entry,
    const state::StateData& data,const CatalogMathCompletion& math_correct) {
    if (!entry.available) return {};
    const auto page = load_catalog(root,parent);
    const auto published = std::ranges::find_if(page.entries,[&](const auto& item) {
        return item.id == entry.id && item.asset == entry.asset && item.asset_locale == entry.asset_locale;
    });
    require(published != page.entries.end(),"el progreso no pertenece a la entrada publicada.");
    if(page.location.authored&&catalog_level(page.location)!=CatalogLevel::lessons){
        const auto layout=authored_layout(root,parent.locale);
        const auto scope=catalog_scope(root,catalog_child(page.location,entry.id));
        CatalogProgress total{0,scope.lessons.size(),0,100*scope.lessons.size()};
        for(const auto& id:scope.lessons){
            const auto current=lesson_progress(layout_entry(root,layout->nodes.at(id)),data,math_correct);
            total.completed+=catalog_lesson_completed(data,id)&&current.total&&current.completed==current.total&&!current.pending_validation;
            total.learning_completed+=current.percentage();
            total.pending_validation|=current.pending_validation;
        }
        return total;
    }
    switch (catalog_level(parent)) {
    case CatalogLevel::courses:
        return catalog_progress(data,catalog_scope(root,catalog_child(parent,entry.id)));
    case CatalogLevel::units: {
        const auto unit = catalog_child(parent,entry.id);
        const auto lessons = load_catalog(root,unit);
        const auto scope = catalog_scope(root,unit);
        std::vector<CatalogProgress> progress;
        for (const auto& lesson : lessons.entries) progress.push_back(lesson_progress(lesson,data,math_correct));
        return catalog_unit_learning_progress(data,scope,progress);
    }
    case CatalogLevel::lessons:
        return lesson_progress(entry,data,math_correct);
    default:
        return {};
    }
}
std::optional<curriculum::CatalogLocation> next_catalog_lesson(const std::filesystem::path& root,
    const curriculum::CatalogLocation& current,bool between_units,bool between_courses) {
    if(const auto layout=authored_layout(root,current.locale)){
        const auto at=std::ranges::find(layout->lessons,current.lesson);
        if(at==layout->lessons.end()||std::next(at)==layout->lessons.end())return {};
        const auto& next=layout->nodes.at(*std::next(at)).location;
        if(current.route!=next.route||(!between_courses&&current.course!=next.course)||(!between_units&&current.unit!=next.unit))return {};
        return next;
    }
    validate_catalog_location(current); require(!current.lesson.empty(),"la continuación necesita una lección publicada.");
    auto unit = current; unit.lesson.clear(); const auto lessons = load_catalog(root,unit);
    const auto selected = std::ranges::find_if(lessons.entries,[&](const auto& entry) { return entry.id == current.lesson; });
    require(selected != lessons.entries.end() && selected->available,"la lección actual no está disponible en su índice.");
    for (auto entry = std::next(selected); entry != lessons.entries.end(); ++entry)
        if (entry->available) { auto result = unit; result.lesson = entry->id; return result; }
    auto course = unit; course.unit.clear(); const auto units = load_catalog(root,course);
    const auto selected_unit = std::ranges::find_if(units.entries,[&](const auto& entry) { return entry.id == current.unit; });
    require(selected_unit != units.entries.end(),"la unidad actual no pertenece a su curso.");
    const auto first_lesson = [&](const curriculum::CatalogLocation& target_course,const curriculum::CatalogEntry& entry)
        -> std::optional<curriculum::CatalogLocation> {
        if (!entry.available) return {};
        const auto target_unit = catalog_child(target_course,entry.id); const auto page = load_catalog(root,target_unit);
        for (const auto& lesson : page.entries) if (lesson.available) { auto result = target_unit; result.lesson = lesson.id; return result; }
        return {};
    };
    for (auto entry = std::next(selected_unit); entry != units.entries.end(); ++entry) {
        if (!entry->available) continue;
        const auto next = first_lesson(course,*entry);
        if (next) return between_units ? next : std::nullopt;
    }
    if (!between_courses) return {};
    auto route = course; route.course.clear(); const auto courses = load_catalog(root,route);
    const auto selected_course = std::ranges::find_if(courses.entries,[&](const auto& entry) { return entry.id == current.course; });
    require(selected_course != courses.entries.end(),"el curso actual no pertenece a su ruta.");
    for (auto entry = std::next(selected_course); entry != courses.entries.end(); ++entry) {
        if (!entry->available) continue;
        const auto target_course = catalog_child(route,entry->id); const auto target_units = load_catalog(root,target_course);
        for (const auto& target_unit : target_units.entries) if (const auto next = first_lesson(target_course,target_unit)) return next;
    }
    return {};
}
curriculum::CatalogEntry published_catalog_lesson(const std::filesystem::path& root,std::string_view locale,std::string_view id){
    ensure_winrt_apartment();
    const auto layout=authored_layout(root,locale);
    require(layout!=nullptr,"falta el manifiesto de la lección");
    const auto node=layout->nodes.find(id);
    require(node!=layout->nodes.end()&&!node->second.location.lesson.empty(),"la lección ya no está publicada");
    return layout_entry(root,node->second);
}
curriculum::Lesson load_published_lesson(const std::filesystem::path& root,const std::filesystem::path& path,std::string_view locale){
    ensure_winrt_apartment();
    const auto layout=authored_layout(root,locale);
    if(!layout)return load_lesson(path,locale);
    const auto relative=state::native_io_path(path).lexically_relative(state::native_io_path(root/std::string(locale))).generic_string();
    const auto match=std::ranges::find_if(layout->lessons,[&](const auto& id){return layout->nodes.at(id).asset==relative;});
    require(match!=layout->lessons.end(),"el archivo de lección no está publicado en el manifiesto activo");
    const auto entry=layout_entry(root,layout->nodes.at(*match));
    auto lesson=parse_lesson_json(read(entry.asset,32*1024*1024).source,entry.asset_locale);
    require(lesson.id==entry.id,"la lección cambió de propietario durante la apertura");
    lesson.source_path=entry.asset;lesson.catalog_domain=entry.domain;
    return lesson;
}
curriculum::CatalogLocation recover_catalog_location(const std::filesystem::path& root,CatalogLocation saved){
    if(saved.locale=="es"||saved.locale=="en"||saved.locale=="fr")
        if(const auto layout=authored_layout(root,saved.locale))return layout->recover(saved);
    saved.authored=false;
    return catalog_recover_location(saved,[&](const CatalogLocation& location){(void)load_catalog(root,location);return true;});
}
std::optional<CatalogLocation> authored_lesson_destination(const std::filesystem::path& root,
        const CatalogLocation& saved,const state::StateData& data,const CatalogMathCompletion& math_correct){
    const auto layout=authored_layout(root,saved.locale);
    if(!layout)return {};
    const auto* destination=layout->resolve(saved.lesson);
    if(!destination)return {};
    while(destination->location.lesson.empty())
        destination=&layout->nodes.at(layout->children.at(destination->id).front());
    // A revised prerequisite may lead to an earlier lesson with its own requirements.
    std::map<std::string,bool> complete;
    for(;;){
        const auto requirements=layout->requirements(destination->location);
        const auto missing=std::ranges::find_if(requirements,[&](const auto& id){
            if(!complete.contains(id)){
                bool valid=catalog_lesson_completed(data,id);
                if(valid){
                    const auto status=lesson_progress(layout_entry(root,layout->nodes.at(id)),data,math_correct);
                    valid=status.total&&status.completed==status.total&&!status.pending_validation;
                }
                complete.emplace(id,valid);
            }
            return !complete.at(id);
        });
        if(missing==requirements.end())return destination->location;
        destination=&layout->nodes.at(*missing);
    }
}
std::optional<curriculum::CatalogEntry> active_catalog_lesson(const std::filesystem::path& root,
    const curriculum::CatalogLocation& current,std::string_view active_lesson_id) {
    auto listing = current; listing.lesson.clear();
    validate_catalog_location(listing);
    if (catalog_level(listing) != curriculum::CatalogLevel::lessons || active_lesson_id.empty()) return {};
    const auto lessons = load_catalog(root,listing);
    const auto selected = std::ranges::find_if(lessons.entries,[&](const auto& entry) {
        return entry.id == active_lesson_id && entry.available;
    });
    if (selected == lessons.entries.end()) return {};
    return *selected;
}
} // namespace lgaed::windows
