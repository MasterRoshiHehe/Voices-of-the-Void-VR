"""Build dumps/derived/game_tables.json: prop / tool / equipment data other features can read (grip data, holsters).

Input (all local and gitignored, made from the game; see docs/GAME-DATA-TABLES.md for the commands):
  dumps/derived/datatables.json  bpdump `tables` output of /Game/main/datatables/*
  dumps/derived/enums.txt        bpdump `props` output of the enum_spawnmenuTabs / enum_toolCategory assets
  dumps/blueprints/objects/      decompiled Blueprints (for expandHotbar / expandVolume defaults)
Output: dumps/derived/game_tables.json (game data: never commit it; dumps/ is gitignored).

Usage: .venv\\Scripts\\python -I scripts\\build-game-tables.py [--dumps DIR] | --self-test
"""
import argparse
import json
import os
import re
import sys

TABLES = "VotV/Content/main/datatables/"


def parse_enum_maps(text):
    """enums.txt -> {enum_name: {NewEnumeratorN: display}}."""
    out, cur = {}, None
    for line in text.splitlines():
        m = re.match(r"== .*/(\w+)$", line.strip())
        if m:
            cur = m.group(1)
            continue
        m = re.match(r"\s*DisplayNameMap = \{(.*)\}\s*$", line)
        if m and cur:
            out[cur] = dict(kv.split(":", 1) for kv in (p.strip() for p in m.group(1).split(", ")) if ":" in kv)
    return out


def enum_name(value, maps):
    """'enum_spawnmenuTabs::NewEnumerator8' -> 'Tools' (unknown stays as given)."""
    enum, _, key = value.partition("::")
    return maps.get(enum, {}).get(key, value)


def num(s):
    try:
        f = float(s)
        return int(f) if f.is_integer() else f
    except (TypeError, ValueError):
        return None


def none_if(s):
    return None if s in (None, "", "None", "null") else s


def scan_expand(objects_dir):
    """prop_equipment_* Blueprint CDO defaults: {class_C: {expandHotbar, expandVolume}} (only the ones set)."""
    out, classes = {}, []
    for f in sorted(os.listdir(objects_dir)):
        if not (f.startswith("prop_equipment") and f.endswith(".txt")):
            continue
        cls = f[:-4] + "_C"
        classes.append(cls)
        with open(os.path.join(objects_dir, f), encoding="utf-8", errors="replace") as fh:
            in_defaults = False
            for line in fh:
                if line.startswith("["):
                    in_defaults = line.startswith("[defaults]")
                    continue
                m = in_defaults and re.match(r"  (expandHotbar|expandVolume) = (\S+)", line)
                if m:
                    out.setdefault(cls, {})[m.group(1)] = num(m.group(2))
    return out, classes


def build(tables, enum_maps, expand, equipment_classes):
    props = {}
    for row, v in tables.get(TABLES + "list_props", {}).items():
        props[row] = {
            "class": none_if(v.get("spawnAsObject")),
            "mesh": none_if(v.get("mesh")),
            "category": enum_name(v.get("category", ""), enum_maps),
            "mass_x": num(v.get("massMultiply")),      # physics mass = mesh mass x this
            "volume_x": num(v.get("volumeMultiply")),  # inventory volume = mesh volume x this
            "heavy": v.get("heavy") == "True",         # heavy props are dragged (heavyGrab), not carried
            "can_hold": v.get("canHold") == "True",
            "can_collect": v.get("canCollect") == "True",
            "price": num(v.get("price")),
            "hidden": v.get("hidden") == "True",
        }
    slots = {}
    for row, v in tables.get(TABLES + "list_equipmentSpecials", {}).items():
        inc = v.get("incompatibles", "[]").strip("[]")
        slots[row] = {
            "slot": none_if(v.get("occupySlotClass")),   # head / torso / legs / feet / back / waist, or none
            "group": none_if(v.get("itemClass")),        # one per group (flashlight, gloves, fullbodysuit)
            "unique": v.get("isUnique") == "True",
            "incompatibles": [x.strip() for x in inc.split(",") if x.strip()],
        }
    return {
        "source": "dumps (game build CL-18319896 when written); rebuild after a game update",
        "props": props,
        "tools": sorted(r for r, p in props.items() if p["category"] == "Tools"),
        "equipment_slots": slots,
        "equipment_classes": equipment_classes,
        "equipment_expand": expand,
        "not_extracted": ["object size (needs mesh bounds)", "absolute mass (mesh mass x mass_x)"],
    }


