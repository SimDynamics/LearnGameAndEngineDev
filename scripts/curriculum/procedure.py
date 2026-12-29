"""Author finite, observable C++ procedures. No inferred lesson topics or student code."""
from __future__ import annotations

import argparse
from collections import Counter, defaultdict
from copy import deepcopy
from pathlib import Path
import re
import sys


def _require(ok, message):
    if not ok:
        raise ValueError(message)


def _identifier(name):
    return (type(name) is str and not name.startswith("__") and
            re.fullmatch("[A-Za-z_][A-Za-z_0-9]{0,63}", name))


def _integer(value, kind="int"):
    return type(value) is int and (value in (0, 1) if kind in ("bool", "boolValue")
                                   else -1000000 <= value <= 1000000)


def _text(value):
    return type(value) is str and "\0" not in value and len(value.encode("utf8")) <= 4096


def _fields(obj, label, required, optional=()):
    _require(type(obj) is dict, f"{label} debe ser un objeto")
    missing = set(required) - obj.keys()
    extra = obj.keys() - set(required) - set(optional)
    _require(not missing, f"{label} requiere {', '.join(sorted(missing))}")
    _require(not extra, f"{label} sin evidencia para {', '.join(sorted(extra))}")


def _list(obj, label, limit, minimum=1):
    _require(type(obj) is list and minimum <= len(obj) <= limit,
             f"{label} requiere una lista de {minimum} a {limit} elementos")


def _arguments(args, signature):
    params = signature["parameters"]
    reason = f"Argumentos incompatibles con {signature['name']}"
    _require(type(args) is list and len(args) == len(params), reason)
    result = []
    for value, kind in zip(args, params):
        if kind == "constIntVectorRef":
            _require(type(value) is list and len(value) <= 256 and all(_integer(n) for n in value), reason)
            result.append(tuple(value))
        else:
            _require(_integer(value, kind), reason)
            result.append(value)
    return tuple(result)


def _return_value(value, kind):
    return _text(value) if kind == "string" else kind != "void" and _integer(value, kind)


def _signatures(spec, evidence):
    functions = {}
    _list(spec["functions"], "functions", 12, 0 if spec["preserve"] == "program" and "cases" not in spec else 1)
    for fn in spec["functions"]:
        _fields(fn, "functions", ("name", "returnType", "parameters"),
                ("preserve", "constexpr", "loop", "assertions", "constantCalls", "file", "localUsing",
                 "matchBySignature"))
        name, params = fn["name"], fn["parameters"]
        _require(type(name) is str and len(name) <= 128 and name not in functions and
                 all(_identifier(part) and part != "main" for part in name.split("::")),
                 "Cada función necesita un identificador C++ único, opcionalmente calificado")
        _list(params, "parameters", 4, 0)
        _require(fn["returnType"] in ("int", "bool", "void", "string"),
                 f"Sin evidencia para retornos de tipo {fn['returnType']}")
        for parameter in params:
            _require(parameter in ("intValue", "intRef", "constIntRef", "boolValue", "constIntVectorRef"),
                     f"Sin evidencia para parámetros de tipo {parameter}")
        if "file" in fn:
            _require(type(fn["file"]) is str and fn["file"], f"Falta el archivo de {name}")
            evidence.add("file")
        if "localUsing" in fn:
            _require("::" in name, "localUsing requiere un nombre calificado")
        for flag in ("preserve", "constexpr", "loop", "localUsing", "matchBySignature"):
            if flag in fn:
                _require(fn[flag] is True, f"{name}.{flag} requiere true")
                evidence.add(flag)
        for field in ("assertions", "constantCalls"):
            if field not in fn:
                continue
            evidence.add(field)
            _require(fn.get("constexpr") and fn["returnType"] in ("int", "bool") and
                     not ({"intRef", "constIntVectorRef"} & set(params)),
                     f"{name}.{field} requiere constexpr, retorno escalar y argumentos escalares de lectura")
            _list(fn[field], field, 64)
            seen = set()
            for item in fn[field]:
                _fields(item, field, ("arguments", "returns"))
                args = _arguments(item["arguments"], fn)
                _require(args not in seen and _integer(item["returns"], fn["returnType"]),
                         f"{name}.{field} incluye argumentos repetidos o retorno inválido")
                seen.add(args)
        functions[name] = fn
    return functions


