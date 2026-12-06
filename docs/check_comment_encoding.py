#!/usr/bin/env python3
"""Check comment encoding and readability in JA2 source files.

Rules (see docs/CODING_GUIDELINES.md, section 4 "Mandatory Documentation of Legacy Edits"
and AGENTS.md rule 8):
  - Source files should be valid UTF-8. A UTF-8 BOM is allowed but not required.
  - Legacy files that were never UTF-8 (for example TileEngine/overhead map.cpp
    is cp1252) keep their original single-byte encoding and are accepted.
  - Comments must not contain typical cp1251/cp1252/UTF-8 mojibake sequences.
  - Markdown/INI files are only checked for readability (no mojibake).

Usage:
  python docs/check_comment_encoding.py <file> [<file> ...]

Exit code: 0 if all files pass, 1 otherwise.
"""

import os
import sys

BOM = b"\xef\xbb\xbf"
SOURCE_EXT = (".c", ".cpp", ".cc", ".cxx", ".h", ".hpp")
MOJIBAKE = [
    "\u00d0",              # D-stroke: UTF-8 Cyrillic decoded as cp1251
    "\u00d1",              # N-tilde
    "\u00e2\u20ac",        # a-circumflex + euro
    "\u00ef\u00bf\u00bd",  # i-diaeresis + inverted question + half
    "\u0432\u0402",        # Cyrillic ve + Cyrillic DJE
    "\u0432\u201a",        # Cyrillic ve + single low quote
    "\u0432\u201e",        # Cyrillic ve + double low quote
    "\u0432\u2026",        # Cyrillic ve + ellipsis
    "\ufffd",              # Unicode replacement character
]


def decode_source(data):
    """Return (text, encoding, had_bom). Try UTF-8 first, then legacy encodings."""
    had_bom = data.startswith(BOM)
    if had_bom:
        data = data[len(BOM):]

    for encoding in ("utf-8", "cp1251", "cp1252"):
        try:
            return data.decode(encoding), encoding, had_bom
        except UnicodeDecodeError:
            continue

    return None, None, had_bom


def check_file(path):
    errors = []
    notes = []

    with open(path, "rb") as f:
        data = f.read()

    is_source = path.lower().endswith(SOURCE_EXT)

    text, encoding, had_bom = decode_source(data)
    if text is None:
        return ["cannot decode file as UTF-8, cp1251 or cp1252"], notes

    if is_source:
        if encoding != "utf-8":
            notes.append("legacy %s encoding (kept as-is)" % encoding)
        elif had_bom:
            notes.append("UTF-8 with BOM (allowed, but project convention is no BOM)")

    for lineno, line in enumerate(text.splitlines(), 1):
        for marker in MOJIBAKE:
            if marker in line:
                safe = marker.encode("unicode_escape").decode("ascii")
                errors.append("line %d: mojibake marker %s" % (lineno, safe))
                break

    return errors, notes


def main(argv):
    try:
        sys.stdout.reconfigure(errors="backslashreplace")
    except Exception:
        pass

    if len(argv) < 2:
        print("usage: python docs/check_comment_encoding.py <file> [<file> ...]")
        return 2

    failed = 0
    for path in argv[1:]:
        if not os.path.isfile(path):
            print("SKIP %s (not a file)" % path)
            continue
        errors, notes = check_file(path)
        if errors:
            failed += 1
            print("FAIL %s" % path)
            for err in errors:
                print("     - %s" % err)
        else:
            suffix = ("  [%s]" % "; ".join(notes)) if notes else ""
            print("OK   %s%s" % (path, suffix))

    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
