"""Authoring contract for deterministic, ungraded curricular simulations.

The Windows engine derives each frame from the declared input and model. This
module validates the same bounded data; it never interprets C++, evaluates a
template as code, opens learner state or changes a curricular document.
"""
from __future__ import annotations

import json
import math
import re


FIELDS = frozenset({"type", "id", "title", "description", "simulation"})
SPEC_FIELDS = frozenset({
    "version", "model", "view", "valueType", "values", "sort", "editable",
    "labels", "explanations", "outputTemplate", "scenarios",
})
LABEL_FIELDS = frozenset({"array", "start", "end", "frequency", "maximum", "leaders", "output"})
EXPLANATION_FIELDS = frozenset({
    "initial", "start", "advance", "newMaximum", "tie", "belowMaximum", "done", "empty",
})
VIEWS = frozenset({"array", "groups", "walkthrough", "candidates", "summary"})
TEMPLATE_FIELDS = frozenset({
    "value", "start", "end", "frequency", "maximum", "leaders", "size", "group", "groups",
    "countedIndex", "originIndex", "processedCount", "remainingCount", "previousMaximum",
})
MAX_VALUES = 64
MAX_SCENARIOS = 8
MAX_TRACE_BYTES = 8 * 1024 * 1024
_SCENARIO_ID = re.compile(r"[A-Za-z_][A-Za-z0-9_-]{0,63}\Z")

# Keep the source bytes unchanged. Only the JSON editor and counted/narrated
# labels escape Unicode separators and invisible formatting characters.
# This table mirrors invisible_text_codepoint in native/core/simulation.cpp.
# Blank-looking Hangul fillers and the Braille blank are real labels: the
# native model escapes them as \uXXXX, so count six ASCII bytes rather
# than the three UTF-8 bytes when calculating the 8 MiB frame budget.
_INVISIBLE_TEXT_POINTS = frozenset(
    set(range(0x7f, 0xa1)) |
    {0xad, 0x34f, 0x61c, 0x1680, 0x205f, 0x3000, 0xfeff,
     0x115f, 0x1160, 0x2800, 0x3164, 0xffa0}
    | set(range(0x17b4, 0x17b6)) | set(range(0x180b, 0x1810))
    | set(range(0x1bca0, 0x1bca4)) | set(range(0x1d173, 0x1d17b))
    | set(range(0x2000, 0x2010)) | set(range(0x2028, 0x2030))
    | set(range(0x2060, 0x2070))
    | set(range(0xfe00, 0xfe10)) | {0xe0001}
    | set(range(0xe0020, 0xe0080)) | set(range(0xe0100, 0xe01f0))
)


def _json_invisible_escape(point):
    if point > 0xffff:
        offset = point - 0x10000
        return f"\\u{0xd800 + (offset >> 10):04x}\\u{0xdc00 + (offset & 0x3ff):04x}"
    return f"\\u{point:04x}"


_INVISIBLE_TEXT_ESCAPES = {point: _json_invisible_escape(point)
                           for point in _INVISIBLE_TEXT_POINTS}



def _require(condition, message):
    if not condition:
        raise ValueError(message)


def _text(value, field, maximum, *, nonblank=True, single_line=False, allow_empty=False):
    empty_requirement = "" if allow_empty else " no vacío"
    _require(type(value) is str and (allow_empty or bool(value)) and "\0" not in value,
             f"{field} requiere texto{empty_requirement} sin NUL")
    try:
        encoded = value.encode("utf-8", errors="strict")
    except UnicodeError as error:
        raise ValueError(f"{field} contiene Unicode no válido") from error
    _require(len(encoded) <= maximum, f"{field} supera {maximum} bytes UTF-8")
    _require(not nonblank or any(not char.isspace() and ord(char) not in _INVISIBLE_TEXT_POINTS
                                 for char in value),
             f"{field} necesita al menos un carácter visible, no sólo espacios o controles invisibles")
    _require(not single_line or ("\n" not in value and "\r" not in value),
             f"{field} no admite CR ni LF dentro de un valor")
    return encoded


def _integer(value, minimum, maximum):
    # WinRT JSON exposes numeric values, not the spelling 1 / 1.0 / 1e0.
    return (type(value) in (int, float) and minimum <= value <= maximum
            and (type(value) is int or (math.isfinite(value) and value.is_integer())))


