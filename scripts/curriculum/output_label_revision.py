"""Strict C++ output-label edits for an explicitly authenticated prediction.

This guard recognizes one ordinary literal immediately streamed by std::cout.
It is not a C++ interpreter: arithmetic, branching and every unselected byte
remain exactly as published. State/history authentication belongs to the
state-layout layer; this module never grants an answer or rewrites a draft.
"""
from __future__ import annotations

from copy import deepcopy

import code_format_compat as source_format
from identifier_rename_compat import same_json_value_and_types


class OutputLabelRevisionError(ValueError):
    pass


def require(condition: bool, message: str) -> None:
    if not condition:
        raise OutputLabelRevisionError(message)


def _label(value: object) -> bool:
    if type(value) is not str or not value.endswith(": "):
        return False
    body = value[:-2]
    return (bool(body) and body[0] != " " and body[-1] != " "
            and not any(ord(c) < 32 or ord(c) == 127 or c in '"\\:0123456789'
                        for c in body))


def revise_block(original: dict, literal_index: int,
                 replacement: str, answer_line: int) -> dict:
    """Derive the only permitted endpoint; all remaining bytes are immutable."""
    require(type(original) is dict and original.get("type") == "output_prediction"
            and original.get("language") == "cpp"
            and type(original.get("code")) is str
            and type(original.get("answers")) is list
            and bool(original["answers"])
            and all(type(value) is str and bool(value) for value in original["answers"]),
            "An output-label revision requires a complete C++ prediction")
    require(type(literal_index) is int and 0 <= literal_index <= 1_000_000
            and type(answer_line) is int and 0 <= answer_line <= 1_000_000
            and _label(replacement),
            "Output-label indices and the nonnumeric ': ' label must be explicit")
    source = original["code"]
    require("\\\n" not in source and "\\\r\n" not in source,
            "An output-label revision cannot interpret physical C++ line splices")
    try:
        tokens = source_format._cpp_tokens(source)
    except source_format.SourceFormatError as exc:
        raise OutputLabelRevisionError(str(exc)) from exc
    require(all(not token.startswith("directive:")
                or source_format._cpp_literal_include(token) for token in tokens)
            and "op:\\" not in tokens,
            "An output-label revision cannot depend on macros or escaped tokens")
    require(literal_index < len(tokens),
            "The selected output literal is outside the complete token sequence")
    selected = tokens[literal_index]
    require(selected.startswith('literal:"') and selected.endswith('"'),
            "Only an ordinary unsuffixed C++ string literal can be an output label")
    label = selected[len('literal:"'):-1]
    require(_label(label) and label != replacement,
            "The selected literal must contain one different nonnumeric ': ' label")
    begin = literal_index - 4
    require(begin >= 0 and tokens[begin:literal_index] ==
            ("id:std", "op:::", "id:cout", "op:<<")
            and (begin == 0 or tokens[begin - 1] in ("op:;", "op:{", "op:}"))
            and literal_index + 2 < len(tokens)
            and tokens[literal_index + 1] == "op:<<"
            and tokens[literal_index + 2].startswith(("id:", "number:")),
            "The selected literal must prefix a standalone std::cout value")
    require(tokens.count(selected) == 1 and source.count(label) == 1
            and replacement not in source,
            "An output label must have one unambiguous source occurrence")

    # Locate the shared lexer's complete token, retaining physical trivia.
    position = 0
    selected_start = -1
    for index, token in enumerate(tokens):
        value = token.split(":", 1)[1]
        at = source.find(value, position)
        require(at >= position
                and all(c in source_format._WS for c in source[position:at]),
                "The selected C++ token has no exact physical source boundary")
        if index == literal_index:
            selected_start = at
            break
        position = at + len(value)
    require(selected_start >= 0, "The output literal has no physical source")
    old_literal = '"' + label + '"'
    revised = deepcopy(original)
    revised["code"] = (source[:selected_start] + '"' + replacement + '"'
                       + source[selected_start + len(old_literal):])
    answers = []
    for answer in original["answers"]:
        lines = answer.split("\n")
        require(answer_line < len(lines)
                and lines[answer_line].startswith(label)
                and len(lines[answer_line].removesuffix("\r")) > len(label)
                and answer.count(label) == 1 and replacement not in answer,
                "The declared output line must own exactly the same label and its value")
        lines[answer_line] = replacement + lines[answer_line][len(label):]
        answers.append("\n".join(lines))
    revised["answers"] = answers
    return revised


def project(block: dict, original: dict) -> dict:
    """Restore the authenticated code/answer epoch without rewriting prose."""
    require(type(block) is dict and type(original) is dict
            and block.get("type") == original.get("type") == "output_prediction",
            "An output-label projection needs its original prediction owner")
    result = deepcopy(block)
    result["code"] = original["code"]
    result["answers"] = deepcopy(original["answers"])
    return result


def same_output(left: dict, right: dict) -> bool:
    return (type(left) is dict and type(right) is dict
            and left.get("code") == right.get("code")
            and same_json_value_and_types(left.get("answers"), right.get("answers")))
