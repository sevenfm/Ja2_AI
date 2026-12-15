#!/usr/bin/env python3
"""Check printf format-specifier parity between English and Russian JA2_AI text tables.

Audits both Utils/_EnglishText.cpp vs Utils/_RussianText.cpp and
Utils/_Ja25EnglishText.cpp vs Utils/_Ja25RussianText.cpp across:
  - 1D string arrays (STR16/CHAR16)
  - 2D/nested string arrays
  - Single-string globals

Reports array length mismatches and printf conversion specifier drift (%s vs %d,
missing/extra placeholders) that can crash swprintf / ScreenMsg at runtime.
"""
from __future__ import annotations

import re
import sys
from pathlib import Path

# Match printf conversions (excluding %%)
PRINTF_RE = re.compile(
    r"%(%|(?:\d+\$)?[-+#0']*(?:\*|\d+)?(?:\.(?:\*|\d+))?(?:hh|h|ll|l|j|z|t|L|I64|I32|I)?[diuoxXfFeEgGaAcCsSpn])"
)

ARRAY_START_RE = re.compile(
    r"^(?:const\s+)?(?:STR16|CHAR16|wchar_t\s*\*|const\s+wchar_t\s*\*)\s+([A-Za-z_][A-Za-z0-9_]*)(?:\s*\[[^\]]*\])+\s*="
)

SINGLE_STR_RE = re.compile(
    r'^(?:const\s+)?(?:STR16|CHAR16)\s+([A-Za-z_][A-Za-z0-9_]*)(?:\s*\[[^\]]*\])?\s*=\s*L"((?:\\.|[^"\\])*)"\s*;',
    re.M,
)

# Known benign differences: Russian hardcodes "Арулько" where English passes country name via %s
# (extra unused argument in swprintf is valid C/C++ and does not read garbage memory).
KNOWN_SAFE_EXTRA_ARG = {
    ("szCampaignHistoryWebSite", 0),
    ("szCampaignHistoryWebSite", 1),
    ("szCampaignHistoryWebSite", 2),
}


def strip_comments_preserve_strings(text: str) -> str:
    """Remove // and /* */ comments without touching string literals."""
    out = []
    i = 0
    n = len(text)
    while i < n:
        c = text[i]
        if c == '"' or (c == "L" and i + 1 < n and text[i + 1] == '"'):
            if c == "L":
                out.append("L")
                i += 1
            out.append('"')
            i += 1
            while i < n:
                ch = text[i]
                out.append(ch)
                if ch == "\\" and i + 1 < n:
                    out.append(text[i + 1])
                    i += 2
                    continue
                i += 1
                if ch == '"':
                    break
        elif c == "/" and i + 1 < n and text[i + 1] == "/":
            while i < n and text[i] != "\n":
                i += 1
        elif c == "/" and i + 1 < n and text[i + 1] == "*":
            i += 2
            while i + 1 < n and not (text[i] == "*" and text[i + 1] == "/"):
                if text[i] == "\n":
                    out.append("\n")
                i += 1
            i += 2
        else:
            out.append(c)
            i += 1
    return "".join(out)


def parse_arrays(clean: str) -> tuple[dict[str, list[tuple[int, str]]], dict[str, list[tuple[int, str]]]]:
    """Return (arrays_1d, arrays_2d) mapping name -> [(line, string), ...]."""
    lines = clean.splitlines()
    arrays_1d: dict[str, list[tuple[int, str]]] = {}
    arrays_2d: dict[str, list[tuple[int, str]]] = {}
    i = 0
    n = len(lines)
    if0_depth = 0
    while i < n:
        stripped = lines[i].strip()
        if re.match(r"^#\s*if\s+0\b", stripped):
            if0_depth += 1
            i += 1
            continue
        if if0_depth > 0:
            if re.match(r"^#\s*if", stripped):
                if0_depth += 1
            elif re.match(r"^#\s*endif", stripped):
                if0_depth -= 1
            i += 1
            continue

        m = ARRAY_START_RE.match(stripped)
        if not m:
            i += 1
            continue

        name = m.group(1)
        brace_line = i
        while brace_line < n and "{" not in lines[brace_line]:
            brace_line += 1
        if brace_line >= n:
            break

        depth = 0
        entries: list[tuple[int, str]] = []
        cur_parts: list[str] = []
        cur_line = brace_line + 1
        in_str = False
        nested = False
        j = brace_line
        while j < n:
            ln = lines[j]
            if not in_str and ln.lstrip().startswith("#"):
                j += 1
                continue
            k = 0
            ln_len = len(ln)
            while k < ln_len:
                ch = ln[k]
                if not in_str:
                    if ch == "{":
                        depth += 1
                        if depth > 1:
                            nested = True
                    elif ch == "}":
                        depth -= 1
                        if cur_parts and depth >= 0:
                            entries.append((cur_line, "".join(cur_parts)))
                            cur_parts = []
                        if depth == 0:
                            j = n
                            break
                    elif ch == "," and depth >= 1:
                        if cur_parts:
                            entries.append((cur_line, "".join(cur_parts)))
                            cur_parts = []
                            cur_line = j + 1
                    elif ch == '"':
                        if not cur_parts:
                            cur_line = j + 1
                        in_str = True
                        buf = []
                else:
                    if ch == "\\" and k + 1 < ln_len:
                        buf.append(ch)
                        buf.append(ln[k + 1])
                        k += 2
                        continue
                    elif ch == '"':
                        in_str = False
                        cur_parts.append("".join(buf))
                    else:
                        buf.append(ch)
                k += 1
            j += 1

        if entries:
            if nested:
                arrays_2d[name] = entries
            else:
                arrays_1d[name] = entries
        i = max(i + 1, brace_line + 1)
    return arrays_1d, arrays_2d


