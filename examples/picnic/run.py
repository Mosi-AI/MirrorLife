"""Build and run the Qilan picnic in a separate project under build/picnic.

Set UE_ROOT to the folder containing Engine. Run setup with UE 5.9, its C++
toolchain, Node.js, ImageMagick 7 and FFmpeg on PATH. Run play for interactive
controls, review for eight fixed views or record for a 30 s MP4 (libx264).
For the offline WebGL version, open docs/picnic/index.html directly.
"""

import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
OUTPUT = ROOT / "build" / "picnic"
PROJECT = OUTPUT / "Unreal"
UPROJECT = PROJECT / "Qilan.uproject"
COMMON = [
    "-NoP4",
    "-NoAnalytics",
    "-NoLiveCoding",
    "-NoSplash",
    "-NoHDR",
    "-Unattended",
    "-NoScreenMessages",
]


def prepare():
    # Share the module definitions and rendering defaults without building the
    # residence, its asset commandlet or any previously installed game data.
    source = ROOT / "Unreal"
    for name in (
        "Qilan.uproject",
        "Config/DefaultInput.ini",
        "Source/Qilan.Target.cs",
        "Source/QilanEditor.Target.cs",
        "Source/Qilan/Qilan.Build.cs",
        "Source/Qilan/Qilan.cpp",
        "Source/QilanEditor/QilanEditor.Build.cs",
        "Source/QilanEditor/QilanEditor.cpp",
    ):
        dest = PROJECT / name
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(source / name, dest)
    for name in ("Picnic.h", "Picnic.cpp"):
        shutil.copy2(HERE / name, PROJECT / "Source/Qilan" / name)
    config = Path("Config/DefaultEngine.ini")
    settings = (source / config).read_text(encoding="utf-8")
    (PROJECT / config).write_text(
        settings.replace("/Script/Qilan.QilanGameMode", "/Script/Qilan.PicnicMode"), encoding="utf-8"
    )
    if sys.platform == "darwin":
        mac = PROJECT / "Config/Mac"
        mac.mkdir(exist_ok=True)
        (mac / "MacEngine.ini").write_text(
            "[/Script/MacTargetPlatform.XcodeProjectSettings]\n"
            "bUseAutomaticCodeSigning=False\nbMacSignToRunLocally=True\n"
            "[Audio]\nPlatformHeadroomDB=-3\n",
            encoding="utf-8",
        )
    subprocess.run(["node", HERE / "export.cjs"], cwd=ROOT, check=True)


def capture(editor, review):
    args = [
        "-RenderOffscreen",
        "-ForceRes",
        "-ResX=1920",
        "-ResY=1080",
        "-nosound",
        "-usefixedtimestep",
        "-fps=30",
        "-PicnicTake",
    ]
    with TemporaryDirectory(dir=OUTPUT) as tmp:
        frames = Path(tmp)
        if review:
            args.append("-PicnicReview")
        subprocess.run([*editor, *args, f"-QFolder={frames}"], check=True)
        count = 8 if review else 900
        shots = [frames / f"Picnic_{n:04}.png" for n in range(count)]
        if not all(frame.is_file() and frame.stat().st_size for frame in shots):
            raise SystemExit(f"Expected {count} UE frames. Check the Qilan log.")
        if review:
            folder = OUTPUT / "review"
            folder.mkdir(exist_ok=True)
            for shot in shots:
                shot.replace(folder / shot.name)
            print(folder)
            return
        movie = frames / "picnic.mp4"
        subprocess.run(
            [
                "ffmpeg",
                "-nostdin",
                "-v",
                "error",
                "-framerate",
                "30",
                "-i",
                frames / "Picnic_%04d.png",
                "-i",
                OUTPUT / "art/Garden.wav",
                "-t",
                "30",
                "-vf",
                "scale=out_color_matrix=bt709,format=yuv420p",
                "-color_trc",
                "bt709",
                "-color_primaries",
                "bt709",
                "-colorspace",
                "bt709",
                "-c:v",
                "libx264",
                "-crf",
                "16",
                "-preset",
                "fast",
                "-c:a",
                "aac",
                "-b:a",
                "192k",
                "-movflags",
                "+faststart",
                "-metadata",
                "title=MirrorLife · UE5 草地野餐",
                "-metadata",
                "comment=Basket texture adapted from MirrorLife · Mosi-AI "
                "https://huggingface.co/datasets/umiskky/MirrorLife-Assets "
                "(CC BY 4.0 https://creativecommons.org/licenses/by/4.0/). "
                "Linen by Poly Haven https://polyhaven.com/a/rough_linen",
                movie,
            ],
            check=True,
        )
        print(movie.replace(OUTPUT / movie.name))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("setup", "play", "review", "record"))
    parser.add_argument(
        "--ue-root",
        type=Path,
        default=os.environ.get("UE_ROOT"),
        help="UE 5.9 directory containing Engine (defaults to UE_ROOT)",
    )
    args = parser.parse_args()
    if not args.ue_root:
        parser.error("Set UE_ROOT or pass --ue-root.")
    engine = args.ue_root.resolve() / "Engine"
    if sys.platform == "darwin":
        platform = "Mac"
        build = engine / "Build/BatchFiles/Mac/Build.sh"
        binary = engine / "Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor"
    elif sys.platform == "win32":
        platform = "Win64"
        build = engine / "Build/BatchFiles/Build.bat"
        binary = engine / "Binaries/Win64/UnrealEditor.exe"
    else:
        parser.error("The UE launcher supports macOS and Windows.")
    if not binary.is_file() or not build.is_file():
        parser.error("Check UE_ROOT and the Unreal Editor installation.")
    if args.action == "setup":
        for tool in ("node", "magick", "ffmpeg"):
            if not shutil.which(tool):
                parser.error(f"Missing executable on PATH: {tool}")
        prepare()
        subprocess.run(
            [
                build,
                "QilanEditor",
                platform,
                "Development",
                f"-Project={UPROJECT}",
                "-WaitMutex",
                "-MaxParallelActions=3",
            ],
            cwd=engine.parent,
            check=True,
        )
        subprocess.run(
            [
                binary,
                UPROJECT,
                "-run=pythonscript",
                f"-abslog={OUTPUT / 'materials.log'}",
                f"-script={HERE / 'materials.py'}",
                "-AllowCommandletRendering",
                "-RenderOffscreen",
                "-nosound",
                *COMMON,
            ],
            check=True,
        )
        return
    if (
        not (PROJECT / "Content/Picnic/M_Picnic_Crumb.uasset").is_file()
        or not (PROJECT / "Content/PicnicData/Scene.bin").is_file()
    ):
        parser.error("Run setup first.")
    editor = [
        binary,
        UPROJECT,
        "/Engine/Maps/Entry?game=/Script/Qilan.PicnicMode",
        "-game",
        "-DisablePython",
        *COMMON,
        f"-abslog={OUTPUT / (args.action + '.log')}",
        "-ini:Engine:[SystemSettings]:r.Streaming.PoolSize=512,"
        "[SystemSettings]:r.Shadow.Virtual.MaxPhysicalPages=1536",
    ]
    if args.action == "play":
        subprocess.run([*editor, "-windowed", "-ResX=1600", "-ResY=900", "-ForceRes"], check=True)
    else:
        capture(editor, args.action == "review")


if __name__ == "__main__":
    main()
