"""A three-publication course lesson for Python authoring and Win32 profile tests."""
from copy import deepcopy
import json
import hashlib
from pathlib import Path
import sys
import struct
import zlib

import course_edition
import exact_math_json
import publication_history
import stable_state_layout as state
from format_batch_history import Publication, publication_bytes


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


def choice_revisions():
    """Old positional reorder, explicit adoption, then removal and regrading."""
    raw = {"id": "qa_identidades_opciones", "title": "Colores",
           "pages": [{"blocks": [{"type": "multiple_choice", "question": "¿Qué color es azul?",
                                  "options": ["Azul", "Roja", "Verde"], "correctIndex": 0,
                                  "explanation": "Selecciona el color solicitado."}]}]}
    first = state.prepare_v2(raw, "es", {"es": raw})
    def revise(previous, fields):
        source = deepcopy(previous)
        source["pages"][0]["blocks"][0].update(fields)
        return publication_history.revise(previous, source, previous["stateLayout"]["current"], {}, {}, state.state_fingerprint)
    second = revise(first, {"options": ["Roja", "Verde", "Azul"], "correctIndex": 2})
    third = revise(second, {"options": ["Caja azul", "Caja verde", "Caja roja"],
                           "optionIds": ["legacy_option_2", "legacy_option_1", "legacy_option_0"], "correctIndex": 0})
    fourth = revise(third, {"question": "¿Qué caja es verde?",
                           "options": ["La caja de color verde", "La caja de color azul", "La caja amarilla"],
                           "optionIds": ["legacy_option_1", "legacy_option_2", "amarilla"], "correctIndex": 0})
    for before, after in zip((first, second, third), (second, third, fourth)):
        state.validate_publication_transition(before, after)
    state.validate_publication_transition(first, fourth)
    reused = revise(fourth, {"optionIds": ["legacy_option_1", "legacy_option_2", "legacy_option_0"]})
    return first, second, third, fourth, reused


U4L10_ASSET = (Path(__file__).resolve().parents[2] /
    "app/src/main/assets/content/es/programming/cpp_fundamentals/edition_es_1__repeticion_y_terminacion/lesson_construir_un_proceso_de_recarga.json")


def u4l10_choice_revisions():
    """QA-only rewordings/permutations of every currently authored U4L10 quiz."""
    first = state.load(U4L10_ASSET)
    state.validate(first)
    def revise(previous, prefix):
        source = deepcopy(previous)
        fields = source.get("textSemantics", {}).get("fields", [])
        changed = 0
        for page, layout in zip(source["pages"], source["stateLayout"]["current"]):
            for block, owner in zip(page["blocks"], layout["blocks"]):
                if block["type"] != "multiple_choice":
                    continue
                options = block["options"]
                ids = block.get("optionIds", [publication_history.legacy_option_id(i) for i in range(len(options))])
                # A rotation moves every original index, not just a distractor.
                order = list(range(1, len(options))) + [0]
                block["options"] = [prefix + options[i] for i in order]
                block["optionIds"] = [ids[i] for i in order]
                block["correctIndex"] = order.index(block["correctIndex"])
                if isinstance(block.get("reviewFeedback"), list):
                    block["reviewFeedback"] = [block["reviewFeedback"][i] for i in order]
                for field in fields:
                    if field["block"] != owner:
                        continue
                    path = field["path"].split("/")
                    if len(path) != 3 or path[1] not in {"options", "reviewFeedback"}:
                        continue
                    index = order.index(int(path[2]))
                    field["path"] = f"/{path[1]}/{index}"
                    if path[1] == "options":
                        units = len(prefix.encode("utf-16-le")) // 2
                        for span in field["spans"]:
                            span["start"] += units
                            span["end"] += units
                    field["sourceSha256"] = hashlib.sha256(block[path[1]][index].encode("utf-8")).hexdigest()
                changed += 1
        assert changed >= 4, "The reported U4L10 needs its four published choice exercises"
        result = publication_history.revise(previous, source, source["stateLayout"]["current"], {}, {}, state.state_fingerprint)
        state.validate_publication_transition(previous, result)
        return result
    second = revise(first, "Se propone: ")
    third = revise(second, "Alternativa: ")
    state.validate_publication_transition(first, third)
    return first, second, third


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


