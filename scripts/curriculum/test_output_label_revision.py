"""Authenticated prediction labels: immutable program values and saved epochs."""
from contextlib import redirect_stderr, redirect_stdout
from copy import deepcopy
import io
import json
from pathlib import Path
import sys
import subprocess
import tempfile
import unittest
from unittest.mock import patch

import output_label_fixture_source as fixture
import output_label_revision as labels
import stable_state_layout as layout
import validar_json_programacion as curricular

OWNER = fixture.IDENTITY
REPLACEMENT = "Plazas usadas al inicio: "


def literal_index(block, label="Antes: "):
    return layout.code_format._cpp_tokens(block["code"]).index('literal:"' + label + '"')


def simple_block():
    return {"type": "output_prediction", "language": "cpp",
            "question": "Escribe el resultado.", "explanation": "La copia conserva tres.",
            "reviewFeedback": "Comprueba el orden.",
            "code": '#include <iostream>\nint main() { int antes = 3; std::cout << "Antes: " << antes; }\n',
            "answers": ["Antes: 3"]}


def simple_lesson(block=None):
    value = {"id": "cpp_fundamentals__qa_output__prediccion", "title": "QA",
             "pages": [{"blocks": [simple_block() if block is None else block]}]}
    return layout.prepare_v2(value, "es", {"es": value})


class OutputLabelLexicalTests(unittest.TestCase):
    def test_exact_physical_substitution_preserves_grading_contract(self):
        original = simple_block()
        original["outputComparison"] = "trimmed"
        result = labels.revise_block(original, literal_index(original), REPLACEMENT, 0)
        expected = deepcopy(original)
        expected["code"] = original["code"].replace('"Antes: "', '"' + REPLACEMENT + '"')
        expected["answers"] = [REPLACEMENT + "3"]
        self.assertEqual(result, expected)
        self.assertEqual(original["answers"], ["Antes: 3"])
        self.assertEqual(result["outputComparison"], "trimmed")

    def test_line_endings_and_answer_variants_remain_verbatim(self):
        original = simple_block()
        original["answers"] = ["Antes: 3\r\n", "Antes: 3\n", "Antes: 3"]
        result = labels.revise_block(original, literal_index(original), REPLACEMENT, 0)
        self.assertEqual(result["answers"], [REPLACEMENT + "3\r\n", REPLACEMENT + "3\n", REPLACEMENT + "3"])
        empty = deepcopy(original)
        empty["answers"] = ["Antes: \r\n"]
        with self.assertRaises(labels.OutputLabelRevisionError):
            labels.revise_block(empty, literal_index(empty), REPLACEMENT, 0)

    def test_rejects_wrong_types_indices_labels_and_line(self):
        block = simple_block()
        index = literal_index(block)
        arguments = [
            (True, REPLACEMENT, 0), (float(index), REPLACEMENT, 0),
            (-1, REPLACEMENT, 0), (len(layout.code_format._cpp_tokens(block["code"])), REPLACEMENT, 0),
            (index, REPLACEMENT, True), (index, REPLACEMENT, 1), (index, REPLACEMENT, -1),
            (index, REPLACEMENT, 1_000_001), (index, None, 0),
            (index, "Antes: ", 0), (index, "Plazas: 7", 0),
            (index, " Plazas: ", 0), (index, "Plazas : ", 0),
            (index, "Plazas3: ", 0), (index, "Plazas\nusadas: ", 0),
            (index, 'Plazas"usadas: ', 0), (index, "Plazas\\usadas: ", 0),
            (index, "Plazas: usadas: ", 0), (index, "Plazas\0usadas: ", 0)]
        for args in arguments:
            with self.subTest(args=args), self.assertRaises(labels.OutputLabelRevisionError):
                labels.revise_block(block, *args)

    def test_rejects_non_output_literals_and_ambiguous_sources(self):
        statements = [
            'const char* label = "Antes: "; std::cout << label << antes;',
            'std::cout << R"(Antes: )" << antes;',
            'std::cout << u8"Antes: " << antes;',
            'std::cout << "Antes: "_tag << antes;',
            'std::cout << "Antes: " "extra" << antes;',
            'std::cout << "Antes: " << antes; std::cout << "Antes: " << antes;',
            'std::cout << "Antes: " << antes; // Antes: ',
            'std::cout << "Antes: " << antes; // Plazas usadas al inicio: ',
            'std::cout << "Antes: ";',
            'std::cerr << "Antes: " << antes;']
        for statement in statements:
            block = simple_block()
            block["code"] = '#include <iostream>\nint main() { int antes = 3; ' + statement + '\n}\n'
            tokens = layout.code_format._cpp_tokens(block["code"])
            target = next(i for i, token in enumerate(tokens) if token.startswith("literal:"))
            with self.subTest(statement=statement), self.assertRaises(labels.OutputLabelRevisionError):
                labels.revise_block(block, target, REPLACEMENT, 0)

    def test_rejects_macros_splices_and_mismatched_answer_prefixes(self):
        for prefix in ('#define cout hidden\n', '#pragma message("x")\n', '#include HEADER\n'):
            block = simple_block()
            block["code"] = prefix + block["code"]
            with self.subTest(prefix=prefix), self.assertRaises(labels.OutputLabelRevisionError):
                labels.revise_block(block, literal_index(block), REPLACEMENT, 0)
        for answer in ("Despues: 3", "Antes: ", "Antes: 3\nAntes: 3", "Antes: 3\nPlazas usadas al inicio: 8"):
            block = simple_block()
            block["answers"] = [answer]
            with self.subTest(answer=answer), self.assertRaises(labels.OutputLabelRevisionError):
                labels.revise_block(block, literal_index(block), REPLACEMENT, 0)
        for ending in ("\\\n", "\\\r\n"):
            block = simple_block()
            block["code"] = block["code"].replace("int main", ending + "int main")
            with self.subTest(ending=ending), self.assertRaises(labels.OutputLabelRevisionError):
                labels.revise_block(block, literal_index(block), REPLACEMENT, 0)


class OutputLabelPublicationTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.original = json.loads(fixture.historical_bytes())
        cls.block = layout._blocks(cls.original)[OWNER]
        cls.index = literal_index(cls.block)
        cls.candidate = layout.revise_output_label(cls.original, OWNER, cls.index, REPLACEMENT, 1)
        mapping = layout.validate(cls.original)
        cls.visible = next(position for position in mapping
                           if cls.original["stateLayout"]["current"][position[0]]["blocks"][position[1]] == OWNER)
        cls.slot = mapping[cls.visible]

    def test_pinned_real_prediction_and_full_history_are_preserved(self):
        before, after = fixture.candidate()
        self.assertEqual(before, self.original)
        self.assertEqual(after, self.candidate)
        self.assertEqual(layout._blocks(after)[OWNER]["answers"], [fixture.AFTER_ANSWER])
        self.assertEqual(layout.validate(after), layout.validate(before))
        for field in ("origin", "family", "current", "additions", "retired", "retirementHistory"):
            self.assertEqual(after["stateLayout"].get(field), before["stateLayout"].get(field))
        self.assertEqual(after["textSemantics"], before["textSemantics"])
        self.assertEqual(after["stateLayout"]["editorial"][:-1], before["stateLayout"]["editorial"])
        self.assertNotIn("outputComparison", layout._blocks(after)[OWNER])

    def test_general_curricular_validator_binds_real_path_and_storage(self):
        after = layout._blocks(self.candidate)[OWNER]
        self.assertTrue(curricular.preserves_previous_exercise(
            fixture.RELATIVE, *self.slot, self.block, after,
            previous_document=self.original, current_document=self.candidate))
        for path, slot, old, current in (
                (fixture.RELATIVE.replace("cpp_fundamentals", "programming_practice_tools"), self.slot, self.block, after),
                (fixture.RELATIVE, (self.slot[0], self.slot[1] + 1), self.block, after),
                (fixture.RELATIVE, self.slot, {**self.block, "answers": ["inventada"]}, after),
                (fixture.RELATIVE, self.slot, self.block, {**after, "answers": ["inventada"]})):
            with self.subTest(path=path, slot=slot):
                self.assertFalse(curricular.preserves_output_label_revision(
                    path, *slot, old, current, previous_document=self.original,
                    current_document=self.candidate))

    def test_full_source_answer_values_and_order_cannot_change(self):
        mutations = [
            lambda b: b.update(code=b["code"].replace("usados + 4", "usados + 5")),
            lambda b: b.update(code=b["code"].replace("int usados = 3", "int usados = 4")),
            lambda b: b.update(code=b["code"].replace("libres > 0", "libres >= 0")),
            lambda b: b.update(code=b["code"].replace("    return 0;", "  return 0;")),
            lambda b: b.update(answers=[fixture.AFTER_ANSWER.replace("4", "5")]),
            lambda b: b.update(answers=["\n".join(reversed(fixture.AFTER_ANSWER.split("\n")))]),
            lambda b: b.update(answers=[fixture.AFTER_ANSWER, fixture.BEFORE_ANSWER]),
            lambda b: b.update(outputComparison="exact"),
        ]
        for mutation in mutations:
            changed = deepcopy(self.candidate)
            mutation(layout._blocks(changed)[OWNER])
            with self.subTest(mutation=mutation), self.assertRaises(layout.LayoutError):
                layout.validate(changed)

    def test_forged_or_incomplete_revision_packets_are_rejected(self):
        for key, value in (
                ("id", "block_0000_0000"), ("literalIndex", self.index - 1),
                ("literalIndex", True), ("answerLine", True), ("editorialIndex", 1.0),
                ("answerLine", 0), ("replacement", "Inventadas: "),
                ("historySha256", "0" * 64), ("beforeSha256", "0" * 64),
                ("afterSha256", "0" * 64), ("unknown", 1)):
            changed = deepcopy(self.candidate)
            changed["stateLayout"]["outputLabelRevisions"][0][key] = value
            with self.subTest(key=key, value=value), self.assertRaises(layout.LayoutError):
                layout.validate(changed)
        changed = deepcopy(self.candidate)
        del changed["stateLayout"]["outputLabelRevisions"]
        with self.assertRaises(layout.LayoutError):
            layout.validate(changed)

    def test_changed_archive_cannot_forge_program_values_with_new_hashes(self):
        changed = deepcopy(self.candidate)
        item = changed["stateLayout"]["outputLabelRevisions"][0]
        item["block"]["code"] = item["block"]["code"].replace("usados + 4", "usados + 5")
        endpoint = layout._output_label_after(item)
        active = layout._blocks(changed)[OWNER]
        active.clear()
        active.update(endpoint)
        item["beforeSha256"], item["afterSha256"] = layout.fingerprint(item["block"]), layout.fingerprint(endpoint)
        changed["stateLayout"]["editorial"][item["editorialIndex"]] = {
            key: item[key] for key in ("id", "beforeSha256", "afterSha256")}
        with self.assertRaises(layout.LayoutError):
            layout.validate(changed)

    def prose(self, document, field, sentence):
        source = layout._blocks(document)[OWNER][field]
        spans = next(item["spans"] for item in document["textSemantics"]["fields"]
                     if item["block"] == OWNER and item["path"] == "/" + field)
        return layout.revise_ordinary_editorial(document, OWNER, {
            field: {"text": source + sentence, "spans": deepcopy(spans)}})

    def test_multiple_labels_with_interleaved_authored_prose(self):
        middle = self.prose(self.candidate, "question", " Conserva el orden indicado.")
        revised = layout.revise_output_label(
            middle, OWNER, self.index, "Plazas ocupadas al comienzo: ", 1)
        final = self.prose(revised, "explanation", " La copia inicial permanece intacta.")
        layout.validate_transition(self.original, final)
        layout.validate_transition(self.candidate, final)
        self.assertEqual(len(final["stateLayout"]["outputLabelRevisions"]), 2)
        self.assertEqual(sum("outputLabelProse" in proof for proof in final["stateLayout"]["editorial"]), 2)
        self.assertTrue(curricular.preserves_previous_exercise(
            fixture.RELATIVE, *self.slot, self.block, layout._blocks(final)[OWNER],
            previous_document=self.original, current_document=final))
        projected = layout._historical_output_label_contract(final, OWNER, layout._blocks(final)[OWNER])
        self.assertEqual(projected["code"], self.block["code"])
        self.assertEqual(projected["answers"], self.block["answers"])
        self.assertEqual(projected["explanation"], layout._blocks(final)[OWNER]["explanation"])

    def test_later_question_and_guide_use_one_complete_prose_archive(self):
        block = layout._blocks(self.candidate)[OWNER]
        requested = {}
        for field, suffix in (("question", " Revisa ambos renglones."),
                              ("reviewFeedback", " Mantén el orden escrito.")):
            spans = next(item["spans"] for item in self.candidate["textSemantics"]["fields"]
                         if item["block"] == OWNER and item["path"] == "/" + field)
            requested[field] = {"text": block[field] + suffix, "spans": deepcopy(spans)}
        result = layout.revise_ordinary_editorial(self.candidate, OWNER, requested)
        edge = result["stateLayout"]["editorial"][-1]
        self.assertIn("outputLabelProse", edge)
        self.assertNotIn("reviewRevision", edge)
        self.assertEqual(edge["reviewPaths"], ["/reviewFeedback"])
        layout.validate_transition(self.original, result)

    def test_prose_round_trip_cannot_hide_changed_code_or_answer(self):
        for field, replacement in (("answers", ["Inventada: 9"]), ("code", "int main() {}")):
            changed = deepcopy(self.candidate)
            before = deepcopy(layout._blocks(changed)[OWNER])
            middle = deepcopy(before)
            middle[field] = replacement
            history = changed["stateLayout"]["editorial"]
            history.extend([
                {"id": OWNER, "beforeSha256": layout.fingerprint(before), "afterSha256": layout.fingerprint(middle)},
                {"id": OWNER, "beforeSha256": layout.fingerprint(middle), "afterSha256": layout.fingerprint(before),
                 "returnTo": {"revision": len([p for p in history if p["id"] == OWNER]),
                              "historySha256": "0" * 64, "previousBlock": middle}}])
            with self.subTest(field=field), self.assertRaises(layout.LayoutError):
                layout.validate(changed)

    def test_metadata_append_only_and_semantics_cannot_be_repainted(self):
        after = self.prose(self.candidate, "question", " Conserva cada valor.")
        malformed = deepcopy(after)
        malformed["stateLayout"]["outputLabelRevisions"] = []
        with self.assertRaises(layout.LayoutError):
            layout.validate_transition(self.candidate, malformed)
        changed = deepcopy(self.candidate)
        marker = next(x for x in changed["textSemantics"]["fields"]
                      if x["block"] == OWNER and x["path"] == "/question")
        marker["spans"] = []
        with self.assertRaises(layout.LayoutError):
            layout.validate_transition(self.original, changed)

    def test_cli_authors_exclusively_into_a_new_qa_file(self):
        with tempfile.TemporaryDirectory(prefix="lgaed-output-label-cli-") as temporary:
            folder = Path(temporary)
            source = folder / "source.json"
            target = folder / "candidate.json"
            raw = fixture.json_bytes(self.original)
            source.write_bytes(raw)
            arguments = ["stable_state_layout.py", "revise-output-label", str(source),
                         "--previous", str(source), "--output", str(target),
                         "--identity", OWNER, "--literal-index", str(self.index),
                         "--answer-line", "1", "--replacement", REPLACEMENT]
            with patch.object(sys, "argv", arguments), redirect_stdout(io.StringIO()):
                layout.main()
            self.assertEqual(json.loads(target.read_bytes()), self.candidate)
            self.assertEqual(source.read_bytes(), raw)
            with patch.object(sys, "argv", arguments), redirect_stderr(io.StringIO()), \
                    self.assertRaises(SystemExit) as error:
                layout.main()
            self.assertEqual(error.exception.code, 1)
            self.assertEqual(source.read_bytes(), raw)

    def test_prior_source_format_and_later_prose_keep_compatible_contracts(self):
        before = simple_lesson()
        owner = before["stateLayout"]["current"][0]["blocks"][0]
        formatted = deepcopy(before)
        layout._blocks(formatted)[owner]["code"] = layout._blocks(formatted)[owner]["code"].replace(
            "int main() { int", "int main() {\n    int")
        formatted = layout.prepare_v2(formatted, "es", {"es": before}, before)
        changed = layout.revise_output_label(formatted, owner,
                                            literal_index(layout._blocks(formatted)[owner]), REPLACEMENT, 0)
        layout.validate_transition(before, changed)
        later = layout.revise_ordinary_editorial(changed, owner, {
            "question": {"text": "Escribe la salida y conserva el rótulo.", "spans": []}})
        layout.validate_transition(formatted, later)

    def test_real_retirement_snapshots_before_format_keep_their_original_epoch(self):
        formatted = deepcopy(self.original)
        block = layout._blocks(formatted)[OWNER]
        block["code"] = block["code"].replace("    return 0;", "  return 0;")
        formatted = layout.prepare_v2(formatted, "es", {"es": self.original}, self.original)
        changed = layout.revise_output_label(formatted, OWNER,
                                            literal_index(layout._blocks(formatted)[OWNER]), REPLACEMENT, 1)
        layout.validate_transition(self.original, changed)
        self.assertEqual(changed["stateLayout"]["retirementHistory"],
                         self.original["stateLayout"]["retirementHistory"])

    def run_cli(self, document, before=None):
        before = self.original if before is None else before
        # Later baselines below are explicit authored QA publications.
        base_ref = fixture.COMMIT if before == self.original else "f" * 40
        # A three-file QA content fixture, never a repository clone. The two
        # control indexes only select this exact immutable lesson and edition.
        # All publication, edition, alignment and curricular validators remain
        # real. Only the Git transport reads the already authenticated bytes.
        with tempfile.TemporaryDirectory(prefix="output-label-course-cli-") as directory:
            root = Path(directory).resolve()
            asset = Path(fixture.RELATIVE)
            folder = asset.parent
            unit_id = document["id"].rsplit("__", 1)[0]
            unit_title = "QA: rótulo de salida de U3L7"
            course = {
                "id": "cpp_fundamentals", "title": "QA del validador curricular",
                "courseEdition": deepcopy(document["courseEdition"]),
                "units": [{"id": unit_id, "title": unit_title, "number": 1}]}
            unit = {
                "courseId": "cpp_fundamentals", "unitId": unit_id, "title": unit_title,
                "courseEdition": deepcopy(document["courseEdition"]),
                "lessons": [{"id": document["id"], "title": document["title"], "number": 1}]}
            encode = lambda value: json.dumps(value, ensure_ascii=False, allow_nan=False).encode("utf-8")
            course_path = (folder.parent / "course_cpp_fundamentals.json").as_posix()
            unit_path = (folder / f"unit_{folder.name}.json").as_posix()
            baseline = {
                fixture.RELATIVE: fixture.json_bytes(before),
                course_path: encode(course), unit_path: encode(unit)}
            for relative, raw in baseline.items():
                path = root / relative
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(encode(document) if relative == fixture.RELATIVE else raw)
            (root / ".git").write_text("QA Git transport marker; no repository.\n", encoding="utf-8")
            requests = set()

            def git_run(command, **kwargs):
                self.assertEqual(Path(kwargs["cwd"]).resolve(), root)
                command = list(command)
                base = base_ref
                if command == ["git", "rev-parse", "--verify", "--end-of-options", base + "^{commit}"]:
                    kind, raw = "resolve", (base + "\n").encode("ascii")
                elif command == ["git", "ls-tree", "-r", "--name-only", "-z", base,
                                 "--", layout.CONTENT_DIRECTORY]:
                    kind, raw = "paths", ("\0".join(baseline) + "\0").encode("utf-8")
                elif command == ["git", "grep", "-l", "-z", "-F", '"stateLayout"', base,
                                 "--", layout.CONTENT_DIRECTORY]:
                    kind, raw = "maps", (base + ":" + fixture.RELATIVE + "\0").encode("utf-8")
                elif (len(command) in (3, 4) and command[:2] == ["git", "show"]
                      and (len(command) == 3 or command[3] == "--")
                      and command[2].startswith(base + ":")):
                    relative = command[2][len(base) + 1:]
                    self.assertIn(relative, baseline)
                    kind, raw = "show:" + relative, baseline[relative]
                else:
                    raise AssertionError(f"Unexpected QA Git request: {command}")
                requests.add(kind)
                as_text = kwargs.get("text") or kwargs.get("encoding")
                return subprocess.CompletedProcess(command, 0,
                    raw.decode("utf-8") if as_text else raw, "" if as_text else b"")

            output = io.StringIO()
            with (patch.object(curricular, "ROOT", root),
                  patch.object(curricular, "CONTENT", root / folder.parent),
                  patch.object(curricular, "ERRORS", []),
                  patch.object(subprocess, "run", side_effect=git_run),
                  patch.object(subprocess, "check_output",
                                    side_effect=lambda *args, **kwargs: git_run(*args, **kwargs).stdout),
                  redirect_stdout(output), redirect_stderr(output)):
                try:
                    curricular.main(["--base-ref", base_ref, "--course", "cpp_fundamentals"])
                    code = 0
                except SystemExit as error:
                    code = error.code
            return code, output.getvalue(), requests


    def test_full_course_cli_accepts_label_prose_and_next_label_publications(self):
        prose = self.prose(self.candidate, "question", " Escribe ambos renglones completos.")
        second = layout.revise_output_label(prose, OWNER, self.index, "Plazas ocupadas al comienzo: ", 1)
        for before, after in ((self.original, prose), (self.candidate, second)):
            with self.subTest(baseline_labels=len(before["stateLayout"].get("outputLabelRevisions", []))):
                code, output, requests = self.run_cli(after, before)
                self.assertEqual(code, 0, output)
                self.assertIn("Curso cpp_fundamentals: 1 lecciones, 1 unidades", output)
                self.assertIn("1 lecciones contrastadas con Git", output)
                self.assertTrue({"resolve", "paths", "maps", "show:" + fixture.RELATIVE} <= requests)

    def test_aligned_prediction_guard_rejects_detached_source_and_false_values(self):
        after = self.prose(self.candidate, "question", " Respeta los rótulos.")
        aligned = layout.align_for_previous_validation(self.original, after)
        current = aligned["pages"][self.visible[0]]["blocks"][self.visible[1]]
        self.assertEqual(current["code"], self.block["code"])
        self.assertEqual(current["answers"], self.block["answers"])
        self.assertTrue(curricular.preserves_aligned_exercise(
            fixture.RELATIVE, *self.slot, self.block, current,
            previous_document=self.original, current_document=after))
        for field, value in (("answers", ["Libres: 4\nAntes: 4"]),
                             ("question", current["question"] + " QA inventada"),
                             ("code", current["code"].replace("usados + 4", "usados + 9"))):
            detached = deepcopy(current)
            detached[field] = value
            with self.subTest(field=field):
                self.assertFalse(curricular.preserves_aligned_exercise(
                    fixture.RELATIVE, *self.slot, self.block, detached,
                    previous_document=self.original, current_document=after))

    def test_prose_explicit_return_retains_the_existing_label_epoch(self):
        revised = self.prose(self.candidate, "question", " Comprueba de nuevo.")
        markers = next(field["spans"] for field in self.candidate["textSemantics"]["fields"]
                       if field["block"] == OWNER and field["path"] == "/question")
        ordinal = len([proof for proof in self.candidate["stateLayout"]["editorial"] if proof["id"] == OWNER])
        returned = layout.revise_ordinary_editorial(revised, OWNER, {
            "question": {"text": layout._blocks(self.candidate)[OWNER]["question"],
                         "spans": deepcopy(markers)},
            "returnTo": ordinal})
        self.assertEqual(layout._blocks(returned)[OWNER], layout._blocks(self.candidate)[OWNER])
        layout.validate_transition(self.original, returned)
        self.assertIn("returnTo", returned["stateLayout"]["editorial"][-1])
        self.assertIn("outputLabelProse", returned["stateLayout"]["editorial"][-1])

    def test_full_course_cli_rejects_changed_values_even_with_valid_looking_label(self):
        changed = deepcopy(self.candidate)
        layout._blocks(changed)[OWNER]["answers"][0] = fixture.AFTER_ANSWER.replace("4", "5")
        code, output, _ = self.run_cli(changed)
        self.assertEqual(code, 1, output)


if __name__ == "__main__":
    unittest.main()
