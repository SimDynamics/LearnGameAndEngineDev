"""Author finite, observable C++ procedures. No inferred lesson topics or student code."""
from __future__ import annotations

import argparse
from collections import Counter, defaultdict
from copy import deepcopy
from itertools import combinations
from pathlib import Path
import re
import sys

import procedure_catalog as catalog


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


def _affine(item, name):
    scale, offset = item.get("scale", 1), item.get("offset", 0)
    _require(_integer(scale) and scale != 0 and _integer(offset),
             f"{name} requiere scale entero distinto de cero y offset entero")
    return scale, offset


def _signatures(spec, evidence):
    functions = {}
    standalone = spec["preserve"] == "program" or (
        spec["preserve"] == "none" and ("headers" in spec or "fixedFiles" in spec))
    _list(spec["functions"], "functions", 12, 0 if standalone and "cases" not in spec else 1)
    for fn in spec["functions"]:
        _fields(fn, "functions", ("name", "returnType", "parameters"),
                ("preserve", "constexpr", "loop", "assertions", "constantCalls", "file", "localUsing",
                 "matchBySignature", "assertionPlacement", "preserveVectors", "functionCases"))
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
        if "preserveVectors" in fn:
            indices = fn["preserveVectors"]
            _list(indices, f"{name}.preserveVectors", 4)
            _require(all(type(i) is int and 0 <= i < len(params) and params[i] == "constIntVectorRef"
                         for i in indices) and len(set(indices)) == len(indices),
                     f"{name}.preserveVectors requiere índices distintos de parámetros constIntVectorRef desde cero")
            evidence.add("preserveVectors")
        if "assertionPlacement" in fn:
            _require(fn["assertionPlacement"] == "afterDefinitionBeforeMain" and "assertions" in fn,
                     f"{name}.assertionPlacement exige afterDefinitionBeforeMain y assertions")
            evidence.add("assertionPlacement")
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
            for index, item in enumerate(fn[field]):
                path = f"{name}.{field}[{index}]"
                _fields(item, path, ("arguments", "returns"),
                        ("outputField", "scale", "offset") if field == "constantCalls" else ())
                args = _arguments(item["arguments"], fn)
                _require(args not in seen and _integer(item["returns"], fn["returnType"]),
                         f"{name}.{field} incluye argumentos repetidos o retorno inválido")
                if "outputField" in item:
                    _require(fn["returnType"] == "int" and type(item["outputField"]) is int
                             and 0 <= item["outputField"] < 2048,
                             f"{path}.outputField necesita un retorno int y un índice entero entre 0 y 2047")
                    scale, offset = _affine(item, path)
                    value = item["returns"] * scale + offset
                    _require(all(-2**31 <= n < 2**31 for n in (value, value + scale)),
                             f"{path}.outputField necesita resultados int en el control y el contraste")
                    evidence.add("outputField")
                else:
                    _require("scale" not in item and "offset" not in item,
                             f"{path} requiere outputField para aplicar una transformación")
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


