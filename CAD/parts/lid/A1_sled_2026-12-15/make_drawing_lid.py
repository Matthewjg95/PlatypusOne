"""Hole drawing for lid A1.

Derived from release_A/drawings/make_drawings.py (lid section only). holes_A1.json holds the
five shell holes (H1 to H5) the lid screws go into, read from the Fusion thread features.

Views are schematic outlines at true scale; the STEP is the master geometry.
"""

# ruff: noqa: E501  (long lines are SVG and drawing note text)
import json
import os

import pymupdf

SCR = os.path.dirname(os.path.abspath(__file__))
OUT = SCR
with open(os.path.join(SCR, "holes_A1.json"), encoding="utf-8") as fh:
    data = json.load(fh)
H = [h for h in data["holes"] if "origin" in h]

FONT = "font-family:Arial,Helvetica,sans-serif"
DATE = "2026-12-16"


def svg_open(w, h):
    return [
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}mm" height="{h}mm" viewBox="0 0 {w} {h}">',
        f'<rect x="0" y="0" width="{w}" height="{h}" fill="white"/>',
        f'<rect x="5" y="5" width="{w - 10}" height="{h - 10}" fill="none" stroke="black" stroke-width="0.5"/>',
    ]


def text(x, y, s, size=3.0, anchor="start", weight="normal", color="black"):
    s = s.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")
    return f'<text x="{x:.2f}" y="{y:.2f}" font-size="{size}" text-anchor="{anchor}" font-weight="{weight}" fill="{color}" style="{FONT}">{s}</text>'


def line(x1, y1, x2, y2, w=0.25, dash=None, color="black"):
    d = f' stroke-dasharray="{dash}"' if dash else ""
    return f'<line x1="{x1:.2f}" y1="{y1:.2f}" x2="{x2:.2f}" y2="{y2:.2f}" stroke="{color}" stroke-width="{w}"{d}/>'


def circle(cx, cy, r, w=0.25, dash=None, fill="none", color="black"):
    d = f' stroke-dasharray="{dash}"' if dash else ""
    return f'<circle cx="{cx:.2f}" cy="{cy:.2f}" r="{r:.2f}" fill="{fill}" stroke="{color}" stroke-width="{w}"{d}/>'


def table(x, y, cols, rows, widths, size=2.6, rowh=5.2, head_fill="#e8e8e8"):
    out = []
    tw = sum(widths)
    out.append(
        f'<rect x="{x}" y="{y}" width="{tw}" height="{rowh}" fill="{head_fill}" stroke="black" stroke-width="0.3"/>'
    )
    cx = x
    for c, w in zip(cols, widths, strict=False):
        out.append(text(cx + 1.2, y + rowh - 1.6, c, size, weight="bold"))
        cx += w
    for i, r in enumerate(rows):
        yy = y + rowh * (i + 1)
        out.append(
            f'<rect x="{x}" y="{yy}" width="{tw}" height="{rowh}" fill="none" stroke="black" stroke-width="0.2"/>'
        )
        cx = x
        for v, w in zip(r, widths, strict=False):
            out.append(text(cx + 1.2, yy + rowh - 1.6, str(v), size))
            cx += w
    cx = x
    for w in widths[:-1]:
        cx += w
        out.append(line(cx, y, cx, y + rowh * (len(rows) + 1), w=0.2))
    return out, y + rowh * (len(rows) + 1)


def title_block(w, h, part, material, scale):
    x0, y0 = w - 155, h - 37
    out = [
        f'<rect x="{x0}" y="{y0}" width="150" height="32" fill="none" stroke="black" stroke-width="0.4"/>',
        line(x0, y0 + 10, x0 + 150, y0 + 10, 0.3),
        line(x0, y0 + 21, x0 + 150, y0 + 21, 0.3),
        line(x0 + 75, y0 + 10, x0 + 75, y0 + 32, 0.3),
    ]
    out += [
        text(x0 + 3, y0 + 7, f'PlatypusOne 5" enclosure (option A): {part}', 3.6, weight="bold"),
        text(x0 + 3, y0 + 15, f"Material: {material}", 2.8),
        text(x0 + 3, y0 + 19, "Finish: as machined, no coating. Deburr all edges.", 2.6),
        text(x0 + 78, y0 + 15, f"Units: mm   Scale: {scale}", 2.8),
        text(x0 + 78, y0 + 19, "Projection: views as labelled", 2.6),
        text(x0 + 3, y0 + 26, "General tolerance: ISO 2768-m (medium)", 2.8),
        text(x0 + 3, y0 + 30, "Master geometry: the STEP file", 2.6),
        text(x0 + 78, y0 + 26, f"Date {DATE}", 2.8),
        text(x0 + 78, y0 + 30, "Project: PlatypusOne", 2.6),
    ]
    return out


def datum_corner(dx, dy):
    """Thin extension lines from the left and front faces to their virtual sharp corner (the datum)."""
    return [
        line(dx, dy - 9, dx, dy, 0.15),
        line(dx, dy, dx + 9, dy, 0.15),
        f'<circle cx="{dx:.2f}" cy="{dy:.2f}" r="0.7" fill="black"/>',
        text(dx - 9, dy + 9.5, "DATUM X0,Y0 (virtual corner)", 2.4),
    ]


