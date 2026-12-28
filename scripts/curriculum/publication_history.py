"""Author and verify successive revisions of an existing Windows lesson.

Each edge keeps the previous document, without recursively copying the journal.
Page and block successor maps describe resumptions. They never share response slots.
"""
from copy import deepcopy
import exact_math_json
import code_format_compat as code_format
import re

FIELD = "publicationHistory"


def require(value, message):
    if not value:
        raise ValueError(message)


def option_ids(block):
    """Validate the optional, authored identity list; None means legacy."""
    if "optionIds" not in block:
        return None
    ids = block["optionIds"]
    require(block.get("type") == "multiple_choice", "optionIds requiere multiple_choice")
    options = block.get("options")
    require(isinstance(options, list) and isinstance(ids, list) and bool(ids)
            and len(ids) == len(options)
            and all(isinstance(i, str) and re.fullmatch(r"[A-Za-z0-9_-]{1,128}", i) for i in ids)
            and len(set(ids)) == len(ids),
            "optionIds debe identificar todas las opciones con IDs válidos y únicos")
    return ids


def legacy_option_id(index):
    return f"legacy_option_{index}"


def observe_option_history(histories, blocks):
    """Check each exact source snapshot, including the first ID adoption."""
    for owner, (_, block) in blocks.items():
        ids = option_ids(block)
        choice = block.get("type") == "multiple_choice"
        if not choice and owner not in histories:
            continue
        history = histories.setdefault(owner, {"explicit": False, "legacy": None, "active": set(), "seen": set()})
        if not choice:
            history["active"] = set()
            history["legacy"] = None
            continue
        if ids is None:
            require(not history["explicit"], f"{owner}: optionIds publicado no puede desaparecer")
            history["legacy"] = len(block["options"])
            continue
        if not history["explicit"] and history["legacy"] is not None:
            history["active"] = {legacy_option_id(i) for i in range(history["legacy"])}
            history["seen"].update(history["active"])
        for identity in ids:
            require(identity in history["active"] or identity not in history["seen"],
                    f"{owner}: no se puede reutilizar un optionIds retirado")
            require(not identity.startswith("legacy_option_") or identity in history["active"],
                    f"{owner}: identidad de opción ajena a la publicación anterior")
        history["explicit"] = True
        history["legacy"] = None
        history["active"] = set(ids)
        history["seen"].update(ids)


def published(document):
    result = deepcopy(document)
    result["stateLayout"].pop(FIELD, None)
    return result


def inventory(document):
    pages = document.get("pages")
    layout = document["stateLayout"].get("current")
    require(isinstance(pages, list) and 0 < len(pages) <= 2048 and isinstance(layout, list)
            and len(layout) == len(pages), "El mapa de páginas no coincide con el documento")
    page_ids, blocks = [], {}
    def identity(value):
        require(isinstance(value, str) and re.fullmatch(r"[A-Za-z0-9_-]{1,128}", value),
                "Identidad curricular vacía o inválida")
        return value
    for page, record in zip(pages, layout):
        require(isinstance(page, dict) and isinstance(record, dict) and set(record) == {"id","blocks"},
                "Página o registro de identidades inválido")
        page_id = identity(record["id"])
        require(page_id not in page_ids, f"Página repetida: {page_id}")
        page_ids.append(page_id)
        ids, values = record["blocks"], page.get("blocks")
        require(isinstance(ids, list) and isinstance(values, list) and len(ids) == len(values) and values,
                f"La página {page_id} necesita un ID por bloque")
        for name, block in zip(ids, values):
            name = identity(name)
            require(name not in blocks and isinstance(block, dict) and isinstance(block.get("type"),str),
                    f"Bloque duplicado o sin tipo: {name}")
            option_ids(block)
            blocks[name] = (page_id, block)
    require(len(blocks) <= 100000, "Demasiados bloques curriculares")
    return page_ids, blocks


