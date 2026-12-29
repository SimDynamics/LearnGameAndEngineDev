"""Check ordered calls, independent result witnesses and compatible lesson revisions."""
from copy import deepcopy
import json
from unittest import TestCase, main
from unittest.mock import Mock

import digit_flow_fixture_source as fixture
import function_flow
import stable_state_layout as state


def flow(doc, page):
    return fixture.entry(doc, page)["referenceChecks"][0]


def witness(spec, mode):
    return next(c for c in spec["cases"] if c["mode"] == mode)


class DigitFlowTests(TestCase):
    @classmethod
    def setUpClass(cls):
        _, cls.before, cls.after = fixture.pair()

    def test_adoption_preserves_cases_probes_and_unspecified_order_experiment(self):
        self.assertEqual(fixture.configure(self.after), self.after)
        source = Mock()
        source.read_bytes.return_value = json.dumps(self.after).encode()
        _, earlier, adopted = fixture.pair(source)
        self.assertEqual((earlier, adopted), (self.before, self.after))
        blocks = state._blocks(self.after)
        self.assertEqual(blocks, state._blocks(self.before))
        self.assertEqual(18, sum(len(blocks[o]["outputCheck"]["cases"]) for o, _ in fixture.OWNERS.values()))
        self.assertEqual(60, sum(len(c["probes"]) for c in self.after["compilerInputChecks"]))
        for old, new in zip(self.before["compilerInputChecks"], self.after["compilerInputChecks"]):
            self.assertEqual(old, {k: v for k, v in new.items() if k != "referenceChecks"})
        experiment = fixture.OWNERS["3"][0]
        self.assertNotIn(experiment, {c["activity"] for c in self.after["compilerInputChecks"]})
        self.assertEqual(["3:12", "3:12\n", "3:21", "3:21\n"],
                         blocks[experiment]["outputCheck"]["cases"][0]["outputs"])
        self.assertEqual(5, len(self.after["compilerProcedureRequirements"]))

    def test_witnesses_distinguish_call_order_from_subtraction_order(self):
        for page, expected in {
            "6": ["9:27", "10:27", "6:27", "9:54", "13:27"],
            "7": ["9:72", "5:72", "11:72", "9:54", "13:72"],
            "8": ["9:27", "10:27", "6:27", "9:54", "13:27"],
            "9": ["10:82", "5:82", "12:82", "10:54", "13:82"],
            "13": ["-5:72", "-1:72", "-3:72", "-5:54", "13:72"],
        }.items():
            spec = flow(self.after, page)
            self.assertEqual(["izquierda", "derecha"] if page == "9" else [], spec["inputNames"])
            modes = ["ordinary", "forceFirst", "forceSecond", "forceMark", "forceResult"]
            self.assertEqual(expected, [witness(spec, mode)["expectedOutputs"][0] for mode in modes])
            outputs = [value for c in spec["cases"] for value in c["expectedOutputs"]]
            self.assertEqual(len(outputs), len(set(outputs)), f"Overlapping observations on page {page}")
        equal = [c for c in flow(self.after, "13")["cases"] if c["standardInput"] == "7 7"]
        self.assertEqual(["0:77", "4:77", "-3:77"], [c["expectedOutputs"][0] for c in equal])

    def test_missing_requirements_or_witnesses_fail_closed(self):
        for change in (
            lambda d: d.pop("compilerProcedureRequirements"),
            lambda d: d.pop("compilerInputChecks"),
            lambda d: fixture.entry(d, "8").pop("referenceChecks"),
            lambda d: fixture.entry(d, "9", "compilerProcedureRequirements")["requires"].remove("appendDigit"),
            lambda d: fixture.entry(d, "13", "compilerProcedureRequirements")["requires"].remove("subtract"),
        ):
            with self.subTest(line=change.__code__.co_firstlineno), self.assertRaises(state.LayoutError):
                doc = deepcopy(self.after)
                change(doc)
                state._validate_compiler_input_checks(doc)
        for page in ("6", "13"):
            for mode in ("ordinary", "forceFirst", "forceSecond", "forceMark", "forceResult"):
                with self.subTest(page=page, mode=mode), self.assertRaises(state.LayoutError):
                    doc = deepcopy(self.after)
                    cases = flow(doc, page)["cases"]
                    cases[:] = [c for c in cases if c["mode"] != mode]
                    state._validate_compiler_input_checks(doc)

    def test_reject_incoherent_declarations_and_observations(self):
        for change in (
            lambda r: r.pop("digitOrder"),
            lambda r: r.pop("inputNames"),
            lambda r: r.update(digitOrder="both"),
            lambda r: r.update(inputNames=["a"]),
            lambda r: r.update(inputNames=["a", "a"]),
            lambda r: r.update(inputNames=["main", "b"]),
            lambda r: r.update(inputNames=["registrar", "b"]),
            lambda r: r.update(placement="prototypeBeforeMain"),
            lambda r: r.update(forms=["trailing", "explicit"]),
            lambda r: r["signatures"][0].update(parameters=["intValue", "intValue"]),
            lambda r: r["signatures"][1].update(returnType="double"),
            lambda r: r.update(minimum=-1),
            lambda r: r.update(maximum=10),
            lambda r: r.update(maxCount=1),
            lambda r: r["operations"].reverse(),
            lambda r: r.update(cases=[c for c in r["cases"] if c["values"] != [7, 7]]),
            lambda r: r["cases"][1].update(values=[2, 7]),
            lambda r: r["cases"].pop(0),
            lambda r: witness(r, "ordinary").update(forcedValue=0),
            lambda r: witness(r, "forceFirst").update(forcedValue=2),
            lambda r: witness(r, "forceSecond").update(forcedValue=7),
            lambda r: witness(r, "forceSecond").update(forcedValue=10),
            lambda r: witness(r, "forceFirst").update(functionIndex=0),
            lambda r: witness(r, "forceMark").update(forcedValue=72),
            lambda r: witness(r, "forceMark").update(forcedValue=True),
            lambda r: witness(r, "forceMark").pop("forcedValue"),
            lambda r: witness(r, "forceResult").update(functionIndex=0),
            lambda r: witness(r, "forceResult").update(forcedValue=1000),
            lambda r: witness(r, "forceResult").update(expectedOutputs=["-5:72"]),
        ):
            with self.subTest(line=change.__code__.co_firstlineno), self.assertRaises(state.LayoutError):
                doc = deepcopy(self.after)
                change(flow(doc, "13"))
                state._validate_compiler_input_checks(doc)
        for name, mutate in (
            ("destinations without input", lambda r: r.update(inputNames=["a", "b"])),
            ("unchanged sum", lambda r: witness(r, "forceResult").update(forcedValue=9)),
            ("unchanged mark", lambda r: witness(r, "forceMark").update(forcedValue=27)),
            ("equal literals only", lambda r: [c.update(values=[2, 2]) for c in r["cases"]]),
        ):
            with self.subTest(name=name), self.assertRaises(state.LayoutError):
                doc = deepcopy(self.after)
                mutate(flow(doc, "6"))
                state._validate_compiler_input_checks(doc)

    def test_reusable_names_digits_and_order(self):
        doc = {}
        public = [dict(standardInput="0\t8", outputs=["8:80"]), dict(standardInput="1 1", outputs=["2:11"])]
        functions = [("anotar", "appendDigit", "explicit"), ("combinar", "add", "explicit")]
        cases = fixture.digit_cases(public, "rightFirst", "add")
        with self.assertRaises(ValueError):
            function_flow.attach(doc, "other", functions, cases, minimum=0, maximum=8)
        function_flow.attach(doc, "other", functions, cases, minimum=0, maximum=8, digit_order="rightFirst")
        spec = doc["compilerInputChecks"][0]["referenceChecks"][0]
        function_flow.validate(spec, public, str, str.isidentifier, state.require)
        self.assertEqual(["referenceChecks", "appendDigit", "add"],
                         doc["compilerProcedureRequirements"][0]["requires"])
        for invalid in ("", "08", "0\u00a08", "+0 8", "00 8", "0 8 1", "8 0"):
            with self.subTest(invalid=invalid), self.assertRaises(state.LayoutError):
                altered = deepcopy(spec)
                for case in altered["cases"]:
                    if case["standardInput"] == "0\t8":
                        case["standardInput"] = invalid
                function_flow.validate(altered, [dict(public[0], standardInput=invalid), public[1]],
                                       str, str.isidentifier, state.require)

    def test_revision_is_explicit_and_limited_to_one_activity(self):
        edited = fixture.edited_fixture(self.after)
        revised = fixture.revised_fixture(edited)
        self.assertEqual(self.after["compilerInputChecks"], edited["compilerInputChecks"])
        changed = [page for page in ("6", "7", "8", "9", "13") if flow(edited, page) != flow(revised, page)]
        self.assertEqual(["6"], changed)
        with self.assertRaises(ValueError):
            fixture.author_page(deepcopy(self.after), "6", forced_result=14)
        flow(revised, "6")["revision"] = 1
        with self.assertRaises(state.LayoutError):
            state._preserve_input_checks(edited, revised)


if __name__ == "__main__":
    main()
