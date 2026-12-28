"""U6L10 procedure contracts. Keep every published public and private case."""
from pathlib import Path
from copy import deepcopy
import argparse,json,hashlib
import stable_state_layout as state
from reference_fixture_source import signature,witness

OWNERS=(("block_0005_0012",6),("block_0007_0014",8),("block_0009_0012",10),("block_0010_0016",11),("block_0011_0013",12))

def pair(source):
 raw=source.read_bytes();before=state.parse_json(raw.decode("utf-8-sig"));after=deepcopy(before);blocks=state._blocks(before)
 owners={c["activity"]:c for c in after.setdefault("compilerInputChecks",[])}
 def report(values,rejected,conserved=1):
  return "Enteros:"+"".join(f"{v};"for v in values)+f"\nRechazados: {rejected}\nCeros aceptados: {values.count(0)}\nDatos conservados: {conserved}"
 for owner,page in OWNERS:
  public={c["standardInput"]:c for c in blocks[owner]["outputCheck"]["cases"]}
  def w(inp,areas,seed,mode="ordinary",force=0,out=None):
   v=witness(public[inp],[0]*len(areas),mode,0,force,out);v["expectedAreas"]=areas;v["initialDestination"]=seed
   return v
  if page==6:
   kind="conversionSequence";areas=["-7","6.5","-2.25","100","100.5","0"];seed=42
   def seq(ok,first):
    queue=[(areas[0],ok,first),(areas[1],0,first),(areas[2],0,first),(areas[3],1,100),(areas[4],0,100),(areas[5],1,0)]
    return "\n".join(f"Origen: {a};Aceptado: {v};Destino: {d}"for a,v,d in queue)
   cases=[w("",areas,seed),w("",areas,seed,"forceRejected",0,seq(0,42)),w("",areas,seed,"forceInteger",-8,seq(1,-8))]
  elif page==8:
   kind="conversionSingle"
   cases=[w(inp,[inp.split()[0]],int(inp.split()[1]))for inp in public]
   cases.extend([w("6.0 9",["6.0"],9,"forceRejected",0,"0 9"),w("6.0 9",["6.0"],9,"forceInteger",7,"1 7")])
  else:
   kind="conversionReport"
   if page==10:inp="";areas=["0","2","-3","0.5","-0.5","100","100.5"];seed=17;values=[0,2,-3,100];r=3
   elif page==11:inp="4 0.0 0.5 0.0 -0.5";areas=["0.0","0.5","0.0","-0.5"];seed=17;values=[0,0];r=2
   else:inp="4 0.0 0.5 0.0 -0.5 0";areas=["0.0","0.5","0.0","-0.5"];seed=0;values=[0,0];r=2
   cases=[w(inp,areas,seed),w(inp,areas,seed,"forceRejected",0,report(values[1:],r+1)),w(inp,areas,seed,"forceInteger",1,report([1]+values[1:],r)),
          w(inp,areas,seed,"forceComparisonFalse",0,report(values,r,0))]
   if page==11:cases.extend([w("0",[],17),w("2 -100.0 100.0",["-100.0","100.0"],17)])
   if page==12:cases.extend([w("0 17",[],17),w("3 -8.0 2.5 -8.0 -8",["-8.0","2.5","-8.0"],-8),w("4 0.0 0.5 0.0 -0.5 17",areas,17)])
  entry=owners.get(owner)
  if entry is None:entry={"activity":owner,"probes":[]};after["compilerInputChecks"].append(entry)
  entry["referenceChecks"]=[{"kind":kind,"signatures":[signature("convertirEntero","bool","doubleValue","intRef")],"cases":cases}]
 after=state.publication_history.revise(before,after,before["stateLayout"]["current"],{},{},state.state_fingerprint)
 state.validate_transition(before,after);return raw,before,after

def main():
 a=argparse.ArgumentParser();a.add_argument("source",type=Path);a.add_argument("output",type=Path);args=a.parse_args()
 raw,before,after=pair(args.source);args.output.mkdir(parents=True,exist_ok=True)
 (args.output/"before.json").write_bytes(raw);(args.output/"after.json").write_text(json.dumps(after,ensure_ascii=False),encoding="utf-8")
 text=deepcopy(after);paragraph=state._blocks(text)["block_0000_0001"];paragraph["text"]+=" Comprueba la vuelta exacta."
 for field in text.get("textSemantics",{}).get("fields",[]):
  if field["block"]=="block_0000_0001" and field["path"]=="/text":field["sourceSha256"]=hashlib.sha256(paragraph["text"].encode("utf-8")).hexdigest()
 text=state.publication_history.revise(after,text,after["stateLayout"]["current"],{},{},state.state_fingerprint)
 state.validate_transition(after,text);(args.output/"text.json").write_text(json.dumps(text,ensure_ascii=False),encoding="utf-8")
 for owner,page in OWNERS:
  bp=before["pages"][page-1]["blocks"]
  ref=next(b["code"]for b in bp if b["type"]=="code" and "#include <iostream>" in b.get("code",""))
  (args.output/f"p{page}_correcta.cpp").write_text(ref,encoding="utf-8")
 def reject(change):
  doc=deepcopy(after);r=next(c for c in doc["compilerInputChecks"] if c["activity"]=="block_0011_0013")["referenceChecks"][0];change(r)
  try:state._validate_compiler_input_checks(doc)
  except state.LayoutError:return
  raise AssertionError("Invalid conversion contract accepted")
 reject(lambda r:r["signatures"][0].update(parameters=["doubleValue","doubleRef"]))
 reject(lambda r:r["cases"][0].update(initialDestination=1.5))
 reject(lambda r:r["cases"][0].update(expectedCalls=[0]))
 reject(lambda r:r["cases"].pop(3))
 reject(lambda r:r["cases"][0].update(initialDestination=17))
 print("CONVERSION_FIXTURE_OK")
if __name__=="__main__":main()
