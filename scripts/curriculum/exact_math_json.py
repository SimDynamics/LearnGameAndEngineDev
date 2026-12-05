"""Preserve the JSON number tokens passed to the mathematical evaluator."""
from decimal import Decimal
import json
import re


_NUMBER = re.compile(r"-?(?:0|[1-9][0-9]*)(?:\.[0-9]+)?(?:[eE][+-]?[0-9]+)?")


class MathNumber(Decimal):
    def __new__(cls, token):
        if not _NUMBER.fullmatch(token):
            raise ValueError("Invalid JSON number token")
        number = super().__new__(cls, token)
        number.token = token
        return number


def _math_block(node):
    kind = node.get("type")
    return isinstance(kind, str) and kind.startswith("math_")


def loads(text, **kwargs):
    has_tokens = False

    def decimal_token(token):
        nonlocal has_tokens
        has_tokens = True
        return MathNumber(token)

    def integer(token):
        if token == "-0":
            return decimal_token(token)
        try:
            return int(token)
        except ValueError:
            # The interpreter can impose a lower integer digit limit than
            # the canonical math fingerprint. Only math blocks keep this token.
            return decimal_token(token)

    value = json.loads(text, parse_float=decimal_token, parse_int=integer, **kwargs)
    if not has_tokens:
        return value

    def restore_ordinary_types(node):
        if isinstance(node, dict):
            if not _math_block(node):
                for key, child in node.items():
                    node[key] = restore_ordinary_types(child)
        elif isinstance(node, list):
            for index, child in enumerate(node):
                node[index] = restore_ordinary_types(child)
        elif isinstance(node, MathNumber):
            if any(separator in node.token for separator in ".eE"):
                return float(node.token)
            return int(node.token)
        return node

    return restore_ordinary_types(value)


def dumps(value, *, indent=None):
    """Use standard JSON formatting, with exact, unquoted numbers in math blocks."""
    separators = (",", ": " if indent is not None else ":")
    try:
        return json.dumps(value, ensure_ascii=False, allow_nan=False, indent=indent, separators=separators)
    except TypeError:
        # The standard writer has no hook for emitting an unquoted decimal.
        # Encoding errors for other values are reported by the same scalar writer.
        pass

    def encode(node, level):
        if isinstance(node, MathNumber):
            return node.token
        if isinstance(node, dict):
            opening, closing = "{", "}"
            items = (encode(key, level + 1) + separators[1] + encode(child, level + 1)
                     for key, child in node.items())
        elif isinstance(node, list):
            opening, closing = "[", "]"
            items = (encode(child, level + 1) for child in node)
        else:
            return json.dumps(node, ensure_ascii=False, allow_nan=False)
        if not node or indent is None:
            return opening + ",".join(items) + closing
        newline = "\n" + " " * (indent * (level + 1))
        return opening + newline + ("," + newline).join(items) + "\n" + " " * (indent * level) + closing

    return encode(value, 0)


def same_publication(left, right):
    """Historical math receipts also depend on field order and original number tokens."""
    if left != right:
        return False
    if isinstance(left, dict):
        if _math_block(left):
            return dumps(left) == dumps(right)
        return all(same_publication(value, right[key]) for key, value in left.items())
    if isinstance(left, list):
        return all(same_publication(a, b) for a, b in zip(left, right))
    return True