# The previous exercise, format-only proposal, and separately published
# procedural requirements must never be inferred from mutable lesson bytes.
# These two complete publications are byte-pinned, including their journals.
U6L3_PATH = ("app/src/main/assets/content/es/programming/cpp_fundamentals/"
             "edition_es_1__funciones_y_contratos/lesson_retorno_y_caminos.json")
U6L3_PUBLICATIONS = {
    "previous": Publication("60f788048b94b242e1dde11fdcdaaf156630301b",
                           "ed436df09cae6ed7af0f837984323f4aac3cf902cc029b938e7d2165198e9b92"),
    "published": Publication("de2d751c88b5dbc489d4c5b776b4672b7358af08",
                            "21914b3711569df8de68728d2039de7d083146762b7da8902609e2328cbce3cf"),
}


def u6l3_published(name):
    root = Path(__file__).resolve().parents[2]
    return state.parse_json(publication_bytes(root, U6L3_PATH, U6L3_PUBLICATIONS[name]).decode("utf-8-sig"))


def u6l3_reworded(previous):
    draft = deepcopy(previous)
    # A separate public reading change exercises one more publication edge,
    # with semantic text descriptors updated from their own original bytes.
    draft["title"] += " (QA nueva revision)"
    for index, field in enumerate(draft["textSemantics"].get("rootFields", [])):
        if field.get("path") == "/title" and "block" not in field:
            draft["textSemantics"]["rootFields"][index] = state.text_semantics.make_root_field(draft, "/title", field["spans"])
    revised = publication_history.revise(previous, draft, previous["stateLayout"]["current"], {}, {}, state.state_fingerprint)
    state.validate_publication_transition(previous, revised)
    return revised


def u6l3_format_revisions():
    original = u6l3_published("previous")
    draft = deepcopy(original)
    block = state._blocks(draft)["block_0002_0029"]
    source = block["initialCode"]
    first = "// Termina la llamada.\n"
    second = "// Muestra el aviso y pasa al siguiente rengl\u00f3n.\n"
    assert source.count(first) == source.count(second) == 1
    block["initialCode"] = source.replace(first, first + "        \n").replace(second, second + "    \n")
    # Change a separate public reading field on the same publication edge.
    draft["title"] += " (QA)"
    for index, field in enumerate(draft["textSemantics"].get("rootFields", [])):
        if field.get("path") == "/title" and "block" not in field:
            draft["textSemantics"]["rootFields"][index] = state.text_semantics.make_root_field(draft, "/title", field["spans"])
    revised = publication_history.revise(original, draft, draft["stateLayout"]["current"], {}, {}, state.state_fingerprint)
    state.validate_publication_transition(original, revised)
    return original, revised

if __name__ == "__main__":
    target=Path(sys.argv[1]);target.mkdir(parents=True,exist_ok=True)
    write_resources(target)
    published = u6l3_published("published")
    for name, doc in (("published", published), ("reworded", u6l3_reworded(published))):
        (target/f"u6l3-{name}.json").write_text(exact_math_json.dumps(doc,indent=2)+"\n",encoding="utf-8")
    for index, doc in enumerate(u6l3_format_revisions(), 1):
        (target/f"u6l3-format-v{index}.json").write_text(exact_math_json.dumps(doc,indent=2)+"\n",encoding="utf-8")
    for index,doc in enumerate(revisions(),1):
        (target/f"v{index}.json").write_text(json.dumps(doc,ensure_ascii=False,indent=2)+"\n",encoding="utf-8")
    choices = choice_revisions()
    for index,doc in enumerate(choices[:4],1):
        (target/f"choice-v{index}.json").write_text(exact_math_json.dumps(doc,indent=2)+"\n",encoding="utf-8")
    (target/"choice-reused.json").write_text(exact_math_json.dumps(choices[4],indent=2)+"\n",encoding="utf-8")
    for index,doc in enumerate(u4l10_choice_revisions(),1):
        (target/f"u4l10-choice-v{index}.json").write_text(exact_math_json.dumps(doc,indent=2)+"\n",encoding="utf-8")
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