def _flow(call, fn, loop_callers, evidence):
    name, params = fn["name"], fn["parameters"]
    if "loopCoverage" in call:
        _require("loopGroup" in call and call["loopCoverage"] == "all",
                 f"{name}.loopCoverage requiere all y un loopGroup")
        evidence.add("loopCoverage")
    if "loopGroup" in call:
        group = call["loopGroup"]
        settings = call["caller"], call.get("loopCoverage")
        _require(_identifier(group) and loop_callers.setdefault(group, settings) == settings,
                 f"{name}.loopGroup requiere un identificador y un mismo caller y loopCoverage para todo el recorrido")
        evidence.add("loopGroup")
    if "mutableArguments" in call:
        indices = call["mutableArguments"]
        _list(indices, "mutableArguments", 4)
        _require(all(type(i) is int and 0 <= i < len(params) and params[i] != "constIntVectorRef"
                     for i in indices) and len(set(indices)) == len(indices),
                 f"{name}.mutableArguments requiere índices distintos de argumentos escalares desde cero")
        evidence.add("mutableArguments")
    if "effects" not in call:
        return
    _list(call["effects"], "effects", 8)
    evidence.add("effects")
    seen = set()
    alternatives = Counter()
    for index, effect in enumerate(call["effects"]):
        path = f"{name}.effects[{index}]"
        _fields(effect, path, ("source", "target"),
                ("minHits", "occurrence", "responseDelta", "anyOf", "sequences", "grouping", "scale", "offset"))
        if "anyOf" in effect:
            _require(_identifier(effect["anyOf"]), f"{name}.effects.anyOf requiere un identificador de grupo")
            alternatives[effect["anyOf"]] += 1
            evidence.add("anyOf")
        source, target = effect["source"], effect["target"]
        cap = catalog.CAPABILITIES.get(source) if type(source) is str else None
        _require(cap and "effect" in cap.traits,
                 f"{path} sin evidencia para la operación {source}. Consulta los efectos en --catalog")
        if "grouping" in cap.traits:
            _require(effect.get("grouping") in ("turns", "terms"),
                     f"{path}.{source} requiere grouping. Usa terms para sumandos o turns para vueltas")
            _require(target != "return" or fn["returnType"] == "int",
                     f"{path}.{source} requiere un retorno int o un argumento intRef")
        else:
            _require("grouping" not in effect, f"{path} no admite grouping. Usa accumulation para agrupar")
        _require("affine" in cap.traits or ("scale" not in effect and "offset" not in effect),
                 f"{path} no admite transformaciones. Usa accumulation para observar el valor transformado")
        scale, offset = _affine(effect, path)
        sequences = effect.get("sequences", [])
        if "sequences" in cap.traits:
            _require("minHits" not in effect and "occurrence" not in effect,
                     f"{path}.{source} ya comprueba toda la secuencia. Omite minHits y occurrence")
            _list(sequences, f"{path}.{source}.sequences", 8)
            for row in sequences:
                _list(row, f"{path}.{source}.sequences[]", 128)
                _require(all(_integer(value) for value in row),
                         f"{path}.{source} requiere enteros entre −1 000 000 y 1 000 000 por elemento")
        else:
            _require("sequences" not in effect, f"{path}.{source} no admite sequences")
        if target == "return":
            _require("returns" in call and fn["returnType"] in ("int", "bool"),
                     f"{name}.effects necesita returns de tipo int o bool para observar el retorno")
        else:
            _require(type(target) is int and 0 <= target < len(params) and params[target] == "intRef"
                     and "after" in call,
                     f"{name}.effects necesita return o un índice intRef con after")
        hits, when = effect.get("minHits", 1), effect.get("occurrence", "last")
        _require(type(hits) is int and 1 <= hits <= 4096 and when in ("first", "last"),
                 f"{name}.effects requiere minHits entero de 1 a 4096 y occurrence first o last")
        delta = effect.get("responseDelta", 0)
        if "responseDelta" in effect:
            _require("responseDelta" in cap.traits and _integer(delta) and delta != 0,
                     f"{path} requiere un efecto con responseDelta y un entero no nulo")
            if target == "return" and fn["returnType"] == "bool":
                _require(delta == (-1 if call["returns"] else 1),
                         f"{name}.effects requiere un responseDelta que invierta el retorno bool")
            evidence.add("responseDelta")
        key = (source, target, hits, when, delta, effect.get("anyOf"), tuple(map(tuple, sequences)),
               effect.get("grouping"), scale, offset)
        _require(key not in seen, f"{name}.effects incluye una observación repetida")
        seen.add(key)
        evidence.add(source)
    for group, count in alternatives.items():
        _require(count >= 2, f"{name}.effects.anyOf exige dos alternativas o más por llamada para {group}")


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
    loop_callers = {}
    events, changed = [], []
    for index, call in enumerate(calls):
        _fields(call, "calls", ("function", "caller", "arguments"),
                ("returns", "after", "writes", "replace", "bindings", "loopGroup", "loopCoverage",
                 "mutableArguments", "effects"))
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
        try:
            _flow(call, fn, loop_callers, evidence)
        except ValueError as exc:
            raise ValueError(f"calls[{index}] · {exc}") from exc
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
    contributions = 0
    for index, case in enumerate(spec["cases"]):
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
        try:
            events, replacements = _calls(case, functions, relations, evidence)
        except ValueError as exc:
            raise ValueError(f"cases[{index}] · {exc}") from exc
        contributions += sum(len(row) for call in case["calls"] for effect in call.get("effects", [])
                             for row in effect.get("sequences", []))
        _require(contributions <= 16384, "El plan admite hasta 16 384 contribuciones en total")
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


def _function_cases(spec, fn, relations, evidence):
    """Isolated return checks do not create or consume a main trace."""
    if "functionCases" not in fn:
        return
    name = fn["name"]
    label = f"{name}.functionCases"
    _list(fn["functionCases"], label, 64)
    _require(fn["returnType"] in ("bool", "int") and "intRef" not in fn["parameters"],
             f"{label} requiere un retorno int o bool y parámetros de lectura")
    evidence.add("functionCases")
    expected = {}
    for i, row in enumerate(fn["functionCases"]):
        path = f"{label}[{i}]"
        _fields(row, path, ("arguments", "returns"))
        try:
            args = _arguments(row["arguments"], fn)
        except ValueError as exc:
            raise ValueError(f"{path} · {exc}") from exc
        value = row["returns"]
        _require(_integer(value, fn["returnType"]), f"{path}.returns incompatible con {fn['returnType']}")
        _require(args not in expected, f"{path} repite los argumentos de otro ensayo")
        expected[args] = value
        _require(name not in relations or relations[name].get(args) == value,
                 f"{path} contradice el dominio o retorno de relations")
        for key in ("assertions", "constantCalls"):
            for other in fn.get(key, []):
                _require(tuple(other["arguments"]) != args or other["returns"] == value,
                         f"{path} contradice el retorno de {key}")
    for i, case in enumerate(spec.get("cases", [])):
        changed = any("replace" in c for c in case["calls"])
        for j, call in enumerate(case["calls"]):
            if call["function"] != name or "returns" not in call or (changed and "replace" not in call):
                continue
            args = _arguments(call["arguments"], fn)
            _require(expected.get(args, call["returns"]) == call["returns"],
                     f"cases[{i}] · calls[{j}] contradice el retorno de {label} para los mismos argumentos")


