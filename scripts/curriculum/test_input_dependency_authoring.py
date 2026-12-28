"""Private input sensitivity leaves authored public cases and history intact."""
from copy import deepcopy
import hashlib
import json
from pathlib import Path
import tempfile
import unittest

import input_dependency_fixture_source as fixture
import stable_state_layout as state


def input_fixture():
    return {
        "stateLayout": {"version": 2, "locale": "es",
                        "current": [{"blocks": list(fixture.OWNERS)}]},
        "pages": [{"blocks": [
            {"type": "cpp_compiler", "language": "cpp",
             "initialCode": "#include <iostream>\nint main(){}\n",
             "initialStandardInput": "Rita 4",
             "outputCheck": {"inputComparison": "tokens", "cases": [
                 {"standardInput": "Rita 4", "outputs": ["Rita: 7", "Rita: 7\n"]},
                 {"standardInput": "Leo 2", "outputs": ["Leo: 5", "Leo: 5\n"]},
             ]}},
            {"type": "cpp_compiler", "language": "cpp",
             "initialCode": "#include <iostream>\nint main(){}\n",
             "initialStandardInput": "Iris 4 2",
             "outputCheck": {"inputComparison": "tokens", "cases": [
                 {"standardInput": "Iris 4 2", "outputs": ["Iris: 22", "Iris: 22\n"]},
                 {"standardInput": "Leo 0 4", "outputs": ["Leo: 4", "Leo: 4\n"]},
                 {"standardInput": "Vera 3 1", "outputs": ["Vera: 16", "Vera: 16\n"]},
                 {"standardInput": "Sol 20 4", "outputs": ["Sol: 104", "Sol: 104\n"]},
             ]}},
        ]}],
        "compilerInputChecks": fixture.declarations(),
    }


