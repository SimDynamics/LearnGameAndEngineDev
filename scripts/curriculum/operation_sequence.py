"""Composable procedure objectives. No lesson, page or function names are implicit."""
from copy import deepcopy
import math
import re
import procedure


def attach(document, activity, operations, cases, *, minimum, maximum, writer=None, lookup=None):
    """Add an objective to an unpublished revision, retaining the existing probes."""
    spec = {
        "kind": "operationSequence", "operations": list(operations), "cases": deepcopy(cases),
        "minimum": minimum, "maximum": maximum, "signatures": [],
    }
    for name, parameters in ((writer, ["doubleValue", "intRef"]), (lookup, ["constIntVectorRef", "intValue"])):
        if name is not None:
            spec["signatures"].append({"name": name, "returnType": "bool", "parameters": parameters})
    requirement = {"activity": activity, "requires": ["referenceChecks", *spec["operations"]]}
    checks = document.setdefault("compilerInputChecks", [])
    obligations = document.setdefault("compilerProcedureRequirements", [])
    check = next((c for c in checks if c["activity"] == activity), None)
    previous = next((c for c in obligations if c["activity"] == activity), None)
    if previous is not None or (check is not None and "referenceChecks" in check):
        # A later flow may already have appended its own obligations. Replaying
        # the same first objective must preserve those additional contracts.
        if (previous and check and check.get("referenceChecks", [])[:1] == [spec]
                and previous["requires"][:len(requirement["requires"])] == requirement["requires"]):
            return
        raise ValueError("Cannot replace an existing procedure objective")
    if check is None:
        check = {"activity": activity, "probes": []}
        checks.append(check)
    check["referenceChecks"] = [spec]
    obligations.append(requirement)


def validate_requirements(document, require, owners=None):
    obligations = document.get("compilerProcedureRequirements", [])
    checks = document.get("compilerInputChecks", [])
    require(type(obligations) is list and type(checks) is list and
            ("compilerProcedureRequirements" not in document or 1 <= len(obligations) <= 32),
            "Expected a bounded list of required procedures")
    declared = {}
    for entry in obligations:
        require(type(entry) is dict and set(entry) == {"activity", "requires"} and
                type(entry["activity"]) is str and entry["activity"] not in declared,
                "Missing or repeated procedure owner")
        names = entry["requires"]
        require(type(names) is list and 1 <= len(names) <= 96 and
                all(type(s) is str and s for s in names) and len(set(names)) == len(names),
                "Expected distinct procedure requirements")
        if "outputOnly" in names:
            owner = (owners or {}).get(entry["activity"], {})
            meta = document.get("stateLayout", {})
            require(names == ["outputOnly"] and meta.get("version") == 2 and
                    meta.get("locale") == "es" and owner.get("type") == "cpp_compiler" and
                    ("outputCheck" in owner or "compileCheck" in owner) and
                    not procedure.other_checks(document, entry["activity"]),
                    "outputOnly requiere un editor evaluado, sin requisitos de procedimiento")
        declared[entry["activity"]] = set(names)
    for check in checks:
        require(type(check) is dict and type(check.get("activity")) is str, "Missing input check identity")
        names = declared.pop(check["activity"], set())
        available = {key for key in ("procedureChecks", "referenceChecks", "functionCases", "earlyReturns")
                     if check.get(key)}
        if names == {"outputOnly"}:
            require(not available, "Un objetivo de resultado no puede exigir procedimientos")
            names.clear()
        refs = check.get("referenceChecks", [])
        require(type(refs) is list, "Expected a reference list")
        ids = set()
        for ref in refs:
            require(type(ref) is dict and type(ref.get("kind")) is str, "Missing reference kind")
            if ref["kind"] == "procedure":
                try:
                    evidence = set(procedure.obligations(ref))
                except ValueError as error:
                    require(False, f"{check['activity']} / {ref.get('id')}: {error}")
                require(ref["id"] not in ids, "Un contrato de procedimiento está repetido")
                ids.add(ref["id"])
                require({"referenceChecks", *evidence} <= names,
                        f"{check['activity']} requiere declarar todas las obligaciones de {ref['id']}")
                available.update(evidence)
            else:
                available.add(ref["kind"])
            if ref["kind"] in ("operationSequence", "functionFlow"):
                steps = ref.get("operations")
                require(type(steps) is list and all(type(s) is str for s in steps) and
                        {"referenceChecks", *steps} <= names, "Declare every required operation")
                available.update(steps)
        require(names <= available, f"{check['activity']} sin evidencia para {', '.join(sorted(names - available))}")
    require(all(names == {"outputOnly"} for names in declared.values()),
            "A required activity has no input check")