def _call_obligations(spec, functions, evidence):
    """Resolve plan-wide obligations against the calls in each execution."""
    cases = spec.get("cases", [])
    if "preserveVectors" in evidence:
        called = {call["function"] for case in cases for call in case["calls"]}
        for name, fn in functions.items():
            _require("preserveVectors" not in fn or name in called or "functionCases" in fn,
                     f"{name}.preserveVectors necesita una llamada a {name} en cases o en sus propios functionCases")
    if "callForms" in spec:
        evidence.add("callForms")
        _list(spec["callForms"], "callForms", 64)
        seen = set()
        for i, group in enumerate(spec["callForms"]):
            path = f"callForms[{i}]"
            _fields(group, path, ("caller", "functions", "short", "qualified"))
            caller, names = group["caller"], group["functions"]
            _require(type(caller) is str and (caller == "main" or caller in functions),
                     f"{path}.caller requiere main o una función del plan")
            _list(names, f"{path}.functions", 12)
            _require(all(type(n) is str and n in functions for n in names) and len(set(names)) == len(names),
                     f"{path}.functions requiere nombres distintos de funciones del plan")
            key = caller, frozenset(names)
            _require(key not in seen, f"{path} repite un grupo del mismo llamador")
            seen.add(key)
            _require(all(_integer(group[k]) and group[k] >= 0 for k in ("short", "qualified"))
                     and group["short"] + group["qualified"] == len(names),
                     f"{path} requiere recuentos enteros no negativos. short + qualified debe cubrir functions")
            observed = False
            for j, case in enumerate(cases):
                called = {c["function"] for c in case["calls"] if c["caller"] == caller}
                if called.isdisjoint(names):
                    continue
                missing = set(names) - called
                _require(not missing, f"cases[{j}] · {path} necesita llamadas de {caller} a "
                                      f"{', '.join(sorted(missing))}. Separa los grupos condicionales.")
                observed = True
            _require(observed, f"{path} necesita un caso con todas las funciones llamadas desde {caller}")
    if "localTotals" in spec:
        evidence.add("localTotals")
        _list(spec["localTotals"], "localTotals", 64)
        seen = set()
        distinct = defaultdict(set)
        for i, total in enumerate(spec["localTotals"]):
            path = f"localTotals[{i}]"
            _fields(total, path, ("function", "outputField"), ("distinctGroup",))
            name, field = total["function"], total["outputField"]
            _require(type(name) is str and name in functions and functions[name]["returnType"] == "int",
                     f"{path}.function requiere una función del plan con retorno int")
            _require(type(field) is int and 0 <= field < 2048,
                     f"{path}.outputField requiere un índice entero entre 0 y 2047")
            _require((name, field) not in seen, f"{path} repite el productor y el campo")
            seen.add((name, field))
            if "distinctGroup" in total:
                group = total["distinctGroup"]
                _require(_identifier(group), f"{path}.distinctGroup requiere un identificador")
                _require(name not in distinct[group], f"{path}.distinctGroup {group} repite el productor {name}")
                distinct[group].add(name)
                evidence.add("distinctGroup")
        if distinct:
            active = defaultdict(set)
            for i, case in enumerate(cases):
                for call in case["calls"]:
                    if call["caller"] == "main":
                        active[call["function"]].add(i)
            for group, names in distinct.items():
                _require(len(names) >= 2, f"distinctGroup {group} necesita al menos dos productores distintos")
                for a, b in combinations(sorted(names), 2):
                    _require(not active[a].isdisjoint(active[b]),
                             f"distinctGroup {group} necesita un caso donde main llame tanto a {a} como a {b}")


