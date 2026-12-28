"""Byte-pinned U6L4 procedure regression, independent of active publication."""
from copy import deepcopy
from pathlib import Path
import argparse
import json
import stable_state_layout as state
from format_batch_history import Publication, publication_bytes

ROOT = Path(__file__).resolve().parents[2]
ASSET = "app/src/main/assets/content/es/programming/cpp_fundamentals/edition_es_1__funciones_y_contratos/lesson_copia_y_ambito.json"
ORIGINAL = Publication("de2d751c88b5dbc489d4c5b776b4672b7358af08",
    "0c3ec88a0cc4002a2a1cc07e9d0a8fb6083c1511a37ef7300b812bc441c1be4d")
PLANS = {
    "block_0002_0024": ("conditionalAssignment", "precioFinal", "total", "", "", [10]),
    "block_0005_0004": ("consecutiveCalls", "main", "nivel", "siguiente", "", [4,5]),
    "block_0006_0016": ("copyThenCall", "main", "puntos", "trasRonda", "propuesta", [6,9]),
}

def pair():
    raw = publication_bytes(ROOT, ASSET, ORIGINAL)
    before = state.parse_json(raw.decode("utf-8-sig"))
    after = deepcopy(before)
    blocks = state._blocks(before)
    owners = {c["activity"]:c for c in after["compilerInputChecks"]}
    for owner,(kind,fn,var,callee,source,steps) in PLANS.items():
        case=blocks[owner]["outputCheck"]["cases"][0]
        proc = {"kind":kind,"function":fn,"variable":var,"callee":callee,
                "sourceVariable":source,"standardInput":case["standardInput"],
                "expectedSteps":steps,"expectedOutputs":case["outputs"]}
        if owner not in owners:
            owners[owner] = {"activity":owner,"probes":[]}
            after["compilerInputChecks"].append(owners[owner])
        owners[owner]["procedureChecks"]=[proc]
    after=state.publication_history.revise(before,after,before["stateLayout"]["current"],{},{},state.state_fingerprint)
    state.validate_transition(before,after)
    return raw,before,after

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument("--output-dir",type=Path,required=True)
    args=parser.parse_args();args.output_dir.mkdir(parents=True,exist_ok=True)
    raw,_,after=pair()
    (args.output_dir/"before.json").write_bytes(raw)
    (args.output_dir/"after.json").write_bytes(json.dumps(after,ensure_ascii=False).encode("utf-8"))

if __name__=="__main__":main()
