"""Reproduce the published U3L8 manifests in disposable Windows catalogue fixtures."""
import argparse
from copy import deepcopy
import hashlib
import io
import json
from pathlib import Path
import subprocess
import zipfile

import stable_state_layout as layout

ROOT = Path(__file__).resolve().parents[2]
REVISION = "d440c782d7d0c17027d50ed503521621038e10da"
CONTENT = "app/src/main/assets/content/"
ROUTE = "es/programming/"
COURSE = ROUTE + "cpp_fundamentals/"
UNIT = "edition_es_1__expresiones_y_decisiones"
LESSON = COURSE + UNIT + "/lesson_construir_decisiones_desde_un_problema.json"
PUBLISHED_BLOB = "3fb8afe8652af81fa293c592ccd9f2d3260156f7"
# The locally observed signatures predate the first Git version of these IDs.
# Reconstruct each exact preimage and check it independently of the repair table.
RECOVERED = (
    (35, "u3l8_codigo_vacio_primero", "d9573bef0a5ea866903ddc6ef05d8efa1d8c08c56c55436cb0fda3b6a6748c20"),
    (37, "u3l8_codigo_intervalos_primero", "9e3c2ee3f0667959f84068ce61881275bfb80d9aad409946eee40d6c9139a4c1"),
)


def versions(raw):
    blob = hashlib.sha1(b"blob " + str(len(raw)).encode("ascii") + b"\0" + raw).hexdigest()
    if blob != PUBLISHED_BLOB:
        raise ValueError("The U3L8 lesson differs from its pinned Git publication")
    published = json.loads(raw)
    original = deepcopy(published)
    state = original["stateLayout"]
    identities = state["current"][4]["blocks"]
    archives = []
    for ordinal, identity, recovered_digest in RECOVERED:
        addition = state["additions"][ordinal]
        block = original["pages"][4]["blocks"][identities.index(identity)]
        if addition["id"] != identity or addition["sha256"] != layout.fingerprint(block):
            raise ValueError("Published owner or reading-code fingerprint mismatch")
        archives.append({"id": identity, "publishedBlock": deepcopy(block)})
        line = "    return 0;\n"
        if block["code"].splitlines(keepends=True).count(line) != 2:
            raise ValueError("Expected two complete added return statements")
        block["code"] = "".join(part for part in block["code"].splitlines(keepends=True) if part != line)
        if layout.fingerprint(block) != recovered_digest:
            raise ValueError("The reconstructed example differs from the historical progress fingerprint")
        addition["sha256"] = recovered_digest
    repaired = deepcopy(original)
    repaired["stateLayout"]["readingCodeRecoveries"] = archives
    return published, original, repaired


def documents():
    raw = subprocess.check_output(["git", "show", f"{REVISION}:{CONTENT}{LESSON}"], cwd=ROOT)
    return versions(raw)


def mount(output):
    # The catalogue authenticates a lesson's siblings and parent indexes.
    # Export the active Spanish edition from the same immutable revision.
    specs = [ROUTE + "courses.json", COURSE + "course_cpp_fundamentals.json", COURSE + "edition_es_1__*"]
    packed = subprocess.check_output(["git", "archive", "--format=zip", REVISION, "--",
                                      *(CONTENT + spec for spec in specs)], cwd=ROOT)
    with zipfile.ZipFile(io.BytesIO(packed)) as sources:
        published, original, repaired = versions(sources.read(CONTENT + LESSON))
        layout.validate(published)
        layout.validate(original)
        layout.validate_transition(published, repaired)
        for variant, document in (("published", published), ("original", original), ("repaired", repaired)):
            for entry in sources.infolist():
                if entry.is_dir():
                    continue
                relative = entry.filename.removeprefix(CONTENT)
                path = output / variant / relative
                path.parent.mkdir(parents=True, exist_ok=True)
                if relative == LESSON and variant != "published":
                    path.write_bytes((json.dumps(document, ensure_ascii=False, indent=2) + "\n").encode("utf-8"))
                else:
                    path.write_bytes(sources.read(entry))
    print("U3L8: pinned publication, reconstructed historical manifest and authenticated recovery mounted.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output-dir", type=Path, required=True)
    mount(parser.parse_args().output_dir)
