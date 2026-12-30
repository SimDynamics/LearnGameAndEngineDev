"""Contract, publication and author preview tests. No compiler or curriculum mutation."""
import json
from copy import deepcopy
import os
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import procedure
import stable_state_layout as state


FIRST, SECOND = "block_0000_0000", "block_0001_0000"


def source():
    editor = {"type": "cpp_compiler", "initialCode": "int main() {}\n",
              "outputCheck": {"cases": [{"standardInput": "", "outputs": ["8"]}]}}
    return {"id": "prueba__edition_es_1__taller__facturas", "title": "Prueba",
            "courseEdition": {"version": 1, "courseId": "prueba", "locale": "es", "id": "curso", "generation": 1},
            "compilerPuzzlesRequired": True,
            "pages": [{"blocks": [editor]}, {"blocks": [deepcopy(editor)]}]}


def project():
    lesson = source()
    editor = lesson["pages"][0]["blocks"][0]
    editor.pop("initialCode")
    editor["projectFiles"] = [
        dict(path="cálculo/api.h", initialCode="namespace ventas{int importe(int,int);}"),
        dict(path="tasas.hpp", initialCode="namespace tasas{int importe(int);}"),
        dict(path="totales.cpp", initialCode=""),
        dict(path="inactivo.cpp", initialCode="#error"),
        dict(path="cliente.cc", initialCode="int main(){}")]
    editor["sourceFiles"] = ["cliente.cc", "totales.cpp"]
    return lesson


def plan():
    ordinary = {"standardInput": "", "outputs": ["8"], "mainWrites": "8", "calls": [
        {"function": "ventas::importe", "caller": "main", "arguments": [2, 3], "returns": 8},
        {"function": "tasas::importe", "caller": "ventas::importe", "arguments": [2], "returns": 6}]}
    change = deepcopy(ordinary)
    change["calls"][1]["replace"] = 9
    change["calls"][0]["returns"] = 11
    change.update(outputs=["11"], mainWrites="11")
    return {"kind": "procedure", "revision": 1, "id": "precio", "preserve": "none",
            "functions": [
                {"name": "ventas::importe", "returnType": "int", "parameters": ["intValue", "intValue"]},
                {"name": "tasas::importe", "returnType": "int", "parameters": ["intValue"]}],
            "cases": [ordinary, change,
                      {"standardInput": "-1", "calls": [], "outputs": [""], "mainWrites": ""}]}


def routes(*origins):
    calls = [dict(caller="main", function="validar", arguments=[1, 6, 6], returns=1),
             dict(caller="main", function="medir", arguments=[6], returns=8)]
    return dict(kind="procedure", id="origen", revision=1, catalogVersion=6, preserve="none",
                functions=[dict(name="validar", parameters=["boolValue", "intValue", "intRef"], returnType="bool"),
                           dict(name="medir", parameters=["constIntRef"], returnType="int")],
                cases=[dict(standardInput="", outputs=["8"], calls=calls),
                       dict(standardInput="-1", outputs=[""], calls=[])],
                argumentOrigins=[dict(caller="main", function="validar", argument=i, **extra)
                                 for i, extra in origins])


def recursive():
    return {"kind": "procedure", "revision": 1, "id": "reduccion", "preserve": "slots",
            "functions": [{"name": "tasas::importe", "returnType": "int", "parameters": ["intValue"]}],
            "relations": [{"function": "tasas::importe", "rows": [
                {"arguments": [2], "returns": 6, "children": [[1], [0]], "delta": 3, "responseDelta": 6},
                {"arguments": [1], "returns": 3, "children": [[0]]}, {"arguments": [0], "returns": 0}]}]}


def measured():
    names = ["carga::variacion", "descarga::variacion"]
    calls = [dict(caller="main", function="sensor::comprobar", arguments=[[], 1, [4, 4]], returns=1)]
    for _ in range(2):
        calls.extend(dict(caller="main", function=n, arguments=[4], returns=d)
                     for n, d in zip(names, (4, -4)))
    ordinary = dict(standardInput="", outputs=["8|-8"], calls=calls, ordered=False)
    change = deepcopy(ordinary)
    change["calls"][1]["replace"] = -4
    change["outputs"] = ["0|-8"]
    return dict(kind="procedure", id="energia", catalogVersion=3, revision=1, preserve="none",
                functions=[dict(name="sensor::comprobar", returnType="bool", matchBySignature=True,
                                parameters=["constIntVectorRef", "intValue", "constIntVectorRef"],
                                preserveVectors=[0, 2]),
                           *(dict(name=n, parameters=["intValue"], returnType="int", localUsing=True) for n in names)],
                callForms=[dict(caller="main", functions=names, short=1, qualified=1)],
                localTotals=[dict(function=n, outputField=i) for i, n in enumerate(names)],
                cases=[ordinary, change, dict(standardInput="-1", calls=[], outputs=["sin datos"])])


