"""Isolated first-hint QA from the authentic pre-edit U3L5 Git object."""
import argparse
from copy import deepcopy
import hashlib
import json
from pathlib import Path
import subprocess
import stable_state_layout as layout

ROOT = Path(__file__).resolve().parents[2]
COMMIT = "c08196c6203986d6509f0e7256dc3e46ede630d4"
BLOB = "369ce68def029a35ae27b4d7bc8d28b1101e542d"
ASSET = ("app/src/main/assets/content/es/programming/cpp_fundamentals/"
         "edition_es_1__expresiones_y_decisiones/lesson_combinar_condiciones.json")


# This is the published Work correction, not a synthetic candidate or a
# reconstructed intermediate Git publication. Keep U3L5's export unchanged.
U3L7_ASSET = ("app/src/main/assets/content/es/programming/cpp_fundamentals/"
              "edition_es_1__expresiones_y_decisiones/"
              "lesson_decisiones_compuestas_y_pruebas.json")
U3L7_BASE = "ea6359e6c2f4128639d4c1387c584e5a503c68a0"
U3L7_PUBLISHED = "7ce17076873316cdbc6436d6c1e09aa6aeeb0bfe"
U3L7_SOURCES = (
    (U3L7_BASE, "80cfb14fe8ca3ce95f74ea0c85a4aae732d93fb1",
     "8203de2b6dbd66ba610d03bb87b78b7683ef6daa2e1ece9cd03b55cbbf050243"),
    (U3L7_PUBLISHED, "ae401d3da3403a1f9a9694569843f6bac1e1fddd",
     "c095752af865ba4515d3180af02a9d985ded47092589e8ba8353338dbaf4d175"),
)
U3L7_OWNERS = (
    "block_0000_0004", "block_0000_0005", "block_0001_0002",
    "block_0001_0003", "block_0002_0004", "block_0003_0009",
    "block_0004_0002", "block_0004_0003", "block_0005_0001",
    "u3l7_reserva_plazas_cambio", "block_0005_0003",
    "block_0006_0002", "block_0006_0003",
)
U3L7_CHOICE_OWNERS = (
    "block_0000_0005", "block_0001_0003", "block_0002_0004",
    "block_0004_0002", "block_0006_0002",
)


def u3l7_published_bytes():
    publications = []
    for commit, blob, digest in U3L7_SOURCES:
        raw = subprocess.check_output(
            ["git", "show", f"{commit}:{U3L7_ASSET}", "--"], cwd=ROOT)
        git_hash = hashlib.sha1(
            b"blob " + str(len(raw)).encode("ascii") + b"\0" + raw).hexdigest()
        if git_hash != blob or hashlib.sha256(raw).hexdigest() != digest:
            raise ValueError(f"U3L7 source differs from its published bytes: {commit}")
        publications.append(raw)
    return tuple(publications)


COURSE = str(Path(ASSET).parent.parent / "course_cpp_fundamentals.json").replace("\\", "/")
UNIT = str(Path(ASSET).parent / "unit_edition_es_1__expresiones_y_decisiones.json").replace("\\", "/")
CONTENT_PREFIX = "app/src/main/assets/content/"
INDEX_BLOBS = {
    COURSE: "a26324ca155efcbece1cf731348b0ff7b2367cab",
    UNIT: "bf7eb7157995ffe259005340735c89e5db29c357",
}


def pinned_bytes(path, blob):
    raw = subprocess.check_output(["git", "show", f"{COMMIT}:{path}"], cwd=ROOT)
    if hashlib.sha1(b"blob " + str(len(raw)).encode("ascii") + b"\0" + raw).hexdigest() != blob:
        raise ValueError(f"U3L5 original differs from the pinned Git blob: {path}")
    return raw


def build():
    raw = pinned_bytes(ASSET, BLOB)
    before = json.loads(raw)
    layout.validate(before)
    draft = deepcopy(before)
    owners = []
    for identity, block in layout._blocks(draft).items():
        if block.get("type") not in layout.ORDINARY_EDITORIAL_TYPES:
            continue
        if "reviewFeedback" in block:
            raise ValueError("Expected the authentic predecessor without guidance")
        owners.append(identity)
        block["reviewFeedback"] = (
            [f"Pista QA inicial {i}." for i in range(len(block["options"]))]
            if block["type"] == "multiple_choice" else "Pista QA inicial.")
    if len(owners) != 11 or len(before["pages"]) != 6:
        raise ValueError("U3L5 predecessor inventory changed")
    middle = layout.prepare_v2(draft, "es", {"es": before}, before)
    final = middle
    for identity in owners:
        block = layout._blocks(final)[identity]
        question = block["question"] + " Comprueba esta revisión QA."
        marks = next((field["spans"] for field in final.get("textSemantics", {}).get("fields", [])
                      if field["block"] == identity and field["path"] == "/question"), [])
        def spec(text):
            return {"text": text, "spans": [layout.text_semantics.select(text, "QA", "data")]}
        review = ({"text": "Pista QA vigente.", "spans": []}
                  if type(block["reviewFeedback"]) is str else
                  {str(i): spec(f"Pista QA vigente {i}.") for i in range(len(block["options"]))})
        final = layout.revise_ordinary_editorial(final, identity, {
            "question": {"text": question, "spans": deepcopy(marks)}, "reviewFeedback": review})
    layout.validate_publication_transition(before, final)
    layout.validate_transition(before, middle)
    layout.validate_publication_transition(middle, final)
    return before, middle, final, owners