class InputDependencyAuthoringTests(unittest.TestCase):
    def valid(self, document):
        state._validate_compiler_input_checks(document)

    def rejects(self, document):
        with self.assertRaises(state.LayoutError):
            self.valid(document)

    def test_two_public_batteries_are_untouched_and_optional_inputs_can_be_private(self):
        document = input_fixture()
        before = deepcopy(document)
        self.valid(document)
        self.assertEqual(before, document)
        self.assertEqual([2, 4], [len(b["outputCheck"]["cases"])
                                 for b in document["pages"][0]["blocks"]])
        self.assertEqual("Leo 2", document["compilerInputChecks"][0]["probes"][0]["standardInput"])
        self.assertIn("compilerInputChecks", state.FLOW_FIELDS)

    def test_root_and_probe_schemas_are_exact(self):
        for change in (lambda e: e.update(extra=True),
                       lambda e: e.pop("activity"),
                       lambda e: e.update(activity="missing_editor"),
                       lambda e: e.update(activity="unsafe/owner"),
                       lambda e: e.update(probes={}),
                       lambda e: e["probes"][0].update(extra=True),
                       lambda e: e["probes"][0].pop("outputs"),
                       lambda e: e["probes"][0].pop("standardInput")):
            document = input_fixture()
            change(document["compilerInputChecks"][0])
            self.rejects(document)
        for invalid in (None, {}, [], True):
            document = input_fixture()
            document["compilerInputChecks"] = invalid
            self.rejects(document)
        for field, value in (("version", 1), ("locale", "en")):
            document = input_fixture()
            document["stateLayout"][field] = value
            self.rejects(document)

    def test_only_existing_single_file_output_editors_can_own_checks(self):
        for field, value in (("type", "code"), ("language", "c"), ("initialCode", ""),
                             ("outputCheck", {}), ("compileCheck", {}), ("cmake", {}),
                             ("projectFiles", []), ("sourceFiles", [])):
            document = input_fixture()
            document["pages"][0]["blocks"][0][field] = value
            with self.subTest(field=field):
                self.rejects(document)
        for field, value in (("initialStandardInput", "different"),):
            document = input_fixture()
            document["pages"][0]["blocks"][0][field] = value
            self.rejects(document)
        for field, value in (("exitCode", 1), ("exitCode", True), ("target", "other"),
                             ("standardError", ""), ("standardErrorExact", True)):
            document = input_fixture()
            document["pages"][0]["blocks"][0]["outputCheck"]["cases"][0][field] = value
            self.rejects(document)

    def test_owner_and_probe_counts_are_bounded_without_repeated_owners(self):
        document = input_fixture()
        document["compilerInputChecks"].append(deepcopy(document["compilerInputChecks"][0]))
        self.rejects(document)
        for count in (0, 21):
            document = input_fixture()
            document["compilerInputChecks"][0]["probes"] = [
                {"standardInput": f"Probe {i}", "outputs": [f"Result {i}"]}
                for i in range(count)]
            self.rejects(document)
        document = input_fixture()
        document["compilerInputChecks"][0]["probes"] = [
            {"standardInput": f"Probe {i}", "outputs": [f"Result {i}"]} for i in range(20)]
        self.valid(document)
        template = deepcopy(document["pages"][0]["blocks"][0])
        document["pages"][0]["blocks"] = [deepcopy(template) for _ in range(32)]
        identities = [f"input_owner_{index}" for index in range(32)]
        document["stateLayout"]["current"][0]["blocks"] = identities
        document["compilerInputChecks"] = [
            {"activity": identity, "probes": [{"standardInput": "Leo 2", "outputs": ["Leo: 5"]}]}
            for identity in identities]
        self.valid(document)
        document["compilerInputChecks"].append({"activity": "thirty_third", "probes": []})
        self.rejects(document)

    def test_inputs_use_exact_bytes_or_the_six_ascii_token_separators(self):
        for value in ("Rita 4", " \tRita\r\n4\v\f", "Leo\t2\r\n"):
            document = input_fixture()
            document["compilerInputChecks"][0]["probes"][1]["standardInput"] = value
            self.rejects(document)
        document = input_fixture()
        document["compilerInputChecks"][0]["probes"][1]["standardInput"] = "Rita\u00a04"
        self.valid(document)  # NBSP is data, not a C++ token separator.
        document["pages"][0]["blocks"][0]["outputCheck"]["inputComparison"] = "exact"
        document["compilerInputChecks"][0]["probes"][1]["standardInput"] = "Rita\t4"
        self.valid(document)
        document["compilerInputChecks"][0]["probes"][2]["standardInput"] = "Rita\t4"
        self.rejects(document)
        document = input_fixture()
        document["pages"][0]["blocks"][0]["outputCheck"]["inputComparison"] = "unicode_tokens"
        self.rejects(document)

    def test_inputs_and_outputs_are_strict_strings_with_utf8_byte_limits(self):
        for field in ("standardInput", "outputs"):
            for value in (False, 4, None, {}, [], "\x00", "x" * 4097, "é" * 2049):
                document = input_fixture()
                probe = document["compilerInputChecks"][0]["probes"][0]
                probe[field] = [value] if field == "outputs" else value
                with self.subTest(field=field, value=str(value)[:24]):
                    self.rejects(document)
            for value in ("", "x" * 4096, "é" * 2048):
                document = input_fixture()
                probe = document["compilerInputChecks"][0]["probes"][0]
                probe[field] = [value] if field == "outputs" else value
                self.valid(document)

    def test_outputs_distinguish_the_first_case_and_only_normalize_crlf(self):
        for outputs in ([], ["a", "b", "c", "d", "e"], "different",
                        ["Rita: 7"], ["Rita: 7\r\n"], ["x", "x"], ["x\n", "x\r\n"]):
            document = input_fixture()
            document["compilerInputChecks"][0]["probes"][0]["outputs"] = outputs
            self.rejects(document)
        document = input_fixture()
        document["compilerInputChecks"][0]["probes"][0]["outputs"] = ["x", "x\n", "x\r", " x"]
        self.valid(document)

    def test_same_output_requires_explicit_true_without_changing_the_document(self):
        document = input_fixture()
        check = document["compilerInputChecks"][0]
        check["allowSameOutput"] = True
        check["probes"][0]["outputs"] = ["Rita: 7", "Rita: 7\r\n"]
        before = deepcopy(document)
        self.valid(document)
        self.assertEqual(before, document)
        del check["allowSameOutput"]
        self.rejects(document)

    def test_same_output_option_does_not_require_an_invariant_probe(self):
        document = input_fixture()
        document["compilerInputChecks"][0]["allowSameOutput"] = True
        self.valid(document)  # An explicitly selected mode can contain only contrasts.

    def test_same_output_option_rejects_false_and_non_boolean_values(self):
        for value in (False, None, 0, 1, "true", "false", [], {}):
            document = input_fixture()
            document["compilerInputChecks"][0]["allowSameOutput"] = value
            with self.subTest(value=value):
                self.rejects(document)

    def test_same_output_plan_needs_a_wholly_disjoint_probe(self):
        for alternatives in (["Rita: 7"], ["Rita: 7\r\n"],
                             ["Rita: 7", "different"], ["different", "Rita: 7\r\n"]):
            document = input_fixture()
            check = document["compilerInputChecks"][0]
            check["allowSameOutput"] = True
            for probe in check["probes"]:
                probe["outputs"] = list(alternatives)
            with self.subTest(alternatives=alternatives):
                self.rejects(document)
                check["probes"][-1]["outputs"] = ["different", "different\n"]
                self.valid(document)

    def test_same_output_mode_preserves_exact_output_and_input_guards(self):
        for change in (
            lambda c: c.update(probes=[]),
            lambda c: c.update(probes=[{"standardInput": f"Probe {i}", "outputs": ["x"]}
                                       for i in range(21)]),
            lambda c: c["probes"][0].update(outputs=["Rita: 7\n", "Rita: 7\r\n"]),
            lambda c: c["probes"][0].update(outputs=["a", "b", "c", "d", "e"]),
            lambda c: c["probes"][0].update(outputs=["é" * 2049]),
            lambda c: c["probes"][0].update(outputs=["\x00"]),
            lambda c: c["probes"][0].update(standardInput="Rita\t4\r\n"),
            lambda c: c["probes"][1].update(standardInput=c["probes"][0]["standardInput"]),
            lambda c: c["probes"][0].update(standardInput="é" * 2049),
        ):
            document = input_fixture()
            check = document["compilerInputChecks"][0]
            check["allowSameOutput"] = True
            change(check)
            self.rejects(document)

    def test_same_output_flag_cannot_be_duplicated_in_raw_json(self):
        document = input_fixture()
        document["compilerInputChecks"][0]["allowSameOutput"] = True
        raw = json.dumps(document, ensure_ascii=False, separators=(",", ":"))
        for duplicate in ("true", "false", "null"):
            with self.subTest(duplicate=duplicate):
                invalid = raw.replace('"allowSameOutput":true',
                                      '"allowSameOutput":' + duplicate + ',"allowSameOutput":true', 1)
                with self.assertRaises((state.LayoutError, ValueError)):
                    state.parse_json(invalid)

    def test_an_owner_cannot_share_another_private_runtime_goal(self):
        for key in ("compilerLocalIntChecks", "compilerLocalStringChecks", "compilerWorkflowChecks",
                    "compilerRuntimeChecks", "compilerNamedRuleChecks", "compilerOpenBatteryChecks",
                    "compilerReductionChecks", "compilerCmakeGraphChecks", "compilerDualInterfaceChecks"):
            document = input_fixture()
            document[key] = [{"activity": fixture.OWNERS[0]}]
            with self.subTest(root=key):
                self.rejects(document)

    def test_raw_duplicate_fields_are_rejected_before_schema_interpretation(self):
        raw = json.dumps(input_fixture(), ensure_ascii=False, separators=(",", ":"))
        for old, new in (
            ('"compilerInputChecks":', '"compilerInputChecks":[],"compilerInputChecks":'),
            ('"activity":"' + fixture.OWNERS[0] + '"',
             '"activity":"wrong","activity":"' + fixture.OWNERS[0] + '"'),
            ('"standardInput":"Leo 2","outputs":',
             '"standardInput":"wrong","standardInput":"Leo 2","outputs":'),
            ('"outputs":["Leo: 5","Leo: 5\\n"]',
             '"outputs":["wrong"],"outputs":["Leo: 5","Leo: 5\\n"]'),
        ):
            self.assertIn(old, raw)
            with self.assertRaises((state.LayoutError, ValueError)):
                state.parse_json(raw.replace(old, new, 1))

    def test_authentic_u2l9_preserves_all_editors_history_and_stable_addresses(self):
        before, after = fixture.published_pair()
        self.assertEqual(state.validate(before), state.validate(after))
        for key in before:
            self.assertEqual(before[key], after[key], key)
        blocks = state._blocks(before)
        self.assertEqual([2, 4], [len(blocks[owner]["outputCheck"]["cases"])
                                 for owner in fixture.OWNERS])
        self.assertEqual(fixture.declarations(), after["compilerInputChecks"])
        self.assertEqual("14cbc928ef6925ced0d72e4a1e453765575164369ee0bd36bcfa80bf9d930a54",
                         hashlib.sha256(blocks["block_0007_0001"]["code"].encode()).hexdigest())
        self.assertEqual("3a8116f693d93843a03cde6ec26126e31cc95cf4e866d6e38f5b9511d2830425",
                         hashlib.sha256(blocks["block_0010_0001"]["code"].encode()).hexdigest())
        state.validate_transition(before, after)

    def test_authored_input_contract_is_append_only(self):
        before, after = fixture.published_pair()
        for change in (lambda doc: doc.pop("compilerInputChecks"),
                       lambda doc: doc.update(compilerInputChecks=[]),
                       lambda doc: doc["compilerInputChecks"].reverse(),
                       lambda doc: doc["compilerInputChecks"][0]["probes"].reverse(),
                       lambda doc: doc["compilerInputChecks"][0].update(allowSameOutput=True),
                       lambda doc: doc["compilerInputChecks"][0]["probes"][0].update(standardInput="Leo 3"),
                       lambda doc: doc["compilerInputChecks"][0]["probes"][0].update(outputs=["Leo: 6"])):
            altered = deepcopy(after)
            change(altered)
            with self.assertRaises(state.LayoutError):
                state.validate_transition(after, altered)
        partial = deepcopy(before)
        partial["compilerInputChecks"] = fixture.declarations()[:1]
        state.validate_transition(before, partial)
        state.validate_transition(partial, after)

    def test_batched_and_successive_private_extensions(self):
        _, original = fixture.published_pair()
        original["compilerInputChecks"][0]["allowSameOutput"] = True

        def grow(document, sizes):
            updated = deepcopy(document)
            for check, size in zip(updated["compilerInputChecks"], sizes):
                for i in range(len(check["probes"]), size):
                    check["probes"].append({"standardInput": f"Extra {i}", "outputs": [f"Result {i}"]})
            state.validate_transition(document, updated)
            return updated

        start = grow(original, (6, 7))
        batch = grow(start, (8, 9))
        middle = grow(start, (7, 8))
        self.assertEqual(batch, grow(middle, (8, 9)))
        final = grow(batch, (10, 10))
        state.validate_transition(start, final)
        for change in (lambda c: c.pop("allowSameOutput"),
                       lambda c: c["probes"].pop(2),
                       lambda c: c["probes"].reverse(),
                       lambda c: c["probes"][6].update(outputs=["changed"])):
            altered = deepcopy(final)
            change(altered["compilerInputChecks"][0])
            with self.assertRaises(state.LayoutError):
                state.validate_transition(batch, altered)

    def test_published_same_output_mode_and_probes_are_immutable(self):
        before, after = fixture.published_pair()
        after["compilerInputChecks"][0]["allowSameOutput"] = True
        state.validate_transition(before, after)
        for change in (lambda c: c.pop("allowSameOutput"),
                       lambda c: c.update(allowSameOutput=False),
                       lambda c: c["probes"][0].update(outputs=["Rita: 7"]),
                       lambda c: c["probes"].insert(0, {"standardInput": "Nora 2", "outputs": ["Nora: 5"]})):
            altered = deepcopy(after)
            change(altered["compilerInputChecks"][0])
            with self.assertRaises(state.LayoutError):
                state.validate_transition(after, altered)

    def test_export_is_exact_repeatable_and_refuses_conflicting_files(self):
        authentic = fixture.published_bytes()
        self.assertEqual(fixture.PUBLISHED_SHA256, hashlib.sha256(authentic).hexdigest())
        with self.assertRaises(ValueError):
            fixture.verify_published_bytes(authentic + b" ")
        with tempfile.TemporaryDirectory(prefix="lgaed-input-qa-") as temp:
            output = Path(temp)
            manifest = fixture.export(output)
            self.assertEqual(authentic, (output / "before.json").read_bytes())
            contents = json.loads(manifest.read_text(encoding="utf-8"))
            self.assertEqual(list(fixture.OWNERS), contents["activities"])
            for name, digest in contents["files"].items():
                self.assertEqual(digest, hashlib.sha256((output / name).read_bytes()).hexdigest())
            timestamps = {p.name: p.stat().st_mtime_ns for p in output.iterdir()}
            fixture.export(output)
            self.assertEqual(timestamps, {p.name: p.stat().st_mtime_ns for p in output.iterdir()})
            (output / "after.json").write_bytes(b"existing QA")
            with self.assertRaises(FileExistsError):
                fixture.export(output)
            self.assertEqual(b"existing QA", (output / "after.json").read_bytes())
            self.assertEqual(authentic, (output / "before.json").read_bytes())


