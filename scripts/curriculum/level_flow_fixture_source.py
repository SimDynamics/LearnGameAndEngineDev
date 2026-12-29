"""Author validation, adjustment and counting contracts in a QA copy of the lesson."""
import argparse
from copy import deepcopy
import json
from pathlib import Path
import re

import function_flow
import function_flow_fixture_source as fixtures
import stable_state_layout as state


LESSON = (Path(__file__).resolve().parents[2] / "app/src/main/assets/content/es/programming"
          / "cpp_fundamentals/edition_es_1__funciones_y_contratos"
          / "lesson_construir_funciones_desde_un_contrato.json")
OWNERS = {
    "4": ("block_0003_0015", "block_0003_0027"),
    "5": ("block_0004_0012", "block_0004_0022"),
    "7": ("block_0006_0005", "block_0006_0007"),
    "10": ("block_0009_0015", "block_0009_0017"),
    "11": ("block_0010_0008", "block_0010_0024"),
    "14": ("block_0013_0005", "block_0013_0014"),
    "15": ("block_0014_0014", "block_0014_0029"),
}
NAMES = dict(validateLevels="datosValidos", clampLevel="limitarNivel", adjustLevels="ajustarNiveles",
             countCeiling="contarAlLimite")
LITERALS = {"7": [8, 1, -2, 6], "10": [-3, 2, 9]}
# Select ordinary traces from existing public cases and private probes. Leave room
# for three independent changes on a valid nonempty input in each complete flow.
INPUTS = {
    "11": ["4 -10 0 6 10", "0", "3 1 4 5", "1 -10", "1 11", "8 0 0 0 0 0 0 0 0",
           "9 0 0 0 0 0 0 0 0 0", "4 3 4 5 6", "2 8 11"],
    "14": ["1 4", "3 -2 3 6", "3 -2 3 4", "3 -2 3 3", "0", "2 1 11", "9 1 2 3 4 5 6 7 8 9",
           "8 -10 1 2 3 4 5 6 10", "2 4 8"],
    "15": ["4 -10 0 6 10", "0", "3 1 3 2", "1 5", "1 11", "8 0 0 0 0 0 0 0 0",
           "9 0 0 0 0 0 0 0 0 0", "4 3 4 5 6", "6 4 1 -1 5 10 -11"],
}


def entry(document, page, key="compilerInputChecks"):
    return next(item for item in document[key] if item["activity"] == OWNERS[page][0])


def level_cases(page, public, probes, ceiling, forced_result):
    authored = {case["standardInput"]: case["outputs"] for case in [*probes, *public]}
    cases = []
    for stdin in INPUTS.get(page, [case["standardInput"] for case in public]):
        numbers = list(map(int, stdin.split()))
        values = LITERALS.get(page, numbers if page == "5" else numbers[1:])
        cases.append(dict(standardInput=stdin, values=values, mode="ordinary", expectedOutputs=authored[stdin]))
    if page == "4":
        return cases  # Includes both decisions on unchanged inputs.
    base = cases[0]
    if page == "5":
        cases.append(dict(base, mode="forceResult", functionIndex=0, forcedValue=forced_result,
                          expectedOutputs=fixtures.outputs(f"{base['values'][0]}:{forced_result}")))
        return cases

    def report(adjusted, total=None):
        message = "Niveles:" + "".join(f" {v}" for v in adjusted)
        if page != "7":
            message += f"\nAl limite: {adjusted.count(ceiling) if total is None else total}"
        return fixtures.outputs(message)

    adjusted = [min(ceiling, max(0, n)) for n in base["values"]]
    cases.append(dict(base, mode="forceElement", forcedValue=1, expectedOutputs=report([1, *adjusted[1:]])))
    if page != "7":
        total = adjusted.count(ceiling) + 1
        cases.append(dict(base, mode="forceRejected", expectedOutputs=fixtures.outputs("Lecturas invalidas")))
        cases.append(dict(base, mode="forceResult", functionIndex=3, forcedValue=total,
                          expectedOutputs=report(adjusted, total)))
    return cases


def author_page(document, page, *, forced_result=2, revision=1):
    owner = OWNERS[page][0]
    public = state._blocks(document)[owner]["outputCheck"]["cases"]
    probes = entry(document, page)["probes"] if page in INPUTS else []
    roles = {"4": ["validateLevels"], "5": ["clampLevel"], "7": ["clampLevel", "adjustLevels"]}.get(
        page, function_flow.LEVEL_PIPELINE)
    free = page in ("10", "15")
    functions = [(role if free else NAMES[role], role, "explicit") for role in roles]
    preserve = {"4": "definitions", "7": "rangeBinding", "11": "program", "14": "definitions"}.get(page, "none")
    ceiling = 4 if page in ("14", "15") else 6
    cases = level_cases(page, public, probes, ceiling, forced_result)
    function_flow.attach(document, owner, functions, cases, minimum=-10, maximum=10, max_count=8,
                         placement="byRole" if free else "beforeMain", revision=revision,
                         floor=0, ceiling=ceiling, preserve=preserve)


def author(document):
    for page in OWNERS:
        author_page(document, page)


def configure(before):
    return fixtures.configure(before, author)


def pair(source=LESSON):
    return fixtures.pair(source, author)


def reader_fixture(document):
    return fixtures.reader_fixture(document, exercise=OWNERS["15"], suffix="prueba_niveles",
                                   title="Ajuste de luces")


def edited_fixture(document):
    return fixtures.edited_fixture(document, "¿Qué brillo tendrá cada luz?")


def revised_fixture(document):
    draft = deepcopy(document)
    author_page(draft, "5", forced_result=3, revision=2)
    return fixtures.revise(document, draft)


def reference_source(blocks, page):
    owner, reference = OWNERS[page]
    source = blocks[reference]["code"]
    if page != "14":
        return source
    # The solution shows only the two missing definitions. Fill their exact slots.
    program = blocks[owner]["initialCode"]
    definitions = re.split(r"\r?\n\r?\n(?=int )", source.strip())
    if len(definitions) != 2:
        raise ValueError("Expected the two missing definitions in the solution")
    for definition in definitions:
        declaration = definition.split(" {", 1)[0] + ";"
        if program.count(declaration) != 1:
            raise ValueError(f"Missing unique declaration {declaration}")
        program = program.replace(declaration, definition)
    return program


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
    for page in OWNERS:
        (output / f"p{page}_referencia.cpp").write_text(reference_source(blocks, page), encoding="utf-8")
    missing = deepcopy(after)
    del entry(missing, "4")["referenceChecks"]
    write("missing.json", missing)
    incomplete = deepcopy(after)
    cases = entry(incomplete, "10")["referenceChecks"][0]["cases"]
    cases[:] = [c for c in cases if c["mode"] != "forceElement"]
    write("incomplete.json", incomplete)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("output", type=Path)
    parser.add_argument("--source", type=Path, default=LESSON)
    args = parser.parse_args()
    generate(args.source, args.output)
    print("LEVEL_FLOW_FIXTURE_OK")
