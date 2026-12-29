"""Build function-flow QA revisions, defaulting to the return and selection exercises."""
import argparse
from copy import deepcopy
import hashlib
import json
from pathlib import Path

import course_edition
import function_flow
import stable_state_layout as state


LESSON = (Path(__file__).resolve().parents[2] / "app/src/main/assets/content/es/programming"
          / "cpp_fundamentals/edition_es_1__funciones_y_contratos"
          / "lesson_tipo_de_retorno_explicito_y_deducido.json")
# Stable editor and solution identities. The first example on page 8 must keep
# its deliberate truncation and original stdout-only objective.
OWNERS = {
    "6": ("block_0005_0007", "block_0005_0009"),
    "7": ("block_0006_0007", "block_0006_0018"),
    "8": ("block_0007_0003", None),
    "8b": ("block_0007_0016", "block_0007_0027"),
    "12": ("block_0011_0012", "block_0011_0014"),
    "13": ("block_0012_0014", "block_0012_0033"),
    "14": ("block_0013_0012", "block_0013_0029"),
}
ADDITIONAL_INPUTS = {
    "7": ["9 -8", "9 -9", "-10 7", "-3 10", "5 5", "8 1", "-10 -9", "-10 0", "10 9", "1 0", "0 1", "-1 1"],
    "8b": ["-4 5", "9 4", "3 -4", "-9 -9", "9 9", "7 -7", "10 -10", "-10 10", "9 10", "0 0", "-1 0", "0 -1"],
    "13": ["0 0", "0 21", "1 0 0", "1 1 0", "1 20 20", "1 19 20", "2 1 0 -1", "2 20 1 21", "2 2 3 20",
           "8 20 1 20 5 0 15 20 10 0", "4 20 1 7 1 1", "6 4 9 2 20 9 21 8"],
    "14": ["0 21", "0 -1", "1 20 20", "9 20 20 20 20 20 20 20 20 20 19", "2 5 4 -1", "2 6 8 21",
           "2 1 0 0", "2 20 1 19", "8 20 20 20 20 20 20 20 20 0", "5 3 7 4 6 7 4", "4 2 15 19 21 13", "0 20"],
}


def outputs(text):
    return [text, text + "\n"]


def report(selected, count, total=None):
    values = "".join(f"[{value}]" for value in selected)
    score = sum(selected) if total is None else total
    return f"Cantidad:{len(selected)};Total:{score}\nSeleccion:{values}\nOriginal:{count}"


def vector_input(stdin):
    if not stdin:
        return [2, 7, 4, 7], 4
    count, *values, limit = map(int, stdin.split())
    if len(values) != count:
        raise ValueError(f"Incomplete exercise input {stdin!r}")
    return values, limit


def probe(page, stdin):
    if page in ("7", "8b"):
        left, right = map(int, stdin.split())
        answer = f"Media:{(left + right) / 2:g};Mayor:{max(left, right)}"
    else:
        values, limit = vector_input(stdin)
        valid = len(values) <= 8 and all(0 <= value <= 20 for value in [*values, limit])
        answer = report([v for v in values if v > limit], len(values)) if valid else "Datos invalidos"
    return dict(standardInput=stdin, outputs=outputs(answer))


def extend_probes(document):
    checks = {item["activity"]: item for item in document["compilerInputChecks"]}
    for page, inputs in ADDITIONAL_INPUTS.items():
        check = checks[OWNERS[page][0]]
        existing = {case["standardInput"] for case in check["probes"]}
        check["probes"].extend(probe(page, stdin) for stdin in inputs if stdin not in existing)


def scalar_cases(case, functions):
    stdin = case["standardInput"]
    a, b = map(int, stdin.split()) if stdin else (4, 9)
    ordinary = dict(standardInput=stdin, expectedOutputs=case["outputs"], mode="ordinary", values=[a, b])
    result = [ordinary]
    for index, (_, role, _) in enumerate(functions):
        mean, maximum = (a + b) / 2, max(a, b)
        if role == "mean":
            forced = mean = -3
        else:
            forced = maximum = 5
        output = f"Media:{mean:g};Mayor:{maximum}"
        result.append(dict(ordinary, mode="forceResult", functionIndex=index, forcedValue=forced,
                           expectedOutputs=outputs(output)))
    return result


def list_cases(public, probes):
    authored = {case["standardInput"]: case["outputs"] for case in [*probes, *public]}
    cases = []
    for stdin in ("", "4 4 7 4 7 4", "0 4", "0 21", "1 21 4", "2 3 8 5", "2 0 8 0"):
        if stdin in authored:
            values, limit = vector_input(stdin)
            cases.append(dict(standardInput=stdin, expectedOutputs=authored[stdin], mode="ordinary",
                              values=values, limit=limit))
    # Use a nonempty selection with a repeated value. Change one intermediate
    # at a time, leaving stdin and every other input identical to the base.
    base = cases[0]
    cases.extend([
        dict(base, mode="forceRejected", expectedOutputs=outputs("Datos invalidos")),
        dict(base, mode="forceSelection", selection=[5, 9, 5], expectedOutputs=outputs(report([5, 9, 5], 4))),
        dict(base, mode="forceResult", functionIndex=2, forcedValue=16, expectedOutputs=outputs(report([7, 7], 4, 16))),
        dict(base, mode="forceOriginalSize", forcedValue=1, expectedOutputs=outputs(report([7, 7], 1))),
    ])
    return cases


