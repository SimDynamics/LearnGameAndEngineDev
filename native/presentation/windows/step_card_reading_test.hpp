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

void published_table_shading(const std::shared_ptr<windows::NarrationWorker>& backend) {
    const auto published=windows::load_lesson(std::filesystem::path(build::source_root)/
        "app/src/main/assets/content/es/programming/cpp_fundamentals/edition_es_1__repeticion_y_terminacion/lesson_for_y_limites_del_recorrido.json");
    const auto& blocks=published.pages.at(2).blocks;
    const auto table=std::ranges::find_if(blocks,[](const auto& b){
        return b.simulation&&b.simulation->view==curriculum::SimulationViewMode::table;
    });
    check(table!=blocks.end(),"Missing the published U4L2 comparison of the last requested panel");
    const auto lesson=windows::parse_lesson_json(std::string(R"({"id":"qa_panel_table","title":"Tabla","pages":[{"blocks":[)")+
        table->raw_json+R"(]}]})");

    struct Cell {HWND target;std::string source,value;std::array<CHARFORMAT2W,2> original;};
    std::vector<Cell> cells;
    Fixture f(backend,false,true,true,"es",lesson,false,0,false,false,[&](HWND view){
        update_lesson_preferences(view,[](state::StateData& data){data.preferences["lesson_narration_settings"]["rate"]=1.;});
        for(const auto& region:lesson_reading_regions(view)){
            if(region.key.find("/simulation/table/")==std::string::npos)continue;
            const auto text=edit_text(region.target);
            check(!text.empty()&&region.source_text!=text&&region.source_text.ends_with(text),
                  "The wide layout lost the audible column name or the visible data");
            cells.push_back({region.target,region.source_text,text,{character_format(region.target,0),
                character_format(region.target,static_cast<LONG>(wide(text).size()-1))}});
        }
    });
    check(cells.size()==12&&cells.front().value=="Último panel solicitado: 2"&&cells.back().value=="3 4 5 Listo",
          "The reader did not expose all twelve published data cells in row order");
    // Sample both ends, including the numeric case value. Each unread glyph
    // uses its own actual surface, including the inline numeric background.
    const auto verify=[&](bool stacked,std::size_t read_first){
        for(std::size_t i=0;i<cells.size();++i){
            const auto& cell=cells[i];
            const auto visible=edit_text(cell.target);
            check(visible==(stacked?cell.source:cell.value),"Wrong visible table caption after reflow");
            const auto prefix=wide(visible).size()-wide(cell.value).size();
            const std::array<std::size_t,2> offsets{0,wide(cell.value).size()-1};
            for(std::size_t j=0;j<offsets.size();++j){
                const auto at=static_cast<LONG>(prefix+offsets[j]);
                const auto actual=character_format(cell.target,at);
                const auto& original=cell.original[j];
                const bool read=i==0&&offsets[j]<read_first;
                const auto ink=read?original.crTextColor:pending_color(cell.target,at);
                check(actual.crTextColor==ink&&((actual.dwEffects^original.dwEffects)&CFE_AUTOBACKCOLOR)==0&&
                      ((original.dwEffects&CFE_AUTOBACKCOLOR)||actual.crBackColor==original.crBackColor),
                      "Wrong table ink or background in cell "+std::to_string(i)+" at "+std::to_string(at));
            }
            if(stacked&&i!=0)
                check(color(cell.target,0)==pending_color(cell.target,0),"An unread stacked caption was fully lit");
        }
    };
    verify(false,0);
    f.ready();f.reader->set_qa_playback_muted(true);
    const auto partial=[&](const LessonReaderSnapshot& s){
        const auto& cell=cells.front();
        std::size_t end=0;
        for(std::size_t i=0;i<=s.index&&i<s.segments.size();++i){
            const auto& part=s.segments[i];
            if(part.target!=cell.target)continue;
            if(i<s.index){end=part.end;continue;}
            end=part.start;
            for(const auto& word:part.timings)if(word.start_ms<=s.offset)end=std::max(end,part.start+word.end);
        }
        const auto prefix=wide(cell.source).size()-wide(cell.value).size();
        return end>prefix?end-prefix:std::size_t{0};
    };
    bool heard_caption=false;
    f.reader->toggle();
    wait([&]{const auto s=f.snapshot();
        if(!s.playing||s.index>=s.segments.size()||s.segments[s.index].target!=cells.front().target)return false;
        const auto boundary=partial(s);
        if(s.offset>0&&!boundary&&!heard_caption){
            check(color(cells.front().target,0)==pending_color(cells.front().target,0),
                  "Speaking a column name prematurely lit the first visible value");
            heard_caption=true;
        }
        return boundary>0&&boundary<wide(cells.front().value).size();
    },"the actual voice enters the visible words of the first case",120000);
    f.reader->pause();
    const auto paused=f.snapshot();const auto heard=partial(paused);
    check(heard_caption&&heard>0&&heard<wide(cells.front().value).size(),
          "The audible column name must precede a read word and a pending number");
    verify(false,heard);
    for(const bool narrow:{true,false}){
        MoveWindow(f.view,0,0,narrow?340:980,720,TRUE);pump();
        verify(narrow,heard);
        const auto resized=f.snapshot();
        check(resized.key==paused.key&&resized.index==paused.index&&resized.offset==paused.offset&&
              !resized.playing&&!resized.allocated,"Table reflow changed the paused recording");
    }
    f.reader->toggle();
    wait([&]{const auto s=f.snapshot();
        return s.playing&&s.index<s.segments.size()&&s.segments[s.index].target==cells[1].target;
    },"the actual voice finishes the first numeric case");
    f.reader->pause();
    const auto digit=static_cast<LONG>(wide(cells.front().value).size()-1);
    check(color(cells.front().target,digit)==cells.front().original.back().crTextColor&&
          color(cells.back().target,0)==pending_color(cells.back().target,0),
          "Reading the first numeric value did not restore its ink independently of later cells");
    f.reader->seek_seconds(-600);verify(false,0);
}