def validate_template(value, field, maximum, *, counting_explanation=True):
    """Accept only substitutions meaningful in this phase of the simulation."""
    _text(value, field, maximum)
    position = 0
    while position < len(value):
        if value[position] == "{":
            end = value.find("}", position + 1)
            _require(end >= 0 and value[position + 1:end] in TEMPLATE_FIELDS,
                     f"{field} contiene una sustitución no admitida o llaves incompletas")
            _require(counting_explanation or value[position + 1:end] not in {
                "countedIndex", "originIndex"},
                f"{field} no puede usar un índice de elemento recién contado")
            position = end + 1
        else:
            _require(value[position] != "}", f"{field} contiene una llave de cierre sin apertura")
            position += 1


def _values(values, spec, field):
    _require(type(values) is list and len(values) <= MAX_VALUES,
             f"{field} requiere entre 0 y {MAX_VALUES} valores")
    if spec["valueType"] == "integer":
        _require(all(_integer(value, -(2 ** 31), 2 ** 31 - 1) for value in values),
                 f"{field} sólo admite enteros numéricos de 32 bits, sin booleanos")
        keys = values
    else:
        keys = [_text(value, f"{field}[{index}]", 128, nonblank=False, single_line=True, allow_empty=True)
                for index, value in enumerate(values)]
    _require(spec["sort"] or all(left <= right for left, right in zip(keys, keys[1:])),
             f"{field} debe estar ordenado de menor a mayor cuando sort es false")


def _trace_text_bytes(spec, values):
    """Count the exact native frame text budget without retaining a trace.

    Each frame counts its explanation and complete accumulated output. Values
    substituted into a template are data: braces within them are never parsed
    again. Explanations show quoted text labels; output preserves the raw data.
    This bounded calculation validates each authored scenario separately.
    """
    source_indices = list(range(len(values)))
    if spec["sort"]:
        # Sorting indices is stable; repeated values retain their distinct
        # original positions. Match the native core's single permutation.
        source_indices.sort(key=(lambda index: values[index].encode("utf-8"))
                            if spec["valueType"] == "text" else
                            (lambda index: values[index]))
    ordered = [values[index] for index in source_indices]
    groups = []
    for index, value in enumerate(ordered):
        if not groups or groups[-1][2] != value:
            groups.append([index, index + 1, value])
        else:
            groups[-1][1] = index + 1
    total, maximum, leaders, output = 0, 0, [], ""

    def value_text(value, *, display=False):
        if spec["valueType"] == "integer":
            return str(int(value))
        if not display:
            return value
        rendered = json.dumps(value, ensure_ascii=False).translate(_INVISIBLE_TEXT_ESCAPES)
        if not value:
            return rendered + " (cadena vacía)"
        if all(character == " " for character in value):
            return rendered + (" (1 espacio)" if len(value) == 1 else f" ({len(value)} espacios)")
        return rendered

    def context(begin, end, group, frequency, value=None, *, display=False,
                counted_at=None, previous_maximum=None):
        return {"value": "" if value is None else value_text(value, display=display),
                "start": str(begin), "end": str(end),
                "frequency": str(frequency), "maximum": str(maximum),
                "leaders": ", ".join(value_text(item, display=display) for item in leaders),
                "size": str(len(ordered)), "group": str(group), "groups": str(len(groups)),
                "countedIndex": "" if counted_at is None else str(counted_at),
                "originIndex": "" if counted_at is None else str(source_indices[counted_at]),
                "processedCount": str(end), "remainingCount": str(len(ordered) - end),
                "previousMaximum": ("" if previous_maximum is None
                                    else str(previous_maximum))}

    def render(template, values):
        return re.sub(r"\{([^{}]+)\}", lambda match: values[match[1]], template)

    def frame(phase, values):
        nonlocal total
        total += len(render(spec["explanations"][phase], values).encode("utf-8"))
        total += len(output.encode("utf-8"))
        _require(total <= MAX_TRACE_BYTES,
                 "La traza de simulación supera 8 MiB de explicaciones y salida acumulada")

    if not ordered:
        frame("empty", context(0, 0, 0, 0, display=True))
        return total
    frame("initial", context(0, 0, 0, 0, display=True))
    for group, (begin, end, value) in enumerate(groups, 1):
        frame("start", context(begin, begin + 1, group, 1, value,
                               display=True, counted_at=begin))
        for at in range(begin + 2, end + 1):
            frame("advance", context(begin, at, group, at - begin, value,
                                     display=True, counted_at=at - 1))
        frequency = end - begin
        previous_maximum = maximum
        if frequency > maximum:
            maximum, leaders, phase = frequency, [value], "newMaximum"
        elif frequency == maximum:
            leaders.append(value)
            phase = "tie"
        else:
            phase = "belowMaximum"
        current = context(begin, end, group, frequency, value,
                          previous_maximum=previous_maximum)
        output += render(spec["outputTemplate"], current) + "\n"
        frame(phase, context(begin, end, group, frequency, value,
                             display=True, previous_maximum=previous_maximum))
    frame("done", context(len(ordered), len(ordered), len(groups), 0, display=True))
    return total


