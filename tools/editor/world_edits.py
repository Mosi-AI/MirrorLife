# SPDX-License-Identifier: Apache-2.0
"""Inspect a MirrorLife world, or apply an editor patch to a new copy. Python 3.10+."""

from __future__ import annotations

import argparse
from collections import Counter, defaultdict
import fnmatch
import hashlib
import json
import math
from pathlib import Path
import re
import sys
from typing import NamedTuple


class EditorError(ValueError):
    """A public validation reason containing only fixed text and checked numbers."""


# Most architecture is authored in world space with [0, 0, 0] pivots. Do not
# use a pivot-only spatial query to identify a room's shell.
SHELL = ("Structure Shelter SouthFront SouthFront_glass OuterEastWest OuterEastWest_glass "
         "InteriorGround InteriorUpper BelowGrade Stairwell Entry")
SETTING = "EmberTable EmberSetting* EmberFork EmberKnife EmberLinen* EmberGlass* EmberMeal* Supper*"
PRESETS = {
    "complete": ("Garden", "*"),
    "interior": ("SalonPlan", "*"),
    "planting": ("Garden", "*"),
    "systems": ("Garden", "*"),
    "furnishing": ("SalonPlan", "*"),
    "storage": ("Service", "ServiceEntry Laundry ToolBench DraftTools Wash* Scan_wicker_basket* "
                "Scan_cardboard_box* Scan_garden_gloves* Scan_garden_sprinkler* Scan_compost_bag* "
                "Scan_watering_can* Scan_metal_toolbox Scan_small_oil_can*"),
    "shell": ("Garden", SHELL + " Land GardenWall Gate GardenBeams Deck Loggia Swimming "
              "Lounge IslandKitchen RoofTerrace " + SETTING),
    "facade": ("Garden", "Structure Shelter SouthFront SouthFront_glass OuterEastWest "
               "OuterEastWest_glass Entry Land GardenWall Gate"),
    "salon": ("SalonPlan", "Structure InteriorGround Lounge SouthFront_glass "
              "Fauteuil* Evening* Salon*"),
    "kitchen": ("Island", "Structure InteriorGround IslandKitchen* Kitchen* "
                "GalleyStack* GalleyPantry GalleyKettle HobConsole HobDisc*"),
    "bath": ("Bath", "Structure InteriorUpper MasterSpa* SpaSerum SpaCotton* "
             "SpaBrushes SpaSoap"),
    "supper": ("SkySupper", SETTING + " EmberWeave* RoofTerrace"),
    "setting": ("Basilico", SETTING),
    "court": ("Rally", "RallyPlayingSurface RallyApron RallySupports RallyNet "
              "RallyWeave RallyNest RallyHand RallyLive RallyLouvres RallyUnderRail"),
    "recital": ("Recital", "Recital*"),
}

# Static decorations only. The similarly named Supper* actors have
# rigid bodies. Glass and liquid layers, chairs, lights and mechanisms stay
# reference-only even if a future world drops the corresponding metadata.
DECOR = {
    "EmberFork": ("EmberNickel",),
    "EmberKnife": ("EmberNickel",),
    "EmberLinen1": ("EmberBelting", "EmberReed"),
    "EmberLinen2": ("EmberSalvia", "EmberBelting", "EmberReed"),
}
STORAGE = ("wicker_basket_01", "wicker_basket_02", "cardboard_box_01", "garden_gloves_01",
           "garden_sprinkler_01", "compost_bag_02", "watering_can_metal_01", "metal_toolbox",
           "small_oil_can_01")
DECOR.update({"Scan_" + key: ("PH_" + key + "_0",) for key in STORAGE})
PLAIN_KEYS = {"name", "parts", "layer", "season", "nanite"}
PATCH_FORMAT = "mirrorlife.decor.v1"
MAX_SHIFT_CM = 3.0
MAX_YAW_DEG = 15.0


