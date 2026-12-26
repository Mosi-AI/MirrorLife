# SPDX-License-Identifier: Apache-2.0
"""Use Tools > Execute Python Script to add the MirrorLife menu for this session."""

from pathlib import Path
import sys

import unreal as ue

if str(Path(__file__).resolve().parent) not in sys.path:
    sys.path.insert(0, str(Path(__file__).resolve().parent))

import ml_editor


def install():
    menus = ue.ToolMenus.get()
    root = "LevelEditor.MainMenu.Tools"
    tools = menus.extend_menu(root)
    menu = menus.find_menu(root + ".MirrorLife")
    if not menu:
        menu = tools.add_sub_menu("MirrorLife", "MirrorLife", "MirrorLife", "MirrorLife",
                                  "Inspect the house and export selected decorations")
    for action, label in (("setting", "New map · Table setting"),
                          ("shell", "New map · Villa outline (light)"),
                          ("complete", "New map · Full summer layout (large)"),
                          ("source", "New map · All source placements (seasons overlap)"),
                          ("storage", "New map · Storage and tools"),
                          ("facade", "New map · Facade"),
                          ("salon", "New map · Salon"),
                          ("kitchen", "New map · Kitchen"),
                          ("supper", "New map · Rooftop dinner"),
                          ("bath", "New map · Bath"),
                          ("court", "New map · Table tennis"),
                          ("recital", "New map · Recital room"),
                          ("systems", "New map · Architecture and mechanisms"),
                          ("furnishing", "New map · Rooms and furniture"),
                          ("interior", "New map · Rooms and structure (large)"),
                          ("planting", "New map · Landscape only (large)"),
                          ("export", "Export selected EDIT poses for preview"),
                          ("pair", "Export selected EDIT poses + contacts for local play")):
        entry = ue.ToolMenuEntry(name="MirrorLife_" + action, type=ue.MultiBlockType.MENU_ENTRY)
        entry.set_label(label)
        is_export = action in ("export", "pair")
        tip = {"pair": "Create a local world under Saved/MirrorLife/Worlds for -MLWorld",
               "export": "Save a patch and preview world under Saved/MirrorLifeDev"}
        entry.set_tool_tip(tip.get(action, "Create and open a new level in /Game/MirrorLifeDev"))
        entry.set_string_command(ue.ToolMenuStringCommandType.PYTHON, "",
                                 f"import ml_editor; ml_editor.quick('{action}')")
        menu.add_menu_entry("Export" if is_export else "Build", entry)
    menus.refresh_all_widgets()
    ue.log("MirrorLife | Tools > MirrorLife is available for this editor session")


if __name__ == "__main__":
    install()
