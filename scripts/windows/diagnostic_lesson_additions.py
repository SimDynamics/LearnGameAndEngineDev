"""Compara el manifiesto de actividades de una lección con el perfil Windows, solo en lectura."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import sys


# Estos límites y tipos pertenecen al formato de native/core/lesson_state.cpp.
MAX_BYTES = 128 * 1024 * 1024
MAX_COUNT = 1_000_000
FIELDS = ("id", "sha256", "storage.page", "storage.block", "progressPage")
WORK = Path(r"E:\Projects\LearnGameAndEngineDev-Work")
UNIT = "edition_es_1__repeticion_y_terminacion"
U4L2 = (Path("app/src/main/assets/content/es/programming/cpp_fundamentals") / UNIT
        / "lesson_for_y_limites_del_recorrido.json")
U4L2_ID = f"cpp_fundamentals__{UNIT}__for_y_limites_del_recorrido"
MAX_REPORTED_ROWS = 10


class Reader:
    def __init__(self, data):
        self.data = data
        self.pos = 0

    def take(self, size):
        if size > len(self.data) - self.pos:
            raise ValueError("Estado incompleto.")
        chunk = self.data[self.pos:self.pos + size]
        self.pos += size
        return chunk

    def number(self):
        return struct.unpack("<Q", self.take(8))[0]

    def count(self):
        n = self.number()
        if n > MAX_COUNT:
            raise ValueError("Demasiadas entradas de estado.")
        return n

    def string(self):
        return self.take(self.number())


def saved_manifest(path, key):
    # StateStore::save añade 64 caracteres hexadecimales a la carga binaria.
    with path.open("rb") as stream:
        file = stream.read(MAX_BYTES + 65)
    if len(file) > MAX_BYTES + 64 or len(file) < 64:
        raise ValueError("Tamaño del estado fuera de los límites.")
    data = memoryview(file)[:-64]
    if hashlib.sha256(data).hexdigest().encode("ascii") != file[-64:]:
        raise ValueError("El SHA-256 del estado no coincide.")

    reader = Reader(data)
    if bytes(reader.string()) != b"LearnGameAndEngineDev.state" or reader.number() != 1:
        raise ValueError("Formato de estado desconocido.")
    manifest = None
    wanted = key.encode("utf-8")
    seen_domains = set()
    for _ in range(reader.count()):
        domain = bytes(reader.string())
        if domain in seen_domains:
            raise ValueError("Dominio de estado duplicado.")
        seen_domains.add(domain)
        seen_keys = set()
        for _ in range(reader.count()):
            name = bytes(reader.string())
            if name in seen_keys:
                raise ValueError("Clave de estado duplicada.")
            seen_keys.add(name)
            tag = reader.number()
            target = domain == b"learning_progress" and name == wanted
            if target and tag != 0:
                raise ValueError("El manifiesto guardado tiene un tipo inesperado.")
            if tag == 0:
                raw = reader.string()
                if target:
                    manifest = json.loads(bytes(raw).decode("utf-8"))
                    if not isinstance(manifest, list):
                        raise ValueError("El manifiesto guardado debe ser una lista.")
            elif tag in (1, 2, 3):
                value = reader.number()
                if tag == 3 and value > 1:
                    raise ValueError("Booleano de estado dañado.")
            elif tag == 4:
                for _ in range(reader.count()):
                    reader.string()
            else:
                raise ValueError("Tipo de estado desconocido.")
    if reader.pos != len(data):
        raise ValueError("Hay datos adicionales al final del estado.")
    return manifest


def describe(field, value):
    # Imprimir solo metadatos con la forma publicada. Un valor de otro tipo
    # podría incluir texto del estudiante y no pertenece a este informe.
    if field in ("storage.page", "storage.block"):
        if type(value) is int and 0 <= value <= MAX_COUNT:
            return str(value)
    elif isinstance(value, str):
        pattern = r"[0-9a-f]{64}" if field == "sha256" else r"[A-Za-z0-9_.-]{1,160}"
        if re.fullmatch(pattern, value):
            return value
    return "<valor no válido>"


def compare(saved, lesson):
    layout = lesson["stateLayout"]
    expected = [[row["id"], row["sha256"], row["storage"]["page"], row["storage"]["block"],
                 row["progressPage"]] for row in layout["additions"]]
    print(f"Lección: {describe('id', lesson['id'])} ({describe('id', layout['locale'])})")
    if saved is None:
        print("El perfil no contiene el manifiesto de actividades de esta lección e idioma.")
        return 2
    print(f"Filas guardadas: {len(saved)}. Filas en el JSON: {len(expected)}.")
    positions = {row[0]: i for i, row in enumerate(expected, start=1)}
    differences = 0
    for i, row in enumerate(saved, start=1):
        current = expected[i - 1] if i <= len(expected) else None
        well_formed = isinstance(row, list) and len(row) == len(FIELDS)
        if current is not None and well_formed:
            # Windows.Data.Json normaliza números JSON equivalentes, y distingue booleanos.
            changed = [field for field, old, new in zip(FIELDS, row, current)
                       if old != new or (type(old) is bool) != (type(new) is bool)]
            if not changed:
                continue
        differences += 1
        if differences > MAX_REPORTED_ROWS:
            continue
        if not well_formed:
            print(f"Fila {i}: estructura distinta de los cinco campos publicados.")
            continue
        if current is None:
            print(f"Fila {i}: excede las {len(expected)} filas del JSON.")
        else:
            print(f"Fila {i}. Campos distintos: {', '.join(changed)}.")
        for label, values in (("Guardado", row), ("JSON", current)):
            if values is not None:
                print(f"  {label}: " + " | ".join(describe(f, v) for f, v in zip(FIELDS, values)))
        if isinstance(row[0], str):
            position = positions.get(row[0])
            if position is None:
                print("  El ID guardado está ausente del JSON.")
            elif position != i:
                print(f"  El JSON contiene el ID guardado en la fila {position}.")
            elif current is not None and row[1] != current[1]:
                for edge in layout.get("editorial", []):
                    if (edge.get("id") == row[0]
                            and row[1] in (edge.get("beforeSha256"), edge.get("afterSha256"))):
                        print("  El historial editorial del mismo ID contiene la huella guardada.")
                        break
    print(f"Filas discrepantes: {differences}.")
    if differences > MAX_REPORTED_ROWS:
        print(f"Se muestran las primeras {MAX_REPORTED_ROWS}.")
    if not differences:
        print("Todas las filas guardadas coinciden, en orden, con el comienzo del manifiesto del JSON.")
    return int(bool(differences))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo", type=Path, default=WORK, help="Directorio de la copia de Work")
    parser.add_argument("--lesson", type=Path, help="JSON local; por defecto, Programación 1 U4L2")
    parser.add_argument("--state", "--estado", type=Path, help="state.bin concreto (por defecto, perfil Work)")
    args = parser.parse_args()
    path = args.state
    if path is None:
        if not os.environ.get("APPDATA"):
            parser.error("Indica el archivo del perfil con --state.")
        path = Path(os.environ["APPDATA"]) / "LearnGameAndEngineDev/Work/state/active/state.bin"
    try:
        asset = args.lesson or args.repo / U4L2
        raw = asset.read_bytes()
        lesson = json.loads(raw.decode("utf-8-sig"))
        layout = lesson["stateLayout"]
        if args.lesson is None and (lesson["id"] != U4L2_ID or layout["locale"] != "es"):
            raise ValueError("La identidad del archivo de U4L2 no corresponde a la edición española.")
        if layout["version"] != 2:
            raise ValueError("La lección necesita un mapa de estado v2.")
        try:
            commit = subprocess.run(["git", "-C", str(asset.parent), "rev-parse", "--verify", "HEAD"],
                                    capture_output=True, timeout=10, check=True).stdout.strip()
        except (OSError, subprocess.SubprocessError):
            commit = b""
        print("Commit local:", commit[:12].decode("ascii") if re.fullmatch(b"[0-9a-f]{40,64}", commit)
              else "(sin dato)")
        print("SHA-256 del JSON local:", hashlib.sha256(raw).hexdigest())
        key = f"lesson_{lesson['id']}_state_additions_v2_{layout['locale']}"
        return compare(saved_manifest(path, key), lesson)
    except FileNotFoundError as error:
        print(f"No se encontró el archivo {Path(error.filename).name}.", file=sys.stderr)
    except (ValueError, UnicodeError) as error:
        print(f"No se pudo completar el diagnóstico ({error}).", file=sys.stderr)
    except (OSError, KeyError, TypeError, AttributeError, RecursionError):
        print("No se pudo leer el estado o la lección con el formato esperado.", file=sys.stderr)
    return 2


if __name__ == "__main__":
    sys.exit(main())
