"""Reproduce U3L5 navigation and U3L6 finalization after QA-only reading additions.

Only disposable QA files are written. The authentic published lesson remains
byte-for-byte intact; all exercises, relationships and historical IDs survive.
"""
import argparse
from copy import deepcopy
import hashlib
import json
from pathlib import Path
import subprocess

import stable_state_layout as layout

ROOT = Path(__file__).resolve().parents[2]
COMMIT = "17779b945ccd780efb6653811ddc61d54ff6b50d"
BLOB = "b7fa3f3f8283ef51622713c30c830cc72b60b970"
ASSET = ("app/src/main/assets/content/es/programming/cpp_fundamentals/"
         "edition_es_1__expresiones_y_decisiones/lesson_combinar_condiciones.json")
FINISH_COMMIT = "656fb8bdf8e65799638e46983b71000f2d465e71"
FINISH_ASSET = ASSET.replace("lesson_combinar_condiciones.json", "lesson_validez_y_cortocircuito.json")
LOOP_PREVIOUS_COMMIT = "fd6a0e629ed045c3e60cdce37cc30ec5c3878124"
LOOP_PREVIOUS_ASSET = ("app/src/main/assets/content/es/programming/cpp_fundamentals/"
                       "edition_es_1__repeticion_y_terminacion/lesson_for_y_limites_del_recorrido.json")
LOOP_PREVIOUS_BLOB = "5293e3e352aace1b4efe431ab7f75e7e2fd496d2"
FINISH_BLOB = "19cdc50b2bd9915e48a89996e9b3bc281936b09a"
COURSE_ASSET = "app/src/main/assets/content/es/programming/cpp_fundamentals/course_cpp_fundamentals.json"
UNIT_ASSET = (FINISH_ASSET.rsplit("/", 1)[0] + "/unit_edition_es_1__expresiones_y_decisiones.json")
FINISH_INDEXES = (
    (COURSE_ASSET, "a26324ca155efcbece1cf731348b0ff7b2367cab", "u3l6-course.json"),
    (UNIT_ASSET, "bf7eb7157995ffe259005340735c89e5db29c357", "u3l6-unit.json"),
)
FINISH_HEADINGS_23 = (
    (1, "qa_finish_heading_page_2_first", 3, 0),
    (1, "qa_finish_heading_page_2_second", 4, 3),
    (2, "qa_finish_heading_page_3", 5, 0),
)
FINISH_HEADING_6 = ((5, "qa_finish_heading_page_6", 3, 0),)

REPLACEMENTS = (
    (1, "block_0001_0004", "qa_added_paragraph_page_2", 3),
    (4, "block_0004_0004", "qa_added_paragraph_page_5", 4),
)

HEADING_ADDITIONS = (
    (1, "qa_added_heading_page_2_start", 3, 0),
    (1, "qa_added_heading_page_2_middle", 4, 2),
    (2, "qa_added_heading_page_3_start", 5, 0),
)


def pinned_bytes(commit=COMMIT, asset=ASSET, blob=BLOB):
    raw = subprocess.check_output(["git", "show", f"{commit}:{asset}"], cwd=ROOT)
    actual = hashlib.sha1(b"blob " + str(len(raw)).encode("ascii") + b"\0" + raw).hexdigest()
    if actual != blob:
        raise ValueError(f"The page-reach fixture differs from its pinned Git blob: {asset}")
    return raw


