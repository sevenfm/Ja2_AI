#!/usr/bin/env python3
"""Generate per-mod EnvironmentLoot.xml configs from the SDO master config.

The SDO config is the source of truth for profile structure and weights.  Item
IDs are remapped to each target mod by item name (English first, Russian as a
fallback), with a small alias table for known renames and a few explicit
equivalents for items that do not exist under the same name in a target mod.

The generator writes the master configs into GameDirectory/<mod>/TableData/Loot
for Data, Data-1.13, Data-AFS, Data-AIM and Data-BRAINMOD, and can optionally
copy them into an active JA2 game tree.
"""

from __future__ import annotations

import argparse
import re
import shutil
import sys
import xml.etree.ElementTree as ET
from dataclasses import dataclass
from datetime import datetime
from pathlib import Path
from typing import Iterable

REPO_ROOT = Path(__file__).resolve().parents[2]
SOURCE_CONFIG = REPO_ROOT / "GameDirectory" / "Data-SDO" / "TableData" / "Loot" / "EnvironmentLoot.xml"
DEFAULT_GAME_ROOT = REPO_ROOT.parent / "JA2_Game"
MODS = ("Data", "Data-1.13", "Data-AFS", "Data-AIM", "Data-BRAINMOD")
EXTENDED_NAME_MODS = {"Data-AIM", "Data-BRAINMOD"}
PLACEHOLDER_PREFIXES = ("nada", "item 0", "nothing", "place holder", "placeholder")
AMMO_SUFFIXES = {
    "fmj", "jhp", "jsp", "lrn", "lr", "rn", "swc", "hp", "ap", "bs", "t", "m",
    "c", "aet", "fl", "f", "slug", "buckshot", "flechette", "duplex",
    "incendiary", "heap", "he", "fr", "frg", "lbf", "lb", "bt", "sp", "spc",
}

# Aliases are keyed by a normalized source item name.  Values are normalized
# target names, tried in the listed order.  This keeps the mapping predictable
# and avoids fuzzy matching unrelated items.
SOURCE_ALIASES = {
    "wood hat": ["boonie hat", "hat"],
    "trauma pack": ["med kit"],
    "sterile rag": ["1st aid kit", "first aid kit"],
    "red bull": ["energy drink"],
    "monster energy": ["energy drink 2"],
    "acog 4xc": ["scope 4xc", "4x scope", "scope 4x"],
    "rifle scope 3x": ["3 9x scope 3x", "3 9x ris scope 3x"],
    "no 32 scope 4x": ["no 32 scope"],
    "grippod": ["grip pod"],
    "batteries": ["aa batteries"],
    "pistol supp": ["suppressor", "pistol suppressor"],
    "discarded law": ["discarded launcher tube"],
    "tripwires": ["tripwire"],
    "black modular vest": ["black molle", "m lbe black tac vest"],
    "flc vest": ["fleckt vest"],
    "tac 1f vest": ["tac 1e vest"],
    "ghillie hood": ["ghillie helmet", "ghillie hood"],
    "ghillie pants": ["ghillie pants"],
    "ghillie suit": ["ghillie suit", "ghillie suit 1"],
    "army cap": ["red army cap", "cap"],
    "coat": ["longcoat"],
    "black cap": ["wool cap"],
    "balaclava": ["face mask"],
    "baseball cap": ["wool cap", "cap"],
    "aug a2": ["aug"],
    "vss": ["vss vintorez", "as val"],
    "mp7a1": ["mp7 pdw"],
    "50 beo": ["50 beowulf rifle"],
    "flak 18 jacket": ["flak jacket"],
    "kevlar 18 vest": ["kevlar vest"],
    "spec 18 vest": ["spectra vest", "spec vest"],
    "kevlar 18 pants": ["kevlar pants"],
    "spec 18 pants": ["spectra pants", "spec pants"],
    "kvlr 18 helmet": ["kevlar helmet"],
    "spec 18 helmet": ["spectra helmet", "spec helmet"],
    "zylon combat pants": ["dyn pants"],
    "zylon combat vest": ["dyn vest"],
    "swat helmet": ["tw helmet"],
    "swat pants": ["tw pants"],
    "swat vest": ["tw vest"],
    "mp5a4": ["mp5ka4"],
    "mp5sd5": ["mp5ka4"],
    "uzi": ["micro uzi", "mini uzi"],
    "ak 47": ["akm", "ak 74"],
    "steak knife": ["knife"],
    "lifchick chest rig": ["lifchick"],
    "tag rifleman chest rig": ["tag rifleman"],
    "omon vest": ["omon vest"],
}

