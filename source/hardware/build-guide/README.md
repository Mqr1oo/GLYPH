# GLYPH build guide

The illustrated, step-by-step build guide (A4 landscape PDF, LEGO-manual style).
The finished PDF is published in the public repository as `docs/GLYPH-build-guide.pdf`.

```
python tools/build_guide.py
node tools/print_guide.mjs <puppeteer-core dir> <chrome.exe> [--png]
```

`build_guide.py` writes `out/guide.html` and `out/img/`; `print_guide.mjs` prints
`out/GLYPH-build-guide.pdf` (and page previews in `out/preview/` with `--png`).
Fonts load from Google Fonts, so print with internet.

- `photos/`: the photos of the original guide, background removed.
- `parts/`: each part cut out of the parts photo (`tools/split_parts.py`).
- `3mf/`: plate renders and the cover photo, from the .3mf.
- Steps, captions and marks live in `build_guide.py`. Marks (arrows, rings,
  labels, "click", "push") use the photo's own pixel coordinates.
