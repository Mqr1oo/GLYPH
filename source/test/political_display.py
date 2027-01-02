"""Replay firmware rendering with actual header and sidebar functions.
Run at repository root with Pillow, a C++17 compiler and a directory for previews.
Test time and battery are synthetic. Font metrics approximate the physical panel.
"""
import os
import subprocess
import sys
import tempfile
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

out = Path(sys.argv[1]).resolve()
out.mkdir(parents=True, exist_ok=True)
root = Path(__file__).resolve().parents[1]
src = root / "Arduino"
ui = (src / "display_ui.ino").read_text(encoding="utf-8")
header = ui[:ui.index("// Scale bar")]
fonts = {}
for k, size in enumerate((8, 8, 10, 11, 12, 14)):
    try:
        fonts[k] = ImageFont.truetype("consola.ttf" if k < 3 else "arialbd.ttf", size)
    except OSError:
        fonts[k] = ImageFont.truetype("DejaVuSansMono.ttf", size)


def render(level, fix, card):
    cmds = subprocess.check_output([str(exe), str(level), str(fix), str(card)], cwd=d, text=True)
    im = Image.new("1", (250, 122), 1)
    g = ImageDraw.Draw(im)
    for line in cmds.splitlines():
        op, args = line.split(" ", 1)
        if op == "text":
            x, y, c, font, s = args.split(" ", 4)
            g.text((int(x), int(y)), s, font=fonts[int(font)], fill=int(c), anchor="ls")
            continue
        *p, c = map(int, args.split())
        if op == "clear":
            g.rectangle((0, 0, 249, 121), c)
        if op == "line":
            g.line(p, c)
        if op == "pixel":
            g.point(p, c)
        if op == "box":
            x, y, w, h = p
            g.rectangle((x, y, x+w-1, y+h-1), c)
        if op in ("dot", "ring"):
            x, y, r = p
            g.ellipse((x-r, y-r, x+r, y+r), c if op == "dot" else None, c)
    body = im.crop((0, 20, 220, 122)).histogram()[0]
    name = f"panel-{level}-{fix}-{card}"
    print(name, body, "black pixels after final draw")
    im.resize((750, 366), Image.Resampling.NEAREST).save(out / (name+".png"))
    assert body > 180, "blank panel after header"
    if level == 7:
        assert "ROMANIA" in cmds
    if level == 8:
        assert ("Brasov" if card else "Insert microSD") in cmds
    assert ("ring " in cmds) == bool(fix and card)
    return im.tobytes()


with tempfile.TemporaryDirectory() as work:
    d = Path(work)
    (d / "GLYPH").mkdir()
    (d / "GLYPH/POL2.GLP").write_bytes((root / "test/atlas/political2.glp").read_bytes())
    (d / "header.inc").write_text(header, encoding="utf-8")
    (d / "main.cpp").write_text((root / "test/political_display.cpp.in").read_text(), encoding="utf-8")
    exe = d / "panel.exe"
    compiler = [os.environ.get("CXX", "c++")]
    if os.environ.get("ZIG"):
        compiler = [os.environ["ZIG"], "c++", "-nostdlib++"]
    subprocess.run(compiler + ["-std=c++17", "-I", str(src), str(d/"main.cpp"), "-o", str(exe)], check=True)
    for level in (6, 7):
        assert render(level, 0, 0) == render(level, 0, 1)
    render(7, 1, 1)
    render(8, 1, 1)
    render(8, 0, 0)
