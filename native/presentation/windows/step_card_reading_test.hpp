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

// Split the two published fixture blocks with their original stable owners.
// The parser validates the same journal that an authored file would contain.
curriculum::Lesson split_table_publication(const curriculum::Lesson& before){
    using namespace winrt::Windows::Data::Json;
    const auto old=JsonObject::Parse(winrt::to_hstring(before.raw_json));
    auto next=JsonObject::Parse(old.Stringify());
    const auto original=old.GetNamedArray(L"pages").GetObjectAt(0).GetNamedArray(L"blocks");
    auto pages=JsonArray::Parse(LR"([{"blocks":[]},{"blocks":[]}])");
    pages.GetObjectAt(0).GetNamedArray(L"blocks").Append(original.GetAt(1));
    pages.GetObjectAt(1).GetNamedArray(L"blocks").Append(original.GetAt(0));
    next.SetNamedValue(L"pages",pages);
    auto layout=next.GetNamedObject(L"stateLayout");
    const auto original_page=layout.GetNamedArray(L"current").GetObjectAt(0);
    const auto ids=original_page.GetNamedArray(L"blocks");
    auto records=JsonArray::Parse(LR"([{"blocks":[]},{"id":"tabla_separada","blocks":[]}])");
    records.GetObjectAt(0).SetNamedValue(L"id",original_page.GetNamedValue(L"id"));
    records.GetObjectAt(0).GetNamedArray(L"blocks").Append(ids.GetAt(1));
    records.GetObjectAt(1).GetNamedArray(L"blocks").Append(ids.GetAt(0));
    layout.SetNamedValue(L"current",records);
    auto previous=JsonArray::Parse(LR"([{"pageSuccessors":{},"blockSuccessors":{}}])");
    previous.GetObjectAt(0).SetNamedValue(L"source",old);
    layout.SetNamedValue(L"publicationHistory",previous);
    return windows::parse_lesson_json(winrt::to_string(next.Stringify()),"es");
}

// These are ordinary authoring-only revisions of the independent QA table.
// Keep the original storage owners and the exact append-only publication
// history. No lesson ID, sentence or cell is recognized by a runtime exception.
curriculum::Lesson revise_case_table(const curriculum::Lesson& before,bool second_revision){
    using namespace winrt::Windows::Data::Json;
    auto old=JsonObject::Parse(winrt::to_hstring(before.raw_json));
    auto next=JsonObject::Parse(old.Stringify());
    const auto layout=next.GetNamedObject(L"stateLayout");
    auto history=layout.HasKey(L"publicationHistory")
        ?layout.GetNamedArray(L"publicationHistory"):JsonArray{};
    auto old_layout=old.GetNamedObject(L"stateLayout");
    if(old_layout.HasKey(L"publicationHistory"))old_layout.Remove(L"publicationHistory");
    auto edge=JsonObject::Parse(LR"({"pageSuccessors":{},"blockSuccessors":{}})");
    edge.SetNamedValue(L"source",old);
    history.Append(edge);
    layout.SetNamedValue(L"publicationHistory",history);
    const auto table=next.GetNamedArray(L"pages").GetObjectAt(0).GetNamedArray(L"blocks")
        .GetObjectAt(0).GetNamedObject(L"simulation");
    const auto columns=table.GetNamedArray(L"columns");
    const auto rows=table.GetNamedArray(L"rows");
    if(!second_revision){
        columns.GetObjectAt(3).SetNamedValue(L"header",JsonValue::CreateStringValue(L"Secuencia"));
        rows.GetObjectAt(1).GetNamedArray(L"cells").SetAt(3,JsonValue::CreateStringValue(L"después"));
    }else{
        // Reorder existing columns, append one, and edit the previously heard
        // numeric cell. Move its semantic descriptor with the authored cell.
        constexpr std::array<unsigned,5> order{0,2,1,4,3};
        JsonArray reordered;
        for(const auto index:order)reordered.Append(columns.GetAt(index));
        reordered.Append(JsonObject::Parse(LR"({"id":"nota","header":"Observación"})"));
        table.SetNamedValue(L"columns",reordered);
        const auto new_case=std::string("Primera lectura de prueba 8");
        for(unsigned row=0;row<rows.Size();++row){
            const auto item=rows.GetObjectAt(row);
            const auto old_cells=item.GetNamedArray(L"cells");
            JsonArray cells;
            for(const auto index:order)cells.Append(old_cells.GetAt(index));
            if(row==0)cells.SetAt(0,JsonValue::CreateStringValue(winrt::to_hstring(new_case)));
            cells.Append(JsonValue::CreateStringValue(row==0?L"Caja preparada":L"Caja pendiente"));
            item.SetNamedValue(L"cells",cells);
        }
        const auto fields=next.GetNamedObject(L"textSemantics").GetNamedArray(L"fields");
        for(const auto& value:fields){
            const auto field=value.GetObject();
            const auto path=winrt::to_string(field.GetNamedString(L"path"));
            check(!path.empty()&&path.back()>='0'&&path.back()<='4',
                "The table fixture requires an authored positional cell descriptor");
            const auto index=static_cast<unsigned>(path.back()-'0');
            const auto position=std::ranges::find(order,index)-order.begin();
            field.SetNamedValue(L"path",JsonValue::CreateStringValue(winrt::to_hstring(
                path.substr(0,path.size()-1)+std::to_string(position))));
            if(path=="/simulation/rows/0/cells/0"){
                field.SetNamedValue(L"sourceSha256",JsonValue::CreateStringValue(winrt::to_hstring(state::sha256(new_case))));
                field.GetNamedArray(L"spans").GetObjectAt(0).SetNamedValue(L"text",JsonValue::CreateStringValue(L"8"));
            }
        }
    }
    return windows::parse_lesson_json(winrt::to_string(next.Stringify()),"es");
}

