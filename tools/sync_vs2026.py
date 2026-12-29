#!/usr/bin/env python3
r"""Generate or verify the Visual Studio 2026 (v145) project set from VS2022 (v143).

VS2022 (*_VS2022.vcxproj / .vcxproj.filters / ja2_VS2022.sln / ja2_LinkerVS2022.props)
is the primary maintained Visual Studio project set in Ja2_AI.

This tool deterministically mirrors it into the secondary VS2026 project set:
  - Switches PlatformToolset v143 -> v145 and VS2022 -> VS2026 paths/references.
  - Assigns deterministic, non-overlapping UUIDv5 ProjectGuids for all projects.
  - Strips hardcoded machine-local paths (Visual Leak Detector, j:\japack, c:\temp)
    and replaces ja2_VS2026.vcxproj OutDir/IntDir with portable defaults under
    $(SolutionDir)bin\VS2026\ and $(SolutionDir)build\VS2026\...
  - Mirrors .vcxproj.filters verbatim so Solution Explorer filters stay 100% in sync.

Usage:
  python tools/sync_vs2026.py          # Generate / update all *_VS2026.* files
  python tools/sync_vs2026.py --check  # Verify parity without modifying files (exit 0/1)
"""

import argparse
import glob
import os
import re
import sys
import uuid
import xml.etree.ElementTree as ET
from pathlib import Path

MSBUILD_NS = {"ms": "http://schemas.microsoft.com/developer/msbuild/2003"}
GUID_NAMESPACE = uuid.UUID("7f3b8c2a-9e1d-4a5b-8c6d-1e2f3a4b5c6d")

PROJECT_GUID_RE = re.compile(r"<ProjectGuid>(\{[0-9A-Fa-f-]{36}\})</ProjectGuid>")
DRIVE_PATH_RE = re.compile(r"[A-Za-z]:\\")
VLD_LINE_RE = re.compile(
    r"^[ \t]*<(IncludePath|LibraryPath)>[^<]*Visual Leak Detector[^<]*</\1>[ \t]*\r?\n",
    re.IGNORECASE | re.MULTILINE,
)
HARDCODED_OUTDIR_RE = re.compile(
    r"(<OutDir>)[A-Za-z]:\\[^<]+(</OutDir>)",
    re.IGNORECASE,
)
HARDCODED_INTDIR_RE = re.compile(
    r"(<IntDir>)[A-Za-z]:\\[^<]+(</IntDir>)",
    re.IGNORECASE,
)
EXCLUDED_ROOT_DIRS = {".git", ".vs", "build", "bin", "lib", "GameDirectory"}


def find_repo_root() -> Path:
    here = Path(__file__).resolve()
    for parent in (here.parent.parent, Path.cwd()):
        if (parent / "ja2_VS2022.sln").is_file():
            return parent
    raise SystemExit("[ERROR] Could not locate repo root containing ja2_VS2022.sln.")


def discover_projects(repo_root: Path, suffix: str) -> list[Path]:
    found = []
    for root, dirs, files in os.walk(repo_root):
        rel_root = Path(root).relative_to(repo_root)
        if not rel_root.parts:
            dirs[:] = [d for d in dirs if d not in EXCLUDED_ROOT_DIRS]
        else:
            dirs[:] = [d for d in dirs if d not in {".git", ".vs"}]
        for fname in files:
            if fname.endswith(suffix):
                found.append((Path(root) / fname).relative_to(repo_root))
    return sorted(found, key=lambda p: p.as_posix().lower())


def make_vs2026_guid(rel_vs2022_path: Path) -> str:
    key = "Ja2_AI:VS2026:" + rel_vs2022_path.as_posix()
    return "{" + str(uuid.uuid5(GUID_NAMESPACE, key)).upper() + "}"


def read_text_preserve_bom(path: Path) -> tuple[bool, str]:
    raw = path.read_bytes()
    has_bom = raw.startswith(b"\xef\xbb\xbf")
    text = raw[3:].decode("utf-8") if has_bom else raw.decode("utf-8")
    return has_bom, text.replace("\r\n", "\n")


def encode_text(has_bom: bool, text_lf: str) -> bytes:
    # Write CRLF on Windows (git autocrlf normalizes on commit) to match Visual Studio.
    text_crlf = text_lf.replace("\r\n", "\n").replace("\n", "\r\n")
    body = text_crlf.encode("utf-8")
    return (b"\xef\xbb\xbf" + body) if has_bom else body


