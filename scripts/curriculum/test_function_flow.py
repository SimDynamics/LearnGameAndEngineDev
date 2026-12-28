"""Contract and publication tests for independently observable return values."""
from copy import deepcopy
import json
from unittest import TestCase, main
from unittest.mock import Mock

import function_flow
import function_flow_fixture_source as fixture
import operation_sequence
import stable_state_layout as state


def flow(doc, page="13"):
    return fixture.entry(doc, page)["referenceChecks"][0]


class FunctionFlowTests(TestCase):
    @classmethod
    def setUpClass(cls):
        _, cls.before, cls.after = fixture.pair()

    def test_adoption_preserves_public_cases_and_private_prefix(self):
        self.assertEqual(fixture.configure(self.after), self.after)
        source = Mock()
        source.read_bytes.return_value = json.dumps(self.after).encode()
        _, earlier, adopted = fixture.pair(source)
        self.assertEqual(earlier, self.before)
        self.assertEqual(adopted, self.after)
        first, last = map(state._blocks, (self.before, self.after))
        self.assertEqual(41, sum(len(first[o]["outputCheck"]["cases"]) for o, _ in fixture.OWNERS.values()))
        for owner, _ in fixture.OWNERS.values():
            self.assertEqual(first[owner]["outputCheck"], last[owner]["outputCheck"])
        checks = self.after["compilerInputChecks"]
        self.assertEqual(80, sum(len(c["probes"]) for c in checks))
        self.assertNotIn(fixture.OWNERS["8"][0], {c["activity"] for c in checks})
        for old, new in zip(self.before["compilerInputChecks"], checks):
            self.assertEqual(old["activity"], new["activity"])
            self.assertEqual(old["probes"], new["probes"][:len(old["probes"])])

    def test_composed_checks_are_required(self):
        for change in (
            lambda d: d.pop("compilerProcedureRequirements"),
            lambda d: d.pop("compilerInputChecks"),
            lambda d: fixture.entry(d, "6")["referenceChecks"].pop(),
            lambda d: fixture.entry(d, "7").pop("referenceChecks"),
            lambda d: fixture.entry(d, "6", "compilerProcedureRequirements")["requires"].remove("mean"),
            lambda d: fixture.entry(d, "6")["referenceChecks"][1]["signatures"][0].update(name="media"),
            lambda d: fixture.entry(d, "13")["referenceChecks"].append({"kind": "readUsage"}),
            lambda d: fixture.entry(d, "13")["referenceChecks"].extend([flow(d)] * 4),
            lambda d: flow(d, "7")["forms"].pop(),
            lambda d: flow(d, "7").update(placement="prototypeBeforeMain"),
            lambda d: flow(d, "7")["signatures"][0].update(returnType="int"),
            lambda d: flow(d, "7")["cases"][1].update(functionIndex=True),
            lambda d: flow(d, "7")["cases"][1].update(values=[3, 4]),
        ):
            with self.subTest(line=change.__code__.co_firstlineno), self.assertRaises(state.LayoutError):
                doc = deepcopy(self.after)
                change(doc)
                state._validate_compiler_input_checks(doc)

    def test_all_dependencies_need_an_ordinary_and_a_changed_result(self):
        def observation(case):
            return case["mode"], case.get("functionIndex")

        for page in ("6", "7", "13"):
            for key in {observation(case) for case in flow(self.after, page)["cases"]}:
                with self.subTest(page=page, observation=key), self.assertRaises(state.LayoutError):
                    doc = deepcopy(self.after)
                    cases = flow(doc, page)["cases"]
                    cases[:] = [case for case in cases if observation(case) != key]
                    state._validate_compiler_input_checks(doc)

    def test_extend_a_conversion_without_changing_its_contract(self):
        doc = deepcopy(self.before)
        owner = fixture.OWNERS["6"][0]
        base = flow(self.after, "6")["cases"][0]
        ordinary = dict(base, values=["9.0"])
        cases = [ordinary, dict(ordinary, mode="forceInteger", forcedValue=3,
                                expectedOutputs=fixture.outputs("Media:6.5;Mayor:3"))]
        operation_sequence.attach(doc, owner, ["toInt"], cases, minimum=-10, maximum=10)
        earlier = deepcopy(doc)
        for _ in range(2):
            operation_sequence.attach(doc, owner, ["toInt"], cases, minimum=-10, maximum=10)
            function_flow.attach(doc, owner, [("media", "mean", "trailing")],
                                 flow(self.after, "6")["cases"], minimum=-10, maximum=10)
        self.assertEqual([c["kind"] for c in fixture.entry(doc, "6")["referenceChecks"]],
                         ["operationSequence", "functionFlow"])
        state._validate_compiler_input_checks(doc)
        state._preserve_input_checks(earlier, doc)
        with self.assertRaises(ValueError):
            operation_sequence.attach(doc, owner, ["toInt"], cases, minimum=-12, maximum=10)

    def test_reject_invalid_pipeline(self):
        for change in (
            lambda r: r.update(unknown=True),
            lambda r: r.update(maxCount=33),
            lambda r: r.update(revision=0),
            lambda r: r.update(minimum=-1),
            lambda r: r.update(maximum=r["minimum"]),
            lambda r: r["forms"].__setitem__(0, "deduced"),
            lambda r: r["operations"].reverse(),
            lambda r: r["operations"].append("unknown"),
            lambda r: r["signatures"][0].update(parameters=["intVector", "intValue"]),
            lambda r: r["signatures"][1].update(name="main"),
            lambda r: r["cases"].append(r["cases"][0]),
            lambda r: r["cases"][0].update(standardInput="unpublished"),
            lambda r: r["cases"][0].update(expectedOutputs=["wrong"]),
            lambda r: r["cases"][0].update(values=[True]),
            lambda r: r["cases"][-1].update(forcedValue=4),
            lambda r: r["cases"][-2].update(forcedValue=14),
            lambda r: r["cases"][-3].update(selection=[7, 7]),
            lambda r: r["cases"][-4].update(limit=21),
        ):
            with self.subTest(line=change.__code__.co_firstlineno), self.assertRaises(state.LayoutError):
                doc = deepcopy(self.after)
                change(flow(doc))
                state._validate_compiler_input_checks(doc)

    def test_private_ordinary_is_bound_to_an_authored_probe(self):
        for page in ("13", "14"):
            doc = deepcopy(self.after)
            cases = {c["standardInput"]: c for c in flow(doc, page)["cases"] if c["mode"] == "ordinary"}
            self.assertEqual([], cases["0 4"]["values"])
            self.assertEqual([], cases["0 21"]["values"])
            self.assertNotEqual(cases["0 4"]["expectedOutputs"], cases["0 21"]["expectedOutputs"])
            cases["0 21"]["expectedOutputs"] = cases["0 4"]["expectedOutputs"]
            with self.assertRaises(state.LayoutError):
                state._validate_compiler_input_checks(doc)

    def test_extension_and_revisions(self):
        revised = fixture.revised_fixture(self.after)
        state._preserve_input_checks(self.after, revised)
        for change in (
            lambda d: flow(d, "6").update(revision=1),
            lambda d: flow(d, "6").update(revision=3),
            lambda d: flow(d, "6").update(operations=["maximum"]),
            lambda d: fixture.entry(d, "6")["referenceChecks"].reverse(),
            lambda d: fixture.entry(d, "7")["probes"].pop(),
            lambda d: fixture.entry(d, "13", "compilerProcedureRequirements")["requires"].pop(),
        ):
            with self.subTest(line=change.__code__.co_firstlineno), self.assertRaises(state.LayoutError):
                doc = deepcopy(revised)
                change(doc)
                state._preserve_input_checks(self.after, doc)
        partial = deepcopy(self.after)
        fixture.entry(partial, "6")["referenceChecks"].pop()
        fixture.entry(partial, "6", "compilerProcedureRequirements")["requires"].pop()
        state._validate_compiler_input_checks(partial)
        state._preserve_input_checks(partial, self.after)
        with self.assertRaises(state.LayoutError):
            state._preserve_input_checks(self.after, partial)
        with self.assertRaises(ValueError):
            function_flow.attach(partial, fixture.OWNERS["6"][0], [("promedio", "mean", "trailing")],
                                 flow(partial, "6")["cases"], minimum=-10, maximum=10)


if __name__ == "__main__":
    main()
