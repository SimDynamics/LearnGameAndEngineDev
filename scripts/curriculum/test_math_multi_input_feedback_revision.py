"""Published numeric tables keep their evaluation across mixed text revisions."""
from copy import deepcopy
import json
from pathlib import Path
import sys
import unittest

import stable_state_layout as layout
import validar_json_programacion as contract

OWNER = "block_0000_0000"
COURSE = "cpp_fundamentals"
RELATIVE = ("app/src/main/assets/content/es/programming/cpp_fundamentals/"
            "qa/lesson_numeric_table.json")


def fixture():
    ids = [f"r{row}c{col}" for row in range(1, 4) for col in range(1, 4)]
    response = dict(id="table", type="math_multi_input", label="Cantidades",
                    layout="table", headers=["Inventario", "Índice", "Primera caja", "Última caja"],
                    rows=[[inventory] + [{"field": f"r{row}c{col}"} for col in range(1, 4)]
                          for row, inventory in enumerate(("{6}", "{6, 6}", "{6, 2, 1}"), 1)],
                    fields=[dict(id=id_, type="numeric", label=id_, keyboard="NUMERIC")
                            for id_ in ids],
                    validator=dict(type="fields", fields={
                        id_: dict(type="numeric", expected=str(value))
                        for id_, value in zip(ids, [0, 5, 5, 1, 6, 5, 2, 6, 0])}))
    block = dict(type="math_puzzle", schemaVersion=1, id="qa_table",
                 prompt="Completa la tabla.", representations=[], tools=[],
                 responses=[response], feedback=dict(correct="Bien.", incorrect="Revisa."))
    raw = dict(id="cpp_fundamentals__qa__numeric_table", title="Tabla QA",
               pages=[dict(blocks=[block]), dict(blocks=[dict(type="paragraph", text="Siguiente.")])])
    before = layout.prepare_v2(raw, "es", {"es": raw})
    # The published table declares every possible feedback source, as the
    # semantic contract requires. Unmarked labels are explicit prose.
    before["textSemantics"] = {"version": 1, "fields": [
        layout.text_semantics.make_field(before, OWNER, path, [])
        for path in layout.text_semantics.public_text_fields(block)]}
    layout.validate(before)
    # Exercise the composition with an already published /prompt archive.
    before = layout.revise_math_prompt_editorial(
        before, OWNER, "Completa cada fila.", spans=[])
    return before


def block(document):
    return layout._blocks(document)[OWNER]


def edit(text, token):
    return {"text": text, "spans": [layout.text_semantics.select(text, token, "data", reading="natural")]}


def revision(before, second=False, *, captions=False):
    if second:
        edits = {"/prompt": {"text": "Completa las nueve celdas.", "spans": []},
                 "/feedback/correct": edit("Acierto final: 5.\n\nCada fila conserva su registro.", "5"),
                 "/feedback/incorrect": edit("Error final: 3.\n\nConsulta la primera cantidad.", "3")}
    else:
        edits = {"/feedback/correct": edit("Acierto inicial: 5.\n\nComprueba el registro.", "5"),
                 "/feedback/incorrect": edit("Error inicial: 3.\n\nComprueba el inicio.", "3")}
    if captions:
        if not second:
            edits["/prompt"] = {"text": "Completa cada inventario.", "spans": []}
        for column, (box, origin) in enumerate((("primera", "la última"), ("última", "esa")), 2):
            heading = (f"Piezas restantes en la {box} caja después de retirar una pieza de {origin} caja"
                       if second else f"Piezas restantes en la {box} caja")
            edits[f"/responses/0/headers/{column}"] = edit(heading, box)
            for row in range(3):
                index = row * 3 + column - 1
                label = f"Inventario {row + 1}. {heading}"
                edits[f"/responses/0/fields/{index}/label"] = edit(label, str(row + 1))
    return layout.revise_math_text_editorial(before, OWNER, edits)


def compatible(before, after):
    return contract.preserves_previous_exercise(
        RELATIVE, 0, 0, block(before), block(after), previous_document=before,
        current_document=after, course_id=COURSE)


