"""U6L8 procedure contracts; preserve authored inputs, probes and identities."""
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
 for owner,page in (("block_0004_0014",5),("block_0008_0018",9),("block_0009_0022",10)):
  public={c["standardInput"]:c for c in blocks[owner]["outputCheck"]["cases"]}
  def w(inp,calls,mode="ordinary",idx=0,force=0,out=None):
   return witness(public[inp],calls,mode,idx,force,out)
  if page==5:
   sigs=[signature("contenedoresNecesarios","int","intValue","intValue")]
   cases=[w(i,[0])for i in public]
   cases +=[w("16 4",[0],"forceCount",0,3,"3")]
  elif page==9:
   sigs=[signature("unidadesConReserva","int","constIntVectorRef","intValue")]
   cases=[w(i,[0])for i in public]
   cases +=[w("3 3 4 5 2",[0],"forceCount",0,7,"7")]
  else:
   sigs=[signature("planValido","bool","constIntVectorRef","intValue","intValue"),
         signature("unidadesConReserva","int","constIntVectorRef","intValue"),
         signature("contenedoresNecesarios","int","intValue","intValue"),
         signature("mostrarPlan","void","intValue","intValue")]
   calls=[0,1,2,3]
   cases=[w(x,calls)for x in ("0 5 0","0 5 2","3 3 4 5 5 2","1 5 5 1")]
   cases +=[w(x,[0])for x in ("1 3 0 1","0 5 4","1 -1 5 0","7 1 1 1 1 1 1 1 5 0")]
   cases +=[w("3 3 4 5 5 2",[0],"forceComparisonFalse",0,0,"Datos fuera del dominio"),
            w("3 3 4 5 5 2",calls,"forceCount",1,7,"Unidades: 7\nContenedores: 2"),
            w("3 3 4 5 5 2",calls,"forceCount",2,2,"Unidades: 14\nContenedores: 2"),
            dict(w("3 3 4 5 5 2",calls,"suppressReport",3,0,""),expectedOutputs=[""])]
  owners[owner]["referenceChecks"]=[{"kind":"compositionUsage"if page==10 else "readUsage","signatures":sigs,"cases":cases}]
 after=state.publication_history.revise(before,after,before["stateLayout"]["current"],{},{},state.state_fingerprint)
 state.validate_transition(before,after)
 return raw,before,after

def main():
 a=argparse.ArgumentParser()
 a.add_argument("source",type=Path);a.add_argument("output",type=Path);args=a.parse_args()
 raw,_,after=pair(args.source)
 args.output.mkdir(parents=True,exist_ok=True)
 (args.output/"before.json").write_bytes(raw)
 (args.output/"after.json").write_text(json.dumps(after,ensure_ascii=False),encoding="utf-8")
 text=deepcopy(after);paragraph=state._blocks(text)["block_0000_0001"];paragraph["text"]+=" Comprueba el orden de las funciones."
 for field in text.get("textSemantics",{}).get("fields",[]):
  if field["block"]=="block_0000_0001" and field["path"]=="/text":
   field["sourceSha256"]=hashlib.sha256(paragraph["text"].encode("utf-8")).hexdigest()
 text=state.publication_history.revise(after,text,after["stateLayout"]["current"],{},{},state.state_fingerprint)
 state.validate_transition(after,text)
 (args.output/"text.json").write_text(json.dumps(text,ensure_ascii=False),encoding="utf-8")
 def reject(change):
  doc=deepcopy(after);r=next(c for c in doc["compilerInputChecks"] if c["activity"]=="block_0009_0022")["referenceChecks"][0]
  change(r)
  try:state._validate_compiler_input_checks(doc)
  except state.LayoutError:return
  raise AssertionError("Invalid composition contract accepted")
 reject(lambda r:r["signatures"].pop())
 reject(lambda r:r["signatures"][1].update(parameters=["intValue","intValue"]))
 reject(lambda r:r["cases"][0].update(expectedCalls=[0,2,1,3]))
 reject(lambda r:r["cases"].pop())
 reject(lambda r:r["cases"][-1].update(mode="forceComparisonTrue"))
 reject(lambda r:r["cases"][-1].update(expectedOutputs=["otro informe"]))
 print("COMPOSITION_FIXTURE_OK; 6 invalid authoring variants rejected")
if __name__=="__main__":main()