def successors(mapping, old, new, level):
    require(isinstance(mapping, dict) and set(mapping) == set(old) - set(new),
            f"Cada {level} retirado necesita un sucesor explícito, una sola vez")
    require(all(isinstance(v, str) and v in new for v in mapping.values()),
            f"El sucesor de {level} debe estar activo en la revisión siguiente")


def stable_meta(document):
    return {key: value for key, value in document["stateLayout"].items()
            if key not in {"current", "additions", "sourceFormatRevisions", FIELD}}


def check_edge(old, new, edge, pages_seen, blocks_seen, slots, fingerprint):
    require(isinstance(edge,dict) and set(edge) == {"source","pageSuccessors","blockSuccessors"},
            "Una revisión necesita su fuente y sus dos mapas de sucesión")
    require(FIELD not in old["stateLayout"] and old.get("id") == new.get("id")
            and old.get("courseEdition")==new.get("courseEdition") and stable_meta(old) == stable_meta(new), "La revisión cambió el propietario o el origen de su historial")
    old_pages, old_blocks = inventory(old)
    pages, blocks = inventory(new)
    old_formats = old["stateLayout"].get("sourceFormatRevisions", [])
    formats = new["stateLayout"].get("sourceFormatRevisions", [])
    require(isinstance(formats, list) and len(formats) <= 100000
            and formats[:len(old_formats)] == old_formats,
            "Published source-format archives must remain an exact prefix")
    formatted = {item["id"] for item in old_formats}
    for item in formats[len(old_formats):]:
        require(isinstance(item, dict) and set(item) == {"id", "block"}
                and item["id"] in old_blocks and item["id"] in blocks
                and item["id"] not in formatted,
                "Invalid or duplicate source-format archive owner")
        owner = item["id"]
        previous = old_blocks[owner][1]
        current = blocks[owner][1]
        require(exact_math_json.same_publication(item["block"], previous)
                and code_format.require_source_lexical(previous, current)
                and exact_math_json.same_publication(code_format.source_projection(current, previous), previous),
                "A publication format archive must preserve the complete previous response contract")
        formatted.add(owner)
    successors(edge["pageSuccessors"], old_pages, pages, "página")
    successors(edge["blockSuccessors"], old_blocks, blocks, "bloque")
    require(not ((set(pages) - set(old_pages)) & pages_seen), "No se puede reciclar una identidad de página retirada")
    new_ids = set(blocks) - set(old_blocks)
    require(not (new_ids & blocks_seen), "No se puede reciclar una identidad de bloque retirada")
    old_add = old["stateLayout"]["additions"]
    additions = new["stateLayout"]["additions"]
    require(isinstance(additions,list) and additions[:len(old_add)] == old_add,
            "Se alteraron las direcciones de trabajo publicadas")
    delta = additions[len(old_add):]
    require(all(isinstance(a,dict) and set(a)=={"id","sha256","storage","progressPage"} for a in delta)
            and len(delta)==len(new_ids) and {a["id"] for a in delta}==new_ids,
            "Cada bloque nuevo necesita exactamente una dirección de almacenamiento")
    reserved = max(len(family["origin"]) for family in old["stateLayout"]["family"].values())
    for a in delta:
        slot = a["storage"]
        require(isinstance(slot,dict) and set(slot)=={"page","block"} and type(slot["page"]) is int
                and type(slot["block"]) is int and reserved<=slot["page"]<=1000000 and 0<=slot["block"]<=100000
                and (slot["page"],slot["block"]) not in slots, "Dirección nueva inválida o reutilizada")
        page, block = blocks[a["id"]]
        require(a["progressPage"]==page and a["sha256"]==fingerprint(block),
                "La dirección nueva no pertenece al bloque declarado")
        slots.add((slot["page"],slot["block"]))
    pages_seen.update(pages)
    blocks_seen.update(blocks)


