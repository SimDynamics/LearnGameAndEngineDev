"""Author return syntax, independently compiled functions and result dependencies."""
from copy import deepcopy
import re


SCALARS = ("mean", "maximum")
PIPELINE = ("validateRange", "filterGreater", "sum")
DIGIT_FLOWS = (("appendDigit", "add"), ("appendDigit", "subtract"))
LEVEL_PIPELINE = ("validateLevels", "clampLevel", "adjustLevels", "countCeiling")
LEVEL_FLOWS = (("validateLevels",), ("clampLevel",), ("clampLevel", "adjustLevels"), LEVEL_PIPELINE)
LEVEL_PARAMETERS = dict(validateLevels="constIntVectorRef", clampLevel="intValue",
                        adjustLevels="intVectorRef", countCeiling="constIntVectorRef")
RETURNS = dict(mean="double", maximum="int", validateRange="bool", filterGreater="intVector", sum="int",
               appendDigit="int", add="int", subtract="int",
               validateLevels="bool", clampLevel="int", adjustLevels="void", countCeiling="int")


def signature(name, role):
    if role in LEVEL_PARAMETERS:
        return dict(name=name, parameters=[LEVEL_PARAMETERS[role]], returnType=RETURNS[role])
    if role == "appendDigit":
        parameters = ["intRef"]
    elif role in (*SCALARS, "add", "subtract"):
        parameters = ["intValue"]
    else:
        parameters = ["constIntVectorRef"]
    if role != "sum":
        parameters.append("intValue")
    return dict(name=name, parameters=parameters, returnType=RETURNS[role])


def attach(document, owner, functions, cases, *, minimum, maximum, max_count=0,
           placement="beforeMain", revision=1, digit_order=None, input_names=(),
           floor=None, ceiling=None, preserve=None):
    """Append a contract, or explicitly revise one with the same roles."""
    names, roles, forms = zip(*functions)
    spec = dict(kind="functionFlow", placement=placement, forms=list(forms), operations=list(roles),
                signatures=[signature(name, role) for name, role in zip(names, roles)],
                minimum=minimum, maximum=maximum, maxCount=max_count, revision=revision, cases=deepcopy(cases))
    if roles in DIGIT_FLOWS:
        if digit_order not in ("leftFirst", "rightFirst"):
            raise ValueError("A digit flow requires an explicit registration order")
        spec.update(digitOrder=digit_order, inputNames=list(input_names))
    elif digit_order is not None or input_names:
        raise ValueError("Only a digit flow can bind a registration order or input names")
    if roles in LEVEL_FLOWS:
        if floor is None or ceiling is None or preserve is None:
            raise ValueError("A level flow requires both bounds and an explicit preservation policy")
        spec.update(floor=floor, ceiling=ceiling, preserve=preserve)
    elif any(value is not None for value in (floor, ceiling, preserve)):
        raise ValueError("Only a level flow can bind bounds and a preservation policy")
    checks = document.setdefault("compilerInputChecks", [])
    check = next((c for c in checks if c["activity"] == owner), None)
    if check is None:
        check = dict(activity=owner, probes=[])
        checks.append(check)
    refs = check.setdefault("referenceChecks", [])
    index = next((i for i, r in enumerate(refs) if r["kind"] == "functionFlow" and
                  r["operations"] == spec["operations"]), None)
    if index is None:
        if len(refs) >= 4 or revision != 1:
            raise ValueError("A new flow requires space and revision 1")
        refs.append(spec)
    elif refs[index] != spec:
        if revision != refs[index]["revision"] + 1:
            raise ValueError("Changing a function flow requires the next revision")
        refs[index] = spec
    requirements = document.setdefault("compilerProcedureRequirements", [])
    declaration = next((c for c in requirements if c["activity"] == owner), None)
    if declaration is None:
        declaration = dict(activity=owner, requires=[])
        requirements.append(declaration)
    for key in ("referenceChecks", *roles):
        if key not in declaration["requires"]:
            declaration["requires"].append(key)


def preserves(previous, updated):
    """Keep every old slot. Only an explicit new revision may change its criteria."""
    if type(updated) is not list or len(updated) < len(previous):
        return False
    for old, new in zip(previous, updated):
        if old == new:
            continue
        if (type(new) is dict and old.get("kind") == new.get("kind") == "procedure" and
                old["id"] == new.get("id") and new.get("revision") == old["revision"] + 1):
            continue
        if not (type(new) is dict and old.get("kind") == new.get("kind") == "functionFlow" and
                old["operations"] == new.get("operations") and new.get("revision") == old["revision"] + 1):
            return False
    return True