# Additional aliases used by the AIM and BRAINMOD item naming conventions.
# These are applied only to the extended-name mods, so existing Data/1.13/AFS
# outputs keep their previous mapping.
EXTENDED_ALIASES = {
    "38 special": ["s w chiefs special", "sw chiefs special", "chiefs special"],
    "50 beo": ["beowulf 12", "beowulf 16", "beowulf 20", "beowulf"],
    "micro uzi": ["imi micro uzi"],
    "mini uzi": ["imi mini uzi"],
    "pistol supp": ["sm pistol supp", "l pistol supp", "med pistol supp", "pistol supp"],
    "extended ear": ["headset extended ear"],
    "nvg i": ["nvg i a", "nvg i b"],
    "nvg ii": ["nvg ii a", "nvg ii b"],
    "nvg iii": ["nvg iii a", "nvg iii b"],
    "batteries": ["batteries 1", "batteries 2", "batteries 3", "batteries"],
    "can": ["empty can", "can w string"],
    "flashlight": ["artas flashlight"],
    "tripwire roll": ["tripwire"],
    "grippod": ["grippod bp", "grippod fg", "grippod"],
    "rifle scope 3x": ["scope 3x"],
    "ballistic goggles": ["goggles", "sun goggles"],
    "leg protectors": ["leg protectors wc", "leg protectors uc", "leg protectors dc"],
    "red bull": ["energy boost"],
    "monster energy": ["energy boost"],
    "pet bottle": ["water bottle"],
    "rod": ["rod spring"],
    "bar": ["bar mk ii", "m1918a2 bar"],
    "ssk whisper": ["whisper kitty", "whisper kitty ras"],
    "blackhawk": ["blackhawk cp"],
    "police vest": ["police utility vest", "police tac vest", "police tool vest"],
    "lbe gear": ["lbe gear k98", "lbe gear mp40"],
    "tac 1a vest": ["tt 1a vest"],
    "tac 1b vest": ["tt 1d vest"],
    "tac 1f vest": ["tt 1e vest", "tt 1f vest"],
    "ghillie suit": ["ghillie jacket"],
    "rpg bp": ["rpg bag"],
    "rpg 2": ["rpg 7"],
    "kevlar vest": ["k vest"],
    "kevlar 18 vest": ["k vest c 18"],
    "c kevlar vest": ["k vest c 20"],
    "spectra vest": ["sp vest"],
    "spec 18 vest": ["sp vest c 18"],
    "c spec vest": ["sp vest c 20"],
    "kevlar pants": ["k pants"],
    "kevlar 18 pants": ["k pants c 18"],
    "c kevlar pants": ["k pants c 20"],
    "spectra pants": ["sp pants"],
    "spec 18 pants": ["sp pants c 18"],
    "c spec pants": ["sp pants c 20"],
    "kevlar helmet": ["k helmet"],
    "kvlr 18 helmet": ["k helmet c 18"],
    "c kvlr helmet": ["k helmet c 20"],
    "spectra helmet": ["sp helmet"],
    "spec 18 helmet": ["sp helmet c 18"],
    "c spec helmet": ["sp helmet c 20"],
    "guardian vest": ["g vest"],
    "flak 18 jacket": ["flak jacket c 18"],
    "c flak jacket": ["flak jacket c 20"],
    "38 s load lrn": ["38", "38 lrn", "box 38"],
    "5 7mm mag 50 ap": ["5 7x28mm 50 ap", "5 7x28mm ap", "5 7x28mm"],
    "5 45x39mm rpk mag fmj": ["5 45x39mm 45", "5 45x39mm ammo 45"],
    "5 56x45mm belt fmj": ["5 56x45mm 200"],
    "compound 18": ["c 18"],
    "mg43": ["mg4"],
}

