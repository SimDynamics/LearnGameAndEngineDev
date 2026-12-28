"""Author return syntax, independently compiled functions and result dependencies."""
from copy import deepcopy


SCALARS = ("mean", "maximum")
PIPELINE = ("validateRange", "filterGreater", "sum")
RETURNS = dict(mean="double", maximum="int", validateRange="bool", filterGreater="intVector", sum="int")


def signature(name, role):
    parameters = ["intValue"] if role in SCALARS else ["constIntVectorRef"]
    if role != "sum":
        parameters.append("intValue")
    return dict(name=name, parameters=parameters, returnType=RETURNS[role])


def attach(document, owner, functions, cases, *, minimum, maximum, max_count=0,
           placement="beforeMain", revision=1):
    """Append a contract, or explicitly revise one with the same roles."""
    names, roles, forms = zip(*functions)
    spec = dict(kind="functionFlow", placement=placement, forms=list(forms), operations=list(roles),
                signatures=[signature(name, role) for name, role in zip(names, roles)],
                minimum=minimum, maximum=maximum, maxCount=max_count, revision=revision, cases=deepcopy(cases))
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
        if not (type(new) is dict and old.get("kind") == new.get("kind") == "functionFlow" and
                old["operations"] == new.get("operations") and new.get("revision") == old["revision"] + 1):
            return False
    return True


def validate(spec, public, key, valid_function, require, *, probes=()):
    def integer(n, minimum=-1000000, maximum=1000000):
        return type(n) is int and minimum <= n <= maximum

    def text(s):
        return type(s) is str and "\0" not in s and len(s.encode("utf-8")) <= 4096

    def canonical(outputs):
        return {s.replace("\r\n", "\n") for s in outputs}

    require(set(spec) == {"kind", "signatures", "forms", "placement", "operations", "minimum",
                          "maximum", "maxCount", "revision", "cases"}, "Unexpected function flow fields")
    roles, forms = spec["operations"], spec["forms"]
    vectors = tuple(roles) == PIPELINE
    lo, hi, count = spec["minimum"], spec["maximum"], spec["maxCount"]
    require(integer(lo, 0 if vectors else -10000, 9999) and integer(hi, lo + 1, 10000) and
            integer(count, 1 if vectors else 0, 32 if vectors else 0) and integer(spec["revision"], 1),
            "Invalid function domain or revision")
    require(vectors or (1 <= len(roles) <= 2 and len(set(roles)) == len(roles) and set(roles) <= set(SCALARS)),
            "Unknown or unordered function roles")
    require(spec["placement"] in ("beforeMain", "prototypeBeforeMain") and
            type(forms) is list and type(spec["signatures"]) is list and
            len(roles) == len(forms) == len(spec["signatures"]), "Incomplete declarations")
    for role, form, fn in zip(roles, forms, spec["signatures"]):
        require(form == "trailing" or form == "deduced" and spec["placement"] == "beforeMain",
                "A deduced return needs its definition before main")
        require(type(fn) is dict and valid_function(fn.get("name")) and fn == signature(fn["name"], role),
                "Invalid function signature or effective return type")

    cases = spec["cases"]
    require(type(cases) is list and 1 <= len(cases) <= 12, "Expected 1..12 flow witnesses")
    required = {("forceResult", i) for i, role in enumerate(roles) if role in (*SCALARS, "sum")}
    if vectors:
        required.update((mode, 0) for mode in ("forceRejected", "forceSelection", "forceOriginalSize"))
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
                and (integer(case["limit"]) if vectors else len(values) == 2), "Invalid arguments")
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
        else:
            require(all(lo <= v <= hi for v in values), "Arguments outside the scalar domain")
        if mode == "forceResult":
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
    require(required <= {(mode, i) for _, mode, i in seen} and
            all(seen.get((inp, "ordinary", 0)) == data for (inp, _, _), data in seen.items()),
            "Each function needs a matching ordinary case and a change of its result")