def replace_guids_ci(text: str, guid_map: dict[str, str]) -> str:
    if not guid_map:
        return text
    pattern = re.compile(
        "|".join(re.escape(old) for old in guid_map),
        re.IGNORECASE,
    )
    return pattern.sub(lambda m: guid_map[m.group(0).upper()], text)


def transform_vcxproj(rel_vs2022: Path, text: str, guid_map: dict[str, str]) -> str:
    out = text
    out = out.replace("<PlatformToolset>v143</PlatformToolset>", "<PlatformToolset>v145</PlatformToolset>")
    out = replace_guids_ci(out, guid_map)
    out = out.replace("VS2022", "VS2026")
    out = VLD_LINE_RE.sub("", out)

    if rel_vs2022.as_posix().lower() == "ja2_vs2022.vcxproj":
        out = HARDCODED_OUTDIR_RE.sub(r"\1$(SolutionDir)bin\\VS2026\\\2", out)
        out = HARDCODED_INTDIR_RE.sub(
            r"\1$(SolutionDir)build\\VS2026\\$(JA2Config)_$(JA2LangPrefix)\\$(ProjectName)_$(Configuration)\\\2",
            out,
        )
        # Normalize MapEditorD's double-backslash style so all 5 configs match cleanly.
        out = out.replace(
            "<OutDir>$(SolutionDir)\\bin\\VS2026\\</OutDir>",
            "<OutDir>$(SolutionDir)bin\\VS2026\\</OutDir>",
        )
        out = out.replace(
            "<IntDir>$(SolutionDir)\\build\\VS2026\\$(JA2Config)_$(JA2LangPrefix)\\$(ProjectName)_$(Configuration)\\</IntDir>",
            "<IntDir>$(SolutionDir)build\\VS2026\\$(JA2Config)_$(JA2LangPrefix)\\$(ProjectName)_$(Configuration)\\</IntDir>",
        )

    return out


def transform_sln(text: str, guid_map: dict[str, str]) -> str:
    out = text
    out = out.replace("# Visual Studio Version 17", "# Visual Studio Version 18")
    out = re.sub(r"^VisualStudioVersion\s*=\s*17\..*$", "VisualStudioVersion = 18.0.0.0", out, flags=re.MULTILINE)
    out = out.replace("_VS2022.vcxproj", "_VS2026.vcxproj")
    out = replace_guids_ci(out, guid_map)
    return out


def transform_props(text: str) -> str:
    return text.replace("VS2022", "VS2026")


def validate_generated(rel_path: Path, text: str) -> list[str]:
    errors = []
    name = rel_path.as_posix()
    if name.endswith(".vcxproj"):
        try:
            ET.fromstring(text.encode("utf-8"))
        except ET.ParseError as exc:
            errors.append(f"{name}: invalid XML ({exc})")
        if "VS2022" in text or "v143" in text:
            errors.append(f"{name}: contains leftover VS2022/v143 reference")
        for idx, line in enumerate(text.splitlines(), 1):
            if DRIVE_PATH_RE.search(line):
                errors.append(f"{name}:{idx}: contains hardcoded local drive path -> {line.strip()}")
    elif name.endswith(".vcxproj.filters"):
        try:
            root = ET.fromstring(text.encode("utf-8"))
        except ET.ParseError as exc:
            errors.append(f"{name}: invalid XML ({exc})")
            return errors
        declared = {
            e.attrib["Include"]
            for e in root.findall(".//ms:Filter", MSBUILD_NS)
            if "Include" in e.attrib
        }
        referenced = {
            e.text.strip()
            for e in root.findall(".//ms:Filter", MSBUILD_NS)
            if "Include" not in e.attrib and e.text and e.text.strip()
        }
        missing = sorted(referenced - declared)
        if missing:
            errors.append(f"{name}: undeclared <Filter> references: {', '.join(missing)}")
    elif name.endswith(".sln"):
        if "VS2022" in text:
            errors.append(f"{name}: contains leftover VS2022 reference")
    return errors