def author(document):
    blocks = state._blocks(document)
    extend_probes(document)
    for page in ("6", "7", "8b"):
        owner = OWNERS[page][0]
        public = blocks[owner]["outputCheck"]["cases"]
        functions = [("media", "mean", "deduced" if page == "8b" else "trailing"),
                     ("mayor", "maximum", "trailing" if page == "8b" else "deduced")]
        samples = [public[0]]
        if page != "6":
            # Exercise both returns with a second input, not just a correct
            # program that delegates only for the first visible example.
            second = "-7 -2" if page == "7" else "4 9"
            samples.append(next(case for case in public if case["standardInput"] == second))
        for group in ([[fn] for fn in functions] if page == "6" else [functions]):
            cases = [c for sample in samples for c in scalar_cases(sample, group)]
            function_flow.attach(document, owner, group, cases, minimum=-10, maximum=10)
    functions = [("datosValidos", "validateRange", "trailing"), ("seleccionar", "filterGreater", "trailing"),
                 ("total", "sum", "trailing")]
    for page in ("12", "13", "14"):
        owner = OWNERS[page][0]
        public = blocks[owner]["outputCheck"]["cases"]
        probes = entry(document, page)["probes"] if page in ADDITIONAL_INPUTS else []
        function_flow.attach(document, owner, functions, list_cases(public, probes), minimum=0, maximum=20,
                             max_count=8, placement="prototypeBeforeMain")


def revise(before, draft):
    result = state.publication_history.revise(
        before, draft, before["stateLayout"]["current"], {}, {}, state.state_fingerprint)
    state.validate_transition(before, result)
    return result


def configure(before, author_lesson=author):
    """Create a validated revision, or keep an already integrated one intact."""
    draft = deepcopy(before)
    author_lesson(draft)
    if draft == before:
        state.validate(before)
        return draft
    return revise(before, draft)


def pair(source=LESSON, author_lesson=author):
    raw = source.read_bytes()
    before = state.parse_json(raw.decode("utf-8-sig"))
    after = configure(before, author_lesson)
    if before == after:
        # After integration use the real predecessor for the migration test.
        history = before["stateLayout"].get("publicationHistory", [])
        for index in reversed(range(len(history))):
            previous = history[index]["source"]
            if any(ref["kind"] == "functionFlow" for check in previous.get("compilerInputChecks", [])
                   for ref in check.get("referenceChecks", [])):
                continue
            before = deepcopy(previous)
            if index:
                before["stateLayout"]["publicationHistory"] = deepcopy(history[:index])
            state.validate(before)
            raw = json.dumps(before, ensure_ascii=False).encode("utf-8")
            break
        else:
            raise ValueError("Expected a published predecessor without function flows")
    return raw, before, after


def entry(document, page, key="compilerInputChecks"):
    return next(check for check in document[key] if check["activity"] == OWNERS[page][0])


def reader_fixture(document, *, exercise=OWNERS["13"], suffix="prueba_seleccion", title="Selección y suma"):
    owner, reference = exercise
    blocks = state._blocks(document)
    identity = "block_0000_0000"

    def remap(field):
        original = next(item for item in document[field] if item["activity"] == owner)
        return [dict(original, activity=identity)]

    return course_edition.prepare_edition_lesson({
        "id": document["id"].rsplit("__", 1)[0] + "__" + suffix,
        "title": title,
        "pages": [{"blocks": [blocks[owner], blocks[reference]]},
                  {"blocks": [{"type": "paragraph", "text": "Fin de la comprobación."}]}],
        "compilerPuzzlesRequired": True,
        "referenceAfter": [{"activity": identity, "blocks": ["block_0000_0001"]}],
        "compilerInputChecks": remap("compilerInputChecks"),
        "compilerProcedureRequirements": remap("compilerProcedureRequirements"),
    }, document["courseEdition"])


def edited_fixture(document, question="¿Cuántas sillas quedan libres?"):
    draft = deepcopy(document)
    identity = "block_0000_0001"
    paragraph = state._blocks(draft)[identity]
    paragraph["text"] += " " + question
    for field in draft.get("textSemantics", {}).get("fields", []):
        if field["block"] == identity and field["path"] == "/text":
            field["sourceSha256"] = hashlib.sha256(paragraph["text"].encode()).hexdigest()
    return revise(document, draft)


def revised_fixture(document):
    draft = deepcopy(document)
    for spec in entry(draft, "6")["referenceChecks"]:
        functions = [(fn["name"], role, form) for fn, role, form in
                     zip(spec["signatures"], spec["operations"], spec["forms"], strict=True)]
        function_flow.attach(draft, OWNERS["6"][0], functions, spec["cases"], minimum=-11, maximum=11, revision=2)
    return revise(document, draft)


def generate(source, output):
    raw, before, after = pair(source)
    edited = edited_fixture(after)
    revised = revised_fixture(edited)
    output.mkdir(parents=True, exist_ok=True)

    def write(name, document):
        (output / name).write_text(json.dumps(document, ensure_ascii=False), encoding="utf-8")

    (output / "before.json").write_bytes(raw)
    write("after.json", after)
    write("reader.json", reader_fixture(after))
    write("edited.json", edited)
    write("revised.json", revised)
    blocks = state._blocks(before)
    for page, (editor, reference) in OWNERS.items():
        source_code = blocks[reference]["code"] if reference else blocks[editor]["initialCode"]
        (output / f"p{page}_referencia.cpp").write_text(source_code, encoding="utf-8")
    missing = deepcopy(after)
    del entry(missing, "7")["referenceChecks"]
    write("missing.json", missing)
    incomplete = deepcopy(after)
    entry(incomplete, "6")["referenceChecks"].pop()
    write("incomplete.json", incomplete)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("output", type=Path)
    parser.add_argument("--source", type=Path, default=LESSON)
    args = parser.parse_args()
    generate(args.source, args.output)
    print("FLOW_FIXTURE_OK")