void successive_table_audio_edits(const std::shared_ptr<windows::NarrationWorker>& backend,
        const curriculum::Lesson& first,const LessonReaderSnapshot& paused,const narration::History& original_history){
    constexpr std::string_view case_suffix="/simulation/table/primero/caso";
    constexpr std::string_view comparison_suffix="/simulation/table/primero/comparacion";
    const auto second=revise_case_table(first,false),third=revise_case_table(second,true);
    check(second.state_layout.publication_epochs.size()==1&&third.state_layout.publication_epochs.size()==2,
        "The table edits must be two authenticated successive publications");
    struct Recording{
        std::string source,spoken,sha;
        std::filesystem::path file;
        std::filesystem::file_time_type written;
    };
    const auto recordings=[&](const LessonReaderSnapshot& snapshot){
        std::vector<Recording> result;
        for(const auto& part:snapshot.segments)if(part.region.ends_with(comparison_suffix)){
            check(part.available&&!part.recording.empty(),"An unchanged comparison has no real WAV");
            result.push_back({part.source,part.spoken,state::sha256(state::read_bytes(part.recording)),
                part.recording,std::filesystem::last_write_time(state::native_io_path(part.recording))});
        }
        check(!result.empty(),"The authored comparison disappeared from the reading plan");
        return result;
    };
    const auto originals=recordings(paused);
    const auto check_reused=[&](const LessonReaderSnapshot& snapshot){
        const auto current=recordings(snapshot);
        check(current.size()==originals.size(),"An unchanged comparison changed its audio segmentation");
        for(std::size_t i=0;i<current.size();++i){
            const auto& a=originals[i];const auto& b=current[i];
            check(a.source==b.source&&a.spoken==b.spoken&&a.sha==b.sha&&a.file==b.file&&a.written==b.written,
                "An unchanged authored cell regenerated or replaced its original WAV");
        }
    };
    const auto seed=[&](const narration::History& saved){
        return [saved](state::StateData& data){narration::write_history(data,saved);};
    };
    narration::History staged_history;
    {
        Fixture revised(backend,false,true,true,"es",second,false,0,true,true,{},seed(original_history));
        const auto restored=revised.snapshot();
        check(restored.key!=paused.key&&!restored.playing&&!restored.allocated&&restored.index<restored.segments.size(),
            "The first table revision must restore a pause without autoplay");
        const auto& old=paused.segments.at(paused.index);
        const auto& current=restored.segments.at(restored.index);
        check(current.region.ends_with(case_suffix)&&current.source==old.source&&current.recording==old.recording&&
            std::abs(static_cast<double>(restored.offset-paused.offset))<1.0,
            "Editing another header/cell displaced a compatible partial reading");
        check_reused(restored);
        revised.reader->set_qa_playback_muted(true);
        const auto comparison=std::ranges::find_if(restored.segments,[&](const auto& part){
            return part.region.ends_with(comparison_suffix);
        });
        const auto target=static_cast<std::size_t>(comparison-restored.segments.begin());
        check(comparison!=restored.segments.end()&&restored.index<target,
            "The retained comparison must follow the paused case");
        const auto started=GetTickCount64();
        revised.reader->toggle();
        try{
            wait([&]{
                const auto s=revised.snapshot();
                check(s.key==restored.key&&s.index>=restored.index&&s.index<=target&&
                    !s.finished&&!s.waiting_gate,"The revised table left the expected playback sequence");
                return s.allocated&&s.playing&&s.offset>0&&s.index==target&&
                    s.segments.at(s.index).region.ends_with(comparison_suffix)&&
                    s.segments[s.index].recording==comparison->recording;
            },"actual playback of the retained comparison after the first table edit",120000);
        }catch(const std::exception&){
            const auto s=revised.reader->snapshot();
            std::cerr<<"TABLE_PLAY elapsed_ms="<<GetTickCount64()-started
                <<" start="<<restored.index<<" target="<<target<<" index="<<s.index
                <<" offset_ms="<<s.offset<<" preparing="<<s.preparing<<" allocated="<<s.allocated
                <<" playing="<<s.playing<<" rate="<<s.playback_rate<<" suspended="<<s.preparation_suspended
                <<" verification="<<s.waiting_verification<<" gate="<<s.waiting_gate<<" finished="<<s.finished
                <<" status="<<s.status_text<<'\n';
            throw;
        }
        revised.reader->pause();
        staged_history=narration::read_history(read_lesson_state(revised.view));
        const auto saved=std::ranges::find(staged_history.entries,restored.key,&narration::Bookmark::key);
        check(saved!=staged_history.entries.end()&&saved->semantic_plan&&
            saved->position.segment==static_cast<std::int64_t>(target)&&saved->position.milliseconds>0&&
            saved->position.heard_prefix&&saved->position.heard_prefix->microseconds>0,
            "The first revision did not save actual listening progress in the retained comparison");
        std::cout<<"TABLE_PLAY resumed_ms="<<restored.offset<<" index="<<target
            <<" comparison_ms="<<saved->position.milliseconds<<" elapsed_ms="<<GetTickCount64()-started<<'\n';
    }
    // Compare a direct v1 -> v3 update against a v1 -> v2 -> v3 update with
    // actual playback in v2. Both must stop before the changed v3 field.
    for(const auto* history:{&original_history,static_cast<const narration::History*>(&staged_history)}){
        Fixture revised(backend,false,true,true,"es",third,false,0,true,true,{},seed(*history));
        const auto verify=[&]{
            const auto current=revised.snapshot();
            const auto first_case=std::ranges::find_if(current.segments,[&](const auto& part){return part.region.ends_with(case_suffix);});
            check(first_case!=current.segments.end()&&!current.playing&&!current.allocated&&!current.finished&&
                current.index==static_cast<std::size_t>(first_case-current.segments.begin())&&current.offset==0,
                "A changed table cell inherited an old pause or listening credit");
            const auto cell=first_case->target;
            const auto visible=edit_text(cell);
            check(visible.ends_with("Primera lectura de prueba 8")&&
                color(cell,static_cast<LONG>(wide(visible).size()-1))==pending_color(cell,static_cast<LONG>(wide(visible).size()-1)),
                "The new numeric value is absent or prematurely illuminated");
            check(std::ranges::any_of(current.segments,[](const auto& part){
                return part.region.ends_with("/simulation/table/primero/nota")&&part.available;
            }),"The new authored column did not enter the real narration plan");
            check_reused(current);
            check(narration::read_history(read_lesson_state(revised.view))==*history,
                "Inspecting an authored revision consumed the previous saved bookmark");
        };
        verify();
        revised.reader.reset();
        check(flush_lesson_view(revised.view),"Cannot close the revised table profile");
        DestroyWindow(revised.view);
        revised.view=create_lesson_view(revised.host,revised.environment,third);
        check(revised.view!=nullptr,"Cannot reopen the revised authored table");
        MoveWindow(revised.view,0,0,980,720,TRUE);
        LessonViewHooks hooks;hooks.content_changed=[&](HWND){if(revised.reader)revised.reader->content_changed();};
        set_lesson_view_hooks(revised.view,std::move(hooks));
        revised.reader=std::make_unique<LessonReader>(revised.view,revised.environment,backend,[]{});
        revised.ready();verify();
    }
    std::cout<<"PASS table audio publications: two authored revisions, retained WAVs, new cells pending, direct/staged update and physical reopen\n";
}

