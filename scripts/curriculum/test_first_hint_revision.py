"""Authenticate U3L5/U3L7 first hints, their exact history and the real CLI route."""
from copy import deepcopy
from contextlib import redirect_stderr, redirect_stdout
from io import StringIO
import json
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
import unittest
from unittest import mock
import first_hint_revision_fixture as fixture
import stable_state_layout as layout
import validar_json_programacion as contract


class PublishedU3L5FirstHintRevision(unittest.TestCase):
    def test_real_u3l5_first_hints_and_option_editions_in_both_orders(self):
        before, stages = fixture.build_choice_guidance()
        owner = fixture.CHOICE_OWNER
        original = layout._blocks(before)[owner]
        position = next((p, b) for p, row in enumerate(before["stateLayout"]["current"])
                        for b, identity in enumerate(row["blocks"]) if identity == owner)
        pn, bn = layout.validate(before)[position]
        for name in ("guides-first", "option-first", "interleaved"):
            with self.subTest(order=name):
                final = stages[name]
                active = layout._blocks(final)[owner]
                layout.validate_publication_transition(before, final)
                self.assertEqual(active["correctIndex"], original["correctIndex"])
                self.assertEqual(active["reviewFeedback"], fixture.CHOICE_GUIDES)
                self.assertEqual(active["options"][0], fixture.CHOICE_LABEL)
                self.assertTrue(contract.preserves_previous_exercise(
                    fixture.ASSET, pn, bn, original, active,
                    previous_document=before, current_document=final))
                aligned = layout.align_for_previous_validation(before, final)
                self.assertEqual(layout._blocks(aligned)[owner]["options"], original["options"])
                layout.text_semantics.validate(aligned)
                for fault in ("hint-order", "missing-edge", "wrong-option-marker", "foreign-marker",
                              "wrong-answer", "earlier-block"):
                    forged = deepcopy(final)
                    block = layout._blocks(forged)[owner]
                    if fault == "hint-order":
                        block["reviewFeedback"][0], block["reviewFeedback"][2] = (
                            block["reviewFeedback"][2], block["reviewFeedback"][0])
                    elif fault == "missing-edge":
                        record = layout._general_choice_records(forged, owner)[0]
                        choice_edge = layout._choice_record_edge(record)
                        history = forged["stateLayout"]["editorial"]
                        history[:] = [edge for edge in history
                                      if edge["id"] != owner or edge == choice_edge]
                    elif fault == "wrong-option-marker":
                        record = layout._general_choice_records(forged, owner)[0]
                        record["semanticBefore"]["path"] = "/options/2"
                    elif fault == "foreign-marker":
                        marker = next(field for field in forged["textSemantics"]["fields"]
                                      if field["block"] == owner and field["path"] == "/options/1")
                        marker["spans"] = [layout.text_semantics.select(
                            block["options"][1], "entrada", "prose")]
                    elif fault == "wrong-answer":
                        block["correctIndex"] = 0
                    else:
                        layout._general_choice_records(forged, owner)[0]["block"]["question"] += " Falso."
                    with self.subTest(fault=fault), self.assertRaises(ValueError):
                        layout.validate_publication_transition(before, forged)

    def test_all_eleven_owners_with_new_evidence_and_no_answer_changes(self):
        before, middle, final, owners = fixture.build()
        self.assertEqual(layout.validate(before), layout.validate(final))
        self.assertEqual(before["stateLayout"]["current"], final["stateLayout"]["current"])
        old = layout._blocks(before)
        new = layout._blocks(final)
        positions = {identity: position for position, identity in
                     (((p, b), owner) for p, page in enumerate(before["stateLayout"]["current"])
                      for b, owner in enumerate(page["blocks"]))}
        mapping = layout.validate(before)
        for owner in owners:
            with self.subTest(owner=owner):
                self.assertEqual(layout.state_fingerprint(old[owner]), layout.state_fingerprint(new[owner]))
                pn, bn = mapping[positions[owner]]
                self.assertTrue(contract.preserves_previous_exercise(
                    fixture.ASSET, pn, bn, old[owner], new[owner],
                    previous_document=before, current_document=final))
        legacy = deepcopy(final)
        for proof in legacy["stateLayout"]["editorial"]:
            proof.pop("reviewRevision", None)
        with self.assertRaises(ValueError):
            layout.validate_publication_transition(before, legacy)
        layout.validate_publication_transition(before, legacy, intermediate_publications=[middle])