class ExtendedInputDependencyAuthoringTests(unittest.TestCase):
    def test_three_exact_main_sources_keep_every_old_field_and_other_owners(self):
        self.assertEqual("2ca32b2337178d1effa3a2c81759e2493cd746d0", fixture.EXTENDED_COMMIT)
        self.assertEqual(("u2l10", "u3l1", "u3l2"), tuple(fixture.EXTENDED_PUBLICATIONS))
        for name, source in fixture.EXTENDED_PUBLICATIONS.items():
            with self.subTest(lesson=name):
                before, after = fixture.extended_pair(name)
                self.assertEqual(state.validate(before), state.validate(after))
                self.assertTrue(before["compilerPuzzlesRequired"])
                self.assertEqual(set(before) | {"compilerInputChecks"}, set(after))
                for key in before:
                    self.assertEqual(before[key], after[key], key)
                self.assertEqual([source["activity"]],
                                 [entry["activity"] for entry in after["compilerInputChecks"]])
                blocks = state._blocks(before)
                self.assertEqual(source["referenceSha256"],
                                 hashlib.sha256(blocks[source["reference"]]["code"].encode()).hexdigest())
                references = [entry for entry in before["referenceAfter"]
                              if entry["activity"] == source["activity"]]
                self.assertEqual(1, len(references))
                self.assertIn(source["reference"], references[0]["blocks"])
                self.assertEqual(before.get("compilerLocalIntChecks"), after.get("compilerLocalIntChecks"))
                self.assertTrue(all(entry["activity"] != source["activity"]
                                    for entry in after.get("compilerLocalIntChecks", [])))

    def test_private_oracles_cover_independent_inputs_and_the_requested_optional_cases(self):
        for name, source in fixture.EXTENDED_PUBLICATIONS.items():
            declaration = fixture.extended_declarations(name)[0]
            self.assertEqual({"activity", "probes"}, set(declaration))
            public = source["publicCases"]
            probes = declaration["probes"]
            self.assertEqual({"u2l10": 3, "u3l1": 2, "u3l2": 4}[name], len(probes))
            for stdin, expected in (*public, *source["privateCases"]):
                values = tuple(map(int, stdin.split()))
                if name == "u2l10":
                    initial, returned, borrowed = values
                    computed = f"Inicio: {initial}\nAhora: {initial + returned - borrowed}"
                elif name == "u3l1":
                    initial, spent, bonus = values
                    computed = f"Puntos: {(initial - spent) * 2 + bonus}"
                else:
                    amount, capacity = values
                    self.assertGreater(capacity, 0)
                    computed = f"Bandejas completas: {amount // capacity}\nSobrantes: {amount % capacity}"
                self.assertEqual(computed, expected, (name, stdin))
            for probe, (_, expected) in zip(probes, source["privateCases"]):
                self.assertEqual({"standardInput", "outputs"}, set(probe))
                self.assertEqual([expected, expected + "\n"], probe["outputs"])
            if name == "u2l10":
                initial = tuple(map(int, public[0][0].split()))
                changed = []
                for probe in probes:
                    values = tuple(map(int, probe["standardInput"].split()))
                    indices = [i for i, (left, right) in enumerate(zip(initial, values)) if left != right]
                    self.assertEqual(1, len(indices))
                    changed.extend(indices)
                self.assertEqual([0, 1, 2], changed)
            else:
                self.assertEqual([stdin for stdin, _ in public[1:]],
                                 [probe["standardInput"] for probe in probes])

    def test_pinned_main_bytes_reject_corruption_and_another_lesson(self):
        authentic = {name: fixture.extended_published_bytes(name)
                     for name in fixture.EXTENDED_PUBLICATIONS}
        for name, payload in authentic.items():
            self.assertEqual(payload, fixture.verify_extended_bytes(name, payload))
            with self.assertRaises(ValueError):
                fixture.verify_extended_bytes(name, payload + b"\n")
            other = next(value for key, value in authentic.items() if key != name)
            with self.assertRaises(ValueError):
                fixture.verify_extended_bytes(name, other)

    def test_new_private_contract_stays_append_only_and_cannot_borrow_another_owner(self):
        for name, source in fixture.EXTENDED_PUBLICATIONS.items():
            before, after = fixture.extended_pair(name)
            for mutate in (lambda doc: doc.pop("compilerInputChecks"),
                           lambda doc: doc["compilerInputChecks"][0]["probes"].reverse(),
                           lambda doc: doc["compilerInputChecks"][0]["probes"][0].update(outputs=["fixed report"])):
                changed = deepcopy(after)
                mutate(changed)
                with self.subTest(lesson=name), self.assertRaises(state.LayoutError):
                    state.validate_transition(after, changed)
            if before.get("compilerLocalIntChecks"):
                changed = deepcopy(after)
                changed["compilerInputChecks"][0]["activity"] = before["compilerLocalIntChecks"][0]["activity"]
                with self.assertRaises(state.LayoutError):
                    state.validate_transition(before, changed)
            self.assertEqual(source["activity"], after["compilerInputChecks"][0]["activity"])

    def test_extended_export_is_exact_repeatable_and_preflights_all_three_destinations(self):
        with tempfile.TemporaryDirectory(prefix="lgaed-extended-input-qa-") as temp:
            output = Path(temp) / "export"
            self.assertEqual(output.resolve(), fixture.export_extended(output))
            for name, source in fixture.EXTENDED_PUBLICATIONS.items():
                folder = output / name
                self.assertEqual(fixture.extended_published_bytes(name), (folder / "before.json").read_bytes())
                manifest = json.loads((folder / "manifest.json").read_text(encoding="utf-8"))
                self.assertEqual(fixture.EXTENDED_COMMIT, manifest["publishedCommit"])
                self.assertEqual(source["path"], manifest["publishedPath"])
                self.assertEqual([source["activity"]], manifest["activities"])
                self.assertEqual(source["reference"], manifest["reference"])
                self.assertEqual(source["referenceSha256"], manifest["referenceSha256"])
                for filename, digest in manifest["files"].items():
                    self.assertEqual(digest, hashlib.sha256((folder / filename).read_bytes()).hexdigest())
            paths = tuple(output.glob("*/*.json"))
            self.assertEqual(9, len(paths))
            stamps = {path: (path.stat().st_mtime_ns, path.read_bytes()) for path in paths}
            fixture.export_extended(output)
            self.assertEqual(stamps, {path: (path.stat().st_mtime_ns, path.read_bytes()) for path in paths})

            conflict = Path(temp) / "conflict"
            (conflict / "u3l2").mkdir(parents=True)
            existing = conflict / "u3l2" / "after.json"
            existing.write_bytes(b"existing QA")
            with self.assertRaises(FileExistsError):
                fixture.export_extended(conflict)
            self.assertFalse((conflict / "u2l10").exists())
            self.assertFalse((conflict / "u3l1").exists())
            self.assertEqual(b"existing QA", existing.read_bytes())



    def test_u6l3_exact_private_extensions_and_independent_objectives(self):
        from publication_history_fixture import u6l3_published, u6l3_reworded
        before = u6l3_published("previous")
        published = u6l3_published("published")
        state.validate_transition(before, published)
        current = deepcopy(before)
        plans = {c["activity"]: c for c in current["compilerInputChecks"]}
        blocks = state._blocks(before)
        for owner, page in (("block_0005_0019", 6), ("block_0006_0022", 7)):
            check = plans[owner]
            existing = {int(p["standardInput"]) for p in check["probes"]}
            first = int(blocks[owner]["outputCheck"]["cases"][0]["standardInput"])
            for n in range(-10, 11):
                if n == first or n in existing:
                    continue
                if page == 6:
                    output = str(max(2, min(6, n)))
                else:
                    v = max(0, min(5, n))
                    output = ("Ajustado\n" if v != n else "") + f"Volumen: {v}"
                check["probes"].append({"standardInput": str(n), "outputs": [output, output+"\n"]})
            self.assertEqual(20, len(check["probes"]))
        plans["block_0005_0019"]["inputLimits"] = [2, 6]
        plans["block_0006_0022"]["inputLimits"] = [0, 5]
        grown = state.publication_history.revise(
            before, current, before["stateLayout"]["current"], {}, {}, state.state_fingerprint)
        state.validate_transition(before, grown)
        original_probes = deepcopy(grown["compilerInputChecks"])
        current = deepcopy(grown)
        plans = {c["activity"]: c for c in current["compilerInputChecks"]}
        plans["block_0002_0029"]["earlyReturns"] = ["avisarSiTermino"]
        plans["block_0006_0022"]["earlyReturns"] = ["avisarCambio"]
        plans["block_0006_0022"]["functionCases"] = [
            {"function": "cambioVolumen", "arguments": [2, 2], "expected": False},
            {"function": "cambioVolumen", "arguments": [2, 3], "expected": True}]
        final = state.publication_history.revise(
            grown, current, grown["stateLayout"]["current"], {}, {}, state.state_fingerprint)
        state.validate_transition(grown, final)
        # The independently constructed requirements must coincide with the
        # actual published procedures, never with an inferred active lesson.
        self.assertEqual(final["compilerInputChecks"], published["compilerInputChecks"])
        later = u6l3_reworded(published)
        state.validate_transition(published, later)
        self.assertEqual(published["compilerInputChecks"], later["compilerInputChecks"])
        self.assertEqual(original_probes,
            [{k:v for k,v in c.items() if k not in ("functionCases", "earlyReturns")}
             for c in final["compilerInputChecks"]])
        for modify in (
            lambda c: c["functionCases"][0].update(expected=True),
            lambda c: c.pop("earlyReturns"),
            lambda c: c["probes"].reverse(),
        ):
            altered = deepcopy(final)
            target = next(c for c in altered["compilerInputChecks"] if c["activity"]=="block_0006_0022")
            modify(target)
            with self.assertRaises((state.LayoutError, ValueError)):
                revised = state.publication_history.revise(
                    final, altered, final["stateLayout"]["current"], {}, {}, state.state_fingerprint)
                state.validate_transition(final, revised)
        for modify in (
            lambda c: c["inputLimits"].reverse(),
            lambda c: c["functionCases"][0].update(arguments=[True, 2]),
            lambda c: c["functionCases"][0].update(function="main"),
            lambda c: c["functionCases"].append(deepcopy(c["functionCases"][0])),
            lambda c: c["earlyReturns"].append("avisarCambio"),
        ):
            altered = deepcopy(final)
            target = next(c for c in altered["compilerInputChecks"] if c["activity"]=="block_0006_0022")
            modify(target)
            with self.assertRaises(state.LayoutError):
                state._validate_compiler_input_checks(altered)

if __name__ == "__main__":
    unittest.main()