def _output_fields(spec, evidence):
    """All relevant fields must agree in a single output of each applicable case."""
    constants = defaultdict(set)
    for fn in spec["functions"]:
        for index, item in enumerate(fn.get("constantCalls", [])):
            if "outputField" in item:
                expected = item["returns"] * item.get("scale", 1) + item.get("offset", 0)
                constants[item["outputField"], expected].add(f"{fn['name']}.constantCalls[{index}]")
    totals = spec.get("localTotals", [])
    witnessed = set()
    control = False
    for case_number, case in enumerate(spec.get("cases", [])):
        ordinary = "literal" not in case and all("replace" not in c for c in case["calls"])
        control |= ordinary
        needed = defaultdict(set)
        if ordinary:
            for key, paths in constants.items():
                needed[key].update(paths)
        for i, total in enumerate(totals):
            name = total["function"]
            values = []
            for j, call in enumerate(case["calls"]):
                if call["caller"] != "main" or call["function"] != name:
                    continue
                _require("returns" in call, f"cases[{case_number}] · calls[{j}] · localTotals[{i}] "
                                            f"necesita returns en cada llamada de main a {name}")
                values.append(call.get("replace", call["returns"]))
            if values:
                witnessed.add(i)
                needed[total["outputField"], sum(values)].add(f"localTotals[{i}] ({name})")
        if not needed:
            continue
        best = set(needed)
        for output in case["outputs"]:
            missing = set(needed)
            for field, token in enumerate(re.findall(r"[+-]?[0-9]+", output)):
                digits = token.lstrip("+-0")
                if len(digits) <= 10:
                    value = int(digits or "0")
                    missing.discard((field, -value if token.startswith("-") else value))
            if len(missing) < len(best):
                best = missing
        if best:
            field, expected = min(best)
            path = ", ".join(sorted(needed[field, expected]))
            raise ValueError(f"cases[{case_number}] · {path} · outputField {field} sin evidencia. "
                             f"Declara una salida compatible con todos los campos y el campo {field} "
                             f"igual a {expected} o corrige el índice, los retornos o la transformación.")
    _require("constantCalls" not in evidence or control,
             "constantCalls necesita una ejecución de control sin sustituciones")
    for i, total in enumerate(totals):
        _require(i in witnessed, f"localTotals[{i}] necesita una llamada desde main a {total['function']}")


def _argument_origins(spec, functions, evidence):
    """Match only the declared call edges. A missing branch in one trial is legal."""
    if "argumentOrigins" not in spec:
        return
    evidence.add("argumentOrigins")
    origins = spec["argumentOrigins"]
    _list(origins, "argumentOrigins", 13 * 12 * 4)
    slots = defaultdict(dict)
    bindings, groups = defaultdict(list), defaultdict(dict)
    for i, origin in enumerate(origins):
        label = f"argumentOrigins[{i}]"
        _fields(origin, label, ("caller", "function", "argument"), ("local", "constant", "binding", "distinctGroup"))
        caller, fn, arg = origin["caller"], origin["function"], origin["argument"]
        _require(type(caller) is str and (caller == "main" or caller in functions),
                 f"{label}.caller requiere main o una función del plan")
        _require(type(fn) is str and fn in functions, f"{label}.function requiere una función del plan")
        params = functions[fn]["parameters"]
        _require(type(arg) is int and 0 <= arg < len(params) and params[arg] != "constIntVectorRef",
                 f"{label}.argument requiere una posición escalar desde cero en {fn}")
        for key in ("local", "constant"):
            _require(origin.get(key, True) is True, f"{label}.{key} requiere true u omitir la propiedad")
        for key in ("binding", "distinctGroup"):
            _require(key not in origin or _identifier(origin[key]), f"{label}.{key} requiere un identificador")
        edge = caller, fn
        _require(arg not in slots[edge], f"{label} repite {caller} → {fn}[{arg}]")
        slots[edge][arg] = origin
        _require(params[arg] != "intRef" or "constant" not in origin,
                 f"{label}.constant es incompatible con intRef en {fn}[{arg}]")
        if "binding" in origin:
            bindings[caller, origin["binding"]].append(edge)
        if "distinctGroup" in origin:
            # Unnamed positions are separate members, even if their values coincide.
            member = origin.get("binding", i)
            groups[caller, origin["distinctGroup"]].setdefault(member, set()).add(edge)

    active, repeated = defaultdict(set), set()
    for i, case in enumerate(spec.get("cases", [])):
        counts = Counter(call["function"] for call in case["calls"])
        observed = defaultdict(list)
        for call in case["calls"]:
            caller, fn = edge = call["caller"], call["function"]
            if edge not in slots:
                continue
            if i in active[edge]:
                repeated.add(edge)
            active[edge].add(i)
            for arg, origin in slots[edge].items():
                param = functions[fn]["parameters"][arg]
                mutable = param == "intRef" or arg in call.get("mutableArguments", [])
                _require(not (mutable and "constant" in origin),
                         f"cases[{i}] · argumentOrigins de {fn}[{arg}] contradice mutableArguments")
                if "binding" in origin and (caller == "main" or counts[caller] == 1):
                    observed[caller, origin["binding"]].append(
                        ("constant" in origin, mutable, param == "boolValue", call["arguments"][arg]))
        for (caller, binding), uses in observed.items():
            if not any(use[0] for use in uses):
                continue
            label = f"cases[{i}] · argumentOrigins de {caller} · binding {binding}"
            _require(not any(use[1] for use in uses), f"{label} exige un objeto constante y modificable")
            # The declared parameters need not have the source object's
            # type. A constant 0.5 converts to both 0 and true.
            if caller == "main":
                _require(len({v for _, _, boolean, v in uses if not boolean}) <= 1
                         and len({v for _, _, boolean, v in uses if boolean}) <= 1,
                         f"{label} exige valores incompatibles para la misma constante")
    for edge in slots:
        _require(active[edge], f"argumentOrigins requiere una llamada de {edge[0]} a {edge[1]} en cases")
    for (caller, name), edges in bindings.items():
        _require(edges[0] in repeated if len(edges) == 1 else
                 all(not active[a].isdisjoint(active[b]) for a, b in combinations(edges, 2)),
                 f"argumentOrigins · binding {name} necesita observar juntos sus usos desde {caller} en un caso")
    for (caller, name), members in groups.items():
        trials = [set().union(*(active[edge] for edge in edges)) for edges in members.values()]
        _require(len(trials) >= 2 and all(not a.isdisjoint(b) for a, b in combinations(trials, 2)),
                 f"argumentOrigins · distinctGroup {name} necesita observar juntos objetos distintos desde {caller}")


