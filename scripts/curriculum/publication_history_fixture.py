"""A three-publication course lesson for Python authoring and Win32 profile tests."""
from copy import deepcopy
import json
from pathlib import Path
import sys
import struct
import zlib

import publication_history
import stable_state_layout as state


def write_resources(root):
    """Produce the two physical PNG illustrations distributed with the test course."""
    def chunk(kind, payload):
        return struct.pack(">I",len(payload))+kind+payload+struct.pack(">I",zlib.crc32(kind+payload)&0xffffffff)
    for edition,count,color in (("inicial",2,b"\x35\x67\xb8"),("revisada",5,b"\xad\x3c\x32")):
        width,height=80,20
        pixels=bytearray()
        for y in range(height):
            pixels.append(0)  # PNG scanline without a filter.
            for x in range(width):
                inside=3<=y<17 and x//16<count and 2<=x%16<14
                pixels.extend(color if inside else b"\xff\xff\xff")
        header=struct.pack(">IIBBBBB",width,height,8,2,0,0,0)
        data=b"\x89PNG\r\n\x1a\n"+chunk(b"IHDR",header)+chunk(b"IDAT",zlib.compress(pixels))+chunk(b"IEND",b"")
        path=Path(root)/"images"/"cajas"/edition/"capacidad.png"
        path.parent.mkdir(parents=True,exist_ok=True)
        path.write_bytes(data)


def revisions():
    table = {"type":"simulation","id":"tabla_prueba","title":"Cajas",
             "description":"Consulta la capacidad de cada caja.",
             "simulation":{"version":1,"model":"caseTableV1","view":"table",
                           "columns":[{"id":"caja","header":"Caja"},{"id":"piezas","header":"Piezas"}],
                           "rows":[{"id":"azul","cells":["Azul","2"]},{"id":"roja","cells":["Roja","5"]}]}}
    start = {"id":"qa_revisiones","title":"Inventario", "pages":[{"blocks":[
        {"type":"paragraph","text":"Consulta el inventario."},
        {"type":"multiple_choice","id":"color","question":"¿Qué caja tiene dos piezas?",
         "options":["Azul","Roja"],"correctIndex":0,"explanation":"Consulta la fila correspondiente."},
        {"type":"fill_code","id":"cantidad","language":"cpp","question":"Escribe una unidad.",
         "code":"// una unidad","answers":["uno","1"],"explanation":"El inventario cuenta unidades."},
        {"type":"cpp_compiler","language":"cpp","initialCode":"int main() { return 0; }"},
        {"type":"code","language":"cpp","code":"int piezas = 2;"},
        table,
        {"type":"image","imageId":"capacidad","src":"images/cajas/inicial/capacidad.png",
         "alt":"Dos casillas azules.","caption":"Capacidad de la caja azul."}]}]}
    first = state.prepare_v2(start,"es",{"es":start})
    source = deepcopy(first)
    blocks = source["pages"][0]["blocks"]
    blocks[0]["text"]="Consulta la capacidad y el color de cada caja."
    blocks[4]["code"]="int piezas{2};"
    model=blocks[5]["simulation"]
    model["columns"]=[{"id":"piezas","header":"Cantidad"},{"id":"caja","header":"Color"},{"id":"zona","header":"Zona"}]
    model["rows"]=[{"id":"roja","cells":["5","Roja","B"]},{"id":"azul","cells":["2","Azul","A"]}]
    blocks[6].update(src="images/cajas/revisada/capacidad.png",alt="Cinco casillas rojas.",
                     caption="Capacidad de la caja roja.")
    source["title"]="Inventario de cajas"
    source["pages"]=[{"blocks":[blocks[0],blocks[4],blocks[5],blocks[6]]},{"blocks":[blocks[1],blocks[2],blocks[3],
                    {"type":"paragraph","text":"Ahora prueba tu programa."}]}]
    ids=first["stateLayout"]["current"][0]["blocks"]
    split=[{"id":"page_0000","blocks":[ids[0],ids[4],ids[5],ids[6]]},
           {"id":"page_split","blocks":[ids[1],ids[2],ids[3],"lectura_nueva"]}]
    second=publication_history.revise(first,source,split,{},{},state.state_fingerprint)
    state.validate_transition(first,second)
    source=deepcopy(second)
    left,right=(p["blocks"] for p in source["pages"])
    right[0].update(question="¿Qué caja tiene cinco piezas?",correctIndex=1)
    right[1].update(question="Escribe la unidad con letras.",answers=["uno"])
    source["pages"]=[{"blocks":[left[0],left[2],*right,left[3]]}]
    merged=[{"id":"page_split","blocks":[ids[0],ids[5],ids[1],ids[2],ids[3],"lectura_nueva",ids[6]]}]
    third=publication_history.revise(second,source,merged,{"page_0000":"page_split"},{ids[4]:ids[5]},state.state_fingerprint)
    state.validate_transition(second,third)
    return first,second,third


if __name__ == "__main__":
    target=Path(sys.argv[1]);target.mkdir(parents=True,exist_ok=True)
    write_resources(target)
    for index,doc in enumerate(revisions(),1):
        (target/f"v{index}.json").write_text(json.dumps(doc,ensure_ascii=False,indent=2)+"\n",encoding="utf-8")
