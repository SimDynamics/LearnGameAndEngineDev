"""Isolated QA for three option edits and a later correction of the same U3L4 owner."""
import argparse
from copy import deepcopy
import hashlib
import json
from pathlib import Path
import subprocess
import unittest

import stable_state_layout as layout
import validar_json_programacion as contract
from first_hint_revision_fixture import CONTENT_PREFIX, INDEX_BLOBS

ROOT = Path(__file__).resolve().parents[2]
COMMIT = "fb73e5b2a114074568611c546f5747ac10620767"
ASSET = (CONTENT_PREFIX + "es/programming/cpp_fundamentals/"
         "edition_es_1__expresiones_y_decisiones/lesson_alternativas_y_fronteras.json")
BLOB = "9a31ce0a890a33d683c171fa4c4da83ee7eeac62"
OWNER = "block_0004_0002"
# Independent QA labels follow the exact three predictions in the authored
# provisional question. They are NOT the unpublished text in Work's local file.
ORIGINAL = ["Cantidad 5, que debe producir el rechazo.",
            "Cantidad 4, que debe producir Permitido.",
            "Cantidad 3, que debe producir Permitido."]
OPTIONS = ["Pedido de 5 elementos. A: Excede el limite. B: Permitido.",
           "Pedido de 4 elementos. A: Permitido. B: Excede el limite.",
           "Pedido de 3 elementos. A: Permitido. B: Excede el limite."]


def pinned_bytes(path, digest, *, commit=COMMIT):
    raw = subprocess.check_output(["git", "show", f"{commit}:{path}"], cwd=ROOT)
    actual = hashlib.sha1(b"blob " + str(len(raw)).encode("ascii") + b"\0" + raw).hexdigest()
    if actual != digest:
        raise ValueError("U3L4 fixture differs from its pinned Git object: " + path)
    return raw


def build():
    before = json.loads(pinned_bytes(ASSET, BLOB))
    mapping = layout.validate(before)
    original = layout._blocks(before)[OWNER]
    if original["correctIndex"] != 1 or original["options"] != ORIGINAL:
        raise ValueError("The authentic U3L4 prediction inventory changed")
    if layout._general_choice_records(before, OWNER):
        raise ValueError("The isolated QA source already has a revised option owner")
    stages = {"before": before}
    current = before
    for index, replacement in enumerate(OPTIONS):
        current = layout.revise_choice_editorial(current, OWNER, index, replacement,
            spans=[layout.text_semantics.select(replacement, str(5 - index), "data")])
        if index == 0:
            stages["first"] = current
    stages["three"] = current
    replacement = OPTIONS[0] + " Predicción QA posterior."
    stages["later"] = layout.revise_choice_editorial(current, OWNER, 0, replacement,
        spans=[layout.text_semantics.select(replacement, "5", "data")])
    for old, new in (("before", "first"), ("first", "three"),
                     ("three", "later"), ("before", "later"), ("first", "later")):
        layout.validate_publication_transition(stages[old], stages[new])
        if layout.validate(stages[new]) != mapping:
            raise ValueError("The three option labels changed the original state addresses")
        old_block, new_block = (layout._blocks(stages[name])[OWNER] for name in (old, new))
        position = next((p, b) for p, page in enumerate(before["stateLayout"]["current"])
                        for b, owner in enumerate(page["blocks"]) if owner == OWNER)
        pn, bn = mapping[position]
        if not contract.preserves_previous_exercise(
                ASSET, pn, bn, old_block, new_block,
                previous_document=stages[old], current_document=stages[new]):
            raise ValueError("The curricular comparison rejected a fully authenticated option chain")
    return stages


class MultiChoicePublishedFixtureTest(unittest.TestCase):
    def test_real_u3l4_three_options_and_later_same_index(self):
        stages = build()
        first, last = stages["first"], stages["later"]
        records = layout._general_choice_records(last, OWNER)
        self.assertEqual([item["optionIndex"] for item in records], [0, 1, 2, 0])
        self.assertEqual(records[0], layout._general_choice_records(first, OWNER)[0])
        self.assertEqual(layout._blocks(last)[OWNER]["correctIndex"], 1)
        self.assertEqual(layout.original_projection(last), layout.original_projection(stages["before"]))
        for old in ("before", "first", "three"):
            aligned = layout.align_for_previous_validation(stages[old], last)
            self.assertEqual(layout._blocks(aligned)[OWNER]["options"],
                             layout._blocks(stages[old])[OWNER]["options"])
            layout.text_semantics.validate(aligned)


class MultiChoiceProsePublishedFixtureTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        # Exact parent/child publications from the U3L4 history audit. The
        # option archive, not invented Git history, supplies the prose endpoint.
        cls.before = json.loads(pinned_bytes(
            ASSET, BLOB, commit="17779b945ccd780efb6653811ddc61d54ff6b50d"))
        cls.after = json.loads(pinned_bytes(
            ASSET, "831aac9b560fd7f8967b53947c6940f423beb43c",
            commit="e730dbf54d79f7aa05600e4787c9018cebb1ba9a"))
        cls.original = layout._blocks(cls.before)[OWNER]
        cls.active = layout._blocks(cls.after)[OWNER]
        cls.position = next((p, b)
                            for p, page in enumerate(cls.before["stateLayout"]["current"])
                            for b, owner in enumerate(page["blocks"]) if owner == OWNER)
        cls.origin = layout.validate(cls.before)[cls.position]

    def test_authentic_question_then_three_options_preserves_every_epoch(self):
        layout.validate_publication_transition(self.before, self.after)
        records = layout._general_choice_records(self.after, OWNER)
        self.assertEqual([record["optionIndex"] for record in records], [0, 1, 2])
        introduced = records[0]["block"]
        self.assertNotEqual(self.original["question"], introduced["question"])
        self.assertEqual(introduced, {**self.original, "question": introduced["question"]})
        history = self.after["stateLayout"]["editorial"][
            len(self.before["stateLayout"]["editorial"]):]
        owner_edges = [proof for proof in history if proof["id"] == OWNER]
        self.assertEqual(owner_edges, [
            {"id": OWNER, "beforeSha256": layout.fingerprint(self.original),
             "afterSha256": layout.fingerprint(introduced)},
            *(layout._choice_record_edge(record) for record in records)])
        self.assertEqual(len(owner_edges), 4)
        predecessor = introduced
        for record in records:
            self.assertEqual(record["block"], predecessor)
            self.assertEqual(record["block"]["correctIndex"], 1)
            predecessor = layout._choice_record_after(record)
        self.assertEqual(predecessor, self.active)
        self.assertEqual(self.active["explanation"], self.original["explanation"])
        self.assertEqual(layout.validate(self.before), layout.validate(self.after))
        self.assertEqual(self.before["stateLayout"].get("retirementHistory"),
                         self.after["stateLayout"].get("retirementHistory"))
        self.assertEqual(self.after["stateLayout"]["choiceRevisions"][
                         :len(self.before["stateLayout"]["choiceRevisions"])],
                         self.before["stateLayout"]["choiceRevisions"])
        question_mark = next(field for field in self.after["textSemantics"]["fields"]
                             if (field["block"], field["path"]) == (OWNER, "/question"))
        self.assertEqual(question_mark["sourceSha256"],
                         hashlib.sha256(introduced["question"].encode("utf-8")).hexdigest())
        aligned = layout.align_for_previous_validation(self.before, self.after)
        p, b = self.position
        restored = aligned["pages"][p]["blocks"][b]
        self.assertEqual(restored, {**self.active, "options": self.original["options"]})
        layout.text_semantics.validate(aligned)
        self.assertTrue(contract.preserves_previous_exercise(
            ASSET, *self.origin, self.original, self.active,
            previous_document=self.before, current_document=self.after))
        self.assertFalse(contract.preserves_previous_exercise(
            ASSET, *self.origin, self.original, restored,
            previous_document=self.before, current_document=self.after))
        self.assertTrue(contract.preserves_aligned_exercise(
            ASSET, *self.origin, self.original, restored,
            previous_document=self.before, current_document=self.after))

    @staticmethod
    def refresh_choice_prefixes(document):
        # Rehash the genuine remaining record positions after each mutation.
        # Rejection must not depend merely on a stale journal prefix digest.
        history = document["stateLayout"]["editorial"]
        for record in layout._general_choice_records(document):
            if "editorialIndex" in record:
                index = history.index(layout._choice_record_edge(record))
                record["editorialIndex"] = index
                record["historySha256"] = layout.fingerprint({
                    "lessonId": document["id"], "locale": document["stateLayout"]["locale"],
                    "editorial": history[:index]})

    def test_forged_prose_prefixes_answers_owners_and_descriptors_are_rejected(self):
        for fault in (
                "missing-prose-edge", "opaque-prose-edge", "invented-source-hash",
                "wrong-prose-owner", "invented-first-source", "non-immediate-option-source",
                "answer-in-prefix", "unarchived-prefix-field", "unarchived-option",
                "missing-question-descriptor", "wrong-question-source",
                "changed-unchanged-explanation", "wrong-option-descriptor-epoch"):
            with self.subTest(fault=fault):
                forged = deepcopy(self.after)
                active = layout._blocks(forged)[OWNER]
                records = layout._general_choice_records(forged, OWNER)
                history = forged["stateLayout"]["editorial"]
                first = len(self.before["stateLayout"]["editorial"])
                self.assertEqual(history[first]["id"], OWNER)
                if fault == "missing-prose-edge":
                    del history[first]
                elif fault == "opaque-prose-edge":
                    phantom = deepcopy(records[0]["block"])
                    phantom["question"] += " Intermedio QA sin fuente archivada."
                    history[first:first + 1] = [
                        {"id": OWNER, "beforeSha256": layout.fingerprint(self.original),
                         "afterSha256": layout.fingerprint(phantom)},
                        {"id": OWNER, "beforeSha256": layout.fingerprint(phantom),
                         "afterSha256": layout.fingerprint(records[0]["block"])}]
                elif fault == "invented-source-hash":
                    phantom = deepcopy(self.original)
                    phantom["question"] += " Fuente QA inventada."
                    history[first]["beforeSha256"] = layout.fingerprint(phantom)
                elif fault == "wrong-prose-owner":
                    other = next(record["id"] for record in self.before["stateLayout"]["choiceRevisions"]
                                 if record["id"] != OWNER)
                    history[first]["id"] = other
                elif fault in {"invented-first-source", "answer-in-prefix",
                               "unarchived-prefix-field"}:
                    record = records[0]
                    ordinal = layout._choice_record_ordinal(forged, record)
                    if fault == "invented-first-source":
                        record["block"]["question"] += " Predecesor QA inventado."
                    elif fault == "answer-in-prefix":
                        record["block"]["correctIndex"] = 0
                    else:
                        record["block"]["reviewFeedback"] = "Pista QA no publicada."
                    history[first]["afterSha256"] = layout.fingerprint(record["block"])
                    history[ordinal] = layout._choice_record_edge(record)
                elif fault == "non-immediate-option-source":
                    record = records[1]
                    ordinal = layout._choice_record_ordinal(forged, record)
                    record["block"]["options"][0] = self.original["options"][0]
                    history[ordinal] = layout._choice_record_edge(record)
                elif fault == "unarchived-option":
                    active["options"][0] += " Opción QA sin revisión."
                elif fault == "wrong-option-descriptor-epoch":
                    records[-1]["semanticBefore"] = deepcopy(records[-1]["semanticAfter"])
                else:
                    fields = forged["textSemantics"]["fields"]
                    path = ("/explanation" if fault == "changed-unchanged-explanation"
                            else "/question")
                    marker = next(field for field in fields
                                  if (field["block"], field["path"]) == (OWNER, path))
                    if fault == "missing-question-descriptor":
                        fields.remove(marker)
                    elif fault == "wrong-question-source":
                        marker["sourceSha256"] = hashlib.sha256(
                            self.original["question"].encode("utf-8")).hexdigest()
                    else:
                        self.assertTrue(marker["spans"])
                        marker["spans"] = []
                self.refresh_choice_prefixes(forged)
                with self.assertRaises(ValueError):
                    layout.validate_publication_transition(self.before, forged)
                self.assertFalse(contract.preserves_previous_exercise(
                    ASSET, *self.origin, self.original, active,
                    previous_document=self.before, current_document=forged))


def export(directory):
    stages = build()
    indexes = {path: pinned_bytes(path, digest) for path, digest in INDEX_BLOBS.items()}
    for name, source in stages.items():
        root = directory / name
        for path, raw in indexes.items():
            destination = root / path.removeprefix(CONTENT_PREFIX)
            destination.parent.mkdir(parents=True, exist_ok=True)
            destination.write_bytes(raw)
        destination = root / ASSET.removeprefix(CONTENT_PREFIX)
        if name == "before":
            destination.write_bytes(pinned_bytes(ASSET, BLOB))
        else:
            destination.write_text(json.dumps(source, ensure_ascii=False, indent=2) + "\n",
                                   encoding="utf-8", newline="\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--output-dir", type=Path, required=True)
    export(parser.parse_args().output_dir)