def _relations(spec, functions, evidence):
    domains = {}
    if "relations" in spec:
        _list(spec["relations"], "relations", 12)
        evidence.add("relations")
    for relation in spec.get("relations", []):
        _fields(relation, "relations", ("function", "rows"))
        name = relation["function"]
        _require(type(name) is str and name in functions and name not in domains,
                 "Una relación necesita una función declarada sin repetir")
        domains[name] = {}
        fn = functions[name]
        _require(fn["returnType"] == "int" and
                 not ({"intRef", "constIntVectorRef"} & set(fn["parameters"])),
                 f"La relación de {name} requiere retorno int y parámetros escalares de lectura")
        _list(relation["rows"], "rows", 64)
        graph = {}
        for row in relation["rows"]:
            _fields(row, "rows", ("arguments", "returns"), ("children", "delta", "responseDelta"))
            args = _arguments(row["arguments"], fn)
            _require(args not in graph and _integer(row["returns"]),
                     f"{name}{args} tiene dos filas o retorno inválido")
            graph[args] = set()
            domains[name][args] = row["returns"]
            if "children" in row:
                _list(row["children"], "children", 64)
                graph[args] = {_arguments(child, fn) for child in row["children"]}
                _require(len(graph[args]) == len(row["children"]),
                         f"{name}{args} tiene alternativas duplicadas")
                evidence.add("children")
            if "delta" in row or "responseDelta" in row:
                _require(graph[args] and all(_integer(row.get(k)) and row[k] != 0
                                             for k in ("delta", "responseDelta")),
                         f"{name}{args} necesita children y dos variaciones no nulas")
                evidence.add("delta")
        # Peel off the base cases. Every permitted reduction must terminate.
        while graph:
            bases = {key for key, children in graph.items() if not children}
            _require(bases, f"{name} contiene un ciclo o remite a un argumento fuera del dominio")
            graph = {key: children - bases for key, children in graph.items() if key not in bases}
    return domains


def _calls(case, functions, relations, evidence):
    calls = case["calls"]
    _list(calls, "calls", 128, 0)
    if not calls:
        evidence.add("omit")
    ordered = case.get("ordered", True)
    _require(type(ordered) is bool, "ordered debe ser booleano")
    if ordered and len(calls) > 1:
        evidence.add("ordered")
    seen = {"main"}
    uses = Counter()
    events, changed = [], []
    for call in calls:
        _fields(call, "calls", ("function", "caller", "arguments"),
                ("returns", "after", "writes", "replace", "bindings"))
        name, caller = call["function"], call["caller"]
        _require(type(name) is str and name in functions and type(caller) is str and
                 (caller == "main" or caller in functions) and
                 not (caller == name and name in relations),
                 "La llamada requiere dos extremos válidos sin repetir una reducción de relations")
        _require(not ordered or caller in seen,
                 f"{caller} debe ejecutarse antes de llamar a {name}")
        seen.add(name)
        fn = functions[name]
        args = _arguments(call["arguments"], fn)
        if "constIntVectorRef" in fn["parameters"]:
            evidence.add("vectors")
        if "bindings" in call:
            ids = call["bindings"]
            _require(type(ids) is list and len(ids) == len(args) and any(ids) and
                     all(b == "" or (_identifier(b) and p in ("intRef", "constIntRef"))
                         for b, p in zip(ids, fn["parameters"])),
                     f"{name} requiere un identificador de referencia o cadena vacía por argumento")
            uses.update(b for b in ids if b)
            evidence.add("bindings")
        if name in relations:
            result = relations[name].get(args)
            _require(result is not None and call.get("returns", result) == result,
                     f"La llamada a {name} contradice su dominio o retorno")
        if "after" in call:
            after = _arguments(call["after"], fn)
            _require("intRef" in fn["parameters"] and
                     all(p == "intRef" or a == b for a, b, p in zip(args, after, fn["parameters"])),
                     f"{name} solo puede cambiar argumentos intRef")
            evidence.add("after")
        if "writes" in call:
            _require(_text(call["writes"]), f"writes inválido en {name}")
            evidence.add("writes")
        event = caller, name, args, call.get("returns")
        events.append(event)
        if "returns" in call:
            _require(_return_value(call["returns"], fn["returnType"]),
                     f"Retorno incompatible con {name}")
            evidence.add("returns")
            if fn["returnType"] == "string":
                evidence.add("textReturns")
        if "replace" in call:
            _require("returns" in call and _return_value(call["replace"], fn["returnType"]) and
                     call["replace"] != call["returns"],
                     f"replace debe cambiar el retorno observado de {name}")
            changed.append(event)
            evidence.add("replace")
    for binding, n in uses.items():
        _require(n >= 2, f"La identidad {binding} requiere al menos dos referencias en el mismo caso")
    if not ordered:
        reached = {"main"}
        while reached != seen:
            step = {name for caller, name, *_ in events if caller in reached} - reached
            _require(step, "Hay llamadas desconectadas de main")
            reached.update(step)
    return events, changed