# Explicit source-id -> target-id mappings.  These are used before name lookup
# and are intended for target-specific equivalents where the item was renamed
# or where the target mod does not have an exact counterpart.
OVERRIDES = {
    "Data": {
        342: 9,      # MP5A4 -> MP5KA4 (only MP5 variant in Data)
        344: 9,      # MP5SD5 -> MP5KA4
        345: 330,    # Uzi -> Micro-Uzi
        347: 26,     # AK-47 -> AKM
        92: 92,      # 5.45x39mm Mag 30 FMJ -> 5.45x39mm Mag
        93: 93,      # 5.45x39mm Mag 30 HP -> 5.45x39mm Mag HP
        100: 100,    # 7.62x51mm Bullets 5 FMJ -> 7.62x51mm 5
        333: 333,    # VSS -> AS Val
        598: 37,     # Steak Knife -> Knife
        808: 202,    # Trauma pack -> Med Kit
        1127: 201,   # Sterile Rag -> 1st Aid Kit
    },
    "Data-1.13": {
        285: 285,    # Wood Hat -> Hat
        808: 202,    # Trauma pack -> Med Kit
        943: 289,    # Army Cap -> Cap
        944: 289,    # Baseball Cap -> Cap
        1004: 1004,  # ACOG 4xC -> Scope 4xC
        1127: 201,   # Sterile Rag -> 1st Aid Kit
        2318: 1524,  # Tripwires -> Tripwire
        2280: 807,   # Ghillie Hood -> Ghillie Helmet (clothing version)
        2281: 808,   # Ghillie Pants
        2282: 809,   # Ghillie Suit
    },
    "Data-AFS": {
        12: 4270,    # Commando -> Commando LE901
        20: 20,      # AUG-A2 -> AUG
        92: 92,      # 5.45x39mm Mag 30 FMJ -> 5.45x39mm Mag
        93: 93,      # 5.45x39mm Mag 30 HP -> 5.45x39mm Mag HP
        121: 6239,   # 5.45x39mm RPK-Mag FMJ -> RPK-74 Mag
        135: 135,    # Mk2 Grenade -> Frag Grenade
        333: 4167,   # VSS -> VSS Vintorez
        527: 6568,   # .44 Mag JSP -> .44M Mag HP
        531: 6587,   # 10mm SMG Mag FMJ -> 10mm SMG Mag
        586: 6575,   # 10mm Mag FMJ -> 10mm Pistol Mag
        587: 6576,   # 10mm Mag HP -> 10mm Pistol Mag HP
        673: 4508,   # MP7A1 -> MP7 PDW
        760: 4128,   # .50 Beo -> .50 Beowulf Rifle
        808: 202,    # Trauma pack -> Med Kit
        1004: 680,   # ACOG 4xC -> 4x Scope
        1127: 201,   # Sterile Rag -> 1st Aid Kit
        1573: 1573,  # Red Bull -> Energy drink
        1574: 1574,  # Monster Energy -> Energy drink 2
        1581: 1035,  # Rifle Grenade Device -> Rifle Grenades
        2110: 535,   # Rifle Scope 3x -> 3-9x Scope, 3x
        2273: 858,   # Lifchick Chest Rig -> Lifchick
        2282: 3761,  # Ghillie Suit -> Ghillie Suit 1
        2301: 726,   # TAG Rifleman Chest Rig -> TAG Rifleman
        2318: 1524,  # Tripwires -> Tripwire
    },
}

# Items that should not be auto-mapped by a loose fallback (for example a
# flare drum standing in for a normal buckshot drum).
SKIP_SOURCES = {
    "Data-AFS": {420},
}