void run(const std::shared_ptr<windows::NarrationWorker>& backend) {
    published_table_shading(backend);
    const auto lesson=lesson_with_card();
    Fixture f(backend,false,true,true,"es",lesson,false,0,false,true,{},[](state::StateData& data){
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
    const auto enter=[&](HWND target){
        SetFocus(target);
        check(GetFocus()==target,"Cannot focus the intended reader keyboard target");
        MSG down{target,WM_KEYDOWN,VK_RETURN,1};
        MSG repeat{target,WM_KEYDOWN,VK_RETURN,(LPARAM{1}<<30)|1};
        MSG up{target,WM_KEYUP,VK_RETURN,(LPARAM{3}<<30)|1};
        check(dispatch_lesson_enter(down)&&dispatch_lesson_enter(repeat)&&dispatch_lesson_enter(up),
            "The step card did not own Enter, its repeat and its release");
        pump();
    };
    const auto require_frame=[&](std::size_t index){
        const auto simulation=GetParent(child(f.view,1600));
        check(edit_text(GetDlgItem(simulation,106))=="Paso "+std::to_string(index+1)+" de 15",
            "The visible step did not stay at "+std::to_string(index+1));
    };
    const auto playing_step=[&](std::size_t index) {
        const auto key="/simulation/execution/"+std::to_string(index)+"/";
        wait([&]{
            require_frame(index);
            const auto s=f.snapshot();
            if(s.index>=s.segments.size())return false;
            check(s.segments[s.index].block!=1,"Narration escaped to the next paragraph before the last step");
            if(!s.allocated||!s.playing||s.segments[s.index].region.find(key)==std::string::npos||s.offset<=0)return false;
            check(std::ranges::none_of(s.segments,[&](const auto& segment){return segment.region.ends_with(key+"output");}),"Raw console output entered the actual playback plan");
            return true;
        },"real playback in loop step "+std::to_string(index+1),180000);
    };
    // Keep every spoken token, ignoring only whitespace between rows or segments.
    const auto words=[](std::string_view text){
        std::string result;
        bool space=false;
        for(const char ch:text){
            if(ch==' '||ch=='\n'||ch=='\r'||ch=='\t'){space=!result.empty();continue;}
            if(space)result+=' ';
            result+=ch;space=false;
        }
        return result;
    };
    const auto planned_speech=[&](std::string_view source,std::string_view mode,std::string_view context="auto"){
        std::string result;
        for(const auto& part:backend->plan(source,"es",{},context,mode,windows::NarrationOutputDataPolicy::current,
                    {},windows::NarrationSemanticPolicy::current,false,"ef_dora"))result+=" "+part.spoken;
        return words(result);
    };
    const auto region_speech=[&](const LessonReaderSnapshot& snapshot,std::string_view suffix){
        std::string result;
        for(const auto& segment:snapshot.segments)if(segment.region.ends_with(suffix))result+=" "+segment.spoken;
        return words(result);
    };
    const auto waiting_after=[&](std::size_t index) {
        const auto key="/simulation/execution/"+std::to_string(index)+"/";
        wait([&]{
            const auto s=f.snapshot();
            if(s.index>=s.segments.size())return false;
            require_frame(index);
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

    const auto regions=lesson_reading_regions(f.view);
    const auto card=std::ranges::find_if(regions,[](const auto& region){return region.reading_step.has_value();});
    check(card!=regions.end(),"Missing step card listening receipt");
    const auto receipt=card->reading_step->card_key+"/"+card->reading_step->source_digest;
    const auto credits=[&]{return state::integer_value(read_lesson_state(f.view),"lesson_narration_steps",receipt);};
    // Silent browsing must never earn listening credit or start playback.
    next();next();require_frame(2);
    check(credits()==0&&!f.snapshot().playing,"Silent browsing earned a step or started playback");
    f.reader->toggle();
    playing_step(2);
    f.reader->pause();
    previous();previous();require_frame(0);
    check(credits()==0&&!f.snapshot().playing,"A partial preview earned a step or overrode an explicit pause");
    f.reader->toggle();
    playing_step(0);
    waiting_after(0);
    f.reader->seek_seconds(100000);
    {
        const auto s=f.snapshot();
        check(!s.finished&&!s.playing&&s.index<s.segments.size()&&s.segments[s.index].block==0,
            "A forward seek escaped the first step boundary");
    }
    enter(f.view);
    playing_step(1);
    // Press Enter in the final sentence of step two, before the last PCM is heard.
    wait([&]{
        const auto s=f.snapshot();
        if(!s.allocated||!s.playing||s.index>=s.segments.size())return false;
        const auto& part=s.segments[s.index];
        const auto in_second=[](const auto& segment){return segment.region.find("/simulation/execution/1/")!=std::string::npos;};
        return in_second(part)&&std::none_of(s.segments.begin()+s.index+1,s.segments.end(),in_second)&&
            s.offset>part.duration_ms*.5&&s.offset+1<part.duration_ms;
    },"second step still playing its final sentence",180000);
    enter(child(f.view,1600));
    playing_step(2);
    check(credits()==1,"Selecting step three credited the interrupted second step");
    waiting_after(2);
    check(credits()==1,"Hearing a later preview filled the gap in the listening record");
    // A pause still applies while browsing. Explicitly return to the first gap.
    f.reader->pause();
    previous();require_frame(1);
    check(!f.snapshot().playing,"Browsing back overrode the learner's pause");
    f.reader->toggle();
    playing_step(1);
    waiting_after(1);
    check(credits()==3,"Hearing step two did not connect its receipt to the third step already heard");

    // Explicitly browse through the heard third step, play the fourth, then
    // reopen mid-recording. All three receipts must survive the closed view.
    f.reader->pause();
    next();next();require_frame(3);
    f.reader->toggle();
    playing_step(3);
    f.reader->pause();
    reopen();
    f.reader->toggle();
    check(credits()==3,"Reopening an incomplete fourth step lost credits or earned a new step");
    for(std::size_t index=3;index<15;++index) {
        playing_step(index);
        if(index==4){
            const auto current_regions=lesson_reading_regions(f.view);
            const auto condition=std::ranges::find_if(current_regions,[](const auto& region){
                return region.key.ends_with("/simulation/execution/4/condition");
            });
            check(condition!=current_regions.end()&&condition->source_text=="1 < 4 → true"&&condition->math_mode=="auto",
                "Text-only variable reading leaked into the actual fifth-step condition");
            const auto baseline=planned_speech(condition->source_text,"auto",condition->reading_context);
            check(!baseline.empty()&&region_speech(f.snapshot(),"/simulation/execution/4/condition")==baseline,
                "The comparison changed its genuine operator reading");
        }
        if(index==5){
            // Both historical readers had audible sixth-step fields that are
            // now visual only. Neither saved cursor can credit the sixth step.
            f.reader->pause();
            f.ready();
            const auto current=f.snapshot();
            const auto variable=region_speech(current,"/simulation/execution/5/variable/i");
            const auto name=planned_speech("i","text"),value=planned_speech("1","inline");
            // A raw "i 1" would re-enter implicit multiplication in Spanish G2P.
            check(name=="i"&&value=="uno"&&variable==name+" "+value,
                "The counter should speak exactly i uno, heard ["+variable+"]");
            const auto product=" "+planned_speech("2*3","inline")+" ";
            check(product.find(" por ")!=std::string::npos,"An explicit multiplication lost its spoken operator: "+product);
            const auto page=lesson_page_state(f.view);
            for(const bool console:{true,false}){
                const auto old=console?previous_step_card_output_lesson_reading_regions(f.view):
                    previous_step_card_lesson_reading_regions(f.view);
                const std::string prefix="/simulation/execution/5/";
                const auto removed=prefix+(console?"output":"fragment");
                const auto successor=prefix+(console?"explanation":"variable/i");
                std::vector<windows::NarrationSegment> script;
                std::optional<std::size_t> cursor;
                for(const auto& region:old){
                    if(region.key.ends_with(prefix+"variable/i"))
                        check(region.math_mode=="auto","The archived variable lost its original mathematical reading mode");
                    const auto sentences=backend->plan(region.source_text,"es",{},region.reading_context,
                        region.math_mode,windows::NarrationOutputDataPolicy::current,region.text_semantics,
                        windows::NarrationSemanticPolicy::current,false,"ef_dora");
                    if(region.key.ends_with(removed)){
                        check(!sentences.empty()&&(console?region.source_text=="0:1:":region.source_text.starts_with("Activo")),
                            "The old sixth-step script lost the raw console or active row");
                        cursor=script.size();
                    }
                    script.insert(script.end(),sentences.begin(),sentences.end());
                }
                const auto old_key=backend->identity(page.narration_page_identity,"es","ef_dora",script);
                check(cursor.has_value()&&old_key!=current.key&&credits()==5,
                    "The old sixth-step bookmark or the five earned steps could not be reconstructed");
                f.reader.reset();
                update_lesson_preferences(f.view,[&](state::StateData& data){
                    const narration::Position paused{static_cast<std::int64_t>(*cursor),321,
                        static_cast<std::int64_t>(*cursor),false};
                    const auto history=narration::begin({},old_key,"qa-old-reader",paused,{},page.narration_page_identity);
                    narration::write_history(data,history);
                });
                reopen();
                const auto restored=f.snapshot();
                const auto expected=std::ranges::find_if(restored.segments,[&](const auto& part){
                    return part.region.ends_with(successor);
                });
                check(expected!=restored.segments.end()&&restored.index==static_cast<std::size_t>(expected-restored.segments.begin())&&
                    restored.key==current.key&&restored.offset==0&&!restored.finished&&credits()==5,
                    "A retired region failed to resume within the sixth step or credited unheard material");
                const auto history=narration::read_history(read_lesson_state(f.view));
                check(std::ranges::any_of(history.entries,[&](const auto& entry){return entry.key==restored.key;})&&
                    std::ranges::none_of(history.entries,[&](const auto& entry){return entry.key==old_key;}),
                    "The sixth-step history did not migrate to the current script");
            }
            f.reader->toggle();
            playing_step(index);
        }
        if(index+1<15) {
            waiting_after(index);
            check(credits()==static_cast<std::int64_t>(index+1),
                "Step "+std::to_string(index+1)+" did not advance the listening count exactly once");
            enter(f.view);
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
    check(credits()==15,"The completed loop did not earn exactly fifteen steps");
    reopen();
    const auto restored=f.snapshot();
    check(credits()==15&&restored.finished&&restored.index<restored.segments.size()&&restored.segments[restored.index].block==1&&
          restored.segments[restored.index].region==complete.segments[complete.index].region&&
          restored.offset==complete.offset&&!restored.waiting_gate,
          "Reopening a finished loop discarded its final narration bookmark or reopened an earned gate");
    std::cout<<"PASS stepCard: all fifteen heard steps, Next guidance, seek, revisit, partial and finished reopen and subsequent prose\n";
}
} // namespace step_card_reading_test
