# /// script
# requires-python = ">=3.10"
# dependencies = ["Pillow>=10"]
# ///
"""Compare matched, opaque 8-bit PNG captures. Inputs stay untouched."""
import argparse
from contextlib import nullcontext
import html
import json
import os
from pathlib import Path
import stat
import sys
from tempfile import TemporaryDirectory
from urllib.parse import quote
import warnings

try:
    from PIL import Image, ImageChops
except ImportError:
    print("compare_views 需要 Pillow 10+，可使用 uv run 运行本脚本", file=sys.stderr)
    sys.exit(2)


class ReviewError(Exception):
    """Only fixed, non-sensitive messages may cross the CLI boundary."""


class Parser(argparse.ArgumentParser):
    def error(self, message):
        # argparse otherwise quotes potentially private paths, values and flags.
        self.exit(2, "compare_views 参数不正确，请用 --help 查看输入和报告选项\n")


def local_path(value):
    path = value.absolute()
    if (path.anchor.startswith(("//", "\\\\")) or ".." in path.parts
            or (os.name == "nt" and any(":" in part for part in path.parts[1:]))):
        raise ReviewError("请使用本地规范路径，避免网络共享、相对上跳及备用数据流")
    return path


def safe_input(value):
    path = local_path(value)
    # Check intermediate components too. On Windows a junction is not a symlink.
    for item in (*reversed(path.parents), path):
        st = item.lstat()
        if (stat.S_ISLNK(st.st_mode) or
                getattr(st, "st_file_attributes", 0) & getattr(stat, "FILE_ATTRIBUTE_REPARSE_POINT", 0x400)):
            raise ReviewError("输入与输出目录不可经过符号链接或重定向目录")
    if path.resolve(strict=True) != path:
        raise ReviewError("请指定真实文件或目录")
    return path


def walk_error(_):
    raise ReviewError("无法读取输入目录，请核对访问权限")


def collect(path):
    if path.is_file() and path.suffix.lower() == ".png":
        return {"frame": path}
    if path.is_dir():
        result = {}
        for folder, dirs, files in os.walk(path, onerror=walk_error, followlinks=False):
            parent = Path(folder)
            for name in dirs:
                safe_input(parent / name)
            for name in files:
                p = parent / name
                if p.suffix.lower() == ".png":
                    if not safe_input(p).is_file():
                        raise ReviewError("输入应为普通 PNG 文件")
                    result[p.relative_to(path).as_posix()] = p
        if result:
            return dict(sorted(result.items()))
    raise ReviewError("请输入 PNG 文件或包含 PNG 的目录")


def load(path):
    # Pillow exposes 16-bit truecolour PNGs as RGB after dropping their low bytes.
    with path.open("rb") as source:
        header = source.read(26)
        if (len(header) != 26 or header[:16] != b"\x89PNG\r\n\x1a\n\x00\x00\x00\rIHDR"
                or header[24] != 8 or header[25] not in (0, 2, 6)):
            raise ReviewError("需要单帧 8 位 RGB、RGBA 或灰度 PNG")
        source.seek(0)
        with Image.open(source, formats=("PNG",)) as img:
            if img.is_animated or img.mode not in ("RGB", "RGBA", "L"):
                raise ReviewError("需要单帧 8 位 RGB、RGBA 或灰度 PNG")
            img.load()
            if ("A" in img.getbands() and img.getchannel("A").getextrema()[0] < 255
                    or "transparency" in img.info):
                raise ReviewError("请先在一致的背景上合成不透明的画面")
            profile = tuple(img.info.get(k) for k in ("icc_profile", "gamma", "srgb", "chromaticity"))
            return img.convert("RGB"), profile


def save_pixels(im, path):
    # Never pass through PNG chunks, original trailers, EXIF or Pillow's info dict.
    with Image.new("RGB", im.size) as clean, path.open("xb") as stream:
        clean.paste(im)
        clean.save(stream, format="PNG")


def mean(hist):
    return sum(value * n for value, n in enumerate(hist)) / sum(hist)


def metrics(a, b, threshold):
    diff = ImageChops.difference(a, b)
    r, g, blue = diff.split()
    peak = ImageChops.lighter(ImageChops.lighter(r, g), blue).histogram()
    count = sum(peak)
    # Mean absolute error in the delivered 8-bit image, not linear irradiance.
    mae = sum(i % 256 * n for i, n in enumerate(diff.histogram())) / (count * 3)
    return {"mae": mae, "changed_pct": 100 * sum(peak[threshold + 1:]) / count,
            "before_luma": mean(a.convert("L").histogram()),
            "after_luma": mean(b.convert("L").histogram())}


def link(path, root):
    # Keep the exported report relocatable; never fall back to a file URI.
    if root.resolve() != root or not path.is_relative_to(root):
        raise ReviewError("请把 HTML 放在两组截图的共同上级目录中")
    return html.escape(quote(path.relative_to(root).as_posix(), safe="/."), quote=True)


