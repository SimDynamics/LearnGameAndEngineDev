"""Byte-pinned U6L5/U6L6 reference objectives, independent of the active publication."""
from copy import deepcopy
from pathlib import Path
import argparse
import json
import stable_state_layout as state
from format_batch_history import Publication, publication_bytes

ROOT = Path(__file__).resolve().parents[2]
ASSET = "app/src/main/assets/content/es/programming/cpp_fundamentals/edition_es_1__funciones_y_contratos/"
COMMIT = "a5bab56c25d4a11f1d97f89dd848059b470da48d"
LESSONS = {
    "u6l5": ("lesson_referencias_para_leer.json","9d22488387a17e0e58ef531e73529d2b1ed8ea61e9d6f3164191e1121b19aaf4"),
    "u6l6": ("lesson_referencias_para_modificar.json","e8fc8dc487d21e8114bd1e6853c3346c63ab8eaf04f1ea275982ad0d9e7494d0"),
}
def signature(name,ret,*args):
    return {"name":name,"returnType":ret,"parameters":list(args)}

def witness(case, calls=(), mode="ordinary", index=0, forced=0, output=None):
    return {"standardInput":case["standardInput"],
            "expectedOutputs":case["outputs"] if output is None else [output, output+"\n"],
            "mode":mode,"functionIndex":index,"forcedValue":forced,"expectedCalls":list(calls)}

def pair(which):
    name,digest = LESSONS[which]
    raw = publication_bytes(ROOT,ASSET+name,Publication(COMMIT,digest))
    before = state.parse_json(raw.decode("utf-8-sig"))
    after = deepcopy(before)
    blocks = state._blocks(before)
    owners = {c["activity"]:c for c in after.get("compilerInputChecks",[])}
    def add(owner,kind,sigs,make_cases):
        cases = blocks[owner]["outputCheck"]["cases"]
        if owner not in owners:
            owners[owner]={"activity":owner,"probes":[]}
            after.setdefault("compilerInputChecks",[]).append(owners[owner])
        owners[owner]["referenceChecks"]=[{"kind":kind,"signatures":sigs,"cases":make_cases(cases)}]
    if which=="u6l5":
        add("block_0002_0021","readUsage",[signature("sonDistintos","bool","constStringRef","constStringRef")],
            lambda c:[witness(c[0],[0]),witness(c[1],[0]),
                      witness(c[0],[0],"forceComparisonFalse",output="Coinciden"),
                      witness(c[1],[0],"forceComparisonTrue",output="Distintos")])
        add("block_0003_0019","readUsage",[signature("conUnaMas","int","constIntVectorRef")],
            lambda c:[witness(c[0],[0]),witness(c[0],[0],"forceCount",forced=8,output="Propuesta: 8\nPrimera: 6\nSegunda: 4")])
        add("block_0005_0019","readUsage",[signature("contarDesde","int","constIntVectorRef","intValue")],
            lambda c:[witness(c[0],[0]),witness(c[0],[0],"forceCount",forced=2,output="2")])
        add("block_0007_0016","readUsage",[signature("","bool","constStringRef","constStringRef"),signature("","int","constIntVectorRef","intValue")],
            lambda c:[witness(c[0],[0,1]),witness(c[1],[0]),witness(c[3],[0,1]),witness(c[4],[0]),
                witness(c[0],[0],"forceComparisonFalse",output="Otro pedido"),
                witness(c[1],[0,1],"forceComparisonTrue",output="Revisar: 2"),
                witness(c[0],[0,1],"forceCount",index=1,forced=3,output="Revisar: 3")])
    else:
        add("block_0004_0006","vectorOriginal",[signature("quitarNegativos","void","intVectorRef")],
            lambda c:[witness(c[0]),witness(c[1])])
        for owner,kind in (("block_0007_0007","swapOnce"),("block_0011_0010","swapAliases"),("block_0013_0010","swapTwice")):
            add(owner,kind,[signature("intercambiar","void","intRef","intRef")],
                lambda c:[witness(x) for x in c[:3]])
    after=state.publication_history.revise(before,after,before["stateLayout"]["current"],{},{},state.state_fingerprint)
    state.validate_transition(before,after)
    return raw,before,after

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument("--output-dir",type=Path,required=True)
    args=parser.parse_args()
    for which in LESSONS:
        raw,_,after=pair(which)
        dest=args.output_dir/which;dest.mkdir(parents=True,exist_ok=True)
        (dest/"before.json").write_bytes(raw)
        (dest/"after.json").write_bytes(json.dumps(after,ensure_ascii=False).encode("utf-8"))
if __name__=="__main__":main()