# These are working groups for the editor. The source "layer" is a separate
# rendering attribute. Keep smaller indoor placements as individual actors.
GROUPS = ("architecture", "rooms", "mechanisms", "equipment", "planting", "backdrop")
BACKDROP = ("BackSlope", "BackUnderstory", "BackForest", "BackFir", "BackLight",
            "BackBrome", "Backdrop", "Fels", "BorderPine", "BorderElm", "Jungfrau", "Skyline")
PLANTS = ("Nymphaea", "Lotus", "Bank", "Straw", "Ensata", "DryEnsata", "Liverwort",
          "Rhizomes", "Scan_grass", "Scan_rock", "Scan_searsia", "Scan_shrub", "Scan_fern",
          "Scan_wild_", "Scan_periwinkle", "Scan_celandine", "Scan_flower", "Ajuga",
          "SodApron", "Turf", "LeafDrop", "Briar", "RoseA", "RoseB", "Mophead", "Salvia",
          "Hosta", "Carex", "Miscanthus", "Limelight", "Flamingo", "Hakonechloa", "Fuko",
          "Sheep", "Achillea", "Molinia", "Semper", "Serpyllum", "Trifolium", "MexicanDaisy",
          "Runners", "Fringe", "FineEdge", "Brome", "GardenElm", "ShoreMaple", "TeaPine",
          "CourtyardAsh", "Specimen", "Olive_", "Alder", "Abies", "Zelkova", "Lapilli",
          "Ballast", "WinterTurf", "Snow_", "RidgeWinter", "PlantingBeds")
STRUCTURE = set((SHELL + " Substructure CoreReturns Deck RoofTerrace Land GardenWall Gate "
                 "GardenBeams CourtyardDrive Swimming SwimmingTrim").split())
RETIRED = {"StudyKeyboard", "StudyMouse", "TowerCase", "WorkLoom", "RallySled",
           "RallyDrive", "RallyUpper", "RallyFore", "ServiceBot", "SweepTuft"}


def category(meta):
    name = meta["name"]
    if name.startswith(BACKDROP) or meta["layer"] in ("Horizon", "Massif"):
        return "backdrop"
    if name.startswith(PLANTS) or name == "Olive" or meta["layer"] in ("Decid", "bough"):
        return "planting"
    if name in STRUCTURE or name.startswith(("Backfill", "Finish")):
        return "architecture"
    if name.startswith(("Score", "Rally", "River", "Jade", "Cue", "Stride", "GT")):
        return "equipment"
    if set(meta) - PLAIN_KEYS - {"nanitePrecision", "keepRootGeometry"}:
        return "mechanisms"
    return "rooms"


def omission(meta):
    """Static rest view. Leave out replaced shells, transient markers and alternate cable shapes."""
    key = meta["name"]
    if key in RETIRED:
        return "replaced"
    if (key in ("RallyToss", "RallyPlayer") or "musicStick" in meta
            or meta.get("riverPart") in ("Option", "Threat") or meta.get("granary", [0])[0] in (3, 4, 5)):
        return "inactive"
    if (key.startswith("CookRead") or meta.get("domestic", [0, 0])[1] == 4
            or meta.get("laundry", [0, 0])[1] in (9, 10, 11, 12)):
        return "readout"
    if meta.get("utilityPart", {}).get("role") == "out":
        return "unplugged"
    return ""


