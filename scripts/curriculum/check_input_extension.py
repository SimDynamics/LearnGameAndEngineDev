"""Exercise the real publication edge on disposable copies, never on student data."""
from copy import deepcopy
import json
from pathlib import Path
import subprocess
import sys
import tempfile

import stable_state_layout as state


def main():
    path = Path(__file__).resolve().parents[2] / "app/src/main/assets/content/es/programming/cpp_fundamentals/edition_es_1__colecciones_y_recorridos/lesson_informes_y_transferencia_de_colecciones.json"
    before = state.parse_json(path.read_text(encoding="utf-8-sig"))
    owners = ("block_0006_0020", "block_0002_0013")
    additions = {}
    for owner in owners:
        cases = state._blocks(before)[owner]["outputCheck"]["cases"]
        case = next(c for c in cases[1:] if c["standardInput"] == "2 1 2")
        additions[owner] = {k: case[k] for k in ("standardInput", "outputs")}
        check = next(c for c in before["compilerInputChecks"] if c["activity"] == owner)
        if len(check["probes"]) == 9 and check["probes"][-1] == additions[owner]:
            check["probes"].pop()
        if len(check["probes"]) != 8:
            raise ValueError("Expected eight original probes for " + owner)
    after = deepcopy(before)
    for owner in owners:
        check = next(c for c in after["compilerInputChecks"] if c["activity"] == owner)
        check["probes"].append(additions[owner])
    # Publish both additions as one revision of the same original document.
    after = state.publication_history.revise(before, after, before["stateLayout"]["current"], {}, {}, state.state_fingerprint)
    state.validate_transition(before, after)
    for change in ("remove", "swap", "input", "output", "policy", "owner", "tenth", "duplicate"):
        bad = deepcopy(after)
        checks = bad["compilerInputChecks"]
        check = next(c for c in checks if c["activity"] == owners[0])
        probes = check["probes"]
        if change == "remove":
            probes.pop(0)
        elif change == "swap":
            probes[0], probes[1] = probes[1], probes[0]
        elif change == "input":
            probes[0]["standardInput"] = "1 46"
        elif change == "output":
            probes[0]["outputs"].reverse()
        elif change == "policy":
            check["allowSameOutput"] = True
        elif change == "owner":
            checks.reverse()
        elif change == "tenth":
            probes.append({"standardInput": "1 47", "outputs": ["other"]})
        else:
            probes[-1] = deepcopy(probes[0])
        try:
            state.validate_transition(before, bad)
        except state.LayoutError:
            continue
        raise AssertionError("Invalid input extension accepted: " + change)
    with tempfile.TemporaryDirectory(dir=Path.cwd(), prefix="input-extension-") as folder:
        for name, doc in (("before", before), ("after", after)):
            (Path(folder) / (name + ".json")).write_bytes(
                json.dumps(doc, ensure_ascii=False).encode("utf-8"))
        subprocess.run([sys.argv[1], "--input-extension", folder], check=True)


if __name__ == "__main__":
    main()
