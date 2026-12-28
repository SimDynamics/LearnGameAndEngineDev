"""Generate U6L11 acceptance fixtures outside the published curriculum."""
import argparse
from copy import deepcopy
import hashlib
import json
from pathlib import Path

import course_edition
import operation_sequence
import stable_state_layout as state


LESSON = (Path(__file__).resolve().parents[2] / "app/src/main/assets/content/es/programming"
          / "cpp_fundamentals/edition_es_1__funciones_y_contratos"
          / "lesson_redondeo_deliberado_y_conversion_segura.json")
# The first code sample on a page is not always the solution.
OWNERS = {
    3: ("block_0002_0014", "block_0002_0025"),
    5: ("block_0004_0012", "block_0004_0014"),
    7: ("block_0006_0022", "block_0006_0032"),
    11: ("block_0010_0014", "block_0010_0016"),
    12: ("block_0011_0015", "block_0011_0027"),
    13: ("block_0012_0013", "block_0012_0023"),
}


def report(marks, collisions, rejected, conserved=1):
    return ("Marcas:" + "".join(f" {mark}" for mark in marks)
            + f"\nColisiones: {collisions}\nRechazados: {rejected}\nDatos conservados: {conserved}")


def cases_for(page, editor):
    """Use published outputs verbatim and independent oracles for forced intermediates."""
    public = {case["standardInput"]: case["outputs"] for case in editor["outputCheck"]["cases"]}

    def ordinary(stdin, values, seed=None):
        case = dict(standardInput=stdin, expectedOutputs=public[stdin], mode="ordinary", values=values)
        if seed is not None:
            case["initialDestination"] = seed
        return case

    if page == 3:
        cases = [ordinary("-1.75", ["-1.75"])]
        forced = dict(forceInteger="42")
    elif page == 5:
        values = ["1.75", "-1.25", "2.5", "-2.5", "-100.0", "-100.25", "0.0"]
        cases = [ordinary("", values, 37)]
        tail = "\n1:-1\n1:3\n1:-3\n1:-100\n0:-100\n1:0"
        forced = dict(forceInteger="1:42" + tail, forceRejected="0:37" + tail)
    elif page == 7:
        cases = [ordinary("99.75 37", ["99.75"], 37), ordinary("100.25 37", ["100.25"], 37)]
        forced = dict(forceInteger="1:42", forceRejected="0:37")
    elif page == 11:
        values = ["0.25", "0.4", "-0.25", "2.5", "2.75", "-2.5", "100.25", "2.5"]
        cases = [ordinary("", values, 0)]
        # Skipping the first insertion merely delays it until the next zero.
        # The trace must distinguish those two runs even with identical stdout.
        forced = dict(forceInteger=report([42, 0, 3, -3], 3, 1), forceRejected=report([0, 3, -3], 3, 2),
                      forceLookup=report([0, 3, -3], 4, 1), forceComparisonFalse=report([0, 3, -3], 4, 1, 0))
    elif page == 12:
        values = ["-100.0", "100.0", "99.5", "-99.5"]
        cases = [ordinary("4 " + " ".join(values), values, 0), ordinary("0", [], 0)]
        forced = dict(forceInteger=report([42, 100, -100], 1, 0), forceRejected=report([100, -100], 1, 1),
                      forceLookup=report([100, -100], 2, 0), forceComparisonFalse=report([-100, 100], 2, 0, 0))
    elif page == 13:
        cases = [ordinary("3 101.0 0.25 102.0", ["101.0", "0.25", "102.0"], 0),
                 ordinary("3 -2.5 101.0 -2.75", ["-2.5", "101.0", "-2.75"], 0)]
        forced = dict(forceInteger=report([42], 0, 2), forceRejected=report([], 0, 3),
                      forceLookup=report([], 1, 2), forceComparisonFalse=report([0], 0, 2, 0))
    else:
        raise ValueError(f"No procedural fixture for page {page}")
    for mode, output in forced.items():
        case = dict(cases[0], mode=mode, expectedOutputs=[output, output + "\n"])
        if mode == "forceInteger":
            case["forcedValue"] = 42
        cases.append(case)
    return cases