def report(path, frames, before, after, threshold, *, share=False):
    parts = [f"""<!doctype html><html lang="zh-CN"><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>MirrorLife · 固定机位对比</title>
<style>
*{{box-sizing:border-box}}body{{background:#131719;color:#eef2f0;margin:3vw auto;padding:0 4vw;max-width:1320px;font:16px/1.5 system-ui,sans-serif}}
h1{{font-size:1.6rem}} h2{{font-size:1.1rem;overflow-wrap:anywhere}}p{{color:#b8cac5}}
article{{padding:1.2rem 0 2.5rem;border-top:1px solid #45524f}}.pair{{position:relative;--x:50%}}
img{{display:block;width:100%}}.a{{position:absolute;inset:0;clip-path:inset(0 calc(100% - var(--x)) 0 0)}}
.pair::after{{position:absolute;content:"";inset:0 auto 0 var(--x);width:1px;background:#ffe5a1}}
.region{{position:absolute;outline:2px dashed #65ffe4;box-shadow:0 0 0 3px #1237;pointer-events:none}}
.region b{{position:absolute;background:#102524;color:#86fff0;font-size:.82rem;line-height:1.4;padding:0 .3rem}}
#show:checked~article .region{{display:block}}.region{{display:none}}label[for=show]{{display:inline-block;margin:0 0 1rem .5rem}}
label{{display:flex;gap:1em;align-items:center;margin-top:.6rem}}input{{flex:1;accent-color:#ffe5a1}}
table{{font-variant-numeric:tabular-nums;font-size:.92rem;width:100%;margin-top:1rem}}
td,th{{text-align:right;padding:.2rem;overflow-wrap:anywhere}}td:first-child,th:first-child{{text-align:left}}
</style><body><h1>固定机位对比</h1>
<p>拖动滑块或使用方向键。左侧为 A，右侧为 B。变化面积按任一颜色通道差值大于 {threshold} 统计。亮度值为 8 位画面灰度，均值差异不能代表画质优劣。</p>"""]
    if share:
        parts.append("<p>分享副本已按序编号并移除文件元数据。请另查画面内可见的信息，整份目录一起分享。</p>")
    else:
        parts.append("<p>本地报告直接引用原图。对外分享请改用 <code>--share</code>，再检查画面内容。</p>")
    if any(f["boxes"] for f in frames.values()):
        parts.append('<input type="checkbox" id="show" checked><label for="show">显示采样框</label>')
    for key, frame in frames.items():
        title = key if key != "frame" else f"{before[key].name} → {after[key].name}"
        overlays, labels = [], {}
        for i, (name, box) in enumerate(frame["boxes"].items(), 1):
            x, y, w, h = box
            sx, sy = 100 / frame["width"], 100 / frame["height"]
            align = ("right:0" if x+w/2 > frame["width"]/2 else "left:0")
            align += ";bottom:100%" if y*sy > 15 else ";top:0"
            overlays.append(f'<span class="region" style="left:{x*sx}%;top:{y*sy}%;'
                            f'width:{w*sx}%;height:{h*sy}%"><b style="{align}">{i}</b></span>')
            labels[name] = f"{i} · {html.escape(name)} <small>({x}, {y}) {w}×{h}</small>"
        parts.append(f"""<article><h2>{html.escape(title)} · {frame['width']} × {frame['height']}</h2>
<div class="pair"><img alt="B" src="{link(after[key],path.parent)}">
<img class="a" alt="A" src="{link(before[key],path.parent)}">{''.join(overlays)}</div>
<label>A<input type="range" min="0" max="100" value="50" aria-label="两帧分界"
oninput="this.parentNode.previousElementSibling.style.setProperty('--x',this.value+'%')">B</label>
<table><tr><th>区域</th><th>RGB 平均绝对差</th><th>变化面积</th><th>A 亮度</th><th>B 亮度</th></tr>""")
        for name, data in frame["regions"].items():
            caption = "全图" if name == "full" else labels[name]
            parts.append(f"<tr><td>{caption}</td><td>{data['mae']:.3f}</td>"
                         f"<td>{data['changed_pct']:.2f}%</td><td>{data['before_luma']:.2f}</td>"
                         f"<td>{data['after_luma']:.2f}</td></tr>")
        parts.append("</table></article>")
    parts.append("</body></html>")
    with path.open("x", encoding="utf-8") as stream:
        stream.write("\n".join(parts))