ITEM_RE = re.compile(
    r'^(?P<indent>[ \t]*)<ITEM\s+id="(?P<id>\d+)"(?P<attrs>[^>]*?)/>'
    r'(?P<comment>\s*<!--.*?-->)?$'
)
LOOT_TYPE_RE = re.compile(r'<LOOT_TYPE\b[^>]*\bid="([^"]+)"')


def display_path(path: Path) -> str:
    try:
        return str(path.resolve().relative_to(REPO_ROOT.resolve()))
    except ValueError:
        return str(path)


@dataclass(frozen=True)
class Item:
    id: int
    en: str
    ru: str
    cls: str
    cool: str
    price: str

    @property
    def display_name(self) -> str:
        return self.en or self.ru or f"item {self.id}"


def load_catalog(mod: str, game_root: Path) -> dict[int, Item]:
    base = game_root / mod / "TableData" / "Items"
    en_path = base / "Items.xml"
    ru_path = base / "Russian.Items.xml"
    if not en_path.exists():
        raise FileNotFoundError(f"Missing item catalog: {en_path}")

    items: dict[int, Item] = {}
    for node in ET.parse(en_path).getroot().findall("./ITEM"):
        raw_id = (node.findtext("./uiIndex") or "").strip()
        if not raw_id.isdigit():
            continue
        item_id = int(raw_id)
        items[item_id] = Item(
            id=item_id,
            en=(node.findtext("./szItemName") or "").strip(),
            ru="",
            cls=(node.findtext("./usItemClass") or "").strip(),
            cool=(node.findtext("./ubCoolness") or "").strip(),
            price=(node.findtext("./usPrice") or "").strip(),
        )

    if ru_path.exists():
        for node in ET.parse(ru_path).getroot().findall("./ITEM"):
            raw_id = (node.findtext("./uiIndex") or "").strip()
            if not raw_id.isdigit():
                continue
            item_id = int(raw_id)
            if item_id in items:
                old = items[item_id]
                items[item_id] = Item(
                    id=old.id,
                    en=old.en,
                    ru=(node.findtext("./szItemName") or "").strip(),
                    cls=old.cls,
                    cool=old.cool,
                    price=old.price,
                )
    return items


def norm(value: str | None) -> str:
    value = (value or "").casefold().replace("ё", "е")
    value = re.sub(r"[^0-9a-zа-я]+", " ", value)
    return re.sub(r"\s+", " ", value).strip()


def add_key(keys: list[str], value: str) -> None:
    value = norm(value)
    if value and value not in keys:
        keys.append(value)


