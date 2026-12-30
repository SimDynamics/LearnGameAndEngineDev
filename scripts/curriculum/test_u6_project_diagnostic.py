"""Keep historical owners pinned and exercise data-driven project diagnostics."""

from copy import deepcopy
from functools import lru_cache
import hashlib
import json
import subprocess
import unittest

import course_edition
import stable_state_layout as layout
import validar_json_programacion as contract


BASELINE = "e8389c86c3cd3b572cb77c6308103163a1e2cf7d"
PREFIX = "app/src/main/assets/content/es/programming/cpp_fundamentals/funciones_y_contratos/"
SPECS = layout.PROJECT_COMPILE_DIAGNOSTICS
PINS = {
    "declaraciones_y_firmas": {
        "es": "b5c659ef75033d6fbed9ce5bc42a640b89ce3d33a8f063aaf32292d2ea9a38b7",
        "en": "8976a37af1ffd5359baf96e0ab4606b3d0b81c97b5d3d998a458df3ff348d716",
        "fr": "c4397e0426ff28750c21ff4f805a3cbd7b238823958ba8b22643c6219dd2aa2d",
    },
    "interfaces_cabeceras_y_programas_con_varios_archivos": {
        "es": "d250c29f303f8523ad74099086489565dce69699978ad57850a333439e31f595",
        "en": "d88080e6e1e2c07ffe50b9704681198a11e4532a0065458aa53dc176d495eb75",
        "fr": "220cb1602a099bdb1c91f476aa2a5fc22d4d6db938c6e4c72792e1ae6cc02833",
    },
    "construir_un_proyecto_desde_su_interfaz": {
        "es": "64b9e31d061e8d4e04e093c608b5be41a3c55367b6591028592ac82661c2bc73",
        "en": "9ee7e0187f9a6b007449a84e6adab72142b4462d83852b58f9c8637c209fd82a",
        "fr": "8a919dd16fd59bbe23f4840b4664dee78fac0176d19affe3c8236cddc014e388",
    },
}


def relative(lesson):
    return PREFIX + "lesson_" + lesson.split("__")[-1] + ".json"


@lru_cache(maxsize=9)
def published(lesson, locale="es"):
    slug = lesson.split("__")[-1]
    raw = subprocess.check_output(["git", "show", BASELINE + ":" + relative(lesson).replace("/es/", f"/{locale}/")],
                                  cwd=contract.ROOT)
    if hashlib.sha256(raw).hexdigest() != PINS[slug][locale]:
        raise AssertionError("The exact immutable pre-adoption U6 family fixture changed")
    return json.loads(raw)


def block(document, identity):
    return layout._blocks(document)[identity]


def refresh_edge(document, identity):
    proof = next(item for item in reversed(document["stateLayout"]["editorial"]) if item["id"] == identity)
    proof["afterSha256"] = layout.fingerprint(block(document, identity))


@lru_cache(maxsize=3)
def proposed_lesson(lesson):
    before = published(lesson)
    candidate = deepcopy(before)
    for (owner, identity), spec in SPECS.items():
        if owner == lesson:
            if layout.fingerprint(block(candidate, identity)) != spec["before"] or "compileCheck" in block(candidate, identity):
                raise AssertionError("The reviewed U6 project must retain its whole exploratory block")
            block(candidate, identity)["compileCheck"] = {"diagnostic": spec["diagnostic"]}
    family = {locale: deepcopy(published(lesson, locale)) for locale in ("es", "en", "fr")}
    return layout.prepare_v2(candidate, "es", family, before)


