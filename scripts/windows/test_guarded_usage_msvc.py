"""Real MSVC regression for the guardedUsage contract (isolated QA outputs)."""
import hashlib
import pathlib
import subprocess
import sys

ROOT=pathlib.Path(__file__).resolve().parents[2]
OUT=ROOT/"out"/"qa-u6l7-guarded"
PROBE=OUT/"probe.exe"
FIXTURES=pathlib.Path(r"C:\LGAED-QA\607lector\contrastes")
CASES={
 "p8":[("120 12","10 0 1"),("120 5","24 0 1"),("121 5","Fuera del dominio"),("23 12","1 11 1"),("23 13","Fuera del dominio"),("0 1","0 0 1"),("0 0","Fuera del dominio"),("23 12","Fuera del dominio"),("120 12","9 0 0")],
 "p10":[("18 5 3 3","Informe correcto"),("18 5 3 2","Informe incorrecto"),("26 13 2 0","Fuera del dominio"),("120 12 10 0","Informe correcto"),("18 5 3 3","Fuera del dominio"),("120 12 10 0","Informe incorrecto"),("18 5 3 2","Informe correcto")]
}
def run(args,**kw):
 return subprocess.run([str(a)for a in args],capture_output=True,**kw)
def compiler(source,target):
 result=run(["cl","/nologo","/std:c++latest","/Zc:__cplusplus","/EHsc","/utf-8",f"/Fo{target.with_suffix('.obj')}",f"/Fe{target}",source])
 if result.returncode:raise RuntimeError((result.stdout+result.stderr).decode(errors="replace"))
def verify(page,source,valid_call=True):
 errors=[]
 for i,(inp,expected)in enumerate(CASES[page]):
  emission=run([PROBE,"emit",page,i,source])
  if emission.returncode:
   errors.append((i,f"emit {emission.returncode}"));break
  key=hashlib.sha256(emission.stdout).hexdigest()[:20];cpp=OUT/(key+".cpp");exe=OUT/(key+".exe")
  if not exe.exists():
   cpp.write_bytes(emission.stdout);compiler(cpp,exe)
  r=run([exe],input=(inp+"\n").encode(),timeout=8)
  err=OUT/(key+".stderr.txt");err.write_bytes(r.stderr)
  trace=run([PROBE,"validate",page,i,err])
  output=r.stdout.decode(errors="replace").strip()
  if r.returncode or trace.returncode or output!=expected:
   errors.append((i,trace.stdout.decode("utf-8",errors="replace")or f"exit={r.returncode}, output={output!r}"))
   if not valid_call:break
 return errors
def fixture(name,body):
 p=OUT/(name+".cpp");p.write_text(body,encoding="utf-8");return p
def main():
 assert PROBE.exists()
 counts=0
 for page in CASES:
  good=FIXTURES/(page+"_correcta.cpp")
  err=verify(page,good)
  assert not err,(page,"correcta",err)
  counts+=1
  for variant in (("sin_llamadas","antes","resto_antes","sin_funciones")if page=="p8"else("sin_llamadas","antes","omite_informe","sin_funciones")):
   src=FIXTURES/(page+"_"+variant+".cpp")
   err=verify(page,src,False)
   assert err,(page,variant,"incorrectly accepted")
   print(page,variant,"RECHAZADO",err[0],flush=True);counts+=1
  original=good.read_text(encoding="utf-8")
  if page=="p8":
   ignored=original.replace("if (repartoValido(cantidad, capacidad)) {","repartoValido(cantidad, capacidad);\n    if (cantidad >= 0 && cantidad <= 120 && capacidad >= 1 && capacidad <= 12) {")
   equivalent=original.replace("const int sueltas{cantidad % capacidad};","int sueltas{cantidad};\n        sueltas %= (capacidad);")
   swapped=original.replace("repartoValido(cantidad, capacidad))","repartoValido(capacidad, cantidad))")
   helper=original.replace("const int sueltas{cantidad % capacidad};","const int sueltas{cantidad % (capacidad + 0)};")
  else:
   ignored=original.replace("if (!repartoValido(cantidad, capacidad)) {","repartoValido(cantidad, capacidad);\n    if (!(cantidad >= 0 && cantidad <= 120 && capacidad >= 1 && capacidad <= 12)) {")
   swapped=original.replace("informeCorrecto(cantidad, capacidad, cajas, sueltas))","informeCorrecto(cantidad, capacidad, sueltas, cajas))")
   equivalent=original.replace('    if (!repartoValido(cantidad, capacidad)) {\n        cout << "Fuera del dominio";\n    } else if (informeCorrecto(cantidad, capacidad, cajas, sueltas)) {','    const bool valido = repartoValido(cantidad, capacidad);\n    if(!valido) { cout<<"Fuera del dominio"; return 0; }\n    if (informeCorrecto(cantidad, capacidad, cajas, sueltas)) {')
   helper=original.replace("if (!repartoValido(cantidad, capacidad))","if (repartoValido(cantidad, capacidad) == false)")
  for name,source,valid in [("ignored",ignored,False),("swapped",swapped,False),("equivalent",equivalent,True),("equivalent2",helper,True)]:
   err=verify(page,fixture(page+"_"+name,source),valid)
   assert bool(err)!=valid,(page,name,err)
   print(page,name,"APROBADO"if valid else "RECHAZADO",err[:1],flush=True);counts+=1
 print("GUARDED_USAGE_OK",counts,flush=True)
if __name__=="__main__":main()