def variants(
    name: str | None,
    include_ammo_alternatives: bool = False,
    extended: bool = False,
) -> list[str]:
    value = norm(name)
    keys: list[str] = []
    add_key(keys, value)
    if not value:
        return keys

    tokens = value.split()
    suffix = None
    if len(tokens) > 1 and tokens[-1] in AMMO_SUFFIXES:
        suffix = tokens[-1]
        base_tokens = tokens[:-1]
    else:
        base_tokens = tokens[:]
    base = " ".join(base_tokens)
    add_key(keys, base)

    without_mag = " ".join(t for t in base_tokens if t not in {"mag", "magazine", "magazines"})
    if without_mag != base:
        add_key(keys, without_mag)

    without_container = " ".join(t for t in base_tokens if t not in {"bullet", "bullets", "shell", "shells", "cartridge", "cartridges"})
    if without_container != base:
        add_key(keys, without_container)

    if extended:
        # AIM/BRAINMOD name ammunition as "Ammo", "Box" or "Crate".  Keep
        # capacity variants so "Mag 15" can match "Ammo, 15" and "Box 9x19mm".
        for candidate in (value, base, without_mag, without_container):
            tokens = [token for token in candidate.split() if token not in {"ammo", "box", "crate"}]
            if not tokens:
                continue
            add_key(keys, " ".join(tokens))
            if tokens[-1].isdigit():
                add_key(keys, " ".join(tokens[:-1]))

        # SMG magazines are normally 30-round magazines in these catalogs.
        if "smg" in base_tokens:
            add_key(keys, " ".join(token for token in base_tokens if token not in {"smg", "mag", "magazine"}) + " 30")

    # .45 ACP / .45 WM naming differences.  Keep the suffix too.
    for candidate in (value, base):
        if candidate.startswith("45 "):
            add_key(keys, "45 acp " + candidate[3:])
        if candidate.startswith("45 acp "):
            add_key(keys, "45 " + candidate[7:])
        if candidate.startswith("45 wm "):
            add_key(keys, "45 " + candidate[6:])

    # Caliber spelling variants used by different mods.  Keep the suffix too:
    # 5.56x45mm Mag 30 HP must also try 5.56mm Mag 30 HP.
    for candidate in (value, base):
        for source, target in (
            ("5 56x45mm", "5 56mm"), ("5 56mm", "5 56x45mm"),
            ("5 45x39mm", "5 45mm"), ("5 45mm", "5 45x39mm"),
            ("9x19mm", "9mm"), ("9mm", "9x19mm"),
            ("12g", "12 gauge"), ("12 gauge", "12g"),
            ("12g shells", "12 gauge shells"), ("12 gauge shells", "12g shells"),
        ):
            if candidate == source or candidate.startswith(source + " "):
                add_key(keys, target + candidate[len(source):])

    if extended:
        for candidate in (value, base):
            for source, target in (("5 7mm", "5 7x28mm"), ("5 7x28mm", "5 7mm")):
                if candidate == source or candidate.startswith(source + " "):
                    add_key(keys, target + candidate[len(source):])

    # M-LBE vs MLBE naming in AFS.
    if "m lbe" in base:
        add_key(keys, base.replace("m lbe", "mlbe"))
    if "mlbe" in base:
        add_key(keys, base.replace("mlbe", "m lbe"))

    if base.startswith("acog "):
        add_key(keys, "scope " + base[5:])
    if base.startswith("scope "):
        add_key(keys, "acog " + base[6:])

    if suffix and include_ammo_alternatives:
        # Target indexes keep only the real suffix.  Source lookups may try
        # the target mod's equivalent naming: FMJ often becomes AP in 1.13,
        # while JHP/JSP/LRN often become HP.
        if suffix == "fmj":
            add_key(keys, base + " ap")
        elif suffix in {"jhp", "jsp"}:
            add_key(keys, base + " hp")
        elif suffix in {"ap", "hp"}:
            add_key(keys, base + " " + suffix)
    return keys


def is_placeholder(name: str | None) -> bool:
    value = (name or "").strip().casefold()
    return (not value) or any(value == prefix or value.startswith(prefix) for prefix in PLACEHOLDER_PREFIXES)


def build_index(catalog: dict[int, Item], extended: bool = False) -> dict[str, list[Item]]:
    index: dict[str, list[Item]] = {}
    for item in catalog.values():
        if is_placeholder(item.en):
            continue
        keys: set[str] = set()
        for raw in (item.en, item.ru):
            if raw:
                keys.update(variants(raw, include_ammo_alternatives=False, extended=extended))
        for key in keys:
            index.setdefault(key, []).append(item)
    return index


def choose(candidates: Iterable[Item], source: Item, key: str) -> Item | None:
    candidates = list(candidates)
    if not candidates:
        return None

    exact = [
        item for item in candidates
        if norm(item.en) == key or (item.ru and norm(item.ru) == key)
    ]
    if exact:
        candidates = exact

    same_class = [item for item in candidates if source.cls and item.cls == source.cls]
    if same_class:
        candidates = same_class

    def score(item: Item) -> tuple[float, int]:
        try:
            cool_delta = abs(int(item.cool or 0) - int(source.cool or 0))
        except ValueError:
            cool_delta = 99
        try:
            price_delta = abs(int(item.price or 0) - int(source.price or 0)) / 10000.0
        except ValueError:
            price_delta = 9999.0
        return (cool_delta + price_delta, item.id)

    return min(candidates, key=score)


