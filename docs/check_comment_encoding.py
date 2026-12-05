#!/usr/bin/env python3
"""Check comment encoding and readability in JA2 source files.

Rules (see docs/CODING_GUIDELINES.md, section 6):
  - Source files must be valid UTF-8 WITHOUT a BOM.
  - Legacy files that were never UTF-8 (for example TileEngine/overhead map.cpp
    is cp1252) keep their original single-byte encoding and are accepted.
  - Comments must not contain typical cp1251/cp1252/UTF-8 mojibake sequences.

Only comment text is inspected for mojibake, so legitimate non-ASCII text in
string literals or identifiers (for example a Spanish "Espana" with an enye)
does not produce false positives.

Usage:
  python docs/check_comment_encoding.py <file> [<file> ...]

Exit code: 0 if all files pass, 1 otherwise.
"""

import os
import re
import sys

BOM = b"\xef\xbb\xbf"
SOURCE_EXT = (".c", ".cpp", ".cc", ".cxx", ".h", ".hpp")

# cp1251 characters produced when the continuation bytes 0x80..0xBF of a
# mis-decoded UTF-8 stream are read as cp1251.
_CP1251_HIGH = (
    "\u0402\u0403\u201a\u0453\u201e\u2026\u2020\u2021\u20ac\u2030\u0409\u2039"
    "\u040a\u040c\u040b\u040f\u0452\u2018\u2019\u201c\u201d\u2022\u2013\u2014"
    "\u2122\u0459\u203a\u045a\u045c\u045b\u045f"
)

# Mojibake is a *sequence*: a lead byte ("D-stroke", "N-tilde" or Cyrillic
# "ve") followed by a byte that only makes sense when a UTF-8 stream was
# decoded as a single-byte encoding. Single characters are intentionally not
# flagged to avoid false positives on legitimate text.
MOJIBAKE_PATTERNS = [
    re.compile("[\u00d0\u00d1][" + re.escape(_CP1251_HIGH) + "]"),  # UTF-8 Cyrillic -> cp1251
    re.compile("\u0432[" + re.escape(_CP1251_HIGH) + "]"),           # UTF-8 punctuation -> cp1251
    re.compile("\u00e2\u20ac"),                                      # UTF-8 punctuation -> cp1252
    re.compile("\u00ef\u00bf\u00bd"),                                # UTF-8 replacement -> cp1252
    re.compile("\ufffd"),                                            # Unicode replacement character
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


def iter_comments(text):
    """Yield (lineno, comment_text) for line and block comments.

    This is a lightweight scanner: it understands // and /* */ comments and
    deliberately ignores string literals only in the sense that it does not
    try to parse them; the mojibake patterns are specific enough that this is
    not needed in practice.
    """
    in_block = False
    for lineno, line in enumerate(text.splitlines(), 1):
        start = 0
        while start < len(line):
            if in_block:
                end = line.find("*/", start)
                if end == -1:
                    yield lineno, line[start:]
                    break
                yield lineno, line[start:end]
                in_block = False
                start = end + 2
                continue

            block = line.find("/*", start)
            line_comment = line.find("//", start)

            if line_comment != -1 and (block == -1 or line_comment < block):
                yield lineno, line[line_comment + 2:]
                break
            if block != -1:
                in_block = True
                start = block + 2
                continue
            break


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
        if had_bom:
            errors.append("UTF-8 BOM is not allowed (save as UTF-8 without BOM)")
        if encoding != "utf-8":
            # cp1251 and cp1252 are not reliably distinguishable for arbitrary
            # byte streams, so report the encoding family without guessing.
            notes.append("legacy single-byte encoding (not UTF-8, kept as-is)")

    for lineno, comment in iter_comments(text):
        for pattern in MOJIBAKE_PATTERNS:
            match = pattern.search(comment)
            if match:
                safe = match.group(0).encode("unicode_escape").decode("ascii")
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