def _digit_witness_fields(spec, case, require):
    """Keep original operand order independent of the order of the two side effects."""
    inp, values = case["standardInput"], case["values"]
    reads = bool(spec["cases"][0]["standardInput"])
    require(bool(inp) == reads and (not spec["inputNames"] or reads), "Inconsistent source of the two digits")
    if reads:
        match = re.fullmatch(r"\s*([0-9])\s+([0-9])\s*", inp, re.ASCII)
        require(match and values == list(map(int, match.groups())), "Digits must match stdin in input order")
    mode = case["mode"]
    if mode == "ordinary":
        return set()
    forced = case.get("forcedValue")
    require(type(forced) is int and 0 <= forced <= 999, "Expected a bounded replacement")
    if mode == "forceResult":
        actual = sum(values) if spec["operations"][1] == "add" else values[0] - values[1]
        require(forced != actual, "Arithmetic result must change")
        return {"forcedValue", "functionIndex"}
    if mode == "forceMark":
        first, second = values if spec["digitOrder"] == "leftFirst" else reversed(values)
        require(forced != 10 * first + second, "Final mark must change")
    else:
        require(forced <= 9 and forced not in values, "Change the return to a third digit")
    return {"forcedValue"}


def _level_witness_fields(spec, case, require):
    """Tie the original values to the input and perturb exactly one observed result."""
    mode, values, inp = case["mode"], case["values"], case["standardInput"]
    scalar = spec["operations"] == ["clampLevel"]
    require(not scalar or len(values) == 1, "Expected a single level")
    require(bool(inp) == bool(spec["cases"][0]["standardInput"]), "Mixed fixed and read levels")
    if inp:
        expected = values if scalar else [len(values), *values]
        tokens = re.findall(r"\S+", inp, re.ASCII)
        require(len(tokens) == len(expected) and all(re.fullmatch(r"[+-]?[0-9]+", token) and
                int(token) == value for token, value in zip(tokens, expected)),
                "Levels must match the original input in order")
    valid = len(values) <= spec["maxCount"] and all(spec["minimum"] <= v <= spec["maximum"] for v in values)
    require(valid or mode == "ordinary" and "validateLevels" in spec["operations"],
            "Invalid levels need an ordinary validation case")
    if mode == "ordinary":
        return set(), valid
    require(values, "Perturb only nonempty inputs")
    if mode == "forceRejected":
        return set(), valid
    low, high = spec["floor"], spec["ceiling"]
    first = max(low, min(high, values[0]))
    forced = case.get("forcedValue")
    if mode == "forceElement":
        require(type(forced) is int and low <= forced <= high and forced != first,
                "Change the first adjusted level within the allowed bounds")
        return {"forcedValue"}, valid
    actual = first if scalar else sum(value >= high for value in values)
    require(type(forced) is int and -100 <= forced <= 100 and forced != actual, "Result must change")
    return {"forcedValue", "functionIndex"}, valid