def save(svg, name, out=OUT):
    os.makedirs(out, exist_ok=True)
    p_svg = os.path.join(out, name + ".svg")
    with open(p_svg, "w", encoding="utf-8", newline="\n") as fh:
        fh.write("\n".join(svg + ["</svg>"]))
    doc = pymupdf.open(p_svg)
    pdf = pymupdf.open("pdf", doc.convert_to_pdf())
    pdf.save(os.path.join(out, name + ".pdf"))
    pdf[0].get_pixmap(dpi=110).save(os.path.join(out, name + "_preview.png"))
    return p_svg


# Same outline and hole order as the shell (H1 to H5): back row left to right, then the chin.
W, Hh = 420, 297
OX, OY = 32, 262.0  # svg position of datum (x=0, y=-8)


def P(x, y):  # model -> svg
    return OX + x, OY - (y + 8.0)


def outline_path():
    d = []

    def M(x, y):
        sx, sy = P(x, y)
        d.append(f"M {sx:.2f} {sy:.2f}")

    def L(x, y):
        sx, sy = P(x, y)
        d.append(f"L {sx:.2f} {sy:.2f}")

    def A(r, x, y, sweep):
        sx, sy = P(x, y)
        d.append(f"A {r} {r} 0 0 {sweep} {sx:.2f} {sy:.2f}")

    M(4.5, -8)
    L(83.1 - 4.5, -8)
    A(4.5, 83.1, -3.5, 0)
    L(83.1, 120.0)
    A(20, 103.1, 140.0, 1)
    L(118.1 - 5, 140.0)
    A(5, 118.1, 145.0, 0)
    L(118.1, 185.0)
    A(5, 113.1, 190.0, 0)
    L(8.0, 190.0)
    A(8, 0.0, 182.0, 0)
    L(0.0, -3.5)
    A(4.5, 4.5, -8.0, 0)
    d.append("Z")
    return " ".join(d)


LID_HOLES = sorted(H, key=lambda h: (h["origin"][1] < 100, h["origin"][0]))

# LID: no threads, 5 countersunk clearance holes. Same datum as the shell.
# --------------------------------------------------------------------------------------------
s = svg_open(W, Hh)
s.append(f'<path d="{outline_path()}" fill="#f4f4f4" stroke="black" stroke-width="0.5"/>')
# window 72 x 115 R1.5 (lid only)
a = P(5.55, 120.5)
b = P(77.55, 5.5)
s.append(
    f'<rect x="{a[0]:.2f}" y="{a[1]:.2f}" width="{b[0] - a[0]:.2f}" height="{b[1] - a[1]:.2f}" rx="1.5" fill="white" stroke="black" stroke-width="0.4"/>'
)
s.append(text(OX + 59, OY - 205, "VIEW A: LID, TOP FACE (screen side up)", 3.4, "middle", "bold"))
dx, dy = P(0, -8)
s.append(line(dx, dy + 6, dx + 14, dy + 6, 0.35))
s.append(text(dx + 15, dy + 7, "+X", 2.8))
s.append(line(dx - 6, dy, dx - 6, dy - 14, 0.35))
s.append(text(dx - 8, dy - 15.5, "+Y", 2.8))
s += datum_corner(dx, dy)
rows = []
for i, h in enumerate(LID_HOLES, 1):
    x, y, z = h["origin"]
    px, py = P(x, y)
    s.append(circle(px, py, 1.7, 0.3))
    s.append(circle(px, py, 3.2, 0.18))
    s.append(text(px + 3.6, py - 3.0, f"L{i}", 3.0, weight="bold", color="#b00000"))
    rows.append(
        [
            f"L{i}",
            "Ø3.4 THRU",
            "90° CSK Ø6.4 on top face",
            "M3 ISO 10642 flat head",
            f"{x:.2f}",
            f"{y + 8:.2f}",
        ]
    )
TX = 175
s.append(text(TX, 22, "HOLES (5): NO THREADS ON THIS PART", 4.0, weight="bold"))
tb, yy = table(
    TX, 26, ["Hole", "Hole", "Countersink", "For", "X", "Y"], rows, [12, 26, 48, 44, 18, 18]
)
s += tb
notes = [
    "NOTES",
    "1. Lid has no tapped holes. The 5 holes line up with shell holes H1 to H5.",
    "2. Plate 2.4 thick. Display window 72 x 115, R1.5 corners, 1.2 x 45° chamfer on the top edge.",
    "3. Outer corners R4.5 / R5 / R8 / R20 to match the shell; top outer edge R1.2.",
    "4. Datum as the shell: X0 = left outer edge, Y0 = front outer edge; X0,Y0 is their virtual sharp corner.",
    "5. As machined, no coating. Deburr; break sharp edges 0.2 max unless modelled. Positions per ISO 2768-m.",
]
for k, nline in enumerate(notes):
    s.append(
        text(
            TX,
            yy + 10 + k * 5.0,
            nline,
            3.0 if k == 0 else 2.6,
            weight="bold" if k == 0 else "normal",
        )
    )
s += title_block(W, Hh, "LID", "Aluminium 6061-T6", "1:1")
save(s, "lid_A1_holes")
print("written:", sorted(os.listdir(OUT)))
