import json
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
import unittest
from copy import deepcopy

import stable_state_layout as state
from publication_history_fixture import revisions, write_resources, choice_revisions, u4l10_choice_revisions, u6l3_format_revisions, u6l3_published, u6l3_reworded
import validar_json_programacion as validator
from unittest.mock import patch


class PublicationHistoryTest(unittest.TestCase):
    def setUp(self):
        self.first,self.second,self.third=revisions()

    def test_u6l3_format_with_general_publication(self):
        before, after = u6l3_format_revisions()
        self.assertEqual(state.validate(before), state.validate(after))
        owner = "block_0002_0029"
        archive = after["stateLayout"]["sourceFormatRevisions"][-1]
        self.assertEqual(archive, {"id": owner, "block": state._blocks(before)[owner]})
        self.assertNotEqual(state._blocks(after)[owner]["initialCode"], archive["block"]["initialCode"])
        for change in ("executable", "archive", "duplicate"):
            wrong = deepcopy(after)
            if change == "executable":
                block = state._blocks(wrong)[owner]
                block["initialCode"] = block["initialCode"].replace("pendientes != 0", "pendientes == 0")
            elif change == "archive":
                wrong["stateLayout"]["sourceFormatRevisions"][-1]["block"]["initialCode"] += "\n"
            else:
                wrong["stateLayout"]["sourceFormatRevisions"].append(deepcopy(archive))
            with self.subTest(change=change), self.assertRaises(ValueError):
                state.validate(wrong)

    def test_u6l3_published_and_later_revision_keep_original_contract(self):
        before, spaced = u6l3_format_revisions()
        current = u6l3_published("published")
        revised = u6l3_reworded(current)
        owner = "block_0002_0029"
        original = state._blocks(before)[owner]
        self.assertEqual(state._blocks(current)[owner], state._blocks(spaced)[owner])
        self.assertEqual(state._blocks(revised)[owner], state._blocks(current)[owner])
        self.assertEqual(before["compilerInputChecks"], spaced["compilerInputChecks"])
        self.assertNotEqual(spaced["compilerInputChecks"], current["compilerInputChecks"])
        self.assertEqual(current["compilerInputChecks"], revised["compilerInputChecks"])
        for document in (spaced, current, revised):
            state.validate_publication_transition(before, document)
            self.assertEqual(state.validate(before), state.validate(document))
            archives = {item["id"]: item["block"] for item in document["stateLayout"]["sourceFormatRevisions"]}
            self.assertEqual(archives[owner], original)
        state.validate_publication_transition(current, revised)
        # An active copy someone later edits cannot be used to authenticate a
        # false formatting archive or reinterpret a private execution result.
        tampered = deepcopy(revised)
        block = state._blocks(tampered)[owner]
        block["initialCode"] = block["initialCode"].replace("pendientes != 0", "pendientes == 0")
        # The archive's original edge authenticates the source. To test a
        # forged format claim, mutate the published snapshot of that edge.
        tampered["stateLayout"]["publicationHistory"][-1]["source"] = deepcopy(tampered)
        tampered["stateLayout"]["publicationHistory"][-1]["source"]["stateLayout"].pop("publicationHistory")
        with self.assertRaises(ValueError):
            state.validate(tampered)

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

    def test_explicit_option_ids_across_rewrites_moves_and_removal(self):
        first, second, third, fourth, reused = choice_revisions()
        for before, after in ((first, third), (first, fourth), (second, fourth), (third, fourth)):
            state.validate_publication_transition(before, after)
        with self.assertRaisesRegex(ValueError, "optionIds retirado"):
            state.validate(reused)
        for bad in (None, [], ["a", "a", "b"], ["a", "b", "../c"],
                    ["a", "b"], [1, "b", "c"], ["legacy_option_99", "a", "b"]):
            broken = deepcopy(third)
            block = broken["pages"][0]["blocks"][0]
            if bad is None:
                # Dropping IDs after adoption, not before the first declaration.
                broken = deepcopy(fourth)
                broken["pages"][0]["blocks"][0].pop("optionIds")
            else:
                block["optionIds"] = bad
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                state.validate(broken)

    def test_u4l10_all_published_choices_reword_and_reorder(self):
        first, second, third = u4l10_choice_revisions()
        for before, after in ((first, second), (second, third), (first, third)):
            state.validate_publication_transition(before, after)
            originals = state._blocks(before)
            revised = state._blocks(after)
            for owner, block in originals.items():
                if block["type"] != "multiple_choice":
                    self.assertEqual(block, revised[owner])
                    continue
                other = revised[owner]
                identities = block.get("optionIds", [state.publication_history.legacy_option_id(i)
                                                       for i in range(len(block["options"]))])
                self.assertEqual(identities[block["correctIndex"]], other["optionIds"][other["correctIndex"]])
                self.assertEqual(set(identities), set(other["optionIds"]))
                self.assertTrue(set(block["options"]).isdisjoint(other["options"]))

    def test_authoring_preserves_exact_math_numbers_across_three_files(self):
        import sys
        import exact_math_json
        original = '''{"id":"medidas","title":"Medidas","pages":[{"blocks":[{
            "type":"math_puzzle","id":"valor","prompt":"Escribe las medidas.",
            "responses":[{"id":"medidas","type":"math_multi_input","fields":[
                {"id":"longitud","type":"numeric"},{"id":"total","type":"numeric"}],
                "validator":{"type":"fields","fields":{
                  "longitud":{"type":"numeric","expected":0.1234567890123456789012300},
                  "total":{"type":"numeric","expected":9007199254740993}},"tolerance":1.00e-35}}],
            "feedback":{"correct":"Bien","incorrect":"Intenta otra vez"}
        }]}]}'''
        with TemporaryDirectory() as directory:
            root=Path(directory)
            source=root/"original.json"
            source.write_text(original,encoding="utf-8")
            first=state.load(source)
            first=state.prepare_v2(first,"es",{"es":first})
            previous=root/"v1.json"
            previous.write_text(exact_math_json.dumps(first,indent=2),encoding="utf-8")
            script=str(Path(state.__file__).resolve())
            for version in (2,3):
                authored=state.load(previous)
                authored["title"]=f"Medidas, edición {version}"
                if version==3:
                    block=authored["pages"][0]["blocks"][0]
                    field=block["responses"][0]["validator"]["fields"]["longitud"]
                    field["expected"]=exact_math_json.MathNumber("0.1234567890123456789012301")
                draft=root/"editada.json"
                draft.write_text(exact_math_json.dumps(authored,indent=2),encoding="utf-8")
                output=root/f"v{version}.json"
                subprocess.run([sys.executable,script,"revise",str(draft),"--previous",str(previous),
                                "--output",str(output)],check=True,capture_output=True)
                subprocess.run([sys.executable,script,"check",str(output),"--previous",str(previous)],
                               check=True,capture_output=True)
                previous=output
            text=previous.read_text(encoding="utf-8")
            self.assertEqual(text.count("0.1234567890123456789012300"),2)
            self.assertEqual(text.count("0.1234567890123456789012301"),1)
            self.assertEqual(text.count("1.00e-35"),3)
            self.assertEqual(text.count("9007199254740993"),3)
            third=state.parse_json(text)
            state.validate_publication_transition(first,third)
            second=state.load(root/"v2.json")
            changed=state.parse_json(text.replace("1.00e-35","1.0e-35"))
            with self.assertRaisesRegex(ValueError,"publicación exacta"):
                state.validate_publication_transition(second,changed)

    def test_reading_fixture_does_not_bypass_required_compiler(self):
        for version,document in enumerate((self.first,self.second,self.third),1):
            table_count=0
            for page in document["pages"]:
                pending_compiler=False
                for block in page["blocks"]:
                    if block["type"]=="cpp_compiler":
                        pending_compiler=True
                    if block["type"] in {"paragraph","code","simulation","image"}:
                        self.assertFalse(pending_compiler,
                            "The QA reading material must precede its pending compiler")
                    if block["type"]=="simulation":
                        table_count+=1
                        self.assertEqual(len(block["simulation"]["columns"]),2 if version==1 else 3)
            self.assertEqual(table_count,1)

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
                if mistake=="reuse":doc["stateLayout"]["current"][0]["blocks"].append("block_0000_0003")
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
            image_owner="block_0000_0005"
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
