#include "core/audio_schedule.hpp"
#include <algorithm>

namespace lgaed::narration {
std::vector<std::size_t> audio_schedule(std::span<const CurriculumAudioPage> pages,
    const curriculum::CatalogLocation& current,std::optional<std::size_t> current_page,std::string_view next) {
    const std::string_view route=current.route.empty()?next:std::string_view(current.route);
    const auto selected=[&](const CurriculumAudioPage& page){
        if(current_page)return page.location==current&&page.page==*current_page;
        const auto& location=page.location;
        return location.locale==current.locale&&location.authored==current.authored&&
            (current.course.empty()||location.course==current.course)&&
            (current.unit.empty()||location.unit==current.unit)&&
            (current.lesson.empty()||location.lesson==current.lesson);
    };
    std::vector<std::size_t> result;
    result.reserve(pages.size());
    std::optional<std::size_t> pivot;
    for(std::size_t i=0;i<pages.size();++i){
        if(pages[i].location.route!=route)continue;
        if(!current.route.empty()&&!pivot&&selected(pages[i])){
            pivot=result.size();
            if(current_page)continue; // Foreground owns this page only.
        }
        result.push_back(i);
    }
    // The catalog already includes additions and replacements in their actual
    // positions. A distant revision cannot jump over a nearer missing page.
    if(pivot)std::rotate(result.begin(),result.begin()+static_cast<std::ptrdiff_t>(*pivot),result.end());
    for(std::size_t i=0;i<pages.size();++i)
        if(pages[i].location.route!=route)result.push_back(i);
    return result;
}
}
