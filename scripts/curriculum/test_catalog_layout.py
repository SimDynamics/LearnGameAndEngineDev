import copy
import json
import tempfile
import unittest
from pathlib import Path

from catalog_layout import CatalogLayoutError, validate_catalog


class PublishedCatalogTests(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name)
        self.locale = self.root / "es"
        self.locale.mkdir()
        self.lessons = [{"id": key, "title": key, "asset": key + ".json"}
                        for key in ("intro", "cajas")]
        for item in self.lessons:
            (self.locale / item["asset"]).write_text(json.dumps({"id": item["id"]}), encoding="utf-8")
        self.units = [{"id": "inicial", "title": "Introducción", "lessons": self.lessons}]
        self.manifest = {"version": 1, "routes": [{"id": "ruta", "title": "Ruta", "courses": [
            {"id": "curso", "title": "Curso", "units": self.units}]}]}

    def read(self, manifest):
        (self.locale / "catalogLayout.json").write_text(json.dumps(manifest), encoding="utf-8")
        return [file.name for file in validate_catalog(self.root, "es")]

    def test_moved_lesson_has_one_owner(self):
        self.assertIsNone(validate_catalog(self.root, "es"))
        self.assertEqual(self.read(self.manifest), ["intro.json", "cajas.json"])
        moved = self.lessons.pop()
        moved.update(title="Las cajas", prerequisites=["intro"])
        self.units.append({"id": "taller", "title": "Taller", "lessons": [moved]})
        self.assertEqual(self.read(self.manifest), ["intro.json", "cajas.json"])
        self.units[1]["id"] = "practica"
        moved["asset"] = "inventario.json"
        (self.locale / "cajas.json").rename(self.locale / moved["asset"])
        self.manifest["successors"] = {"taller": "practica", "antiguo": "taller"}
        self.assertEqual(self.read(self.manifest), ["intro.json", "inventario.json"])

    def test_invalid_ownership_order_and_successors(self):
        for change, error in (
            (lambda manifest, lessons: lessons[0].update(prerequisites=["cajas"]), "requisito"),
            (lambda manifest, lessons: lessons[1].update(id="intro"), "duplicada"),
            (lambda manifest, lessons: lessons[1].update(asset="intro.json"), "duplicado"),
            (lambda manifest, lessons: lessons[0].update(asset="../otra.json"), "ruta de lección"),
            (lambda manifest, lessons: lessons[0].update(id="ajena"), "identidad ajena"),
            (lambda manifest, lessons: manifest.update(successors={"x": "y", "y": "x"}), "ciclo"),
            (lambda manifest, lessons: manifest.update(successors={"x": "desaparecida"}), "destino ausente"),
        ):
            with self.subTest(error=error):
                manifest = copy.deepcopy(self.manifest)
                change(manifest, manifest["routes"][0]["courses"][0]["units"][0]["lessons"])
                with self.assertRaisesRegex(CatalogLayoutError, error):
                    self.read(manifest)