def exact_choose(candidates: Iterable[Item], source: Item, key: str) -> Item | None:
    exact = [
        item for item in candidates
        if norm(item.en) == key or (item.ru and norm(item.ru) == key)
    ]
    if not exact:
        return None
    return choose(exact, source, key)


def lookup(source: Item, index: dict[str, list[Item]], mod: str | None = None) -> Item | None:
    raw_names = [source.en, source.ru]

    # Exact names are always preferred over coolness/price heuristics.
    for raw in raw_names:
        if not raw:
            continue
        key = norm(raw)
        result = exact_choose(index.get(key, []), source, key)
        if result:
            return result

    # Then explicit aliases, in order.
    for raw in raw_names:
        if not raw:
            continue
        for alias in SOURCE_ALIASES.get(norm(raw), []):
            result = exact_choose(index.get(alias, []), source, alias)
            if result:
                return result

    extended = mod in EXTENDED_NAME_MODS
    if extended:
        for raw in raw_names:
            if not raw:
                continue
            for alias in EXTENDED_ALIASES.get(norm(raw), []):
                candidates = index.get(alias, [])
                result = exact_choose(candidates, source, alias) or choose(candidates, source, alias)
                if result:
                    return result

    # Generated spelling/capacity variants.  Exact target names win first;
    # only then fall back to the closest same-class variant.
    variant_keys: list[str] = []
    for raw in raw_names:
        if raw:
            for key in variants(raw, include_ammo_alternatives=True, extended=extended):
                if key not in variant_keys:
                    variant_keys.append(key)
    suffix = (norm(source.en).split() or [""])[-1]
    if suffix in {"hp", "ap", "jhp", "jsp"}:
        # An HP/JSP round must prefer the target's HP round over a plain base
        # round, even when the caliber is spelled differently.
        variant_keys.sort(key=lambda key: 0 if key.endswith(" hp") or key.endswith(" ap") else 1)
    for key in variant_keys:
        result = exact_choose(index.get(key, []), source, key)
        if result:
            return result
    for key in variant_keys:
        candidates = index.get(key, [])
        if candidates:
            return choose(candidates, source, key)
    return None


def resolve_target_id(
    source_id: int,
    source: Item,
    mod: str,
    catalog: dict[int, Item],
    index: dict[str, list[Item]],
) -> Item | None:
    if source_id in SKIP_SOURCES.get(mod, set()):
        return None
    override_id = OVERRIDES.get(mod, {}).get(source_id)
    if override_id is not None:
        target = catalog.get(override_id)
        if target is None or is_placeholder(target.en):
            raise ValueError(f"{mod}: override for source {source_id} points to invalid target {override_id}")
        return target
    return lookup(source, index, mod)


def format_comment(item: Item) -> str:
    name = item.display_name.replace("--", "-")
    if item.cool:
        return f" <!-- {name}, cool {item.cool} -->"
    return f" <!-- {name} -->"


def safe_read_lines(path: Path) -> list[str]:
    # Keep the original CRLF/LF endings.
    return path.read_bytes().decode("utf-8").splitlines(keepends=True)


def split_ending(line: str) -> tuple[str, str]:
    if line.endswith("\r\n"):
        return line[:-2], "\r\n"
    if line.endswith("\n"):
        return line[:-1], "\n"
    return line, ""


def add_line_weight(line: str, extra_weight: int) -> str:
    body, ending = split_ending(line)
    match = re.search(r'\bweight="(\d+)"', body)
    if match:
        old_weight = int(match.group(1))
        body = body[:match.start(1)] + str(old_weight + extra_weight) + body[match.end(1):]
    else:
        # Existing weight defaults to 1 when the attribute is absent.
        body = body.replace("/>", f' weight="{1 + extra_weight}"/>', 1)
    return body + ending