def _validate_loop_summary(spec):
    roles = {item["id"]: item["role"] for item in spec["fragments"]}
    counter = spec.get("counter")
    found_condition = False
    in_body = False
    previous = ""
    for step in spec["steps"]:
        role = roles[step["fragment"]]
        if role == "condition":
            _require("condition" in step, "Cada comprobación necesita su expresión y su resultado")
            found_condition = True
            in_body = step["condition"]["result"]
        elif role in ("body", "update"):
            _require(in_body, "El cuerpo y el incremento deben seguir una condición verdadera")
        elif role == "exit":
            in_body = False
        if counter and role in ("condition", "update"):
            _require(any(var["name"] == counter and "after" in var for var in step["variables"]),
                     "Falta el valor actual del contador")
        output = step["output"]
        _require(output.startswith(previous), "La salida del resumen debe ser acumulativa")
        _require(output == previous or role in ("body", "exit"),
                 "Cada escritura debe pertenecer al cuerpo o a la salida del bucle")
        previous = output
    _require(found_condition, "El resumen necesita al menos una comprobación del bucle")


def _execution(spec):
    view = spec.get("view")
    header = view == "annotatedHeader"
    summary = view in ("iterationTable", "outputTiles")
    role_view = header or summary or view == "stepCard"
    required = {"version", "model", "view"}
    if not header:
        required.add("steps")
    has_source = "code" in spec
    if has_source:
        required.update(("code", "fragments"))
    _require(required <= set(spec) <= required | {"counter"}, "Campos incorrectos para la vista de executionTraceV1")
    _require(role_view or view in ("walkthrough", "fragment", "variables", "table"),
             "Vista de recorrido no admitida")
    _require(view != "iterationTable" or "counter" in spec, "La tabla de vueltas requiere un contador")
    if "counter" in spec:
        _text(spec["counter"], "counter", 128)
    fragments = spec.get("fragments", [])
    if has_source:
        _text(spec["code"], "code", 16384)
        lines = spec["code"].replace("\r\n", "\n").replace("\r", "\n").split("\n")
        _require(type(fragments) is list and 1 <= len(fragments) <= 128, "Se necesitan de 1 a 128 fragmentos")
    else:
        _require(spec["view"] in ("table", "variables"), "La vista necesita código y fragmentos")
    ids = set()
    previous_end = 0
    for fragment in fragments:
        _require(type(fragment) is dict and {"id", "text", "label", "line"} <= set(fragment)
                 <= {"id", "text", "label", "line", "occurrence", "role", "description"}, "Fragmento incompleto o desconocido")
        ident = fragment["id"]
        _require(type(ident) is str and _SCENARIO_ID.fullmatch(ident) and ident not in ids,
                 "Los fragmentos necesitan identificadores válidos y únicos")
        ids.add(ident)
        _text(fragment["label"], "fragments/label", 160)
        _text(fragment["text"], "fragments/text", 1024, single_line=True)
        line, occurrence = fragment["line"], fragment.get("occurrence", 1)
        _require(_integer(line, 1, min(16384, len(lines))) and _integer(occurrence, 1, 16384)
                 and lines[int(line) - 1].count(fragment["text"]) >= occurrence,
                 "El fragmento indicado no aparece en esa línea de código")
        if role_view or "role" in fragment:
            _require(fragment.get("role") in ("init", "condition", "body", "update", "exit"), "Rol de fragmento desconocido")
        if header or "description" in fragment:
            _text(fragment.get("description"), "fragments/description", 1024)
        if header:
            _require(len(lines) == 1, "El encabezado debe ocupar una sola línea")
            matches = re.finditer(re.escape(fragment["text"]), lines[0])
            for _ in range(int(occurrence)):
                match = next(matches)
            _require(match.start() >= previous_end, "El encabezado necesita fragmentos ordenados sin superposición")
            previous_end = match.end()
    if header:
        return
    steps = spec["steps"]
    _require(type(steps) is list and 1 <= len(steps) <= 256, "Se necesitan de 1 a 256 pasos")
    for step in steps:
        required_step = {"variables", "explanation", "output"}
        if has_source:
            required_step.add("fragment")
        _require(type(step) is dict and required_step <= set(step) <= required_step | {"condition"},
                 "Paso incompleto o desconocido")
        if has_source:
            _require(type(step["fragment"]) is str and step["fragment"] in ids, "El paso usa un fragmento inexistente")
        _text(step["explanation"], "steps/explanation", 2000)
        _text(step["output"], "steps/output", 8192, nonblank=False, allow_empty=True)
        if "condition" in step:
            condition = step["condition"]
            _require(type(condition) is dict and set(condition) == {"expression", "result"}
                     and type(condition["result"]) is bool, "Se esperaba una condición con un resultado booleano")
            _text(condition["expression"], "steps/condition/expression", 256)
        variables = step["variables"]
        _require(type(variables) is list and len(variables) <= 32, "Un paso admite hasta 32 variables")
        names = set()
        for change in variables:
            _require(type(change) is dict and "name" in change and set(change) <= {"name", "before", "after"}
                     and ("before" in change or "after" in change), "Una variable necesita un valor anterior o actual")
            _text(change["name"], "variables/name", 128)
            _require(change["name"] not in names, "Nombre de variable repetido en el mismo paso")
            names.add(change["name"])
            for field in ("before", "after"):
                if field in change:
                    _text(change[field], f"variables/{field}", 256, nonblank=False, allow_empty=True)
    if summary:
        _validate_loop_summary(spec)


