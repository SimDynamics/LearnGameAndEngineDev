"""Read the compiled evaluator's catalog and expand finite authoring data."""
from __future__ import annotations

from dataclasses import dataclass
import hashlib
from pathlib import Path
import re

CORE = Path(__file__).resolve().parents[2] / "native/core"


@dataclass(frozen=True)
class Capability:
    since: int
    layer: str
    traits: frozenset[str]
    evidence: str


def _load():
    path = CORE / "cpp_plan_capabilities.inc"
    result = {}
    for number, line in enumerate(path.read_text("utf8").splitlines(), 1):
        if not line or line.startswith("//"):
            continue
        match = re.fullmatch(r'LGAED_CAP\("(\w+)", (\d+), "(\w+)", "([\w ]*)", "([^"]+)"\)', line)
        if not match or match[1] in result:
            raise ValueError(f"Catálogo de procedimientos inválido en {path}, línea {number}")
        name, version, layer, traits, evidence = match.groups()
        result[name] = Capability(int(version), layer, frozenset(traits.split()), evidence)
    return result


CAPABILITIES = _load()
VERSION = max(cap.since for cap in CAPABILITIES.values())
_pin = re.fullmatch(r'LGAED_ANALYZER\("([0-9.]+)", (\d+), "([0-9a-f]{64})"\)',
                    (CORE / "cpp_plan_analyzer.inc").read_text("ascii").strip())
if _pin is None:
    raise ValueError("Versión del componente de análisis inválida")
ANALYZER = Path("C:/LGAED-Dep/Clang") / _pin[1] / "libclang.dll"


def analyzer_available():
    try:
        if ANALYZER.stat().st_size != int(_pin[2]):
            return False
        with ANALYZER.open("rb") as file:
            digest = hashlib.sha256()
            for chunk in iter(lambda: file.read(1024 * 1024), b""):
                digest.update(chunk)
            return digest.hexdigest() == _pin[3]
    except OSError:
        return False


def describe():
    return "\n".join(f"v{item.since} · {item.layer} · {name} · {item.evidence}"
                     + (" · " + ", ".join(sorted(item.traits)) if item.traits else "")
                     for name, item in CAPABILITIES.items())


def expand(plan, templates):
    """Expand typed references, inclusive ranges and tables before sealing a plan.

    The published document contains only ordinary plan objects. There is no
    expression evaluation, filesystem lookup or implicit string substitution.
    """
    def annotated(value):
        if type(value) is list:
            return any(annotated(v) for v in value)
        if type(value) is dict:
            return any(k.startswith("$") or annotated(v) for k, v in value.items())
        return False

    # Historical maps have their own plan limits and never run a template.
    if not annotated(plan):
        return plan
    available = 100_000
    text_budget = 2_000_000

    def require(ok, message):
        if not ok:
            raise ValueError(message)

    def identifier(name):
        return type(name) is str and re.fullmatch("[A-Za-z_][A-Za-z_0-9]{0,63}", name)

    def walk(value, scope, stack=(), depth=0):
        nonlocal available, text_budget
        available -= 1
        require(available >= 0 and depth <= 32, "Expansión excesiva del plan. Reduce los rangos o la profundidad.")

        def resolve(item):
            return walk(item, scope, stack, depth+1)

        if type(value) is list:
            result = []
            for item in value:
                if type(item) is dict and "$each" in item:
                    require(set(item) == {"$each", "in", "emit"} and identifier(item["$each"]),
                            "Usa $each, in y emit dentro de una lista")
                    rows = resolve(item["in"])
                    require(type(rows) is list and 1 <= len(rows) <= 256, "Usa entre 1 y 256 filas en $each")
                    for row in rows:
                        result.append(walk(item["emit"], {**scope, item["$each"]: row}, stack, depth+1))
                else:
                    result.append(resolve(item))
            return result
        if type(value) is str:
            text_budget -= len(value)
            require(text_budget >= 0, "Expansión excesiva del texto del plan")
            return value
        if type(value) is not dict:
            return value
        if not any(k.startswith("$") for k in value):
            return {k: resolve(v) for k, v in value.items()}
        if set(value) == {"$ref"} and type(value["$ref"]) is str:
            target = scope
            for part in value["$ref"].split("."):
                require(identifier(part) and type(target) is dict and part in target,
                        f"Referencia sin dato. Define {value['$ref']} en with o en la tabla de $each")
                target = target[part]
            # Bindings have been resolved once. Traverse again to account
            # for repeated expansion and give every insertion a fresh copy.
            return resolve(target)
        if set(value) == {"$use", "with"}:
            name = value["$use"]
            require(identifier(name) and name in templates, f"Define la plantilla {name} en $templates")
            require(name not in stack, f"Referencia circular a la plantilla {name}")
            bindings = resolve(value["with"])
            require(type(bindings) is dict and all(identifier(k) for k in bindings),
                    "Usa un objeto de parámetros con nombres en with")
            return walk(templates[name], bindings, (*stack, name), depth+1)
        if set(value) == {"$range"}:
            numbers = resolve(value["$range"])
            require(type(numbers) is list and len(numbers) in (2, 3)
                    and all(type(i) is int and abs(i) <= 1_000_000 for i in numbers),
                    "$range requiere dos límites enteros y un paso entero opcional")
            start, stop = numbers[:2]
            step = numbers[2] if len(numbers) == 3 else (1 if start <= stop else -1)
            require(step and 0 <= (stop-start)*step and (stop-start) % step == 0,
                    "El paso de $range debe alcanzar el límite incluido")
            items = range(start, stop + (1 if step > 0 else -1), step)
            require(len(items) <= 256, "Reduce $range a un máximo de 256 elementos")
            return resolve(list(items))
        if set(value) == {"$text"}:
            items = resolve(value["$text"])
            require(type(items) is list and all(type(i) in (str, int) for i in items),
                    "$text solo concatena una lista de textos y enteros")
            return resolve("".join(map(str, items)))
        raise ValueError("Expresión de autoría desconocida. Usa $ref, $range, $text, $use o $each en una lista.")

    return walk(plan, {})