def validate(ref, public, key, valid_function, require):
    require(set(ref) == {"kind", "operations", "minimum", "maximum", "signatures", "cases"},
            "Unexpected or incomplete operation contract")
    lo, hi = ref["minimum"], ref["maximum"]
    require(type(lo) is int and type(hi) is int and -1000000 <= lo < hi <= 1000000,
            "Expected two increasing integer bounds")
    steps = ref["operations"]
    write, lookup = "writeOnSuccess" in steps, "lookupOnSuccess" in steps
    same, compare = "sameDestination" in steps, "compareOriginal" in steps
    ordered = ["finite", "closedInterval"] if write else []
    if "round" in steps:
        ordered.append("round")
    ordered.append("toInt")
    parameters = []
    modes = {"ordinary", "forceInteger"}
    if write:
        parameters.append(["doubleValue", "intRef"])
        ordered.append("writeOnSuccess")
        modes.add("forceRejected")
        if same:
            ordered.append("sameDestination")
        if lookup:
            parameters.append(["constIntVectorRef", "intValue"])
            ordered.extend(["lookupOnSuccess", "appendUnique"])
            modes.add("forceLookup")
        if compare:
            ordered.append("compareOriginal")
            modes.add("forceComparisonFalse")
    sigs = ref["signatures"]
    require(steps == ordered and type(sigs) is list and len(sigs) == len(parameters),
            "Unsupported order or missing procedure role")
    names = set()
    for sig, params in zip(sigs, parameters):
        require(type(sig) is dict and set(sig) == {"name", "returnType", "parameters"} and
                valid_function(sig["name"]) and sig["name"] not in names and
                sig["returnType"] == "bool" and sig["parameters"] == params, "Invalid procedure signature")
        names.add(sig["name"])

    def text(s):
        return type(s) is str and "\0" not in s and len(s.encode("utf-8")) <= 4096

    def canonical(outputs):
        return {s.replace("\r\n", "\n") for s in outputs}

    cases = ref["cases"]
    require(type(cases) is list and 1 <= len(cases) <= 12, "Expected 1..12 procedure witnesses")
    seen = {}
    for case in cases:
        fields = {"standardInput", "expectedOutputs", "values", "mode"}
        require(type(case) is dict and fields <= set(case) <= fields | {"initialDestination", "forcedValue"},
                "Invalid operation witness fields")
        mode, inp, outputs = case["mode"], case["standardInput"], case["expectedOutputs"]
        require(text(inp) and type(mode) is str and mode in modes and (inp, mode) not in seen and
                type(outputs) is list and 1 <= len(outputs) <= 4 and all(map(text, outputs)) and
                len(outputs) == len(set(outputs)), "Unexpected or duplicate witness")
        visible = next((canonical(p["outputs"]) for p in public if key(p["standardInput"]) == key(inp)), None)
        result = canonical(outputs)
        require(visible is not None and (result == visible if mode == "ordinary" else
                result.isdisjoint(visible) or mode == "forceLookup" and result == visible),
                "Witness must bind to a public input and its corresponding outcome")
        values = case["values"]
        seed = case.get("initialDestination")
        require(type(values) is list and len(values) <= 32 and (write or len(values) == 1) and
                (not same or len(values) >= 2 and seed is not None) and
                ("initialDestination" not in case or write and type(seed) is int and abs(seed) <= 1000000),
                "Invalid initial destination or call count")
        first = None
        for value in values:
            require(type(value) is str and len(value) <= 40 and
                    re.fullmatch(r"-?(?:[0-9]+(?:\.[0-9]*)?|\.[0-9]+)(?:[eE][+-]?[0-9]+)?", value),
                    "Expected a decimal string")
            n = float(value)
            underflow = n == 0 and re.search("[1-9]", value.lower().split("e")[0])
            require(math.isfinite(n) and not underflow and (write or lo <= n <= hi), "Invalid numeric witness")
            if first is None and lo <= n <= hi:
                fraction, whole = math.modf(n)
                first = int(whole)
                if "round" in steps and abs(fraction) >= .5:
                    first += 1 if n > 0 else -1
        require(mode not in {"forceInteger", "forceLookup", "forceRejected"} or first is not None,
                "Perturbations need an accepted call")
        forced = case.get("forcedValue")
        require(("forcedValue" in case) == (mode == "forceInteger") and
                (mode != "forceInteger" or type(forced) is int and lo <= forced <= hi and forced != first),
                "Expected a different forced integer")
        seen[inp, mode] = values, seed
    require({mode for _, mode in seen} == modes and
            all(seen.get((inp, "ordinary")) == data for (inp, _), data in seen.items()),
            "Incomplete evidence or perturbation without a matching ordinary witness")