def compare(args, before, after, output, work):
    selected = {key: list(args.roi) for key in before}
    for key, *region in args.view_roi:
        if key not in selected:
            raise ReviewError("找不到机位，请使用相对 PNG 路径和正斜线")
        selected[key].append(region)

    frames, failed, a_files, b_files = {}, [], {}, {}
    if work:
        for side in ("a", "b"):
            (work / side).mkdir(mode=0o700)
    for i, name in enumerate(before, 1):
        key = f"view-{i:03}" if work else name
        a, pa = load(before[name])
        b, pb = load(after[name])
        if a.size != b.size or pa != pb:
            raise ReviewError("对应图片的尺寸或颜色配置不同，需统一后重新截帧")
        regions = {"full": metrics(a, b, args.threshold)}
        boxes, used = {}, {"full"}
        for n, (label, *coords) in enumerate(selected[name], 1):
            try:
                x, y, w, h = map(int, coords)
            except ValueError:
                raise ReviewError("区域坐标和尺寸必须为整数") from None
            if (not label.strip() or label in used or min(x, y) < 0 or min(w, h) < 1
                    or x + w > a.width or y + h > a.height):
                raise ReviewError("区域名重复、为空或坐标越界，请核对机位和选区")
            used.add(label)
            public_label = f"roi-{n:02}" if work else label
            box = (x, y, x+w, y+h)
            boxes[public_label] = [x, y, w, h]
            regions[public_label] = metrics(a.crop(box), b.crop(box), args.threshold)
        frames[key] = {"width": a.width, "height": a.height, "regions": regions, "boxes": boxes}
        if args.max_mae is not None and regions["full"]["mae"] > args.max_mae:
            failed.append(key)
        if work:
            for side, image, files in (("a", a, a_files), ("b", b, b_files)):
                files[key] = work / side / f"{key}.png"
                save_pixels(image, files[key])

    data = json.dumps({"threshold": args.threshold, "max_mae": args.max_mae,
                       "exceeded": failed, "frames": frames}, ensure_ascii=True, indent=2)
    if work:
        report(work / "index.html", frames, a_files, b_files, args.threshold, share=True)
        (work / "metrics.json").write_text(data + "\n", encoding="ascii")
        # Create the requested directory exclusively, after all pairs pass.
        # The HTML is published last. No original folder is ever copied.
        output.mkdir(mode=0o700)
        for item in ("a", "b", "metrics.json", "index.html"):
            (work / item).rename(output / item)
    elif output:
        report(output, frames, before, after, args.threshold)
    print(data)
    return 1 if failed else 0


def main():
    cli = Parser(prog="compare_views.py", description=__doc__, allow_abbrev=False)
    cli.add_argument("before", type=Path)
    cli.add_argument("after", type=Path)
    cli.add_argument("--roi", nargs=5, action="append", default=[],
                     metavar=("NAME", "X", "Y", "WIDTH", "HEIGHT"))
    cli.add_argument("--view-roi", nargs=6, action="append", default=[],
                     metavar=("VIEW", "NAME", "X", "Y", "WIDTH", "HEIGHT"),
                     help="Apply only to a matching relative PNG path, using / separators")
    cli.add_argument("--threshold", type=int, default=8, help="Changed pixel cutoff, 0–255")
    cli.add_argument("--max-mae", type=float, help="Optional whole-frame limit, 0–255")
    mode = cli.add_mutually_exclusive_group()
    mode.add_argument("--html", type=Path, help="Local report referencing original images and names")
    mode.add_argument("--share", type=Path, metavar="NEW_DIRECTORY",
                      help="New portable report with numbered views and clean RGB copies. Check visible content.")
    args = cli.parse_args()
    if not 0 <= args.threshold <= 255 or (args.max_mae is not None and not 0 <= args.max_mae <= 255):
        raise ReviewError("阈值必须在 0 到 255 之间")
    a, b = safe_input(args.before), safe_input(args.after)
    if a.is_dir() != b.is_dir():
        raise ReviewError("输入应同为目录或同为单张 PNG")
    output = args.share or args.html
    if output:
        output = local_path(output)
        if not safe_input(output.parent).is_dir() or os.path.lexists(output):
            raise ReviewError("请在已有目录下指定全新的报告文件或分享目录")
        if args.share and a.is_dir() and any(output.is_relative_to(x) for x in (a, b)):
            raise ReviewError("分享目录请放在两组输入目录之外")
        if args.html and output.suffix.lower() != ".html":
            raise ReviewError("报告文件应使用 .html 后缀")
    before, after = collect(a), collect(b)
    if before.keys() != after.keys():
        raise ReviewError("两组机位不匹配，请核对相对路径和大小写")
    scratch = TemporaryDirectory(prefix=".review-", dir=output.parent) if args.share else nullcontext()
    with scratch as folder:
        return compare(args, before, after, output, Path(folder) if folder else None)


if __name__ == "__main__":
    try:
        with warnings.catch_warnings():
            warnings.simplefilter("error")
            sys.exit(main())
    except ReviewError as problem:
        print(f"compare_views {problem}", file=sys.stderr)
    except (Exception, KeyboardInterrupt):
        # Library and OS exception messages can contain file paths or embedded metadata.
        print("compare_views 无法读取输入或写入报告，请核对图片、路径及输出权限", file=sys.stderr)
    sys.exit(2)
