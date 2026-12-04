"""Authenticate recovery of reading-code additions against reviewed Windows evidence."""
from __future__ import annotations

from copy import deepcopy
from functools import lru_cache
import json
from pathlib import Path
import re
from typing import NamedTuple


FIELD = "readingCodeRecoveries"
APPROVALS = Path(__file__).resolve().parents[2] / "native/core/reading_code_recovery_approvals.inc"


class Approval(NamedTuple):
    lesson: str
    locale: str
    ordinal: int
    identity: str
    page: int
    block: int
    progress_page: str
    published: str
    recovered: str


@lru_cache(maxsize=1)
def approvals() -> tuple[Approval, ...]:
    """Read exactly the records compiled into the Windows loader."""
    records = []
    for line in APPROVALS.read_text(encoding="utf-8").splitlines():
        line = line.strip()
        if not line or line.startswith("//"):
            continue
        match = re.fullmatch(r"LGAED_READING_CODE_RECOVERY\((.*)\)", line)
        if not match:
            raise ValueError("Malformed reading-code recovery approval in " + str(APPROVALS))
        fields = json.loads("[" + match[1] + "]")
        if (list(map(type, fields)) != [str, str, int, str, int, int, str, str, str]
                or not all(re.fullmatch(r"[0-9a-f]{64}", value) for value in fields[-2:])):
            raise ValueError("Malformed fields in reading-code recovery approval")
        records.append(Approval(*fields))
    return tuple(records)


def validate(document, active_blocks, fingerprint, require):
    """The registered endpoints, complete batch and historical addresses must all match."""
    layout = document["stateLayout"]
    if FIELD not in layout:
        return
    records = layout[FIELD]
    required = [a for a in approvals()
                if a.lesson == document["id"] and a.locale == layout["locale"]]
    require(type(records) is list and required and len(records) == len(required),
            "Reading-code recovery requires its complete reviewed lesson and language batch")
    for record, approval in zip(records, required):
        require(type(record) is dict and set(record) == {"id", "publishedBlock"}
                and record["id"] == approval.identity,
                "Reading-code recovery has an unknown, repeated or misplaced owner")
        additions = layout["additions"]
        require(0 <= approval.ordinal < len(additions) and additions[approval.ordinal] == {
            "id": approval.identity, "sha256": approval.recovered,
            "storage": {"page": approval.page, "block": approval.block},
            "progressPage": approval.progress_page,
        }, "Reading-code recovery changed the owner's addition or address")
        published = record["publishedBlock"]
        recovered = active_blocks.get(approval.identity)
        require(type(published) is dict and type(recovered) is dict
                and published.get("type") == recovered.get("type") == "code"
                and type(published.get("code")) is str and type(recovered.get("code")) is str
                and published["code"] != recovered["code"]
                and {**published, "code": recovered["code"]} == recovered
                and fingerprint(published) == approval.published
                and fingerprint(recovered) == approval.recovered,
                "Reading-code recovery differs from its authenticated published or recovered block")


def published_projection(document, fingerprint):
    """Rebuild the supplied candidate's full predecessor after standalone validation."""
    result = deepcopy(document)
    layout = result["stateLayout"]
    records = layout.pop(FIELD)
    blocks = {record["id"]: record["publishedBlock"] for record in records}
    for page, owners in zip(result["pages"], layout["current"]):
        for index, identity in enumerate(owners["blocks"]):
            if identity in blocks:
                page["blocks"][index] = blocks[identity]
    for addition in layout["additions"]:
        identity = addition["id"]
        if identity in blocks:
            addition["sha256"] = fingerprint(blocks[identity])
    return result