def _project_obligations(spec, functions, evidence):
    if "headers" not in spec and "fixedFiles" not in spec:
        return
    import stable_state_layout as state

    def distinct(paths, label, limit=256):
        _list(paths, label, limit)
        _require(all(type(path) is str for path in paths) and len(set(paths)) == len(paths),
                 f"{label} requiere nombres de texto sin repetir")

    if "fixedFiles" in spec:
        distinct(spec["fixedFiles"], "fixedFiles")
        _require(all(state._project_valid_path(path) for path in spec["fixedFiles"]),
                 "fixedFiles requiere rutas válidas del proyecto")
        evidence.add("fixedFiles")
    if "headers" not in spec:
        return
    _list(spec["headers"], "headers", 256)
    seen = set()
    for i, header in enumerate(spec["headers"]):
        label = f"headers[{i}]"
        _fields(header, label, ("file",), ("declarations", "includedBy", "guard"))
        path = header["file"]
        _require(state._project_valid_path(path) and not state._project_is_source(path) and path not in seen,
                 f"{label}.file requiere una cabecera válida sin repetir")
        seen.add(path)
        _require(len(header) > 1, f"{label} · {path} requiere declarations, includedBy o guard")
        if "declarations" in header:
            distinct(header["declarations"], f"{label}.declarations", 12)
            for name in header["declarations"]:
                _require(name in functions and not functions[name].get("matchBySignature"),
                         f"{label}.declarations · {name} requiere una firma en functions con nombre fijo")
            evidence.add("declarations")
        if "includedBy" in header:
            distinct(header["includedBy"], f"{label}.includedBy")
            _require(all(state._project_valid_path(p) and state._project_is_source(p) for p in header["includedBy"]),
                     f"{label}.includedBy requiere rutas de fuentes C++")
            evidence.add("includedBy")
        if "guard" in header:
            _require(_identifier(header["guard"]), f"{label}.guard requiere el identificador de la macro")
            evidence.add("guard")


def features(spec):
    """Validate one plan independently and derive the exact set of observed facts."""
    _fields(spec, "procedure", ("kind", "id", "revision", "preserve", "functions"),
            ("relations", "cases", "prohibitUsingNamespace", "catalogVersion", "callForms", "localTotals",
             "headers", "fixedFiles", "argumentOrigins"))
    version = spec.get("catalogVersion", 1)
    _require(type(version) is int and 1 <= version <= catalog.VERSION,
             f"catalogVersion sin soporte. Usa una versión de 1 a {catalog.VERSION}")
    _require(spec["kind"] == "procedure" and _identifier(spec["id"]) and
             _integer(spec["revision"]) and spec["revision"] > 0,
             "Cada procedure requiere id único y revisión entera positiva")
    _require(spec["preserve"] in ("none", "program", "slots"), "Política de conservación desconocida")
    evidence = set()
    if spec["preserve"] != "none":
        evidence.add(spec["preserve"])
    functions = _signatures(spec, evidence)
    _project_obligations(spec, functions, evidence)
    if "prohibitUsingNamespace" in spec:
        _require(spec["prohibitUsingNamespace"] is True and "localUsing" in evidence,
                 "prohibitUsingNamespace requiere true y candidatos de localUsing")
        evidence.add("prohibitUsingNamespace")
    relations = _relations(spec, functions, evidence)
    if "cases" in spec:
        _cases(spec, functions, relations, evidence)
    for fn in functions.values():
        _function_cases(spec, fn, relations, evidence)
    _call_obligations(spec, functions, evidence)
    _argument_origins(spec, functions, evidence)
    if "constantCalls" in evidence or "localTotals" in evidence:
        _output_fields(spec, evidence)
    for fact in sorted(evidence):
        capability = catalog.CAPABILITIES.get(fact)
        _require(capability is not None, f"Sin evidencia de {fact}. Consulta --catalog")
        _require(version >= capability.since,
                 f"{fact} sin soporte en la versión {version}. Declara catalogVersion {capability.since} "
                 "y comprueba las dependencias con --preflight")
    return evidence


