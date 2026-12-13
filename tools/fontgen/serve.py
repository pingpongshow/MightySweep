"""Makes src/common/font_data.c: run this, then open http://127.0.0.1:8793 in a browser
(http://127.0.0.1:8793/?h4 for font_data_h4.c, the NanoVNA-H4's).

The page draws the glyphs (Barlow Semi Condensed, SIL OFL 1.1) and posts their coverage here."""
import http.server, json, os
HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "..", "src", "common", "font_data%s.c")

def rle(p):
    """Bytes of (coverage << 4 | run - 1), runs of 1 to 16 pixels."""
    o, i = [], 0
    while i < len(p):
        n = 1
        while i + n < len(p) and n < 16 and p[i + n] == p[i]: n += 1
        o.append(p[i] << 4 | (n - 1)); i += n
    return o

def raw(p):
    return [p[i] << 4 | (p[i + 1] if i + 1 < len(p) else 0) for i in range(0, len(p), 2)]

def make(fonts, h4):
    s = ["/* Made by tools/fontgen. Bitmaps drawn from Barlow Semi Condensed" + (" and Barlow Condensed" if h4 else "") + ", Copyright 2017 The Barlow",
         " * Project Authors (https://github.com/jpt/barlow), SIL Open Font License 1.1 (FONTS.md). */",
         '#include "model.h"', "#if MODEL_SMALL_SCREEN" if h4 else "#if !MODEL_SMALL_SCREEN", '#include "font.h"', ""]
    report = []
    for f in fonts:
        bits, gl = [], []
        small = f["n"] not in ("f66b", "f92b")
        for g in f["g"]:
            p = [int(c, 16) for c in g["p"]]
            a, b = raw(p), rle(p)
            use = len(b) < len(a)
            off = len(bits); assert off < 65536
            bits += b if use else a
            gl.append("{%d,%d,%d,%d,%d,%d}" % (off, g["w"] | (128 if use else 0), g["h"], g["x"], g["y"], g["a"]))
            assert g["w"] < 128
        n = f["n"]
        s.append("static const uint8_t %s_bits[] = {%s};" % (n, ",".join(map(str, bits))))
        s.append("static const struct glyph %s_g[] = {%s};" % (n, ",".join(gl)))
        s.append("const struct font %s = {%s_g, %s_bits, %d, %d};\n" % (n, n, n, f["s"], 0 if small else 1))
        report.append("%s %d" % (n, len(bits) + 10 * len(gl)))
    open(OUT % ("_h4" if h4 else ""), "w").write("\n".join(s) + "#endif\n")
    return "ok " + ", ".join(report)

class H(http.server.SimpleHTTPRequestHandler):
    def __init__(self, *a, **k): super().__init__(*a, directory=HERE, **k)
    def do_POST(self):
        r = make(json.loads(self.rfile.read(int(self.headers["Content-Length"]))), self.path == "/h4").encode()
        self.send_response(200); self.end_headers(); self.wfile.write(r)
http.server.HTTPServer(("127.0.0.1", 8793), H).serve_forever()
