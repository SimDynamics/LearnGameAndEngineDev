"""Author real edition projects in memory. Generated copies are only for Windows QA."""
from copy import deepcopy
import json
from pathlib import Path
import sys
import unittest

import course_edition
import publication_history
import stable_state_layout as layout
import validar_json_programacion as validator


LESSON = (Path(__file__).resolve().parents[2] / "app/src/main/assets/content/es/programming"
          / "cpp_fundamentals/edition_es_1__funciones_y_contratos/lesson_declaraciones_y_firmas.json")
CASES = (
    ("block_0014_0014", "diagnostico_enlace",
     dict(diagnostic="project-unselected-definition", source="diferencia.cpp", symbol="diferencia",
          explanation="Falta enlazar la definición de diferencia(int, int) que contiene diferencia.cpp.")),
    ("block_0015_0014", "diagnostico_retorno",
     dict(diagnostic="project-conflicting-return", source="diferencia.cpp", symbol="diferencia",
          actual="double", expected="int", explanation="La cabecera declara int y la definición usa double.")),
    ("block_0017_0012", "diagnostico_cabecera",
     dict(diagnostic="project-missing-header", source="main.cpp",
          actual="diferencia_ausente.h", expected="diferencia.h",
          explanation="La inclusión solicita diferencia_ausente.h. El archivo disponible es diferencia.h.")),
)


def fixtures():
    source = json.loads(LESSON.read_text(encoding="utf-8"))
    published = layout._blocks(source)
    authored = deepcopy(source)
    plan = authored["stateLayout"]["current"]
    pages, links = [], []
    for n, (owner, identity, check) in enumerate(CASES):
        repair = published[owner]
        diagnostic = deepcopy(repair)
        del diagnostic["outputCheck"]
        diagnostic["compileCheck"] = deepcopy(check)
        if identity in published:
            # Once Work publishes the editors, exercise the real contracts.
            diagnostic = published[identity]
        pages.append({"blocks": [diagnostic, repair]})
        links.append({"activity": f"block_{n:04d}_0001", "requires": [f"block_{n:04d}_0000"]})
        if identity in published:
            continue
        row = next(i for i, p in enumerate(plan) if owner in p["blocks"])
        col = plan[row]["blocks"].index(owner)
        plan[row]["blocks"].insert(col, identity)
        authored["pages"][row]["blocks"].insert(col, diagnostic)
        authored["activityAfter"].append({"activity": owner, "requires": [identity]})
    revised = (publication_history.revise(source, authored, plan, {}, {}, layout.state_fingerprint)
               if authored != source else source)
    layout.validate_transition(source, revised)
    pages.append({"blocks": [{"type": "paragraph", "text": "Fin de la comprobación."}]})
    isolated = course_edition.prepare_edition_lesson({
        "id": source["id"].rsplit("__", 1)[0] + "__prueba_diagnosticos",
        "title": "Diagnósticos de proyecto", "pages": pages, "compilerPuzzlesRequired": True,
        "activityAfter": links}, source["courseEdition"])
    return source, revised, isolated


def revise(document, edit):
    draft = deepcopy(document)
    edit(draft["pages"][0]["blocks"][0])
    result = publication_history.revise(document, draft, draft["stateLayout"]["current"],
                                        {}, {}, layout.state_fingerprint)
    layout.validate_transition(document, result)
    return result


def rename(block):
    for item in block["projectFiles"]:
        item["path"] = item["path"].replace("diferencia", "resta")
        item["initialCode"] = item["initialCode"].replace("diferencia", "resta")
    block["initialCode"] = block["initialCode"].replace("diferencia", "resta")
    block["compileCheck"].update(source="resta.cpp", symbol="resta",
                                 explanation="Falta la definición de resta.")
    block["projectFiles"].append({"path": "extra.cpp", "initialCode": "int extra() { return 1; }\n"})
    block["sourceFiles"].append("extra.cpp")


class DiagnosticPublication(unittest.TestCase):
    def test_new_and_revised(self):
        source, revised, document = fixtures()
        for n, (owner, identity, _) in enumerate(CASES):
            self.assertEqual(layout._blocks(source)[owner], layout._blocks(revised)[owner])
            block = document["pages"][n]["blocks"][0]
            self.assertEqual(block, layout._blocks(revised)[identity])
            start = len(validator.ERRORS)
            validator.validate_cpp_compiler(block, identity, document=document, position=(n, 0))
            self.assertEqual(validator.ERRORS[start:], [])
        revise(document, rename)

    def test_no_unrelated_control(self):
        _, _, doc = fixtures()
        for n, changes in [(0, {"source": "main.cpp"}), (0, {"symbol": "otra"}),
                           (1, {"actual": "float"}), (1, {"expected": "double"}),
                           (2, {"actual": "otro.h"}), (2, {"expected": "ausente.h"}),
                           (2, {"expected": "../f.h"}), (2, {"symbol": "otro"}),
                           (1, {"explanation": " "}), (0, {"diagnostic": "u6-difference-unselected-definition"})]:
            with self.subTest(changes=changes), self.assertRaises(ValueError):
                block = deepcopy(doc["pages"][n]["blocks"][0])
                block["compileCheck"].update(changes)
                layout.validate_compile_check_contract(block)
        for field in ("outputCheck", "initialStandardInput", "cmake"):
            with self.assertRaises(ValueError):
                layout.validate_compile_check_contract({**doc["pages"][0]["blocks"][0], field: {}})
        for name in ("DIFERENCIA.H", "aux.h", "../ausente.h"):
            with self.subTest(name=name), self.assertRaises(ValueError):
                block = deepcopy(doc["pages"][2]["blocks"][0])
                block["compileCheck"]["actual"] = name
                main = next(f for f in block["projectFiles"] if f["path"] == "main.cpp")
                main["initialCode"] = main["initialCode"].replace("diferencia_ausente.h", name)
                layout.validate_compile_check_contract(block)


if __name__ == "__main__" and len(sys.argv) == 3 and sys.argv[1] == "--fixtures":
    folder = Path(sys.argv[2])
    folder.mkdir(parents=True, exist_ok=True)
    original, full, small = fixtures()
    edited = revise(small, lambda block: block["compileCheck"].update(explanation="Se omitió la definición de diferencia."))
    changed = revise(edited, rename)
    for name, doc in (("original", original), ("full", full), ("small", small),
                      ("edited", edited), ("changed", changed)):
        (folder / (name + ".json")).write_text(json.dumps(doc, ensure_ascii=False), encoding="utf-8")
elif __name__ == "__main__":
    unittest.main()