def _flow_coverage(spec):
    """Bind repeated obligations to their positions, as in cpp_flow_coverage."""
    fields = []
    if spec.get("catalogVersion", 1) != 1:
        fields.extend(("catalogVersion", spec["catalogVersion"]))
    for group in spec.get("callForms", []):
        fields.extend(("callForms", group["caller"], len(group["functions"]), *group["functions"],
                       group["short"], group["qualified"]))
    for total in spec.get("localTotals", []):
        fields.extend(("localTotals", total["function"], total["outputField"]))
        if "distinctGroup" in total:
            fields.extend(("distinctGroup", total["distinctGroup"]))
    # Project paths can contain slashes and non-ASCII names. Frame each
    # component by UTF-8 byte count, matching cpp_flow_coverage.
    def path_field(path):
        fields.extend((len(path.encode("utf8")), path))

    for h in spec.get("headers", []):
        fields.append("header")
        path_field(h["file"])
        fields.extend((len(h.get("declarations", [])), *h.get("declarations", [])))
        fields.append(len(h.get("includedBy", [])))
        for path in h.get("includedBy", []):
            path_field(path)
        fields.append(h.get("guard", ""))
    if "fixedFiles" in spec:
        fields.extend(("fixedFiles", len(spec["fixedFiles"])))
        for path in spec["fixedFiles"]:
            path_field(path)
    for origin in spec.get("argumentOrigins", []):
        fields.extend(("argumentOrigins", origin["caller"], origin["function"], origin["argument"],
                       int("local" in origin), int("constant" in origin),
                       origin.get("binding", ""), origin.get("distinctGroup", "")))
    for i, fn in enumerate(spec["functions"]):
        if "functionCases" in fn:
            fields.extend(("functionCases", i, fn["name"], len(fn["functionCases"])))
            for item in fn["functionCases"]:
                args = item["arguments"]
                vectors = [(index, arg) for index, arg in enumerate(args) if type(arg) is list]
                fields.append(len(args))
                fields.extend(0 if type(arg) is list else arg for arg in args)
                fields.append(len(vectors))
                for index, values in vectors:
                    fields.extend((index, len(values), *values))
                fields.append(item["returns"])
        if "preserveVectors" in fn:
            fields.extend(("preserveVectors", i, fn["name"], len(fn["preserveVectors"]), *fn["preserveVectors"]))
        for item in fn.get("constantCalls", []):
            if "outputField" in item:
                fields.extend(("outputField", i, fn["name"], len(item["arguments"]), *item["arguments"],
                               item["returns"], item["outputField"], item.get("scale", 1), item.get("offset", 0)))
        if "assertionPlacement" in fn:
            fields.extend(("assertionPlacement", i, fn["name"], fn["assertionPlacement"]))
            for assertion in fn["assertions"]:
                fields.extend(("assert", *assertion["arguments"], assertion["returns"]))
    for i, case in enumerate(spec.get("cases", [])):
        for j, call in enumerate(case["calls"]):
            if spec.get("catalogVersion", 1) >= 3:
                fields.extend(("route", i, j, call["caller"], call["function"]))
                for key in ("returns", "replace"):
                    if type(call.get(key)) is int:
                        fields.extend((key, call[key]))
            if not any(key in call for key in ("loopGroup", "mutableArguments", "effects")):
                continue
            fields.extend(("call", i, j, call["caller"], call["function"], call.get("loopGroup", ""),
                           *call.get("mutableArguments", [])))
            if "loopCoverage" in call:
                fields.append("loopCoverage")
            for effect in call.get("effects", []):
                target = -1 if effect["target"] == "return" else effect["target"]
                fields.extend((effect["source"], target, effect.get("minHits", 1),
                               effect.get("occurrence", "last"), effect.get("responseDelta", 0)))
                if "grouping" in effect:
                    fields.extend((effect["grouping"], effect.get("scale", 1), effect.get("offset", 0)))
                if "anyOf" in effect:
                    fields.extend(("anyOf", effect["anyOf"]))
                if "sequences" in effect:
                    fields.extend(("sequences", len(effect["sequences"])))
                    for row in effect["sequences"]:
                        fields.extend((len(row), *row))
    if not fields:
        return None
    # One bounded consistency marker per plan, independent of JSON formatting.
    checksum = 14695981039346656037
    for byte in ("/".join(map(str, fields)) + "/").encode("utf8"):
        checksum = ((checksum ^ byte) * 1099511628211) & 0xffffffffffffffff
    return f"flow_{checksum}"


