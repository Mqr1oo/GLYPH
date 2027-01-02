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
for k, size in enumerate((8, 8, 10, 11, 12, 14, 32)):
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
        if op in ("round","outline"):
            x,y,w,h,r = p
            g.rounded_rectangle((x,y,x+w-1,y+h-1),radius=r,outline=c,fill=c if op=="round" else None)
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
    if level >= 9:
        assert {9:"Joining Wi-Fi",10:"47%",11:"Update stopped",12:"100%"}[level] in cmds
        return im.tobytes()
    if level == 7:
        assert "ROMANIA" in cmds
    if level == 8:
        assert ("Brasov" if card else "Insert microSD") in cmds
    if 2 <= level <= 5:
        assert {2:"Medical ID",3:"LAST SEEN",4:"APPELER",5:"PUBLIC LoRa"}[level] in cmds
        return im.tobytes()
    if level == 1:
        assert "STANDBY" in cmds and "Emergency contact" in cmds
        assert ("45.66000,25.60000" in cmds) == bool(fix)
        assert ("14:36Z UTC" in cmds) == bool(fix)
        assert ("ALT 852m" in cmds) == bool(fix)
        assert ("NO VALID FIX" in cmds) != bool(fix)
        if not card:
            assert cmds.count("ABCDEFGHIJKLMNOPQRSTUVWXYZ1234567890XY") == 2
        for line in cmds.splitlines():
            if line.startswith("text "):
                _, x, y, _, font, content = line.split(" ", 5)
                assert int(x)+len(content)*(5 if font == "1" else 6) <= 250, line
                assert int(y) <= 121
        return im.tobytes()
    if level == 0:
        assert "STANDBY" in cmds and "100%" in cmds and "12 " in cmds
        assert ("-12.3 C" if card else "-- C") in cmds
        assert ("82% RH" if card else "--% RH") in cmds
        assert ("GPS FIX" if fix else "NO FIX") in cmds
        return im.tobytes()
    assert ("ring " in cmds) == bool(fix and card)
    return im.tobytes()


with tempfile.TemporaryDirectory() as work:
    d = Path(work)
    (d / "GLYPH").mkdir()
    (d / "GLYPH/POL2.GLP").write_bytes((root / "test/atlas/political2.glp").read_bytes())
    sleep = (src / "sleep_standby.ino").read_text(encoding="utf-8")
    snapshot = sleep[sleep.index("static void renderStandbySnapshot"):sleep.index("void evaluateSleep(")]
    for private in ("medField", "myName", "fieldFix", "getGpsPosition"):
        assert private not in snapshot
    medical = (src / "glyph_medical.ino").read_text(encoding="utf-8")
    rescue = medical[medical.index("static void rescueRows"):medical.index("// English labels")]
    radio = (src / "glyph_mt.ino").read_text(encoding="utf-8")
    (d / "find.inc").write_text(radio[radio.index("static MtTx *findPacket="):
                                      radio.index("// From loop() and standby: at most one packet")], encoding="utf-8")
    (d / "standby.inc").write_text(snapshot+rescue, encoding="utf-8")
    ota = (src / "glyph_wifi_ota.ino").read_text(encoding="utf-8")
    (d / "ota.inc").write_text(ota[ota.index("static void drawOtaPanel("):ota.index("static bool wotaCoversPage()")], encoding="utf-8")
    (d / "header.inc").write_text(header, encoding="utf-8")
    (d / "main.cpp").write_text((root / "test/political_display.cpp.in").read_text(), encoding="utf-8")
    exe = d / "panel.exe"
    compiler = [os.environ.get("CXX", "c++")]
    if os.environ.get("ZIG"):
        compiler = [os.environ["ZIG"], "c++", "-nostdlib++"]
    subprocess.run(compiler + ["-std=c++17", "-I", str(src), str(d/"main.cpp"), "-o", str(exe)], check=True)
    for lang in range(6):
        viewed = subprocess.check_output([str(exe),"4","1","1"], cwd=d, text=True,
                                         env=dict(os.environ, PASSPORT_LANG=str(lang)))
        assert "Emergency contact +1 202 555 0142" in viewed
        assert "50 40 0 2 Emergency contact" in viewed
    for screen in range(2, 6):
        render(screen, 1, 1)
    render(1, 1, 1)
    render(1, 0, 0)
    render(0, 0, 0)
    render(0, 1, 1)
    for level in (6, 7):
        assert render(level, 0, 0) == render(level, 0, 1)
    render(7, 1, 1)
    render(8, 1, 1)
    render(8, 0, 0)
    for level in range(9,13):
        render(level, 1, 1)