void case_table_shading(const std::shared_ptr<windows::NarrationWorker>& backend) {
    const auto lesson=windows::load_lesson(std::filesystem::path(build::source_root)/
        "native/presentation/windows/fixtures/authored_case_table.json","es");
    struct Cell {HWND target;std::string source,value;std::array<CHARFORMAT2W,2> original;};
    std::vector<Cell> cells;
    // This test drives the reader directly. Its real RichEdit controls can be
    // laid out and sampled without activating a window during timed playback.
    Fixture f(backend,false,true,true,"es",lesson,false,0,true,false,[&](HWND view){
        update_lesson_preferences(view,[](state::StateData& data){data.preferences["lesson_narration_settings"]["rate"]=1.;});
        bool heard_comparison=false,heard_output=false;
        for(const auto& region:lesson_reading_regions(view)){
            if(region.key.find("/simulation/table/")==std::string::npos)continue;
            const auto text=edit_text(region.target);
            check(!text.empty()&&region.source_text!=text&&region.source_text.ends_with(text),
                  "The wide layout lost the audible column name or the visible data");
            if(region.key.ends_with("/table/primero/comparacion")){
                heard_comparison=true;
                const auto& metadata=region.text_semantics;
                check(metadata&&metadata->source==region.source_text&&metadata->spans.size()==2,
                    "The comparison and Boolean must reach the speech planner as separate spans");
                for(const auto& span:metadata->spans)check(span.role==curriculum::SemanticRole::cpp&&
                    wide(metadata->source).substr(span.start,span.end-span.start)==wide(span.text),
                    "Column header offsets corrupted a C++ selection in a data cell");
                const auto visible=rich_text_semantics(region.target);
                check(visible&&visible->source==text&&visible->spans.size()==2&&visible->spans.front().start==0,
                    "The wide data cell lost its local syntax spans");
            }
            if(region.key.ends_with("/table/segundo/salida")){
                heard_output=true;
                check(region.text_semantics&&region.text_semantics->spans.size()==1&&
                    region.text_semantics->spans.front().role==curriculum::SemanticRole::output,
                    "The authored output did not reach the speech planner");
            }
            cells.push_back({region.target,region.source_text,text,{character_format(region.target,0),
                character_format(region.target,static_cast<LONG>(wide(text).size()-1))}});
        }
        check(heard_comparison&&heard_output,"Missing stable row/column reading anchors");
    });
    check(cells.size()==10&&cells.front().value=="Primera lectura de prueba 7"&&cells.back().value=="Fin",
          "The two rows and five authored columns must retain their reading order");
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
    const auto& first=cells.front();
    const auto first_end=wide(first.source).size();
    const auto caption_end=first_end-wide(first.value).size();
    std::size_t timed=0,caption_words=0,partial_words=0;
    for(const auto& part:f.snapshot().segments)if(part.target==first.target){
        for(const auto& word:part.timings){
            ++timed;
            if(part.start+word.end<=caption_end)++caption_words;
            if(part.start+word.start>=caption_end&&part.start+word.end<first_end)++partial_words;
        }
    }
    check(caption_words&&partial_words,"Missing actual word boundaries in "+first.source+
        " (timings="+std::to_string(timed)+", caption="+std::to_string(caption_words)+
        ", visible partial words="+std::to_string(partial_words)+")");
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
    const auto original_history=narration::read_history(read_lesson_state(f.view));
    {
        const auto& previous=original_history;
        const auto prior=std::ranges::find(previous.entries,paused.key,&narration::Bookmark::key);
        check(prior!=previous.entries.end()&&prior->semantic_plan&&prior->position.milliseconds>0,
            "A real table pause did not persist its authenticated source");
        const auto split_lesson=split_table_publication(lesson);
        Fixture split(backend,false,true,true,"es",split_lesson,false,1,true,true,{},
            [&](state::StateData& data){narration::write_history(data,previous);});
        if(lesson_page_state(split.view).index!=1)split.page(1);
        const auto verify_resume=[&]{
            const auto restored=split.snapshot();
            check(restored.key!=paused.key&&!restored.playing&&!restored.allocated&&restored.index<restored.segments.size(),
                "A split page kept the old key or autoplayed");
            const auto& cell=restored.segments.at(restored.index);
            check(cell.region.ends_with("/simulation/table/primero/caso")&&cell.source==paused.segments.at(paused.index).source&&
                cell.recording==paused.segments.at(paused.index).recording&&
                std::abs(restored.offset-static_cast<double>(prior->position.milliseconds))<1.0,
                "The actual split table did not resume the same recording and partial word");
            check(narration::read_history(read_lesson_state(split.view))==previous,
                "Reading an upgraded page consumed the source bookmark needed by its sibling");
        };
        verify_resume();
        split.reader.reset();split.reader=std::make_unique<LessonReader>(split.view,split.environment,backend,[]{});
        split.ready();verify_resume();
    }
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
    // End the first reader's timers and page preparation before reopening
    // the same page and recording cache under a new publication.
    f.reader.reset();
    successive_table_audio_edits(backend,lesson,paused,original_history);
}

