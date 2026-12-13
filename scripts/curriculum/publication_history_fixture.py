"""A three-publication course lesson for Python authoring and Win32 profile tests."""
from copy import deepcopy
import json
from pathlib import Path
import sys
import struct
import zlib

import course_edition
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
        # Keep the reading material before the required, intentionally
        # uncompleted compiler. Opening a saved draft must never unlock
        # material after an editor without a valid completion receipt.
        {"type":"code","language":"cpp","code":"int piezas = 2;"},
        table,
        {"type":"image","imageId":"capacidad","src":"images/cajas/inicial/capacidad.png",
         "alt":"Dos casillas azules.","caption":"Capacidad de la caja azul."},
        {"type":"cpp_compiler","language":"cpp","initialCode":"int main() { return 0; }"}]}]}
    first = state.prepare_v2(start,"es",{"es":start})
    source = deepcopy(first)
    blocks = source["pages"][0]["blocks"]
    blocks[0]["text"]="Consulta la capacidad y el color de cada caja."
    blocks[3]["code"]="int piezas{2};"
    model=blocks[4]["simulation"]
    model["columns"]=[{"id":"piezas","header":"Cantidad"},{"id":"caja","header":"Color"},{"id":"zona","header":"Zona"}]
    model["rows"]=[{"id":"roja","cells":["5","Roja","B"]},{"id":"azul","cells":["2","Azul","A"]}]
    blocks[5].update(src="images/cajas/revisada/capacidad.png",alt="Cinco casillas rojas.",
                     caption="Capacidad de la caja roja.")
    source["title"]="Inventario de cajas"
    source["pages"]=[{"blocks":[blocks[0],blocks[3],blocks[4],blocks[5]]},
                     {"blocks":[blocks[1],blocks[2],
                      {"type":"paragraph","text":"Ahora prueba tu programa."},blocks[6]]}]
    ids=first["stateLayout"]["current"][0]["blocks"]
    split=[{"id":"page_0000","blocks":[ids[0],ids[3],ids[4],ids[5]]},
           {"id":"page_split","blocks":[ids[1],ids[2],"lectura_nueva",ids[6]]}]
    second=publication_history.revise(first,source,split,{},{},state.state_fingerprint)
    state.validate_transition(first,second)
    source=deepcopy(second)
    left,right=(p["blocks"] for p in source["pages"])
    right[0].update(question="¿Qué caja tiene cinco piezas?",correctIndex=1)
    right[1].update(question="Escribe la unidad con letras.",answers=["uno"])
    source["pages"]=[{"blocks":[left[0],left[2],right[0],right[1],left[3],right[2],right[3]]}]
    merged=[{"id":"page_split","blocks":[ids[0],ids[4],ids[1],ids[2],ids[5],"lectura_nueva",ids[6]]}]
    third=publication_history.revise(second,source,merged,{"page_0000":"page_split"},{ids[3]:ids[4]},state.state_fingerprint)
    state.validate_transition(second,third)
    return first,second,third


def math_revisions():
    def measurement(name, expected):
        return {"type": "math_puzzle", "id": name, "prompt": "Escribe la medida.",
                "responses": [{"id": "medida", "type": "math_multi_input",
                               "fields": [{"id": "valor", "type": "numeric"}],
                               "validator": {"type": "fields", "fields": {"valor": {
                                   "type": "numeric", "expected": expected, "tolerance": 0.125}}}}]}

    # Reusing a historical public puzzle ID must not authenticate different criteria.
    known_puzzle = ("cpp_fundamentals__datos_propios_y_estado_valido__"
                    "construir_y_comprobar_un_modelo_de_pedidos__reglas_de_los_caminos_publicos")
    block = measurement(known_puzzle, 0.125)
    raw = {"id": "qa_medidas__inicio__medir", "title": "Medidas", "pages": [{"blocks": [block]}]}
    first = state.prepare_v2(raw, "es", {"es": raw})
    source = deepcopy(first)
    source["pages"][0]["blocks"] = [measurement(known_puzzle, 9007199254740992),
                                    measurement("medida_adicional", 0.0625)]
    plan = deepcopy(first["stateLayout"]["current"])
    plan[0]["blocks"].append("otra_medida")
    second = publication_history.revise(first, source, plan, {}, {}, state.state_fingerprint)
    source = deepcopy(second)
    source["pages"][0]["blocks"][0] = measurement(known_puzzle, 9007199254740993)
    third = publication_history.revise(second, source, plan, {}, {}, state.state_fingerprint)
    state.validate_publication_transition(first, third)
    return first, second, third


if __name__ == "__main__":
    target=Path(sys.argv[1]);target.mkdir(parents=True,exist_ok=True)
    write_resources(target)
    for index,doc in enumerate(revisions(),1):
        (target/f"v{index}.json").write_text(json.dumps(doc,ensure_ascii=False,indent=2)+"\n",encoding="utf-8")
    math_versions = math_revisions()
    for index,doc in enumerate(math_versions,1):
        (target/f"math-v{index}.json").write_text(json.dumps(doc,ensure_ascii=False,indent=2)+"\n",encoding="utf-8")
    baseline = math_versions[0]
    copy = {key: value for key, value in baseline.items() if key != "stateLayout"}
    copy["id"] = "qa_medidas__edition_es_1__inicio__medir"
    descriptor = {"version": 1, "courseId": "qa_medidas", "locale": "es", "id": "medidas", "generation": 1}
    copied = course_edition.prepare_edition_lesson(copy, descriptor, source_document=baseline,
        source_path="app/src/main/assets/content/es/math_physics/qa_medidas/inicio/lesson_medir.json")
    (target/"math-copy.json").write_text(json.dumps(copied, ensure_ascii=False, indent=2)+"\n", encoding="utf-8")
    next_copy = deepcopy(copied)
    criterion = next_copy["pages"][0]["blocks"][0]["responses"][0]["validator"]["fields"]["valor"]
    criterion["expected"] = 9007199254740993
    upgraded = publication_history.revise(copied, next_copy, copied["stateLayout"]["current"], {}, {}, state.state_fingerprint)
    state.validate_publication_transition(copied, upgraded)
    (target/"math-copy-update.json").write_text(json.dumps(upgraded, ensure_ascii=False, indent=2)+"\n", encoding="utf-8")