class PublishedU3L7FirstHintRevision(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.before_bytes, cls.after_bytes = fixture.u3l7_published_bytes()
        cls.before, cls.after = json.loads(cls.before_bytes), json.loads(cls.after_bytes)
        cls.old, cls.live = layout._blocks(cls.before), layout._blocks(cls.after)
        cls.positions = {identity: (p, b)
                         for p, row in enumerate(cls.before["stateLayout"]["current"])
                         for b, identity in enumerate(row["blocks"])}
        cls.mapping = layout.validate(cls.before)
        layout.validate_publication_transition(cls.before, cls.after)
        cls.aligned = layout.align_for_previous_validation(cls.before, cls.after)
        cls.restored = {owner: cls.aligned["pages"][p]["blocks"][b]
                        for owner, (p, b) in cls.positions.items()}

    def guard(self, document, owner, *, block=None):
        return contract.preserves_previous_exercise(
            fixture.U3L7_ASSET, *self.mapping[self.positions[owner]], self.old[owner],
            layout._blocks(document)[owner] if block is None else block,
            previous_document=self.before, current_document=document)

    def test_all_thirteen_introductions_keep_the_exact_live_endpoint(self):
        introduced = {owner for owner, block in self.old.items()
                      if "reviewFeedback" not in block
                      and "reviewFeedback" in self.live.get(owner, {})}
        self.assertEqual(introduced, set(fixture.U3L7_OWNERS))
        self.assertEqual(len(introduced), 13)
        self.assertEqual(len(self.before["stateLayout"].get("retirementHistory", [])), 0)
        self.assertEqual(len(self.after["stateLayout"]["retirementHistory"]), 1)
        current_mapping = layout.validate(self.after)
        current_positions = {identity: (p, b)
                             for p, row in enumerate(self.after["stateLayout"]["current"])
                             for b, identity in enumerate(row["blocks"])}
        restored = self.restored
        for owner in fixture.U3L7_OWNERS:
            with self.subTest(owner=owner):
                old, live = self.old[owner], self.live[owner]
                records = layout._general_choice_records(self.after, owner)
                introduction = records[0]["block"] if records else live
                self.assertNotEqual(old["question"], introduction["question"])
                self.assertNotEqual(old["explanation"], introduction["explanation"])
                hints = (("/reviewFeedback",) if type(introduction["reviewFeedback"]) is str
                         else tuple(f"/reviewFeedback/{i}"
                                    for i in range(len(introduction["reviewFeedback"]))))
                self.assertEqual(layout._first_hint_introduction_paths(old, introduction),
                                 ("/question", "/explanation") + hints)
                proofs = [proof for proof in self.after["stateLayout"]["editorial"][
                          len(self.before["stateLayout"]["editorial"]):]
                          if proof["id"] == owner]
                self.assertEqual(proofs[0], {
                    "id": owner, "beforeSha256": layout.fingerprint(old),
                    "afterSha256": layout.fingerprint(introduction)})
                self.assertEqual(len(proofs), 1 + len(records))
                protected = lambda block: {key: value for key, value in block.items()
                    if key not in {"question", "explanation", "reviewFeedback", "options"}}
                self.assertEqual(protected(old), protected(live))
                self.assertEqual(layout.state_fingerprint(old),
                                 layout.state_fingerprint(restored[owner]))
                self.assertEqual(self.mapping[self.positions[owner]],
                                 current_mapping[current_positions[owner]])
                self.assertTrue(self.guard(self.after, owner))
                if records:
                    self.assertNotEqual(restored[owner]["options"], live["options"])
                    # A projected historical payload is not the live endpoint.
                    # Only the real CLI caller may use both for their own checks.
                    self.assertFalse(self.guard(self.after, owner, block=restored[owner]))
                else:
                    self.assertEqual(restored[owner], live)

    def test_all_five_option_chains_use_each_immediate_predecessor(self):
        choices = {record["id"] for record in layout._general_choice_records(self.after)}
        self.assertEqual(choices, set(fixture.U3L7_CHOICE_OWNERS))
        self.assertEqual(len(layout._general_choice_records(self.after)), 15)
        for owner in fixture.U3L7_CHOICE_OWNERS:
            with self.subTest(owner=owner):
                records = layout._general_choice_records(self.after, owner)
                self.assertEqual([record["optionIndex"] for record in records], [0, 1, 2])
                previous = records[0]["block"]
                ordinals = []
                for index, record in enumerate(records):
                    self.assertEqual(record["block"], previous)
                    if index:
                        self.assertNotEqual(record["block"]["options"], self.old[owner]["options"])
                    ordinal = layout._choice_record_ordinal(self.after, record)
                    ordinals.append(ordinal)
                    previous = layout._choice_record_after(record)
                    self.assertEqual(layout._general_choice_projection(
                        record, previous, document=self.after), record["block"])
                self.assertEqual(ordinals, sorted(set(ordinals)))
                self.assertEqual(previous, self.live[owner])
                projected = layout._general_choice_chain_projection(
                    records, self.live[owner], document=self.after)
                self.assertEqual(projected, self.restored[owner])
                self.assertEqual(projected["options"], self.old[owner]["options"])
                for field in ("question", "explanation", "reviewFeedback"):
                    self.assertEqual(projected[field], self.live[owner][field])

    @staticmethod
    def refresh_choice_prefixes(document):
        # Keep forged examples internally hashed, so a stale digest cannot
        # masquerade as coverage of predecessor/owner/answer authentication.
        history = document["stateLayout"]["editorial"]
        for record in layout._general_choice_records(document):
            if "editorialIndex" in record:
                ordinal = history.index(layout._choice_record_edge(record))
                record["editorialIndex"] = ordinal
                record["historySha256"] = layout.fingerprint({
                    "lessonId": document["id"], "locale": document["stateLayout"]["locale"],
                    "editorial": history[:ordinal]})

    def forged(self, fault):
        document = deepcopy(self.after)
        owner = "block_0000_0004"
        active = layout._blocks(document)[owner]
        history = document["stateLayout"]["editorial"]
        at = next(i for i, proof in enumerate(history) if proof["id"] == owner)
        if fault == "invented-introduction-predecessor":
            earlier = deepcopy(self.old[owner])
            earlier["question"] += " Predecesor QA inventado."
            history[at]["beforeSha256"] = layout.fingerprint(earlier)
        elif fault == "opaque-two-edge-introduction":
            phantom = deepcopy(active)
            phantom["question"] += " Intermedio QA sin archivo."
            history[at:at + 1] = [
                {"id": owner, "beforeSha256": layout.fingerprint(self.old[owner]),
                 "afterSha256": layout.fingerprint(phantom)},
                {"id": owner, "beforeSha256": layout.fingerprint(phantom),
                 "afterSha256": layout.fingerprint(active)}]
        elif fault == "answer-with-recomputed-head":
            active["answers"][0] += " QA falsa"
            history[at]["afterSha256"] = layout.fingerprint(active)
        elif fault == "wrong-introduction-owner":
            history[at]["id"] = "block_0003_0009"
        elif fault == "correct-index-with-recomputed-head":
            owner = "block_0003_0009"
            active = layout._blocks(document)[owner]
            active["correctIndex"] = (active["correctIndex"] + 1) % len(active["options"])
            proof = next(proof for proof in history if proof["id"] == owner)
            proof["afterSha256"] = layout.fingerprint(active)
        elif fault in {"missing-introduction", "non-immediate-option-predecessor",
                       "wrong-option-descriptor", "unarchived-option"}:
            owner = "block_0004_0002"
            active = layout._blocks(document)[owner]
            records = layout._general_choice_records(document, owner)
            if fault == "missing-introduction":
                first = next(i for i, proof in enumerate(history) if proof["id"] == owner)
                del history[first]
            elif fault == "non-immediate-option-predecessor":
                record = records[1]
                ordinal = layout._choice_record_ordinal(document, record)
                record["block"]["options"][0] = self.old[owner]["options"][0]
                history[ordinal] = layout._choice_record_edge(record)
            elif fault == "wrong-option-descriptor":
                records[0]["semanticBefore"]["path"] = "/options/1"
            else:
                active["options"][0] += " QA sin revisión"
        else:
            fields = document["textSemantics"]["fields"]
            if fault == "unrelated-descriptor":
                owner = "block_0003_0009"
                marker = next(field for field in fields
                              if (field["block"], field["path"]) == (owner, "/options/1"))
                self.assertTrue(marker["spans"])
                marker["spans"] = []
            else:
                marker = next(field for field in fields
                              if (field["block"], field["path"]) == (owner, "/question"))
                if fault == "missing-authored-descriptor":
                    fields.remove(marker)
                elif fault == "wrong-descriptor-source":
                    marker["sourceSha256"] = "0" * 64
                else:
                    raise AssertionError(f"Unknown QA fault: {fault}")
        self.refresh_choice_prefixes(document)
        return document, owner

    def test_forged_history_descriptors_and_answers_are_rejected(self):
        for fault in (
                "invented-introduction-predecessor", "opaque-two-edge-introduction",
                "answer-with-recomputed-head", "wrong-introduction-owner",
                "correct-index-with-recomputed-head", "missing-introduction",
                "non-immediate-option-predecessor", "wrong-option-descriptor",
                "unarchived-option", "missing-authored-descriptor",
                "wrong-descriptor-source", "unrelated-descriptor"):
            with self.subTest(fault=fault):
                document, owner = self.forged(fault)
                self.assertFalse(self.guard(document, owner))

    def test_guard_rejects_a_detached_payload_even_with_a_valid_publication(self):
        owner = "block_0000_0004"
        detached = deepcopy(self.live[owner])
        detached["answers"][0] += " QA fuera del documento"
        self.assertFalse(self.guard(self.after, owner, block=detached))
        self.assertFalse(contract.preserves_previous_exercise(
            fixture.U3L7_ASSET, *self.mapping[self.positions["block_0001_0002"]],
            self.old[owner], self.live[owner],
            previous_document=self.before, current_document=self.after))


    def test_aligned_wrapper_binds_the_projection_owner_and_previous_source(self):
        restored = self.restored
        for owner in fixture.U3L7_CHOICE_OWNERS:
            with self.subTest(owner=owner):
                self.assertTrue(contract.preserves_aligned_exercise(
                    fixture.U3L7_ASSET, *self.mapping[self.positions[owner]],
                    self.old[owner], restored[owner],
                    previous_document=self.before, current_document=self.after))
        owner = "block_0004_0002"
        for fault in ("option", "question", "correct-index", "old-source", "owner"):
            with self.subTest(fault=fault):
                old, projected = deepcopy(self.old[owner]), deepcopy(restored[owner])
                position = self.mapping[self.positions[owner]]
                if fault == "option":
                    projected["options"][0] += " QA fuera de la proyección"
                elif fault == "question":
                    projected["question"] += " QA fuera de la proyección"
                elif fault == "correct-index":
                    projected["correctIndex"] = (projected["correctIndex"] + 1) % len(projected["options"])
                elif fault == "old-source":
                    old["question"] += " QA fuente anterior inventada"
                else:
                    position = self.mapping[self.positions["block_0000_0005"]]
                self.assertFalse(contract.preserves_aligned_exercise(
                    fixture.U3L7_ASSET, *position, old, projected,
                    previous_document=self.before, current_document=self.after))

    def run_cli(self, document):
        # A three-file QA content fixture, never a repository clone. The two
        # control indexes only select this exact immutable lesson and edition.
        # All publication, edition, alignment and curricular validators remain
        # real. Only the Git transport reads the already authenticated bytes.
        with TemporaryDirectory(prefix="hint-cli-") as directory:
            root = Path(directory).resolve()
            asset = Path(fixture.U3L7_ASSET)
            folder = asset.parent
            unit_id = document["id"].rsplit("__", 1)[0]
            unit_title = "QA: primera pista de U3L7"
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
                fixture.U3L7_ASSET: self.before_bytes,
                course_path: encode(course), unit_path: encode(unit)}
            for relative, raw in baseline.items():
                path = root / relative
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(encode(document) if relative == fixture.U3L7_ASSET else raw)
            (root / ".git").write_text("QA Git transport marker; no repository.\n", encoding="utf-8")
            requests = set()

            def git_run(command, **kwargs):
                self.assertEqual(Path(kwargs["cwd"]).resolve(), root)
                command = list(command)
                base = fixture.U3L7_BASE
                if command == ["git", "rev-parse", "--verify", "--end-of-options", base + "^{commit}"]:
                    kind, raw = "resolve", (base + "\n").encode("ascii")
                elif command == ["git", "ls-tree", "-r", "--name-only", "-z", base,
                                 "--", layout.CONTENT_DIRECTORY]:
                    kind, raw = "paths", ("\0".join(baseline) + "\0").encode("utf-8")
                elif command == ["git", "grep", "-l", "-z", "-F", '"stateLayout"', base,
                                 "--", layout.CONTENT_DIRECTORY]:
                    kind, raw = "maps", (base + ":" + fixture.U3L7_ASSET + "\0").encode("utf-8")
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

            output = StringIO()
            with (mock.patch.object(contract, "ROOT", root),
                  mock.patch.object(contract, "CONTENT", root / folder.parent),
                  mock.patch.object(contract, "ERRORS", []),
                  mock.patch.object(subprocess, "run", side_effect=git_run),
                  mock.patch.object(subprocess, "check_output",
                                    side_effect=lambda *args, **kwargs: git_run(*args, **kwargs).stdout),
                  redirect_stdout(output), redirect_stderr(output)):
                try:
                    contract.main(["--base-ref", fixture.U3L7_BASE, "--course", "cpp_fundamentals"])
                    code = 0
                except SystemExit as error:
                    code = error.code
            return code, output.getvalue(), requests

    def test_real_cli_validates_the_published_lesson_through_historical_projection(self):
        code, output, requests = self.run_cli(self.after)
        self.assertEqual(code, 0, output)
        self.assertIn("Curso cpp_fundamentals: 1 lecciones, 1 unidades", output)
        self.assertIn("1 lecciones contrastadas con Git", output)
        self.assertTrue({"resolve", "paths", "maps",
                         "show:" + fixture.U3L7_ASSET} <= requests)

    def test_real_cli_still_rejects_false_history_answers_and_descriptors(self):
        for fault in ("opaque-two-edge-introduction", "answer-with-recomputed-head",
                      "correct-index-with-recomputed-head", "wrong-descriptor-source"):
            with self.subTest(fault=fault):
                document, _ = self.forged(fault)
                code, output, _ = self.run_cli(document)
                self.assertEqual(code, 1, output)


if __name__ == "__main__":
    unittest.main()
