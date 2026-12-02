"""Pinned U3L7 output-label proposal for native exact-prediction QA.

Only a QA destination is written. Published assets, answers and histories are
read from one immutable Git publication; no fetch or active-file fallback is
used. Work remains responsible for integrating its editorial lesson revision.
"""
from __future__ import annotations

import argparse
from copy import deepcopy
import hashlib
import json
import os
from pathlib import Path
import stat
import subprocess

import code_format_compat
import stable_state_layout as layout

ROOT = Path(__file__).resolve().parents[2]
COMMIT = "d083c906c94f70c8bf4a4088dfc3fb5b9d2a40a7"
RELATIVE = ("app/src/main/assets/content/es/programming/cpp_fundamentals/"
            "edition_es_1__expresiones_y_decisiones/lesson_decisiones_compuestas_y_pruebas.json")
SOURCE_SHA256 = "ce1a056488423d843b3e86ff41b02ee4b972e04f028fec2ed8cefef51462f171"
SOURCE_BLOB = "abe891c48570368ea6458b58b18064d152245f96"
INDEX_SOURCES = {
    "course.json": (
        "app/src/main/assets/content/es/programming/cpp_fundamentals/course_cpp_fundamentals.json",
        "f7557d5dfdcf2b644f6a511e128729f9d5a2cd85ade8bdbce7393c423f442576",
        "a26324ca155efcbece1cf731348b0ff7b2367cab"),
    "unit.json": (
        "app/src/main/assets/content/es/programming/cpp_fundamentals/edition_es_1__expresiones_y_decisiones/"
        "unit_edition_es_1__expresiones_y_decisiones.json",
        "a9f21b994150697f4a47f8b2b5f6880e0d3ceb37b881850a17df8d15caa4b693",
        "bf7eb7157995ffe259005340735c89e5db29c357"),
}
IDENTITY = "block_0005_0001"
BEFORE_ANSWER = "Libres: 4\nAntes: 3"
AFTER_ANSWER = "Libres: 4\nPlazas usadas al inicio: 3"


def _published_bytes(relative: str, expected_sha256: str, expected_blob: str) -> bytes:
    environment = dict(os.environ, GIT_NO_LAZY_FETCH="1", GIT_NO_REPLACE_OBJECTS="1", GIT_TERMINAL_PROMPT="0")
    payload = subprocess.check_output(
        ["git", "--no-optional-locks", "-c", f"safe.directory={ROOT}", "show", f"{COMMIT}:{relative}"],
        cwd=ROOT, env=environment, stderr=subprocess.PIPE)
    blob = hashlib.sha1(f"blob {len(payload)}\0".encode("ascii") + payload).hexdigest()
    if hashlib.sha256(payload).hexdigest() != expected_sha256 or blob != expected_blob:
        raise ValueError("Output-label QA source differs from the pinned complete U3L7 publication")
    return payload


def historical_bytes() -> bytes:
    return _published_bytes(RELATIVE, SOURCE_SHA256, SOURCE_BLOB)


def historical_index_bytes(name: str) -> bytes:
    if name not in INDEX_SOURCES:
        raise ValueError("Unknown output-label course-edition index")
    return _published_bytes(*INDEX_SOURCES[name])


def candidate() -> tuple[dict, dict]:
    before = json.loads(historical_bytes())
    layout.validate(before)
    original = layout._blocks(before)[IDENTITY]
    if original.get("type") != "output_prediction" or original.get("answers") != [BEFORE_ANSWER]:
        raise ValueError("Pinned output-label prediction lost its original exact answer")
    tokens = code_format_compat._cpp_tokens(original["code"])
    target = 'literal:"Antes: "'
    if tokens.count(target) != 1:
        raise ValueError("Pinned output-label prediction has an ambiguous source literal")
    after = layout.revise_output_label(before, IDENTITY, tokens.index(target), "Plazas usadas al inicio: ", 1)
    revised = layout._blocks(after)[IDENTITY]
    expected = deepcopy(original)
    expected["code"] = original["code"].replace('"Antes: "', '"Plazas usadas al inicio: "')
    expected["answers"] = [AFTER_ANSWER]
    if revised != expected or layout._blocks(before)[IDENTITY] != original:
        raise ValueError("Output-label QA revision changed more than its paired C++ literal and answer line")
    for field in ("origin", "family", "current", "additions", "retired", "retirementHistory",
                  "choiceRevisions", "sourceFormatRevisions"):
        if after["stateLayout"].get(field) != before["stateLayout"].get(field):
            raise ValueError(f"Output-label QA revision rewrote existing history: {field}")
    old_editorial = before["stateLayout"].get("editorial", [])
    new_editorial = after["stateLayout"].get("editorial", [])
    if len(new_editorial) != len(old_editorial) + 1 or new_editorial[:-1] != old_editorial:
        raise ValueError("Output-label QA did not append exactly its authenticated editorial edge")
    return before, after