def build_expected_files(repo_root: Path) -> dict[Path, tuple[bool, str]]:
    vs2022_projs = discover_projects(repo_root, "_VS2022.vcxproj")
    if not vs2022_projs:
        raise SystemExit("[ERROR] No *_VS2022.vcxproj files found.")

    guid_map: dict[str, str] = {}
    proj_texts: dict[Path, tuple[bool, str]] = {}
    for rel in vs2022_projs:
        has_bom, text = read_text_preserve_bom(repo_root / rel)
        proj_texts[rel] = (has_bom, text)
        m = PROJECT_GUID_RE.search(text)
        if not m:
            raise SystemExit(f"[ERROR] Missing <ProjectGuid> in {rel.as_posix()}")
        old_guid = m.group(1).upper()
        new_guid = make_vs2026_guid(rel)
        if old_guid in guid_map:
            raise SystemExit(f"[ERROR] Duplicate VS2022 ProjectGuid {old_guid} in {rel.as_posix()}")
        guid_map[old_guid] = new_guid

    expected: dict[Path, tuple[bool, str]] = {}

    for rel, (has_bom, text) in proj_texts.items():
        rel_26 = Path(rel.as_posix().replace("_VS2022.vcxproj", "_VS2026.vcxproj"))
        expected[rel_26] = (has_bom, transform_vcxproj(rel, text, guid_map))

        filters_22 = Path(rel.as_posix() + ".filters")
        if (repo_root / filters_22).is_file():
            f_bom, f_text = read_text_preserve_bom(repo_root / filters_22)
            filters_26 = Path(rel_26.as_posix() + ".filters")
            expected[filters_26] = (f_bom, f_text)

    sln_bom, sln_text = read_text_preserve_bom(repo_root / "ja2_VS2022.sln")
    expected[Path("ja2_VS2026.sln")] = (sln_bom, transform_sln(sln_text, guid_map))

    props_bom, props_text = read_text_preserve_bom(repo_root / "ja2_LinkerVS2022.props")
    expected[Path("ja2_LinkerVS2026.props")] = (props_bom, transform_props(props_text))

    return expected


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Generate or check VS2026 project files derived from VS2022."
    )
    parser.add_argument(
        "--check",
        action="store_true",
        help="Verify VS2026 project files match VS2022 without modifying anything.",
    )
    args = parser.parse_args()

    repo_root = find_repo_root()
    expected = build_expected_files(repo_root)

    validation_errors: list[str] = []
    for rel, (_, text) in sorted(expected.items()):
        validation_errors.extend(validate_generated(rel, text))
    if validation_errors:
        print("[ERROR] Validation failed on generated VS2026 files:", file=sys.stderr)
        for err in validation_errors:
            print(f"  - {err}", file=sys.stderr)
        return 1

    # Detect orphaned *_VS2026.vcxproj / .filters without a VS2022 source
    actual_vs26 = set(discover_projects(repo_root, "_VS2026.vcxproj")) | set(
        discover_projects(repo_root, "_VS2026.vcxproj.filters")
    )
    orphans = sorted(actual_vs26 - set(expected.keys()))

    if args.check:
        mismatches = []
        for rel, (exp_bom, exp_text) in sorted(expected.items()):
            abs_path = repo_root / rel
            if not abs_path.is_file():
                mismatches.append(f"MISSING: {rel.as_posix()}")
                continue
            cur_bom, cur_text = read_text_preserve_bom(abs_path)
            if cur_bom != exp_bom or cur_text != exp_text:
                mismatches.append(f"OUT OF SYNC: {rel.as_posix()}")
        for orph in orphans:
            mismatches.append(f"ORPHAN (no VS2022 counterpart): {orph.as_posix()}")

        if mismatches:
            print(f"[FAIL] VS2026 project set is out of sync ({len(mismatches)} issue(s)):")
            for msg in mismatches:
                print(f"  - {msg}")
            print("Run `python tools/sync_vs2026.py` to synchronize.")
            return 1

        print(f"[OK] All {len(expected)} VS2026 project/solution/props files are in sync with VS2022.")
        return 0

    written = 0
    unchanged = 0
    for rel, (exp_bom, exp_text) in sorted(expected.items()):
        abs_path = repo_root / rel
        if abs_path.is_file():
            cur_bom, cur_text = read_text_preserve_bom(abs_path)
            if cur_bom == exp_bom and cur_text == exp_text:
                unchanged += 1
                continue
        abs_path.parent.mkdir(parents=True, exist_ok=True)
        abs_path.write_bytes(encode_text(exp_bom, exp_text))
        written += 1

    print(
        f"[OK] Synced VS2026 project set ({len(expected)} files: {written} written, {unchanged} unchanged)."
    )
    if orphans:
        print("[WARN] Orphan VS2026 files with no VS2022 counterpart (remove manually if obsolete):")
        for orph in orphans:
            print(f"  - {orph.as_posix()}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
