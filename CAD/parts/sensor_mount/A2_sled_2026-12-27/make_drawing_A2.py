"""Thread drawing for sensor mount A2 (camera + ToF sled).

Derived from release_A/drawings/make_drawings.py
(sled section only); the camera holes follow make_A2.py.

Geometry and hole data come from the Fusion model (holes.json, read from the thread
features). Views are schematic outlines at true scale; the STEP is the master geometry.
"""

import json
import os

import pymupdf

SCR = os.path.dirname(os.path.abspath(__file__))
OUT = SCR
os.makedirs(OUT, exist_ok=True)
# A1 Fusion thread features, camera holes moved by make_A2.py
with open(os.path.join(SCR, "holes_A2.json")) as fh:
    data = json.load(fh)
H = [h for h in data["holes"] if "origin" in h]

FONT = "font-family:Arial,Helvetica,sans-serif"
DATE = "2026-12-27"


def svg_open(w, h):
    return [
        (
            '<svg xmlns="http://www.w3.org/2000/svg" '
            f'width="{w}mm" height="{h}mm" viewBox="0 0 {w} {h}">'
        ),
        f'<rect x="0" y="0" width="{w}" height="{h}" fill="white"/>',
        (
            f'<rect x="5" y="5" width="{w - 10}" height="{h - 10}" '
            'fill="none" stroke="black" stroke-width="0.5"/>'
        ),
    ]


def text(x, y, s, size=3.0, anchor="start", weight="normal", color="black"):
    s = s.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")
    return (
        f'<text x="{x:.2f}" y="{y:.2f}" font-size="{size}" text-anchor="{anchor}" '
        f'font-weight="{weight}" fill="{color}" style="{FONT}">{s}</text>'
    )


def line(x1, y1, x2, y2, w=0.25, dash=None, color="black"):
    d = f' stroke-dasharray="{dash}"' if dash else ""
    return (
        f'<line x1="{x1:.2f}" y1="{y1:.2f}" x2="{x2:.2f}" '
        f'y2="{y2:.2f}" stroke="{color}" stroke-width="{w}"{d}/>'
    )


def circle(cx, cy, r, w=0.25, dash=None, fill="none", color="black"):
    d = f' stroke-dasharray="{dash}"' if dash else ""
    return (
        f'<circle cx="{cx:.2f}" cy="{cy:.2f}" r="{r:.2f}" '
        f'fill="{fill}" stroke="{color}" stroke-width="{w}"{d}/>'
    )


def thread_symbol(cx, cy, drill_r, major_r, s=1.0):
    """Tapped hole, plan view: solid drill circle + 3/4 thin major-diameter arc (ISO 6410)."""
    out = [circle(cx, cy, drill_r * s, w=0.3)]
    r = major_r * s
    x0, y0 = cx + r, cy
    x1, y1 = cx, cy - r
    out.append(
        f'<path d="M {x0:.2f} {y0:.2f} A {r:.2f} {r:.2f} 0 1 1 {x1:.2f} '
        f'{y1:.2f}" fill="none" stroke="black" stroke-width="0.18"/>'
    )
    out.append(line(cx - r - 1.2, cy, cx + r + 1.2, cy, w=0.12, dash="1.2,0.6,0.3,0.6"))
    out.append(line(cx, cy - r - 1.2, cx, cy + r + 1.2, w=0.12, dash="1.2,0.6,0.3,0.6"))
    return out


def table(x, y, cols, rows, widths, size=2.6, rowh=5.2, head_fill="#e8e8e8"):
    out = []
    tw = sum(widths)
    out.append(
        f'<rect x="{x}" y="{y}" width="{tw}" height="{rowh}" '
        f'fill="{head_fill}" stroke="black" stroke-width="0.3"/>'
    )
    cx = x
    for c, w in zip(cols, widths, strict=True):
        out.append(text(cx + 1.2, y + rowh - 1.6, c, size, weight="bold"))
        cx += w
    for i, r in enumerate(rows):
        yy = y + rowh * (i + 1)
        out.append(
            f'<rect x="{x}" y="{yy}" width="{tw}" height="{rowh}" '
            'fill="none" stroke="black" stroke-width="0.2"/>'
        )
        cx = x
        for v, w in zip(r, widths, strict=True):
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
        (
            f'<rect x="{x0}" y="{y0}" width="150" height="32" '
            'fill="none" stroke="black" stroke-width="0.4"/>'
        ),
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
    """Thin extension lines from the left and front faces to their virtual corner (the datum)."""
    return [
        line(dx, dy - 9, dx, dy, 0.15),
        line(dx, dy, dx + 9, dy, 0.15),
        f'<circle cx="{dx:.2f}" cy="{dy:.2f}" r="0.7" fill="black"/>',
        text(dx - 9, dy + 9.5, "DATUM X0,Y0 (virtual corner)", 2.4),
    ]


