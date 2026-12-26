# Menu typography

The game uses a texture atlas so its bilingual menus and score digits work on a clean Windows machine. The release already contains the generated files. Run this only to change the labels in `labels.json`.

Install Python 3.10+ and Pillow (reference build 13.0.0). The font and its OFL notice are pinned to the Google Fonts repository in [font.json](font.json). From the repository root, use a fresh working directory.

```powershell
python -m pip install Pillow==13.0.0
$spec = Get-Content -Raw tools/menu/font.json | ConvertFrom-Json
New-Item -ItemType Directory build/type
Invoke-WebRequest -Uri $spec.'NotoSansSC.ttf'.url -OutFile build/type/NotoSansSC.ttf
python tools/menu/build_labels.py --font build/type/NotoSansSC.ttf --out build/type/menu
```

The tool checks the font's SHA-256 before rendering. Copy the two outputs together into your development copy.

| Output | Project destination |
| --- | --- |
| `Journal.png` | `Unreal/Content/QilanData/FrontDoor/Journal.png` |
| `MLType.inl` | `Unreal/Source/Qilan/MLType.inl` |

Rebuild the game, check both languages and play one rally. The asset verifier will flag a changed atlas. Keep the downloaded original when testing a custom build. The included OFL notice is in `Unreal/ThirdParty/world/Licenses/Noto-Sans-SC-OFL.txt`.