class AuthoredProjectDiagnosticTest(unittest.TestCase):
    header = "lib/ritmo.hpp"
    source = "lib/contar.cc"
    client = "lector.cxx"
    include = '# include "lib/ritmo.hpp" // Interfaz\n'

    def project(self, goal, *, client=None, header=None, implementation=None, selected=None):
        if client is None:
            client = self.include + "int main(){ return sumar(1) + doble(3); }"
        if header is None:
            header = "int sumar(int);\nint doble(int);"
        if implementation is None:
            implementation = "int sumar(int n){return n+1;}\nint doble(int n){return n*2;}"
        return dict(type="cpp_compiler", initialCode=client, projectFiles=[
            dict(path=self.header, initialCode="#pragma once\n" + header),
            dict(path=self.source, initialCode='#include "ritmo.hpp"\n' + implementation),
            dict(path=self.client, initialCode=client)],
            sourceFiles=selected if selected is not None else [self.client, self.source],
            compileCheck=dict(explanation="Comprueba el diagnóstico indicado.", **goal))

    def missing_include(self):
        return self.project(dict(diagnostic="project-missing-include", source=self.client, header=self.header,
                                 symbols=["sumar", "doble"]),
                            client="int main(){ int n = sumar(1); return doble(n) + sumar(2); }")

    def missing_declaration(self):
        return self.project(dict(diagnostic="project-missing-declaration", source=self.client, header=self.header,
                                 symbol="sumar", declaration="int sumar(int pasos);"), header="int doble(int);")

    def typo(self):
        return self.project(dict(diagnostic="project-unknown-call", source=self.client, actual="sumr", expected="sumar"),
                            client=self.include + "int main(){ return ::sumr(1) + sumr(2); }")

    def duplicate(self):
        return self.project(dict(diagnostic="project-duplicate-definition", header=self.header, symbol="doble"),
                            header="int sumar(int);\nint doble(int n){return n*2;}",
                            implementation="int sumar(int n){return n+1;}")

    def omitted(self):
        return self.project(dict(diagnostic="project-unselected-definition", source=self.source,
                                 symbols=["sumar", "doble"]), selected=[self.client])

    def test_new_course_new_editor_names_and_guidance_edits(self):
        blocks = [self.missing_include(), self.missing_declaration(), self.typo(), self.duplicate(), self.omitted()]
        edition = dict(version=1, courseId="laboratorio", locale="es", id="pruebas", generation=2)
        document = course_edition.prepare_edition_lesson(dict(
            id="laboratorio__edition_es_2__enlace__practica", title="Compilación y enlace",
            pages=[dict(blocks=[b]) for b in blocks], compilerPuzzlesRequired=True), edition)
        layout.validate(document)
        for n, authored in enumerate(blocks):
            with self.subTest(diagnostic=authored["compileCheck"]["diagnostic"]):
                self.assertIsNone(layout.validate_compile_check_contract(authored))
                start = len(contract.ERRORS)
                contract.validate_cpp_compiler(authored, "diagnostic", document=document, position=(n, 0))
                self.assertEqual([], contract.ERRORS[start:])
                changed = deepcopy(authored)
                changed["compileCheck"]["explanation"] = "Ilustra una fase de construcción."
                self.assertEqual(layout.state_fingerprint(authored), layout.state_fingerprint(changed))
                changed.pop("compileCheck")
                self.assertNotEqual(layout.state_fingerprint(authored), layout.state_fingerprint(changed))

    def invalid(self, project, **changes):
        bad = deepcopy(project)
        bad["compileCheck"].update(changes)
        with self.subTest(goal=bad["compileCheck"]), self.assertRaises(layout.LayoutError):
            layout.validate_compile_check_contract(bad)

    def test_exact_fields_and_source_selection(self):
        for project in (self.missing_include(), self.missing_declaration(), self.typo(), self.duplicate(), self.omitted()):
            self.invalid(project, explanation="  ")
            self.invalid(project, extra=True)
            for key in project["compileCheck"]:
                bad = deepcopy(project)
                del bad["compileCheck"][key]
                self.invalid(bad)
            for key in ("outputCheck", "cmake", "initialStandardInput"):
                self.invalid({**project, key: {}})
            if "header" in project["compileCheck"]:
                self.invalid(project, header=self.client)
                self.invalid(project, header="ritmo.hpp")
        self.invalid(self.missing_include(), source=self.source)
        self.invalid(self.typo(), source=self.header)
        self.invalid({**self.typo(), "sourceFiles": [self.source]})
        self.invalid({**self.omitted(), "sourceFiles": [self.client, self.source]})

    def test_multiple_symbols_and_incomplete_or_ambiguous_definitions(self):
        for project in (self.missing_include(), self.omitted()):
            for symbols in ([], "sumar", [None], [[]], ["sumar", "sumar"], ["sumar", "otra"],
                            ["a::sumar"], ["2doble"], ["sumár"], [""]):
                self.invalid(project, symbols=symbols)
            self.invalid(project, symbol="doble")
        omitted = self.omitted()
        omitted["compileCheck"]["symbols"] = ["sumar"]
        layout.validate_compile_check_contract(omitted)
        del omitted["compileCheck"]["symbols"]
        omitted["compileCheck"]["symbol"] = "sumar"
        layout.validate_compile_check_contract(omitted)
        for suffix in ("int doble(unsigned n){return n*2;}", "int sumar(int n){return n;}"):
            project = self.omitted()
            project["projectFiles"][1]["initialCode"] += suffix
            self.invalid(project)

    def test_bound_on_distinct_targets_is_independent_of_number_of_calls(self):
        symbols = [f"leer{i}" for i in range(65)]
        project = self.project(
            dict(diagnostic="project-unselected-definition", source=self.source, symbols=symbols[:64]),
            selected=[self.client], header="\n".join(f"void {s}();" for s in symbols),
            client=self.include + "int main(){" + "".join(f"{s}();{s}();" for s in symbols[:64]) + "}",
            implementation="\n".join(f"void {s}(){{}}" for s in symbols))
        layout.validate_compile_check_contract(project)
        self.invalid(project, symbols=symbols)

    def test_windows_include_resolution_prefers_the_nearest_file(self):
        project = self.duplicate()
        project["projectFiles"].append(dict(path="ritmo.hpp", initialCode="int doble(int n){return n*2;}"))
        project["projectFiles"][2]["initialCode"] = '#include "RITMO.hpp"\nint main(){return doble(1);}'
        self.invalid(project)
        self.invalid(project, header="ritmo.hpp")
        project["projectFiles"][2]["initialCode"] = '#include "LIB/RITMO.hpp"\nint main(){return doble(1);}'
        layout.validate_compile_check_contract(project)

    def test_direct_includes_and_duplicate_linkage(self):
        duplicate = self.duplicate()
        self.invalid({**duplicate, "sourceFiles": [self.client]})
        for modifier in ("static", "inline", "constexpr", "consteval"):
            bad = deepcopy(duplicate)
            item = bad["projectFiles"][0]
            item["initialCode"] = item["initialCode"].replace("int doble", modifier + " int doble")
            self.invalid(bad)
        duplicate["projectFiles"][1]["initialCode"] = '// #include "ritmo.hpp"\n'
        duplicate["projectFiles"][2]["initialCode"] += "\n" + self.include
        self.invalid(duplicate)
        missing = self.missing_include()
        missing["projectFiles"][2]["initialCode"] = self.include + missing["initialCode"]
        self.invalid(missing)
        missing = self.missing_include()
        missing["projectFiles"][0]["initialCode"] = "int sumar(int); // int doble(int);"
        self.invalid(missing)
        declaration = self.missing_declaration()
        declaration["projectFiles"][0]["initialCode"] += "\nint sumar(int);"
        self.invalid(declaration)
        declaration = self.missing_declaration()
        declaration["projectFiles"][2]["initialCode"] = "int main(){return sumar(1);}"
        self.invalid(declaration)

    def test_global_declaration_and_call_sites(self):
        for value in ("sumar(int);", "int otro(int);", "int sumar(int)", "int ritmo::sumar(int);",
                      "int sumar(int){}", "int sumar(int); int otro();", "int sumar(), otro();",
                      "int sumar(int); // nota", "int sumar(int);\n#define X", "#pragma once",
                      "int sumar(int <% %>);", "* sumar(int);", "int sumar(int\\);",
                      "int sumar(int = 3);", "int sumar(" + " " * 4096 + ");"):
            self.invalid(self.missing_declaration(), declaration=value)
        self.invalid(self.typo(), expected="sumr")
        self.invalid(self.typo(), actual="::sumr")
        self.invalid(self.typo(), actual="sumar", expected="doble")
        for content in ("// sumr(1)", 'const char* texto = "sumr(1)";', "int sumr(int);",
                        "int sumr(int n){return n;}", "void f(){ int sumr = 1; }"):
            bad = self.typo()
            bad["projectFiles"][2]["initialCode"] = self.include + content + "\nint main(){}"
            self.invalid(bad)