def build(before):
    layout.validate(before)
    if len(before["pages"]) != 6 or before["stateLayout"]["version"] != 2:
        raise ValueError("The authentic U3L5 predecessor no longer has six mapped pages")
    current = before["stateLayout"]["current"]
    original_blocks = layout._blocks(before)
    plan = deepcopy(current)
    additions = []
    for page, note, identity, slot in REPLACEMENTS:
        if current[page]["id"] != f"page_{page:04d}" or note not in current[page]["blocks"]:
            raise ValueError("A note to replace moved from its authenticated U3L5 page")
        if original_blocks[note]["type"] != "note" or identity in original_blocks:
            raise ValueError("The page-reach fixture no longer has its original note inventory")
        # The immutable family reserves pages 0..5. Existing additions already
        # own slots 6/0..2; these identities append two distinct QA-only slots.
        additions.append({
            "id": identity,
            "storage": {"page": 6, "block": slot},
            "progressPage": current[page]["id"],
            "block": {
                "type": "paragraph",
                "text": f"Párrafo nuevo de prueba QA en la página {page + 1}.",
            },
        })
        plan[page]["blocks"].insert(plan[page]["blocks"].index(note), identity)

    # Preserve the exact authoring stages so both single-step validation and
    # the direct published transition exercise their real provenance checks.
    middle = layout.reorder(before, plan, additions)
    after = layout.retire(middle, [item[1] for item in REPLACEMENTS])
    layout.validate_transition(before, middle)
    layout.validate_transition(middle, after)
    layout.validate_publication_transition(before, after)

    active = layout._blocks(after)
    retired = {record["id"]: record["block"] for record in after["stateLayout"]["retired"]}
    removed = {item[1] for item in REPLACEMENTS}
    new_ids = {item[2] for item in REPLACEMENTS}
    if set(active) != (set(original_blocks) - removed) | new_ids:
        raise ValueError("The QA revision changed another active block identity")
    for identity, block in original_blocks.items():
        if (retired if identity in removed else active).get(identity) != block:
            raise ValueError(f"The QA revision changed a preserved block: {identity}")
    if [page["id"] for page in after["stateLayout"]["current"]] != [page["id"] for page in current]:
        raise ValueError("The QA revision changed the six historical page identities")
    for field in ("origin", "family", "editorial"):
        if after["stateLayout"][field] != before["stateLayout"][field]:
            raise ValueError(f"The QA revision changed the original {field}")
    if after["stateLayout"]["additions"][:-2] != before["stateLayout"]["additions"]:
        raise ValueError("The QA revision changed previously published addition slots")
    for field in ("compilerPuzzlesRequired", "activityAfter", "referenceAfter"):
        if after.get(field) != before.get(field):
            raise ValueError(f"The QA revision changed puzzle requirements: {field}")
    return after


def build_headings(before):
    """Add three explicitly synthetic QA headings without changing any source block."""
    layout.validate(before)
    if len(before["pages"]) != 6 or before["stateLayout"]["version"] != 2:
        raise ValueError("The heading fixture requires the authentic six-page U3L5 owner")
    current = before["stateLayout"]["current"]
    original_blocks = layout._blocks(before)
    plan = deepcopy(current)
    additions = []
    for page, identity, slot, position in HEADING_ADDITIONS:
        if current[page]["id"] != f"page_{page:04d}" or identity in original_blocks:
            raise ValueError("The QA heading lost its historical page or acquired an existing identity")
        if position > len(plan[page]["blocks"]):
            raise ValueError("The QA heading insertion position is outside its original page")
        additions.append({
            "id": identity,
            "storage": {"page": 6, "block": slot},
            "progressPage": current[page]["id"],
            "block": {
                "type": "heading",
                "text": f"Título sintético QA de navegación: {identity}.",
            },
        })
        plan[page]["blocks"].insert(position, identity)
    # This independent variant starts at the same authenticated predecessor.
    # No real curricular title is invented, replaced, edited or retired.
    after = layout.reorder(before, plan, additions)
    layout.validate(after)
    layout.validate_transition(before, after)
    layout.validate_publication_transition(before, after)
    active = layout._blocks(after)
    if set(active) != set(original_blocks) | {item[1] for item in HEADING_ADDITIONS}:
        raise ValueError("The heading-only QA revision changed another block identity")
    for identity, block in original_blocks.items():
        if active.get(identity) != block:
            raise ValueError(f"A QA heading changed a historical block: {identity}")
    if [page["id"] for page in after["stateLayout"]["current"]] != [page["id"] for page in current]:
        raise ValueError("The QA headings changed historical page identities")
    for field in ("origin", "family", "editorial", "retired"):
        if after["stateLayout"].get(field) != before["stateLayout"].get(field):
            raise ValueError(f"The QA headings changed the original {field}")
    if after["stateLayout"]["additions"][:-len(HEADING_ADDITIONS)] != before["stateLayout"]["additions"]:
        raise ValueError("The QA headings changed previously published addition slots")
    for field in ("compilerPuzzlesRequired", "activityAfter", "referenceAfter"):
        if after.get(field) != before.get(field):
            raise ValueError(f"The QA headings changed puzzle requirements: {field}")
    return after