def _cases(spec, functions, relations, evidence):
    _list(spec["cases"], "cases", 256)
    evidence.add("calls")
    ordinary, changed = defaultdict(list), []
    for case in spec["cases"]:
        _fields(case, "cases", ("standardInput", "outputs", "calls"), ("literal", "ordered", "mainWrites"))
        _require(_text(case["standardInput"]), "standardInput inválido")
        _list(case["outputs"], "outputs", 4)
        _require(all(_text(o) for o in case["outputs"]), "Salida no textual, demasiado larga o con NUL")
        outputs = {o.replace("\r\n", "\n") for o in case["outputs"]}
        _require(len(outputs) == len(case["outputs"]), "Alternativas de salida repetidas")
        if "mainWrites" in case:
            _require(_text(case["mainWrites"]), "mainWrites inválido")
            evidence.add("writes")
        literal = case.get("literal")
        if "literal" in case:
            _fields(literal, "literal", ("from", "to"))
            _require(_integer(literal["from"]) and literal["from"] >= 0 and
                     _integer(literal["to"]) and literal["from"] != literal["to"],
                     "literal requiere una constante no negativa y un reemplazo distinto")
            literal = literal["from"], literal["to"]
            evidence.add("literal")
        events, replacements = _calls(case, functions, relations, evidence)
        key = case["standardInput"], literal
        if replacements:
            _require(len(replacements) == 1, "Aísla un único cambio de retorno por contraste")
            changed.append((key, outputs, replacements[0]))
        else:
            ordinary[key].append((outputs, events))
    for key, outputs, target in changed:
        _require(any(outputs.isdisjoint(expected) and target in events
                     for expected, events in ordinary[key]),
                 "Cada replace exige la llamada original sin cambios con la misma entrada y otra salida")


def features(spec):
    """Validate one plan independently and derive the exact set of observed facts."""
    _fields(spec, "procedure", ("kind", "id", "revision", "preserve", "functions"),
            ("relations", "cases", "prohibitUsingNamespace"))
    _require(spec["kind"] == "procedure" and _identifier(spec["id"]) and
             _integer(spec["revision"]) and spec["revision"] > 0,
             "Cada procedure requiere id único y revisión entera positiva")
    _require(spec["preserve"] in ("none", "program", "slots"), "Política de conservación desconocida")
    evidence = set()
    if spec["preserve"] != "none":
        evidence.add(spec["preserve"])
    functions = _signatures(spec, evidence)
    if "prohibitUsingNamespace" in spec:
        _require(spec["prohibitUsingNamespace"] is True and "localUsing" in evidence,
                 "prohibitUsingNamespace requiere true y candidatos de localUsing")
        evidence.add("prohibitUsingNamespace")
    relations = _relations(spec, functions, evidence)
    if "cases" in spec:
        _cases(spec, functions, relations, evidence)
    if "constantCalls" in evidence:
        _require(any("literal" not in case and all("replace" not in c for c in case["calls"])
                     for case in spec.get("cases", [])),
                 "constantCalls necesita una ejecución de control sin sustituciones")
    return evidence


