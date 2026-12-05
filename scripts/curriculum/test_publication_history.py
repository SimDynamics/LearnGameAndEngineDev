import json
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
import unittest
from copy import deepcopy

import stable_state_layout as state
from publication_history_fixture import revisions, write_resources
import validar_json_programacion as validator
from unittest.mock import patch


class PublicationHistoryTest(unittest.TestCase):
    def setUp(self):
        self.first,self.second,self.third=revisions()

    def test_direct_and_staged_slots(self):
        state.validate_publication_transition(self.first,self.third)
        legacy=deepcopy(self.first);legacy.pop("stateLayout")
        state.validate_publication_transition(legacy,self.third)
        state.validate_publication_transition(self.first,self.second)
        state.validate_publication_transition(self.second,self.third)
        state.validate_publication_transition(self.third,self.third)
        originals=self.first["stateLayout"]["current"][0]["blocks"]
        for p,page in enumerate(self.third["stateLayout"]["current"]):
            for b,owner in enumerate(page["blocks"]):
                if owner in originals:
                    self.assertEqual(state.validate(self.third)[p,b],(0,originals.index(owner)))
        added=self.third["stateLayout"]["additions"]
        self.assertEqual(added,self.second["stateLayout"]["additions"])
        self.assertEqual(len(added),1)
        self.assertTrue(all("publicationHistory" not in edge["source"]["stateLayout"]
                            for edge in self.third["stateLayout"]["publicationHistory"]))

    def test_reorder_can_split(self):
        ids=self.first["stateLayout"]["current"][0]["blocks"]
        result=state.reorder(self.first,[{"id":"page_0000","blocks":ids[:2]},{"id":"continuacion","blocks":ids[2:]}])
        self.assertEqual(state.validate(result)[1,1],(0,3))
        self.assertEqual(result["pages"][1]["blocks"],self.first["pages"][0]["blocks"][2:])

    def test_add_while_splitting_and_retire_added_block(self):
        ids = self.first["stateLayout"]["current"][0]["blocks"]
        original = {"id":"material","block":{"type":"paragraph","text":"Lee la tabla."},
                    "storage":{"page":3,"block":9},"progressPage":"taller"}
        split = [{"id":"page_0000","blocks":ids[:1]},{"id":"taller","blocks":[*ids[1:],"material"]}]
        added = state.reorder(self.first,split,[original])
        self.assertEqual(state.validate(added)[1,len(ids)-1],(3,9))
        moved = state.reorder(added,list(reversed(split)))
        self.assertEqual(state.validate(moved)[0,len(ids)-1],(3,9))
        edited = deepcopy(moved)
        edited["pages"][0]["blocks"].pop()
        plan = deepcopy(moved["stateLayout"]["current"])
        plan[0]["blocks"].pop()
        retired=state.publication_history.revise(moved,edited,plan,{},{"material":ids[1]},state.state_fingerprint)
        state.validate_publication_transition(self.first,retired)
        state.check_localized_family([retired])
        self.assertEqual(state._all_blocks(retired)["material"],original["block"])

    def test_json_error_names_the_file_and_location(self):
        with TemporaryDirectory() as temporary:
            path=Path(temporary)/"datos.json"
            path.write_text('{\n  "pages": ]\n}',encoding="utf-8")
            with self.assertRaisesRegex(state.LayoutError,r"datos.json, línea 2, columna 12"):
                state.load(path)

    def test_invalid_lineage_and_routes(self):
        for mistake in ("redirect","slot","changed_history","drop_epoch","reuse","invalid_id"):
            with self.subTest(mistake=mistake):
                doc=deepcopy(self.third)
                history=doc["stateLayout"]["publicationHistory"]
                if mistake=="redirect":history[-1]["pageSuccessors"]["page_0000"]="ausente"
                if mistake=="slot":doc["stateLayout"]["additions"][0]["storage"]["block"]+=1
                if mistake=="changed_history":history[0]["source"]["title"]="Otro origen"
                if mistake=="drop_epoch":history.pop(0)
                if mistake=="reuse":doc["stateLayout"]["current"][0]["blocks"].append("block_0000_0004")
                if mistake=="invalid_id": doc["stateLayout"]["current"][0]["id"]="../externo"
                with self.assertRaises((ValueError,KeyError)):
                    state.validate_publication_transition(self.second,doc)

    def test_catalog_relocation_and_ordinary_authoring_entry(self):
        with TemporaryDirectory() as temporary:
            root=Path(temporary)
            def git(*args):
                return subprocess.run(["git",*args],cwd=root,check=True,capture_output=True,text=True).stdout.strip()
            git("init","-q");git("config","user.name","QA");git("config","user.email","qa@example.invalid")
            content=root/state.CONTENT_DIRECTORY
            locale=content/"es";locale.mkdir(parents=True)
            write_resources(content)
            image_owner="block_0000_0006"
            old=state._blocks(self.first)[image_owner];new=state._blocks(self.third)[image_owner]
            self.assertEqual(old["imageId"],new["imageId"])
            for descriptor in (old,new):
                self.assertEqual(state.image_resources.validate_resource(descriptor,content),(80,20))
            self.assertNotEqual((content/old["src"]).read_bytes(),(content/new["src"]).read_bytes())
            def publish(doc,folder):
                relative=f"{folder}/contenido.json"
                course={"id":"inventario","title":"Inventario","units":[{"id":folder,"title":"Unidad","lessons":[
                    {"id":doc["id"],"title":doc["title"],"asset":relative}]}]}
                for previous in locale.glob("*/contenido.json"):previous.unlink()
                target=locale/relative;target.parent.mkdir(exist_ok=True)
                target.write_text(json.dumps(doc,ensure_ascii=False),encoding="utf-8")
                (locale/"catalogLayout.json").write_text(json.dumps({"version":1,"routes":[
                    {"id":"programacion","title":"Programación","courses":[course]}]}),encoding="utf-8")
            publish(self.first,"inicial")
            git("add",".");git("commit","-qm","v1");v1=git("rev-parse","HEAD")
            publish(self.second,"nueva")
            state.check_repository(root,v1)
            git("add",".");git("commit","-qm","v2");v2=git("rev-parse","HEAD")
            publish(self.third,"nueva")
            state.check_repository(root,v2);state.check_repository(root,v1)
            with patch.object(validator,"ROOT",root),patch.object(validator,"CONTENT",locale/"programming/cpp_fundamentals"),patch.object(validator,"ERRORS",[]):
                validator.main(["--base-ref",v1])
            broken=deepcopy(self.third);broken["pages"][0]["blocks"][2]["correctIndex"]=99
            publish(broken,"nueva")
            with patch.object(validator,"ROOT",root),patch.object(validator,"CONTENT",locale/"programming/cpp_fundamentals"),patch.object(validator,"ERRORS",[]) as errors:
                with self.assertRaises(SystemExit): validator.main(["--base-ref",v1])
                self.assertTrue(any("índice de respuesta" in x for x in errors))


if __name__=="__main__":
    unittest.main()