class ProcedureTest(unittest.TestCase):
    def test_catalog_template_roundtrip_preserves_hybrid_contracts(self):
        path = Path(__file__).resolve().with_name("procedure_examples") / "hybrid"
        lesson = state.load(path / "after.json")
        mapping = state.load(path / "map.json")
        self.assertEqual(lesson, procedure.configure(lesson, mapping))
        raw = {k: v for k, v in lesson.items()
               if k not in ("stateLayout", "compilerInputChecks", "compilerProcedureRequirements")}
        updated = procedure.configure(raw, mapping, new=True)
        self.assertEqual(lesson, updated)
        self.assertNotIn("$templates", json.dumps(updated))
        for detail in ("outputField 1", "estado × 3 +2", "terms", "turns", "solo resultado"):
            self.assertIn(detail, procedure.preview(updated))
        self.assertIn("v2 · execution · accumulation", procedure.catalog.describe())

    def test_catalog_version_and_per_obligation_coverage(self):
        original = plan()
        self.assertEqual(procedure.obligations(original),
                         procedure.obligations(dict(original, catalogVersion=1)))
        spec = dict(original, catalogVersion=2)
        event = spec["cases"][0]["calls"][0]
        effect = dict(source="accumulation", target="return", sequences=[[1, 3]], grouping="terms",
                      scale=2, offset=0)
        event["effects"] = [effect]
        features = procedure.obligations(spec)
        self.assertIn("procedure:precio:accumulation", features)
        for change in (dict(grouping="turns"), dict(scale=1, offset=4), dict(responseDelta=2)):
            event["effects"] = [dict(effect, **change)]
            self.assertNotEqual(features, procedure.obligations(spec))
        for version in (0, 1, procedure.catalog.VERSION + 1, "2", True):
            with self.subTest(version=version), self.assertRaisesRegex(ValueError, "catalogVersion"):
                procedure.features(dict(spec, catalogVersion=version))
        for change in (dict(minHits=1), dict(occurrence="first"), dict(grouping="unspecified"),
                       dict(scale=0), dict(scale=True), dict(offset="2"), dict(source="contributions"),
                       dict(source="loopUpdate"), dict(sequences=[]), dict(target=1)):
            event["effects"] = [dict(effect, **change)]
            with self.subTest(change=change), self.assertRaisesRegex(ValueError, r"cases\[0\] · calls\[0\]"):
                procedure.features(spec)
        event["effects"] = [dict(effect, anyOf="method"), dict(source="iteration", target="return", anyOf="method")]
        self.assertIn("anyOf", procedure.features(spec))
        event["effects"][1]["source"] = "requiresExceptionType"
        with self.assertRaises(ValueError) as context:
            procedure.configure(source(), {FIRST: spec, SECOND: "outputOnly"}, new=True)
        for needed in (FIRST, "effects[1]", "sin evidencia", "requiresExceptionType", "--catalog"):
            self.assertIn(needed, str(context.exception))

    def test_numeric_output_field_requires_control_and_changes_coverage(self):
        item = dict(arguments=[5], returns=15, outputField=1, scale=-2, offset=4)
        fn = dict(name="calcular", parameters=["intValue"], returnType="int", constexpr=True)
        spec = dict(plan(), catalogVersion=2, functions=[fn], cases=[
            dict(standardInput="", calls=[], outputs=["15|-026", "0 -26"])])
        fn["constantCalls"] = [item]
        features = procedure.obligations(spec)
        self.assertIn("procedure:precio:outputField", features)
        for change in (dict(outputField=0, scale=1, offset=0), dict(scale=-1, offset=-11)):
            fn["constantCalls"] = [dict(item, **change)]
            self.assertNotEqual(features, procedure.obligations(spec))
        fn["constantCalls"] = [item]
        inconsistent = dict(spec, cases=[*spec["cases"], dict(standardInput="4", calls=[], outputs=["26"])])
        with self.assertRaisesRegex(ValueError, r"cases\[1\] .*outputField 1"):
            procedure.features(inconsistent)
        fn["constantCalls"].append(dict(arguments=[0], returns=0, outputField=0))
        disjoint = dict(spec, cases=[dict(standardInput="", calls=[], outputs=["0|26", "15|-26"])])
        with self.assertRaisesRegex(ValueError, "todos los campos"):
            procedure.features(disjoint)
        self.assertIn("outputField", procedure.features(spec))
        for change in (dict(outputField=2), dict(outputField=True), dict(outputField=-1),
                       dict(outputField=2048), dict(offset=1), dict(scale=0), dict(scale=1_000_000, returns=7000)):
            fn["constantCalls"] = [dict(item, **change)]
            with self.subTest(change=change), self.assertRaises(ValueError):
                procedure.features(spec)
        fn["constantCalls"] = [dict(arguments=[5], returns=15, scale=2)]
        with self.assertRaisesRegex(ValueError, "outputField"):
            procedure.features(spec)
        fn["assertions"] = [item]
        with self.assertRaisesRegex(ValueError, "assertions"):
            procedure.features(spec)

    def test_observations_are_independent_and_versioned(self):
        for mask in range(8):
            spec = measured()
            active = set()
            for i, key in enumerate(("callForms", "localTotals", "preserveVectors")):
                if mask & (1 << i):
                    active.add(key)
                else:
                    (spec["functions"][0] if i == 2 else spec).pop(key)
            with self.subTest(active=active):
                names = procedure.features(spec)
                self.assertEqual(active, names & {"callForms", "localTotals", "preserveVectors"})
                self.assertTrue(all("analyzer" in procedure.catalog.CAPABILITIES[k].traits for k in active))
                for version in (1, 2):
                    if active:
                        with self.assertRaisesRegex(ValueError, "catalogVersion 3"):
                            procedure.features(dict(spec, catalogVersion=version))
                    else:
                        self.assertEqual(names, procedure.features(dict(spec, catalogVersion=version)))

    def test_roles_and_repeated_obligations_survive_publication(self):
        spec = measured()
        doc = procedure.configure(source(), {FIRST: spec, SECOND: "outputOnly"}, new=True)
        self.assertEqual(doc, procedure.configure(doc, {FIRST: spec}))
        for detail in ("preserveVectors · índices [0, 2]", "short 1 · qualified 1", "localTotals · main"):
            self.assertIn(detail, procedure.preview(doc))
        with patch.object(procedure.catalog, "analyzer_available", return_value=False):
            with self.assertRaisesRegex(ValueError, FIRST + " · energia · callForms, localTotals, preserveVectors"):
                procedure.preflight(doc)
        for change in (
                lambda r: r["callForms"][0].update(short=0, qualified=2),
                lambda r: r["localTotals"].pop(),
                lambda r: r["functions"][0]["preserveVectors"].pop(),
                lambda r: r["cases"].pop(1)):
            broken = deepcopy(doc)
            check = broken["compilerInputChecks"][0]["referenceChecks"][0]
            change(check)
            self.assertNotEqual(procedure.obligations(spec), procedure.obligations(check))
            with self.assertRaises(state.LayoutError):
                state._validate_compiler_input_checks(broken)

    def test_call_forms_require_complete_groups_in_the_same_execution(self):
        nested = dict(plan(), catalogVersion=3, callForms=[
            dict(caller="ventas::importe", functions=["tasas::importe"], short=0, qualified=1),
            dict(caller="main", functions=["ventas::importe"], short=1, qualified=0)])
        self.assertIn("callForms", procedure.features(nested))
        group = measured()["callForms"][0]
        for updated in ([], [group] * 65, [group, dict(group, functions=group["functions"][::-1])],
                        *([dict(group, **kwargs)] for kwargs in (
                            dict(short=False), dict(short=-1, qualified=3), dict(qualified=2),
                            dict(short=0), dict(caller="desconocida"), dict(caller=group["functions"][0]),
                            dict(functions=["otra"]), dict(functions=[group["functions"][0]] * 2),
                            dict(functions=[]), dict(shortNames=1)))):
            with self.subTest(groups=len(updated)), self.assertRaisesRegex(ValueError, "callForms"):
                procedure.features(dict(measured(), callForms=updated))
        spec = measured()
        spec["cases"][2]["calls"].append(spec["cases"][0]["calls"][1])
        with self.assertRaisesRegex(ValueError, r"cases\[2\] · callForms\[0\]"):
            procedure.features(spec)

    def test_preservation_requires_observed_vector_positions(self):
        for indices in ([], [1], [True], [-1], [3], [2, 2], "0", [0, 1, 2, 3, 4]):
            spec = measured()
            spec["functions"][0]["preserveVectors"] = indices
            with self.subTest(indices=indices), self.assertRaisesRegex(ValueError, "preserveVectors"):
                procedure.features(spec)
        spec = measured()
        for case in spec["cases"][:2]:
            case["calls"].pop(0)
        with self.assertRaisesRegex(ValueError, "sensor::comprobar.preserveVectors"):
            procedure.features(spec)

    def test_totals_require_printed_sums_of_effective_returns(self):
        total = measured()["localTotals"][0]
        for updated in ([], [total, total], [total] * 65, [dict(total, function="sensor::comprobar")],
                        [dict(total, function="otra")], [dict(total, scale=1)],
                        *([dict(total, outputField=i)] for i in (-1, True, 1, 2048))):
            with self.subTest(totals=len(updated)), self.assertRaisesRegex(ValueError, "localTotals"):
                procedure.features(dict(measured(), localTotals=updated))
        spec = measured()
        spec["cases"][1]["outputs"] = ["9|-8", "0|8"]
        with self.assertRaisesRegex(ValueError, r"cases\[1\] · localTotals.*todos los campos"):
            procedure.features(spec)
        spec = measured()
        spec["cases"][0]["calls"][3].pop("returns")
        with self.assertRaisesRegex(ValueError, r"calls\[3\] · localTotals.*returns"):
            procedure.features(spec)
        nested = dict(plan(), catalogVersion=3, localTotals=[dict(function="tasas::importe", outputField=0)])
        with self.assertRaisesRegex(ValueError, "localTotals.*desde main"):
            procedure.features(nested)

    def test_function_cases_without_main_or_analyzer(self):
        fn = dict(name="sensor::leer", parameters=["constIntVectorRef", "intValue", "boolValue", "constIntRef"],
                  returnType="int", matchBySignature=True, functionCases=[
                      dict(arguments=[[], 0, 1, -1], returns=-1),
                      dict(arguments=[[4, 4], 0, 1, -1], returns=7)])
        spec = dict(kind="procedure", catalogVersion=4, id="carga", revision=1, preserve="none", functions=[fn])
        lesson = procedure.configure(source(), {FIRST: spec, SECOND: "outputOnly"}, new=True)
        self.assertEqual({"matchBySignature", "functionCases"}, procedure.features(spec))
        self.assertIn("functionCases · ensayos aislados 2", procedure.preview(lesson))
        with patch.object(procedure.catalog, "analyzer_available", return_value=False):
            procedure.preflight(lesson)
        for version in (1, 2, 3):
            with self.assertRaisesRegex(ValueError, "catalogVersion 4"):
                procedure.features(dict(spec, catalogVersion=version))
        fn.update(parameters=[], returnType="bool", functionCases=[dict(arguments=[], returns=0)])
        self.assertIn("functionCases", procedure.features(spec))

    def test_preservation_can_use_its_own_isolated_arguments(self):
        fn = dict(name="sensor::comparar", parameters=["constIntVectorRef", "constIntVectorRef"],
                  returnType="bool", preserveVectors=[0, 1], functionCases=[
                      dict(arguments=[[], []], returns=1), dict(arguments=[[3, 3], [3]], returns=0)])
        spec = dict(kind="procedure", catalogVersion=4, id="par", revision=1, preserve="none", functions=[fn])
        self.assertEqual(procedure.features(spec), {"functionCases", "preserveVectors"})
        lesson = procedure.configure(source(), {FIRST: spec, SECOND: "outputOnly"}, new=True)
        self.assertEqual(lesson, procedure.configure(lesson, {FIRST: spec}))
        with patch.object(procedure.catalog, "analyzer_available", return_value=False):
            with self.assertRaisesRegex(ValueError, FIRST + " · par · preserveVectors"):
                procedure.preflight(lesson)
        with self.assertRaisesRegex(ValueError, "catalogVersion 4"):
            procedure.features(dict(spec, catalogVersion=3))
        with self.assertRaisesRegex(ValueError, "functionCases"):
            procedure.features(dict(spec, functions=[dict(fn, functionCases=[])]))
        other = dict(fn, name="otra")
        del other["preserveVectors"]
        spec["functions"].append(other)
        del fn["functionCases"]
        with self.assertRaisesRegex(ValueError, "sensor::comparar.preserveVectors"):
            procedure.features(spec)

    def test_isolated_arguments_and_results_must_be_supported(self):
        good = dict(arguments=[[3, 3]], returns=1)
        fn = dict(name="comprobar", parameters=["constIntVectorRef"], returnType="bool", functionCases=[good])
        spec = dict(kind="procedure", catalogVersion=4, id="comprobar", revision=1, preserve="none")
        for change in (dict(parameters=["intRef"]), dict(returnType="string"), dict(returnType="void"),
                       dict(functionCases=[]), dict(functionCases=[good, dict(good, returns=0)]),
                       dict(functionCases=[dict(arguments=[[k]], returns=1) for k in range(65)]),
                       *(dict(functionCases=[dict(good, **invalid)]) for invalid in (
                           dict(returns=True), dict(returns=-1), dict(returns=2), dict(arguments=[]),
                           dict(arguments=[3]), dict(arguments=[[1, True]]), dict(arguments=[[1_000_001]]),
                           dict(arguments=[[1] * 257]), dict(after=[[3, 3]]), dict(replace=0)))):
            with self.subTest(change=change), self.assertRaisesRegex(ValueError, "functionCases"):
                procedure.features(dict(spec, functions=[dict(fn, **change)]))
        fn.update(parameters=["boolValue"], functionCases=[dict(arguments=[2], returns=1)])
        with self.assertRaisesRegex(ValueError, "functionCases"):
            procedure.features(dict(spec, functions=[fn]))

    def test_isolated_returns_must_agree_with_existing_evidence(self):
        spec = dict(recursive(), catalogVersion=4)
        fn = spec["functions"][0]
        fn["functionCases"] = [dict(arguments=[2], returns=6)]
        self.assertIn("functionCases", procedure.features(spec))
        for wrong in (dict(arguments=[3], returns=6), dict(arguments=[2], returns=5)):
            fn["functionCases"] = [wrong]
            with self.assertRaisesRegex(ValueError, "relations"):
                procedure.features(spec)
        spec = dict(plan(), catalogVersion=4)
        fn, sub = spec["functions"]
        fn["functionCases"] = [dict(arguments=[2, 3], returns=8)]
        sub.update(constexpr=True, functionCases=[dict(arguments=[2], returns=6)])
        # Replacing the nested result alters its caller's return only in the contrast.
        self.assertIn("functionCases", procedure.features(spec))
        for key in ("constantCalls", "assertions"):
            sub[key] = [dict(arguments=[2], returns=7)]
            with self.assertRaisesRegex(ValueError, key):
                procedure.features(spec)
            del sub[key]
        sub["functionCases"][0]["returns"] = 9
        with self.assertRaisesRegex(ValueError, r"cases\[0\].*functionCases"):
            procedure.features(spec)

    def test_distinct_groups_require_joint_cases_for_every_pair(self):
        names = ["medir", "pesar", "contar"]
        def pair(i, j):
            values = [0, 0, 0]
            values[i] = values[j] = 1
            return dict(standardInput=f"{i} {j}", outputs=["|".join(map(str, values))],
                        calls=[dict(caller="main", function=names[k], arguments=[], returns=1) for k in (i, j)])
        spec = dict(kind="procedure", catalogVersion=4, id="grupo", revision=1, preserve="none",
                    functions=[dict(name=n, parameters=[], returnType="int") for n in names],
                    cases=[pair(0, 1), pair(1, 2), pair(0, 2)],
                    localTotals=[dict(function=n, outputField=i, distinctGroup="datos") for i,n in enumerate(names)])
        self.assertIn("distinctGroup", procedure.features(spec))
        with self.assertRaisesRegex(ValueError, "catalogVersion 4"):
            procedure.features(dict(spec, catalogVersion=3))
        with self.assertRaisesRegex(ValueError, "distinctGroup.*caso"):
            procedure.features(dict(spec, cases=spec["cases"][:2]))
        totals = spec["localTotals"]
        for bad in (None, "", 5, True, "__grupo", "dos grupos", "otro"):
            with self.subTest(group=bad), self.assertRaisesRegex(ValueError, "distinctGroup"):
                procedure.features(dict(spec, localTotals=[dict(totals[0], distinctGroup=bad), *totals[1:]]))
        with self.assertRaisesRegex(ValueError, "distinctGroup.*repite"):
            procedure.features(dict(spec, localTotals=[*totals, dict(totals[0], outputField=3)]))

    def test_version_four_coverage_and_v3_transition(self):
        previous = procedure.configure(source(), {FIRST: measured(), SECOND: "outputOnly"}, new=True)
        spec = dict(measured(), catalogVersion=4, revision=2)
        for total in spec["localTotals"]:
            total["distinctGroup"] = "mediciones"
        spec["functions"][0]["functionCases"] = [
            dict(arguments=[[], 1, [4, 4]], returns=1), dict(arguments=[[0], 1, []], returns=0)]
        current = procedure.configure(previous, {FIRST: spec})
        self.assertEqual(current["pages"], previous["pages"])
        self.assertIn("distinctGroup mediciones", procedure.preview(current))
        for mutation in (lambda r: r["functions"][0]["functionCases"].pop(),
                         lambda r: r["functions"][0]["functionCases"][1].update(returns=1),
                         lambda r: r["functions"][0]["functionCases"][1].update(arguments=[[], 1, [0]]),
                         lambda r: [t.update(distinctGroup="otro") for t in r["localTotals"]]):
            broken = deepcopy(current)
            role = broken["compilerInputChecks"][0]["referenceChecks"][0]
            mutation(role)
            self.assertNotEqual(procedure.obligations(spec), procedure.obligations(role))
            with self.assertRaises(state.LayoutError):
                state._validate_compiler_input_checks(broken)

    def test_expansion_is_bounded_typed_and_lexically_scoped(self):
        expand = procedure.catalog.expand
        table = [{"$each": "row", "in": [{"id": 3}, {"id": 7}], "emit": {
            "$use": "fila", "with": {"x": {"$ref": "row.id"}}}}]
        templates = {"fila": {"a": {"$ref": "x"}, "b": {"$text": ["#", {"$ref": "x"}]}}}
        self.assertEqual([{"a": 3, "b": "#3"}, {"a": 7, "b": "#7"}], expand(table, templates))
        self.assertEqual([2, 1, 0, -1], expand({"$range": [2, -1]}, {}))
        templates["cycle"] = {"$use": "cycle", "with": {}}
        for payload in ({"$range": [0, 256]}, {"$range": [1, 5, 0]}, {"$range": [1, 4, 2]},
                        {"$range": [0, True]}, {"$use": "cycle", "with": {}}, {"$ref": "missing"},
                        {"$ref": "x", "ignored": 1}, {"$eval": "bad"}, {"$text": [None]}):
            with self.subTest(payload=payload), self.assertRaises(ValueError):
                expand(payload, templates)

    def test_preflight_is_local_and_limited_to_active_obligations(self):
        path = Path(__file__).resolve().with_name("procedure_examples")
        with patch.object(procedure.catalog, "ANALYZER", path / "missing.dll"):
            procedure.preflight(state.load(path / "turns" / "after.json"))
            lesson = state.load(path / "hybrid" / "after.json")
            self.assertEqual(lesson, procedure.configure(lesson, {}))
            with self.assertRaises(ValueError) as failure:
                procedure.preflight(lesson)
            for needed in (FIRST, SECOND, "tarifaTurns", "outputField", "accumulation", "--preflight"):
                self.assertIn(needed, str(failure.exception))

    def test_classification_is_for_graded_additions_and_objectives_only(self):
        old = source()
        state.course_edition.prepare_edition_lesson(old, old["courseEdition"])  # Historical data.
        with self.assertRaisesRegex(ValueError, SECOND):
            procedure.configure(old, {FIRST: plan()}, new=True)
        bare = source()
        bare["pages"][1]["blocks"][0].pop("outputCheck")
        with self.assertRaisesRegex(ValueError, SECOND):
            procedure.configure(bare, {FIRST: plan()}, new=True)
        for page in old["pages"]:
            page["blocks"].pop()
            page["blocks"].append({"type": "paragraph", "text": "Ejemplo"})
        current = source()
        with self.assertRaisesRegex(ValueError, FIRST):
            procedure.require_classification(old, current)
        previous = deepcopy(current)
        sample = current["pages"][0]["blocks"][0]["outputCheck"]["cases"][0]
        sample["explanation"] = "Una aclaración"
        procedure.require_classification(previous, current)
        sample["outputs"] = ["9"]
        with self.assertRaisesRegex(ValueError, FIRST):
            procedure.require_classification(previous, current)
        previous = deepcopy(current)
        current["compilerInputChecks"] = [{"activity": FIRST, "probes": [{"standardInput": "3", "outputs": ["5"]}]}]
        with self.assertRaisesRegex(ValueError, FIRST):
            procedure.require_classification(previous, current)

    def test_revision_is_local_and_cannot_drop_a_plan_or_skip_a_revision(self):
        draft = source()
        first = procedure.configure(draft, {FIRST: "outputOnly", SECOND: plan()}, new=True)
        second = procedure.configure(first, {FIRST: plan()})
        self.assertEqual(second, procedure.configure(second, {FIRST: plan()}))
        changed = plan()
        changed["cases"].pop()
        with self.assertRaisesRegex(ValueError, "revisión"):
            procedure.configure(second, {FIRST: changed})
        changed["revision"] += 1
        newer = procedure.configure(second, {FIRST: changed})
        self.assertEqual(newer["pages"], draft["pages"])
        self.assertNotIn("procedure:precio:omit", newer["compilerProcedureRequirements"][0]["requires"])
        self.assertEqual(newer["compilerInputChecks"][0], second["compilerInputChecks"][0])
        self.assertEqual(newer["compilerProcedureRequirements"][1], second["compilerProcedureRequirements"][1])
        with self.assertRaises(ValueError):
            procedure.configure(newer, {FIRST: "outputOnly"})

    def test_combination_with_same_names_and_unordered_events(self):
        item = plan()
        for c in item["cases"]:
            c["calls"].reverse()
            c["ordered"] = False
        doc = procedure.configure(source(), {FIRST: [item, recursive()], SECOND: "outputOnly"}, new=True)
        facts = doc["compilerProcedureRequirements"][0]["requires"]
        self.assertNotIn("procedure:precio:ordered", facts)
        self.assertIn("procedure:precio:replace", facts)
        self.assertIn("procedure:reduccion:delta", facts)
        self.assertEqual(len(doc["compilerInputChecks"]), 1)
        self.assertIn("contrastes del retorno", procedure.preview(doc))
        with self.assertRaisesRegex(ValueError, f"nuevo · {FIRST}, {SECOND}"):
            procedure.preview(doc, {FIRST: ["nuevo"], SECOND: ["nuevo"]})

    def test_coverage_is_checked_in_both_directions(self):
        doc = procedure.configure(source(), {FIRST: plan(), SECOND: "outputOnly"}, new=True)
        for mutation in (
            lambda d: d.pop("compilerProcedureRequirements"),
            lambda d: d["compilerInputChecks"][0]["referenceChecks"][0]["cases"].pop(1),
            lambda d: d["compilerProcedureRequirements"][0]["requires"].remove("procedure:precio:omit"),
            lambda d: d["compilerProcedureRequirements"][0]["requires"].append("procedure:precio:desconocida"),
            lambda d: d["compilerProcedureRequirements"][0].update({"requires": ["outputOnly"]}),
            lambda d: d["compilerProcedureRequirements"][1].update(activity="no_existe"),
            lambda d: d["compilerInputChecks"][0]["referenceChecks"].append(plan())):
            broken = deepcopy(doc)
            mutation(broken)
            with self.subTest(mutation=mutation), self.assertRaises(state.LayoutError):
                state._validate_compiler_input_checks(broken)

    def test_effects_have_observable_endpoints_and_declared_evidence(self):
        spec = plan()
        spec["functions"][0]["parameters"][1] = "intRef"
        spec["functions"][1].update(constexpr=True, assertionPlacement="afterDefinitionBeforeMain",
                                    assertions=[{"arguments": [2], "returns": 6}])
        outer, inner = spec["cases"][0]["calls"]
        outer.update(mutableArguments=[1], after=[2, 5], effects=[
            {"source": "branch", "target": 1},
            {"source": "loopUpdate", "target": "return", "minHits": 2, "occurrence": "first", "responseDelta": -2}])
        inner.update(loopGroup="facturas", effects=[{"source": "iteration", "target": "return"}])
        doc = procedure.configure(source(), {FIRST: spec, SECOND: "outputOnly"}, new=True)
        facts = doc["compilerProcedureRequirements"][0]["requires"]
        preview = procedure.preview(doc)
        self.assertIn("branch → referencia 1", preview)
        self.assertIn("loopUpdate → retorno · first · mínimo 2 · variación -2", preview)
        for feature in ("effects", "iteration", "branch", "loopUpdate", "mutableArguments",
                        "loopGroup", "assertionPlacement", "responseDelta"):
            evidence = "procedure:precio:" + feature
            self.assertIn(evidence, facts)
            broken = deepcopy(doc)
            broken["compilerProcedureRequirements"][0]["requires"].remove(evidence)
            with self.subTest(feature=feature), self.assertRaises(state.LayoutError):
                state._validate_compiler_input_checks(broken)
        outer.update(loopGroup="facturas")
        with self.assertRaisesRegex(ValueError, "caller"):
            procedure.features(spec)

    def test_each_flow_obligation_survives_even_when_its_category_is_repeated(self):
        spec = plan()
        self.assertFalse(any(":flow_" in item for item in procedure.obligations(spec)))
        for call in spec["cases"][0]["calls"]:
            call.update(mutableArguments=[0], loopGroup=call["function"].split("::")[0], effects=[
                {"source": "loopUpdate", "target": "return", "minHits": 2, "responseDelta": 1}])
        doc = procedure.configure(source(), {FIRST: spec, SECOND: "outputOnly"}, new=True)
        self.assertEqual(1, sum(":flow_" in item for item in procedure.obligations(spec)))
        current = deepcopy(spec)
        current["cases"][0]["calls"][1]["effects"][0]["occurrence"] = "last"
        self.assertEqual(procedure.obligations(spec), procedure.obligations(current))
        for mutate in (lambda call: call.pop("mutableArguments"),
                       lambda call: call.pop("effects"),
                       lambda call: call.pop("loopGroup"),
                       lambda call: call.update(loopGroup="otra"),
                       lambda call: call["effects"][0].pop("minHits"),
                       lambda call: call["effects"][0].pop("responseDelta"),
                       lambda call: call["effects"][0].update(occurrence="first")):
            broken = deepcopy(doc)
            altered = broken["compilerInputChecks"][0]["referenceChecks"][0]
            mutate(altered["cases"][0]["calls"][1])
            self.assertEqual(procedure.features(spec), procedure.features(altered))
            with self.subTest(mutate=mutate), self.assertRaises(state.LayoutError):
                state._validate_compiler_input_checks(broken)
        newer = deepcopy(spec)
        newer["cases"][0]["calls"][1].pop("effects")
        newer["revision"] += 1
        updated = procedure.configure(doc, {FIRST: newer})
        self.assertEqual(1, sum(":flow_" in item for item in updated["compilerProcedureRequirements"][0]["requires"]))

    def test_alternative_groups_are_checked_within_each_call(self):
        spec = plan()
        first, second = spec["cases"][0]["calls"]
        for fn in spec["functions"]:
            fn["loop"] = True
        a = {"source": "iteration", "target": "return", "anyOf": "recorrido"}
        b = {"source": "loopUpdate", "target": "return", "anyOf": "recorrido"}
        first.update(effects=[a, b, {"source": "branch", "target": "return"}])
        doc = procedure.configure(source(), {FIRST: spec, SECOND: "outputOnly"}, new=True)
        self.assertIn("procedure:precio:anyOf", doc["compilerProcedureRequirements"][0]["requires"])
        preview = procedure.preview(doc)
        self.assertIn("solución de referencia instrumentable", preview)
        self.assertIn("anyOf recorrido", preview)
        self.assertIn("loop en tasas::importe comprueba solo la presencia", preview)
        self.assertNotIn("loop en ventas::importe comprueba solo la presencia", preview)
        broken = deepcopy(doc)
        changed = broken["compilerInputChecks"][0]["referenceChecks"][0]["cases"][0]["calls"][0]
        for item in changed["effects"][:2]:
            item["anyOf"] = "otro"
        with self.assertRaises(state.LayoutError):
            state._validate_compiler_input_checks(broken)
        first["effects"] = [a]
        second["effects"] = [b]
        with self.assertRaisesRegex(ValueError, "dos alternativas"):
            procedure.features(spec)
        first["effects"] = [a, b]
        for group in (None, False, "", "__reservado", "sin espacios"):
            second["effects"] = [dict(a, anyOf=group), dict(b, anyOf=group)]
            with self.subTest(group=group), self.assertRaisesRegex(ValueError, "anyOf"):
                procedure.features(spec)
        second["effects"] = [a, dict(b, source="desconocida")]
        with self.assertRaisesRegex(ValueError, "sin evidencia"):
            procedure.features(spec)

    def test_per_turn_return_reference_and_coverage_are_sealed(self):
        spec = plan()
        spec["functions"][0]["parameters"][1] = "intRef"
        spec["functions"][0]["loop"] = True
        for case in spec["cases"][:2]:
            outer = case["calls"][0]
            outer.update(after=[2, 1], loopGroup="lista", loopCoverage="all", effects=[
                {"source": "contributions", "target": "return", "sequences": [[3, 5], [5, 3]],
                 "responseDelta": 1},
                {"source": "contributions", "target": 1, "sequences": [[-1, -1], [-2]],
                 "anyOf": "papel"},
                {"source": "branch", "target": 1, "anyOf": "papel"}])
        doc = procedure.configure(source(), {FIRST: spec, SECOND: "outputOnly"}, new=True)
        facts = doc["compilerProcedureRequirements"][0]["requires"]
        for feature in ("contributions", "loopCoverage", "loopGroup", "effects", "responseDelta", "anyOf"):
            self.assertIn("procedure:precio:" + feature, facts)
        preview = procedure.preview(doc)
        self.assertIn("una llamada por vuelta", preview)
        self.assertIn("contributions → referencia 1 · [-1, -1] o [-2]", preview)
        self.assertIn("contributions → retorno · [3, 5] o [5, 3]", preview)
        self.assertNotIn("solo la presencia", preview)
        for edit in (lambda c: c.pop("loopCoverage"),
                     lambda c: c["effects"][0]["sequences"].pop(),
                     lambda c: c["effects"][0].update(sequences=[[3], [5, 5, 3]]),
                     lambda c: c["effects"][1].update(sequences=[[-2, 0]])):
            altered = deepcopy(doc)
            revised = altered["compilerInputChecks"][0]["referenceChecks"][0]
            edit(revised["cases"][0]["calls"][0])
            self.assertEqual(procedure.features(revised), procedure.features(spec))
            with self.subTest(edit=edit), self.assertRaises(state.LayoutError):
                state._validate_compiler_input_checks(altered)
        spec["cases"][0]["calls"][0].pop("loopCoverage")
        relaxed = procedure.configure(source(), {FIRST: spec, SECOND: "outputOnly"}, new=True)
        self.assertIn("admite vueltas sin llamada", procedure.preview(relaxed))

    def test_coverage_requires_an_explicit_consistent_loop_group(self):
        spec = plan()
        calls = spec["cases"][0]["calls"]
        first = calls[0]
        first.update(loopCoverage="all")
        with self.assertRaisesRegex(ValueError, "loopGroup"):
            procedure.features(spec)
        first.update(loopGroup="lotes")
        for value in (False, True, None, 1, "", "first", "some"):
            first.update(loopCoverage=value)
            with self.subTest(value=value), self.assertRaisesRegex(ValueError, "loopCoverage"):
                procedure.features(spec)
        first.pop("loopCoverage")
        second = deepcopy(first)
        calls.append(second)
        for strict in (first, second):
            strict.update(loopCoverage="all")
            with self.assertRaisesRegex(ValueError, "loopCoverage"):
                procedure.features(spec)
            strict.pop("loopCoverage")
        for call in (first, second):
            call.update(loopCoverage="all")
        self.assertIn("loopCoverage", procedure.features(spec))

    def test_per_turn_observations_require_bounded_complete_sequences(self):
        effect = {"source": "contributions", "target": "return", "sequences": [[1, 2]]}
        for invalid in (
            {k: v for k, v in effect.items() if k != "sequences"},
            dict(effect, occurrence="last"), dict(effect, minHits=1), dict(effect, responseDelta=0),
            dict(effect, source="iteration"), dict(effect, source="loopUpdate"), dict(effect, source="branch"),
            *(dict(effect, sequences=rows) for rows in (
                [], None, "1", [1], [[]], [[False]], [[1.0]], [["1"]], [[1000001]], [[-1000001]],
                [[1]] * 9, [[1] * 129]))):
            spec = plan()
            spec["cases"][0]["calls"][0]["effects"] = [invalid]
            with self.subTest(effect=invalid), self.assertRaises(ValueError):
                procedure.features(spec)
        spec = plan()
        row = spec["cases"][0]
        row["calls"][0]["effects"] = [dict(effect, sequences=[[i, -1000000, 1000000] + [0] * 125
                                                              for i in range(8)])]
        spec["cases"] = [row] * 16
        self.assertIn("contributions", procedure.features(spec))
        spec["cases"].append(row)
        with self.assertRaisesRegex(ValueError, "16 384"):
            procedure.features(spec)

    def test_unobservable_flow_constraints_rejected_at_authoring(self):
        effect = {"source": "iteration", "target": "return"}
        for changes in (
            {"effects": []}, {"effects": [effect] * 9},
            {"effects": [effect, dict(effect, occurrence="last", minHits=1)]},
            {"effects": [dict(effect, source="unseen")]},
            {"effects": [dict(effect, extra=True)]},
            {"effects": [dict(effect, responseDelta=1)]},
            {"effects": [dict(effect, source="loopUpdate", responseDelta=0)]},
            {"effects": [dict(effect, source="loopUpdate", responseDelta=1000001)]},
            {"effects": [dict(effect, source="loopUpdate", responseDelta=True)]},
            {"effects": [dict(effect, occurrence="any")]},
            {"effects": [dict(effect, target=0)]},
            {"effects": [dict(effect, target=-1)]},
            {"effects": [dict(effect, target=True)]},
            {"effects": [dict(effect, minHits=True)]},
            {"effects": [dict(effect, minHits=0)]},
            {"effects": [dict(effect, minHits=4097)]},
            {"mutableArguments": []}, {"mutableArguments": [False]},
            {"mutableArguments": [1, 1]}, {"mutableArguments": [2]}, {"mutableArguments": [-1]},
            {"loopGroup": ""}, {"loopGroup": 1}):
            spec = plan()
            spec["cases"][0]["calls"][0].update(changes)
            with self.subTest(changes=changes), self.assertRaises(ValueError):
                procedure.features(spec)
        spec = plan()
        spec["functions"][0].update(assertionPlacement="afterDefinitionBeforeMain")
        with self.assertRaisesRegex(ValueError, "assertions"):
            procedure.features(spec)
        spec = plan()
        call = spec["cases"][0]["calls"][0]
        call["effects"] = [effect]
        call.pop("returns")
        with self.assertRaisesRegex(ValueError, "returns"):
            procedure.features(spec)
        spec["functions"][0]["parameters"][0] = "intRef"
        call["effects"] = [dict(effect, target=0)]
        with self.assertRaisesRegex(ValueError, "after"):
            procedure.features(spec)
        spec = plan()
        spec["cases"] = spec["cases"][:1]
        spec["functions"][0]["returnType"] = "bool"
        update = dict(effect, source="loopUpdate", responseDelta=1)
        spec["cases"][0]["calls"][0].update(returns=1, effects=[update])
        with self.assertRaisesRegex(ValueError, "bool"):
            procedure.features(spec)
        update["responseDelta"] = -1
        self.assertIn("responseDelta", procedure.features(spec))

    def test_finite_domain_is_total_and_acyclic(self):
        self.assertEqual(procedure.features(recursive()), {"slots", "relations", "children", "delta"})
        for mutation in (
            lambda rows: rows[0].pop("responseDelta"),
            lambda rows: rows[0].update(children=[[1], [1]]),
            lambda rows: rows[0].update(children=[[3]]),
            lambda rows: rows[2].update(children=[[2]]),
            lambda rows: rows[1].update(arguments=[2]),
            lambda rows: rows[0].update(delta=False),
            lambda rows: rows[0].update(children=[])):
            spec = recursive()
            mutation(spec["relations"][0]["rows"])
            with self.subTest(mutation=mutation), self.assertRaises(ValueError):
                procedure.features(spec)
        spec = recursive()
        call = {"function": "tasas::importe", "caller": "main", "arguments": [2], "returns": 6}
        spec["cases"] = [{"standardInput": "", "calls": [call], "outputs": ["6"]}]
        self.assertIn("returns", procedure.features(spec))
        for args, result in (([3], 6), ([2], 3)):
            call.update(arguments=args, returns=result)
            with self.assertRaises(ValueError):
                procedure.features(spec)

    def test_reject_incompatible_and_unobserved_requirements(self):
        for mutation in (
            lambda p: p.update(unavailable=True),
            lambda p: p["functions"][0].update(name="::op"),
            lambda p: p["functions"][0].update(name="a::main"),
            lambda p: p["functions"][0].update(returnType="void"),
            lambda p: p["cases"][0].update(ordered=0),
            lambda p: p["cases"][0]["calls"].reverse(),
            lambda p: p["cases"][0]["calls"][0].update(caller="desconocido"),
            lambda p: p["cases"][1]["calls"][1].update(replace=6),
            lambda p: p["cases"][1]["calls"][0].update(replace=10),
            lambda p: p["cases"][1].update(outputs=["8"]),
            lambda p: p["cases"][1].update(standardInput="ajeno"),
            lambda p: p["cases"][1]["calls"][1].update(arguments=[5]),
            lambda p: p["cases"][0].update(outputs=["6\n", "6\r\n"]),
            lambda p: p["cases"][0].update(literal={"from": 2, "to": 2}),
            lambda p: p["cases"][0]["calls"][0].update(arguments=[2, False]),
            lambda p: p["cases"][0]["calls"][0].update(after=[1, 3])):
            spec = plan()
            mutation(spec)
            with self.subTest(mutation=mutation), self.assertRaises(ValueError):
                procedure.features(spec)

    def test_reference_mutation_and_call_limit(self):
        fn = {"name": "anotar", "returnType": "void", "parameters": ["intRef", "constIntRef", "boolValue"]}
        event = {"function": "anotar", "caller": "main", "arguments": [2, 4, 1], "after": [6, 4, 1]}
        spec = dict(plan(), functions=[fn], cases=[{"standardInput": "", "calls": [event] * 128, "outputs": [""]}])
        self.assertIn("after", procedure.features(spec))
        event["after"] = [6, 5, 1]
        with self.assertRaises(ValueError):
            procedure.features(spec)
        event["after"] = [6, 4, 1]
        spec["cases"][0]["calls"].append(event)
        with self.assertRaises(ValueError):
            procedure.features(spec)

    def test_constant_calls_need_a_control(self):
        fn = {"name": "medida", "returnType": "int", "parameters": [], "constexpr": True,
              "assertions": [{"arguments": [], "returns": 3}], "constantCalls": [{"arguments": [], "returns": 3}]}
        spec = dict(plan(), functions=[fn], cases=[{"standardInput": "", "calls": [], "outputs": ["3"]}])
        self.assertIn("constantCalls", procedure.features(spec))
        spec.pop("cases")
        with self.assertRaises(ValueError):
            procedure.features(spec)

    def test_group_unavailable_facts_before_activation(self):
        for field in ("usingLocal", "memoryLayout"):
            with self.subTest(field=field), self.assertRaisesRegex(ValueError, f"{field} · {FIRST}, {SECOND}"):
                procedure.configure(source(), {owner: dict(plan(), **{field: True})
                                                for owner in (FIRST, SECOND)}, new=True)
        project = source()
        for page in project["pages"]:
            page["blocks"][0]["cmake"] = {"target": "proyecto"}
        with self.assertRaisesRegex(ValueError, f"CMake · {FIRST}, {SECOND}"):
            procedure.configure(project, {FIRST: plan(), SECOND: plan()}, new=True)
        with self.assertRaisesRegex(ValueError, "duplicado"):
            procedure.configure(source(), {FIRST: [plan(), plan()], SECOND: "outputOnly"}, new=True)

    def test_argument_origin_catalog_and_independent_options(self):
        bare = routes((2, {}))
        required = procedure.obligations(bare)
        self.assertIn("procedure:origen:argumentOrigins", required)
        with self.assertRaisesRegex(ValueError, "catalogVersion 6"):
            procedure.features(dict(bare, catalogVersion=5))
        spec = routes((1, dict(local=True, constant=True, binding="largo", distinctGroup="ejes")),
                      (2, dict(distinctGroup="ejes")))
        spec["argumentOrigins"].append(dict(caller="main", function="medir", argument=0, binding="largo"))
        doc = procedure.configure(source(), {FIRST: spec, SECOND: bare}, new=True)
        self.assertIn("argumentOrigins · main → validar[1] · objeto · local · constant · binding largo",
                      procedure.preview(doc))
        with patch.object(procedure.catalog, "analyzer_available", return_value=False):
            with self.assertRaisesRegex(ValueError, FIRST + ".*argumentOrigins"):
                procedure.preflight(doc)
        for entries in ([(0, {})], [(1, dict(local=True))], [(1, dict(constant=True))],
                        [(1, dict(binding="ancho")), (0, dict(binding="ancho"))],
                        [(1, dict(distinctGroup="ejes")), (2, dict(distinctGroup="ejes"))]):
            self.assertNotEqual(required, procedure.obligations(routes(*entries)))
        for key in ("local", "constant", "distinctGroup", "binding", "argument", "function"):
            broken = deepcopy(doc)
            origins = broken["compilerInputChecks"][0]["referenceChecks"][0]["argumentOrigins"]
            if key in ("local", "constant"):
                del origins[0][key]
            elif key == "argument":
                origins[0]["argument"] = 0
            elif key == "function":
                origins[2].update(function="validar", argument=0)
            else:
                for o in origins:
                    if key in o:
                        o[key] = "cambio"
            # The edited plan remains coherent. Its old seal must not match.
            procedure.features(broken["compilerInputChecks"][0]["referenceChecks"][0])
            with self.subTest(key=key), self.assertRaises(state.LayoutError):
                state.validate(broken)

    def test_argument_origins_require_active_evidence(self):
        bad = [routes(), routes((1, {}), (1, dict(local=True))),
               routes((1, dict(binding="solo"))), routes((1, dict(distinctGroup="solo"))),
               routes((1, dict(binding="eje", distinctGroup="misma")),
                      (0, dict(binding="eje", distinctGroup="misma")))]
        for change in (dict(caller="noExiste"), dict(function="noExiste"), dict(caller="medir"),
                       dict(argument=-1), dict(argument=3), dict(argument=True), dict(argument="1"),
                       dict(local=1), dict(constant=False), dict(binding=""), dict(binding=1),
                       dict(distinctGroup="no válido"), dict(name="dato")):
            spec = routes((1, {}))
            spec["argumentOrigins"][0].update(change)
            bad.append(spec)
        vector = routes((1, {}))
        vector["functions"][0]["parameters"][1] = "constIntVectorRef"
        vector["cases"][0]["calls"][0]["arguments"][1] = [6]
        bad.append(vector)
        for key in ("binding", "distinctGroup"):
            split = routes((1, {key: "comun"}))
            split["argumentOrigins"].append(dict(caller="main", function="medir", argument=0, **{key: "comun"}))
            split["cases"][1]["calls"].append(split["cases"][0]["calls"].pop())
            bad.append(split)
        for spec in bad:
            with self.subTest(origins=spec["argumentOrigins"]), self.assertRaisesRegex(ValueError, "argumentOrigins"):
                procedure.features(spec)
        repeated = routes((1, dict(binding="otra")))
        calls = repeated["cases"][0]["calls"]
        calls.append(deepcopy(calls[0]))
        procedure.features(repeated)

    def test_argument_origins_do_not_confuse_values_with_identity(self):
        same = routes((0, dict(binding="a")), (1, dict(binding="a", constant=True)))
        # Conversion to bool of a nonzero integer, with one skipped branch.
        procedure.features(same)
        converted = deepcopy(same)
        converted["cases"][0]["calls"][0]["arguments"][1] = 0
        procedure.features(converted)
        for index in (0, 1):
            conflict = deepcopy(same)
            calls = conflict["cases"][0]["calls"]
            calls.append(deepcopy(calls[0]))
            calls[2]["arguments"][index] = 0
            with self.assertRaisesRegex(ValueError, "valores incompatibles"):
                procedure.features(conflict)
            del conflict["argumentOrigins"][1]["constant"]
            procedure.features(conflict)
        mutable = deepcopy(same)
        mutable["cases"][0]["calls"][0]["mutableArguments"] = [0]
        direct = routes((1, dict(constant=True)))
        direct["cases"][0]["calls"][0]["mutableArguments"] = [1]
        for spec in (mutable, direct, routes((2, dict(constant=True))),
                     routes((2, dict(binding="a")), (1, dict(binding="a", constant=True)))):
            with self.assertRaisesRegex(ValueError, "argumentOrigins"):
                procedure.features(spec)

    def test_independent_project_contracts_and_catalog_gate(self):
        for feature, targets in (("fixedFiles", ["cálculo/api.h"]), ("guard", "CALCULO_API_H"),
                                 ("includedBy", ["cliente.cc"]), ("declarations", ["ventas::importe"])):
            spec = dict(kind="procedure", catalogVersion=5, id="api", revision=1, preserve="none", functions=[])
            if feature == "declarations":
                spec["functions"] = plan()["functions"][:1]
            if feature == "fixedFiles":
                spec[feature] = targets
            else:
                spec["headers"] = [{"file": "cálculo/api.h", feature: targets}]
            with self.subTest(feature=feature):
                self.assertEqual({feature}, procedure.features(spec))
                doc = procedure.configure(project(), {FIRST: spec, SECOND: "outputOnly"}, new=True)
                self.assertIn("procedure:api:" + feature, doc["compilerProcedureRequirements"][0]["requires"])
                self.assertIn(feature, procedure.preview(doc))
                with patch.object(procedure.catalog, "analyzer_available", return_value=False):
                    procedure.preflight(doc)
                with self.assertRaisesRegex(ValueError, "catalogVersion 5"):
                    procedure.features(dict(spec, catalogVersion=4))
                with self.assertRaisesRegex(ValueError, "projectFiles"):
                    procedure.configure(source(), {FIRST: spec, SECOND: "outputOnly"}, new=True)

    def test_project_seal_distinguishes_paths_roles_and_guards(self):
        a = dict(file="cálculo/api.h", declarations=["ventas::importe"], guard="API_H",
                 includedBy=["cliente.cc", "totales.cpp"])
        b = dict(file="tasas.hpp", declarations=["tasas::importe"], includedBy=["totales.cpp"])
        spec = dict(plan(), catalogVersion=5, headers=[a, b], fixedFiles=["cliente.cc"])
        lesson = procedure.configure(project(), {FIRST: spec, SECOND: "outputOnly"}, new=True)
        self.assertIn("cálculo/api.h · declarations ventas::importe", procedure.preview(lesson))
        for changed in (dict(headers=[dict(a, guard="NUEVO_H"), b]),
                        dict(headers=[dict(a, includedBy=["cliente.cc"]), b]),
                        dict(headers=[dict(a, declarations=["tasas::importe"]), b]),
                        dict(headers=[dict(a, file="otra.h"), b]), dict(fixedFiles=["tasas.hpp"])):
            newer = dict(spec, **changed)
            self.assertEqual(procedure.features(spec), procedure.features(newer))
            self.assertNotEqual(procedure.obligations(spec), procedure.obligations(newer))
            broken = deepcopy(lesson)
            broken["compilerInputChecks"][0]["referenceChecks"][0] = newer
            with self.assertRaises(state.LayoutError):
                state.validate(broken)
        updated = procedure.configure(lesson, {FIRST: dict(spec, revision=2, fixedFiles=["tasas.hpp"])})
        self.assertEqual(lesson["pages"], updated["pages"])
        self.assertEqual(lesson["compilerProcedureRequirements"][1], updated["compilerProcedureRequirements"][1])

    def test_malformed_project_obligations(self):
        header = dict(file="tasas.hpp", guard="TASAS_HPP")
        base = dict(plan(), catalogVersion=5)
        for entry in ({}, {"file": "tasas.hpp"}, {"guard": "API_H"}, dict(header, extra=True),
                      dict(header, file="cliente.cc"), dict(header, file="../fuera.h"),
                      *(dict(header, guard=g) for g in ("", None, 5, "3def", "A B", "__macro")),
                      *(dict(header, includedBy=v) for v in ([], "c.cc", ["a.h"], ["a.cc", "a.cc"], [0])),
                      *(dict(header, declarations=v) for v in ([], [None], ["fuera"], ["tasas::importe"] * 2))):
            with self.subTest(entry=entry), self.assertRaisesRegex(ValueError, "headers"):
                procedure.features(dict(base, headers=[entry]))
        for extra in (dict(headers=[]), dict(headers=[header] * 2), dict(fixedFiles=[]),
                      dict(fixedFiles=["../fuera"]), dict(fixedFiles=["cliente.cc"] * 2)):
            with self.subTest(extra=extra), self.assertRaises(ValueError):
                procedure.features(dict(base, **extra))
        for extra in (dict(headers=[dict(header, file="TASAS.hpp")]), dict(fixedFiles=["Cliente.cc"]),
                      dict(headers=[dict(header, includedBy=["inactivo.cpp"])])):
            with self.subTest(extra=extra), self.assertRaisesRegex(ValueError, "projectFiles|sourceFiles"):
                procedure.configure(project(), {FIRST: dict(base, **extra), SECOND: "outputOnly"}, new=True)
        base["functions"][1]["matchBySignature"] = True
        with self.assertRaisesRegex(ValueError, "nombre fijo"):
            procedure.features(dict(base, headers=[dict(header, declarations=["tasas::importe"])]))

    def test_project_uses_exact_compiled_sources_and_revises_one_goal(self):
        first = source()
        editor = first["pages"][0]["blocks"][0]
        editor.pop("initialCode")
        editor["projectFiles"] = [
            {"path": "api.hpp", "initialCode": "namespace ventas{int importe(int,int);}"},
            {"path": "coste.cpp", "initialCode": "namespace tasas{int importe(int x){return 3*x;}}"},
            {"path": "omitido.cpp", "initialCode": "#error No se compila"},
            {"path": "precio.cpp", "initialCode": "namespace tasas{int importe(int);}"
             "namespace ventas{int importe(int x,int y){return tasas::importe(x)+y-1;}}"},
            {"path": "cliente.cc", "initialCode": '#include "api.hpp"\n#include <iostream>\n'
             'int main(){std::cout<<ventas::importe(2,3);}'}]
        editor["sourceFiles"] = ["precio.cpp", "cliente.cc", "coste.cpp"]
        spec = plan()
        spec["cases"].pop()
        for f, path in zip(spec["functions"], ("precio.cpp", "coste.cpp")):
            f["file"] = path
        mapping = {FIRST: spec, SECOND: "outputOnly"}
        doc = procedure.configure(first, mapping, new=True)
        self.assertIn("precio.cpp, cliente.cc, coste.cpp", procedure.preview(doc))
        self.assertIn("procedure:precio:file", doc["compilerProcedureRequirements"][0]["requires"])
        self.assertEqual(editor, doc["pages"][0]["blocks"][0])
        newer = deepcopy(spec)
        newer["revision"] = 2
        newer["cases"].pop()
        updated = procedure.configure(doc, {FIRST: newer})
        self.assertEqual(updated["compilerProcedureRequirements"][1], doc["compilerProcedureRequirements"][1])
        self.assertNotIn("procedure:precio:replace", updated["compilerProcedureRequirements"][0]["requires"])
        for path in ("api.hpp", "omitido.cpp", "COSTE.CPP", "../coste.cpp"):
            broken = deepcopy(doc)
            broken["compilerInputChecks"][0]["referenceChecks"][0]["functions"][1]["file"] = path
            with self.subTest(path=path), self.assertRaisesRegex(state.LayoutError, "sourceFiles"):
                state._validate_compiler_input_checks(broken)
        with self.assertRaisesRegex(ValueError, "sourceFiles"):
            procedure.configure(source(), mapping, new=True)
        editor.pop("sourceFiles")
        self.assertIn("omitido.cpp", procedure.preview(procedure.configure(first, mapping, new=True)))
        previous = deepcopy(first)
        editor["sourceFiles"] = [entry["path"] for entry in editor["projectFiles"] if not entry["path"].endswith(".hpp")]
        procedure.require_classification(previous, first)
        editor["sourceFiles"].remove("omitido.cpp")
        with self.assertRaisesRegex(ValueError, FIRST):
            procedure.require_classification(previous, first)

    def test_string_results_and_identity_have_observable_controls(self):
        functions = [
            {"name": "rotulo", "parameters": ["constIntRef"], "returnType": "string"},
            {"name": "abonar", "parameters": ["intRef", "intValue"], "returnType": "void"}]
        control = {"standardInput": "", "outputs": ["8"], "calls": [
            {"function": "abonar", "caller": "main", "arguments": [2, 6], "after": [8, 6],
             "bindings": ["saldo", ""]},
            {"function": "rotulo", "caller": "main", "arguments": [8], "bindings": ["saldo"], "returns": "8"}]}
        change = deepcopy(control)
        change["calls"][1]["replace"] = "cambio"
        change["outputs"] = ["cambio"]
        spec = dict(plan(), functions=functions, cases=[control, change])
        self.assertTrue({"textReturns", "bindings", "after", "replace"} <= procedure.features(spec))
        for mutation in (
            lambda c: c[0].update(bindings=["saldo", "saldo"]),
            lambda c: c[0].update(bindings=["saldo"]),
            lambda c: c[1].update(bindings=["otro"]),
            lambda c: c[1].update(bindings=[""]),
            lambda c: c[1].update(returns=8),
            lambda c: c[1].update(replace=7),
            lambda c: c[1].update(replace="8"),
            lambda c: c[1].update(replace="a\0b"),
            lambda c: c[1].update(returns="ajeno")):
            broken = deepcopy(spec)
            mutation(broken["cases"][1]["calls"])
            with self.subTest(mutation=mutation), self.assertRaises(ValueError):
                procedure.features(broken)

    def test_local_using_vector_and_distinct_equal_sums(self):
        fn = {"name": "lotes::contar", "returnType": "int", "localUsing": True,
              "parameters": ["constIntVectorRef"]}
        event = {"function": fn["name"], "caller": "main", "arguments": [[2, 2, 4]], "returns": 8}
        control = {"standardInput": "", "calls": [event], "outputs": ["8"]}
        change = dict(control, calls=[dict(event, replace=3)], outputs=["3"])
        spec = dict(plan(), functions=[fn], cases=[control, change], prohibitUsingNamespace=True)
        self.assertTrue({"localUsing", "vectors", "prohibitUsingNamespace"} <= procedure.features(spec))
        for bad in ([[2, 3, 3]], [[2, False, 4]], [[3] * 257], [8]):
            variant = deepcopy(spec)
            variant["cases"][1]["calls"][0]["arguments"] = bad
            with self.subTest(args=bad), self.assertRaises(ValueError):
                procedure.features(variant)
        event["arguments"] = [[]]
        change["calls"][0]["arguments"] = [[]]
        self.assertIn("vectors", procedure.features(spec))
        del fn["localUsing"]
        with self.assertRaisesRegex(ValueError, "localUsing"):
            procedure.features(spec)

    def test_signature_matching_keeps_role_for_observations(self):
        qualified = plan()
        qualified["functions"][0].update(matchBySignature=True, localUsing=True)
        global_role = recursive()
        global_role["functions"][0].update(name="acumular", matchBySignature=True)
        global_role["relations"][0]["function"] = "acumular"
        doc = procedure.configure(source(), {FIRST: qualified, SECOND: global_role}, new=True)
        preview = procedure.preview(doc)
        self.assertIn("Rol ventas::importe · nombre local libre en el espacio ventas", preview)
        self.assertIn("Rol acumular · nombre local libre en el espacio global", preview)
        for owner, spec in ((FIRST, qualified), (SECOND, global_role)):
            self.assertIn(f"procedure:{spec['id']}:matchBySignature", procedure.obligations(spec))
            self.assertEqual(spec, next(item["referenceChecks"][0] for item in doc["compilerInputChecks"]
                                        if item["activity"] == owner))
        for flag in (False, 1, "true", None):
            wrong = deepcopy(global_role)
            wrong["functions"][0]["matchBySignature"] = flag
            with self.subTest(flag=flag), self.assertRaisesRegex(ValueError, "matchBySignature"):
                procedure.features(wrong)
        broken = deepcopy(doc)
        del broken["compilerInputChecks"][0]["referenceChecks"][0]["functions"][0]["matchBySignature"]
        with self.assertRaises(state.LayoutError):
            state._validate_compiler_input_checks(broken)

    def test_shared_native_examples(self):
        examples = Path(__file__).resolve().with_name("procedure_examples")
        for folder in (examples / "nested", examples / "reuse", examples / "namespaces", examples / "projects",
                       examples / "flow", examples / "turns", examples / "hybrid",
                       examples / "client", examples / "client_project", examples / "identities",
                       examples / "headers", examples / "origins"):
            lesson = state.load(folder / "after.json")
            samples = state.load(folder / "samples.json")
            with self.subTest(directory=folder.name):
                self.assertEqual(lesson, procedure.configure(lesson, {}))
                procedure.require_classification(None, lesson)
                self.assertEqual(set(procedure.editors(lesson)),
                                 {row["activity"] for row in samples.values() if row["kind"] == "referencia"})
                for invalid in (folder / "invalid").glob("*.json"):
                    with self.subTest(rejected=invalid.name), self.assertRaises(ValueError):
                        state.validate(state.load(invalid))
        plans = state.load(examples / "counts.json")
        self.assertEqual(len(plans), 10)
        for spec in plans.values():
            self.assertIn("delta", procedure.features(spec))

    def test_cli_new_preview_and_exclusive_write(self):
        qa = None
        if os.name == "nt":
            base = Path("C:/LGAED-QA")
            temp = Path(os.environ.get("TEMP", "")).resolve()
            qa = temp if temp.is_relative_to(base) else base
            qa.mkdir(exist_ok=True, parents=True)
        with TemporaryDirectory(dir=qa, prefix="procedure-") as directory:
            root = Path(directory)
            lesson, plans, result = (root / s for s in ("in.json", "plans.json", "out.json"))
            lesson.write_text(json.dumps(source()), encoding="utf8")
            plans.write_text(json.dumps({FIRST: plan(), SECOND: "outputOnly"}), encoding="utf8")
            cmd = [sys.executable, "-B", procedure.__file__, str(lesson), str(plans), "--new"]
            run = lambda args: subprocess.run(cmd + args, capture_output=True)
            self.assertEqual(run([]).returncode, 0)
            self.assertFalse(result.exists())
            self.assertEqual(run(["--output", str(result)]).returncode, 0)
            original = result.read_bytes()
            state.validate(state.load(result))
            self.assertNotEqual(run(["--output", str(result)]).returncode, 0)
            self.assertEqual(result.read_bytes(), original)
            self.assertEqual(json.loads(lesson.read_bytes()), source())


if __name__ == "__main__":
    unittest.main()