def obligations(spec):
    features_present = features(spec)
    prefix = "procedure:" + spec["id"]
    return [prefix, *(prefix + ":" + name for name in sorted(features_present))]


def validate_sources(spec, sources, require=_require):
    """A header or an unselected cpp file cannot witness an implementation."""
    for fn in spec["functions"]:
        if "file" in fn:
            require(fn["file"] in sources,
                    f"La definición de {fn['name']} exige un archivo incluido en sourceFiles · {fn['file']}")


def attach(document, activity, spec):
    """Add or explicitly revise one plan in place, preserving unrelated obligations."""
    _require(type(activity) is str and activity, "Falta el identificador del editor")
    entries = document.get("compilerProcedureRequirements", [])
    owner = next((e for e in entries if e["activity"] == activity), None)
    checks = document.get("compilerInputChecks", [])
    check = next((c for c in checks if c["activity"] == activity), None)
    if spec == "outputOnly":
        _require(owner is None or owner["requires"] == ["outputOnly"],
                 "No se pueden borrar procedimientos publicados con outputOnly")
        _require(not check or not any(check.get(key) for key in
                 ("referenceChecks", "functionCases", "earlyReturns", "procedureChecks")),
                 "outputOnly es incompatible con procedimientos")
        if owner is None:
            document.setdefault("compilerProcedureRequirements", []).append(
                {"activity": activity, "requires": ["outputOnly"]})
        return
    obligations_now = obligations(spec)
    refs = check.get("referenceChecks", []) if check else []
    old = next((ref for ref in refs if ref["kind"] == "procedure" and ref["id"] == spec["id"]), None)
    if old == spec:
        return
    _require((len(refs) < 4 and spec["revision"] == 1) if old is None else
             spec["revision"] == old["revision"] + 1, "Plan nuevo con revisión 1 o cambio con revisión siguiente")
    if check is None:
        check = dict(activity=activity, probes=[])
        document.setdefault("compilerInputChecks", []).append(check)
    if owner is None:
        owner = {"activity": activity, "requires": []}
        document.setdefault("compilerProcedureRequirements", []).append(owner)
    if old is None:
        check.setdefault("referenceChecks", []).append(deepcopy(spec))
    else:
        refs[refs.index(old)] = deepcopy(spec)
    prior = owner["requires"]
    prior[:] = [item for item in prior if item != "outputOnly" and
                not (item.startswith(obligations_now[0] + ":") and item not in obligations_now)]
    for name in ("referenceChecks", *obligations_now):
        if name not in prior:
            prior.append(name)


def preserves_requirements(previous, current):
    if type(current) is not list:
        return False
    if previous == ["outputOnly"]:
        return current == previous or any(s.startswith("procedure:") for s in current)

    # The set of evidence inside a plan is checked against its current
    # revision. The plan id itself stays mandatory, as do all legacy checks.
    def ids(names):
        return [s for s in names if not (s.startswith("procedure:") and s.count(":") == 2)]

    prefix = ids(previous)
    return ids(current)[:len(prefix)] == prefix


def other_checks(document, owner):
    return {name: item for name, entries in document.items()
            if name.startswith("compiler") and name.endswith("Checks")
            and name != "compilerInputChecks" and type(entries) is list
            for item in entries if type(item) is dict and item.get("activity") == owner}


def editors(document):
    """Stable owner, or its original positional id before the v2 transition."""
    current = document.get("stateLayout", {}).get("current")
    return {(current[p]["blocks"][b] if current else f"block_{p:04d}_{b:04d}"): block
            for p, page in enumerate(document.get("pages", []))
            for b, block in enumerate(page["blocks"]) if block.get("type") == "cpp_compiler"}


def _goal(document, owner, block):
    check = next((item for item in document.get("compilerInputChecks", [])
                  if item["activity"] == owner), {})
    result = block.get("outputCheck", {})
    # Wording, hints, presentation and review feedback never identify an objective.
    cases = [{k: v for k, v in row.items() if k not in ("explanation", "reviewFeedback")}
             for row in result.get("cases", [])]
    diagnostic = {k: v for k, v in block.get("compileCheck", {}).items()
                  if k not in ("explanation", "reviewFeedback")}
    # Compile selection matters even with an inferred set of translation
    # units. Explicitly listing the same files does not change the goal.
    sources = block.get("sourceFiles")
    if "projectFiles" in block and "cmake" not in block and sources is None:
        import stable_state_layout as state
        sources = state._validated_project_sources(block)[1]
    return (result.get("inputComparison", "exact"), cases, diagnostic, sources,
            {k: v for k, v in check.items() if k != "inputLimits"}, other_checks(document, owner))


