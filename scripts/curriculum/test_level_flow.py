"""Exercise reusable level contracts, witness checks and compatible adoption."""
from copy import deepcopy
import json
from unittest import TestCase, main
from unittest.mock import Mock

import function_flow
import level_flow_fixture_source as fixture
import stable_state_layout as state


def flow(document, page):
    return fixture.entry(document, page)["referenceChecks"][0]


def witness(spec, mode):
    return next(case for case in spec["cases"] if case["mode"] == mode)


class LevelFlowTests(TestCase):
    @classmethod
    def setUpClass(cls):
        _, cls.before, cls.after = fixture.pair()

    def test_adoption_retains_editors_probes_and_free_inputs(self):
        self.assertEqual(fixture.configure(self.after), self.after)
        source = Mock()
        source.read_bytes.return_value = json.dumps(self.after).encode()
        _, earlier, adopted = fixture.pair(source)
        self.assertEqual((earlier, adopted), (self.before, self.after))
        blocks = state._blocks(self.after)
        self.assertEqual(blocks, state._blocks(self.before))
        self.assertEqual(self.before["referenceAfter"], self.after["referenceAfter"])
        self.assertEqual(39, sum(len(blocks[o]["outputCheck"]["cases"]) for o, _ in fixture.OWNERS.values()))
        self.assertEqual(99, sum(len(c["probes"]) for c in self.after["compilerInputChecks"]))
        self.assertEqual(["4", "5", "11", "14", "15"],
                         [p for p, (o, _) in fixture.OWNERS.items() if "initialStandardInput" in blocks[o]])
        for old, new in zip(self.before["compilerInputChecks"], self.after["compilerInputChecks"]):
            self.assertEqual(old, {k: v for k, v in new.items() if k != "referenceChecks"})
        self.assertEqual(7, len(self.after["compilerProcedureRequirements"]))
        for page, (owner, _) in fixture.OWNERS.items():
            spec = flow(self.after, page)
            self.assertEqual(blocks[owner].get("initialStandardInput", ""), witness(spec, "ordinary")["standardInput"])
            self.assertEqual(["referenceChecks", *spec["operations"]],
                             fixture.entry(self.after, page, "compilerProcedureRequirements")["requires"])
            self.assertEqual("byRole" if page in ("10", "15") else "beforeMain", spec["placement"])
            self.assertEqual(4 if page in ("14", "15") else 6, spec["ceiling"])
            self.assertEqual(1, fixture.reference_source(blocks, page).count("int main()"))

    def test_independent_changes_and_boundary_samples(self):
        self.assertEqual("7:2", witness(flow(self.after, "5"), "forceResult")["expectedOutputs"][0])
        self.assertEqual("Niveles: 1 1 0 6", witness(flow(self.after, "7"), "forceElement")["expectedOutputs"][0])
        for page, adjusted, changed, total in (
            ("10", "0 2 6", "1 2 6", 1),
            ("11", "0 0 6 6", "1 0 6 6", 2),
            ("14", "4", "1", 0),
            ("15", "0 0 4 4", "1 0 4 4", 2),
        ):
            spec = flow(self.after, page)
            self.assertEqual("Lecturas invalidas", witness(spec, "forceRejected")["expectedOutputs"][0])
            self.assertEqual(f"Niveles: {changed}\nAl limite: {total}",
                             witness(spec, "forceElement")["expectedOutputs"][0])
            count = witness(spec, "forceResult")
            self.assertEqual(f"Niveles: {adjusted}\nAl limite: {count['forcedValue']}", count["expectedOutputs"][0])
            if page != "10":
                examples = [c["values"] for c in spec["cases"] if c["mode"] == "ordinary"]
                self.assertTrue({0, 1, 8, 9} <= {len(v) for v in examples})
                self.assertTrue(any(len(v) > 1 and abs(v[-1]) == 11 for v in examples))

    def test_missing_requirements_or_witnesses_fail_closed(self):
        for change in (
            lambda d: d.pop("compilerProcedureRequirements"),
            lambda d: d.pop("compilerInputChecks"),
            lambda d: fixture.entry(d, "4").pop("referenceChecks"),
            lambda d: fixture.entry(d, "7", "compilerProcedureRequirements")["requires"].remove("adjustLevels"),
            lambda d: fixture.entry(d, "15", "compilerProcedureRequirements")["requires"].remove("countCeiling"),
        ):
            with self.subTest(line=change.__code__.co_firstlineno), self.assertRaises(state.LayoutError):
                doc = deepcopy(self.after)
                change(doc)
                state._validate_compiler_input_checks(doc)
        for page in fixture.OWNERS:
            for mode in {case["mode"] for case in flow(self.after, page)["cases"]}:
                with self.subTest(page=page, mode=mode), self.assertRaises(state.LayoutError):
                    doc = deepcopy(self.after)
                    cases = flow(doc, page)["cases"]
                    cases[:] = [c for c in cases if c["mode"] != mode]
                    state._validate_compiler_input_checks(doc)

    def test_malformed_bindings_and_witnesses(self):
        for page, change in (
            ("4", lambda r: r.update(cases=[c for c in r["cases"] if c["expectedOutputs"][0] == "Aceptado"])),
            ("4", lambda r: r.update(cases=[c for c in r["cases"] if c["expectedOutputs"][0] == "Rechazado"])),
            ("4", lambda r: r.update(placement="byRole")),
            ("5", lambda r: r.update(preserve="definitions")),
            ("5", lambda r: witness(r, "forceResult").update(forcedValue=6)),
            ("5", lambda r: witness(r, "forceResult").pop("functionIndex")),
            ("5", lambda r: witness(r, "ordinary").update(values=[7, 0])),
            ("7", lambda r: witness(r, "forceElement").update(values=[9, 1, -2, 6])),
            ("7", lambda r: witness(r, "forceElement").update(forcedValue=6)),
            ("7", lambda r: r["signatures"][1].update(parameters=["constIntVectorRef"])),
            ("10", lambda r: r.update(preserve="program")),
            ("10", lambda r: r.update(placement="prototypeBeforeMain")),
            ("10", lambda r: r.update(forms=["explicit"] * 3 + ["trailing"])),
            ("10", lambda r: r["signatures"][0].update(name="datosValidos")),
            ("10", lambda r: r["operations"].reverse()),
            ("10", lambda r: r.pop("floor")),
            ("10", lambda r: r.update(minimum=-101)),
            ("10", lambda r: r.update(maximum=101)),
            ("10", lambda r: r.update(floor=True)),
            ("10", lambda r: r.update(floor=-11)),
            ("10", lambda r: r.update(ceiling=0)),
            ("10", lambda r: r.update(ceiling=11)),
            ("10", lambda r: r.update(maxCount=0)),
            ("10", lambda r: r.update(maxCount=33)),
            ("10", lambda r: witness(r, "ordinary").update(limit=1)),
            ("10", lambda r: witness(r, "forceRejected").update(forcedValue=1)),
            ("10", lambda r: witness(r, "forceRejected").update(functionIndex=0)),
            ("10", lambda r: witness(r, "forceElement").update(functionIndex=0)),
            ("10", lambda r: witness(r, "forceElement").update(forcedValue=True)),
            ("10", lambda r: witness(r, "forceElement").update(forcedValue=7)),
            ("10", lambda r: witness(r, "forceResult").update(functionIndex=1)),
            ("10", lambda r: witness(r, "forceResult").update(forcedValue=1)),
            ("10", lambda r: witness(r, "forceResult").update(forcedValue=101)),
            ("11", lambda r: r.update(preserve="rangeBinding")),
            ("11", lambda r: witness(r, "forceRejected").update(standardInput="0", values=[])),
            ("11", lambda r: witness(r, "forceRejected").update(standardInput="1 11", values=[11])),
            ("15", lambda r: witness(r, "ordinary").update(values=[0, -10, 6, 10])),
        ):
            with self.subTest(page=page, line=change.__code__.co_firstlineno), self.assertRaises(state.LayoutError):
                doc = deepcopy(self.after)
                change(flow(doc, page))
                state._validate_compiler_input_checks(doc)

    def test_other_names_bounds_and_input_tokens(self):
        functions = [("recortar", "clampLevel", "explicit"), ("aplicar", "adjustLevels", "explicit")]
        with self.assertRaises(ValueError):
            function_flow.attach({}, "another", functions, [], minimum=-5, maximum=3, max_count=2)
        with self.assertRaises(ValueError):
            function_flow.attach({}, "other", [("maximo", "maximum", "trailing")], [],
                                 minimum=0, maximum=1, floor=0, ceiling=1, preserve="none")
        for stdin in (" +2\t-5 03\n", "2 -5", "1 -5 3", "2 3 -5", "2 -5\u00a03", "2 -5 3 0", "2 -5 3.0"):
            public = [dict(standardInput=stdin, outputs=["-2 1"])]
            base = dict(mode="ordinary", standardInput=stdin, values=[-5, 3], expectedOutputs=["-2 1"])
            cases = [base, dict(base, mode="forceElement", forcedValue=-1, expectedOutputs=["-1 1"])]
            doc = {}
            function_flow.attach(doc, "another", functions, cases, minimum=-5, maximum=3, max_count=2,
                                 floor=-2, ceiling=1, preserve="none")
            spec = doc["compilerInputChecks"][0]["referenceChecks"][0]
            if stdin.startswith(" "):
                function_flow.validate(spec, public, str, str.isidentifier, state.require)
            else:
                with self.subTest(stdin=stdin), self.assertRaises(state.LayoutError):
                    function_flow.validate(spec, public, str, str.isidentifier, state.require)

    def test_validation_only_can_perturb_a_fixed_input(self):
        public = [dict(standardInput="", outputs=["ok"])]
        base = dict(mode="ordinary", standardInput="", values=[7], expectedOutputs=["ok"])
        cases = [base, dict(base, mode="forceRejected", expectedOutputs=["no"])]
        doc = {}
        function_flow.attach(doc, "other", [("admitir", "validateLevels", "explicit")], cases,
                             minimum=0, maximum=8, max_count=3, floor=1, ceiling=5, preserve="none")
        spec = doc["compilerInputChecks"][0]["referenceChecks"][0]
        function_flow.validate(spec, public, str, str.isidentifier, state.require)
        for case in spec["cases"]:
            case["values"] = []
        with self.assertRaises(state.LayoutError):
            function_flow.validate(spec, public, str, str.isidentifier, state.require)

    def test_revise_one_activity_and_remap_reader(self):
        edited = fixture.edited_fixture(self.after)
        revised = fixture.revised_fixture(edited)
        self.assertEqual(self.after["compilerInputChecks"], edited["compilerInputChecks"])
        self.assertEqual(["5"], [page for page in fixture.OWNERS if flow(edited, page) != flow(revised, page)])
        with self.assertRaises(ValueError):
            fixture.author_page(deepcopy(self.after), "5", forced_result=3)
        flow(revised, "5")["revision"] = 1
        with self.assertRaises(state.LayoutError):
            state._preserve_input_checks(edited, revised)
        reader = fixture.reader_fixture(self.after)
        state.validate(reader)
        for key in ("compilerInputChecks", "compilerProcedureRequirements"):
            self.assertEqual([dict(fixture.entry(self.after, "15", key), activity="block_0000_0000")], reader[key])


if __name__ == "__main__":
    main()