def validate_contract(block):
    """Validate the complete v1 block without changing any authored value."""
    _require(type(block) is dict and block.get("type") == "simulation",
             "Se esperaba un bloque simulation")
    _require(set(block) <= FIELDS and {"type", "title", "description", "simulation"} <= set(block),
             "simulation contiene campos desconocidos o faltan campos obligatorios")
    if "id" in block:
        _text(block["id"], "simulation.id", 128)
    _text(block["title"], "simulation.title", 120)
    _text(block["description"], "simulation.description", 4000)
    spec = block["simulation"]
    _require(type(spec) is dict and _integer(spec.get("version"), 1, 1), "simulation.version debe ser 1")
    if spec.get("model") == "caseTableV1":
        _require(set(spec) == {"version", "model", "view", "columns", "rows"} and spec["view"] == "table",
                 "caseTableV1 requiere view table, columns y rows")
        columns, rows = spec["columns"], spec["rows"]
        _require(isinstance(columns, list) and 1 <= len(columns) <= 32 and
                 isinstance(rows, list) and 1 <= len(rows) <= 256 and len(rows) * len(columns) <= 1024,
                 "La tabla admite 1–32 columnas, 1–256 filas y hasta 1024 celdas")
        for entries, field in ((columns, "header"), (rows, "cells")):
            ids = set()
            for entry in entries:
                _require(isinstance(entry, dict) and set(entry) == {"id", field},
                         f"Cada entrada necesita id y {field}")
                identity = entry["id"]
                _require(isinstance(identity, str) and _SCENARIO_ID.fullmatch(identity) and identity not in ids,
                         f"Identificador inválido o duplicado en {field}")
                ids.add(identity)
                if field == "header":
                    _text(entry[field], "columns/header", 120)
                else:
                    _require(isinstance(entry[field], list) and len(entry[field]) == len(columns),
                             "Cada fila necesita exactamente una celda por columna")
                    for cell in entry[field]:
                        _text(cell, "rows/cells", 8192, nonblank=False, allow_empty=True)
        return spec
    if spec.get("model") == "executionTraceV1":
        _execution(spec)
        return spec
    _require(SPEC_FIELDS - {"scenarios"} <= set(spec) <= SPEC_FIELDS,
             "simulation requiere su configuración completa sin campos desconocidos")
    _require(spec["model"] == "arrayRunsV1", "Modelo de simulación no admitido")
    _require(type(spec["view"]) is str and spec["view"] in VIEWS,
             "Vista de simulación no admitida")
    _require(type(spec["valueType"]) is str and spec["valueType"] in {"integer", "text"},
             "simulation.valueType debe ser integer o text")
    _require(type(spec["sort"]) is bool and type(spec["editable"]) is bool,
             "simulation.sort y simulation.editable deben ser booleanos")
    labels = spec["labels"]
    _require(type(labels) is dict and set(labels) == LABEL_FIELDS,
             "simulation.labels requiere exactamente las siete etiquetas declaradas")
    for name, value in labels.items():
        _text(value, f"simulation.labels.{name}", 80)
    explanations = spec["explanations"]
    _require(type(explanations) is dict and set(explanations) == EXPLANATION_FIELDS,
             "simulation.explanations requiere exactamente las ocho fases declaradas")
    for name, value in explanations.items():
        validate_template(value, f"simulation.explanations.{name}", 2000)
    validate_template(spec["outputTemplate"], "simulation.outputTemplate", 256,
                      counting_explanation=False)
    _values(spec["values"], spec, "simulation.values")
    scenarios = spec.get("scenarios", [])
    _require(type(scenarios) is list and len(scenarios) <= MAX_SCENARIOS,
             f"simulation.scenarios requiere entre 0 y {MAX_SCENARIOS} escenarios")
    seen = set()
    for index, scenario in enumerate(scenarios):
        _require(type(scenario) is dict and set(scenario) == {"id", "label", "values"},
                 "Cada escenario requiere únicamente id, label y values")
        identity = scenario["id"]
        _require(type(identity) is str and _SCENARIO_ID.fullmatch(identity) is not None
                 and identity not in seen,
                 "Los escenarios requieren identificadores ASCII válidos y únicos de hasta 64 caracteres")
        seen.add(identity)
        _text(scenario["label"], f"simulation.scenarios[{index}].label", 80)
        _values(scenario["values"], spec, f"simulation.scenarios[{index}].values")
    _trace_text_bytes(spec, spec["values"])
    for scenario in scenarios:
        _trace_text_bytes(spec, scenario["values"])
    return spec


