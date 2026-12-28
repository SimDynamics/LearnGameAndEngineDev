from copy import deepcopy
import unittest
import stable_state_layout as state
from procedure_fixture_source import pair, PLANS

class ProcedureAuthoring(unittest.TestCase):
    def test_pinned_contract_extends_prior_publication(self):
        _,before,after=pair()
        state.validate_transition(before,after)
        a={x["activity"]:x for x in after["compilerInputChecks"]}
        for original in before["compilerInputChecks"]:
            self.assertEqual(original,{k:v for k,v in a[original["activity"]].items() if k!="procedureChecks"})
        self.assertEqual([],a["block_0005_0004"]["probes"])
        self.assertEqual(3,sum("procedureChecks" in c for c in a.values()))
        self.assertEqual(before["pages"],after["pages"])
        self.assertEqual(before["referenceAfter"],after["referenceAfter"])
    def test_malformed_contracts_rejected(self):
        _,_,after=pair()
        for bad in (
          lambda p:p.update(kind="unknown"),
          lambda p:p.update(variable="bad value"),
          lambda p:p.update(expectedSteps=[True,5]),
          lambda p:p.update(expectedSteps=[4]),
          lambda p:p.update(expectedOutputs=["private hidden answer"]),
          lambda p:p.update(standardInput="42"),
          lambda p:p.update(sourceVariable="propuesta"),
          lambda p:p.update(callee="main"),
          lambda p:p.update(hidden=True)):
            changed=deepcopy(after)
            check=next(c for c in changed["compilerInputChecks"] if c["activity"]=="block_0005_0004")
            bad(check["procedureChecks"][0])
            with self.assertRaises(state.LayoutError):state._validate_compiler_input_checks(changed)
        changed=deepcopy(after)
        check=next(c for c in changed["compilerInputChecks"] if c["activity"]=="block_0005_0004")
        check["procedureChecks"].append(deepcopy(check["procedureChecks"][0]))
        with self.assertRaises(state.LayoutError):state._validate_compiler_input_checks(changed)
        check.pop("procedureChecks")
        with self.assertRaises(state.LayoutError):state._validate_compiler_input_checks(changed)
    def test_published_procedure_not_rewritten(self):
        _,_,after=pair()
        changed=deepcopy(after)
        check=next(c for c in changed["compilerInputChecks"] if c["activity"]=="block_0006_0016")
        check["procedureChecks"][0]["expectedSteps"]=[6,11]
        with self.assertRaises((ValueError,state.LayoutError)):
            revised=state.publication_history.revise(after,changed,after["stateLayout"]["current"],{},{},state.state_fingerprint)
            state.validate_transition(after,revised)

if __name__=="__main__":unittest.main()