def self_test():
    maps = parse_enum_maps("== VotV/Content/main/enums/enum_spawnmenuTabs\n  [x : UserDefinedEnum]\n"
                           "    DisplayNameMap = {NewEnumerator1:Props, NewEnumerator8:Tools}\n")
    assert maps == {"enum_spawnmenuTabs": {"NewEnumerator1": "Props", "NewEnumerator8": "Tools"}}, maps
    assert enum_name("enum_spawnmenuTabs::NewEnumerator8", maps) == "Tools"
    assert enum_name("enum_other::NewEnumerator0", maps) == "enum_other::NewEnumerator0"
    tables = {TABLES + "list_props": {
        "bar": {"spawnAsObject": "prop_bar_C", "mesh": "bar2", "category": "enum_spawnmenuTabs::NewEnumerator8",
                "massMultiply": "5", "volumeMultiply": "0.5", "heavy": "False", "canHold": "True",
                "canCollect": "True", "price": "1", "hidden": "False"},
        "box": {"spawnAsObject": "null", "mesh": "box", "category": "enum_spawnmenuTabs::NewEnumerator1",
                "massMultiply": "1", "volumeMultiply": "1", "heavy": "True", "canHold": "False",
                "canCollect": "False", "price": "x", "hidden": "False"}},
        TABLES + "list_equipmentSpecials": {
        "hat": {"isUnique": "True", "occupySlotClass": "head", "incompatibles": "[]", "itemClass": "None"},
        "suit": {"isUnique": "True", "occupySlotClass": "torso", "incompatibles": "[a, b]", "itemClass": "fullbodysuit"}}}
    t = build(tables, maps, {"prop_equipment_x_C": {"expandHotbar": 8}}, ["prop_equipment_x_C"])
    assert t["props"]["bar"] == {"class": "prop_bar_C", "mesh": "bar2", "category": "Tools", "mass_x": 5,
                                 "volume_x": 0.5, "heavy": False, "can_hold": True, "can_collect": True,
                                 "price": 1, "hidden": False}, t["props"]["bar"]
    assert t["props"]["box"]["class"] is None and t["props"]["box"]["heavy"] and t["props"]["box"]["price"] is None
    assert t["tools"] == ["bar"]
    assert t["equipment_slots"]["hat"] == {"slot": "head", "group": None, "unique": True, "incompatibles": []}
    assert t["equipment_slots"]["suit"]["incompatibles"] == ["a", "b"]
    print("build-game-tables self-test: PASS")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--dumps", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "dumps"))
    ap.add_argument("--self-test", action="store_true")
    a = ap.parse_args()
    if a.self_test:
        self_test()
        return 0
    der = os.path.join(a.dumps, "derived")
    for need in (os.path.join(der, "datatables.json"), os.path.join(der, "enums.txt"), os.path.join(a.dumps, "blueprints", "objects")):
        if not os.path.exists(need):
            print(f"missing {need} (see docs/GAME-DATA-TABLES.md)", file=sys.stderr)
            return 2
    with open(os.path.join(der, "datatables.json"), encoding="utf-8") as f:
        tables = json.load(f)
    with open(os.path.join(der, "enums.txt"), encoding="utf-8") as f:
        maps = parse_enum_maps(f.read())
    expand, classes = scan_expand(os.path.join(a.dumps, "blueprints", "objects"))
    t = build(tables, maps, expand, classes)
    out = os.path.join(der, "game_tables.json")
    with open(out, "w", encoding="utf-8") as f:
        json.dump(t, f, indent=1)
    print(f"{out}: {len(t['props'])} props, {len(t['tools'])} tools, {len(t['equipment_slots'])} equipment specials, "
          f"{len(classes)} equipment classes, {len(expand)} with hotbar/volume expansion")
    return 0


if __name__ == "__main__":
    sys.exit(main())