def attach_editor(document, page, owner, editor):
    steps = ["round", "toInt"]
    writer = lookup = None
    if page != 3:
        steps = ["finite", "closedInterval", *steps, "writeOnSuccess"]
        writer = "redondearEntero"
    if page == 5:
        steps.append("sameDestination")
    if page in (11, 12, 13):
        steps.extend(["lookupOnSuccess", "appendUnique", "compareOriginal"])
        lookup = "contiene"
    operation_sequence.attach(document, owner, steps, cases_for(page, editor),
                              minimum=-100, maximum=100, writer=writer, lookup=lookup)


def revise(previous, draft):
    revised = state.publication_history.revise(
        previous, draft, previous["stateLayout"]["current"], {}, {}, state.state_fingerprint)
    state.validate_transition(previous, revised)
    return revised


def configure(before):
    """Prepare a curriculum revision without rewriting a previously adopted objective."""
    after = deepcopy(before)
    blocks = state._blocks(before)
    for page, (owner, _) in OWNERS.items():
        attach_editor(after, page, owner, blocks[owner])
    if after == before:
        state.validate(after)
        return after
    return revise(before, after)


def pair(source=LESSON):
    raw = source.read_bytes()
    before = state.parse_json(raw.decode("utf-8-sig"))
    after = configure(before)
    if before == after:
        # Keep the migration test meaningful once this contract is published.
        history = after["stateLayout"].get("publicationHistory", [])
        for index in reversed(range(len(history))):
            earlier = history[index]["source"]
            if any(entry["activity"] == OWNERS[3][0]
                   for entry in earlier.get("compilerProcedureRequirements", [])):
                continue
            before = deepcopy(earlier)
            if index:
                before["stateLayout"]["publicationHistory"] = deepcopy(history[:index])
            state.validate(before)
            raw = json.dumps(before, ensure_ascii=False).encode("utf-8")
            break
        else:
            raise ValueError("Expected an authenticated predecessor for the migration test")
    return raw, before, after


def reader_fixture(document):
    owner, reference = OWNERS[7]
    blocks = state._blocks(document)
    remapped = "block_0000_0000"

    def remap(key):
        check = next(c for c in document[key] if c["activity"] == owner)
        return [dict(check, activity=remapped)]

    return course_edition.prepare_edition_lesson({
        "id": document["id"].rsplit("__", 1)[0] + "__prueba_procedimientos",
        "title": "Redondeo y destino",
        "pages": [{"blocks": [blocks[owner], blocks[reference]]},
                  {"blocks": [{"type": "paragraph", "text": "Fin de la comprobación."}]}],
        "compilerPuzzlesRequired": True,
        "referenceAfter": [{"activity": remapped, "blocks": ["block_0000_0001"]}],
        "compilerInputChecks": remap("compilerInputChecks"),
        "compilerProcedureRequirements": remap("compilerProcedureRequirements"),
    }, document["courseEdition"])


def edited_fixture(document):
    edited = deepcopy(document)
    identity = "block_0000_0001"
    paragraph = state._blocks(edited)[identity]
    paragraph["text"] += " Observa la marca más cercana."
    for field in edited.get("textSemantics", {}).get("fields", []):
        if field["block"] == identity and field["path"] == "/text":
            field["sourceSha256"] = hashlib.sha256(paragraph["text"].encode()).hexdigest()
    return revise(document, edited)


def generate(source, output):
    raw, before, after = pair(source)
    output.mkdir(parents=True, exist_ok=True)

    def write(name, document):
        (output / name).write_text(json.dumps(document, ensure_ascii=False), encoding="utf-8")

    (output / "before.json").write_bytes(raw)
    write("after.json", after)
    write("reader.json", reader_fixture(after))
    write("edited.json", edited_fixture(after))
    blocks = state._blocks(before)
    for page, (_, reference) in OWNERS.items():
        (output / f"p{page}_correcta.cpp").write_text(blocks[reference]["code"], encoding="utf-8")
    for name in ("missing", "incomplete"):
        invalid = deepcopy(after)
        entry = next(c for c in invalid["compilerInputChecks"] if c["activity"] == OWNERS[3][0])
        if name == "missing":
            del entry["referenceChecks"]
        else:
            entry["referenceChecks"][0]["operations"].remove("round")
        write(name + ".json", invalid)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("output", type=Path)
    parser.add_argument("--source", type=Path, default=LESSON)
    arguments = parser.parse_args()
    generate(arguments.source, arguments.output)
    print("OPERATION_FIXTURE_OK")