def require_classification(previous, document, require=_require):
    """Guard new publication edges only. Replaying an archive never requires retrofitting tags."""
    before = editors(previous or {})
    declared = {item["activity"] for item in document.get("compilerProcedureRequirements", [])}
    missing = []
    for owner, block in editors(document).items():
        if owner in declared:
            continue
        if (owner not in before or
                _goal(previous, owner, before[owner]) != _goal(document, owner, block)):
            missing.append(owner)
    require(not missing, "Falta clasificar el objetivo de cada editor nuevo o revisado "
            f"({', '.join(missing)}). Declara outputOnly o su procedimiento con evidencias.")


def preview(document, expected=None):
    """Describe evidence, separately from student results. Group facts with no witness."""
    _require(expected is None or type(expected) is dict, "Se requiere un mapa de evidencias por editor")
    expected = expected or {}
    plans = {item["activity"]: item for item in document.get("compilerInputChecks", [])}
    declared = {item["activity"]: item["requires"] for item in document.get("compilerProcedureRequirements", [])}
    missing = defaultdict(list)
    lines = []
    blocks = editors(document)
    for owner, block in blocks.items():
        names = declared.get(owner, [])
        check = plans.get(owner, {})
        mode = ("solo resultado" if names == ["outputOnly"] else "procedimiento" if names
                else "sin clasificación explícita")
        lines.append(f"{owner} · {mode}")
        if "cmake" in block:
            lines.append("  CMake · sin observación de llamadas durante el proyecto")
        elif "projectFiles" in block:
            import stable_state_layout as state
            _, sources = state._validated_project_sources(block)
            lines.append("  Compilación separada y enlace · " + ", ".join(sources))
        if "compileCheck" in block:
            lines.append("  Compilación o enlace según compileCheck")
        if "outputCheck" in block:
            cases = block["outputCheck"]["cases"]
            lines.append(f"  Salida · casos públicos {len(cases)}, variaciones privadas {len(check.get('probes', []))}")
        for ref in check.get("referenceChecks", []):
            if ref["kind"] != "procedure":
                lines.append(f"  Contrato anterior · {ref['kind']}")
                continue
            lines.append(f"  Plan {ref['id']} · revisión {ref['revision']} · conservación {ref['preserve']}")
            for fn in ref["functions"]:
                syntax = ", ".join(key for key in ("preserve", "constexpr", "loop", "assertions", "constantCalls",
                                                    "localUsing", "matchBySignature")
                                   if key in fn)
                params = ", ".join(fn["parameters"])
                file = f" en {fn['file']}" if "file" in fn else ""
                lines.append(f"  Fuente y compilación · {fn['returnType']} {fn['name']}({params}){file} {syntax}".rstrip())
                if fn.get("matchBySignature"):
                    space = fn["name"].rpartition("::")[0] or "global"
                    lines.append(f"  Rol {fn['name']} · nombre local libre en el espacio {space}, firma única")
            for rel in ref.get("relations", []):
                rows = rel["rows"]
                bases = sum("children" not in row for row in rows)
                changes = sum("delta" in row for row in rows)
                lines.append(f"  Aislamiento de {rel['function']} · filas {len(rows)}, bases {bases}, "
                             f"contrastes del retorno interno {changes}")
            if "cases" in ref:
                cases = ref["cases"]
                changes = sum("replace" in call for case in cases for call in case["calls"])
                counts = [len(c["calls"]) for c in cases]
                lines.append(f"  Ejecución · casos {len(cases)}, llamadas por caso {min(counts)}–{max(counts)}, "
                             f"contrastes del retorno {changes}")
        if names:
            lines.append("  Obligaciones · " + ", ".join(names))
    for owner, names in expected.items():
        _require(type(names) is list and names and all(type(n) is str and n for n in names),
                 f"Evidencias de {owner} deben ser una lista de nombres")
        for name in names:
            if owner not in blocks or name not in declared.get(owner, ()):
                missing[name].append(owner)
    if missing:
        raise ValueError("Sin evidencia exigida\n" + "\n".join(
            f"  {name} · {', '.join(owners)}" for name, owners in sorted(missing.items())))
    return "\n".join(lines)