class U6ProjectDiagnosticTest(unittest.TestCase):
    def test_all_twelve_are_closed_new_owners_and_do_not_change_the_previous_five(self):
        self.assertEqual(12, len(SPECS))
        self.assertEqual(17, len(layout.COMPILE_DIAGNOSTICS))
        self.assertEqual(17, len({spec["diagnostic"] for spec in layout.COMPILE_DIAGNOSTICS.values()}))
        for (lesson, identity), spec in SPECS.items():
            with self.subTest(lesson=lesson, identity=identity):
                before, after = published(lesson), proposed_lesson(lesson)
                original, current = block(before, identity), block(after, identity)
                self.assertEqual({"type", "initialCode", "projectFiles", "sourceFiles"}, set(original))
                self.assertEqual(spec["before"], layout.fingerprint(original))
                self.assertEqual(dict(original, compileCheck={"diagnostic": spec["diagnostic"]}), current)
                self.assertEqual(spec, layout.validate_compile_check_contract(current))
                self.assertEqual(layout.state_fingerprint(original), layout.state_fingerprint(current))
                single = deepcopy(current)
                single.pop("projectFiles")
                with self.assertRaises(layout.LayoutError): layout.state_fingerprint(single)
                single = deepcopy(current)
                single.pop("sourceFiles")
                with self.assertRaises(layout.LayoutError): layout.state_fingerprint(single)

    def test_batch_prepare_preserves_every_family_map_response_source_and_prior_editorial_edge(self):
        for lesson in {owner for owner, _ in SPECS}:
            with self.subTest(lesson=lesson):
                before, after = published(lesson), proposed_lesson(lesson)
                self.assertEqual(layout.validate(before), layout.validate(after))
                layout.validate_transition(before, after)
                layout.check_localized_family([after, published(lesson, "en"), published(lesson, "fr")], ["es", "en", "fr"])
                for field in ("origin", "family", "current", "additions", "retired", "retirementHistory", "orderRefinements"):
                    self.assertEqual(before["stateLayout"].get(field), after["stateLayout"].get(field), field)
                for field in ("referenceAfter", "activityAfter", "compilerPuzzlesRequired"):
                    self.assertEqual(before.get(field), after.get(field), field)
                restored = deepcopy(after)
                expected_edges = []
                for (owner, identity), spec in SPECS.items():
                    if owner != lesson: continue
                    expected_edges.append({"id": identity, "beforeSha256": spec["before"],
                                           "afterSha256": layout.fingerprint(block(after, identity))})
                    block(restored, identity).pop("compileCheck")
                old_count = len(before["stateLayout"]["editorial"])
                self.assertEqual(before["stateLayout"]["editorial"], after["stateLayout"]["editorial"][:old_count])
                self.assertCountEqual(expected_edges, after["stateLayout"]["editorial"][old_count:])
                restored["stateLayout"]["editorial"] = deepcopy(before["stateLayout"]["editorial"])
                self.assertEqual(before, restored)

    def test_curricular_schema_accepts_each_pinned_project_and_never_weakens_runtime_goals(self):
        for (lesson, identity), spec in SPECS.items():
            with self.subTest(identity=identity, diagnostic=spec["diagnostic"]):
                before, after = published(lesson), proposed_lesson(lesson)
                contract.ERRORS.clear()
                contract.validate_cpp_compiler(block(after, identity), "U6 project diagnostic")
                contract.validate_lesson_state_contract(after, "U6 project diagnostic")
                self.assertEqual([], contract.ERRORS)
                _, page, item = identity.split("_")
                self.assertTrue(contract.preserves_previous_compiler(relative(lesson), int(page), int(item),
                    block(before, identity), block(after, identity), before))
                self.assertFalse(contract.preserves_previous_compiler(relative(lesson), int(page), int(item),
                    block(after, identity), block(before, identity), after))

    def test_no_changed_file_path_source_selection_or_build_input_can_borrow_the_goal(self):
        for (lesson, identity), spec in SPECS.items():
            for mode in ("initial", "file-source", "file-path", "selected-source", "file-order", "source-order",
                         "added-file", "missing-file", "output", "input", "cmake", "wrong-diagnostic"):
                bad = deepcopy(proposed_lesson(lesson))
                target = block(bad, identity)
                if mode == "initial": target["initialCode"] += "\n// changed"
                if mode == "file-source": target["projectFiles"][0]["initialCode"] += "\n// changed"
                if mode == "file-path": target["projectFiles"][0]["path"] = "different.h"
                if mode == "selected-source": target["sourceFiles"] = ["other.cpp"]
                if mode == "file-order": target["projectFiles"].reverse()
                if mode == "source-order": target["sourceFiles"] = list(reversed(target["sourceFiles"])) + ["other.cpp"]
                if mode == "added-file": target["projectFiles"].append({"path": "other.cpp", "initialCode": "int extra;"})
                if mode == "missing-file": target["projectFiles"].pop()
                if mode == "output": target["outputCheck"] = {"cases": [{"standardInput": "", "outputs": [""]}]}
                if mode == "input": target["initialStandardInput"] = ""
                if mode == "cmake": target["cmake"] = {"target": "main"}
                if mode == "wrong-diagnostic": target["compileCheck"]["diagnostic"] = "explicit-assignment"
                refresh_edge(bad, identity)
                with self.subTest(identity=identity, mode=mode), self.assertRaises(layout.LayoutError):
                    layout.validate(bad)

    def test_owner_locale_version_identity_and_full_before_after_proof_are_required(self):
        for lesson, identity in SPECS:
            for mode in ("owner", "locale", "unmapped", "v1", "identity", "edge", "before", "after"):
                bad = deepcopy(proposed_lesson(lesson))
                if mode == "owner": bad["id"] += "_other"
                if mode == "locale": bad["stateLayout"]["locale"] = "fr"
                if mode == "unmapped": bad.pop("stateLayout")
                if mode == "v1":
                    bad["stateLayout"] = {key: value for key, value in bad["stateLayout"].items() if key in {"origin", "current"}}
                    bad["stateLayout"]["version"] = 1
                if mode == "identity":
                    ids = next(record["blocks"] for record in bad["stateLayout"]["current"] if identity in record["blocks"])
                    first = ids.index(identity)
                    ids[first], ids[first - 1] = ids[first - 1], ids[first]
                if mode == "edge": bad["stateLayout"]["editorial"] = [item for item in bad["stateLayout"]["editorial"] if item["id"] != identity]
                if mode in {"before", "after"}:
                    proof = next(item for item in reversed(bad["stateLayout"]["editorial"]) if item["id"] == identity)
                    proof[mode + "Sha256"] = "0" * 64
                with self.subTest(identity=identity, mode=mode), self.assertRaises(layout.LayoutError): layout.validate(bad)

    def test_published_goals_cannot_be_removed_replaced_or_lost_from_retirement_history(self):
        for lesson, identity in SPECS:
            current = proposed_lesson(lesson)
            with self.subTest(identity=identity), self.assertRaises(layout.LayoutError):
                layout.validate_transition(current, published(lesson))
            for mode in ("remove", "replace"):
                bad = deepcopy(current)
                if mode == "remove": block(bad, identity).pop("compileCheck")
                else: block(bad, identity)["compileCheck"]["diagnostic"] = "const-member-call"
                family = {"es": current, "en": published(lesson, "en"), "fr": published(lesson, "fr")}
                with self.subTest(identity=identity, mode=mode), self.assertRaises(layout.LayoutError):
                    layout.prepare_v2(bad, "es", family, current)
            retired = layout.retire(current, ["block_0000_0000"])
            layout.validate_transition(current, retired)
            bad = deepcopy(retired)
            block(bad, identity).pop("compileCheck")
            with self.assertRaises(layout.LayoutError): layout.validate(bad)


if __name__ == "__main__":
    unittest.main()
