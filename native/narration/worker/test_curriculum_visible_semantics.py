"""Native public field selection and anticipation, without synthesis or windows."""
from copy import deepcopy
from importlib import util
import json
from pathlib import Path
import sys
import unittest

from test_text_semantics import descriptor, field, units
from test_worker import Worker

ROOT = Path(__file__).resolve().parents[3]
CURRICULUM = ROOT / "scripts" / "curriculum"
# stable_state_layout imports sibling validators (including identifier-rename
# and source-format guards) by module name. Make that source directory visible
# when this test is launched independently from a CTest build directory.
if str(CURRICULUM) not in sys.path:
    sys.path.insert(0, str(CURRICULUM))
spec = util.spec_from_file_location("visible_semantic_layout", CURRICULUM / "stable_state_layout.py")
layout = util.module_from_spec(spec)
spec.loader.exec_module(layout)


class CurriculumVisibleSemanticsTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.worker = Worker(missing_resources=True)

    @classmethod
    def tearDownClass(cls):
        cls.worker.close()

    def lesson(self, block, definitions=()):
        raw = dict(id="qa-visible-semantics", title="QA", pages=[dict(blocks=[
            dict(type="paragraph", text="Vecino inalterado."), block])])
        before = layout.prepare_v2(raw, "es", {"es": raw})
        lesson = deepcopy(before)
        if definitions:
            owner = lesson["stateLayout"]["current"][0]["blocks"][1]
            lesson["textSemantics"] = dict(version=1, fields=[field(owner, path, source, value)
                for path, source, value in definitions])
        layout.validate(lesson)
        layout.validate_transition(before, lesson)
        self.assertEqual(before["pages"], lesson["pages"])
        self.assertEqual(before["stateLayout"], lesson["stateLayout"])
        self.assertEqual([layout.state_fingerprint(b) for b in before["pages"][0]["blocks"]],
                         [layout.state_fingerprint(b) for b in lesson["pages"][0]["blocks"]])
        return lesson

    def background(self, lesson, ui="es"):
        snapshot = deepcopy(lesson)
        reply = self.worker.ask("curriculum_plan", lessonJson=json.dumps(lesson), page=0,
                                language="es", voice="ef_dora", uiLanguage=ui, readingContext="cpp")
        self.assertEqual(snapshot, lesson)
        return reply["segments"]

    def foreground(self, source, semantics=None, context="cpp"):
        request = dict(text=source, language="es", voice="ef_dora", mathMode="auto", readingContext=context)
        if semantics is not None:
            request["textSemantics"] = semantics
        return self.worker.ask("plan", **request)["segments"]

    def assert_prepared(self, source, semantics, background, context="cpp"):
        foreground = self.foreground(source, semantics, context)
        keys = {part["key"] for part in background}
        self.assertTrue(foreground, source)
        for part in foreground:
            self.assertIn(part["key"], keys, (source, background))
        raw = source.encode("utf-16-le")
        for part in foreground:
            self.assertEqual(part["text"], raw[2*part["sourceStart"]:2*part["sourceEnd"]].decode("utf-16-le"))
            self.assertEqual(len(part["spokenRanges"]), len(part["displayedRanges"]))

    def test_page_prepares_all_static_feedback_without_student_answer(self):
        block = dict(type="multiple_choice", question="¿Qué valor conserva la variable?",
                     options=["Uno","Dos","Tres"], correctIndex=1,
                     explanation="El valor permanece en dos.",
                     reviewFeedback=["Comprueba el primer valor.", "", "Revisa la tercera opción."])
        lesson = self.lesson(block)
        background = self.background(lesson)
        for source in ("✓ Correcto\n\nEl valor permanece en dos.",
                       "✗ Incorrecto\n\nComprueba el primer valor.",
                       "✗ Incorrecto\n\nRevisa la tercera opción.",
                       "✗ Incorrecto\n\nRevisa tu respuesta e inténtalo de nuevo."):
            self.assert_prepared(source, None, background)

    def test_synthesis_order_is_separate_from_inventory_and_follows_each_puzzle(self):
        lesson = dict(id="qa-synthesis-order", title="Primera página.", pages=[dict(blocks=[
            dict(type="multiple_choice", question="¿Qué objeto brilla?", options=["El aro.", "La pelota."],
                 correctIndex=0, explanation="El aro está dorado.",
                 reviewFeedback=["Busca la pista. Otra pista nueva.", "Otra guía."]),
            dict(type="paragraph", text="Aquí sigue la lección."),
            dict(type="cpp_compiler", question="Compila este intento.",
                 compileCheck=dict(explanation="El programa ya compila.")),
            dict(type="paragraph", text="Otra pista nueva. Final de la prueba.")])])
        plan = self.worker.ask("curriculum_plan", lessonJson=json.dumps(lesson), page=0,
                               language="es", voice="ef_dora", uiLanguage="es", readingContext="cpp")
        segments = plan["segments"]
        batches = plan["synthesisOrder"]
        self.assertEqual(len(batches), 5)
        self.assertEqual(sorted(i for batch in batches for i in batch), list(range(len(segments))))
        keys = [item["key"] for item in segments]
        def positions(text):
            projected = self.foreground(text)
            self.assertTrue(projected)
            return [keys.index(item["key"]) for item in projected]
        success = positions("✓ Correcto\n\nEl aro está dorado.")
        retry = positions("✗ Incorrecto\n\nBusca la pista. Otra pista nueva.")
        other = positions("✗ Incorrecto\n\nOtra guía.")
        next_prose = positions("Aquí sigue la lección.")
        compiler = positions("Compila este intento.")
        verdict = positions("✓ Correcto\n\nEl programa ya compila.")
        # Keep the canonical list and its repetitions in the historical order.
        # The retry's second sentence is ordinary prose in a later block.
        self.assertGreater(retry[0], next_prose[0])
        self.assertEqual(len(retry), 2)
        self.assertEqual(retry[1:], positions("Otra pista nueva."))
        puzzle = batches[1]
        expected = positions("¿Qué objeto brilla?") + positions("El aro.") + positions("La pelota.") + success + retry + other
        self.assertEqual([i for i in puzzle if i in expected], expected)
        self.assertEqual(batches[2], next_prose)
        self.assertEqual(batches[3][:len(compiler)], compiler)
        self.assertEqual(batches[3][-len(verdict):], verdict)
        self.assertEqual(batches[4], positions("Final de la prueba."))

    def test_repeated_guide_is_reachable_after_a_midpage_resume(self):
        blocks = [dict(type="cpp_compiler", question=q) for q in ("Primera pregunta.", "Otra pregunta.")]
        raw = json.dumps(dict(id="shared-verdict", pages=[dict(blocks=blocks)]))
        plan = self.worker.ask("curriculum_plan", lessonJson=raw, page=0, language="es",
                               voice="ef_dora", uiLanguage="es", readingContext="cpp")
        for verdict in ("✓ Correcto", "✗ Incorrecto"):
            segment, = self.foreground(verdict)
            slot = next(i for i, s in enumerate(plan["segments"]) if s["key"] == segment["key"])
            self.assertIn(slot, plan["guideSlots"])
            self.assertIn(slot, plan["synthesisUses"][1])
            self.assertIn(slot, plan["synthesisUses"][2])
            self.assertEqual(sum(batch.count(slot) for batch in plan["synthesisOrder"]), 1)

    def test_authored_case_table_matches_each_visible_header_and_cell_in_order(self):
        fixture = ROOT / "native/presentation/windows/fixtures/authored_case_table.json"
        lesson = json.loads(fixture.read_text(encoding="utf-8"))
        spec = lesson["pages"][0]["blocks"][0]["simulation"]
        annotations = {f["path"]: f["spans"] for f in lesson["textSemantics"]["fields"]}
        block, concluding = lesson["pages"][0]["blocks"]
        expected = [part["key"] for source in (lesson["title"], block["title"], block["description"])
                    for part in self.foreground(source)]
        for r, row in enumerate(spec["rows"]):
            for c, column in enumerate(spec["columns"]):
                prefix = column["header"] + " · "
                spans = list(annotations.get(f"/simulation/columns/{c}/header", []))
                spans.extend(dict(span, start=span["start"]+units(prefix), end=span["end"]+units(prefix))
                             for span in annotations.get(f"/simulation/rows/{r}/cells/{c}", []))
                visible = self.foreground(prefix + row["cells"][c], dict(spans=spans))
                expected.extend(part["key"] for part in visible)
        actual = [part["key"] for part in self.background(lesson)]
        expected.extend(part["key"] for part in self.foreground(concluding["text"]))
        self.assertEqual(actual, expected)

    def test_card_value_is_selected_for_every_native_card_family_and_nested_content(self):
        for kind, group in (("math_multiple_choice_single", "options"), ("math_multiple_choice_multi", "options"),
                            ("math_matching_drag", "targets"), ("math_ordering_drag", "items")):
            for nested in (False, True):
                with self.subTest(kind=kind, nested=nested):
                    card = dict(id="HIDDEN_FALLBACK_ID", value="y")
                    leaf = "/value"
                    if nested:
                        card = dict(id="HIDDEN_FALLBACK_ID", content=[dict(type="rich_answer_option", content=[dict(type="text", formula="y")])])
                        leaf = "/content/0/content/0/formula"
                    response = dict(id="cards", type=kind, **{group: [card]})
                    if kind == "math_matching_drag":
                        response["sources"] = [dict(id="source", label="Origen")]
                    block = dict(type="math_puzzle", schemaVersion=1, prompt="Observa.", responses=[response])
                    explicit = descriptor("y", role="cpp")
                    lesson = self.lesson(block, [(f"/responses/0/{group}/0"+leaf, "y", explicit)])
                    reply = self.background(lesson)
                    self.assert_prepared("y", explicit, reply)
                    self.assertNotIn("FALLBACK", " ".join(part["text"] for part in reply))
                    # No overlay must still anticipate the same visible source,
                    # while keeping its legacy pronunciation policy.
                    self.assert_prepared("y", None, self.background(self.lesson(block)))

    def test_text_representation_uses_first_native_field_with_or_without_config(self):
        for container in ("representations", "tools"):
            for wrapped in (False, True):
                for first in ("latex", "text", "formula", "value"):
                    with self.subTest(container=container, wrapped=wrapped, first=first):
                        names = ["latex", "text", "formula", "value"]
                        values = {name: "y" if name == first else "INVISIBLE_LOWER_PRIORITY" for name in names[names.index(first):]}
                        representation = dict(type="text", config=values) if wrapped else dict(type="text", **values)
                        block = dict(type="math_puzzle", schemaVersion=1, prompt="Observa.", responses=[], **{container:[representation]})
                        path = f"/{container}/0/" + ("config/" if wrapped else "") + first
                        explicit = descriptor("y", role="cpp")
                        reply = self.background(self.lesson(block, [(path, "y", explicit)]))
                        self.assert_prepared("y", explicit, reply)
                        self.assertNotIn("INVISIBLE", " ".join(part["text"] for part in reply))
                        self.assert_prepared("y", None, self.background(self.lesson(block)))
                        if container == "tools":
                            # Native RichEdit representations retain their
                            # public text even if the auxiliary flag is set.
                            representation["interactive"] = True
                            self.assert_prepared("y", explicit,
                                self.background(self.lesson(block, [(path, "y", explicit)])))

    def test_authored_instructions_keep_their_exact_source_and_distinct_owner(self):
        source = "😀 y"
        semantics = descriptor(source, start=units("😀 "), end=units(source))
        for standalone in (False, True):
            with self.subTest(standalone=standalone):
                response = dict(type="math_numeric_input", id="number", instruction=source,
                                validator=dict(type="numeric", expected=1))
                block = dict(response, prompt="Responde.") if standalone else dict(type="math_puzzle", schemaVersion=1,
                    prompt="Responde.", responses=[response])
                path = "/instruction" if standalone else "/responses/0/instruction"
                reply = self.background(self.lesson(block, [(path, source, semantics)]))
                self.assert_prepared(source, semantics, reply)
                self.assert_prepared(source, None, self.background(self.lesson(block)))

    def test_unit_caption_preserves_annotation_through_localized_generated_prefix(self):
        # Bare y is ordinary prose without a descriptor. An authored cpp y
        # names the identifier, so matching this key cannot pass by coincidence.
        source = "y"
        explicit = descriptor(source, role="cpp")
        self.assertNotEqual(self.foreground(source)[0]["key"], self.foreground(source, explicit)[0]["key"])
        for fields in (None, []):
            response = dict(id="number", type="math_numeric_input", unit=source, validator=dict(type="numeric", expected=1))
            if fields is not None:
                response["fields"] = fields
            block = dict(type="math_puzzle", schemaVersion=1, prompt="Responde.", responses=[response])
            lesson = self.lesson(block, [("/responses/0/unit", source, explicit)])
            for ui, prefix in (("es", "Unidad: "), ("en", "Unit: "), ("fr", "Unité : ")):
                with self.subTest(ui=ui, fields=fields):
                    whole = prefix+source
                    semantics = dict(spans=[dict(explicit["spans"][0], start=units(prefix), end=units(whole))])
                    self.assert_prepared(whole, semantics, self.background(lesson, ui))

    def test_current_field_selection_does_not_change_neighbors_or_direct_plans(self):
        block = dict(type="math_puzzle", schemaVersion=1, prompt="Observa.", representations=[dict(type="text", formula="y")], responses=[])
        explicit = descriptor("y", role="cpp")
        lesson = self.lesson(block, [("/representations/0/formula", "y", explicit)])
        before = self.foreground("Vecino inalterado.")
        reply = self.background(lesson)
        self.assert_prepared("Vecino inalterado.", None, reply)
        self.assertEqual(before, self.foreground("Vecino inalterado."))
        self.assertEqual(self.background(lesson), reply)

    def test_simulation_prepares_only_static_authored_fields_not_future_states(self):
        block = json.loads((ROOT / "docs/examples/array_runs_simulation.json").read_text(encoding="utf-8"))
        block["title"] = "Recorrido con identidad propia"
        block["description"] = "y"
        for phase in block["simulation"]["explanations"]:
            block["simulation"]["explanations"][phase] = "ESTADO_FUTURO: {value} {frequency}"
        explicit = descriptor("y", role="cpp")
        for marked in (False, True):
            with self.subTest(marked=marked):
                lesson = self.lesson(block, [("/description", "y", explicit)] if marked else [])
                reply = self.background(lesson)
                self.assert_prepared(block["title"], None, reply)
                self.assert_prepared("y", explicit if marked else None, reply)
                self.assert_prepared("Vecino inalterado.", None, reply)
                self.assertNotIn("ESTADO_FUTURO", " ".join(part["text"] for part in reply))

    def test_finite_execution_trace_prepares_all_native_frames_and_marked_sources(self):
        example = json.loads((ROOT / "docs/examples/for_visual_lesson.json").read_bytes())
        block = next(block for block in example["pages"][0]["blocks"]
                     if block.get("simulation", {}).get("view") == "stepCard")
        step = block["simulation"]["steps"][3]["explanation"]
        explicit = descriptor(step, role="cpp", start=0, end=1)
        for view in ("walkthrough", "fragment", "variables", "stepCard"):
            with self.subTest(view=view):
                block["simulation"]["view"] = view
                current = self.lesson(block, [("/simulation/steps/3/explanation", step, explicit)])
                prepared = self.background(current)
                self.assert_prepared(block["title"], None, prepared)
                self.assert_prepared(step, explicit, prepared, context="auto")
                for index, frame in enumerate(block["simulation"]["steps"]):
                    self.assert_prepared(frame["explanation"], explicit if index == 3 else None, prepared, context="auto")
                # A later frame's audio is prepared without selecting it, but
                # the step card's silent console remains silent.
                if view == "stepCard":
                    self.assertNotIn("0:1:2:3:Fin", " ".join(part["text"] for part in prepared))
                self.assertEqual(prepared, self.background(current))

    def test_math_success_uses_the_exact_visible_heading_in_the_content_language(self):
        raw = json.dumps(dict(id="math-success", pages=[dict(blocks=[dict(type="math_puzzle",
            prompt="Completa.", responses=[], feedback=dict(correct="Buena respuesta.", incorrect="privado"))])]))
        plan = self.worker.ask("curriculum_plan", lessonJson=raw, page=0, language="es",
                               voice="ef_dora", uiLanguage="fr", contentLanguage="es")
        for item in self.foreground("✓ Correcto\nBuena respuesta.", context="auto"):
            slot = next(i for i, entry in enumerate(plan["segments"]) if entry["key"] == item["key"])
            self.assertIn(slot, plan["guideSlots"])
            self.assertIn(slot, plan["synthesisUses"][1])
        self.assertNotIn("privado", json.dumps(plan))

    def test_visits_step_uses_keep_repeated_variables_in_each_frame(self):
        path = (ROOT / "app/src/main/assets/content/es/programming/cpp_fundamentals"
                / "edition_es_1__colecciones_y_recorridos/lesson_un_vector_para_una_coleccion.json")
        raw = path.read_text(encoding="utf-8-sig")
        lesson = json.loads(raw)
        index, card = next((i, b) for i, b in enumerate(lesson["pages"][4]["blocks"])
                           if b.get("id") == "u5l1_visitas_dos_salas")
        plan = self.worker.ask("curriculum_plan", lessonJson=raw, page=4,
                               language="es", voice="ef_dora", uiLanguage="es", readingContext="cpp")
        frames = plan["stepUses"][index + 1]
        steps = card["simulation"]["steps"]
        self.assertEqual(len(steps), 16)
        self.assertEqual(len(frames), len(steps))
        slots = plan["synthesisUses"][index + 1]
        background = plan["synthesisOrder"][index + 1]
        keys = [part["key"] for part in plan["segments"]]
        self.assertEqual(sorted(i for batch in plan["synthesisOrder"] for i in batch), list(range(len(keys))))
        self.assertEqual([keys[i] for i in background[:1]], [self.foreground(card["description"])[0]["key"]])
        self.assertLess(background.index(keys.index(self.foreground(card["title"])[0]["key"])),
                        background.index(frames[0][0]))
        self.assertTrue(set(frames[3]) & set(frames[4]))
        self.assertEqual(list(dict.fromkeys(i for frame in frames for i in frame)),
                         [i for i in slots if any(i in frame for frame in frames)])
        for frame, step in zip(frames, steps):
            self.assertTrue(set(frame) <= set(slots))
            self.assertTrue(set(frame) <= set(plan["guideSlots"]))
            expected = [part["key"] for part in self.foreground(step["explanation"])]
            self.assertEqual([keys[i] for i in frame[-len(expected):]], expected)

    def test_actual_recharge_page_anticipates_every_step_card_source(self):
        path = (ROOT / "app/src/main/assets/content/es/programming/cpp_fundamentals"
                / "edition_es_1__repeticion_y_terminacion/lesson_construir_un_proceso_de_recarga.json")
        raw = path.read_text(encoding="utf-8-sig")
        lesson = json.loads(raw)
        page_index = next(i for i, page in enumerate(lesson["pages"])
                          if any(b.get("id") == "aporte_final_de_la_recarga" for b in page["blocks"]))
        block_index, block = next((i, b) for i, b in enumerate(lesson["pages"][page_index]["blocks"])
                                  if b.get("id") == "aporte_final_de_la_recarga")
        owner = lesson["stateLayout"]["current"][page_index]["blocks"][block_index]
        fields = {field["path"]: {"spans": field["spans"]}
                  for field in lesson.get("textSemantics", {}).get("fields", []) if field["block"] == owner}
        reply = self.worker.ask("curriculum_plan", lessonJson=raw, page=page_index,
                                language="es", voice="ef_dora", uiLanguage="es", readingContext="cpp")
        keys = {part["key"] for part in reply["segments"]}
        checked = set()
        def assert_region(source, semantics=None, mode="auto"):
            fingerprint = (source, json.dumps(semantics, sort_keys=True), mode)
            if fingerprint in checked:
                return
            checked.add(fingerprint)
            request = dict(text=source, language="es", voice="ef_dora", mathMode=mode, readingContext="auto")
            if semantics is not None:
                request["textSemantics"] = semantics
            actual = self.worker.ask("plan", **request)["segments"]
            self.assertTrue(actual, source)
            for item in actual:
                self.assertIn(item["key"], keys, (source, item["preparedText"]))
        steps = block["simulation"]["steps"]
        self.assertGreater(len(steps), 1)
        for index, step in enumerate(steps):
            assert_region(step["explanation"], fields.get(f"/simulation/steps/{index}/explanation"))
            if step.get("condition"):
                condition = step["condition"]
                assert_region(condition["expression"] + " → " + str(condition["result"]).lower())
            for variable in step.get("variables", []):
                name, before, after = variable["name"], variable.get("before"), variable.get("after")
                if after is None:
                    assert_region(name + "\nFuera de alcance", {"spans": []}, "text")
                    continue
                shown = after or "“”"
                prefix = name + "\n"
                transition = "\n" + (before or "“”") + " → " + shown if before is not None and before != after else ""
                source = prefix + shown + transition
                semantic = descriptor(source, role="data", reading="technical",
                                      start=units(prefix), end=units(prefix + shown))
                assert_region(source, semantic, "text")
        self.assertGreater(len(checked), 1)
        again = self.worker.ask("curriculum_plan", lessonJson=raw, page=page_index,
                                language="es", voice="ef_dora", uiLanguage="es", readingContext="cpp")
        self.assertEqual(reply["revision"], again["revision"])
        self.assertEqual(reply["segments"], again["segments"])

    def test_flowchart_reads_each_branch_at_its_source(self):
        block = json.loads((ROOT / "docs/examples/for_flow_diagram.json").read_bytes())
        # Edge order across distinct sources must not move a path to another node.
        block["links"].reverse()
        sources = [block["title"]]
        for node in block["nodes"]:
            sources.extend((node["label"], node["value"]))
            sources.extend(edge["label"] for edge in block["links"] if edge["from"] == node["id"])
        expected = [part["key"] for source in ("QA", "Vecino inalterado.") for part in self.foreground(source)]
        for source in sources:
            parts = self.worker.ask("plan", text=source, language="es", voice="ef_dora",
                                    mathMode="text", readingContext="auto", textSemantics={"spans":[]})["segments"]
            expected.extend(part["key"] for part in parts)
        self.assertEqual(expected, [part["key"] for part in self.background(self.lesson(block))])

    def test_concept_diagram_prepares_exact_native_fields_in_authored_order(self):
        block = json.loads((ROOT / "docs/examples/concept_diagram_memory_console.json").read_text(encoding="utf-8"))
        block["nodes"][0]["label"] = "y"
        block["links"][0]["label"] = "Mostrar"
        block["nodes"][1]["value"] = "8\n`Listo`"
        block["nodes"][1]["caption"] = "Salida conservada"
        empty = {"spans": []}
        definitions = [("/nodes/0/label", "y", descriptor("y")),
                       ("/nodes/0/value", "8", descriptor("8", role="output")),
                       ("/links/0/label", "Mostrar", descriptor("Mostrar", role="prose"))]
        for marked in (False, True):
            with self.subTest(marked=marked):
                lesson = self.lesson(block, definitions if marked else [])
                reply = self.background(lesson)
                expected = [part["key"] for source in ("QA", "Vecino inalterado.")
                            for part in self.foreground(source)]
                by_path = {path: value for path, _, value in definitions} if marked else {}
                fields = [("/title", block["title"]),
                          ("/nodes/0/label", "y"), ("/nodes/0/value", "8"),
                          ("/nodes/0/caption", block["nodes"][0]["caption"]),
                          ("/links/0/label", "Mostrar"),
                          ("/nodes/1/label", block["nodes"][1]["label"]),
                          ("/nodes/1/value", block["nodes"][1]["value"]),
                          ("/nodes/1/caption", "Salida conservada")]
                for path, source in fields:
                    # Native concept fields always carry explicit semantics,
                    # including the empty descriptor for unmarked prose.
                    parts = self.worker.ask("plan", text=source, language="es",
                        voice="ef_dora", mathMode="text", readingContext="auto",
                        textSemantics=by_path.get(path, empty))["segments"]
                    self.assertTrue(parts, path)
                    expected.extend(part["key"] for part in parts)
                self.assertEqual(expected, [part["key"] for part in reply])
        # The worker validates its own public inventory, even for callers
        # that bypass the Python authoring validator.
        good = self.lesson(block, definitions)
        owner = good["stateLayout"]["current"][0]["blocks"][1]
        for path, source in (("/nodes/0/id", block["nodes"][0]["id"]),
                             ("/nodes/0/kind", block["nodes"][0]["kind"]),
                             ("/links/0/from", block["links"][0]["from"]),
                             ("/links/0/to", block["links"][0]["to"])):
            bad = deepcopy(good)
            bad["textSemantics"]["fields"].append(field(owner, path, source, empty))
            with self.subTest(path=path), self.assertRaisesRegex(AssertionError, "supported public field"):
                self.background(bad)


if __name__ == "__main__":
    unittest.main()
