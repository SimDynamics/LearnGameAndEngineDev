"""Validate procedure requirements independently from the compiled student code."""
from copy import deepcopy
import unittest

import operation_sequence
import operation_sequence_fixture_source as fixture
import stable_state_layout as state


class RequiredProcedureTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        _, cls.before, cls.current = fixture.pair()

    def test_omissions_and_invalid_roles(self):
        owner = fixture.OWNERS[11][0]
        for change in (
            lambda d, c, r: d.pop("compilerProcedureRequirements"),
            lambda d, c, r: d.pop("compilerInputChecks"),
            lambda d, c, r: d["compilerProcedureRequirements"].pop(),
            lambda d, c, r: d["compilerProcedureRequirements"][0].update(activity="wrong_owner"),
            lambda d, c, r: d["compilerProcedureRequirements"][0]["requires"].append("toInt"),
            lambda d, c, r: c.pop("referenceChecks"),
            lambda d, c, r: r["operations"].remove("round"),
            lambda d, c, r: r["operations"].reverse(),
            lambda d, c, r: r["operations"].append("unknown"),
            lambda d, c, r: r["signatures"][0].update(parameters=["doubleValue", "intValue"]),
            lambda d, c, r: r["signatures"][1].update(name=r["signatures"][0]["name"]),
            lambda d, c, r: r.update(minimum=r["maximum"]),
            lambda d, c, r: r["cases"][0].update(values=["nan"]),
            lambda d, c, r: r["cases"][0].update(standardInput="unpublished"),
            lambda d, c, r: r["cases"][0].update(expectedOutputs=["incorrect"]),
            lambda d, c, r: r["cases"][0].update(forcedValue=1),
            lambda d, c, r: r["cases"][1].update(initialDestination=99),
            lambda d, c, r: r["cases"][1].update(forcedValue=0),
            lambda d, c, r: r["cases"].append(r["cases"][0]),
        ):
            with self.subTest(line=change.__code__.co_firstlineno):
                doc = deepcopy(self.current)
                check = next(c for c in doc["compilerInputChecks"] if c["activity"] == owner)
                change(doc, check, check["referenceChecks"][0])
                with self.assertRaises(state.LayoutError):
                    state._validate_compiler_input_checks(doc)

    def test_each_observation_is_required(self):
        for mode in ("ordinary", "forceInteger", "forceRejected", "forceLookup", "forceComparisonFalse"):
            with self.subTest(mode=mode):
                doc = deepcopy(self.current)
                check = next(c for c in doc["compilerInputChecks"] if c["activity"] == fixture.OWNERS[11][0])
                ref = check["referenceChecks"][0]
                ref["cases"] = [c for c in ref["cases"] if c["mode"] != mode]
                with self.assertRaises(state.LayoutError):
                    state._validate_compiler_input_checks(doc)

    def test_no_downgrade_across_revisions(self):
        self.assertEqual(fixture.configure(self.current), self.current)
        for field in ("compilerProcedureRequirements", "compilerInputChecks"):
            with self.subTest(field=field):
                draft = deepcopy(self.current)
                draft[field] = deepcopy(self.before.get(field, []))
                with self.assertRaises(state.LayoutError):
                    state._preserve_input_checks(self.current, draft)
        draft = deepcopy(self.current)
        draft["compilerProcedureRequirements"][0]["requires"].remove("round")
        check = next(c for c in draft["compilerInputChecks"] if c["activity"] == fixture.OWNERS[3][0])
        check["referenceChecks"][0]["operations"].remove("round")
        with self.assertRaises(state.LayoutError):
            fixture.revise(self.current, draft)

    def test_configurable_roles_and_bounds(self):
        doc = deepcopy(self.before)
        owner = fixture.OWNERS[7][0]
        cases = fixture.cases_for(7, state._blocks(doc)[owner])
        steps = ["finite", "closedInterval", "round", "toInt", "writeOnSuccess"]
        for _ in range(2):
            operation_sequence.attach(doc, owner, steps, cases, minimum=-120, maximum=100, writer="otraFuncion")
        self.assertEqual(len(doc["compilerProcedureRequirements"]), 1)
        state._validate_compiler_input_checks(doc)
        with self.assertRaises(ValueError):
            operation_sequence.attach(doc, owner, steps, cases, minimum=-120, maximum=100, writer="cambiar")


if __name__ == "__main__":
    unittest.main()
