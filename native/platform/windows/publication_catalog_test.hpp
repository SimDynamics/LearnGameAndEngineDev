// Included in the hosted course-edition executable, using its isolated profile,
// actual Win32 lesson view, state store and file helpers.
void publication_catalog_test(const fs::path& versions){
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
        const auto& image=by_id(lesson,"block_0000_0006").image;
        const auto path="images/cajas/"+std::string(edition)+"/capacidad.png";
        require(image&&image->src==path&&fs::is_regular_file(root/path),
            "La lección no abrió el recurso gráfico de la publicación correspondiente.");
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
        const auto original_key=curriculum::draft_key("programming",initial,by_id(initial,"block_0000_0003"));
        state::Draft draft;draft.source="int main(){return 13;}";draft.input="13\n";draft.selection_start=3;draft.selection_end=8;
        draft.indentation_json=state::make_indentation_metadata(draft.source,{});
        state::put_draft(baseline,original_key,draft);
        state::save_current_page(baseline,initial,0);
        baseline.preferences["qa_attempts"]["untouched"]=std::int64_t{4};
        struct Result{std::string page;bool choice,answer;std::string source,input;bool operator==(const Result&)const=default;};
        std::optional<Result> expected;
        for(const bool staged:{false,true}){
            profile.save(baseline);
            if(staged){
                publish(2);
                const auto [target,second]=lookup(profile.load(),saved);
                check_image(second,"revisada");
                require(target.unit=="taller"&&second.pages.size()==2&&second.title=="Inventario de cajas","No se adoptó el traslado o la división.");
                {View view(profile,second);}
                auto restored=profile.load();
                state::save_current_page(restored,second,1);
                profile.save(restored);
                require(state::current_page(profile.load(),second)==1,"No se conservó la página nueva al reabrir.");
                require(state::get_response(restored,second,by_id(second,"block_0000_0001"))->correct,
                    "El cambio editorial revocó una respuesta compatible.");
            }
            publish(3);
            const auto fresh=windows::authored_lesson_destination(root,saved,{});
            require(fresh&&fresh->lesson=="entrada","El nuevo requisito debe abrirse antes de la lección.");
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
                View view(profile,third);const auto data=view.saved();
                const auto saved_choice=state::get_response(data,third,by_id(third,"block_0000_0001"));
                const auto saved_answer=state::get_response(data,third,by_id(third,"block_0000_0002"));
                require(saved_choice.has_value()&&saved_answer.has_value(),"Una revisión descartó una respuesta guardada.");
                const auto editor=curriculum::draft_key("programming",third,by_id(third,"block_0000_0003"));
                const auto copy=state::get_draft(data,editor,"");
                Result result{lesson_page_state(view.view).page_id,saved_choice->correct,saved_answer->correct,copy.source,copy.input};
                require(result.page=="page_split"&&!result.choice&&result.answer==compatible&&editor==original_key&&
                    copy.source==draft.source&&copy.input==draft.input&&copy.selection_end==draft.selection_end&&
                    state::integer_value(data,"qa_attempts","untouched")==4,"La reapertura cambió trabajo compatible o conservó un acierto inválido.");
                if(expected)require(*expected==result,"Actualizar por etapas y actualizar directamente divergen.");
                else expected=result;
            }
        }
    }
    std::cout<<"PASS catálogo editable: tres publicaciones, perfiles previos y nuevo, requisitos, borradores y dos reaperturas.\n";
}