def save(svg, name, out=OUT):
    os.makedirs(out, exist_ok=True)
    p_svg = os.path.join(out, name + ".svg")
    with open(p_svg, "w", encoding="utf-8") as fh:
        fh.write("\n".join(svg + ["</svg>"]))
    doc = pymupdf.open(p_svg)
    pdf = pymupdf.open("pdf", doc.convert_to_pdf())
    pdf.save(os.path.join(out, name + ".pdf"))
    pdf[0].get_pixmap(dpi=110).save(os.path.join(out, name + "_preview.png"))
    return p_svg


W, Hh = 420, 297
# --------------------------------------------------------------------------------------------
# SLED. Local datum: X0 = camera mounting face (model x 106.1), Y0 = plate end on the ToF side
# (model y 145.2), Z0 = bottom face of the foot (model z 2.0). Views at 3:1.
# --------------------------------------------------------------------------------------------
S = 3.0
X0m, Y0m, Z0m = 106.1, 145.2, 2.0
s = svg_open(W, Hh)
# View A: camera mounting face, seen from the camera side (viewer at -X looking +X):
# +Y points LEFT, +Z up.
BX, BY = 40 + 39.6 * S, 125.0  # svg of local (Y0, Z0)


def PB(y, z):
    return BX - (y - Y0m) * S, BY - (z - Z0m) * S


def rect_b(y0, z0, y1, z1, fill="none", w=0.4, dash=None):
    a = PB(y0, z0)
    b = PB(y1, z1)
    xa, xb = sorted([a[0], b[0]])
    ya, yb = sorted([a[1], b[1]])
    d = f' stroke-dasharray="{dash}"' if dash else ""
    return (
        f'<rect x="{xa:.2f}" y="{ya:.2f}" width="{xb - xa:.2f}" '
        f'height="{yb - ya:.2f}" fill="{fill}" stroke="black" stroke-width="{w}"{d}/>'
    )


s.append(rect_b(145.2, 2.0, 184.8, 29.0, fill="#f4f4f4"))  # plate outline
cx, cy = PB(172.0, 15.0)
s.append(circle(cx, cy, 9.0 * S, w=0.35))  # lens opening Ø18
a = PB(146.3, 9.5)
b = PB(156.5, 20.5)
s.append(
    f'<rect x="{min(a[0], b[0]):.2f}" y="{min(a[1], b[1]):.2f}" width="{abs(a[0] - b[0]):.2f}" '
    f'height="{abs(a[1] - b[1]):.2f}" rx="{1.5 * S}" '
    'fill="white" stroke="black" stroke-width="0.35"/>'
)
s.append(rect_b(158.5, 2.0, 184.8, 6.8, fill="#e2e2e2", w=0.35))  # foot face (X0)
for y, z, r in [
    (161.5, 27.4, 2.3),
    (182.5, 27.4, 2.3),
    (161.5, 14.9, 2.3),
    (182.5, 14.9, 2.3),
]:  # camera bosses (end faces at X0)
    px, py = PB(y, z)
    s.append(circle(px, py, r * S, w=0.35, fill="#e2e2e2"))
for y, z in [(147.19, 6.11), (147.19, 23.89)]:  # ToF bosses (faces at X 7)
    px, py = PB(y, z)
    s.append(circle(px, py, 1.95 * S, w=0.3, fill="#ececec"))
s.append(
    text(
        BX - 19.8 * S,
        BY - 29.5 * S,
        "VIEW A: CAMERA MOUNTING FACE (from the camera side, looking +X)",
        3.4,
        "middle",
        "bold",
    )
)
s.append(line(BX + 4, BY, BX + 4, BY - 14, 0.35))
s.append(text(BX + 5.5, BY - 14, "+Z", 2.8))
s.append(line(BX, BY + 6, BX - 14, BY + 6, 0.35))
s.append(text(BX - 20, BY + 7, "+Y", 2.8))
s.append(f'<circle cx="{BX:.2f}" cy="{BY:.2f}" r="0.7" fill="black"/>')
s.append(text(BX + 2, BY + 10, "DATUM Y0,Z0 (Z0 = foot bottom plane)", 2.4))
# View B: bottom, seen from below (viewer at -Z looking +Z): +Y LEFT (aligned with view A), +X DOWN.
CX0, CY0 = BX, 160.0


def PC(x, y):
    return CX0 - (y - Y0m) * S, CY0 + (x - X0m) * S


a = PC(114.1, 145.2)
b = PC(116.1, 184.8)
s.append(
    f'<rect x="{min(a[0], b[0]):.2f}" y="{min(a[1], b[1]):.2f}" width="{abs(a[0] - b[0]):.2f}" '
    f'height="{abs(a[1] - b[1]):.2f}" fill="#f4f4f4" stroke="black" stroke-width="0.4"/>'
)
a = PC(106.1, 158.5)
b = PC(114.1, 184.8)
s.append(
    f'<rect x="{min(a[0], b[0]):.2f}" y="{min(a[1], b[1]):.2f}" width="{abs(a[0] - b[0]):.2f}" '
    f'height="{abs(a[1] - b[1]):.2f}" fill="#e2e2e2" stroke="black" stroke-width="0.4"/>'
)
s.append(
    text(CX0 - 19.8 * S, CY0 - 6, "VIEW B: BOTTOM (from below, looking +Z)", 3.4, "middle", "bold")
)
s.append(line(CX0 + 4, CY0, CX0 + 4, CY0 + 14, 0.35))
s.append(text(CX0 + 5.5, CY0 + 16, "+X", 2.8))
s.append(line(CX0, CY0 - 2.5, CX0 - 14, CY0 - 2.5, 0.35))
s.append(text(CX0 - 20, CY0 - 1.5, "+Y", 2.8))

