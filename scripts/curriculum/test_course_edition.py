"""Focused Windows authoring/publication checks for explicit course editions.

No student profile, existing course asset or remote service is modified.
Temporary fixture trees are created under the caller's QA working directory.
"""
from copy import deepcopy
from importlib import util
import json
import os
from pathlib import Path
import tempfile
from types import SimpleNamespace
import unittest
from unittest import mock

SCRIPT = Path(__file__).with_name("course_edition.py")
SPEC = util.spec_from_file_location("edition_authoring", SCRIPT)
edition = util.module_from_spec(SPEC)
SPEC.loader.exec_module(edition)
state = edition._state_module()
CONTENT = edition.CONTENT_DIRECTORY
COURSE = "qa_edition"
# Both the low-level JSON loader and the indexed edition guard reject links.
# Their wording may differ, but neither permits a symbolic resource.
SYMLINK_REJECTION = r"symbolic (?:alias|links)"


def descriptor(generation=1, *, course=COURSE, locale="es"):
    return {"version": 1, "courseId": course, "locale": locale,
            "id": f"qa-edition-{generation}", "generation": generation}


def lesson_source(value, *, answer=0):
    return {"id": edition.unit_prefix(value) + "inicio__primera", "title": "Primera lección",
            "pages": [{"blocks": [{"type": "paragraph", "text": "Una explicación nueva."}]},
                      {"blocks": [{"type": "multiple_choice", "id": "elegir",
                                   "question": "Elige la respuesta actual.", "options": ["A", "B"],
                                   "correctIndex": answer, "explanation": "La respuesta indicada."}]}]}


def current_documents(value=None):
    if value is None:
        course_id, locale, suffix = COURSE, "es", "original"
        unit_id = course_id + "__" + suffix
        lesson = {"id": unit_id + "__primera", "title": "Primera lección",
                  "pages": [{"blocks": [{"type": "multiple_choice", "id": "anterior",
                                        "question": "Objetivo anterior", "options": ["Sí", "No"],
                                        "correctIndex": 0, "explanation": "Sí."}]}]}
    else:
        course_id, locale = value["courseId"], value["locale"]
        unit_id = edition.unit_prefix(value) + "inicio"
        suffix = unit_id[len(course_id) + 2:]
        lesson = edition.prepare_edition_lesson(lesson_source(value, answer=value["generation"] % 2), value)
    course = {"id": course_id, "title": "Curso de comprobación",
              "units": [{"id": unit_id, "number": 1, "title": "Inicio"}]}
    unit = {"courseId": course_id, "unitId": unit_id, "title": "Inicio",
            "lessons": [{"id": lesson["id"], "number": 1, "title": lesson["title"]}]}
    if value is not None:
        course["courseEdition"] = deepcopy(value)
        unit["courseEdition"] = deepcopy(value)
    prefix = f"{CONTENT}/{locale}/programming/{course_id}"
    return {f"{prefix}/course_{course_id}.json": course,
            f"{prefix}/{suffix}/unit_{suffix}.json": unit,
            f"{prefix}/{suffix}/lesson_primera.json": lesson}


def encoded(documents):
    return {path: (json.dumps(document, ensure_ascii=False, indent=2) + "\n").encode("utf-8")
            for path, document in documents.items()}


def first_delivery(document):
    relative = f'{CONTENT}/es/programming/{COURSE}/edition_es_1__inicio/lesson_primera.json'
    family = relative.removeprefix(CONTENT + "/es/")
    state._validate_family_baseline(Path.cwd(), "0" * 40, family, [(relative, document)],
                                    set(), {}, {document["id"]: {family}})