def _unique(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise EditorError("Duplicate JSON field")
        result[key] = value
    return result


def _invalid(value):
    raise EditorError("Invalid JSON number")


def load_json(raw: bytes):
    return json.loads(raw.decode("utf-8-sig"), object_pairs_hook=_unique, parse_constant=_invalid)


def _real(value):
    if type(value) not in (int, float) or not -1e8 < value < 1e8:
        raise EditorError("Expected a finite number in the scene range")
    return value


def xyz(values):
    if not isinstance(values, (tuple, list)) or len(values) != 3:
        raise EditorError("Expected three numbers")
    return tuple(_real(v) for v in values)


def angle(degrees):
    return (degrees + 180.0) % 360.0 - 180.0


def mesh_path(key):
    if not isinstance(key, str) or not re.fullmatch(r"[A-Za-z0-9_]{1,128}", key):
        raise EditorError("Invalid mesh name")
    art = "RL_" + key if key in ("Gate", "Board") else key
    return f"/Game/Qilan/Meshes/SM_{art}.SM_{art}"


class Selection(NamedTuple):
    rows: list[int]
    view: dict
    paths: dict[str, str]
    size: int
    instances: dict[str, list[int]]
    omissions: dict[str, int]

    @property
    def actors(self):
        return len(self.rows) - sum(len(indices) - 1 for indices in self.instances.values())


class World:
    def __init__(self, source):
        self.path = Path(source)
        raw = self.path.read_bytes()
        self.sha = hashlib.sha256(raw).hexdigest()
        doc = self.doc = load_json(raw)
        if not isinstance(doc, dict) or type(doc.get("format")) is not int or doc["format"] != 1 or doc.get("unit") != "metre":
            raise EditorError("Expected MirrorLife world format 1 in metres")
        self.objects = doc["objects"]
        self.meshes = {m["name"]: m for m in doc["meshes"]}
        self.views = {v["key"]: v for v in doc["views"]}
        if len(self.meshes) != len(doc["meshes"]) or len(self.views) != len(doc["views"]):
            raise EditorError("Duplicate mesh or view key")
        if not isinstance(self.objects, list) or not self.objects:
            raise EditorError("No objects in this world")
        for index, row in enumerate(self.objects):
            if not isinstance(row, list) or len(row) != 5 or row[0] not in self.meshes:
                raise EditorError(f"Invalid object #{index}")
            xyz(row[1])
            _real(row[2])
            if min(abs(s) for s in xyz(row[3])) <= 1e-8:
                raise EditorError(f"Zero scale on #{index}")
        self._allowed = set()
        for key, parts in DECOR.items():
            m = self.meshes.get(key)
            if (m and set(m) == PLAIN_KEYS and not m["layer"] and not m["season"]
                    and m["nanite"] is False and tuple(m["parts"]) == parts
                    and all(doc["materials"][part] in ({"style": "surface"}, {"style": "surface2"},
                                                       {"style": "fabric"}) for part in parts)
                    and raw.count(json.dumps(key).encode()) == 1 + sum(row[0] == key for row in self.objects)):
                self._allowed.add(key)

    def row(self, index):
        if type(index) is not int or not 0 <= index < len(self.objects):
            raise EditorError("Unknown object index")
        return self.objects[index]

    def editable(self, index):
        key, position, yaw, scale, extra = self.row(index)
        if key in self._allowed and key.startswith("Scan_"):
            return (extra == "" and 0.1 < scale[0] < 4.0 and max(scale) == min(scale)
                    and 10 < position[0] < 28 and 3 < position[1] < 12 and -7 < position[2] < 3.5)
        return (key in self._allowed and extra == "" and scale == [1, 1, 1]
                and 14.3 < position[0] < 16.6 and 9.7 < position[1] < 10.9
                and abs(position[2] - (8.19131 if key.startswith("EmberLinen") else 8.1847)) < 1e-6)

    def pose(self, index):
        """Return UE position in cm, (pitch, yaw, roll) in degrees and scale."""
        key, p, yaw, scale, _ = self.row(index)
        roll = 0.0
        if ((key == "RackTumbler" or key.startswith("RackTumbler_"))
                and all(abs(a - b) < 1e-6 for a, b in zip(scale, (1, -1, -1)))):
            roll, scale = 180.0, [1.0, 1.0, 1.0]
        return tuple(x * 100 for x in p), (0.0, yaw, roll), tuple(scale)

    def select(self, args, content):
        """Preflight all names, files, budgets and camera data before changing maps."""
        preset = args.preset or ("complete" if args.layer or args.group else "shell")
        default_view, names = PRESETS[preset]
        patterns = args.match or names.split()
        broad = preset in ("complete", "interior", "planting", "systems", "furnishing")
        limit = args.limit if args.limit is not None else (6000 if broad else 256)
        mesh_mib = args.mesh_mib if args.mesh_mib is not None else (1600 if broad else 160)
        if args.box:
            low, high = xyz(args.box[:3]), xyz(args.box[3:])
            if any(a > b for a, b in zip(low, high)):
                raise EditorError("Box minimum exceeds maximum")
        matches = set()
        for pattern in patterns:
            keys = [name for name in self.meshes if fnmatch.fnmatchcase(name, pattern)]
            if pattern in args.match and not keys:
                raise EditorError("No mesh matches --match")
            matches.update(keys)
        categories = {k: category(self.meshes[k]) for k in matches}
        filtered = Counter()
        rows, batches = [], defaultdict(list)
        for i, (key, pos, yaw, scale, extra) in enumerate(self.objects):
            if key not in matches:
                filtered["name"] += 1
                continue
            meta, group = self.meshes[key], categories[key]
            planted = group in ("backdrop", "planting")
            if ((preset == "interior" and planted) or (preset == "planting" and not planted)
                    or (preset == "systems" and group not in ("architecture", "equipment", "mechanisms"))
                    or (preset == "furnishing" and group != "rooms")
                    or (args.group and group not in args.group)
                    or (args.layer and (meta["layer"] or "base") not in args.layer)):
                filtered["layer"] += 1
                continue
            months = meta["season"]
            if args.season != "all" and months and args.season not in months.split(","):
                filtered["season"] += 1
                continue
            skip = omission(meta)
            if skip and not args.with_hidden:
                filtered[skip] += 1
                continue
            if args.box and not all(a <= v <= b for a, v, b in zip(low, pos, high)):
                filtered["box"] += 1
                continue
            rows.append(i)
            if not self.editable(i) and (args.instances == "all" or (args.instances == "plants" and planted)):
                batches[key].append(i)
        instances = {key: ids for key, ids in batches.items() if len(ids) > 1}
        actors = len(rows) - sum(len(ids) - 1 for ids in instances.values())
        if not rows:
            raise EditorError("No matching placements in this season and box")
        if actors > limit:
            raise EditorError(f"{actors} actors exceed --limit {limit}. Narrow the filter or raise the limit.")
        paths = {}
        size = 0
        for i in rows:
            key = self.row(i)[0]
            if key in paths:
                continue
            path = paths[key] = mesh_path(key)
            disk = Path(content) / (path.split(".")[0][len("/Game/"):] + ".uasset")
            if not disk.is_file():
                raise EditorError("Missing editor mesh. Check --content and install the matching uncooked assets.")
            size += disk.stat().st_size
        if size > mesh_mib * 1024**2:
            raise EditorError(f"{size / 1024**2:.2f} MiB of mesh packages exceed --mesh-mib {mesh_mib}")
        view = self.views.get(args.view or default_view)
        if not view:
            raise EditorError("Unknown camera. Check --view or the preset camera.")
        if not 1 < _real(view["fov"]) < 179 or math.dist(xyz(view["pos"]), xyz(view["aim"])) < 1e-5:
            raise EditorError("Invalid camera")
        return Selection(rows, view, paths, size, instances, dict(filtered))

    def operation(self, index, position_cm, rotation_deg, scale):
        """Validate the UE actor and encode only planar translation and yaw."""
        if not self.editable(index):
            raise EditorError(f"Reference object #{index} cannot be exported")
        key, old, yaw, original_scale, _ = self.row(index)
        x, y, z = xyz(position_cm)
        pitch, final_yaw, roll = xyz(rotation_deg)
        if (abs(z - old[2] * 100) > 0.001 or abs(angle(pitch)) > 0.001 or abs(angle(roll)) > 0.001
                or math.dist(xyz(scale), original_scale) > 0.00001):
            raise EditorError(f"#{index}: keep Z, pitch, roll and scale unchanged")
        op = {"row": index, "mesh": key, "x_m": round(x / 100, 6), "y_m": round(y / 100, 6),
              "yaw_deg": round(yaw + angle(final_yaw - yaw), 5)}
        self.checked(op)
        return op

    def checked(self, op):
        if not isinstance(op, dict) or set(op) != {"row", "mesh", "x_m", "y_m", "yaw_deg"}:
            raise EditorError("Invalid operation fields")
        i = op["row"]
        key, pos, yaw, scale, extra = self.row(i)
        if not self.editable(i) or op["mesh"] != key:
            raise EditorError(f"Disallowed edit at row {i}")
        x, y, a = (_real(op[k]) for k in ("x_m", "y_m", "yaw_deg"))
        if (math.dist(pos[:2], (x, y)) * 100 > MAX_SHIFT_CM + 1e-6
                or abs(a - yaw) > MAX_YAW_DEG + 1e-6):
            raise EditorError(f"#{i}: maximum move is {MAX_SHIFT_CM:g} cm and {MAX_YAW_DEG:g} degrees")
        if max(abs(x - pos[0]), abs(y - pos[1])) < 5e-7 and abs(a - yaw) < 5e-5:
            raise EditorError(f"#{i} has no change. Select only moved decorations.")
        return [key, [x, y, pos[2]], a, scale, extra]

    def patch(self, operations):
        data = {"format": PATCH_FORMAT, "world_sha256": self.sha, "operations": operations}
        self.apply(data)
        return data

    def apply(self, patch):
        if (not isinstance(patch, dict) or set(patch) != {"format", "world_sha256", "operations"}
                or patch["format"] != PATCH_FORMAT or patch["world_sha256"] != self.sha):
            raise EditorError("Wrong patch format or stale world fingerprint")
        ops = patch["operations"]
        if not isinstance(ops, list) or not 1 <= len(ops) <= 64:
            raise EditorError("Expected 1 to 64 changes")
        objects = self.objects.copy()
        seen = set()
        for op in ops:
            updated = self.checked(op)
            i = op["row"]
            if i in seen:
                raise EditorError(f"Duplicate edit at #{i}")
            seen.add(i)
            objects[i] = updated
        return {**self.doc, "objects": objects}


def write_new(path, data, *, pretty=False):
    path = Path(path)
    if path.suffix.lower() != ".json":
        raise EditorError("Use a new .json filename")
    payload = json.dumps(data, ensure_ascii=False, allow_nan=False, indent=2 if pretty else None,
                         separators=None if pretty else (",", ":")).encode()
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("xb") as stream:
        stream.write(payload)


def add_filters(parser):
    parser.add_argument("--preset", choices=sorted(PRESETS), help="default: shell, or complete with --layer/--group")
    parser.add_argument("--match", action="append", default=[], help="replace name filter with case-sensitive mesh globs")
    parser.add_argument("--layer", action="append", default=[], help="exact source layer, base means empty")
    parser.add_argument("--group", action="append", default=[], choices=GROUPS, help="editor group, repeatable")
    parser.add_argument("--instances", default="plants", choices=("plants", "all", "none"),
                        help="collapse repeated reference actors with ISM components")
    parser.add_argument("--with-hidden", action="store_true", help="include retired and normally hidden source parts")
    parser.add_argument("--box", nargs=6, type=float, metavar=("X0", "Y0", "Z0", "X1", "Y1", "Z1"),
                        help="keep object pivots in this world box, in metres")
    parser.add_argument("--view", help="world camera key to use instead of the preset camera")
    parser.add_argument("--season", choices=("spring", "summer", "autumn", "winter", "all"), default="summer")
    parser.add_argument("--limit", type=int, help="maximum mesh actors (256 for small presets, 6000 for broad ones)")
    parser.add_argument("--mesh-mib", type=int, help="maximum total .uasset size (160 or 1600 MiB)")


def describe(world, selection):
    count = sum(world.editable(i) for i in selection.rows)
    view = selection.view["key"]
    if not isinstance(view, str) or not re.fullmatch(r"[A-Za-z0-9_-]{1,128}", view):
        view = "(custom)"
    return (f"{len(selection.rows)}/{len(world.objects)} placements, {selection.actors} actors, "
            f"{len(selection.instances)} ISM groups, {len(selection.paths)} mesh packages, "
            f"{selection.size / 1024**2:.2f} MiB on disk, {count} support pose export, view {view}. "
            f"Omitted: {selection.omissions}")


def describe_row(world, index):
    key, (x, y, z), yaw, _, _ = world.row(index)
    return (f"{index:05d} {'EDIT' if world.editable(index) else 'REF':4s} {key} "
            f"x_m={x} y_m={y} z_m={z} yaw_deg={yaw}")


class EditorParser(argparse.ArgumentParser):
    """CLI diagnostics may be shared. Never echo argument values or OS messages."""

    def error(self, message):
        # argparse quotes invalid options, values and positional arguments.
        option = re.match(r"argument (--[a-z-]+):", message)
        reason = f"Invalid value for {option[1]}" if option else "Invalid arguments"
        super().error(f"{reason}. Run with --help for usage.")

    def failure(self, exc, args):
        from static_contacts import ContactError

        if isinstance(exc, FileExistsError):
            option = "--paired" if getattr(args, "paired", None) else "--out"
            reason = f"Destination already exists. Choose a new {option} location."
        elif isinstance(exc, OSError):
            option = "Editor files"
            if isinstance(exc.filename, str):
                path = Path(exc.filename)
                for name in ("world", "patch", "paired", "out", "content"):
                    value = getattr(args, name, None)
                    if value and (path == value or value in path.parents):
                        option = "--" + name
                        break
                if path == args.world.parent / "rigid.bin" and path != args.world:
                    option = "rigid.bin beside --world"
            if isinstance(exc, FileNotFoundError):
                reason = f"{option}: file or directory not found."
            elif isinstance(exc, PermissionError):
                reason = f"{option}: permission denied."
            else:
                reason = f"{option}: file I/O failed. Check paths, permissions and disk space."
        elif isinstance(exc, json.JSONDecodeError):
            reason = f"Invalid JSON at line {exc.lineno}, column {exc.colno}."
        elif isinstance(exc, UnicodeError):
            reason = "Invalid text encoding. Use UTF-8 JSON."
        elif isinstance(exc, (EditorError, ContactError)):
            reason = str(exc)
        elif isinstance(exc, KeyError):
            reason = "Missing required field in the world, patch or contact data."
        else:
            reason = f"Cannot process editor data ({type(exc).__name__}). Check the input format."
        super().error(reason)


def main(argv=None):
    parser = EditorParser(prog="world_edits.py", description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    plan = commands.add_parser("plan", help="inspect a subset without starting UE")
    plan.add_argument("--world", type=Path, required=True)
    plan.add_argument("--content", type=Path, help="uncooked Content folder, defaults to world.json's grandparent")
    plan.add_argument("--rows", action="store_true", help="list IDs, editability, meshes, positions (m) and yaw (deg)")
    add_filters(plan)
    apply = commands.add_parser("apply", help="revalidate a patch and write a separate world.json")
    apply.add_argument("--world", type=Path, required=True)
    apply.add_argument("--patch", type=Path, required=True)
    mode = apply.add_mutually_exclusive_group(required=True)
    mode.add_argument("--out", type=Path, help="editor preview only, without matching collision changes")
    mode.add_argument("--paired", type=Path, help="new directory for synchronized world.json and rigid.bin")
    args = parser.parse_args(argv)
    try:
        world = World(args.world)
        if args.command == "plan":
            selection = world.select(args, args.content or args.world.parent.parent)
            print(describe(world, selection))
            if args.rows:
                for i in selection.rows:
                    print(describe_row(world, i))
        else:
            patch = load_json(args.patch.read_bytes())
            if args.paired:
                from static_contacts import write_pair

                write_pair(world, patch, args.paired)
                print("Saved synchronized world.json and rigid.bin (--paired)")
            else:
                write_new(args.out, world.apply(patch))
                print(f"Saved {len(patch['operations'])} placements for editor preview only (--out)")
    except Exception as exc:
        parser.failure(exc, args)


if __name__ == "__main__":
    # In isolated Python, resolve the companion contact module beside this script.
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    main()