def chain_candidate(after: dict | None = None) -> dict:
    if after is None:
        _, after = candidate()
    block = layout._blocks(after)[IDENTITY]
    spans = next(field["spans"] for field in after["textSemantics"]["fields"]
                 if field["block"] == IDENTITY and field["path"] == "/question")
    prose = layout.revise_ordinary_editorial(after, IDENTITY, {"question": {
        "text": block["question"] + " Conserva el orden de los dos renglones.", "spans": deepcopy(spans)}})
    index = code_format_compat._cpp_tokens(layout._blocks(prose)[IDENTITY]["code"]).index(
        'literal:"Plazas usadas al inicio: "')
    chain = layout.revise_output_label(prose, IDENTITY, index, "Plazas ocupadas inicialmente: ", 1)
    if layout._blocks(chain)[IDENTITY]["answers"] != ["Libres: 4\nPlazas ocupadas inicialmente: 3"]:
        raise ValueError("The output-label history chain changed its values or line order")
    layout.validate_transition(after, chain)
    return chain


def json_bytes(value: dict) -> bytes:
    return (json.dumps(value, ensure_ascii=False, indent=2, allow_nan=False) + "\n").encode("utf-8")


def export(output: Path) -> Path:
    output = Path(os.path.abspath(output))
    for entry in (output, *output.parents):
        try:
            attributes = entry.lstat()
        except FileNotFoundError:
            continue
        if stat.S_ISLNK(attributes.st_mode) or getattr(attributes, "st_file_attributes", 0) & 0x400:
            raise ValueError("Output-label QA destination cannot follow links or reparse points")
    output = output.resolve()
    if output.is_relative_to(ROOT) and not output.is_relative_to(ROOT / "out") and not output.is_relative_to(ROOT / "build"):
        raise ValueError("Output-label QA cannot replace source files")
    for parent in (output, *output.parents):
        if parent == ROOT:
            break
        if (parent / ".git").exists():
            raise ValueError("Output-label QA cannot write another checkout")
    before, after = candidate()
    chain = chain_candidate(after)
    payloads = {"before.json": historical_bytes(), "after.json": json_bytes(after), "chain.json": json_bytes(chain)}
    payloads.update({name: historical_index_bytes(name) for name in INDEX_SOURCES})
    originals = layout._blocks(before)[IDENTITY]
    revised = layout._blocks(after)[IDENTITY]
    manifest = {
        "commit": COMMIT, "relative": RELATIVE, "sourceBlob": SOURCE_BLOB, "stableId": IDENTITY,
        "beforeSha256": hashlib.sha256(payloads["before.json"]).hexdigest(),
        "afterSha256": hashlib.sha256(payloads["after.json"]).hexdigest(),
        "chainSha256": hashlib.sha256(payloads["chain.json"]).hexdigest(),
        "beforeBlockSha256": layout.fingerprint(originals), "afterBlockSha256": layout.fingerprint(revised),
        "beforeAnswer": BEFORE_ANSWER, "afterAnswer": AFTER_ANSWER,
    }
    payloads["manifest.json"] = json_bytes(manifest)
    for name, payload in payloads.items():
        target = output / name
        if target.exists() or target.is_symlink():
            attributes = target.lstat()
            if (not stat.S_ISREG(attributes.st_mode) or getattr(attributes, "st_file_attributes", 0) & 0x400
                    or target.read_bytes() != payload):
                raise FileExistsError("Refusing to replace an existing output-label QA document")
    output.mkdir(parents=True, exist_ok=True)
    for name, payload in payloads.items():
        target = output / name
        if not target.exists():
            with target.open("xb") as stream:
                stream.write(payload)
    return output / "manifest.json"


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output-dir", required=True, type=Path)
    arguments = parser.parse_args()
    export(arguments.output_dir)
    print(f"Verified exact output-label fixture pair from {COMMIT}; curriculum unchanged.")