class CourseEditionAuthoringTest(unittest.TestCase):
    def check_tree(self, prior, current):
        before = encoded(prior)
        with tempfile.TemporaryDirectory(prefix="course-edition-qa-", dir=Path.cwd()) as temporary:
            root = Path(temporary)
            for relative, raw in encoded(current).items():
                path = root / relative
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(raw)
            with mock.patch.object(edition, "published_content_paths", return_value=set(before)), \
                    mock.patch.object(edition, "_git_bytes", side_effect=lambda _, __, path: before[path]):
                result = edition.check_repository(root, "0" * 40)
            actual = {path.relative_to(root).as_posix(): path.read_bytes()
                      for path in root.rglob("*.json")}
            self.assertEqual(encoded(current), actual, "The read-only publication gate changed source files")
            return result

    def test_source_is_a_literal_new_family_without_legacy_maps(self):
        value = descriptor()
        source = lesson_source(value)
        source["pages"][1]["blocks"] = [{"type": "cpp_compiler", "initialCode": "int main() {}",
                                        "outputCheck": {"cases": [{"standardInput": "", "outputs": [""]}]}}]
        source["referenceAfter"] = [{"activity": "block_0001_0000", "blocks": ["block_0002_0000"]}]
        source["pages"].append({"blocks": [{"type": "paragraph", "text": "La comparación posterior."}]})
        original = deepcopy(source)
        prepared = edition.prepare_edition_lesson(source, value)
        self.assertEqual(original, source)
        self.assertEqual({"es"}, set(prepared["stateLayout"]["family"]))
        self.assertEqual([], prepared["stateLayout"]["additions"])
        self.assertEqual([], prepared["stateLayout"]["editorial"])
        self.assertEqual("page_0000", prepared["stateLayout"]["current"][0]["id"])
        self.assertEqual(["block_0002_0000"], prepared["stateLayout"]["current"][2]["blocks"])
        first_delivery(prepared)
        state.validate(prepared)
        with self.assertRaisesRegex(ValueError, "earlier stateLayout"):
            edition.prepare_edition_lesson(prepared, value)

    def test_first_family_rejects_a_forged_source_digest(self):
        prepared = edition.prepare_edition_lesson(lesson_source(descriptor()), descriptor())
        prepared["stateLayout"]["family"]["es"]["sha256"] = "0" * 64
        with self.assertRaisesRegex(ValueError, "exact delivered source"):
            first_delivery(prepared)

    def test_legacy_to_first_edition_keeps_other_locales_courses_and_old_assets(self):
        old = current_documents()
        other = current_documents(descriptor(course="qa_other"))
        # A pre-existing independent edition is not part of this reset.
        translations = {}
        for locale in ("en", "fr"):
            for path, document in current_documents().items():
                translations[path.replace("/es/", f"/{locale}/")] = deepcopy(document)
        prior = {**old, **translations, **other}
        after = {**deepcopy(prior), **current_documents(descriptor())}
        result = self.check_tree(prior, after)
        self.assertEqual([f"{CONTENT}/es/programming/{COURSE}/course_{COURSE}.json"],
                         result["course_edition_boundaries"])
        self.assertEqual(4, len(result["active_edition_resources"]))
        for path, document in prior.items():
            if not path.endswith(f"/{COURSE}/course_{COURSE}.json") or "/es/" not in path:
                self.assertEqual(document, after[path])

    def test_second_edition_keeps_the_entire_first_edition_outside_active_references(self):
        first = {**current_documents(), **current_documents(descriptor())}
        second = {**deepcopy(first), **current_documents(descriptor(2))}
        result = self.check_tree(first, second)
        self.assertEqual(1, len(result["course_edition_boundaries"]))
        self.assertTrue(all("/edition_es_2__" in path for path in result["active_edition_resources"]))
        self.assertTrue(any("/edition_es_1__" in path for path in second))
        self.check_tree(second, deepcopy(second))  # Reopening is not another reset.

    def test_active_edition_titles_numbers_and_index_fields_match_real_resources(self):
        prior = current_documents()
        current = {**deepcopy(prior), **current_documents(descriptor())}
        self.check_tree(prior, current)
        prefix = f"{CONTENT}/es/programming/{COURSE}"
        course_path = f"{prefix}/course_{COURSE}.json"
        unit_path = next(path for path in current if "/edition_es_1__" in path and "/unit_" in path)
        lesson_path = next(path for path in current if "/edition_es_1__" in path and "/lesson_" in path)
        mutations = {
            "course title blank": (course_path, "title", " "),
            "course unit title mismatch": (course_path, "units_title", "Título equivocado"),
            "unit lesson title mismatch": (unit_path, "lessons_title", "Título equivocado"),
            "unit title mismatch": (unit_path, "title", "Título equivocado"),
            "lesson title mismatch": (lesson_path, "title", "Título equivocado"),
            "unit position gap": (course_path, "units_number", 2),
            "lesson position zero": (unit_path, "lessons_number", 0),
            "boolean position": (unit_path, "lessons_number", True),
            "floating position": (course_path, "units_number", 1.0),
            "extra unit index field": (course_path, "units_unreviewed", False),
            "extra lesson index field": (unit_path, "lessons_unreviewed", False),
        }
        for name, (path, field, value) in mutations.items():
            with self.subTest(case=name):
                altered = deepcopy(current)
                if "_" in field:
                    collection, key = field.split("_", 1)
                    altered[path][collection][0][key] = value
                else:
                    altered[path][field] = value
                with self.assertRaises(edition.CourseEditionError):
                    self.check_tree(prior, altered)

    def test_rollback_skips_reuse_and_removal_are_rejected(self):
        previous = next(document for path, document in current_documents(descriptor(2)).items()
                        if "/course_" in path)
        for value in (descriptor(1), descriptor(4), dict(descriptor(2), id="renamed"),
                      dict(descriptor(3), id=descriptor(2)["id"])):
            current = dict(previous, courseEdition=value)
            with self.subTest(value=value), self.assertRaises(ValueError):
                edition.validate_transition(previous, current)
        no_edition = {key: value for key, value in previous.items() if key != "courseEdition"}
        with self.assertRaisesRegex(ValueError, "cannot be removed"):
            edition.validate_transition(previous, no_edition)
        self.assertFalse(edition.validate_transition(previous, deepcopy(previous)))

    def test_index_only_activation_cannot_reuse_legacy_units(self):
        prior = current_documents()
        current = deepcopy(prior)
        course = current[f"{CONTENT}/es/programming/{COURSE}/course_{COURSE}.json"]
        course["courseEdition"] = descriptor()
        with self.assertRaisesRegex(ValueError, "new course/locale/generation namespace"):
            self.check_tree(prior, current)

    def test_mixed_descriptors_missing_maps_and_retired_references_are_rejected(self):
        prior = current_documents()
        complete = {**deepcopy(prior), **current_documents(descriptor())}
        unit_path = next(path for path in complete if "/edition_es_1__" in path and "/unit_" in path)
        lesson_path = next(path for path in complete if "/edition_es_1__" in path and "/lesson_" in path)
        mutations = []
        mixed = deepcopy(complete)
        mixed[unit_path]["courseEdition"] = descriptor(2)
        mutations.append(mixed)
        missing_map = deepcopy(complete)
        del missing_map[lesson_path]["stateLayout"]
        mutations.append(missing_map)
        missing_descriptor = deepcopy(complete)
        del missing_descriptor[lesson_path]["courseEdition"]
        mutations.append(missing_descriptor)
        old_reference = deepcopy(complete)
        old_reference[unit_path]["lessons"][0]["id"] = COURSE + "__original__primera"
        mutations.append(old_reference)
        for current in mutations:
            with self.subTest(current=current), self.assertRaises(ValueError):
                self.check_tree(prior, current)

    def test_inactive_sources_cannot_be_deleted_or_rewritten_at_the_boundary(self):
        prior = current_documents()
        after = {**deepcopy(prior), **current_documents(descriptor())}
        old_path = next(path for path in prior if "/lesson_" in path)
        for remove in (False, True):
            current = deepcopy(after)
            if remove:
                del current[old_path]
            else:
                current[old_path]["pages"][0]["blocks"][0]["correctIndex"] = 1
            with self.subTest(remove=remove), self.assertRaisesRegex(ValueError, "previous resources intact"):
                self.check_tree(prior, current)

    def test_historical_json_only_accepts_a_complete_checkout_expansion(self):
        relative = f"{CONTENT}/es/programming/{COURSE}/original/lesson_primera.json"
        published = b'{\n  "id": "abc",\n  "text": "a\\nb"\n}\n'
        expanded = published.replace(b"\n", b"\r\n")
        with tempfile.TemporaryDirectory(prefix="edition-eol-", dir=Path.cwd()) as temporary:
            root = Path(temporary)
            target = root / relative
            target.parent.mkdir(parents=True)
            with mock.patch.object(edition, "_unchanged_lf_resources", return_value={relative}) as policy:
                intact = edition._retention_check(root, "0" * 40, {relative})
                target.write_bytes(published)
                self.assertTrue(intact(relative, target, published))
                for raw in (expanded.replace(b"abc", b"abd"), expanded.replace(b"  ", b" ", 1),
                            expanded.replace(b"\r\n", b"\n", 1), expanded.replace(b"\r\n", b"\r", 1),
                            b"\xef\xbb\xbf" + expanded, expanded[:-2], expanded + b"\r\n"):
                    with self.subTest(raw=raw):
                        target.write_bytes(raw)
                        self.assertFalse(intact(relative, target, published))
                policy.assert_not_called()
                target.write_bytes(expanded)
                self.assertFalse(intact(relative, target, b"\xef\xbb\xbf" + published))
                self.assertTrue(intact(relative, target, published))
                self.assertTrue(intact(relative, target, published))
                policy.assert_called_once_with(root, "0" * 40, {relative})
                self.assertEqual(target.read_bytes(), expanded)

    def test_crlf_exception_requires_unchanged_tracking_and_explicit_lf_attributes(self):
        base = "1" * 40
        names = ("valid.json", "untracked.json", "staged.json", "binary.png", "new.json",
                 "prior.json", "index.json", "local.json", "filtered.json", "auto.json")
        paths = {name: f"{CONTENT}/es/programming/{COURSE}/{name}" for name in names}
        views = []

        def git(command, **kwargs):
            def packed(fields):
                return SimpleNamespace(returncode=0, stdout=b"".join(s.encode() + b"\0" for s in fields))
            if command[1] == "ls-files":
                return packed(path for name, path in paths.items() if name != "untracked.json")
            if command[1] == "diff-index":
                self.assertIn("--cached", command)
                self.assertIn(base, command)
                return packed([paths["staged.json"]])
            self.assertEqual(command[1], "check-attr")
            view = ("prior" if "--source=" + base in command else
                    "index" if "--cached" in command else "local")
            views.append(view)
            fields = []
            for path in kwargs["input"].decode().split("\0")[:-1]:
                attrs = {"text": "set", "eol": "lf", "filter": "unspecified",
                         "ident": "unspecified", "working-tree-encoding": "unspecified"}
                if path == paths[view + ".json"]:
                    attrs["eol"] = "unspecified"
                if path == paths["filtered.json"]:
                    attrs["filter"] = "custom"
                if path == paths["auto.json"]:
                    attrs["text"] = "auto"
                for key, value in attrs.items():
                    fields.extend((path, key, value))
            return packed(fields)

        existing = set(paths.values()) - {paths["new.json"]}
        with mock.patch.object(edition.subprocess, "run", side_effect=git):
            self.assertEqual(edition._unchanged_lf_resources(Path.cwd(), base, existing),
                             {paths["valid.json"]})
        self.assertEqual(views, ["prior", "index", "local"])

    def test_unindexed_new_edition_resources_do_not_enter_the_publication(self):
        prior = current_documents()
        after = {**deepcopy(prior), **current_documents(descriptor())}
        unused = edition.prepare_edition_lesson(
            dict(lesson_source(descriptor()), id=edition.unit_prefix(descriptor()) + "inicio__sobrante"), descriptor())
        after[f"{CONTENT}/es/programming/{COURSE}/edition_es_1__inicio/lesson_sobrante.json"] = unused
        with self.assertRaisesRegex(ValueError, "active or an unchanged historical"):
            self.check_tree(prior, after)


    def test_unindexed_sibling_folder_cannot_alias_a_published_course(self):
        # A sibling that contains no course_*.json is invisible to the
        # index-only gate. On NTFS it is actually the same course folder.
        if os.name == "nt":
            self.skipTest("Windows cannot keep two case-variant course folders separate")
        previous = current_documents()
        current = {**deepcopy(previous), **current_documents(descriptor())}
        sibling_note = (f"{CONTENT}/es/programming/{COURSE.upper()}/"
                        "qa_unindexed_note.json")
        current[sibling_note] = {"title": "Not a published course index"}
        self.assertNotIn(sibling_note, previous)
        with self.assertRaisesRegex(edition.CourseEditionError,
                                    "case-insensitive edition path collision"):
            self.check_tree(previous, current)

    def test_empty_case_variant_folder_cannot_alias_a_published_course(self):
        if os.name == "nt":
            # Independently exercise the filesystem-independent rule here.
            folder = f"{CONTENT}/es/programming/{COURSE}"
            with self.assertRaisesRegex(edition.CourseEditionError,
                                        "case-insensitive edition path collision"):
                edition._reject_windows_case_aliases([folder, folder.upper()])
            return
        previous = current_documents()
        current = {**deepcopy(previous), **current_documents(descriptor())}
        before = encoded(previous)
        with tempfile.TemporaryDirectory(prefix="course-empty-alias-qa-",
                                         dir=Path.cwd()) as temporary:
            root = Path(temporary)
            for relative, raw in encoded(current).items():
                path = root / relative
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(raw)
            alias = root / f"{CONTENT}/es/programming/{COURSE.upper()}"
            alias.mkdir(parents=True)
            self.assertFalse(any(alias.iterdir()))
            with mock.patch.object(edition, "published_content_paths", return_value=set(before)), \
                    mock.patch.object(edition, "_git_bytes",
                                      side_effect=lambda _, __, path: before[path]):
                with self.assertRaisesRegex(edition.CourseEditionError,
                                            "case-insensitive edition path collision"):
                    edition.check_repository(root, "0" * 40)
            self.assertEqual(encoded(current), {
                path.relative_to(root).as_posix(): path.read_bytes()
                for path in root.rglob("*.json")
            }, "A rejected empty-folder alias modified previously authored assets")

    def test_new_case_variant_sibling_course_index_cannot_alias_active_edition(self):
        # Two newly present course indexes may have different case-sensitive
        # names on Linux but resolve to one file on Windows. The earlier
        # per-course guard only sees archived paths and paths INSIDE the
        # active course, so a new sibling course index escaped that check.
        if os.name == "nt":
            self.skipTest("Native Windows cannot materialize both course-case variants")
        previous = current_documents()
        current = {**deepcopy(previous), **current_documents(descriptor())}
        alias_id = COURSE.upper()
        alias = (f"{CONTENT}/es/programming/{alias_id}/"
                 f"course_{alias_id}.json")
        self.assertNotIn(alias, previous)
        self.assertNotIn(alias, current)
        current[alias] = {"id": alias_id, "title": "Segundo curso de QA",
                          "units": []}
        normal = f"{CONTENT}/es/programming/{COURSE}/course_{COURSE}.json"
        self.assertNotEqual(alias, normal)
        self.assertEqual(alias.casefold(), normal.casefold())
        with self.assertRaisesRegex(edition.CourseEditionError,
                                    "case-insensitive edition path collision"):
            self.check_tree(previous, current)

    def test_case_variant_course_directory_is_rejected_even_with_other_filename(self):
        source = f"{CONTENT}/es/programming/{COURSE}/course_{COURSE}.json"
        alternate = (f"{CONTENT}/es/programming/{COURSE.upper()}/"
                     "course_different.json")
        self.assertNotEqual(source.casefold(), alternate.casefold())
        with self.assertRaisesRegex(edition.CourseEditionError,
                                    "case-insensitive edition path collision"):
            edition._reject_windows_case_aliases([source, alternate])

    def test_case_alias_guard_checks_intermediate_directories_not_only_files(self):
        # Different leaf names have no casefold collision of their own.
        first = f"{CONTENT}/es/programming/{COURSE}/Edition/lesson_old.json"
        second = f"{CONTENT}/es/programming/{COURSE}/edition/unit_new.json"
        self.assertNotEqual(first.casefold(), second.casefold())
        with self.assertRaisesRegex(edition.CourseEditionError,
                                    "case-insensitive edition path collision"):
            edition._reject_windows_case_aliases([first, second])
        # Reusing the very same real directory is legitimate.
        edition._reject_windows_case_aliases([
            f"{CONTENT}/es/programming/{COURSE}/Edition/lesson_old.json",
            f"{CONTENT}/es/programming/{COURSE}/Edition/unit_new.json"])

    def test_historical_directory_case_alias_cannot_mask_a_new_edition(self):
        # The source tree can be created on POSIX, but not with separate
        # physical directories on typical Windows volumes.
        if os.name == "nt":
            self.skipTest("Windows cannot store both directory case variants separately")
        before = current_documents()
        edition_files = current_documents(descriptor())
        unit = next(path for path in edition_files if "/unit_" in path)
        parent = unit.rsplit("/", 1)[0]
        historical = parent.replace("__inicio", "__Inicio") + "/lesson_historico.json"
        self.assertNotEqual(parent, historical.rsplit("/", 1)[0])
        self.assertEqual(parent.casefold(), historical.rsplit("/", 1)[0].casefold())
        before[historical] = {"id": "qa_historical_record", "title": "Archivo anterior"}
        after = {**deepcopy(before), **edition_files}
        with self.assertRaisesRegex(edition.CourseEditionError,
                                    "case-insensitive edition path collision"):
            self.check_tree(before, after)

    def test_new_edition_cannot_alias_prior_git_resource_by_letter_case(self):
        # Git can contain two spellings even when NTFS resolves them to one
        # physical pathname. An old resource must not become a new lesson.
        before = current_documents()
        edition_files = current_documents(descriptor())
        active_lesson = next(path for path in edition_files if "/lesson_" in path)
        archived_alias = active_lesson.replace("/lesson_", "/Lesson_")
        self.assertNotEqual(archived_alias, active_lesson)
        self.assertEqual(archived_alias.casefold(), active_lesson.casefold())
        before[archived_alias] = {"id": "unrelated_historical_asset",
                                  "title": "Archivo previo"}
        after = {**deepcopy(before), **edition_files}
        with self.assertRaisesRegex(edition.CourseEditionError,
                                    "case-insensitive edition path collision"):
            self.check_tree(before, after)

    def test_two_active_units_cannot_collide_by_letter_case_on_windows(self):
        before = current_documents()
        value = descriptor()
        after = {**deepcopy(before), **current_documents(value)}
        course_path = f"{CONTENT}/es/programming/{COURSE}/course_{COURSE}.json"
        original_unit_id = edition.unit_prefix(value) + "inicio"
        original_slug = original_unit_id[len(COURSE) + 2:]
        alternative_slug = original_slug.replace("inicio", "Inicio")
        alternative_unit_id = edition.unit_prefix(value) + "Inicio"
        alternative_lesson_id = alternative_unit_id + "__primera"
        self.assertNotEqual(original_slug, alternative_slug)
        self.assertEqual(original_slug.casefold(), alternative_slug.casefold())
        original_unit_path = (f"{CONTENT}/es/programming/{COURSE}/"
                              f"{original_slug}/unit_{original_slug}.json")
        alternate_unit = deepcopy(after[original_unit_path])
        alternate_unit["unitId"] = alternative_unit_id
        alternate_unit["lessons"][0]["id"] = alternative_lesson_id
        alternate_lesson = edition.prepare_edition_lesson(
            dict(lesson_source(value), id=alternative_lesson_id), value)
        prefix = f"{CONTENT}/es/programming/{COURSE}/{alternative_slug}"
        after[f"{prefix}/unit_{alternative_slug}.json"] = alternate_unit
        after[f"{prefix}/lesson_primera.json"] = alternate_lesson
        after[course_path]["units"].append(
            {"id": alternative_unit_id, "number": 2, "title": "Otra unidad"})
        with self.assertRaisesRegex(edition.CourseEditionError,
                                    "case-insensitive edition path collision"):
            self.check_tree(before, after)

    def test_unindexed_new_file_cannot_alias_an_active_edition_lesson(self):
        # POSIX checkouts can hold both spellings; Windows already aliases
        # them, so preflighting the indexed units is tested separately.
        if os.name == "nt":
            self.skipTest("Windows cannot store both case variants as separate files")
        before = current_documents()
        after = {**deepcopy(before), **current_documents(descriptor())}
        active = next(path for path in after
                      if "/edition_es_1__" in path and "/lesson_" in path)
        alias = active.replace("/lesson_", "/Lesson_")
        self.assertNotEqual(active, alias)
        self.assertEqual(active.casefold(), alias.casefold())
        after[alias] = {"id": "qa_unindexed_asset", "title": "Unindexed case alias"}
        with self.assertRaisesRegex(edition.CourseEditionError,
                                    "case-insensitive edition path collision"):
            self.check_tree(before, after)

    def test_edition_file_paths_are_portable_and_cannot_escape_on_windows(self):
        # PurePosixPath alone treats backslash and drive-qualified names as
        # harmless relative text; Windows would resolve them differently.
        with tempfile.TemporaryDirectory(prefix="edition-portable-path-qa-") as temporary:
            root = Path(temporary)
            safe = f"{CONTENT}/es/programming/{COURSE}/course_{COURSE}.json"
            target = root / safe
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(b'{"id":"unchanged"}')
            self.assertEqual(edition._edition_file(root, safe, "historical resource"), target)
            invalid = (
                r"app\src\main\assets\content\es\programming\qa_edition\course_qa_edition.json",
                r"app/src/main/assets/content/es/programming/qa_edition/..\..\..\outside.json",
                r"\rooted\course_qa_edition.json",
                "C:/private/course_qa_edition.json",
                "C:private/course_qa_edition.json",
                "/absolute/course_qa_edition.json",
                "app/src/../other.json",
                "app/src//main/assets/content/es/programming/qa_edition/course_qa_edition.json",
                "app/src/./main/assets/content/es/programming/qa_edition/course_qa_edition.json",
                f"{CONTENT}/es/programming/{COURSE}/course_{COURSE}.json:stream",
                f"{CONTENT}/es/programming/{COURSE}/CON.txt",
                f"{CONTENT}/es/programming/{COURSE}/AuX.json",
                f"{CONTENT}/es/programming/{COURSE}/COM¹.data",
                f"{CONTENT}/es/programming/{COURSE}/LPT9.data",
                f"{CONTENT}/es/programming/{COURSE}/directory./file.json",
                f"{CONTENT}/es/programming/{COURSE}/directory /file.json",
                f"{CONTENT}/es/programming/{COURSE}/name?.json",
            )
            for alias in invalid:
                with self.subTest(alias=alias), self.assertRaisesRegex(
                        edition.CourseEditionError, "Unsafe edition asset path"):
                    edition._edition_file(root, alias, "historical resource")
            self.assertEqual(target.read_bytes(), b'{"id":"unchanged"}',
                             "A rejected path modified a retained historical resource")

    def test_preserved_history_rejects_ancestor_alias_despite_equal_bytes(self):
        # A historical lesson/unit remains available after the course starts
        # its new edition. An ancestor alias must not pass merely because its
        # current bytes equal the published Git version.
        prior = current_documents()
        current = {**deepcopy(prior), **current_documents(descriptor())}
        baseline = encoded(prior)
        old_unit = next(path for path in prior if "/unit_" in path)
        with tempfile.TemporaryDirectory(prefix="edition-history-alias-qa-",
                                         dir=Path.cwd()) as temporary:
            root = Path(temporary)
            for relative, raw in encoded(current).items():
                path = root / relative
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(raw)
            historical_folder = (root / old_unit).parent
            methods = ["is_symlink"]
            if hasattr(Path, "is_junction"):
                methods.append("is_junction")
            for method in methods:
                original = getattr(Path, method)
                def pretend_alias(path, original=original):
                    return path == historical_folder or original(path)
                with self.subTest(method=method), \
                        mock.patch.object(Path, method, autospec=True,
                                          side_effect=pretend_alias), \
                        mock.patch.object(edition, "published_content_paths",
                                          return_value=set(baseline)), \
                        mock.patch.object(edition, "_git_bytes",
                                          side_effect=lambda _, __, p: baseline[p]):
                    with self.assertRaisesRegex(edition.CourseEditionError,
                                                SYMLINK_REJECTION):
                        edition.check_repository(root, "0" * 40)
            self.assertEqual(encoded(current), {
                path.relative_to(root).as_posix(): path.read_bytes()
                for path in root.rglob("*.json")
            }, "A rejected historical alias must not change curricular assets")

    def test_active_edition_rejects_symbolic_aliases_inside_course(self):
        # A same-course symlink passes the containment check but can point an
        # allegedly new edition at untracked or later replaced source bytes.
        # Publication must require actual files at the indexed paths.
        prior = current_documents()
        current = {**deepcopy(prior), **current_documents(descriptor())}
        before = encoded(prior)
        unit_relative = next(path for path in current
                             if "/edition_es_1__" in path and "/unit_" in path)
        lesson_relative = next(path for path in current
                               if "/edition_es_1__" in path and "/lesson_" in path)
        for kind in ("unit", "lesson", "unit-folder"):
            with self.subTest(kind=kind), tempfile.TemporaryDirectory(
                    prefix="edition-alias-qa-", dir=Path.cwd()) as temporary:
                root = Path(temporary)
                for relative, raw in encoded(current).items():
                    path = root / relative
                    path.parent.mkdir(parents=True, exist_ok=True)
                    path.write_bytes(raw)
                selected = unit_relative if kind != "lesson" else lesson_relative
                source = root / selected
                if kind == "unit-folder":
                    source = source.parent
                original = source.with_name("stored_" + source.name)
                source.rename(original)
                try:
                    source.symlink_to(original.name, target_is_directory=kind == "unit-folder")
                except (OSError, NotImplementedError) as exc:
                    self.skipTest(f"OS cannot create symbolic links: {exc}")
                with mock.patch.object(edition, "published_content_paths", return_value=set(before)), \
                        mock.patch.object(edition, "_git_bytes", side_effect=lambda _, __, path: before[path]):
                    with self.assertRaisesRegex(edition.CourseEditionError, SYMLINK_REJECTION):
                        edition.check_repository(root, "0" * 40)
                self.assertTrue(original.exists(), "The rejection must preserve the indexed content")

    def test_alias_guards_are_covered_without_os_symlink_privileges(self):
        # Windows runners may lack permission to create real symlinks. Simulate
        # only the filesystem identity check while retaining ordinary JSON
        # files, so both indexed resource guards are still exercised.
        prior = current_documents()
        current = {**deepcopy(prior), **current_documents(descriptor())}
        before = encoded(prior)
        unit_relative = next(path for path in current
                             if "/edition_es_1__" in path and "/unit_" in path)
        lesson_relative = next(path for path in current
                               if "/edition_es_1__" in path and "/lesson_" in path)
        course_relative = f"{CONTENT}/es/programming/{COURSE}/course_{COURSE}.json"
        with tempfile.TemporaryDirectory(prefix="edition-alias-guard-qa-",
                                         dir=Path.cwd()) as temporary:
            root = Path(temporary)
            for relative, raw in encoded(current).items():
                path = root / relative
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(raw)
            real_is_symlink = Path.is_symlink
            for kind, alias in (
                    ("unit-file", root / unit_relative),
                    ("lesson-file", root / lesson_relative),
                    ("unit-folder", (root / unit_relative).parent),
                    ("course-index", root / course_relative),
                    ("course-folder", (root / course_relative).parent),
                    ("locale-folder", (root / course_relative).parents[2]),
                    ("content-folder", (root / course_relative).parents[3])):
                def flagged(path):
                    return path == alias or real_is_symlink(path)
                with self.subTest(kind=kind), \
                        mock.patch.object(Path, "is_symlink", autospec=True,
                                          side_effect=flagged), \
                        mock.patch.object(edition, "published_content_paths", return_value=set(before)), \
                        mock.patch.object(edition, "_git_bytes",
                                          side_effect=lambda _, __, name: before[name]):
                    with self.assertRaisesRegex(edition.CourseEditionError, SYMLINK_REJECTION):
                        if kind in ("course-index", "course-folder",
                                    "locale-folder", "content-folder"):
                            # Avoid dependence on pathlib.glob traversing a
                            # mocked ancestor link: test the indexed walk itself.
                            edition._active_documents(root, course_relative,
                                                      current[course_relative])
                        else:
                            edition.check_repository(root, "0" * 40)
            self.assertEqual(encoded(current), {
                path.relative_to(root).as_posix(): path.read_bytes()
                for path in root.rglob("*.json")
            }, "A rejected alias must not rewrite course or student assets")

    def test_active_edition_rejects_windows_directory_junction(self):
        # Junctions can redirect an entire unit without Path.is_symlink()
        # reporting a link. Verify the Windows-specific metadata check too.
        if not hasattr(Path, "is_junction"):
            self.skipTest("Path.is_junction requires Python 3.12 or later")
        current = {**current_documents(), **current_documents(descriptor())}
        course_relative = f"{CONTENT}/es/programming/{COURSE}/course_{COURSE}.json"
        with tempfile.TemporaryDirectory(prefix="edition-junction-qa-",
                                         dir=Path.cwd()) as temporary:
            root = Path(temporary)
            for relative, raw in encoded(current).items():
                path = root / relative
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(raw)
            alias = (root / course_relative).parent
            actual = Path.is_junction
            with mock.patch.object(Path, "is_junction", autospec=True,
                                   side_effect=lambda path: path == alias or actual(path)):
                with self.assertRaisesRegex(edition.CourseEditionError, "junction"):
                    edition._active_documents(root, course_relative,
                                              current[course_relative])
            self.assertTrue((root / course_relative).is_file())

    def test_generation_does_not_weaken_answer_transitions(self):
        before = edition.prepare_edition_lesson(lesson_source(descriptor()), descriptor())
        after = deepcopy(before)
        after["pages"][1]["blocks"][0]["correctIndex"] = 1
        with self.assertRaises(ValueError):
            state.validate_transition(before, after)
        # Self-consistent regeneration cannot stand in for an authenticated
        # revision of this now-published new family.
        regenerated = edition.prepare_edition_lesson(lesson_source(descriptor(), answer=1), descriptor())
        with self.assertRaises(ValueError):
            state.validate_transition(before, regenerated)

    def test_individual_validation_requires_the_complete_v2_edition_map(self):
        source = dict(lesson_source(descriptor()), courseEdition=descriptor())
        with self.assertRaisesRegex(ValueError, "complete stateLayout v2"):
            state.validate(source)
        literal = edition.literal_layout(source, pages=state._pages, state_fingerprint=state.state_fingerprint)
        source["stateLayout"] = {"version": 1, **literal}
        with self.assertRaisesRegex(ValueError, "complete stateLayout v2"):
            state.validate(source)

    def test_same_generation_cannot_retire_active_units_or_lessons(self):
        value = descriptor()
        prior = {**current_documents(), **current_documents(value)}
        course_path = f"{CONTENT}/es/programming/{COURSE}/course_{COURSE}.json"
        unit_path = next(path for path in prior if "/edition_es_1__" in path and "/unit_" in path)
        first_unit = prior[unit_path]
        second_lesson = edition.prepare_edition_lesson(
            dict(lesson_source(value), id=edition.unit_prefix(value) + "inicio__segunda",
                 title="Segunda"), value)
        first_unit["lessons"].append({"id": second_lesson["id"], "number": 2, "title": "Segunda"})
        prior[unit_path.rsplit("/", 1)[0] + "/lesson_segunda.json"] = second_lesson
        second_unit_id = edition.unit_prefix(value) + "continuacion"
        second_unit_folder = second_unit_id[len(COURSE) + 2:]
        second_prefix = f"{CONTENT}/es/programming/{COURSE}/{second_unit_folder}"
        second_unit_lesson = edition.prepare_edition_lesson(
            dict(lesson_source(value), id=second_unit_id + "__primera",
                 title="Primera"), value)
        prior[second_prefix + "/lesson_primera.json"] = second_unit_lesson
        prior[second_prefix + f"/unit_{second_unit_folder}.json"] = {
            "courseId": COURSE, "unitId": second_unit_id, "courseEdition": deepcopy(value),
            "title": "Continuación",
            "lessons": [{"id": second_unit_lesson["id"], "number": 1, "title": "Primera"}]}
        prior[course_path]["units"].append({"id": second_unit_id, "number": 2, "title": "Continuación"})
        for remove_unit in (False, True):
            current = deepcopy(prior)
            if remove_unit:
                current[course_path]["units"].pop()
            else:
                current[unit_path]["lessons"].pop()
            with self.subTest(remove_unit=remove_unit), self.assertRaisesRegex(
                    ValueError, "cannot leave its active index"):
                self.check_tree(prior, current)

    def test_edition_does_not_unlock_closed_legacy_compiler_diagnostics(self):
        source = lesson_source(descriptor())
        diagnostic = next(iter(state.COMPILE_DIAGNOSTICS.values()))["diagnostic"]
        source["pages"][1]["blocks"] = [{"type": "cpp_compiler", "initialCode": "int main() {}",
                                        "compileCheck": {"diagnostic": diagnostic}}]
        with self.assertRaisesRegex(ValueError, "exact complete initial block"):
            edition.prepare_edition_lesson(source, descriptor())

    def test_prepare_authenticates_one_new_source_while_other_lessons_are_still_drafts(self):
        prior = encoded(current_documents())
        current = {**current_documents(), **current_documents(descriptor())}
        unit_path = next(path for path in current if "/edition_es_1__" in path and "/unit_" in path)
        lesson_path = next(path for path in current if "/edition_es_1__" in path and "/lesson_" in path)
        current[lesson_path] = lesson_source(descriptor())
        extra_path = lesson_path.replace("lesson_primera.json", "lesson_segunda.json")
        current[extra_path] = dict(lesson_source(descriptor()),
                                  id=edition.unit_prefix(descriptor()) + "inicio__segunda")
        current[unit_path]["lessons"].append({"id": current[extra_path]["id"], "number": 2,
                                             "title": current[extra_path]["title"]})
        with tempfile.TemporaryDirectory(prefix="course-edition-authoring-qa-", dir=Path.cwd()) as temporary:
            root = Path(temporary)
            for relative, raw in encoded(current).items():
                path = root / relative
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(raw)
            def git(command, **_):
                return SimpleNamespace(returncode=0, stderr="",
                                       stdout=str(root) + "\n" if "--show-toplevel" in command else "0" * 40 + "\n")
            with mock.patch.object(edition, "published_content_paths", return_value=set(prior)), \
                    mock.patch.object(edition, "_git_bytes", side_effect=lambda _, __, path: prior[path]), \
                    mock.patch.object(edition.subprocess, "run", side_effect=git):
                prepared = edition.prepare_from_repository(root / lesson_path, "0" * 40, locale="es")
                edition.validate_lesson(prepared, require_layout=True)
                with self.assertRaises(ValueError):
                    edition.check_repository(root, "0" * 40)
            actual = {path.relative_to(root).as_posix(): path.read_bytes() for path in root.rglob("*.json")}
            self.assertEqual(encoded(current), actual)

    def test_prepare_rejects_aliases_in_authoring_source_and_parent_indexes(self):
        # Preparation is read-only and can run before all new lessons exist.
        # It must apply the same path identity rules as publication without
        # following an alias to an apparently valid physical target first.
        previous = encoded(current_documents())
        current = {**current_documents(), **current_documents(descriptor())}
        course_relative = f"{CONTENT}/es/programming/{COURSE}/course_{COURSE}.json"
        unit_relative = next(path for path in current if "/edition_es_1__" in path and "/unit_" in path)
        lesson_relative = next(path for path in current if "/edition_es_1__" in path and "/lesson_" in path)
        # This is a NEW, unprepared authoring source. The default indexed
        # fixture already has stateLayout v2 and must not be prepared again.
        # Keep the published course/unit descriptors from that fixture.
        current[lesson_relative] = lesson_source(descriptor())
        with tempfile.TemporaryDirectory(prefix="edition-prepare-alias-qa-",
                                         dir=Path.cwd()) as temporary:
            root = Path(temporary)
            for relative, raw in encoded(current).items():
                file = root / relative
                file.parent.mkdir(parents=True, exist_ok=True)
                file.write_bytes(raw)
            def git(command, **_):
                return SimpleNamespace(returncode=0, stderr="",
                    stdout=str(root) + "\n" if "--show-toplevel" in command else "0" * 40 + "\n")
            before = {path.relative_to(root).as_posix(): path.read_bytes()
                      for path in root.rglob("*.json")}
            with mock.patch.object(edition, "published_content_paths", return_value=set(previous)), \
                    mock.patch.object(edition, "_git_bytes",
                                      side_effect=lambda _, __, path: previous[path]), \
                    mock.patch.object(edition.subprocess, "run", side_effect=git):
                valid = edition.prepare_from_repository(root / lesson_relative, "0" * 40, locale="es")
                edition.validate_lesson(valid, require_layout=True)
                aliases = {
                    "lesson-file": root / lesson_relative,
                    "unit-file": root / unit_relative,
                    "unit-folder": (root / unit_relative).parent,
                    "course-file": root / course_relative,
                    "course-folder": (root / course_relative).parent,
                    "locale-folder": (root / course_relative).parents[2],
                    "content-folder": (root / course_relative).parents[3],
                }
                for method in ("is_symlink", "is_junction"):
                    if not hasattr(Path, method):
                        continue
                    original = getattr(Path, method)
                    for label, alias in aliases.items():
                        def flagged(path, alias=alias, original=original):
                            return path == alias or original(path)
                        with self.subTest(method=method, alias=label), \
                                mock.patch.object(Path, method, autospec=True,
                                                  side_effect=flagged):
                            with self.assertRaisesRegex(edition.CourseEditionError,
                                                        SYMLINK_REJECTION):
                                edition.prepare_from_repository(
                                    root / lesson_relative, "0" * 40, locale="es")
            self.assertEqual(before, {
                path.relative_to(root).as_posix(): path.read_bytes()
                for path in root.rglob("*.json")
            }, "Failed single-lesson authoring modified source files")

    def test_descriptor_leaves_room_for_a_real_unit_and_lesson(self):
        for generation, maximum_course in ((1, 236), (1_000_000, 230)):
            with self.subTest(generation=generation):
                boundary = dict(descriptor(generation), courseId="c" * maximum_course)
                self.assertEqual(
                    edition.descriptor({"courseEdition": boundary}), boundary)
                lesson = edition.unit_prefix(boundary) + "u__l"
                self.assertEqual(len(lesson), 256)
                self.assertEqual(edition.lesson_parts(lesson, boundary)[1:], ("u", "l"))
                for length in (maximum_course + 1, 256):
                    oversized = dict(boundary, courseId="c" * length)
                    with self.subTest(length=length), self.assertRaisesRegex(
                            ValueError, "cannot fit a lesson ID"):
                        edition.descriptor({"courseEdition": oversized})

    def test_descriptor_and_namespace_reject_ambiguous_or_cross_scope_values(self):
        for value in (dict(descriptor(), version=True), dict(descriptor(), generation=True),
                      dict(descriptor(), version=1.0), dict(descriptor(), generation=1.0),
                      dict(descriptor(), generation=0), dict(descriptor(), id="legacy"),
                      dict(descriptor(), id="../other"), dict(descriptor(), locale="de")):
            with self.subTest(value=value), self.assertRaises(ValueError):
                edition.descriptor({"courseEdition": value})
        for identity in (COURSE + "__original__primera",
                         edition.unit_prefix(descriptor()) + "inicio___primera",
                         edition.unit_prefix(descriptor()) + "inicio__primera__extra",
                         edition.unit_prefix(descriptor(2)) + "inicio__primera"):
            with self.subTest(identity=identity), self.assertRaises(ValueError):
                edition.prepare_edition_lesson(dict(lesson_source(descriptor()), id=identity), descriptor())
        with self.assertRaisesRegex(ValueError, "namespace requires"):
            state.validate(lesson_source(descriptor()))
        foreign = edition.prepare_edition_lesson(lesson_source(descriptor()), descriptor())
        foreign["stateLayout"]["family"]["en"] = deepcopy(foreign["stateLayout"]["family"]["es"])
        with self.assertRaisesRegex(ValueError, "only its explicitly authored locale"):
            state.validate(foreign)


    def test_published_u6_diagnostics_copy(self):
        # Exercise the real published contract, not a synthetic diagnostic hash.
        root = SCRIPT.parents[2]
        relative = (f"{CONTENT}/es/programming/cpp_fundamentals/"
                    "funciones_y_contratos/lesson_declaraciones_y_firmas.json")
        original = edition._load(root / relative)
        value = {"version": 1, "courseId": "cpp_fundamentals", "locale": "es",
                 "generation": 1, "id": "cpp_desde_cero_2026"}
        source = deepcopy(original)
        del source["stateLayout"]
        source["id"] = edition.unit_prefix(value) + "funciones_y_contratos__declaraciones_y_firmas"
        prepared = edition.prepare_edition_lesson(
            source, value, source_document=original, source_path=relative)
        state.validate(prepared)
        self.assertEqual(original["pages"], prepared["pages"])
        self.assertEqual(original["stateLayout"]["current"], prepared["stateLayout"]["current"])
        self.assertEqual([], prepared["stateLayout"]["editorial"])
        self.assertEqual([], prepared["stateLayout"]["additions"])
        self.assertNotEqual(original["id"], prepared["id"])
        diagnostics = [(p, b) for p, page in enumerate(original["pages"])
                       for b, block in enumerate(page["blocks"]) if "compileCheck" in block]
        self.assertEqual(3, len(diagnostics))
        for p, b in diagnostics:
            with self.subTest(page=p, block=b):
                changed = deepcopy(prepared)
                changed["pages"][p]["blocks"][b]["compileCheck"]["explanation"] += " Alterado."
                with self.assertRaises(ValueError):
                    edition.validate_source_copy(changed)
        self.assertEqual(original, edition._load(root / relative))



    def test_eighteen_published_lessons_keep_exact_contracts_in_new_edition(self):
        root = SCRIPT.parents[2]
        course_root = f"{CONTENT}/es/programming/cpp_fundamentals"
        value = {"version": 1, "courseId": "cpp_fundamentals", "locale": "es",
                 "generation": 1, "id": "cpp_desde_cero_2026"}
        affected = {
            "funciones_y_contratos": (2, 19, 20),
            "datos_propios_y_estado_valido": (6, 10, 11, 13),
            "texto_interpretacion_y_flujos": (5, 6, 7, 8, 14, 15, 16, 18),
            "archivos_y_programa_completo": (13, 20, 26),
        }
        self.assertEqual(18, sum(map(len, affected.values())))
        for unit, numbers in affected.items():
            index = edition._load(root / course_root / unit / f"unit_{unit}.json")
            entries = {entry["number"]: entry for entry in index["lessons"]}
            for number in numbers:
                with self.subTest(unit=unit, lesson=number):
                    old_id = entries[number]["id"]
                    slug = old_id.rsplit("__", 1)[1]
                    relative = f"{course_root}/{unit}/lesson_{slug}.json"
                    original = edition._load(root / relative)
                    self.assertEqual(old_id, original["id"])
                    source = deepcopy(original)
                    del source["stateLayout"]
                    source["id"] = edition.unit_prefix(value) + unit + "__" + slug
                    prepared = edition.prepare_edition_lesson(
                        source, value, source_document=original, source_path=relative)
                    state.validate(prepared)
                    excluded = {"id", "courseEdition", "courseEditionSource", "stateLayout"}
                    self.assertEqual(
                        {k: v for k, v in original.items() if k not in excluded},
                        {k: v for k, v in prepared.items() if k not in excluded})
                    self.assertEqual(original["stateLayout"]["current"],
                                     prepared["stateLayout"]["current"])
                    self.assertEqual([], prepared["stateLayout"]["editorial"])
                    self.assertEqual([], prepared["stateLayout"]["additions"])
                    self.assertNotEqual(old_id, prepared["id"])
                    changed = deepcopy(prepared)
                    changed["title"] += " Alterado"
                    with self.assertRaises(ValueError):
                        edition.validate_source_copy(changed)
                    self.assertEqual(original, edition._load(root / relative))


