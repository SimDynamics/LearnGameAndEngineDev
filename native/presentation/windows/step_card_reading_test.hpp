#pragma once

namespace step_card_reading_test {

curriculum::Lesson lesson_with_card() {
    const auto example=windows::load_lesson(std::filesystem::path(build::source_root)/
        "docs/examples/for_visual_lesson.json");
    const auto& blocks=example.pages.at(0).blocks;
    const auto card=std::ranges::find_if(blocks,[](const auto& block){
        return block.simulation&&block.simulation->view==curriculum::SimulationViewMode::stepCard;
    });
    check(card!=blocks.end()&&card->simulation->execution->steps.size()==15,
        "Missing fifteen-step loop in the visual lesson");
    return windows::parse_lesson_json(std::string(R"({"id":"qa_step_card_reading","title":"Recorrido","pages":[{"blocks":[)")+
        card->raw_json+R"(,{"type":"paragraph","text":"La lectura continúa después de los quince pasos."}]}]})");
}

void run(const std::shared_ptr<windows::NarrationWorker>& backend) {
    const auto lesson=lesson_with_card();
    Fixture f(backend,false,true,true,"es",lesson,false,0,true,true,{},[](state::StateData& data){
        data.preferences["native_windows"]["ui_language"]=std::string("es");
    });
    update_lesson_preferences(f.view,[](state::StateData& data){data.preferences["lesson_narration_settings"]["rate"]=3.;});
    f.reader->settings_changed();
    check(f.snapshot().rate==3.,"The fixture did not use the learner's playback speed");
    f.reader->set_qa_playback_muted(true);
    const auto reopen=[&]{
        f.reader.reset();
        check(flush_lesson_view(f.view),"Cannot save partial loop reading");
        DestroyWindow(f.view);
        f.view=create_lesson_view(f.host,f.environment,lesson);
        check(f.view!=nullptr,"Cannot reopen the saved loop");
        MoveWindow(f.view,0,0,980,720,TRUE);
        LessonViewHooks hooks;
        hooks.content_changed=[&](HWND){if(f.reader)f.reader->content_changed();};
        set_lesson_view_hooks(f.view,std::move(hooks));
        f.reader=std::make_unique<LessonReader>(f.view,f.environment,backend,[]{});
        f.reader->set_qa_playback_muted(true);
        f.ready();
        check(!f.snapshot().allocated&&!f.snapshot().playing,"Reopening autoplayed the simulation");
    };
    const auto button=[&](int id){
        const auto card=GetParent(child(f.view,1600));
        const auto control=GetDlgItem(card,id);
        check(control&&IsWindowEnabled(control),"Missing enabled step card control "+std::to_string(id));
        SendMessageW(control,BM_CLICK,0,0);
        pump();
    };
    const auto next=[&]{button(112);};
    const auto previous=[&]{button(111);};
    const auto playing_step=[&](std::size_t index) {
        const auto key="/simulation/execution/"+std::to_string(index)+"/";
        wait([&]{
            const auto s=f.snapshot();
            if(s.index>=s.segments.size())return false;
            check(s.segments[s.index].block!=1,"Narration escaped to the next paragraph before the last step");
            return s.allocated&&s.playing&&s.segments[s.index].region.find(key)!=std::string::npos&&s.offset>0;
        },"real playback in loop step "+std::to_string(index+1),180000);
    };
    const auto waiting_after=[&](std::size_t index) {
        const auto key="/simulation/execution/"+std::to_string(index)+"/";
        wait([&]{
            const auto s=f.snapshot();
            if(s.index>=s.segments.size())return false;
            check(!s.finished&&s.segments[s.index].block!=1,"Reader left an incomplete step card");
            if(!s.waiting_gate||s.segments[s.index].region.find(key)==std::string::npos)return false;
            const auto& part=s.segments[s.index];
            check(!s.allocated&&!s.playing&&part.duration_ms>0&&s.offset+1>=part.duration_ms,
                "The reader waited before the actual step audio ended");
            for(std::size_t i=s.index+1;i<s.segments.size();++i)
                check(s.segments[i].region.find(key)==std::string::npos,"Skipped a spoken region at the end of the step");
            return true;
        },"reader waits for the next loop step after "+std::to_string(index+1),180000);
        const auto status=f.snapshot().status_text;
        check(status.find("Pulsa Siguiente")!=std::string::npos,
            "Missing Spanish Next guidance after step "+std::to_string(index+1)+": "+status);
    };

    // Browsing forward while silent must never earn listening credit.
    next();
    f.reader->toggle();
    playing_step(0);
    waiting_after(0);
    f.reader->seek_seconds(100000);
    {
        const auto s=f.snapshot();
        check(!s.finished&&!s.playing&&s.index<s.segments.size()&&s.segments[s.index].block==0,
            "A forward seek escaped the first step boundary");
    }
    next();
    playing_step(1);
    f.reader->pause();
    // Browse back through an already read step and ahead past the partially read one.
    previous();
    next();
    next();
    check(!f.snapshot().playing,"Browsing steps overrode an explicit pause");
    f.reader->toggle();
    playing_step(1);
    waiting_after(1);

    // Close in the middle of the third step. The two complete steps must be
    // retained, while the incomplete third still has to finish before step four.
    next();
    playing_step(2);
    f.reader->pause();
    reopen();
    f.reader->toggle();
    for(std::size_t index=2;index<15;++index) {
        playing_step(index);
        if(index==5){
            // The first five receipts were earned by the real player above.
            // Recreate the preceding reader's exact sixth-step script and park
            // its persisted cursor inside the formerly spoken active row.
            f.reader->pause();
            f.ready();
            const auto current=f.snapshot();
            const auto page=lesson_page_state(f.view);
            const auto old=previous_step_card_lesson_reading_regions(f.view);
            std::vector<windows::NarrationSegment> script;
            std::optional<std::size_t> fragment;
            const auto regions=lesson_reading_regions(f.view);
            const auto owner=std::ranges::find_if(regions,[](const auto& region){
                return region.reading_step&&region.reading_step->index==5;
            });
            check(owner!=regions.end(),"Missing current sixth-step owner");
            const auto receipt=owner->reading_step->card_key+"/"+owner->reading_step->source_digest;
            for(const auto& region:old){
                const auto sentences=backend->plan(region.source_text,"es",{},region.reading_context,
                    region.math_mode,windows::NarrationOutputDataPolicy::current,region.text_semantics,
                    windows::NarrationSemanticPolicy::current,false,"ef_dora");
                if(region.key.ends_with("/simulation/execution/5/fragment")){
                    check(!sentences.empty()&&region.source_text.starts_with("Activo"),
                        "The historical sixth-step script has no active row");
                    fragment=script.size();
                }
                script.insert(script.end(),sentences.begin(),sentences.end());
            }
            const auto old_key=backend->identity(page.narration_page_identity,"es","ef_dora",script);
            check(fragment.has_value()&&old_key!=current.key&&
                state::integer_value(read_lesson_state(f.view),"lesson_narration_steps",receipt)==5,
                "The old active-row bookmark or its five earned steps could not be reconstructed");
            f.reader.reset();
            update_lesson_preferences(f.view,[&](state::StateData& data){
                const narration::Position paused{static_cast<std::int64_t>(*fragment),321,
                    static_cast<std::int64_t>(*fragment),false};
                const auto history=narration::begin({},old_key,"qa-old-reader",paused,{},page.narration_page_identity);
                narration::write_history(data,history);
            });
            reopen();
            const auto restored=f.snapshot();
            const auto first=std::ranges::find_if(restored.segments,[](const auto& part){
                return part.region.find("/simulation/execution/5/")!=std::string::npos;
            });
            check(first!=restored.segments.end()&&first->region.ends_with("/variable/i")&&
                restored.index==static_cast<std::size_t>(first-restored.segments.begin())&&restored.offset==0&&
                !restored.finished&&state::integer_value(read_lesson_state(f.view),"lesson_narration_steps",receipt)==5,
                "An old active-row bookmark lost the next spoken variable or changed the five earned steps");
            const auto history=narration::read_history(read_lesson_state(f.view));
            check(std::ranges::any_of(history.entries,[&](const auto& entry){return entry.key==restored.key;})&&
                std::ranges::none_of(history.entries,[&](const auto& entry){return entry.key==old_key;}),
                "The old active-row history did not migrate to the current script");
            f.reader->toggle();
            playing_step(index);
        }
        if(index+1<15) {
            waiting_after(index);
            next();
        }
    }
    // Observe real playback of the final recording, not just entry into step fifteen.
    bool played_last=false;
    wait([&]{
        const auto s=f.snapshot();
        if(s.index>=s.segments.size())return false;
        const auto& part=s.segments[s.index];
        const auto final_step=[](const auto& segment){return segment.region.find("/simulation/execution/14/")!=std::string::npos;};
        if(s.allocated&&s.playing&&s.offset>0&&final_step(part)&&
                std::none_of(s.segments.begin()+s.index+1,s.segments.end(),final_step))
            played_last=true;
        if(part.block!=1)return false;
        check(played_last,"The reader skipped the final step's last recording");
        return s.allocated&&s.playing&&s.offset>0;
    },"following paragraph plays after fifteen heard steps",180000);
    wait([&]{return f.snapshot().finished;},"real playback of the following paragraph finishes");
    const auto complete=f.snapshot();
    reopen();
    const auto restored=f.snapshot();
    check(restored.finished&&restored.index<restored.segments.size()&&restored.segments[restored.index].block==1&&
          restored.segments[restored.index].region==complete.segments[complete.index].region&&
          restored.offset==complete.offset&&!restored.waiting_gate,
          "Reopening a finished loop discarded its final narration bookmark or reopened an earned gate");
    std::cout<<"PASS stepCard: all fifteen heard steps, Next guidance, seek, revisit, partial and finished reopen and subsequent prose\n";
}
} // namespace step_card_reading_test