void vector_table_feedback(const std::shared_ptr<windows::NarrationWorker>& backend,
        const curriculum::Lesson& lesson,std::size_t table,const std::function<void(HWND)>& at_three,
        const std::function<void(state::StateData&)>& initialize){
    const auto& blocks=lesson.pages.front().blocks;
    check(blocks.at(table).id=="vector_seguir_tres_lecturas"&&blocks.at(table+1).type==curriculum::BlockType::heading,
        "Missing the visits table and its following heading");
    Fixture f(backend,false,true,true,"es",lesson,false,0,true,false,at_three,initialize,{},true);
    f.reader->set_qa_playback_muted(true);
    wait([&]{return f.snapshot().page_audio_complete;},"complete page before the visits table",420000);
    f.reader->pause();
    auto panel=child(f.view,1005+static_cast<int>(table)*100);
    std::vector<HWND> fields;
    EnumChildWindows(panel,[](HWND field,LPARAM out)->BOOL{
        if(!math_field_keyboard_context(field).empty())reinterpret_cast<std::vector<HWND>*>(out)->push_back(field);
        return TRUE;
    },reinterpret_cast<LPARAM>(&fields));
    check(fields.size()==9,"Expected nine visits fields, got "+std::to_string(fields.size()));
    const std::string answers="501012523";
    for(std::size_t i=0;i<fields.size();++i){
        check(apply_math_calculator_result(fields[i],answers.substr(i,1)),"Cannot fill a visits field");
    }
    SendMessageW(child(f.view,1003+static_cast<int>(table)*100),BM_CLICK,0,0);
    wait([&]{
        const auto s=f.snapshot();
        return s.planned&&s.index<s.segments.size()&&s.segments[s.index].block==table&&
            s.segments[s.index].feedback&&s.segments[s.index].correct&&s.page_audio_complete;
    },"correct feedback from all nine visits fields",90000);
    const auto submitted=f.snapshot();
    const auto older=std::ranges::find_if(submitted.segments,[](const auto& p){return p.block==5&&p.feedback&&p.correct;});
    check(older!=submitted.segments.end()&&!older->feedback_fully_played,"Expected an earlier unseen verdict");
    const auto edge=older-submitted.segments.begin();
    bool heard_vector=false,heard_heading=false;
    f.reader->toggle();
    wait([&]{
        const auto s=f.snapshot();
        const auto& part=s.segments.at(s.index);
        check(part.block>=table&&part.block<=table+2,"Visits table jumped to "+part.region+" after vector="+std::to_string(heard_vector));
        check(s.heard_through<=edge&&!s.segments.at(edge).feedback_fully_played,"Continuing invented earlier hearing");
        if(!s.playing||s.offset<=0)return false;
        check(s.playback_rate==3.,"Visits feedback did not play at 3X");
        if(part.block==table&&part.feedback&&part.source.find("El vector conserva")!=std::string::npos)heard_vector=true;
        if(part.block==table+1)heard_heading=true;
        return part.block==table+2;
    },"visits vector feedback through heading to prose",90000);
    f.reader->pause();
    check(heard_vector&&heard_heading,"Skipped the final vector or its heading");
    const auto paused=f.snapshot();
    f.reader.reset();
    f.reader=make_qa_reader(f.view,f.environment,backend,[]{});
    f.reader->set_qa_playback_muted(true);f.ready();
    const auto restored=f.snapshot();
    check(!restored.playing&&restored.index==paused.index&&restored.offset==paused.offset&&
        restored.segments.at(restored.index).block==table+2&&restored.heard_through<=edge,
        "Reopening after the visits verdict lost the forward pause or credited earlier audio");
    f.reader->restart();f.reader->pause();f.reader->seek_seconds(6000);
    const auto restarted=f.snapshot();
    check(restarted.segments.at(restarted.index).block==5&&restarted.segments.at(restarted.index).feedback,
        "Restart bypassed earlier unheard feedback");
    std::cout<<"PASS visits table at 3X: vector -> heading -> prose, restart respects earlier feedback"<<std::endl;
}