def generate_config(
    mod: str,
    source_config: Path,
    game_root: Path,
    output_dir: Path,
) -> tuple[Path, dict[str, object]]:
    source_catalog = load_catalog("Data-SDO", game_root)
    target_catalog = load_catalog(mod, game_root)
    target_index = build_index(target_catalog, extended=mod in EXTENDED_NAME_MODS)

    lines = safe_read_lines(source_config)
    output: list[str] = []
    mapped_sources: set[int] = set()
    skipped_sources: set[int] = set()
    skipped_items: dict[int, Item] = {}
    substituted: dict[tuple[int, int], tuple[Item, Item]] = {}
    duplicates: list[tuple[str, Item, Item]] = []
    current_loot_type: str | None = None
    emitted_by_signature: dict[tuple[object, ...], int] = {}

    for line in lines:
        body, ending = split_ending(line)

        loot_type_match = LOOT_TYPE_RE.search(body)
        if loot_type_match:
            current_loot_type = loot_type_match.group(1)
            emitted_by_signature = {}
            output.append(line)
            continue
        if "</LOOT_TYPE>" in body:
            current_loot_type = None
            emitted_by_signature = {}
            output.append(line)
            continue

        match = ITEM_RE.match(body)
        if not match:
            output.append(line)
            continue

        source_id = int(match.group("id"))
        source = source_catalog.get(source_id)
        if source is None:
            raise ValueError(f"Source config references unknown SDO item id {source_id}")

        target = resolve_target_id(source_id, source, mod, target_catalog, target_index)
        if target is None:
            skipped_sources.add(source_id)
            skipped_items[source_id] = source
            continue

        item_node = ET.fromstring(body.strip())
        signature = (
            target.id,
            item_node.get("minTier", "0"),
            item_node.get("maxTier", "10"),
            item_node.get("statusMin", "100"),
            item_node.get("statusMax", "100"),
            item_node.get("min", "1"),
            item_node.get("max", "1"),
        )

        # Multiple SDO items can map to the same target id. Only merge entries
        # with the same tier, quality and quantity profile; different windows
        # are legitimate and must not be dropped.
        if current_loot_type is not None and signature in emitted_by_signature:
            extra_weight = int(item_node.get("weight", "1"))
            output_index = emitted_by_signature[signature]
            output[output_index] = add_line_weight(output[output_index], extra_weight)
            duplicates.append((current_loot_type, source, target))
            continue

        mapped_sources.add(source_id)
        attrs = match.group("attrs")
        new_body = f'{match.group("indent")}<ITEM id="{target.id}"{attrs}/>'
        if match.group("comment"):
            new_body += format_comment(target)
        if current_loot_type is not None:
            emitted_by_signature[signature] = len(output)
        output.append(new_body + ending)
        if norm(source.en) != norm(target.en):
            substituted[(source.id, target.id)] = (source, target)

    output_dir.mkdir(parents=True, exist_ok=True)
    output_path = output_dir / "EnvironmentLoot.xml"
    output_path.write_bytes("".join(output).encode("utf-8"))

    # Validate well-formedness and that every emitted item id exists.
    root = ET.parse(output_path).getroot()
    emitted_ids = {int(node.get("id")) for node in root.iter("ITEM") if (node.get("id") or "").isdigit()}
    unknown = sorted(item_id for item_id in emitted_ids if item_id not in target_catalog or is_placeholder(target_catalog[item_id].en))
    if unknown:
        raise ValueError(f"{mod}: generated config contains invalid item ids: {unknown}")

    empty_types = [
        node.get("id", "?")
        for node in root.findall("./LOOT_TYPES/LOOT_TYPE")
        if not node.findall("./ITEM") and not node.findall("./TYPE")
    ]

    report = {
        "mod": mod,
        "output": output_path,
        "mapped_sources": mapped_sources,
        "skipped_sources": sorted(skipped_sources),
        "skipped_items": [skipped_items[item_id] for item_id in sorted(skipped_items)],
        "substituted": sorted(substituted.values(), key=lambda pair: (pair[0].id, pair[1].id)),
        "empty_types": empty_types,
        "duplicates": sorted(duplicates, key=lambda item: (item[0], item[1].id, item[2].id)),
        "unique_emitted_ids": len(emitted_ids),
    }
    return output_path, report


