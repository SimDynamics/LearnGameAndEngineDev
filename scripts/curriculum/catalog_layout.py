"""Validate an optional Windows catalogLayout.json and enumerate active lesson files."""
import argparse
import json
import re
from pathlib import Path


class CatalogLayoutError(ValueError):
    pass


def require(condition, message):
    if not condition:
        raise CatalogLayoutError(f"catalogLayout: {message}")


def read_json(path):
    def unique(pairs):
        obj = {}
        for key, value in pairs:
            require(key not in obj, f"clave duplicada {key!r} en {path}")
            obj[key] = value
        return obj

    try:
        return json.loads(path.read_text(encoding="utf-8-sig"), object_pairs_hook=unique)
    except (OSError, UnicodeError, json.JSONDecodeError) as exc:
        raise CatalogLayoutError(f"No se puede leer {path}: {exc}") from exc


def validate_catalog(root, locale):
    """Return current files in study order, or None for a classic indexed catalog."""
    require(locale in ("es", "en", "fr"), "idioma inválido")
    directory = Path(root).absolute() / locale
    manifest = directory / "catalogLayout.json"
    if not manifest.exists():
        return None
    require(manifest.resolve() == directory.resolve() / manifest.name, "manifiesto redirigido")
    catalog = read_json(manifest)
    require(isinstance(catalog, dict) and type(catalog.get("version")) is int and
            catalog["version"] == 1, "versión no admitida")
    levels = ("routes", "courses", "units", "lessons")
    identifier = re.compile(r"[A-Za-z0-9_-]{1,256}")
    ids, available, assets = set(), set(), set()
    paths = []

    def visit(section, depth):
        rows = section.get(levels[depth])
        require(isinstance(rows, list) and 0 < len(rows) <= 10000, f"lista inválida {levels[depth]}")
        for item in rows:
            require(isinstance(item, dict), "entrada inválida")
            key = item.get("id")
            require(isinstance(key, str) and identifier.fullmatch(key), f"identidad inválida {key!r}")
            require(key not in ids and len(ids) < 10000, f"identidad duplicada o límite de entradas en {key}")
            ids.add(key)
            require(isinstance(item.get("title"), str) and item["title"].strip(), f"título vacío en {key}")
            prerequisites = item.get("prerequisites", [])
            require(isinstance(prerequisites, list) and all(isinstance(p, str) for p in prerequisites),
                    f"requisitos inválidos en {key}")
            require(len(prerequisites) == len(set(prerequisites)) and set(prerequisites) <= available,
                    f"requisito duplicado, ausente o posterior en {key}")
            if depth < 3:
                visit(item, depth + 1)
                continue
            require(item.get("domain", "programming") in ("programming", "math_physics"), f"ámbito inválido en {key}")
            asset = item.get("asset")
            require(isinstance(asset, str) and asset.endswith(".json") and
                    all(identifier.fullmatch(part) for part in asset[:-5].split("/")),
                    f"ruta de lección inválida en {key}")
            require(asset.casefold() not in assets, f"recurso duplicado {asset}")
            assets.add(asset.casefold())
            path = directory / asset
            require(path.resolve() == directory.resolve() / asset, f"recurso redirigido {asset}")
            lesson = read_json(path)
            require(isinstance(lesson, dict) and lesson.get("id") == key, f"identidad ajena en {asset}")
            paths.append(path)
            available.add(key)

    visit(catalog, 0)
    successors = catalog.get("successors", {})
    require(isinstance(successors, dict), "successors debe ser un objeto")
    resolved = set(ids)
    for old in successors:
        require(identifier.fullmatch(old) and old not in ids, f"identidad anterior inválida {old}")
        walked = set()
        current = old
        while current not in resolved:
            require(current not in walked, f"ciclo desde {old}")
            walked.add(current)
            require(current in successors and isinstance(successors[current], str), f"destino ausente desde {old}")
            current = successors[current]
        resolved.update(walked)
    return paths


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("--locale", default="es")
    args = parser.parse_args()
    try:
        lessons = validate_catalog(args.root, args.locale)
        print("Catálogo por índices" if lessons is None else f"Lecciones publicadas: {len(lessons)}")
    except ValueError as error:
        parser.exit(1, str(error) + "\n")