def obligations(spec):
    features_present = features(spec)
    coverage = _flow_coverage(spec)
    if coverage:
        features_present.add(coverage)
    prefix = "procedure:" + spec["id"]
    return [prefix, *(prefix + ":" + name for name in sorted(features_present))]


def validate_sources(spec, sources, require=_require, *, project_files=()):
    """Bind each plan to its editor, including unselected header paths."""
    files = {entry["path"] for entry in project_files}
    for header in spec.get("headers", []):
        require(header["file"] in files, f"headers · falta {header['file']} en projectFiles")
        for path in header.get("includedBy", []):
            require(path in sources, f"{header['file']} · includedBy exige {path} en sourceFiles")
    for path in spec.get("fixedFiles", []):
        require(path in files, f"fixedFiles · falta {path} en projectFiles")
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


def preflight(document):
    """Check only components required by the declared observations at publication."""
    needs_analyzer = []
    for item in document.get("compilerInputChecks", []):
        for plan in item.get("referenceChecks", []):
            if plan["kind"] != "procedure":
                continue
            required = sorted(name for name in features(plan)
                              if "analyzer" in catalog.CAPABILITIES[name].traits)
            if required:
                needs_analyzer.append(f"{item['activity']} · {plan['id']} · {', '.join(required)}")
    if needs_analyzer and not catalog.analyzer_available():
        raise ValueError("Falta el componente de análisis semántico compatible. Verifica la instalación de "
                         f"{catalog.ANALYZER} y repite --preflight.\n" + "\n".join(needs_analyzer))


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
            lines.append(f"  Plan {ref['id']} · revisión {ref['revision']} · conservación {ref['preserve']} "
                         f"· catálogo {ref.get('catalogVersion', 1)}")
            for origin in ref.get("argumentOrigins", []):
                details = [key for key in ("local", "constant") if key in origin]
                details.extend(key + " " + origin[key] for key in ("binding", "distinctGroup") if key in origin)
                lines.append(f"  argumentOrigins · {origin['caller']} → {origin['function']}[{origin['argument']}]"
                             + " · objeto" + "".join(" · " + part for part in details))
            for header in ref.get("headers", []):
                details = [key + " " + ", ".join(header[key]) for key in ("declarations", "includedBy") if key in header]
                if "guard" in header:
                    details.append("guard " + header["guard"])
                lines.append(f"  Cabecera · {header['file']} · " + " · ".join(details))
            if "fixedFiles" in ref:
                lines.append("  fixedFiles · " + ", ".join(ref["fixedFiles"]))
            effects = [(call["function"], effect)
                       for case in ref.get("cases", []) for call in case["calls"]
                       for effect in call.get("effects", [])]
            loop_effects = {name for name, e in effects
                            if e["source"] in ("iteration", "loopUpdate", "contributions", "accumulation")}
            for fn in ref["functions"]:
                syntax = ", ".join(key for key in ("preserve", "constexpr", "loop", "assertions", "constantCalls",
                                                    "localUsing", "matchBySignature", "assertionPlacement")
                                   if key in fn)
                params = ", ".join(fn["parameters"])
                file = f" en {fn['file']}" if "file" in fn else ""
                lines.append(f"  Fuente y compilación · {fn['returnType']} {fn['name']}({params}){file} {syntax}".rstrip())
                if "preserveVectors" in fn:
                    lines.append(f"  {fn['name']} · preserveVectors · índices {fn['preserveVectors']}")
                if "functionCases" in fn:
                    lines.append(f"  {fn['name']} · functionCases · ensayos aislados {len(fn['functionCases'])}")
                for item in fn.get("constantCalls", []):
                    if "outputField" in item:
                        lines.append(f"  {fn['name']} · outputField {item['outputField']} · "
                                     f"retorno × {item.get('scale', 1)} {item.get('offset', 0):+}")
                if fn.get("loop") and fn["name"] not in loop_effects:
                    lines.append(f"  Aviso · loop en {fn['name']} comprueba solo la presencia de un bucle. "
                                 "Para exigir que influya en el resultado, añade effects con iteration, loopUpdate "
                                 "o contributions.")
                if fn.get("matchBySignature"):
                    space = fn["name"].rpartition("::")[0] or "global"
                    lines.append(f"  Rol {fn['name']} · nombre local libre en el espacio {space}, firma única")
            for group in ref.get("callForms", []):
                lines.append(f"  callForms · {group['caller']} → {', '.join(group['functions'])} · "
                             f"short {group['short']} · qualified {group['qualified']}")
            for total in ref.get("localTotals", []):
                group = f" · distinctGroup {total['distinctGroup']}" if "distinctGroup" in total else ""
                lines.append(f"  localTotals · main · suma de {total['function']} → outputField {total['outputField']}{group}")
            for rel in ref.get("relations", []):
                rows = rel["rows"]
                bases = sum("children" not in row for row in rows)
                changes = sum("delta" in row for row in rows)
                lines.append(f"  Aislamiento de {rel['function']} · filas {len(rows)}, bases {bases}, "
                             f"contrastes del retorno interno {changes}")
            if "cases" in ref:
                if effects:
                    lines.append("  Aviso · Los efectos requieren una solución de referencia instrumentable. "
                                 "Ejecuta la referencia y las alternativas válidas con el lector antes de publicar. "
                                 "La validación del JSON por sí sola no demuestra estas dependencias.")
                if any("anyOf" in effect for _, effect in effects):
                    lines.append("  En cada llamada basta una alternativa por grupo anyOf. "
                                 "Todos los efectos sin grupo son obligatorios.")
                if any(effect["source"] == "contributions" for _, effect in effects):
                    lines.append("  Cada secuencia declara una contribución al destino por vuelta, en orden. "
                                 "responseDelta exige además una actualización efectiva en cada vuelta.")
                cases = ref["cases"]
                changes = sum("replace" in call for case in cases for call in case["calls"])
                counts = [len(c["calls"]) for c in cases]
                lines.append(f"  Ejecución · casos {len(cases)}, llamadas por caso {min(counts)}–{max(counts)}, "
                             f"contrastes del retorno {changes}")
                checks = Counter()
                for case in cases:
                    for call in case["calls"]:
                        route = f"{call['caller']} → {call['function']}"
                        if "mutableArguments" in call:
                            checks[f"{route} · argumentos modificables {call['mutableArguments']}"] += 1
                        if "loopGroup" in call:
                            coverage = ("una llamada por vuelta" if call.get("loopCoverage") == "all"
                                        else "admite vueltas sin llamada")
                            checks[f"{route} · recorrido {call['loopGroup']} · {coverage}"] += 1
                        for effect in call.get("effects", []):
                            target = effect["target"]
                            end = "retorno" if target == "return" else f"referencia {target}"
                            delta = f" · variación {effect['responseDelta']:+}" if "responseDelta" in effect else ""
                            group = f" · anyOf {effect['anyOf']}" if "anyOf" in effect else ""
                            if "sequences" in effect:
                                selection = " o ".join(str(row) for row in effect["sequences"])
                                if "grouping" in effect:
                                    selection += (f" · {effect['grouping']} · estado × {effect.get('scale', 1)} "
                                                  f"{effect.get('offset', 0):+}")
                            else:
                                selection = f"{effect.get('occurrence', 'last')} · mínimo {effect.get('minHits', 1)}"
                            checks[f"{route} · {effect['source']} → {end} · {selection}{delta}{group}"] += 1
                for label, count in checks.items():
                    lines.append(f"  {label} · observaciones {count}")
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
    templates = mapping.get("$templates", {})
    _require(type(templates) is dict, "$templates debe ser un mapa de plantillas")
    for owner, value in mapping.items():
        if owner == "$templates":
            continue
        try:
            value = catalog.expand(value, templates)
        except ValueError as exc:
            raise ValueError(f"{owner} · {exc}") from exc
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
                    validate_sources(spec, sources, project_files=block.get("projectFiles", []))
            except ValueError as exc:
                errors[str(exc)].append(owner)
    if errors:
        raise ValueError("\n".join(f"{message} · {', '.join(owners)}" for message, owners in errors.items())
                         + "\nRevisa la obligación en --catalog y declara una observación compatible.")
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
    parser.add_argument("source", type=Path, nargs="?", help="Lección fuente")
    parser.add_argument("--catalog", action="store_true", help="Lista las capacidades, sus versiones y evidencias")
    parser.add_argument("--preflight", action="store_true", help="Comprueba las dependencias antes de publicar")
    parser.add_argument("map", type=Path, nargs="?", help="Mapa JSON del identificador de cada editor a su plan")
    parser.add_argument("--expect", type=Path, help="Mapa independiente de evidencias exigidas por editor")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--baseline", type=Path, help="Publicación anterior si difiere de la fuente")
    mode.add_argument("--new", action="store_true", help="Primera edición con courseEdition sin stateLayout")
    parser.add_argument("--output", type=Path, help="Archivo nuevo para guardar la lección resultante")
    args = parser.parse_args()
    if args.catalog:
        if args.source or args.new or args.output or args.baseline or args.expect or args.preflight:
            parser.error("Usa --catalog de forma independiente.")
        print(catalog.describe())
        return 0
    if not args.source:
        parser.error("Indica una lección o usa --catalog.")
    try:
        result = configure(state.load(args.source), state.load(args.map) if args.map else {},
                           new=args.new, baseline=state.load(args.baseline) if args.baseline else None)
        print(preview(result, state.load(args.expect) if args.expect else None))
        if args.preflight or args.output:
            preflight(result)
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