sled = [h for h in H if h["part"] == "SLED"]
cam = sorted(
    [h for h in sled if h["designation"] == "M2x0.4" and abs(h["origin"][0] - 106.1) < 0.01],
    key=lambda h: (-round(h["origin"][2], 2), h["origin"][1]),
)
tof = sorted(
    [h for h in sled if h["designation"] == "M2x0.4" and abs(h["origin"][0] - 113.1) < 0.01],
    key=lambda h: -h["origin"][2],
)
foot = sorted([h for h in sled if h["designation"] == "M3x0.5"], key=lambda h: h["origin"][1])
rows = []
n = 0
for h in cam:
    n += 1
    x, y, z = h["origin"]
    px, py = PB(y, z)
    s += thread_symbol(px, py, 0.8, 1.0, S)
    s.append(text(px + 7.6, py - 5.4, f"S{n}", 3.0, weight="bold", color="#b00000"))
    face = "boss end, X0"
    rows.append(
        [
            f"S{n}",
            "M2x0.4-6H",
            "1.6 x 6 deep",
            "5",
            face,
            "+X (into part)",
            f"{y - Y0m:.2f}",
            f"{z - Z0m:.2f}",
            "-",
        ]
    )
for h in tof:
    n += 1
    x, y, z = h["origin"]
    px, py = PB(y, z)
    s += thread_symbol(px, py, 0.8, 1.0, S)
    s.append(text(px - 6.6, py - 4.4, f"S{n}", 3.0, anchor="end", weight="bold", color="#b00000"))
    rows.append(
        [
            f"S{n}",
            "M2x0.4-6H",
            "1.6 THRU (3)",
            "THRU",
            "ToF boss face, X 7.0",
            "+X (exits front)",
            f"{y - Y0m:.2f}",
            f"{z - Z0m:.2f}",
            "-",
        ]
    )
for h in foot:
    n += 1
    x, y, z = h["origin"]
    px, py = PC(x, y)
    s += thread_symbol(px, py, 1.25, 1.5, S)
    s.append(text(px + 5.4, py - 4.0, f"S{n}", 3.0, weight="bold", color="#b00000"))
    rows.append(
        [
            f"S{n}",
            "M3x0.5-6H",
            "2.5 x 4 deep *",
            "3.5",
            "bottom face, Z0",
            "+Z (up)",
            f"{y - Y0m:.2f}",
            "-",
            f"{x - X0m:.2f}",
        ]
    )
TX = 215
s.append(text(TX, 22, "TAPPED HOLES (8)", 4.0, weight="bold"))
tb, yy = table(
    TX,
    26,
    [
        "Hole",
        "Thread",
        "Tap drill Ø x depth",
        "Thread",
        "Starts at face",
        "Direction",
        "Y",
        "Z",
        "X",
    ],
    rows,
    [11, 22, 26, 13, 36, 26, 15, 15, 12],
    size=2.5,
)
s += tb
notes = [
    "NOTES",
    "1. Datum: X0 = camera mounting face (boss end faces + foot front face, coplanar),",
    "   Y0 = plate end face on the ToF side, Z0 = bottom face of the foot. The plate",
    "   chamfer removes the plate's own bottom near the ToF end, so use the foot.",
    "2. S1-S4 (camera) blind M2 in Ø4.6 bosses, tapped from the X0 face. Raspberry Pi",
    "   Camera v2 pattern 21 x 12.5 (rev A2). S5/S6 (ToF) M2 through, 3 mm long, start on",
    "   the Ø3.9 boss faces (X 7.0) and exit the plate front (X 10.0).",
    "3. * S7/S8 blind M3 from the bottom face into the foot (foot top at Z 4.8). Drill",
    "   shoulder 4.0; the drill tip must stay <= 4.5 from Z0, so use a 140° point or",
    "   flat-bottom drill (a 118° point leaves only 0.05). Do NOT break through the",
    "   foot top. Bottoming tap for the 3.5 full thread.",
    "4. Plate front-bottom edge: 2.5 x 45° chamfer (wider than the 2.0 plate, so it",
    "   leaves a 0.5 step at the foot end; as modelled). ToF window Y 1.1-11.3,",
    "   Z 7.5-18.5, R1.5 corners: 1.1 min wall to the Y0 end.",
    "5. As machined, no coating. Deburr; break sharp edges 0.2 max unless modelled.",
    "   Hole positions per ISO 2768-m; threads 6H.",
    "6. Overall 10.0 (X) x 39.6 (Y) x 27.7 (Z): S1/S2 bosses stand 0.7 above the",
    "   plate. Plate 2.0 thick.",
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
s += title_block(W, Hh, "CAMERA + ToF SLED, REV A2", "Aluminium 6061-T6", "3:1 (views)")
save(s, "sensor_mount_A2_threads")