class MathMultiInputFeedbackRevisionTests(unittest.TestCase):
    def test_aligned_mixed_edits_use_the_published_owner_and_its_semantics(self):
        before = fixture()
        first = revision(before, captions=True)
        second = revision(first, second=True, captions=True)
        feedback = revision(before)
        for previous, current in ((before, first), (first, second), (before, second),
                                  (feedback, revision(feedback, second=True, captions=True))):
            reopened = json.loads(json.dumps(current))
            aligned = layout.align_for_previous_validation(previous, reopened)
            self.assertTrue(contract.preserves_aligned_exercise(
                RELATIVE, 0, 0, block(previous), block(aligned),
                previous_document=previous, current_document=reopened, course_id=COURSE))
            self.assertEqual(layout.original_projection(previous), layout.original_projection(reopened))
            self.assertEqual(layout.lineage(previous), layout.lineage(reopened))
            self.assertEqual(layout.validate(previous), layout.validate(reopened))
            self.assertEqual(len(reopened["stateLayout"]["mathTextRevisions"]), 11)
            forged = deepcopy(block(aligned))
            forged["responses"][0]["fields"].reverse()
            self.assertFalse(contract.preserves_aligned_exercise(
                RELATIVE, 0, 0, block(previous), forged,
                previous_document=previous, current_document=reopened, course_id=COURSE))

    def test_repeated_prompt_with_first_feedback_matches_course_validation(self):
        before = fixture()
        revised = revision(before, second=True)
        aligned = layout.align_for_previous_validation(before, revised)
        self.assertTrue(contract.preserves_aligned_exercise(
            RELATIVE, 0, 0, block(before), block(aligned),
            previous_document=before, current_document=revised, course_id=COURSE))

    def test_successive_feedback_and_prompt_edits_keep_the_original_table(self):
        before = fixture()
        first = revision(before)
        second = revision(first, second=True)
        for old, new in ((before, first), (first, second), (before, second)):
            layout.validate_transition(old, new)
            self.assertEqual(layout.validate(old), layout.validate(new))
            self.assertEqual(layout.original_projection(old), layout.original_projection(new))
            self.assertEqual(layout.lineage(old), layout.lineage(new))
            self.assertTrue(compatible(old, new))
            self.assertEqual(block(old)["responses"], block(new)["responses"])
            for field in ("origin", "family", "current", "additions"):
                self.assertEqual(old["stateLayout"][field], new["stateLayout"][field])
        entries = second["stateLayout"]["mathTextRevisions"]
        self.assertEqual(["/prompt", "/feedback/correct", "/feedback/incorrect"],
                         [entry["field"] for entry in entries])
        self.assertEqual(first["stateLayout"]["mathTextRevisions"], entries)
        self.assertEqual(before["stateLayout"]["mathTextRevisions"], entries[:1])
        self.assertEqual(1, len({entry["rawJson"] for entry in entries}))
        fields = layout.text_semantics.validate(second)[OWNER]
        for path in ("/feedback/correct", "/feedback/incorrect"):
            self.assertIn("\n\n", fields[path]["source"])
            self.assertEqual(1, len(fields[path]["spans"]))
        reopened = json.loads(json.dumps(second, ensure_ascii=False))
        layout.validate_transition(first, reopened)

    def test_feedback_archive_does_not_authorize_evaluation_or_cell_edits(self):
        before = fixture()
        after = revision(before)
        changes = {
            "expected": lambda b: b["responses"][0]["validator"]["fields"]["r1c1"].update(expected="4"),
            "id": lambda b: b["responses"][0].update(id="other"),
            "row": lambda b: b["responses"][0]["rows"][0][1].update(field="r1c2"),
            "label": lambda b: b["responses"][0]["fields"][0].update(label="Otra celda"),
            "keyboard": lambda b: b["responses"][0]["fields"][0].update(keyboard="TEXT"),
        }
        for name, change in changes.items():
            with self.subTest(name=name):
                bad = deepcopy(after)
                change(block(bad))
                bad["stateLayout"]["editorial"][-1]["afterSha256"] = layout.fingerprint(block(bad))
                with self.assertRaises(layout.LayoutError):
                    layout.validate(bad)
                self.assertFalse(compatible(before, bad))
        for path in ("/responses/0/validator/fields/r1c1/expected",
                     "/responses/0/fields/0/id", "/responses/0/options/0/label",
                     "/responses/0/headers/01", "/responses/0/headers/4",
                     "/responses/0/fields/9/label", "/responses/0/rows/0/0"):
            with self.subTest(path=path), self.assertRaises(layout.LayoutError):
                layout.revise_math_text_editorial(before, OWNER, {path: {"text": "4", "spans": []}})

    def test_feedback_must_have_a_valid_nonblank_authored_source(self):
        before = fixture()
        for text in ("", "   ", None):
            with self.subTest(text=text), self.assertRaises(layout.LayoutError):
                layout.revise_math_text_editorial(before, OWNER,
                    {"/feedback/correct": {"text": text, "spans": []}})
        first = revision(before)
        with self.assertRaises(layout.LayoutError):
            layout.revise_math_text_editorial(first, OWNER,
                {"/feedback/correct": {"text": "Sin marcado.", "spans": []}})


def export(output):
    output.mkdir(parents=True, exist_ok=True)
    before = fixture()
    first = revision(before, captions=True)
    second = revision(first, second=True, captions=True)
    tampered = deepcopy(second)
    block(tampered)["responses"][0]["validator"]["fields"]["r1c1"]["expected"] = "4"
    tampered["stateLayout"]["editorial"][-1]["afterSha256"] = layout.fingerprint(block(tampered))
    for name, document in (("before", before), ("first", first), ("second", second),
                           ("tampered", tampered)):
        (output / f"{name}.json").write_text(
            json.dumps(document, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "--output-dir":
        export(Path(sys.argv[2]))
    else:
        unittest.main()
