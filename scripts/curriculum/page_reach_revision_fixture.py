"""Reproduce historical U3L5 page access after isolated paragraph additions.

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
REPLACEMENTS = (
    (1, "block_0001_0004", "qa_added_paragraph_page_2", 3),
    (4, "block_0004_0004", "qa_added_paragraph_page_5", 4),
)


def pinned_bytes():
    raw = subprocess.check_output(["git", "show", f"{COMMIT}:{ASSET}"], cwd=ROOT)
    actual = hashlib.sha1(b"blob " + str(len(raw)).encode("ascii") + b"\0" + raw).hexdigest()
    if actual != BLOB:
        raise ValueError("The U3L5 page-reach predecessor differs from its pinned Git blob")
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


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--output-dir", type=Path, required=True)
    args = parser.parse_args()
    raw = pinned_bytes()
    after = build(json.loads(raw))
    args.output_dir.mkdir(parents=True, exist_ok=True)
    (args.output_dir / "before.json").write_bytes(raw)
    (args.output_dir / "after.json").write_text(
        json.dumps(after, ensure_ascii=False, indent=2) + "\n", encoding="utf-8", newline="\n")
    print("PASS authenticated U3L5 paragraph additions on pages 2 and 5, "
          "note retirement, direct publication transition and unchanged puzzle contracts")


if __name__ == "__main__":
    main()