def validate(spec, public, key, valid_function, require, *, probes=()):
    def integer(n, minimum=-1000000, maximum=1000000):
        return type(n) is int and minimum <= n <= maximum

    def text(s):
        return type(s) is str and "\0" not in s and len(s.encode("utf-8")) <= 4096

    def canonical(outputs):
        return {s.replace("\r\n", "\n") for s in outputs}

    fields = {"kind", "signatures", "forms", "placement", "operations", "minimum",
              "maximum", "maxCount", "revision", "cases"}
    roles = spec.get("operations")
    require(type(roles) is list and all(type(role) is str for role in roles), "Invalid function roles")
    digits = tuple(roles) in DIGIT_FLOWS
    levels = tuple(roles) in LEVEL_FLOWS
    if digits:
        fields.update(("digitOrder", "inputNames"))
    if levels:
        fields.update(("floor", "ceiling", "preserve"))
    require(set(spec) == fields, "Unexpected function flow fields")
    forms = spec["forms"]
    vectors = tuple(roles) == PIPELINE
    lo, hi, count = spec["minimum"], spec["maximum"], spec["maxCount"]
    require(integer(lo, 0 if vectors else -10000, 9999) and integer(hi, lo + 1, 10000) and
            (integer(count, 1, 32) if vectors or levels else integer(count, 0, 0)) and integer(spec["revision"], 1),
            "Invalid function domain or revision")
    require(vectors or digits or levels or (1 <= len(roles) <= 2 and len(set(roles)) == len(roles)
                                  and set(roles) <= set(SCALARS)),
            "Unknown or unordered function roles")
    if levels:
        require(-100 <= lo < hi <= 100 and integer(spec["floor"], lo, hi - 1) and
                integer(spec["ceiling"], spec["floor"] + 1, hi), "Invalid output bounds for levels")
        policy = spec["preserve"]
        require(policy in ("none", "program") or policy == "definitions" and "validateLevels" in roles or
                policy == "rangeBinding" and roles == ["clampLevel", "adjustLevels"], "Invalid preservation policy")
        require(spec["placement"] == "beforeMain" or spec["placement"] == "byRole" and
                tuple(roles) == LEVEL_PIPELINE and policy == "none", "Invalid level function placement")
    require((levels or spec["placement"] in ("beforeMain", "prototypeBeforeMain")) and
            type(forms) is list and type(spec["signatures"]) is list and
            len(roles) == len(forms) == len(spec["signatures"]), "Incomplete declarations")
    for role, form, fn in zip(roles, forms, spec["signatures"]):
        if levels:
            require(form == "explicit" and (spec["placement"] != "byRole" or
                    type(fn) is dict and fn.get("name") == role), "Invalid level signature binding")
        elif digits:
            require(form == "explicit" and spec["placement"] == "beforeMain",
                    "Digit functions need explicit return types and definitions before main")
        else:
            require(form == "trailing" or form == "deduced" and spec["placement"] == "beforeMain",
                    "A deduced return needs its definition before main")
        require(type(fn) is dict and valid_function(fn.get("name")) and fn == signature(fn["name"], role),
                "Invalid function signature or effective return type")

    cases = spec["cases"]
    require(type(cases) is list and 1 <= len(cases) <= 12, "Expected 1..12 flow witnesses")
    required = {("forceResult", i) for i, role in enumerate(roles) if role in (*SCALARS, "sum")}
    if vectors:
        required.update((mode, 0) for mode in ("forceRejected", "forceSelection", "forceOriginalSize"))
    if levels:
        accepted = set()
        if "validateLevels" in roles:
            required.add(("forceRejected", 0))
        if "adjustLevels" in roles:
            required.add(("forceElement", 0))
        if roles == ["clampLevel"] or "countCeiling" in roles:
            required.add(("forceResult", len(roles) - 1))
    if digits:
        names = spec["inputNames"]
        require(0 <= lo < hi <= 9 and spec["digitOrder"] in ("leftFirst", "rightFirst"),
                "Expected a decimal digit domain and a registration order")
        require(type(names) is list and len(names) in (0, 2) and all(map(valid_function, names)) and
                len(set(names) | {fn["name"] for fn in spec["signatures"]}) == len(names) + 2,
                "Bind either no input names or two distinct names separate from both functions")
        required = {("forceFirst", 0), ("forceSecond", 0), ("forceMark", 0), ("forceResult", 1)}
    seen = {}
    for case in cases:
        fields = {"mode", "values", "standardInput", "expectedOutputs"}
        if vectors:
            fields.add("limit")
        require(type(case) is dict and fields <= set(case) and type(case["mode"]) is str, "Incomplete flow case")
        mode, i = case["mode"], case.get("functionIndex", 0)
        inp, values, outputs = case["standardInput"], case["values"], case["expectedOutputs"]
        require(integer(i, 0, len(roles)-1) and text(inp) and (inp, mode, i) not in seen and
                (mode == "ordinary" or (mode, i) in required), "Duplicate or unexpected function witness")
        require(type(values) is list and len(values) <= 33 and all(integer(n) for n in values)
                and (integer(case["limit"]) if vectors else levels or len(values) == 2), "Invalid arguments")
        require(type(outputs) is list and 1 <= len(outputs) <= 4 and all(map(text, outputs))
                and len(set(outputs)) == len(outputs), "Invalid witness outputs")
        visible = next((canonical(p["outputs"]) for p in public if key(p["standardInput"]) == key(inp)), None)
        if visible is None and mode == "ordinary":
            visible = next((canonical(p["outputs"]) for p in probes if key(p["standardInput"]) == key(inp)), None)
        require(visible is not None and (visible == canonical(outputs) if mode == "ordinary"
                else visible.isdisjoint(canonical(outputs))), "Flow witness does not match its authored case")
        if vectors:
            valid = len(values) <= count and lo <= case["limit"] <= hi and all(lo <= v <= hi for v in values)
            selected = [v for v in values if v > case["limit"]]
            require(valid or mode == "ordinary", "Perturb only accepted data")
        elif not levels:
            require(all(lo <= v <= hi for v in values), "Arguments outside the scalar domain")
        if levels:
            extra, valid = _level_witness_fields(spec, case, require)
            fields.update(extra)
            if mode == "ordinary":
                accepted.add(valid)
        elif digits:
            fields.update(_digit_witness_fields(spec, case, require))
        elif mode == "forceResult":
            fields.update(("functionIndex", "forcedValue"))
            actual = sum(selected) if vectors else sum(values)/2 if roles[i] == "mean" else max(values)
            require(integer(case.get("forcedValue")) and case["forcedValue"] != actual, "Result must change")
        elif mode == "forceSelection":
            fields.add("selection")
            replacement = case.get("selection")
            require(type(replacement) is list and 1 <= len(replacement) <= 32 and
                    len(replacement) != len(selected) and all(integer(v, 0, 10000) for v in replacement),
                    "Selection must change the selected count")
        elif mode == "forceOriginalSize":
            fields.add("forcedValue")
            require(integer(case.get("forcedValue"), 0, 1000) and case["forcedValue"] != len(values),
                    "Original count must change")
        require(set(case) == fields, "Wrong fields for the selected observation")
        seen[inp, mode, i] = values, case.get("limit")
    if levels and roles == ["validateLevels"] and accepted == {True, False}:
        required.remove(("forceRejected", 0))
    require(required <= {(mode, i) for _, mode, i in seen} and
            all(seen.get((inp, "ordinary", 0)) == data for (inp, _, _), data in seen.items()),
            "Each function needs a matching ordinary case and a change of its result")
    if digits:
        ordinary = [c["values"] for c in cases if c["mode"] == "ordinary"]
        require(any(a != b for a, b in ordinary) and
                (not cases[0]["standardInput"] or any(a == b for a, b in ordinary)),
                "Exercise distinct digits and, when reading, equal digits")