def write_report(source_config: Path, reports: list[dict[str, object]], path: Path) -> None:
    lines = [
        "# Соответствие предметов для EnvironmentLoot.xml",
        "",
        f"Источник: `{display_path(source_config)}`",
        f"Сгенерировано: {datetime.now().isoformat(timespec='seconds')}",
        "",
        "Скрипт переносит профили, веса и структуру SDO-конфига, заменяя ID предметов",
        "на ID из Items.xml соответствующего мода. Предметы, которых нет в моде,",
        "пропускаются; известные переименования и близкие аналоги перечислены ниже.",
        "",
    ]
    for report in reports:
        mod = str(report["mod"])
        mapped = report["mapped_sources"]
        skipped = report["skipped_sources"]
        lines.extend([
            f"## {mod}",
            "",
            f"- Файл: `{display_path(Path(report['output']))}`",
            f"- Уникальных ID предметов в исходнике: {len(mapped) + len(skipped)}",
            f"- Перенесено: {len(mapped)}",
            f"- Пропущено: {len(skipped)}",
            f"- Уникальных ID в результате: {report['unique_emitted_ids']}",
        ])
        if report["empty_types"]:
            lines.append(f"- Пустые LOOT_TYPE: {', '.join(report['empty_types'])}")
        lines.append("")

        if skipped:
            lines.extend(["### Пропущенные предметы", "", "| ID | Название |", "|---:|---|"])
            for source in report["skipped_items"]:
                lines.append(f"| {source.id} | {source.display_name} |")
            lines.append("")

        if report["duplicates"]:
            lines.extend(["### Duplicate target items (same tier/status/quantity, weight merged)", "", "| LOOT_TYPE | SDO ID | SDO item | Target ID | Target item |", "|---|---:|---|---:|---|"])
            for loot_type, source, target in report["duplicates"]:
                lines.append(f"| {loot_type} | {source.id} | {source.display_name} | {target.id} | {target.display_name} |")
            lines.append("")

        if report["substituted"]:
            lines.extend(["### Непрямые соответствия", "", "| SDO ID | SDO предмет | ID мода | Предмет мода |", "|---:|---|---:|---|"])
            for source, target in report["substituted"]:
                lines.append(f"| {source.id} | {source.display_name} | {target.id} | {target.display_name} |")
            lines.append("")
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text("\n".join(lines) + "\n", encoding="utf-8")


def copy_with_backup(source: Path, destination: Path, stamp: str) -> None:
    destination.parent.mkdir(parents=True, exist_ok=True)
    if destination.exists():
        backup = destination.with_name(destination.name + f".bak-{stamp}")
        shutil.copy2(destination, backup)
    shutil.copy2(source, destination)


def main() -> int:
    parser = argparse.ArgumentParser(description="Generate per-mod loot configs from the SDO master.")
    parser.add_argument("--game-root", type=Path, default=DEFAULT_GAME_ROOT)
    parser.add_argument("--source-config", type=Path, default=SOURCE_CONFIG)
    parser.add_argument("--sync", action="store_true", help="Copy generated files into the game tree")
    args = parser.parse_args()

    if not args.source_config.exists():
        print(f"Source config not found: {args.source_config}", file=sys.stderr)
        return 1

    reports: list[dict[str, object]] = []
    stamp = datetime.now().strftime("%Y%m%d-%H%M%S")
    for mod in MODS:
        target_dir = REPO_ROOT / "GameDirectory" / mod / "TableData" / "Loot"
        output_path, report = generate_config(mod, args.source_config, args.game_root, target_dir)
        reports.append(report)
        print(f"{mod}: {output_path}")
        if args.sync:
            destination = args.game_root / mod / "TableData" / "Loot" / "EnvironmentLoot.xml"
            copy_with_backup(output_path, destination, stamp)
            print(f"{mod}: synced -> {destination} (backup suffix .bak-{stamp})")

    report_path = REPO_ROOT / "docs" / "loot" / "mod_loot_mapping_report.md"
    write_report(args.source_config, reports, report_path)
    print(f"Report: {report_path}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