def validate(document, validate_baseline, state_fingerprint):
    layout = document["stateLayout"]
    history = layout[FIELD]
    require(isinstance(history,list) and 0 < len(history) <= 2048, "Historial de publicación vacío o excesivo")
    sources = []
    for edge in history:
        require(isinstance(edge,dict) and isinstance(edge.get("source"),dict) and
                isinstance(edge["source"].get("stateLayout"),dict) and
                edge["source"]["stateLayout"].get("version")==2 and FIELD not in edge["source"]["stateLayout"],
                "Cada época necesita un documento anterior v2 sin historial anidado")
        sources.append(edge["source"])
    first = sources[0]
    validate_baseline(first)
    initial = first["stateLayout"]
    page_ids = {p["id"] for p in initial["origin"]}
    owners = {b["id"]:(p,n) for p, page in enumerate(initial["origin"]) for n,b in enumerate(page["blocks"])}
    old_ids = set(owners) | {a["id"] for a in initial["additions"]}
    slots = {(a["storage"]["page"],a["storage"]["block"]) for a in initial["additions"]}
    option_history = {}
    observe_option_history(option_history, inventory(first)[1])
    for old,new,edge in zip(sources, sources[1:]+[document],history):
        check_edge(old,new,edge,page_ids,old_ids,slots,state_fingerprint)
        observe_option_history(option_history, inventory(new)[1])
    owners.update({a["id"]:(a["storage"]["page"],a["storage"]["block"]) for a in layout["additions"]})
    return {(p,b):owners[name] for p,page in enumerate(layout["current"]) for b,name in enumerate(page["blocks"])}


def transition(previous,current):
    history = current["stateLayout"][FIELD]
    old = previous["stateLayout"].get(FIELD,[])
    if exact_math_json.same_publication(current, previous):
        return
    require(len(history)>len(old) and exact_math_json.same_publication(history[:len(old)], old)
            and exact_math_json.same_publication(history[len(old)]["source"], published(previous)),
            "La revisión debe derivar de la publicación exacta y conservar sus revisiones previas")


def revise(previous, authored, plan, page_successors, block_successors, state_fingerprint):
    require(previous.get("stateLayout",{}).get("version")==2, "Prepare primero el origen publicado con stateLayout v2")
    result = deepcopy(authored)
    # The original authenticated edition copy is retained in its first snapshot.
    result.pop("courseEditionSource", None)
    meta = result["stateLayout"] = deepcopy(previous["stateLayout"])
    meta["current"] = deepcopy(plan)
    pages, blocks = inventory(result)
    _, old_blocks = inventory(previous)
    # The exact predecessor of an unchanged evaluation may be recorded even
    # when other blocks on this publication edge change their content.
    recorded = {item["id"] for item in meta.get("sourceFormatRevisions", [])}
    for name, (_, block) in blocks.items():
        if name in recorded or name not in old_blocks:
            continue
        before = old_blocks[name][1]
        try:
            compatible = (code_format.require_source_lexical(before, block)
                          and exact_math_json.same_publication(code_format.source_projection(block, before), before))
        except code_format.SourceFormatError:
            compatible = False
        if compatible:
            meta.setdefault("sourceFormatRevisions", []).append({"id": name, "block": deepcopy(before)})
    reserved = max(len(family["origin"]) for family in meta["family"].values())
    occupied = {(a["storage"]["page"],a["storage"]["block"]) for a in meta["additions"]}
    index = 0
    for name,(page,block) in blocks.items():
        if name in old_blocks:
            continue
        while (reserved + index//100001,index%100001) in occupied:
            index+=1
        p,b = reserved+index//100001,index%100001
        meta["additions"].append({"id":name,"sha256":state_fingerprint(block),"progressPage":page,
                                  "storage":{"page":p,"block":b}})
        index+=1
    edge = {"source":published(previous),"pageSuccessors":deepcopy(page_successors),"blockSuccessors":deepcopy(block_successors)}
    meta.setdefault(FIELD,[]).append(edge)
    return result