CHOICE_OWNER = "block_0003_0007"
CHOICE_GUIDES = [
    "Distingue el bloque if del bloque else.",
    "Comprueba la condición sala_abierta.",
    "Evalúa las credenciales junto con sala_abierta.",
]
GUIDE_SELECTIONS = ["if", "sala_abierta", "sala_abierta"]
CHOICE_LABEL = "Ejecutar los dos bloques, el del if y el del else."


def build_choice_guidance():
    before = json.loads(pinned_bytes(ASSET, BLOB))
    original = layout._blocks(before)[CHOICE_OWNER]
    if original["type"] != "multiple_choice" or original["correctIndex"] != 1 or "reviewFeedback" in original:
        raise ValueError("The authentic U3L5 guidance/choice predecessor changed")

    def hints(document):
        draft = deepcopy(document)
        owner = layout._blocks(draft)[CHOICE_OWNER]
        owner["reviewFeedback"] = deepcopy(CHOICE_GUIDES)
        for index, guide in enumerate(CHOICE_GUIDES):
            draft["textSemantics"]["fields"].append(layout.text_semantics.make_field(
                draft, CHOICE_OWNER, f"/reviewFeedback/{index}",
                [layout.text_semantics.select(guide, GUIDE_SELECTIONS[index], "cpp")]))
        return layout.prepare_v2(draft, "es", {"es": document}, document)

    def option(document):
        return layout.revise_choice_editorial(document, CHOICE_OWNER, 0, CHOICE_LABEL,
            spans=[layout.text_semantics.select(CHOICE_LABEL, "dos", "data"),
                   layout.text_semantics.select(CHOICE_LABEL, "if", "cpp"),
                   layout.text_semantics.select(CHOICE_LABEL, "else", "cpp")])

    first_guides = hints(before)
    first_option = option(before)
    stages = {"guides-first": option(first_guides), "option-first": hints(first_option),
              "guides-middle": first_guides, "option-middle": first_option}
    for middle, final in ((first_guides, stages["guides-first"]),
                          (first_option, stages["option-first"])):
        layout.validate_publication_transition(before, middle)
        layout.validate_publication_transition(middle, final)
        layout.validate_publication_transition(before, final)
    # Exercise an introduction between two revisions of the same owner.
    second = "Permitir el acceso porque presenta las dos credenciales."
    stages["interleaved"] = layout.revise_choice_editorial(stages["option-first"],
        CHOICE_OWNER, 2, second,
        spans=[layout.text_semantics.select(second, "dos", "data")])
    layout.validate_publication_transition(before, stages["interleaved"])
    layout.validate_publication_transition(first_option, stages["interleaved"])
    return before, stages


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--output-dir", type=Path, required=True)
    args = parser.parse_args()
    before, middle, final, _ = build()
    args.output_dir.mkdir(parents=True, exist_ok=True)
    wrong_index = deepcopy(final)
    edge = next(proof for proof in wrong_index["stateLayout"]["editorial"]
                if proof.get("reviewRevision") and len(proof["reviewPaths"]) > 1)
    edge["reviewPaths"] = [edge["reviewPaths"][1]]
    wrong_source = deepcopy(final)
    edge = next(proof for proof in wrong_source["stateLayout"]["editorial"]
                if proof.get("reviewRevision"))
    edge["reviewRevision"]["previousBlock"]["question"] += " QA falsificado."
    _, choice_guidance = build_choice_guidance()
    no_introduction = deepcopy(choice_guidance["option-first"])
    choice_edge = layout._choice_record_edge(layout._general_choice_records(no_introduction, CHOICE_OWNER)[0])
    editorial = no_introduction["stateLayout"]["editorial"]
    editorial[:] = [edge for edge in editorial if edge["id"] != CHOICE_OWNER or edge == choice_edge]
    choice_guidance["missing-introduction"] = no_introduction
    wrong_marker = deepcopy(choice_guidance["guides-first"])
    marker = next(field for field in wrong_marker["textSemantics"]["fields"]
                  if field["block"] == CHOICE_OWNER and field["path"] == "/reviewFeedback/0")
    marker["path"] = "/reviewFeedback/2"
    choice_guidance["wrong-guide-owner"] = wrong_marker
    indexes = {path: pinned_bytes(path, blob) for path, blob in INDEX_BLOBS.items()}
    for name, source in (("before", before), ("middle", middle), ("after", final),
                         ("wrong-index", wrong_index), ("wrong-source", wrong_source),
                         *choice_guidance.items()):
        # Each QA edition has its own physical curriculum route. A loose
        # JSON filename would fail the course-edition path guard before the
        # native loader ever checked the actual archived guidance.
        root = args.output_dir / name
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
    main()
