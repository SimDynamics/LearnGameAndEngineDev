"""Author the ordered digit exercises in a QA copy, keeping the published lesson intact."""
import argparse
from copy import deepcopy
import json
from pathlib import Path

import function_flow
import function_flow_fixture_source as fixtures
import stable_state_layout as state


LESSON = (Path(__file__).resolve().parents[2] / "app/src/main/assets/content/es/programming"
          / "cpp_fundamentals/edition_es_1__funciones_y_contratos"
          / "lesson_hacer_explicito_el_orden_de_las_operaciones.json")
OWNERS = {
    "3": ("block_0002_0015", "block_0002_0017"),
    "6": ("block_0005_0011", "block_0005_0013"),
    "7": ("block_0006_0007", "block_0006_0009"),
    "8": ("block_0007_0011", "block_0007_0022"),
    "9": ("block_0008_0012", "block_0008_0021"),
    "13": ("block_0012_0007", "block_0012_0017"),
}


def entry(document, page, key="compilerInputChecks"):
    return next(item for item in document[key] if item["activity"] == OWNERS[page][0])


def digit_cases(public, order, operation, *, literals=(), forced_result=13):
    """Use input positions for values and arithmetic operands, call positions for changed returns."""
    ordinary = []
    for case in public:
        stdin = case["standardInput"]
        values = list(literals) if not stdin else list(map(int, stdin.split()))
        ordinary.append(dict(standardInput=stdin, values=values, mode="ordinary", expectedOutputs=case["outputs"]))
    first, second = (0, 1) if order == "leftFirst" else (1, 0)

    def change(base, mode, forced):
        values = base["values"].copy()
        mark = values[first] * 10 + values[second]
        if mode == "forceFirst":
            values[first] = forced
        elif mode == "forceSecond":
            values[second] = forced
        elif mode == "forceMark":
            mark = forced
        result = sum(values) if operation == "add" else values[0] - values[1]
        witness = dict(base, mode=mode, forcedValue=forced)
        if mode == "forceResult":
            result = forced
            witness["functionIndex"] = 1
        witness["expectedOutputs"] = fixtures.outputs(f"{result}:{mark}")
        return witness

    base = ordinary[0]
    tests = ordinary + [change(base, "forceFirst", 3), change(base, "forceSecond", 4),
                        change(base, "forceMark", 54), change(base, "forceResult", forced_result)]
    if not literals:
        # Equal input cannot reveal a repeated argument or a swapped subtraction on its own.
        equal = next(c for c in ordinary if c["values"][0] == c["values"][1])
        tests.extend([change(equal, "forceFirst", 3), change(equal, "forceSecond", 4)])
    return tests


def author_page(document, page, *, forced_result=13, revision=1):
    owner = OWNERS[page][0]
    public = state._blocks(document)[owner]["outputCheck"]["cases"]
    order = "rightFirst" if page == "13" else "leftFirst"
    name, operation = ("restar", "subtract") if page == "13" else ("sumar", "add")
    literals = {"6": (2, 7), "7": (7, 2)}.get(page, ())
    functions = [("registrar", "appendDigit", "explicit"), (name, operation, "explicit")]
    cases = digit_cases(public, order, operation, literals=literals, forced_result=forced_result)
    function_flow.attach(document, owner, functions, cases, minimum=1, maximum=9, digit_order=order,
                         input_names=("izquierda", "derecha") if page == "9" else (), revision=revision)


def author(document):
    # Page 3 explores unspecified order and deliberately accepts either mark.
    for page in ("6", "7", "8", "9", "13"):
        author_page(document, page)


def configure(before):
    return fixtures.configure(before, author)


def pair(source=LESSON):
    return fixtures.pair(source, author)


def reader_fixture(document):
    return fixtures.reader_fixture(document, exercise=OWNERS["8"], suffix="prueba_registro",
                                   title="Orden de registro")


def edited_fixture(document):
    return fixtures.edited_fixture(document, "¿Cuántas fichas tienes en total?")


def revised_fixture(document):
    draft = deepcopy(document)
    author_page(draft, "6", forced_result=14, revision=2)
    return fixtures.revise(document, draft)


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
    for page, (_, reference) in OWNERS.items():
        (output / f"p{page}_referencia.cpp").write_text(blocks[reference]["code"], encoding="utf-8")
    missing = deepcopy(after)
    del entry(missing, "8")["referenceChecks"]
    write("missing.json", missing)
    incomplete = deepcopy(after)
    cases = entry(incomplete, "6")["referenceChecks"][0]["cases"]
    cases[:] = [c for c in cases if c["mode"] != "forceFirst"]
    write("incomplete.json", incomplete)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("output", type=Path)
    parser.add_argument("--source", type=Path, default=LESSON)
    args = parser.parse_args()
    generate(args.source, args.output)
    print("DIGIT_FLOW_FIXTURE_OK")
