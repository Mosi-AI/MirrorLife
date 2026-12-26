# SPDX-License-Identifier: Apache-2.0
"""Inspect, edit and animate a MirrorLife resident. Python 3.10+, no packages.

Run from the repository root after downloading the data repository.

    python examples/residents/replay.py --assets ../MirrorLife-Assets --list
    python examples/residents/replay.py --assets ../MirrorLife-Assets --clip tea --time 4.1 --slot 39
    python examples/residents/replay.py --assets ../MirrorLife-Assets --clip tea --glb tea.glb --local
    python examples/residents/replay.py --assets ../MirrorLife-Assets --clip sweep --csv sweep.csv
    python examples/residents/replay.py --assets ../MirrorLife-Assets --clip sweep --edited sweep.csv --bin edited.bin

Set --edited to the modified CSV to render your own variant. Use --glb without
--local to line up with the house. Keep the two court clips in world space.
"""

from __future__ import annotations

import argparse
import csv
import json
import math
import os
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "src"))
from residents import Clip, animate
from residents.motion import ResidentError


class Parser(argparse.ArgumentParser):
    hint = "missing or ambiguous arguments. Use --assets. See --help."

    def error(self, message):
        # Some Python versions include raw arguments here even with exit_on_error=False.
        super().error(self.hint)

    def report(self, message):
        """Show a diagnostic supplied by the application, never argparse's raw message."""
        super().error(message)


def main() -> None:
    parser = Parser(prog="replay.py", description=__doc__, exit_on_error=False,
                    formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--assets", required=True, type=Path, help="root of the MirrorLife-Assets dataset")
    parser.add_argument("--list", action="store_true", help="list clips and exit")
    parser.add_argument("--clip", default="tea", help="motion key, as shown by --list")
    parser.add_argument("--time", type=float, default=0, metavar="SECONDS", help="time to inspect")
    parser.add_argument("--slot", type=int, help="rigid part to inspect, defaults to the root")
    parser.add_argument("--edited", type=Path, help="use edited poses from a CSV instead of the source clip")
    parser.add_argument("--csv", type=Path, help="write every slot of every frame")
    parser.add_argument("--bin", type=Path, help="write the edited RLC1 file")
    parser.add_argument("--glb", type=Path, help="write a complete animated binary glTF")
    parser.add_argument("--local", action="store_true", help="place the first root at the origin in --glb")
    try:
        args, extras = parser.parse_known_args()
    except argparse.ArgumentError as exc:
        if exc.argument_name == "--time":
            parser.report("--time expects a number of seconds")
        if exc.argument_name == "--slot":
            parser.report("--slot expects an integer")
        if exc.argument_name:
            parser.report(f"invalid or missing value for {exc.argument_name}. See --help.")
        parser.report(parser.hint)
    if extras:
        parser.report("unknown option or extra argument. See --help.")
    outputs = {"--bin": args.bin, "--csv": args.csv, "--glb": args.glb}

    try:
        catalog = json.loads((args.assets / "motions/index.json").read_bytes())["clips"]
        if args.list:
            for key, entry in catalog.items():
                print(f"{key:10} {entry['frames']:5} frames  {entry['hz']:3} Hz  {entry['parts']:2} parts")
            return
        if args.clip not in catalog:
            parser.report("unknown --clip. Use --list to see available clips.")
        entry = catalog[args.clip]
        model = entry["model"]
        if not model.isidentifier() or not args.clip.isidentifier():
            parser.report("invalid asset key")
        rig = json.loads((args.assets / "robots/index.json").read_bytes())["models"][model]
        slots = rig["slots"]
        slot = rig["root_slot"] if args.slot is None else args.slot
        if not (0 <= slot < len(slots)):
            parser.report(f"--slot must be 0 through {len(slots) - 1}")
        if not math.isfinite(args.time):
            parser.report("--time expects a finite number of seconds")
        if args.local and not args.glb:
            parser.report("--local requires --glb")
        paths = {option: path.resolve() for option, path in outputs.items() if path}
        if len(set(paths.values())) != len(paths):
            parser.report("provide different output files")
        for option, path in paths.items():
            if path.exists():
                parser.report(f"{option} output already exists, choose a different name")

        if args.edited:
            clip = Clip.from_csv(args.edited, parts=len(slots), hz=entry["hz"])
        else:
            clip = Clip.read(args.assets / "motions" / f"{args.clip}.bin")
            if (clip.parts, clip.frames, clip.hz) != (entry["parts"], entry["frames"], entry["hz"]):
                parser.report("clip header differs from motions/index.json")
        if clip.parts != len(slots):
            parser.report("motion does not fit the model")
        loop = entry["loop"]
        pose = clip.sample(args.time, loop=loop)[slot]
        print(f"{args.clip} | {clip.frames} frames at {clip.hz} Hz | slot {slot} {slots[slot]}")
        print("world cm XYZ    ", *(f"{x:.5f}" for x in pose[:3]))
        print("world XYZW      ", *(f"{x:.7f}" for x in pose[3:]))
        print("glTF metres XYZ ", *(f"{x:.6f}" for x in pose.gltf()[0]))
        print("glTF XYZW       ", *(f"{x:.7f}" for x in pose.gltf()[1]))
        if args.csv:
            clip.to_csv(args.csv)
        if args.bin:
            clip.write(args.bin)
        if args.glb:
            origin = clip.at(0, rig["root_slot"])[:3] if args.local else (0, 0, 0)
            animate(args.assets / "robots" / f"{model}.glb", clip, slots, args.glb,
                    origin_cm=origin, close_loop=loop)
        for option in paths:
            print(f"wrote {option} output")
    except OSError as exc:
        # File errors can contain private names in both the message and filename.
        options = {path: option for option, path in outputs.items()}
        options[args.edited] = "--edited"
        source = options.get(Path(exc.filename), "--assets") if exc.filename else "file I/O"
        reason = os.strerror(exc.errno) if exc.errno else "operation failed"
        parser.report(f"{source}: {reason}")
    except ResidentError as exc:
        parser.report(str(exc))
    except csv.Error:
        parser.report("cannot read --edited. Check the CSV layout and cell lengths.")
    except (ValueError, TypeError, LookupError, AttributeError, ArithmeticError, RuntimeError, struct.error):
        parser.report("invalid resident data. Check --assets and any --edited CSV.")


if __name__ == "__main__":
    main()