class CourseEditionFixtureTreeTest(unittest.TestCase):
    """The CMake/Ninja fixture generator must not mistake empty output
    directories for foreign files, or overwrite any unrecognized QA data.
    """

    def test_ninja_byproduct_directories_are_safe_on_first_generation(self):
        import course_edition_fixture_source as fixture

        with tempfile.TemporaryDirectory(prefix="edition-byproducts-qa-") as base:
            root = Path(base) / "course-edition"
            files, _ = fixture.documents()
            # Ninja precreates the parents of all declared BYPRODUCTS before
            # invoking the Python producer. This is precisely the Windows CI
            # shape that failed with a missing manifest.
            for name in files:
                (root / name).parent.mkdir(parents=True, exist_ok=True)
            self.assertTrue(any(root.iterdir()))
            self.assertFalse((root / "manifest.json").exists())
            self.assertFalse(any(entry.is_file() for entry in root.rglob("*")))

            fixture.produce(root)
            manifest = json.loads((root / "manifest.json").read_text(encoding="utf-8"))
            self.assertEqual(manifest["fixture"], fixture.MARKER)
            self.assertEqual(set(manifest["files"]), set(files))
            before = {name: (root / name).read_bytes() for name in files}
            self.assertEqual(set(manifest["files"]), set(before))
            fixture.produce(root)
            self.assertEqual({name: (root / name).read_bytes() for name in files}, before)
            self.assertEqual(json.loads((root / "manifest.json").read_text(encoding="utf-8")),
                             manifest, "A repeated fixture build silently changed the QA manifest")

    def test_preexisting_files_and_unrecognized_empty_directories_are_rejected(self):
        import course_edition_fixture_source as fixture

        files, _ = fixture.documents()
        inside = next(name for name in files if "/" in name)
        for unwanted in ("foreign-file", "expected-path-file", "foreign-directory"):
            with self.subTest(unwanted=unwanted), tempfile.TemporaryDirectory(
                    prefix="edition-foreign-qa-") as base:
                root = Path(base) / "course-edition"
                if unwanted == "foreign-file":
                    path = root / "student-notes.txt"
                    path.parent.mkdir(parents=True)
                    path.write_text("must be preserved", encoding="utf-8")
                elif unwanted == "expected-path-file":
                    path = root / inside
                    path.parent.mkdir(parents=True)
                    path.write_text("must be preserved", encoding="utf-8")
                else:
                    path = root / "unexpected"
                    path.mkdir(parents=True)
                with self.assertRaisesRegex(
                        ValueError, "no es un árbol de pruebas de edición reconocido"):
                    fixture.produce(root)
                self.assertTrue(path.exists())
                if path.is_file():
                    self.assertEqual(path.read_text(encoding="utf-8"), "must be preserved")
                self.assertFalse((root / "manifest.json").exists())

    def test_unrecognized_existing_manifest_is_not_replaced(self):
        import course_edition_fixture_source as fixture

        with tempfile.TemporaryDirectory(prefix="edition-marker-qa-") as base:
            root = Path(base) / "course-edition"
            root.mkdir()
            marker = root / "manifest.json"
            marker.write_text('{"fixture": "unrelated"}', encoding="utf-8")
            with self.assertRaisesRegex(
                    ValueError, "no es un árbol de pruebas de edición reconocido"):
                fixture.produce(root)
            self.assertEqual(json.loads(marker.read_text(encoding="utf-8"))["fixture"],
                             "unrelated")
            self.assertEqual([p.name for p in root.iterdir()], ["manifest.json"])


if __name__ == "__main__":
    unittest.main()