void vector_steps(const std::shared_ptr<windows::NarrationWorker>& backend){
    const auto original=windows::load_lesson(std::filesystem::path(build::source_root)/
        "app/src/main/assets/content/es/programming/cpp_fundamentals/edition_es_1__colecciones_y_recorridos/lesson_un_vector_para_una_coleccion.json","es");
    using namespace winrt::Windows::Data::Json;
    const auto pages=JsonObject::Parse(winrt::to_hstring(original.raw_json)).GetNamedArray(L"pages");
    const auto lesson=windows::parse_lesson_json(std::string(R"({"id":"qa_visits","title":"Visitas","pages":[)")+
        winrt::to_string(pages.GetAt(4).Stringify())+"]}");
    const auto& blocks=lesson.pages.front().blocks;
    const auto card=std::ranges::find(blocks,std::string("u5l1_visitas_dos_salas"),&curriculum::Block::id);
    check(card!=blocks.end()&&card->simulation&&card->simulation->execution&&card->simulation->execution->steps.size()==16,
        "Missing the published 16-step visits simulation");
    const auto index=static_cast<std::size_t>(card-blocks.begin());
    const auto seed=[&](state::StateData& data){
        data.preferences["native_windows"]["ui_language"]=std::string("es");
        const auto& choice=blocks.at(5);
        check(choice.correct_index&&curriculum::evaluate_choice(choice,*choice.correct_index).correct,"Invalid prefix choice");
        state::Response response;
        response.selected=static_cast<std::int64_t>(*choice.correct_index);
        response.answer=choice.options.at(*choice.correct_index);
        response.correct=true;state::mark_response_reviewed(response,choice);
        state::put_response(data,lesson,choice,response);
    };
    const auto at_three=[](HWND view){
        update_lesson_preferences(view,[](state::StateData& data){data.preferences["lesson_narration_settings"]["rate"]=3.;});
    };
    const auto receipt=lesson.id+'/'+lesson.locale+'/'+lesson.pages.front().stable_id+'/'+card->stable_id+
        "/simulation/"+card->reading_step_digest;
    // A previous visit completed the simulation but left the first correct
    // guide unheard. Submit the later table through the real math controls.
    vector_table_feedback(backend,lesson,index+2,at_three,[&](state::StateData& data){
        seed(data);
        data.preferences["lesson_narration_steps"][receipt]=static_cast<std::int64_t>(card->simulation->execution->steps.size());
    });
    Fixture f(backend,false,true,true,"es",lesson,false,0,true,false,at_three,seed);
    f.reader->set_qa_playback_muted(true);
    check(lesson_page_state(f.view).index==0,"U5L1 did not open on the isolated page");
    wait([&]{return f.snapshot().page_audio_complete;},"complete U5L1 page before stepping",420000);
    // Enter the card directly. Seeking through the page first would grant
    // navigation permission for the very feedback this test must leave pending.
    const auto verify_prefix=[](const LessonReaderSnapshot& s){
        const auto earlier=std::ranges::find_if(s.segments,[](const auto& p){return p.block==5&&p.feedback&&p.correct;});
        check(earlier!=s.segments.end()&&!earlier->feedback_fully_played&&s.heard_through<=earlier-s.segments.begin(),
            "An earlier solved answer disappeared or received false listening credit");
    };
    const auto panel=child(f.view,1005+static_cast<int>(index)*100);
    const auto next=GetDlgItem(panel,112),previous=GetDlgItem(panel,111);
    check(next&&previous,"Missing visits navigation buttons");
    const auto select=[&](HWND button,std::size_t frame){
        SendMessageW(button,BM_CLICK,0,0);
        const auto suffix="/execution/"+std::to_string(frame)+"/variable/numeroDeSalas";
        wait([&]{const auto s=f.snapshot();return s.page_audio_complete&&s.index<s.segments.size()&&
            s.segments[s.index].region.ends_with(suffix)&&!s.playing;},"visits variable on selected step");
    };
    select(next,1);
    select(previous,0);
    const auto initial=f.snapshot();
    verify_prefix(initial);
    bool heard_name=false;
    f.reader->toggle();
    wait([&]{
        const auto s=f.snapshot();
        const auto& part=s.segments.at(s.index);
        check(part.region.find("/execution/0/")!=std::string::npos,
            "Reader left step 1 after numeroDeSalas for "+part.region);
        if(!s.playing||s.offset<=0)return false;
        check(s.playback_rate==3.,"First step did not actually play at 3X");
        if(part.region.ends_with("/variable/numeroDeSalas"))heard_name=true;
        return part.region.ends_with("/explanation");
    },"numeroDeSalas followed by its explanation without a backward jump");
    f.reader->pause();
    check(heard_name,"Skipped the first variable");
    verify_prefix(f.snapshot());
    std::cout<<"VISITS step 1 at 3X: numeroDeSalas -> explanation, earlier feedback unheard"<<std::endl;
    const auto stamp=[](const std::filesystem::path& path){return std::filesystem::last_write_time(state::native_io_path(path));};
    const auto inventory=[&]{
        std::map<std::filesystem::path,std::filesystem::file_time_type> files;
        for(const auto& entry:std::filesystem::directory_iterator(f.environment.paths.cache/L"kokoro"))
            if(entry.path().extension()==L".wav"||entry.path().filename().wstring().ends_with(L".timings.json"))
                files.emplace(entry.path().filename(),stamp(entry.path()));
        return files;
    };
    const auto prepared=inventory();
    check(!prepared.empty(),"No anticipatory audio files found");
    const auto explanation=[](const LessonReaderSnapshot& snapshot){
        const auto part=std::ranges::find_if(snapshot.segments,[](const auto& p){
            return p.region.find("/simulation/execution/")!=std::string::npos&&p.region.ends_with("/explanation");
        });
        check(part!=snapshot.segments.end()&&part->available,"Missing visits frame explanation");
        return part->recording.filename();
    };
    const auto first=explanation(initial);
    std::filesystem::path second,third;
    for(std::size_t frame=1;frame<16;++frame){
        const auto key="/simulation/execution/"+std::to_string(frame)+"/";
        const auto start=GetTickCount64();
        SendMessageW(next,BM_CLICK,0,0);
        const auto click=GetTickCount64()-start;pump();
        wait([&]{const auto s=f.snapshot();return s.planned&&s.index<s.segments.size()&&s.segments[s.index].region.find(key)!=std::string::npos;},
            "visits step plan "+std::to_string(frame+1));
        const auto plan=GetTickCount64()-start;
        const auto adopted=f.snapshot();
        // Full visible changes in trace order, including scope exit, a new
        // lifetime of personas, and the unchanged zero read in step 12.
        const std::vector<std::vector<std::string>> expected{
            {"numeroDeSalas"},{"numeroDeSalas"},{"visitas"},{"sala"},{},{"personas"},{"personas"},{"visitas"},
            {"sala","personas"},{},{"personas"},{},{"visitas"},{"sala","personas"},{},{"sala"}};
        std::vector<std::string> narrated;
        for(const auto& r:lesson_reading_regions(f.view))if(r.key.find(key+"variable/")!=std::string::npos)
            narrated.push_back(r.key.substr(r.key.rfind('/')+1));
        check(narrated==expected.at(frame),"Wrong variable announcements in visits step "+std::to_string(frame+1));
        const auto entry=narrated.empty()?std::string(card->simulation->execution->steps[frame].condition?
            "condition":"explanation"):"variable/"+narrated.front();
        check(adopted.segments.at(adopted.index).region.ends_with(key+entry),
            "The cursor did not start at the first spoken field of the selected step");
        for(const auto& part:adopted.segments)if(part.region.find("/simulation/execution/")==std::string::npos)
            check(part.available,"Changing a step discarded prepared audio outside the frame");
        wait([&]{const auto s=f.snapshot();return s.segments.at(s.index).available;},"first audio of the next visits step");
        const auto ready=GetTickCount64()-start;
        wait([&]{return f.snapshot().page_audio_complete;},"complete visits step");
        const auto s=f.snapshot();
        if(frame==8||frame==13){
            const auto exit=key+"variable/personas";
            const auto fields=lesson_reading_regions(f.view);
            check(std::ranges::count_if(fields,[&](const auto& r){
                return r.key.ends_with(exit)&&r.source_text=="personas\nFuera de alcance";
            })==1,"Missing or repeated scope exit for personas");
            bool counter=false,scope=false;
            f.reader->toggle();
            wait([&]{
                const auto live=f.snapshot();
                const auto& part=live.segments.at(live.index);
                check(part.region.find(key)!=std::string::npos,"Playback left the scope change");
                if(!live.playing||live.offset<=0)return false;
                if(part.region.ends_with(key+"variable/sala")){
                    check(!scope,"Repeated the counter after the scope exit");counter=true;
                }
                if(part.region.ends_with(exit)){
                    check(counter&&live.playback_rate==3.,"Scope exit skipped the counter or changed speed");
                    if(part.source.find("alcance")!=std::string::npos)scope=true;
                }
                return part.region.ends_with(key+"explanation");
            },"counter and scope exit before the explanation");
            f.reader->pause();
            check(scope,"The reader skipped the actual scope exit audio");
            std::cout<<"VISITS step "<<frame+1<<" at 3X: sala -> personas Fuera de alcance -> explanation"<<std::endl;
        }
        if(frame==1)second=explanation(s);
        if(frame==2)third=explanation(s);
        std::cout<<"VISITS step="<<frame+1<<" click_ms="<<click<<" plan_ms="<<plan<<" ready_ms="<<ready
            <<" complete_ms="<<GetTickCount64()-start<<" threads="<<s.foreground_synthesis_threads<<std::endl;
        check(s.page_audio_revision==initial.page_audio_revision&&!s.playing&&!s.allocated&&s.rate==3.,
            "Changing a step altered the page revision, playback rate or pause");
        check(!s.foreground_synthesis_threads,"The new step needed fresh synthesis after the page was complete");
    }
    check(!state::integer_value(read_lesson_state(f.view),"lesson_narration_steps",receipt),
        "Stepping while paused falsely credited listening");
    check(prepared==inventory(),"A visible step created or rewrote a precomputed recording or timing map");
    // Resume with four known misses. The selected and following frames,
    // then the next heading, must beat the unfinished first frame.
    const auto folder=f.environment.paths.cache.parent_path()/
        (L"visits-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()));
    const auto audio=folder/L"kokoro";
    const auto heading=std::ranges::find(initial.segments,index+1,&LessonReaderSegmentSnapshot::block);
    check(heading!=initial.segments.end()&&heading->available,"Missing heading after the visits card");
    const auto after=heading->recording.filename();
    // A one-frame exemption would still send the reader back at the
    // terminal transition or on the sentence immediately after the heading.
    f.reader->toggle();
    bool heard_heading=false;
    wait([&]{
        const auto s=f.snapshot();
        const auto& part=s.segments.at(s.index);
        check(part.block>=index&&part.block<=index+2,"Terminal step jumped to "+part.region);
        if(!s.playing||s.offset<=0)return false;
        if(part.block==index+1)heard_heading=true;
        return part.block==index+2;
    },"last visits frame leads through the heading to the next puzzle",60000);
    f.reader->pause();
    check(heard_heading,"Skipped the heading after the last step");
    verify_prefix(f.snapshot());
    f.reader->restart();f.reader->pause();f.reader->seek_seconds(6000);
    const auto restarted=f.snapshot();
    check(restarted.segments.at(restarted.index).block==5&&restarted.segments[restarted.index].feedback,
        "Restart no longer stops at the earlier unheard feedback");
    verify_prefix(restarted);
    std::cout<<"VISITS step 16 -> heading -> next puzzle, restart stops on earlier feedback"<<std::endl;
    const auto fill=[&](HWND view){
        at_three(view);
        std::filesystem::create_directories(audio);
        // A cache warmed on an earlier script keeps its original PCM namespace.
        // Copy only the seeds, never page completion or playback receipts.
        const auto seeds=f.environment.paths.cache/L"kokoro"/L"page-audio";
        std::filesystem::create_directories(audio/L"page-audio");
        for(const auto& entry:std::filesystem::directory_iterator(seeds)){
            if(entry.path().extension()==L".pcm-seed"&&entry.is_regular_file())
                std::filesystem::copy_file(state::native_io_path(entry.path()),
                    state::native_io_path(audio/L"page-audio"/entry.path().filename()));
        }
        for(const auto& [name,time]:prepared){
            if(name==after||name==first||name==second||name==third)continue;
            std::filesystem::copy_file(state::native_io_path(f.environment.paths.cache/L"kokoro"/name),
                                       state::native_io_path(audio/name));
        }
    };
    Fixture resumed(backend,false,true,true,"es",lesson,true,0,true,false,fill,[&](state::StateData& data){
        seed(data);
        data.preferences["lesson_narration_steps"][receipt]=std::int64_t{1};
    },folder);
    resumed.reader->set_qa_playback_muted(true);
    wait([&]{return resumed.snapshot().page_audio_complete;},"resume from visits step two with missing audio",180000);
    const auto s=resumed.snapshot();
    check(s.segments.at(s.index).region.ends_with("/execution/1/variable/numeroDeSalas")&&!s.playing,
        "Prefetch moved the paused visits cursor");
    check(stamp(audio/second)<stamp(audio/third)&&stamp(audio/third)<stamp(audio/after)&&stamp(audio/after)<stamp(audio/first),
        "A resumed step card prepared older frames ahead of the rest of the page");
    // The manual selection must outlive the controls, even with a different
    // listening prefix and no playback on the selected frame.
    const auto advance=GetDlgItem(child(resumed.view,1005+static_cast<int>(index)*100),112);
    for(int i=1;i<12;++i)SendMessageW(advance,BM_CLICK,0,0);
    const auto on_visits=[](const LessonReaderSnapshot& current){
        return current.page_audio_complete&&current.index<current.segments.size()&&
            current.segments[current.index].region.ends_with("/execution/12/variable/visitas");
    };
    wait([&]{return on_visits(resumed.snapshot());},"paused manual selection of visits step 13");
    resumed.reader.reset();
    check(flush_lesson_view(resumed.view),"Cannot save visits step 13");
    DestroyWindow(resumed.view);
    resumed.view=create_lesson_view(resumed.host,resumed.environment,lesson);
    check(resumed.view!=nullptr,"Cannot reopen the visits card");
    MoveWindow(resumed.view,0,0,980,720,TRUE);
    LessonViewHooks hooks;hooks.content_changed=[&](HWND){if(resumed.reader)resumed.reader->content_changed();};
    set_lesson_view_hooks(resumed.view,std::move(hooks));
    resumed.reader=make_qa_reader(resumed.view,resumed.environment,backend,[]{});
    resumed.reader->set_qa_playback_muted(true);
    wait([&]{return resumed.snapshot().page_audio_complete;},"complete inventory after reopening visits step 13");
    const auto mounted=resumed.snapshot();
    std::cout<<"VISITS reopened="<<mounted.segments.at(mounted.index).region<<" playing="<<mounted.playing
        <<" prefix="<<state::integer_value(read_lesson_state(resumed.view),"lesson_narration_steps",receipt)
        <<" frame="<<edit_text(GetDlgItem(child(resumed.view,1005+static_cast<int>(index)*100),106))<<std::endl;
    check(on_visits(mounted)&&!mounted.playing&&
        state::integer_value(read_lesson_state(resumed.view),"lesson_narration_steps",receipt)==1,
        "The listening prefix replaced the manual step or gained false credit");
    const auto regions=lesson_reading_regions(resumed.view);
    const auto field=std::ranges::find_if(regions,[](const auto& r){
        return r.key.ends_with("/execution/12/variable/visitas");
    });
    check(field!=regions.end()&&field->source_text=="visitas\n{7, 0}\n{7} → {7, 0}",
        "The visits narration gained a caption or lost a value");
    const auto target=field->target;
    const auto displayed=wide(edit_text(target));
    const auto value=displayed.find(L"{7, 0}"),caption=displayed.find(L"Valor actual"),change=displayed.find(L"{7} → {7, 0}");
    check(value<caption&&caption<change&&change<displayed.size(),"Missing vector fields");
    const auto lit=[&](std::size_t i){
        const auto at=static_cast<LONG>(i);
        return color(target,at)!=pending_color(target,at);
    };
    check(!lit(value)&&!lit(caption)&&!lit(change),"The new vector fields were not dimmed");
    verify_prefix(mounted);
    bool saw_value=false;
    const auto segment=std::ranges::find(mounted.segments,target,&LessonReaderSegmentSnapshot::target);
    check(segment!=mounted.segments.end()&&segment->available,"Missing vector recording");
    const auto first_mark=[&](std::size_t start){
        const auto mark=std::ranges::find_if(segment->timings,[&](const auto& t){return t.start>=start;});
        check(mark!=segment->timings.end(),"Missing exact time for a vector field");
        return mark->start_ms;
    };
    const auto value_ms=first_mark(wide("visitas\n").size());
    const auto change_ms=first_mark(wide("visitas\n{7, 0}\n").size());
    check(value_ms<change_ms,"Vector fields share one time marker");
    std::cout<<"VISITS vector value_ms="<<value_ms<<" change_ms="<<change_ms<<std::endl;
    resumed.reader->toggle();
    wait([&]{
        const auto state=resumed.snapshot();
        check(state.segments.at(state.index).region.find("/execution/12/")!=std::string::npos,
            "Restored step 13 jumped to "+state.segments.at(state.index).region);
        if(!state.playing||state.segments[state.index].target!=target)return false;
        check(state.playback_rate==3.,"Restored vector did not actually play at 3X");
        // The player clock can advance between the last paint and this
        // snapshot. Wait for the paint, but never allow early illumination.
        if(!lit(value)){
            check(!lit(caption)&&!lit(change),"Vector caption or change preceded the value");
            return false;
        }
        check(state.offset+1>=value_ms&&lit(value+5)&&lit(caption)&&lit(caption+11),
            "The vector or its caption was early or only partially lit");
        if(!lit(change)){
            if(state.offset<change_ms)saw_value=true;
            return false;
        }
        check(saw_value&&state.offset+1>=change_ms&&lit(change+4)&&lit(displayed.size()-1),"The transition did not light separately as a phrase");
        return true;
    },"separate highlights for vector value, caption and change at 3X",30000);
    resumed.reader->pause();
    verify_prefix(resumed.snapshot());
    resumed.reader->seek_seconds(-5);
    check(!lit(value)&&!lit(caption)&&!lit(change),"Rewind left the vector illuminated");
    std::cout<<"PASS all 16 visits frames on U5L1 page five"<<std::endl;
}

void recharge_final_transition(const std::shared_ptr<windows::NarrationWorker>& backend){
    const auto path=std::filesystem::path(build::source_root)/
        "app/src/main/assets/content/es/programming/cpp_fundamentals/edition_es_1__repeticion_y_terminacion/lesson_construir_un_proceso_de_recarga.json";
    const auto published=windows::load_lesson(path,"es");
    const auto& blocks=published.pages.at(2).blocks;
    const auto card=std::ranges::find_if(blocks,[](const auto& b){return b.id=="aporte_final_de_la_recarga"&&
        b.simulation&&b.simulation->view==curriculum::SimulationViewMode::stepCard;});
    check(card!=blocks.end()&&card+1!=blocks.end()&&(card+1)->type==curriculum::BlockType::heading,
        "Missing the published U4L10 card and its following heading");
    const auto count=card->simulation->execution->steps.size();
    check(count>=4,"Recharge transition needs at least four frames");
    const auto heading=(card+1)->text;
    const auto lesson=windows::parse_lesson_json(
        std::string(R"({"id":"qa_recharge_final_transition","title":"Recarga","pages":[{"blocks":[)")+
        card->raw_json+","+ (card+1)->raw_json+R"(]}]})","es");
    const auto& owned=lesson.pages.at(0).blocks.at(0);
    const auto card_key=lesson.id+'/'+lesson.locale+'/'+lesson.pages.at(0).stable_id+'/'+owned.stable_id+"/simulation";
    const auto receipt=card_key+"/"+owned.reading_step_digest;
    check(!owned.reading_step_digest.empty(),"The isolated recharge card has no authenticated reading identity");
    for(const int scenario:{0,1,2}){
        const bool gap=scenario!=0,legacy=scenario==2;
        const auto prefix=count-(gap?6:1);
        Fixture f(backend,false,true,true,"es",lesson,false,0,true,true,{},[&](state::StateData& data){
            data.preferences["native_windows"]["ui_language"]=std::string("es");
            data.preferences["lesson_narration_steps"][receipt]=static_cast<std::int64_t>(prefix);
            if(legacy)data.preferences["lesson_narration_steps"][receipt+"/heard/"+std::to_string(count-1)]=true;
        });
        f.reader->set_qa_playback_muted(true);
        update_lesson_preferences(f.view,[](state::StateData& data){
            data.preferences["lesson_narration_settings"]["rate"]=3.;
        });
        f.reader->settings_changed();
        const auto credits=[&]{return state::integer_value(read_lesson_state(f.view),"lesson_narration_steps",receipt);};
        const auto frame=[&]{
            for(const auto& region:lesson_reading_regions(f.view))
                if(region.reading_step&&region.reading_step->card_key==card_key)return region.reading_step->index;
            throw std::runtime_error("No visible recharge step");
        };
        check(frame()==(legacy?count-1:prefix)&&credits()==static_cast<std::int64_t>(prefix),
            "Fixture failed to restore the historic frame and honest hearing prefix");
        wait([&]{return f.snapshot().page_audio_complete;},"complete immutable audio inventory before changing frame",180000);
        const auto page_revision=f.snapshot().page_audio_revision;
        check(!page_revision.empty(),"The complete inventory has no page revision");
        if(gap&&!legacy){
            check(show_lesson_reading_step(f.view,card_key,count-1),"Cannot select the actual terminal frame");
            f.reader->content_changed();f.ready();
            check(frame()==count-1&&credits()==static_cast<std::int64_t>(prefix),
                "Browsing to the terminal frame falsely credited an unplayed step");
        }
        wait([&]{return f.snapshot().page_audio_complete;},"complete audio inventory at terminal frame",180000);
        check(f.snapshot().page_audio_revision==page_revision,"Changing the displayed frame changed the page audio inventory");
        check(frame()==count-1,"The selected final frame was rewound before Play");
        f.reader->toggle();
        bool final_played=false;
        const auto expected_prefix=gap?prefix:count;
        std::string last_status;
        wait([&]{
            const auto s=f.snapshot();
            if(s.status_text!=last_status){last_status=s.status_text;std::cout<<"RECHARGE status="<<last_status<<'\n';}
            if(!s.planned||s.index>=s.segments.size())return false;
            const auto& part=s.segments[s.index];
            check(frame()==count-1,"Reader illegally returned to an earlier frame after selecting the last one");
            if(part.block==1){
                check(credits()==static_cast<std::int64_t>(expected_prefix),
                    "Terminal navigation fabricated listening credit or lost real credit");
                check(final_played,"Reader skipped actual playback of the final frame");
                if(s.playing&&s.allocated&&s.offset>0){
                    check(part.region.find("/simulation/")==std::string::npos,
                        "Reader retained a simulation region after its completion");
                    return true;
                }
                return false;
            }
            if(!s.playing||!s.allocated||s.offset<=0||part.region.find("/simulation/execution/")==std::string::npos)return false;
            final_played=true;
            return false;
        },"automatic passage after final frame, without any backward recovery",180000);
        wait([&]{return f.snapshot().finished;},"the actual next heading finishes");
        check(credits()==static_cast<std::int64_t>(expected_prefix)&&!f.snapshot().waiting_gate,
            "The departed recharge card retained a gate or corrupted listening receipts");
        const auto complete=f.snapshot();
        check(complete.page_audio_complete&&complete.page_audio_revision==page_revision,
            "Leaving the simulation invalidated the complete page audio inventory");
        f.reader.reset();
        check(flush_lesson_view(f.view),"Cannot persist isolated terminal navigation");
        DestroyWindow(f.view);
        f.view=create_lesson_view(f.host,f.environment,lesson);
        check(f.view!=nullptr,"Cannot reopen the departed recharge card");
        MoveWindow(f.view,0,0,980,720,TRUE);
        LessonViewHooks hooks;hooks.content_changed=[&](HWND){if(f.reader)f.reader->content_changed();};
        set_lesson_view_hooks(f.view,std::move(hooks));
        f.reader=make_qa_reader(f.view,f.environment,backend,[]{});
        f.reader->set_qa_playback_muted(true);
        f.ready();
        const auto restored=f.snapshot();
        check(frame()==count-1&&credits()==static_cast<std::int64_t>(expected_prefix)&&
            restored.finished&&!restored.playing&&!restored.waiting_gate&&
            restored.segments.at(restored.index).region==complete.segments.at(complete.index).region&&
            restored.offset==complete.offset,
            "Reopening a departed card rewound to an earlier frame or lost the following heading");
        std::cout<<"PASS U4L10 final transition at 3x: "<<(legacy?"legacy final receipt with gaps":gap?"earlier gaps":"complete prefix")
            <<"; no backward transition, next heading heard: "<<heading<<'\n';
    }
}

void step_navigation(const std::shared_ptr<windows::NarrationWorker>& backend) {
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
        const auto simulation=GetParent(child(f.view,1600));
        const auto frame=GetDlgItem(simulation,106);
        check(frame!=nullptr,"Missing native step caption before Enter");
        const auto before=edit_text(frame);
        const auto visible=lesson_reading_regions(f.view);
        const auto step=std::ranges::find_if(visible,[](const auto& region){return region.reading_step.has_value();});
        check(step!=visible.end()&&step->reading_step->index+1<step->reading_step->count,
            "The Enter regression must start on a nonterminal step");
        const auto expected="Paso "+std::to_string(step->reading_step->index+2)+" de "+std::to_string(step->reading_step->count);
        // This long playback regression pumps the Windows queue between steps.
        // A fabricated MSG does not itself establish GetKeyState. Inherit
        // neither the user's modifiers nor a previous QA gesture. Use the
        // same thread-local scope as the existing reader shortcut tests;
        // restore it before pumping any more messages.
        {
            KeyboardStateScope keyboard;
            MSG down{target,WM_KEYDOWN,VK_RETURN,1};
            MSG repeat{target,WM_KEYDOWN,VK_RETURN,(LPARAM{1}<<30)|1};
            MSG up{target,WM_KEYUP,VK_RETURN,(LPARAM{3}<<30)|1};
            // Check that a modified Enter is not consumed by the ordinary
            // step dispatcher, then exercise the complete plain-key lifecycle.
            auto modified=keyboard.clear;
            modified[VK_SHIFT]=modified[VK_LSHIFT]=0x80;
            check(SetKeyboardState(modified.data())!=FALSE,"Cannot set QA Shift state");
            check(!dispatch_lesson_enter(down)&&edit_text(frame)==before,
                "Shift+Enter incorrectly advanced a simulation");
            check(SetKeyboardState(keyboard.clear.data())!=FALSE,"Cannot clear QA Shift state");
            const auto dispatch=[&](MSG& event,const char* phase){
                const bool handled=dispatch_lesson_enter(event);
                wchar_t name[96]{};
                GetClassNameW(event.hwnd,name,96);
                std::cout<<"STEP_ENTER phase="<<phase<<" handled="<<handled
                    <<" target="<<utf8(name)<<" step="<<edit_text(frame)
                    <<" shift="<<bool(GetKeyState(VK_SHIFT)&0x8000)
                    <<" ctrl="<<bool(GetKeyState(VK_CONTROL)&0x8000)
                    <<" alt="<<bool(GetKeyState(VK_MENU)&0x8000)<<'\n';
                return handled;
            };
            const bool accepted=dispatch(down,"down");
            const auto after_down=edit_text(frame);
            const bool repeated=dispatch(repeat,"repeat");
            const auto after_repeat=edit_text(frame);
            const bool released=dispatch(up,"up");
            const auto after_up=edit_text(frame);
            check(accepted&&repeated&&released,
                "Step Enter lifecycle failed at "+before+": down="+std::to_string(accepted)+
                " repeat="+std::to_string(repeated)+" up="+std::to_string(released));
            check(after_down==expected&&after_repeat==expected&&after_up==expected,
                "A single Enter must advance exactly one step: expected "+expected+
                "; down="+after_down+" repeat="+after_repeat+" up="+after_up);
        }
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
            check(variable.empty(),"The unchanged counter was repeated: "+variable);
            const auto product=" "+planned_speech("2*3","inline")+" ";
            check(product.find(" por ")!=std::string::npos,"An explicit multiplication lost its spoken operator: "+product);
            const auto page=lesson_page_state(f.view);
            for(const int version:{0,1,2}){
                const bool console=version==0,repeated=version==2;
                const auto old=repeated?previous_step_card_variable_lesson_reading_regions(f.view):
                    console?previous_step_card_output_lesson_reading_regions(f.view):
                    previous_step_card_lesson_reading_regions(f.view);
                const std::string prefix="/simulation/execution/5/";
                const auto removed=prefix+(repeated?"variable/i":console?"output":"fragment");
                const auto successor=prefix+"explanation";
                std::vector<windows::NarrationSegment> script;
                std::optional<std::size_t> cursor;
                for(const auto& region:old){
                    if(region.key.ends_with(prefix+"variable/i"))
                        check(region.math_mode==(repeated?"text":"auto"),"Archived variable changed reading mode");
                    const auto sentences=backend->plan(region.source_text,"es",{},region.reading_context,
                        region.math_mode,windows::NarrationOutputDataPolicy::current,region.text_semantics,
                        windows::NarrationSemanticPolicy::current,false,"ef_dora");
                    if(repeated&&region.key.ends_with(removed)){
                        std::string spoken;
                        for(const auto& sentence:sentences)spoken+=" "+sentence.spoken;
                        check(name=="i"&&value=="uno"&&words(spoken)==name+" "+value,
                            "The archived counter should speak exactly i uno, heard ["+spoken+"]");
                    }
                    if(region.key.ends_with(removed)){
                        check(!sentences.empty()&&(repeated?region.source_text=="i\n1":console?region.source_text=="0:1:":region.source_text.starts_with("Activo")),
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

void run(const std::shared_ptr<windows::NarrationWorker>& backend){
    // Both regressions are mandatory. A table failure must not suppress the
    // independent Enter and final-step observations in this same CTest run.
    std::string failures;
    const auto exercise=[&](const char* name,auto scenario){
        try{scenario(backend);}
        catch(const std::exception& failure){
            failures+=std::string(name)+": "+failure.what()+"\n";
        }
    };
    exercise("Table playback",case_table_shading);
    exercise("Step navigation",step_navigation);
    check(failures.empty(),failures);
}
} // namespace step_card_reading_test
