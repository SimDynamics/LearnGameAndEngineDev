"""Build before/after regression fixture without editing the Work lesson."""
from pathlib import Path
from copy import deepcopy
import argparse,json,hashlib
import stable_state_layout as state
from reference_fixture_source import signature,witness

def pair(source):
 raw=source.read_bytes()
 before=state.parse_json(raw.decode("utf-8-sig"))
 after=deepcopy(before)
 blocks=state._blocks(before)
 owners={c["activity"]:c for c in after["compilerInputChecks"]}
 for owner,report in (("block_0007_0006",False),("block_0009_0011",True)):
  public={c["standardInput"]:c for c in blocks[owner]["outputCheck"]["cases"]}
  def w(inp,calls,mode="ordinary",idx=0,force=0,out=None):
   return witness(public[inp],calls,mode,idx,force,out)
  if report:
   cases=[w("18 5 3 3",[0,1]),w("18 5 3 2",[0,1]),w("26 13 2 0",[0]),
          w("120 12 10 0",[0,1]),w("18 5 3 3",[0],"forceComparisonFalse",out="Fuera del dominio"),
          w("120 12 10 0",[0,1],"forceComparisonFalse",1,out="Informe incorrecto"),
          w("18 5 3 2",[0,1],"forceComparisonTrue",1,out="Informe correcto")]
  else:
   cases=[w(x,[0] if x in ("121 5","23 13","0 0") else [0,1]) for x in public]
   cases.extend([w("23 12",[0],"forceComparisonFalse",out="Fuera del dominio"),
                 w("120 12",[0,1],"forceCount",1,9,"9 0 0")])
  owners[owner]["referenceChecks"]=[{"kind":"guardedUsage",
   "signatures":[signature("repartoValido","bool","intValue","intValue"),
    signature("informeCorrecto" if report else "cajasCompletas","bool" if report else "int",
              *(["intValue"]*(4 if report else 2)))],
   "argumentSources":[[0,1],[0,1,2,3] if report else [0,1]],
   "guardedOperations":["/","%"],"cases":cases}]
 after=state.publication_history.revise(before,after,before["stateLayout"]["current"],{},{},state.state_fingerprint)
 state.validate_transition(before,after)
 return raw,before,after

def main():
 a=argparse.ArgumentParser()
 a.add_argument("source",type=Path)
 a.add_argument("output",type=Path)
 args=a.parse_args()
 raw,_,after=pair(args.source)
 args.output.mkdir(parents=True,exist_ok=True)
 (args.output/"before.json").write_bytes(raw)
 (args.output/"after.json").write_bytes(json.dumps(after,ensure_ascii=False).encode("utf-8"))
 text=deepcopy(after)
 paragraph=state._blocks(text)["block_0000_0001"]
 paragraph["text"]+=" Comprueba los datos antes de operar."
 for field in text.get("textSemantics",{}).get("fields",[]):
  if field["block"]=="block_0000_0001" and field["path"]=="/text":
   field["sourceSha256"]=hashlib.sha256(paragraph["text"].encode("utf-8")).hexdigest()
 text=state.publication_history.revise(after,text,after["stateLayout"]["current"],{},{},state.state_fingerprint)
 state.validate_transition(after,text)
 (args.output/"text.json").write_bytes(json.dumps(text,ensure_ascii=False).encode("utf-8"))
 def reject(change):
  doc=deepcopy(after)
  check=next(c for c in doc["compilerInputChecks"] if c["activity"]=="block_0009_0011")["referenceChecks"][0]
  change(check)
  try: state._validate_compiler_input_checks(doc)
  except state.LayoutError: return
  raise AssertionError("Invalid guarded authoring accepted")
 reject(lambda r:r["argumentSources"][1].pop())
 reject(lambda r:r.update(guardedOperations=["%","%"]))
 reject(lambda r:r["cases"][4].update(mode="forceComparisonTrue"))
 reject(lambda r:r["cases"][0].update(expectedCalls=[1,0]))
 reject(lambda r:r["cases"].pop(4))
 reject(lambda r:r["signatures"][1].update(parameters=["intValue"]*5))
 print("GUARDED_FIXTURE_OK; 6 invalid authoring variants rejected; prose-compatible")
if __name__=="__main__":main()
