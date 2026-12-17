#include "core/audio_schedule.hpp"
#include <iostream>
#include <stdexcept>
using namespace lgaed;
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
int main(){try{
    const std::vector<narration::CurriculumAudioPage> pages{
        {{"es","programming","p1","u1","l1"},{},0,"es"},
        {{"es","programming","p1","u1","l1"},{},1,"es"},
        {{"es","programming","p1","u2","l2"},{},0,"es"},
        {{"es","programming","p1","u2","l2"},{},1,"es"},
        {{"es","programming","p2","u3","l3"},{},0,"es"},
        {{"es","math_physics","m1","mu1","ml1"},{},0,"es"},
        {{"es","math_physics","m1","mu1","ml1"},{},1,"es"}};
    auto order=narration::audio_schedule(pages,{"es","programming","p1","u2","l2"},1);
    check(order==std::vector<std::size_t>{4,0,1,2,5,6},"The next curricular page did not precede the saved route turn or background included the active page");
    order=narration::audio_schedule(pages,{"es","programming","p1","u2"},{},"math_physics");
    check(order==std::vector<std::size_t>{2,3,4,0,1,5,6},"An open unit must start at its first page, then advance through later courses");
    order=narration::audio_schedule(pages,{"es","programming","p2"},{});
    check(order==std::vector<std::size_t>{4,0,1,2,3,5,6},"An open course must finish its route before starting another");
    order=narration::audio_schedule(pages,{"es","math_physics"},{},"programming");
    check(order==std::vector<std::size_t>{5,6,0,1,2,3,4},"A route selection must override the saved home turn");
    order=narration::audio_schedule(pages,{"es","programming","p1","u2","l2"},{},"math_physics");
    check(order==std::vector<std::size_t>{2,3,4,0,1,5,6},"An open lesson without a concrete page must include its first page");
    order=narration::audio_schedule(pages,{"es"},{},"math_physics");
    check(order==std::vector<std::size_t>{5,6,0,1,2,3,4},"Home must scan cached pages without consuming a route turn");
    order=narration::audio_schedule(pages,{"es"},{},"programming");
    check(order==std::vector<std::size_t>{0,1,2,3,4,5,6},"Next route recovery changed");
    order=narration::audio_schedule(pages,{"es","programming","p2"},{},"math_physics");
    check(order==std::vector<std::size_t>{4,0,1,2,3,5,6},"A saved home turn displaced the selected course");
    order=narration::audio_schedule(pages,{"es","math_physics","m1","mu1","ml1"},1,"programming");
    check(order==std::vector<std::size_t>{5,0,1,2,3,4},"At the end of mathematics, wrap to the first mathematics page");
    order=narration::audio_schedule(pages,{"es","programming","p1","u1","l1"},0,"math_physics");
    check(order==std::vector<std::size_t>{1,2,3,4,5,6},"The active first page must be reserved for foreground work");
    order=narration::audio_schedule(pages,{"es","math_physics","m1","mu1","ml1"},99,"programming");
    check(order==std::vector<std::size_t>{5,6,0,1,2,3,4},"A removed selection must not suppress any available page");
    const std::vector<narration::CurriculumAudioPage> one_route(pages.begin(),pages.begin()+5);
    check(narration::audio_schedule(one_route,{"es"},{},"math_physics")==std::vector<std::size_t>{0,1,2,3,4},"An exhausted or unavailable route prevented the other route from finishing");
    check(narration::audio_schedule({}, {"es"},{}).empty(),"Empty catalog must terminate");
    auto updated=pages;
    updated[4].source_revision="replaced";
    auto published=pages[3];
    published.page=2;published.page_id="added";
    updated.insert(updated.begin()+4,published);
    order=narration::audio_schedule(updated,{"es","programming","p1","u2","l2"},0,"math_physics");
    check(order==std::vector<std::size_t>{3,4,5,0,1,6,7},"Additions and replacements must follow nearer pages and precede earlier lessons");
    std::cout<<"PASS studied-page exclusion, route/course/unit/lesson selection, publication order, saved home turns, exhausted route and empty catalog\n";
    return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