def validate_document(document):
    """Inspect active blocks and archived reading presentations alike."""
    def validate_block(block):
        spec = validate_contract(block)
        if "stateLayout" not in document:
            return
        # The existing Windows state-layout adapter accepts only integer JSON
        # tokens. Keep that document requirement without narrowing the isolated
        # simulation adapter or changing historical fingerprint normalization.
        _require(type(spec["version"]) is int,
                 "Una simulación con stateLayout requiere version como entero JSON sin punto ni exponente")
        if spec["model"] == "executionTraceV1":
            for fragment in spec.get("fragments", []):
                _require(all(type(fragment.get(field, 1)) is int for field in ("line", "occurrence")),
                         "Una simulación con stateLayout requiere coordenadas enteras JSON")
        elif spec["model"] == "arrayRunsV1" and spec["valueType"] == "integer":
            sources = [spec["values"]] + [item["values"] for item in spec.get("scenarios", [])]
            _require(all(type(value) is int for values in sources for value in values),
                     "Una simulación con stateLayout requiere valores enteros JSON sin punto ni exponente")

    def pages(values):
        if type(values) is list:
            for page in values:
                if type(page) is dict and type(page.get("blocks")) is list:
                    for block in page["blocks"]:
                        if type(block) is dict and block.get("type") == "simulation":
                            validate_block(block)

    pages(document.get("pages"))
    meta = document.get("stateLayout", {})
    if type(meta) is not dict:
        return
    retired = meta.get("retired", [])
    if type(retired) is list:
        for item in retired:
            block = item.get("block") if type(item) is dict else None
            if type(block) is dict and block.get("type") == "simulation":
                validate_block(block)
    history = meta.get("retirementHistory", [])
    if type(history) is list:
        for snapshot in history:
            if type(snapshot) is dict:
                pages(snapshot.get("pages"))