def extract_specs(s: str) -> list[str]:
    """Return normalized printf conversion specifiers (ignoring %%)."""
    specs = []
    for m in PRINTF_RE.finditer(s):
        tok = m.group(1)
        if tok == "%":
            continue
        conv = tok[-1]
        if conv in ("d", "i"):
            kind = "int"
        elif conv in ("u", "x", "X", "o"):
            kind = "uint"
        elif conv in ("f", "F", "e", "E", "g", "G", "a", "A"):
            kind = "float"
        elif conv in ("s", "S"):
            kind = "str"
        elif conv in ("c", "C"):
            kind = "char"
        elif conv == "p":
            kind = "ptr"
        else:
            kind = conv
        specs.append(f"{tok}({kind})")
    return specs


def audit_pair(label: str, en_path: Path, ru_path: Path) -> tuple[int, int]:
    en_clean = strip_comments_preserve_strings(en_path.read_text(encoding="utf-8-sig", errors="replace"))
    ru_clean = strip_comments_preserve_strings(ru_path.read_text(encoding="utf-8-sig", errors="replace"))

    en_1d, en_2d = parse_arrays(en_clean)
    ru_1d, ru_2d = parse_arrays(ru_clean)
    en_single = {m.group(1): m.group(2) for m in SINGLE_STR_RE.finditer(en_clean)}
    ru_single = {m.group(1): m.group(2) for m in SINGLE_STR_RE.finditer(ru_clean)}

    print(f"=== {label}: 1D={len(en_1d)}/{len(ru_1d)}, 2D={len(en_2d)}/{len(ru_2d)}, single={len(en_single)}/{len(ru_single)} ===")

    size_issues = 0
    spec_issues = 0

    for kind_label, en_map, ru_map in [("1D", en_1d, ru_1d), ("2D", en_2d, ru_2d)]:
        for name in sorted(en_map.keys()):
            if name not in ru_map:
                continue
            el, rl = en_map[name], ru_map[name]
            if len(el) != len(rl):
                print(f"  [SIZE {kind_label}] {name}: EN={len(el)} vs RU={len(rl)}")
                size_issues += 1
            for idx in range(min(len(el), len(rl))):
                eln, estr = el[idx]
                rln, rstr = rl[idx]
                es = extract_specs(estr)
                rs = extract_specs(rstr)
                ek = [x.split("(")[1] for x in es]
                rk = [x.split("(")[1] for x in rs]
                if ek != rk and (name, idx) not in KNOWN_SAFE_EXTRA_ARG:
                    print(f"  [SPEC {kind_label}] {name}[{idx}] (EN:L{eln} RU:L{rln}): EN={es} vs RU={rs}")
                    print(f"    EN: {estr[:110]!r}")
                    print(f"    RU: {rstr[:110]!r}")
                    spec_issues += 1

    for name in sorted(en_single.keys()):
        if name not in ru_single:
            continue
        es = extract_specs(en_single[name])
        rs = extract_specs(ru_single[name])
        ek = [x.split("(")[1] for x in es]
        rk = [x.split("(")[1] for x in rs]
        if ek != rk:
            print(f"  [SPEC single] {name}: EN={es} vs RU={rs}")
            print(f"    EN: {en_single[name][:110]!r}")
            print(f"    RU: {ru_single[name][:110]!r}")
            spec_issues += 1

    return size_issues, spec_issues


def main() -> int:
    root = Path(__file__).resolve().parents[1]
    utils = root / "Utils"
    s1, p1 = audit_pair("Core (EN vs RU)", utils / "_EnglishText.cpp", utils / "_RussianText.cpp")
    s2, p2 = audit_pair("JA25/UB (EN vs RU)", utils / "_Ja25EnglishText.cpp", utils / "_Ja25RussianText.cpp")
    total_s, total_p = s1 + s2, p1 + p2
    print(f"\nSummary: {total_s} size mismatch(es), {total_p} printf specifier mismatch(es).")
    return 1 if (total_s or total_p) else 0


if __name__ == "__main__":
    sys.exit(main())
