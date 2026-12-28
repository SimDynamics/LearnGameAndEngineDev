from copy import deepcopy
import unittest
import stable_state_layout as state
from reference_fixture_source import pair

class ReferenceAuthoringTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.pairs={x:pair(x)[1:] for x in ("u6l5","u6l6")}
    def test_preserves_published_probes_and_local_int(self):
        for before,after in self.pairs.values():
            previous={x["activity"]:x for x in before.get("compilerInputChecks",[])}
            checks={x["activity"]:x for x in after["compilerInputChecks"]}
            for key,c in previous.items():
                self.assertEqual(c["probes"],checks[key]["probes"])
            self.assertEqual(before.get("compilerLocalIntChecks"),after.get("compilerLocalIntChecks"))
            for key,b in state._blocks(before).items():
                if "outputCheck" in b:
                    self.assertEqual(b["outputCheck"],state._blocks(after)[key]["outputCheck"])
    def modify(self, lesson, update):
        doc=deepcopy(self.pairs[lesson][1])
        refs=next(c for c in doc["compilerInputChecks"] if "referenceChecks" in c)["referenceChecks"]
        update(refs[0])
        with self.assertRaises(state.LayoutError):
            state._validate_compiler_input_checks(doc)
    def test_invalid_signature(self):
        self.modify("u6l5",lambda r:r["signatures"][0].update(name="main"))
        self.modify("u6l5",lambda r:r["signatures"][0].update(parameters=["constString"]))
        self.modify("u6l6",lambda r:r["signatures"][0].update(parameters=["constIntVectorRef"]))
    def test_invalid_case(self):
        self.modify("u6l5",lambda r:r["cases"][0].update(expectedCalls=[3]))
        self.modify("u6l5",lambda r:r["cases"][0].update(standardInput="contrived private input"))
        self.modify("u6l5",lambda r:r["cases"][0].update(expectedOutputs=["incorrect"]))
        self.modify("u6l5",lambda r:r["cases"][0].update(mode="forceCount"))
        self.modify("u6l6",lambda r:r["cases"][0].update(mode="forceComparisonFalse"))
    def test_forced_requires_distinct_output(self):
        self.modify("u6l5",lambda r:r["cases"][2].update(expectedOutputs=r["cases"][0]["expectedOutputs"]))
    def test_reference_only_local_int_coexistence(self):
        doc=deepcopy(self.pairs["u6l6"][1])
        owners={x["activity"] for x in doc["compilerLocalIntChecks"]}
        for check in doc["compilerInputChecks"]:
            if check["activity"] in owners:
                self.assertEqual([],check["probes"])
                self.assertIn(check["referenceChecks"][0]["kind"],("swapOnce","swapAliases"))
        state._validate_compiler_input_checks(doc)
        next(x for x in doc["compilerInputChecks"] if x["activity"] in owners)["referenceChecks"][0]["kind"]="swapTwice"
        with self.assertRaises(state.LayoutError):
            state._validate_compiler_input_checks(doc)

if __name__=="__main__":unittest.main()
