"""U6L9: reusable typed procedure contracts, without altering authored cases."""
from pathlib import Path
from copy import deepcopy
import argparse,json,hashlib
import stable_state_layout as state
from reference_fixture_source import signature,witness

OWNERS=(("block_0004_0022",5),("block_0006_0004",7),("block_0009_0010",10),("block_0010_0014",11),("block_0011_0009",12))

def pair(source):
 raw=source.read_bytes()
 before=state.parse_json(raw.decode("utf-8-sig"))
 after=deepcopy(before);blocks=state._blocks(before)
 owners={c["activity"]:c for c in after.setdefault("compilerInputChecks",[])}
 def report(valid,rejected,short,conserved=1):
  return f"Validas: {valid}\nRechazadas: {rejected}\nLados hasta 2.5: {short}\nDatos conservados: {conserved}"
 for owner,page in OWNERS:
  public={c["standardInput"]:c for c in blocks[owner]["outputCheck"]["cases"]}
  def w(inp,areas,mode="ordinary",force=0,out=None):
   v=witness(public[inp],[0]*len(areas),mode,0,force,out)
   v["expectedAreas"]=areas
   return v
  if page==5:
   kind="sqrtSequence";areas=["25","-4","101"]
   def seq(ok,side):return f"Valida: {ok};Destino: {side};Area: 25\nNegativa: 0;Destino: {side};Area: -4\nExceso: 0;Destino: {side};Area: 101"
   cases=[w("",areas),w("",areas,"forceRejected",0,seq(0,-3)),w("",areas,"forceLength",6,seq(1,6))]
  elif page==7:
   kind="sqrtApproximation";areas=["2"]
   cases=[w("",areas),w("",areas,"forceRejected",0,"Aceptada: 0\nNo negativo: 0\nEn banda: 0\nCuadrado cercano: 0"),
    w("",areas,"forceLength",0,"Aceptada: 1\nNo negativo: 1\nEn banda: 0\nCuadrado cercano: 0")]
  else:
   kind="sqrtReport"
   if page==10:inp="";areas=["0","4","6.25","9","2","-1","101"];v,r,s=5,2,4
   elif page==11:inp="1 0.0";areas=["0.0"];v,r,s=1,0,1
   else:inp="3 4.0 -1.0 9.0";areas=["4.0","-1.0","9.0"];v,r,s=2,1,1
   cases=[w(inp,areas),w(inp,areas,"forceRejected",0,report(v-1,r+1,s-1)),w(inp,areas,"forceLength",3,report(v,r,s-1)),
          w(inp,areas,"forceComparisonFalse",0,report(v,r,s,0))]
   if page==11:
    cases.extend([w("3 2.0 -2.0 102.0",["2.0","-2.0","102.0"]),w("0",[])])
   if page==12:
    cases.extend([w("3 4.0 0.0 9.0",["4.0","0.0","9.0"]),w("0",[])])
  entry=owners.get(owner)
  if entry is None:
   entry={"activity":owner,"probes":[]};after["compilerInputChecks"].append(entry)
  entry["referenceChecks"]=[{"kind":kind,"signatures":[signature("calcularLado","bool","doubleValue","doubleRef")],"cases":cases}]
 after=state.publication_history.revise(before,after,before["stateLayout"]["current"],{},{},state.state_fingerprint)
 state.validate_transition(before,after)
 return raw,before,after

def main():
 a=argparse.ArgumentParser();a.add_argument("source",type=Path);a.add_argument("output",type=Path);args=a.parse_args()
 raw,before,after=pair(args.source);args.output.mkdir(parents=True,exist_ok=True)
 (args.output/"before.json").write_bytes(raw)
 (args.output/"after.json").write_text(json.dumps(after,ensure_ascii=False),encoding="utf-8")
 text=deepcopy(after);paragraph=state._blocks(text)["block_0000_0001"];paragraph["text"]+=" Comprueba el dominio."
 for field in text.get("textSemantics",{}).get("fields",[]):
  if field["block"]=="block_0000_0001" and field["path"]=="/text":field["sourceSha256"]=hashlib.sha256(paragraph["text"].encode("utf-8")).hexdigest()
 text=state.publication_history.revise(after,text,after["stateLayout"]["current"],{},{},state.state_fingerprint)
 state.validate_transition(after,text);(args.output/"text.json").write_text(json.dumps(text,ensure_ascii=False),encoding="utf-8")
 # Actual reference sources from the original lesson, tested without modifying the curriculum.
 for owner,page in OWNERS:
  bp=before["pages"][page-1]["blocks"]
  reference=next(b["code"]for b in bp if b["type"]=="code" and "#include <iostream>" in b.get("code","")) if page!=7 else state._blocks(before)[owner]["initialCode"]
  (args.output/f"p{page}_correcta.cpp").write_text(reference,encoding="utf-8")
 def reject(change):
  doc=deepcopy(after);r=next(c for c in doc["compilerInputChecks"] if c["activity"]=="block_0011_0009")["referenceChecks"][0]
  change(r)
  try:state._validate_compiler_input_checks(doc)
  except state.LayoutError:return
  raise AssertionError("Invalid square-root contract accepted")
 reject(lambda r:r["signatures"][0].update(parameters=["doubleValue","doubleValue"]))
 reject(lambda r:r["cases"][0].update(expectedAreas=["nan","-1","9"]))
 reject(lambda r:r["cases"][0].update(expectedCalls=[0]))
 reject(lambda r:r["cases"].pop(3))
 reject(lambda r:r["cases"][0].update(expectedAreas=["5","-1","9"]))
 print("SQRT_FIXTURE_OK")
if __name__=="__main__":main()