def add_finish_headings(before, additions, storage_page):
    """Append QA reading only; preserve every published block and contract."""
    layout.validate(before)
    current = before["stateLayout"]["current"]
    original_blocks = layout._blocks(before)
    plan = deepcopy(current)
    entries = []
    for page, identity, slot, position in additions:
        if identity in original_blocks or current[page]["id"] != f"page_{page:04d}":
            raise ValueError("A finish-regression heading lost its stable page or unique identity")
        entries.append({
            "id": identity,
            "storage": {"page": storage_page, "block": slot},
            "progressPage": current[page]["id"],
            "block": {"type": "heading", "text": f"Título sintético QA de Finalizar: {identity}."},
        })
        plan[page]["blocks"].insert(position, identity)
    after = layout.reorder(before, plan, entries)
    layout.validate(after)
    layout.validate_transition(before, after)
    layout.validate_publication_transition(before, after)
    active = layout._blocks(after)
    if set(active) != set(original_blocks) | {item[1] for item in additions}:
        raise ValueError("The finish fixture changed an unrelated active identity")
    if any(active[identity] != block for identity, block in original_blocks.items()):
        raise ValueError("A finish heading changed a published block or exercise")
    if [page["id"] for page in after["stateLayout"]["current"]] != [page["id"] for page in current]:
        raise ValueError("The finish fixture changed a historical page")
    expected = deepcopy(before["stateLayout"])
    expected["current"] = after["stateLayout"]["current"]
    expected["additions"] = after["stateLayout"]["additions"]
    if after["stateLayout"] != expected or after["stateLayout"]["additions"][:-len(entries)] != before["stateLayout"]["additions"]:
        raise ValueError("A finish heading changed a historical state owner or proof")
    if {k: v for k, v in before.items() if k not in {"pages", "stateLayout"}} != {
            k: v for k, v in after.items() if k not in {"pages", "stateLayout"}}:
        raise ValueError("A finish heading changed authored relationships, semantics or compiler requirements")
    return after


def finish_fixtures():
    raw = pinned_bytes(FINISH_COMMIT, FINISH_ASSET, FINISH_BLOB)
    before = json.loads(raw)
    if len(before["pages"]) != 7 or before["stateLayout"]["version"] != 2 or not before["compilerPuzzlesRequired"]:
        raise ValueError("The authenticated U3L6 finish fixture lost its seven pages or mandatory editors")
    blocks = layout._blocks(before)
    if sum(block["type"] == "cpp_compiler" for block in blocks.values()) != 2 or sum(
            block["type"] in {"multiple_choice", "fill_code", "inline_fill_code", "output_prediction"}
            for block in blocks.values()) != 11:
        raise ValueError("The authenticated U3L6 fixture no longer contains its eleven puzzles and two editors")
    # These independent candidates append after the six already published
    # additions, including the authentic headings on pages 4, 5 and 6.
    three = add_finish_headings(before, FINISH_HEADINGS_23, 8)
    sixth = add_finish_headings(before, FINISH_HEADING_6, 8)
    plain = {
        "id": "qa_finish_reading_only", "title": "QA de Finalizar con lectura pendiente",
        "pages": [
            {"blocks": [{"type": "paragraph", "text": "Primera página de lectura QA."}]},
            {"blocks": [{"type": "paragraph", "text": "Última página de lectura QA."}]},
        ],
    }
    theory = layout.prepare_v2(plain, "es", {"es": plain})
    theory_after = add_finish_headings(theory, ((0, "qa_finish_heading_theory", 0, 0),), 2)
    return raw, {"u3l6-headings-23.json": three, "u3l6-heading-6.json": sixth,
                 "finish-theory-before.json": theory, "finish-theory-after.json": theory_after}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--output-dir", type=Path, required=True)
    args = parser.parse_args()
    raw = pinned_bytes()
    before = json.loads(raw)
    after = build(before)
    headings = build_headings(before)
    finish_raw, finish_variants = finish_fixtures()
    args.output_dir.mkdir(parents=True, exist_ok=True)
    (args.output_dir / "before.json").write_bytes(raw)
    (args.output_dir / "after.json").write_text(
        json.dumps(after, ensure_ascii=False, indent=2) + "\n", encoding="utf-8", newline="\n")
    (args.output_dir / "headings.json").write_text(
        json.dumps(headings, ensure_ascii=False, indent=2) + "\n", encoding="utf-8", newline="\n")
    (args.output_dir / "u4l2-before.json").write_bytes(
        pinned_bytes(LOOP_PREVIOUS_COMMIT, LOOP_PREVIOUS_ASSET, LOOP_PREVIOUS_BLOB))
    (args.output_dir / "u3l6-before.json").write_bytes(finish_raw)
    for asset, blob, name in FINISH_INDEXES:
        (args.output_dir / name).write_bytes(pinned_bytes(FINISH_COMMIT, asset, blob))
    for name, document in finish_variants.items():
        (args.output_dir / name).write_text(
            json.dumps(document, ensure_ascii=False, indent=2) + "\n", encoding="utf-8", newline="\n")
    print("PASS authenticated U3L5 paragraph additions on pages 2 and 5, "
          "note retirement, independent QA headings on pages 2/3 without retirement, "
          "direct publication transitions and unchanged puzzle contracts; authentic U3L6 plus "
          "independent QA headings on pages 2/3 or 6, preserved physical indexes, and isolated reading-only finish fixture")


if __name__ == "__main__":
    main()