def configure(source, mapping, *, new=False, baseline=None):
    """Return a checked document without writing or editing the published source."""
    import stable_state_layout as state
    _require(type(mapping) is dict, "El plan debe ser un mapa de identidades de editor")
    draft = deepcopy(source)
    errors = defaultdict(list)
    blocks = editors(source)
    for owner, value in mapping.items():
        plans = value if type(value) is list else [value]
        _list(plans, owner, 4)
        _require("outputOnly" not in plans or plans == ["outputOnly"],
                 f"{owner} mezcla resultado y procedimiento")
        ids = set()
        for spec in plans:
            try:
                _require(owner in blocks, "Editor inexistente")
                if spec != "outputOnly":
                    _require("cmake" not in blocks[owner],
                             "Sin observación de procedimientos en proyectos CMake")
                    _require("outputCheck" in blocks[owner] and "compileCheck" not in blocks[owner],
                             "El procedimiento requiere un editor de ejecución con salida")
                    if type(spec) is dict and type(spec.get("id")) is str:
                        _require(spec["id"] not in ids, "Plan duplicado en el mapa")
                        ids.add(spec["id"])
                attach(draft, owner, spec)
                if spec != "outputOnly":
                    block = blocks[owner]
                    sources = state._validated_project_sources(block)[1] if "projectFiles" in block else []
                    validate_sources(spec, sources)
            except ValueError as exc:
                errors[str(exc)].append(owner)
    if errors:
        raise ValueError("\n".join(f"{message} · {', '.join(owners)}" for message, owners in errors.items()))
    if new:
        _require(baseline is None and "stateLayout" not in source and "courseEdition" in source,
                 "Para --new usa una edición nueva con courseEdition y sin stateLayout ni --baseline")
        result = state.course_edition.prepare_edition_lesson(draft, draft["courseEdition"])
        previous = None
    else:
        previous = source if baseline is None else baseline
        state.validate(source)
        if draft == source:
            result = draft
        else:
            _require(source.get("stateLayout", {}).get("version") == 2,
                     "Para revisar una publicación prepara antes su stateLayout v2")
            result = state.publication_history.revise(
                source, draft, source["stateLayout"]["current"], {}, {}, state.state_fingerprint)
        if previous != result:
            state.validate_publication_transition(previous, result)
    state.validate(result)
    require_classification(previous, result)
    return result


def main():
    import stable_state_layout as state
    parser = argparse.ArgumentParser(description="Previsualiza la evaluación de cada editor C++ antes de publicar.")
    parser.add_argument("source", type=Path, help="Lección fuente")
    parser.add_argument("map", type=Path, nargs="?", help="Mapa JSON del identificador de cada editor a su plan")
    parser.add_argument("--expect", type=Path, help="Mapa independiente de evidencias exigidas por editor")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--baseline", type=Path, help="Publicación anterior si difiere de la fuente")
    mode.add_argument("--new", action="store_true", help="Primera edición con courseEdition sin stateLayout")
    parser.add_argument("--output", type=Path, help="Archivo nuevo para guardar la lección resultante")
    args = parser.parse_args()
    try:
        result = configure(state.load(args.source), state.load(args.map) if args.map else {},
                           new=args.new, baseline=state.load(args.baseline) if args.baseline else None)
        print(preview(result, state.load(args.expect) if args.expect else None))
        print("Previsualización de autoría. Falta contrastar los programas con el lector nativo.")
        if args.output:
            content = state.exact_math_json.dumps(result, indent=2)
            with args.output.open("x", encoding="utf8", newline="\n") as dest:
                dest.write(content + "\n")
    except (ValueError, TypeError, OSError, KeyError, IndexError) as exc:
        print(f"Configuración rechazada. {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
