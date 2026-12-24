# /// script
# requires-python = ">=3.10"
# dependencies = ["Pillow>=10"]
# ///
"""Compare matched, opaque, display-referred PNG captures. Inputs stay untouched."""
import argparse
import html
import json
import os
from pathlib import Path
import sys
from urllib.parse import quote

from PIL import Image, ImageChops


def collect(path):
    if path.is_file() and path.suffix.lower() == ".png":
        return {"frame": path}
    if path.is_dir():
        result = {p.relative_to(path).as_posix(): p for p in sorted(path.rglob("*"))
                  if p.is_file() and p.suffix.lower() == ".png"}
        if result:
            return result
    raise ValueError(f"请输入 PNG 文件或包含 PNG 的目录：{path}")


def load(path):
    with Image.open(path) as img:
        if img.format != "PNG" or img.is_animated or img.mode not in ("RGB", "RGBA", "L"):
            raise ValueError(f"需要单帧 8 位 RGB、RGBA 或灰度 PNG：{path}")
        if ("A" in img.getbands() and img.getchannel("A").getextrema()[0] < 255
                or "transparency" in img.info):
            raise ValueError(f"请先在一致的背景上合成不透明的画面：{path}")
        profile = tuple(img.info.get(k) for k in ("icc_profile", "gamma", "srgb"))
        return img.convert("RGB"), profile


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
    try:
        target = Path(os.path.relpath(path, root)).as_posix()
    except ValueError:  # Windows paths on different drives.
        return html.escape(path.as_uri(), quote=True)
    return html.escape(quote(target, safe="/."), quote=True)


def report(path, frames, before, after, threshold):
    parts = [f"""<!doctype html><html lang="zh-CN"><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>固定机位对比 · Afterlight</title>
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
td,th{{text-align:right;padding:.2rem}}td:first-child,th:first-child{{text-align:left}}
</style><body><h1>固定机位对比</h1>
<p>拖动滑块或使用方向键。左侧为 A，右侧为 B。变化面积按任一颜色通道差值大于 {threshold} 统计。亮度值为 8 位画面灰度，均值差异不能代表画质优劣。</p>"""]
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


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("before", type=Path)
    cli.add_argument("after", type=Path)
    cli.add_argument("--roi", nargs=5, action="append", default=[],
                     metavar=("NAME", "X", "Y", "WIDTH", "HEIGHT"))
    cli.add_argument("--view-roi", nargs=6, action="append", default=[],
                     metavar=("VIEW", "NAME", "X", "Y", "WIDTH", "HEIGHT"),
                     help="Apply only to a matching relative PNG path, using / separators")
    cli.add_argument("--threshold", type=int, default=8, help="Changed pixel cutoff, 0–255")
    cli.add_argument("--max-mae", type=float, help="Optional whole-frame limit, 0–255")
    cli.add_argument("--html", type=Path, help="New HTML path next to the source folders")
    args = cli.parse_args()
    if not 0 <= args.threshold <= 255 or (args.max_mae is not None and not 0 <= args.max_mae <= 255):
        cli.error("阈值必须在 0 到 255 之间")
    if args.before.is_dir() != args.after.is_dir():
        cli.error("输入应同为目录或同为单张 PNG")
    before, after = collect(args.before.resolve()), collect(args.after.resolve())
    if before.keys() != after.keys():
        cli.error(f"机位不匹配，只有 A 有 {sorted(before.keys()-after.keys())}，"
                  f"只有 B 有 {sorted(after.keys()-before.keys())}")
    selected = {key: list(args.roi) for key in before}
    for key, *region in args.view_roi:
        if key not in selected:
            cli.error(f"找不到机位：{key}")
        selected[key].append(region)
    frames, failed = {}, []
    for name in before:
        a, pa = load(before[name])
        b, pb = load(after[name])
        if a.size != b.size or pa != pb:
            cli.error(f"{name} 的尺寸或颜色配置不同，需统一后重新截帧")
        regions = {"full": metrics(a, b, args.threshold)}
        boxes = {}
        for label, *coords in selected[name]:
            x, y, w, h = map(int, coords)
            if (not label or label in regions or min(x, y) < 0 or min(w, h) < 1
                    or x + w > a.width or y + h > a.height):
                cli.error(f"{name} 的区域名称重复、为空或坐标越界：{label}")
            box = (x, y, x+w, y+h)
            boxes[label] = [x, y, w, h]
            regions[label] = metrics(a.crop(box), b.crop(box), args.threshold)
        frames[name] = {"width": a.width, "height": a.height, "regions": regions, "boxes": boxes}
        if args.max_mae is not None and regions["full"]["mae"] > args.max_mae:
            failed.append(name)
    if args.html:
        if args.html.suffix.lower() != ".html":
            cli.error("报告文件应使用 .html 后缀")
        report(args.html.absolute(), frames, before, after, args.threshold)
    print(json.dumps({"threshold": args.threshold, "max_mae": args.max_mae,
                      "exceeded": failed, "frames": frames}, ensure_ascii=True, indent=2))
    return 1 if failed else 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, ValueError, Image.DecompressionBombError) as problem:
        print(f"compare_views: {problem}", file=sys.stderr)
        sys.exit(2)
