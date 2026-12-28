// Included in the hosted course-edition executable, using its isolated profile,
// actual Win32 lesson view, state store and file helpers.
void publication_math_numbers(const fs::path& versions){
    const auto read_version=[&](unsigned version){return bytes(versions/("math-v"+std::to_string(version)+".json"));};
    const auto initial=windows::parse_lesson_json(read_version(1),"es");
    const auto copied=windows::parse_lesson_json(bytes(versions/"math-copy.json"),"es");
    require(copied.course_edition_source&&copied.course_edition_source->lesson_id==initial.id&&
        curriculum::math_evaluation_source(copied.pages.at(0).blocks.at(0)).find("0.125")!=std::string_view::npos,
        "La copia de edición autenticada perdió la fuente decimal.");
    const auto revised_copy=windows::parse_lesson_json(bytes(versions/"math-copy-update.json"),"es");
    const auto& revised_measure=revised_copy.pages.at(0).blocks.at(0);
    require(revised_measure.previous_assessments.size()==1&&
        curriculum::math_evaluation_source(revised_measure).find("9007199254740993")!=std::string_view::npos,
        "Una revisión de la copia de edición perdió los criterios de la fuente matemática original.");
    const auto second=windows::parse_lesson_json(read_version(2),"es");
    const auto third_source=read_version(3);
    const auto third=windows::parse_lesson_json(third_source,"es");
    const auto& first=initial.pages.at(0).blocks.at(0);
    const auto& latest=third.pages.at(0).blocks.at(0);
    require(curriculum::math_evaluation_source(first).find("0.125")!=std::string_view::npos&&latest.previous_assessments.size()==2,
        "No se preservaron las tres versiones del criterio numérico.");
    require(curriculum::math_evaluation_source(*latest.previous_assessments.at(1)).find("9007199254740992")!=std::string_view::npos&&
        curriculum::math_evaluation_source(latest).find("9007199254740993")!=std::string_view::npos,
        "La precisión de la respuesta cambió en el lector o en su archivo histórico.");
    const auto metadata=windows::parse_lesson_progress_metadata(third_source,"es");
    require(metadata.state_layout.publication_epochs.size()==2&&
        third.state_layout.publication_epochs.at(0).digest==second.state_layout.publication_epochs.at(0).digest&&
        metadata.state_layout.publication_epochs.at(1).digest==third.state_layout.publication_epochs.at(1).digest,
        "La misma publicación matemática tiene huellas distintas al actualizar por etapas o al abrir el catálogo.");
    auto variant=third_source;
    const auto final_answer=variant.find("9007199254740993");
    require(final_answer!=variant.npos,"Falta la respuesta entera exacta en la publicación de prueba.");
    variant.replace(final_answer,16,"9007199254740992");
    const auto changed=windows::parse_lesson_json(variant,"es");
    require(changed.state_layout.publication_epochs.at(1).digest!=third.state_layout.publication_epochs.at(1).digest&&
        changed.pages.at(0).blocks.at(0).previous_assessments.size()==1,
        "Dos respuestas enteras adyacentes a 2^53 recibieron la misma identidad.");
}
void publication_choice_options(const fs::path& versions){
    const auto load=[&](std::string_view stem,int revision,bool metadata=false){
        const auto raw=bytes(versions/(std::string(stem)+std::to_string(revision)+".json"));
        return metadata?windows::parse_lesson_progress_metadata(raw,"es"):windows::parse_lesson_json(raw,"es");
    };
    const auto choice=[](const curriculum::Lesson& lesson)->const curriculum::Block&{
        const auto& block=lesson.pages.at(0).blocks.at(0);
        require(block.type==curriculum::BlockType::multiple_choice,"La actividad QA debe ser de selección.");
        return block;
    };
    const std::array<curriculum::Lesson,4> lessons{load("choice-v",1),load("choice-v",2),
        load("choice-v",3),load("choice-v",4)};
    const std::array<std::array<int,3>,4> positions{{{{0,1,2}},{{2,0,1}},{{0,2,1}},{{1,-1,0}}}};
    for(std::size_t start=0;start<3;++start)for(int option=0;option<3;++option)for(bool submitted:{false,true}){
        Profile profile(L"options-"+std::to_wstring(start)+L"-"+std::to_wstring(option)+L"-"+std::to_wstring(submitted));
        state::StateData baseline;state::prepare_lesson_state(baseline,lessons[start]);
        const auto& original=choice(lessons[start]);
        state::Response answer;answer.selected=positions[start][option];
        answer.correct=submitted&&option==0;
        if(submitted)state::mark_response_reviewed(answer,original);
        state::put_response(baseline,lessons[start],original,answer);
        const auto owner=state::response_storage_key(lessons[start],original);
        const auto saved_receipt=baseline.preferences.at("learning_progress").at(owner);
        for(bool staged:{false,true}){
            profile.save(baseline);
            for(std::size_t revision=staged?start+1:3;revision<lessons.size();++revision){
                const auto& lesson=lessons[revision];const auto& active=choice(lesson);
                auto data=profile.load();state::prepare_lesson_state(data,lesson);
                const auto check=[&](const state::StateData& value,const curriculum::Lesson& model){
                    const auto& block=choice(model);
                    const auto recovered=state::get_response(value,model,block);
                    const auto selected=positions[revision][option];
                    const bool correct=submitted&&selected>=0&&option==(revision==3?2:0);
                    require(recovered&&recovered->selected==selected&&recovered->correct==correct,
                        "Una revisión de opción perdió la identidad o acreditó otra respuesta.");
                    require(state::response_reviewed(*recovered,block)==(submitted&&selected>=0&&!correct),
                        "La migración cambió un borrador en intento o perdió la revisión compatible.");
                    require(value.preferences.at("learning_progress").at(owner)==saved_receipt,
                        "La migración reescribió la respuesta de origen.");
                };
                check(data,lesson);
                const auto catalog=load("choice-v",static_cast<int>(revision+1),true);
                check(data,catalog);
                profile.save(data);
                check(profile.load(),lesson);
                require(active.option_ids.empty()==(revision<2),"El cargador perdió la declaración de identidades.");
            }
        }
    }
    // Reject malformed identities in both loaders, including resurrection
    // of a retired option after the fourth publication removed it.
    const auto reject_both=[&](const std::string& raw,std::string_view message){
        rejects([&]{(void)windows::parse_lesson_json(raw,"es");},message);
        rejects([&]{(void)windows::parse_lesson_progress_metadata(raw,"es");},message);
    };
    reject_both(bytes(versions/"choice-reused.json"),"Se reutilizó una opción retirada.");
    const auto fourth=bytes(versions/"choice-v4.json");
    const auto edit_ids=[&](auto action){
        return changed(fourth,[&](JsonObject root){
            auto block=root.GetNamedArray(L"pages").GetObjectAt(0).GetNamedArray(L"blocks").GetObjectAt(0);
            action(block);
        });
    };
    reject_both(edit_ids([](JsonObject block){block.Remove(L"optionIds");}),"Se retiró la identidad publicada.");
    reject_both(edit_ids([](JsonObject block){auto ids=block.GetNamedArray(L"optionIds");ids.SetAt(1,ids.GetAt(0));}),
        "Se aceptó una identidad duplicada.");
    reject_both(edit_ids([](JsonObject block){auto ids=block.GetNamedArray(L"optionIds");ids.RemoveAtEnd();}),
        "Se aceptó una lista de identidades incompleta.");
    reject_both(edit_ids([](JsonObject block){auto ids=block.GetNamedArray(L"optionIds");
        ids.SetAt(2,JsonValue::CreateStringValue(L"legacy_option_99"));}),"Se inventó una opción histórica.");

    // Real active U4L10: reword and rotate its published alternatives in
    // two QA-only revisions, retaining the saved choice receipts on disk.
    const std::array<curriculum::Lesson,3> actual{load("u4l10-choice-v",1),
        load("u4l10-choice-v",2),load("u4l10-choice-v",3)};
    const auto by_id=[](const curriculum::Lesson& model,std::string_view id)->const curriculum::Block&{
        const auto position=curriculum::stable_block_position(model,id);
        require(position.has_value(),"Desapareció una actividad de U4L10.");
        return model.pages.at(position->page).blocks.at(position->block);
    };
    for(const bool submitted:{true,false}){
        Profile profile(submitted?L"u4l10-solved-options":L"u4l10-choice-drafts");
        state::StateData baseline;state::prepare_lesson_state(baseline,actual[0]);
        std::map<std::string,std::string> selected_ids;
        for(const auto& page:actual[0].pages)for(const auto& block:page.blocks)
            if(block.type==curriculum::BlockType::multiple_choice){
                require(block.correct_index.has_value(),"Falta el criterio de U4L10.");
                const auto selected=*block.correct_index;
                selected_ids.emplace(block.stable_id,block.option_ids.empty()?curriculum::legacy_choice_option_id(selected):block.option_ids.at(selected));
                state::Response answer;answer.selected=static_cast<std::int64_t>(selected);answer.correct=submitted;
                if(submitted)state::mark_response_reviewed(answer,block);
                state::put_response(baseline,actual[0],block,answer);
            }
        require(selected_ids.size()>=4,"La regresión U4L10 necesita sus cuatro preguntas originales.");
        for(const bool staged:{false,true}){
            profile.save(baseline);
            for(std::size_t revision=staged?1:2;revision<actual.size();++revision){
                auto data=profile.load();state::prepare_lesson_state(data,actual[revision]);
                const auto check=[&](const state::StateData& value,const curriculum::Lesson& model){
                    for(const auto& [owner,id]:selected_ids){
                        const auto& block=by_id(model,owner);
                        const auto found=std::ranges::find(block.option_ids,id);
                        require(found!=block.option_ids.end(),"Se perdió una identidad de opción de U4L10.");
                        const auto response=state::get_response(value,model,block);
                        require(response&&response->selected==found-block.option_ids.begin()&&response->correct==submitted
                            &&!state::response_reviewed(*response,block),
                            "U4L10 perdió un acierto o acreditó un borrador tras reformular varias opciones.");
                        const auto old_key=state::response_storage_key(actual[0],by_id(actual[0],owner));
                        require(value.preferences.at("learning_progress").at(old_key)==baseline.preferences.at("learning_progress").at(old_key),
                            "Se reescribió un recibo histórico de U4L10.");
                    }
                };
                check(data,actual[revision]);
                check(data,load("u4l10-choice-v",static_cast<int>(revision+1),true));
                profile.save(data);check(profile.load(),actual[revision]);
            }
        }
    }
    std::cout<<"PASS opciones persistentes: migración directa/escalonada, retiro, criterio, borradores y cuatro preguntas reales de U4L10; ambos cargadores, StateStore y reapertura. Sin ejecución de código del alumno.\n";
}
void publication_u6l3_source_format(const fs::path& versions) {
    const auto before=windows::parse_lesson_json(bytes(versions/"u6l3-format-v1.json"),"es");
    const auto after=windows::parse_lesson_json(bytes(versions/"u6l3-format-v2.json"),"es");
    const auto indexed=windows::parse_lesson_progress_metadata(bytes(versions/"u6l3-format-v2.json"),"es");
    const auto published=windows::parse_lesson_json(bytes(versions/"u6l3-published.json"),"es");
    const auto reworded=windows::parse_lesson_json(bytes(versions/"u6l3-reworded.json"),"es");
    const auto owner=[](const curriculum::Lesson& lesson)->const curriculum::Block& {
        const auto pos=curriculum::stable_block_position(lesson,"block_0002_0029");
        require(pos.has_value()&&pos->page==2,"U6L3 lost its published page-three editor");
        return lesson.pages.at(pos->page).blocks.at(pos->block);
    };
    const auto table=[](const curriculum::Lesson& lesson)->const curriculum::Block& {
        const auto pos=curriculum::stable_block_position(lesson,"block_0005_0006");
        require(pos.has_value()&&pos->page==5,"U6L3 lost its published page-six table");
        return lesson.pages.at(pos->page).blocks.at(pos->block);
    };
    const auto peer=[](const curriculum::Lesson& lesson)->const curriculum::Block& {
        const auto pos=curriculum::stable_block_position(lesson,"block_0005_0019");
        require(pos.has_value()&&pos->page==5,"U6L3 lost its other page-six compiler");
        return lesson.pages.at(pos->page).blocks.at(pos->block);
    };
    const auto unaffected=[](const curriculum::Lesson& lesson)->const curriculum::Block& {
        const auto pos=curriculum::stable_block_position(lesson,"block_0001_0024");
        require(pos.has_value()&&pos->page==1,"U6L3 lost its unchanged page-two editor");
        return lesson.pages.at(pos->page).blocks.at(pos->block);
    };
    const auto& original=owner(before);
    const auto& formatted=owner(after);
    require(original.initial_code!=formatted.initial_code&&
        formatted.source_format_original_initial_code==original.initial_code&&
        owner(indexed).source_format_original_initial_code==original.initial_code&&
        curriculum::draft_key("programming",before,original)==curriculum::draft_key("programming",after,formatted)&&
        curriculum::exercise_key(before,original)==curriculum::exercise_key(after,formatted),
        "A general publication failed to retain the exact U6L3 source contract in both loaders");
    require(formatted.initial_code.find("// Termina la llamada.\n        \n")!=std::string::npos&&formatted.initial_code.find("renglón.\n    \n")!=std::string::npos,
        "The new template lost its physical blank line");
    const state::StateData fresh;
    const auto starter=state::get_draft(fresh,curriculum::draft_key("programming",after,formatted),formatted.initial_code,"0");
    require(!starter.has_saved&&starter.source==formatted.initial_code,"A new editor did not receive the physically spaced starter");
    const auto reference=std::ranges::find_if(before.pages.at(2).blocks,[](const auto& block){
        return block.type==curriculum::BlockType::code&&block.code.find("void avisarSiTermino(int pendientes)")!=std::string::npos&&
            block.code.find("return;")!=std::string::npos&&block.code.find("std::cout << \"Todo listo\\n\";")!=std::string::npos;
    });
    require(reference!=before.pages.at(2).blocks.end(),"Missing authentic published U6L3 reference program");
    const auto& program=reference->code;
    require(original.input_check&&formatted.input_check&&owner(published).input_check&&owner(reworded).input_check&&
        original.input_check==formatted.input_check&&owner(published).input_check==owner(reworded).input_check&&
        owner(published).input_check->early_returns==std::vector<std::string>{"avisarSiTermino"}&&
        unaffected(before).input_check==unaffected(published).input_check&&
        owner(published).initial_code==formatted.initial_code&&owner(reworded).initial_code==formatted.initial_code,
        "The isolated publications failed to separate the format-only and new procedure objectives");
    const auto unaffected_reference=std::ranges::find_if(before.pages.at(1).blocks,[](const auto& block){
        return block.type==curriculum::BlockType::code&&block.code.find("int signo(int valor)")!=std::string::npos&&
            block.code.find("int main()")!=std::string::npos&&block.code.find("if (valor > 0)")!=std::string::npos;
    });
    require(unaffected_reference!=before.pages.at(1).blocks.end(),"Missing unchanged U6L3 page-two reference");
    Profile reference_profile(L"u6l3-unaffected-reference");
    windows::CppRunRequest unchanged_request;unchanged_request.request_id=800;unchanged_request.revision=800;
    unchanged_request.source_utf8=unaffected_reference->code;unchanged_request.stdin_utf8="0";
    unchanged_request.input_check=unaffected(before).input_check;
    unchanged_request.project_key=curriculum::draft_key("programming",before,unaffected(before));
    unchanged_request.projects_directory=reference_profile.environment.paths.root/"msvc-reference";
    require(windows::compiler_runtime_request_allowed(unaffected(before),unchanged_request),"Unchanged reference did not meet its objective");
    const auto unchanged_result=windows::run_cpp(unchanged_request);
    const auto unchanged_capture=windows::capture_cpp_execution(unchanged_request,unchanged_result);
    require(unchanged_capture.execution_completed&&windows::evaluate_cpp_output_check(*unaffected(before).output_check,unchanged_capture,unchanged_request.revision).verdict==curriculum::OutputVerdict::correct,
        "Unchanged U6L3 reference execution failed");
    for(const unsigned count:{0u,1u,3u}) {
        Profile profile(count==0?L"u6l3-format-draft":count==1?L"u6l3-format-one":L"u6l3-format-three");
        state::StateData data;
        state::prepare_lesson_state(data,before);
        (void)windows::record_compiler_puzzle_case(data,before,unaffected(before),unchanged_request,unchanged_capture,"QA unchanged execution");
        require(windows::compiler_puzzle_case_count(data,before,unaffected(before))==1&&windows::compiler_puzzle_completed(data,before,unaffected(before)),
            "Unchanged U6L3 execution did not earn its original case");
        state::Response partial;partial.raw_json=R"({"responses":{"comparaciones_y_nivelcampos":{"type":"fields","values":{"dato_1_1":"1","dato_1_2":"2","dato_3_1":"2"}}}})";
        state::put_response(data,before,table(before),partial);
        const auto partial_saved=state::get_response(data,before,table(before));
        require(partial_saved&&!partial_saved->correct,"Failed to prepare real partial U6L3 table response");
        const auto peer_key=curriculum::draft_key("programming",before,peer(before));
        state::Draft peer_draft;peer_draft.source=peer(before).initial_code+"// other saved U6L3 editor\n";peer_draft.input="4";
        state::put_draft(data,peer_key,peer_draft);
        for(unsigned n=0;n<count;++n) {
            const auto& expected=original.output_check->cases.at(n);
            windows::CppRunRequest request;request.request_id=100+n;request.revision=100+n;request.source_utf8=program;
            request.stdin_utf8=expected.standard_input;
            request.project_key=curriculum::draft_key("programming",before,original);
            request.input_check=original.input_check;request.local_role_check=original.local_role_check;
            request.local_int_check=original.local_int_check;request.local_string_check=original.local_string_check;
            request.projects_directory=profile.environment.paths.root/("u6l3-msvc-"+std::to_string(n));
            require(windows::compiler_runtime_request_allowed(original,request),"Published U6L3 reference did not match the original objective");
            const auto execution=windows::run_cpp(request);
            require(execution.error_utf8.empty()&&execution.compilation.succeeded(),
                "Real U6L3 MSVC compilation failed: "+execution.error_utf8+execution.compilation.stdout_bytes+execution.compilation.stderr_bytes);
            const auto capture=windows::capture_cpp_execution(request,execution);
            require(capture.execution_completed&&windows::evaluate_cpp_output_check(*original.output_check,capture,request.revision).verdict==curriculum::OutputVerdict::correct,
                "Real U6L3 MSVC execution failed its original contract");
            (void)windows::record_compiler_puzzle_case(data,before,original,request,capture,"QA historical execution");
            require(windows::compiler_puzzle_case_count(data,before,original)==n+1,
                "The valid U6L3 MSVC receipt did not record its case");
        }
        const auto draft_key=curriculum::draft_key("programming",before,original);
        state::Draft draft;draft.source=program;draft.input="10";draft.selection_start=4;draft.selection_end=7;
        draft.indentation_json=state::make_indentation_metadata(draft.source,{});
        state::put_draft(data,draft_key,draft);
        state::save_current_page(data,before,2);
        profile.save(data);
        for(unsigned reopen=0;reopen<2;++reopen) {
            auto saved=profile.load();state::prepare_lesson_state(saved,after);
            require(windows::compiler_puzzle_case_count(saved,after,formatted)==count&&
                windows::compiler_puzzle_completed(saved,after,formatted)==(count>0)&&
                windows::compiler_puzzle_progress_completed(saved,after,formatted)==(count>0),
                "A format-only publication lost the U6L3 count, completion or access");
            const auto restored=state::get_draft(saved,draft_key,formatted.initial_code,"0");
            require(restored.has_saved&&restored.source==draft.source&&restored.input==draft.input&&
                restored.selection_start==draft.selection_start&&restored.selection_end==draft.selection_end,
                "The format revision modified an existing student's code, input or selection");
            const auto partial_restored=state::get_response(saved,after,table(after));
            require(partial_restored&&!partial_restored->correct&&partial_restored->raw_json==partial_saved->raw_json,
                "The publication modified the partial U6L3 page-six table or awarded an incomplete answer");
            const auto peer_restored=state::get_draft(saved,curriculum::draft_key("programming",after,peer(after)),peer(after).initial_code,"4");
            require(peer_restored.has_saved&&peer_restored.source==peer_draft.source&&peer_restored.input==peer_draft.input,
                "The publication modified an unrelated U6L3 compiler draft");
            profile.save(saved);
        }
        // Do not move a profile from a synthetic publication to a different
        // real journal. Restart from its exact common origin; then migrate
        // through the actual new procedural requirements and a later prose edit.
        profile.save(data);
        for(const auto* lesson:{&published,&reworded,&reworded}) {
            auto saved=profile.load();state::prepare_lesson_state(saved,*lesson);
            const auto& activity=owner(*lesson);
            require(windows::compiler_puzzle_case_count(saved,*lesson,activity)==0&&
                !windows::compiler_puzzle_completed(saved,*lesson,activity)&&
                !windows::compiler_puzzle_progress_completed(saved,*lesson,activity),
                "New early return requirement reused a receipt that never tested the procedure");
            require(windows::compiler_puzzle_case_count(saved,*lesson,unaffected(*lesson))==1&&
                windows::compiler_puzzle_completed(saved,*lesson,unaffected(*lesson)),
                "A new procedure reset an unrelated unchanged compiler");
            const auto restored=state::get_draft(saved,curriculum::draft_key("programming",*lesson,activity),activity.initial_code,"0");
            require(restored.has_saved&&restored.source==draft.source&&restored.input==draft.input&&
                restored.selection_start==draft.selection_start&&restored.selection_end==draft.selection_end,
                "New procedural requirements replaced a previously saved draft");
            const auto partial_restored=state::get_response(saved,*lesson,table(*lesson));
            require(partial_restored&&!partial_restored->correct&&partial_restored->raw_json==partial_saved->raw_json,
                "The actual procedural publication modified the partial table");
            profile.save(saved);
        }
    }
    const auto revision=bytes(versions/"u6l3-format-v2.json");
    const auto corrupt=changed(revision,[](JsonObject root){
        const auto ids=root.GetNamedObject(L"stateLayout").GetNamedArray(L"current").GetObjectAt(2).GetNamedArray(L"blocks");
        for(unsigned i=0;i<ids.Size();++i)if(ids.GetStringAt(i)==L"block_0002_0029") {
            auto block=root.GetNamedArray(L"pages").GetObjectAt(2).GetNamedArray(L"blocks").GetObjectAt(i);
            auto code=winrt::to_string(block.GetNamedString(L"initialCode"));
            const auto located=code.find("pendientes != 0");
            require(located!=std::string::npos,"Missing QA executable-code mutation");
            code.replace(located,15,"pendientes == 0");
            block.Insert(L"initialCode",JsonValue::CreateStringValue(winrt::to_hstring(code)));
        }
    });
    rejects([&]{(void)windows::parse_lesson_json(corrupt,"es");},"A claimed format revision changed C++ tokens");
    rejects([&]{(void)windows::parse_lesson_progress_metadata(corrupt,"es");},"Catalog accepted executable changes as formatting");
    std::cout<<"PASS U6L3 publication formatting: original completion proofs, 0/1/3 runs, draft, partial page-six table, unrelated editor, two reopenings, both loaders, published procedure and later prose edit, independent unchanged compiler, invalid executable mutation.\n";
}
void publication_catalog_test(const fs::path& versions){
    publication_u6l3_source_format(versions);
    publication_math_numbers(versions);
    publication_choice_options(versions);
    Profile files(L"catalog-layout");
    const auto root=files.environment.paths.root/"content";
    fs::create_directories(root);
    fs::copy(versions/"images",root/"images",fs::copy_options::recursive);
    const auto locale=root/"es";
    write(locale/"recursos"/"entrada.json",R"({"id":"entrada","title":"Preparación","pages":[{"blocks":[{"type":"paragraph","text":"Revisa las cajas."}]}]})");
    const auto publish=[&](int revision){
        const std::string unit=revision==1?"origen":"taller";
        const std::string asset=revision==1?"recursos/inventario.json":"taller/cajas.json";
        write(locale/asset,bytes(versions/("v"+std::to_string(revision)+".json")));
        const auto metadata=object(bytes(locale/asset));
        const auto title=winrt::to_string(metadata.GetNamedString(L"title"));
        const auto requirement=revision==3?R"(,"prerequisites":["entrada"])":"";
        write(locale/"catalogLayout.json",std::string(R"({"version":1,"routes":[{"id":"programming","title":"Ruta de prueba","courses":[{"id":"curso","title":"Curso editable","units":[{"id":"preliminar","title":"Preparación","lessons":[{"id":"entrada","title":"Preparación","asset":"recursos/entrada.json"}]},{"id":")")+
            unit+R"(","title":"Cajas","lessons":[{"id":"qa_revisiones","title":")"+title+
            R"(","asset":")"+asset+"\""+requirement+R"(}]}]}]}],"successors":)"+
            (revision==1?"{}":"{\"origen\":\"taller\"}")+"}");
    };
    const curriculum::CatalogLocation saved{"es","programming","curso","origen","qa_revisiones",true};
    const auto lookup=[&](const state::StateData& data,const curriculum::CatalogLocation& where){
        const auto target=windows::authored_lesson_destination(root,where,data);
        require(target.has_value(),"Se perdió la continuación de la lección guardada.");
        const auto entry=windows::active_catalog_lesson(root,*target,target->lesson);
        require(entry.has_value(),"La continuación no tiene archivo publicado.");
        return std::pair{*target,windows::load_published_lesson(root,entry->asset,entry->asset_locale)};
    };
    const auto by_id=[](const curriculum::Lesson& lesson,std::string_view id)->const curriculum::Block&{
        const auto pos=curriculum::stable_block_position(lesson,id);
        require(pos.has_value(),"Falta una identidad de bloque de la publicación.");
        return lesson.pages.at(pos->page).blocks.at(pos->block);
    };
    const auto check_image=[&](const curriculum::Lesson& lesson,std::string_view edition){
        const auto& image=by_id(lesson,"block_0000_0005").image;
        const auto path="images/cajas/"+std::string(edition)+"/capacidad.png";
        require(image&&image->src==path&&fs::is_regular_file(root/path),
            "La lección no abrió el recurso gráfico de la publicación correspondiente.");
    };
    const auto check_table=[&](View& view,bool revised){
        const auto position=curriculum::stable_block_position(view.lesson,"block_0000_0004");
        require(position&&position->page==lesson_page_state(view.view).index,
            "La tabla publicada no está en la página abierta.");
        const auto& block=by_id(view.lesson,"block_0000_0004");
        require(block.simulation&&block.simulation->case_table,
            "Se perdió la tabla de lectura durante la revisión.");
        const curriculum::SimulationCaseTable expected=revised
            ?curriculum::SimulationCaseTable{
                {{"piezas","Cantidad"},{"caja","Color"},{"zona","Zona"}},
                {{"roja",{"5","Roja","B"}},{"azul",{"2","Azul","A"}}}}
            :curriculum::SimulationCaseTable{
                {{"caja","Caja"},{"piezas","Piezas"}},
                {{"azul",{"Azul","2"}},{"roja",{"Roja","5"}}}};
        require(*block.simulation->case_table==expected,
            "El cargador no conservó los encabezados, celdas o el orden publicado.");
        for(const int width:{1100,480,1100}){
            MoveWindow(view.view,0,0,width,850,TRUE);pump();
            const auto regions=lesson_reading_regions(view.view);
            std::size_t cells=0;
            for(const auto& region:regions){
                if(region.block_index!=position->block||region.key.find("/table/")==std::string::npos)continue;
                require(cells<expected.rows.size()*expected.columns.size(),
                    "La vista añadió una celda de lectura no publicada.");
                const auto row=cells/expected.columns.size(),column=cells%expected.columns.size();
                const auto& header=expected.columns[column];
                const auto& value=expected.rows[row];
                const auto prefix=header.header+" · ";
                require(!region.is_exercise&&IsWindow(region.target)&&
                    region.key.ends_with("/table/"+value.id+"/"+header.id)&&
                    region.source_text==prefix+value.cells[column]&&
                    region.column_prefix_length==wide(prefix).size(),
                    "La tabla perdió la asociación entre fila, columna y fuente narrable.");
                ++cells;
            }
            if(cells!=expected.rows.size()*expected.columns.size()){
                std::cerr<<"PUBLICATION_TABLE revised="<<revised<<" width="<<width
                    <<" page="<<position->page<<" block="<<position->block
                    <<" cells="<<cells<<" expected="<<expected.rows.size()*expected.columns.size()<<'\n';
                for(const auto& region:regions)
                    std::cerr<<"  block="<<region.block_index<<" key="<<region.key
                        <<" source="<<region.source_text<<'\n';
            }
            require(cells==expected.rows.size()*expected.columns.size(),
                "La vista omitió celdas al cambiar el ancho de la tabla publicada.");
        }
    };
    require(bytes(root/"images/cajas/inicial/capacidad.png")!=bytes(root/"images/cajas/revisada/capacidad.png"),
        "Las dos publicaciones deben presentar imágenes distintas.");
    for(const bool compatible:{true,false}){
        publish(1);Profile profile(compatible?L"compatible":L"reintento");
        const auto initial=lookup({},saved).second;
        check_image(initial,"inicial");
        state::StateData baseline;
        state::prepare_lesson_state(baseline,initial);
        state::Response choice;choice.correct=true;choice.selected=0;
        state::put_response(baseline,initial,by_id(initial,"block_0000_0001"),choice);
        state::Response answer;answer.correct=true;answer.answer=compatible?"uno":"1";
        state::put_response(baseline,initial,by_id(initial,"block_0000_0002"),answer);
        const auto original_key=curriculum::draft_key("programming",initial,by_id(initial,"block_0000_0006"));
        state::Draft draft;draft.source="int main(){return 13;}";draft.input="13\n";draft.selection_start=3;draft.selection_end=8;
        draft.indentation_json=state::make_indentation_metadata(draft.source,{});
        state::put_draft(baseline,original_key,draft);
        state::save_current_page(baseline,initial,0);
        auto& reserve=baseline.preferences["attempt_reserve_seconds_test"];
        reserve["reserve_programming"]=3.25;
        reserve["updated_at_programming"]=std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        reserve["recovery_interval_programming"]=attempts::recovery_millis;
        // Mount the original publication through the real view, without
        // contaminating the baseline used for staged/direct comparisons.
        profile.save(baseline);
        {View view(profile,initial);check_table(view,false);
            require(!windows::compiler_puzzle_progress_completed(view.saved(),initial,
                    by_id(initial,"block_0000_0006")),
                "La lectura de la tabla acreditó indebidamente el editor pendiente.");}
        const auto old_choice_key=state::response_storage_key(initial,by_id(initial,"block_0000_0001"));
        const auto old_answer_key=state::response_storage_key(initial,by_id(initial,"block_0000_0002"));
        const auto check_evidence=[&](const state::StateData& data){
            require(data.preferences.at("attempt_reserve_seconds_test")==reserve,
                "La revisión automática cambió la reserva de intentos.");
            for(const auto& key:{old_choice_key,old_answer_key})
                require(data.preferences.at("learning_progress").at(key)==baseline.preferences.at("learning_progress").at(key),
                    "La revisión reescribió una respuesta original del alumno.");
        };
        struct Result{std::string page;bool choice,answer;std::string source,input;bool operator==(const Result&)const=default;};
        std::optional<Result> expected;
        for(const bool staged:{false,true}){
            profile.save(baseline);
            if(staged){
                publish(2);
                const auto [target,second]=lookup(profile.load(),saved);
                check_image(second,"revisada");
                require(target.unit=="taller"&&second.pages.size()==2&&second.title=="Inventario de cajas","No se adoptó el traslado o la división.");
                auto before_open=profile.load();
                state::prepare_lesson_state(before_open,second);
                const auto reach=state::page_reachability(before_open,second);
                require(reach.visited.at(0)&&!reach.reached.at(0)&&!reach.reached.at(1),
                    "La página visitada perdió su posición o dio por leído el texto nuevo de la publicación.");
                {View view(profile,second);check_table(view,true);}
                auto restored=profile.load();
                state::save_current_page(restored,second,1);
                profile.save(restored);
                require(state::current_page(profile.load(),second)==1,"No se conservó la página nueva al reabrir.");
                check_evidence(restored);
                const auto projected=state::get_response(restored,second,by_id(second,"block_0000_0001"));
                require(projected&&projected->correct,
                    "El cambio editorial revocó una respuesta compatible.");
            }
            publish(3);
            if(compatible&&!staged){
                Profile fresh(L"nuevo");
                const auto [destination,prerequisite]=lookup(fresh.load(),saved);
                require(destination.lesson=="entrada","El nuevo requisito debe abrirse antes de la lección.");
                View view(fresh,prerequisite);
                require(lesson_page_state(view.view).lesson_id==destination.lesson,
                    "La vista del perfil nuevo abrió otra lección.");
                const auto untouched=view.saved();
                require(!curriculum::catalog_lesson_started(untouched,initial.id)&&
                    !state::get_response(untouched,initial,by_id(initial,"block_0000_0001")),
                    "El perfil nuevo heredó trabajo de otro estudiante.");
            }
            auto ready=profile.load();
            const auto required=lookup(ready,saved).second;
            require(required.id=="entrada","El perfil anterior eludió el requisito publicado.");
            state::save_current_page(ready,required,0);
            ready.preferences["learning_progress"]["lesson_entrada_completed"]=true;
            profile.save(ready);
            const auto [target,third]=lookup(ready,saved);
            check_image(third,"revisada");
            require(target.unit=="taller"&&target.lesson==initial.id&&third.pages.size()==1,"Se perdió el destino después de combinar las páginas.");
            auto unit=saved;unit.lesson.clear();
            require(windows::recover_catalog_location(root,unit).unit=="taller","No se resolvió el sucesor de la unidad retirada.");
            auto course=target;course.unit.clear();course.lesson.clear();
            const auto scope=windows::catalog_scope(root,course);
            require(std::ranges::count(scope.lessons,initial.id)==1&&scope.lessons.size()==2,"La lección trasladada se contó dos veces.");
            for(int reopen=0;reopen<2;++reopen){
                View view(profile,third);check_table(view,true);const auto data=view.saved();
                const auto saved_choice=state::get_response(data,third,by_id(third,"block_0000_0001"));
                const auto saved_answer=state::get_response(data,third,by_id(third,"block_0000_0002"));
                require(saved_choice.has_value()&&saved_answer.has_value(),"Una revisión descartó una respuesta guardada.");
                const auto editor=curriculum::draft_key("programming",third,by_id(third,"block_0000_0006"));
                const auto copy=state::get_draft(data,editor,"");
                Result result{lesson_page_state(view.view).page_id,saved_choice->correct,saved_answer->correct,copy.source,copy.input};
                check_evidence(data);
                require(result.page=="page_split"&&!result.choice&&result.answer==compatible&&editor==original_key&&
                    copy.source==draft.source&&copy.input==draft.input&&copy.selection_start==draft.selection_start&&copy.selection_end==draft.selection_end,"La reapertura cambió trabajo compatible o conservó un acierto inválido.");
                if(expected)require(*expected==result,"Actualizar por etapas y actualizar directamente divergen.");
                else expected=result;
            }
        }
    }
    std::cout<<"PASS catálogo editable: tres publicaciones, perfiles previos y nuevo, requisitos, borradores y dos reaperturas.\n"
        "PASS tabla publicada: dos y tres columnas, orden y encabezados revisados, fuentes de lectura a 1100/480/1100; sin reproducción de audio.\n";
}
