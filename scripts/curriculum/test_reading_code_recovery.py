"""Authentic U3L8 publications, including the recorded pre-Git code signatures."""
from copy import deepcopy
import unittest

import reading_code_recovery as recovery
from reading_code_recovery_fixture import documents
import stable_state_layout as layout


class ReadingCodeRecoveryTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.published, cls.original, cls.repaired = documents()

    def test_complete_publication_and_programming_validator_projection(self):
        for document in (self.published, self.original, self.repaired):
            layout.validate(document)
        layout.validate_transition(self.published, self.repaired)
        layout.validate_publication_transition(self.repaired, deepcopy(self.repaired))
        aligned = layout.align_for_previous_validation(self.published, self.repaired)
        self.assertEqual(self.published["pages"], aligned["pages"])
        self.assertEqual(self.original["stateLayout"]["additions"], self.repaired["stateLayout"]["additions"])
        self.assertEqual(self.original["pages"], self.repaired["pages"])
        self.assertEqual(43, len(self.repaired["stateLayout"]["additions"]))

    def test_unsigned_repair_and_removal_of_an_existing_receipt_are_rejected(self):
        for previous in (self.published, self.repaired):
            with self.subTest(had_receipt=recovery.FIELD in previous["stateLayout"]):
                with self.assertRaises(layout.LayoutError):
                    layout.validate_publication_transition(previous, self.original)

    def test_incomplete_duplicate_reordered_and_foreign_histories_are_rejected(self):
        owners = self.repaired["stateLayout"][recovery.FIELD]
        for records in (None, [], owners[:1], owners[::-1], [owners[0], owners[0]],
                        [*owners, owners[-1]], [{"id": "another", "publishedBlock": owners[0]["publishedBlock"]}, owners[1]]):
            candidate = deepcopy(self.repaired)
            candidate["stateLayout"][recovery.FIELD] = records
            with self.subTest(records=repr(records)[:95]), self.assertRaises(layout.LayoutError):
                layout.validate(candidate)
        candidate = deepcopy(self.repaired)
        candidate["id"] += "_otro"
        with self.assertRaisesRegex(layout.LayoutError, "complete reviewed lesson"):
            layout.validate(candidate)

    def test_forged_source_even_with_self_consistent_digests_is_rejected(self):
        for endpoint in ("published", "recovered"):
            candidate = deepcopy(self.repaired)
            meta = candidate["stateLayout"]
            record = meta[recovery.FIELD][0]
            if endpoint == "published":
                record["publishedBlock"]["code"] += "// another release\n"
            else:
                block = layout._blocks(candidate)[record["id"]]
                block["code"] += "// another recovery\n"
                owner = next(row for row in meta["additions"] if row["id"] == record["id"])
                owner["sha256"] = layout.state_fingerprint(block)
            with self.subTest(endpoint=endpoint), self.assertRaises(layout.LayoutError):
                layout.validate(candidate)

    def test_wrong_storage_progress_group_or_addition_order_is_rejected(self):
        for change in ("slot", "group", "ordinal"):
            candidate = deepcopy(self.repaired)
            meta = candidate["stateLayout"]
            owners = meta["additions"]
            if change == "slot":
                owners[35]["storage"], owners[37]["storage"] = owners[37]["storage"], owners[35]["storage"]
            elif change == "group":
                owners[35]["progressPage"] = next(page["id"] for page in meta["origin"]
                                                  if page["id"] != owners[35]["progressPage"])
            else:
                owners[35], owners[37] = owners[37], owners[35]
            with self.subTest(change=change), self.assertRaises(layout.LayoutError):
                layout.validate(candidate)

    def test_approved_code_cannot_authorize_a_change_elsewhere_in_the_publication(self):
        candidate = deepcopy(self.repaired)
        candidate["title"] += " alterado"
        with self.assertRaises(layout.LayoutError):
            layout.validate_transition(self.published, candidate)
        # A previous document that already rewrote its own code/hash cannot
        # borrow this proof by presenting the same owner and storage address.
        before = deepcopy(self.published)
        identity = self.repaired["stateLayout"][recovery.FIELD][0]["id"]
        wrong_block = layout._blocks(before)[identity]
        wrong_block["code"] += "// different predecessor\n"
        owner = next(row for row in before["stateLayout"]["additions"] if row["id"] == identity)
        owner["sha256"] = layout.state_fingerprint(wrong_block)
        layout.validate(before)
        with self.assertRaises(layout.LayoutError):
            layout.validate_transition(before, self.repaired)


if __name__ == "__main__":
    unittest.main()
