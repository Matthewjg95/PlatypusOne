"""Thread drawings for shell A1 and its cost-down variants A1-R2a and A1-R2b.

Derived from release_A/drawings/make_drawings.py (shell section only).

Geometry and hole data come from the Fusion model (holes_A1.json, read from the thread
features). Views are schematic outlines at true scale; the STEP is the master geometry.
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


def thread_symbol(cx, cy, drill_r, major_r, s=1.0):
    """Tapped hole, plan view: solid drill circle + 3/4 thin major-diameter arc (ISO 6410)."""
    out = [circle(cx, cy, drill_r * s, w=0.3)]
    r = major_r * s
    x0, y0 = cx + r, cy
    x1, y1 = cx, cy - r
    out.append(
        f'<path d="M {x0:.2f} {y0:.2f} A {r:.2f} {r:.2f} 0 1 1 {x1:.2f} {y1:.2f}" fill="none" stroke="black" stroke-width="0.18"/>'
    )
    out.append(line(cx - r - 1.2, cy, cx + r + 1.2, cy, w=0.12, dash="1.2,0.6,0.3,0.6"))
    out.append(line(cx, cy - r - 1.2, cx, cy + r + 1.2, w=0.12, dash="1.2,0.6,0.3,0.6"))
    return out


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


# ------------------------------------------------------------------------------------------
# SHELL (top view, 1:1). Datum: X0 = left outer face (model x 0), Y0 = front outer face (model y -8),
# Z0 = bottom face. The front-left corner is R4.5, so (X0, Y0) is the virtual sharp corner. Plan view seen from above (+Z toward the viewer).
# --------------------------------------------------------------------------------------------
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


# Shell variants: "A" = as released (palm knurl, R4 bottom edge); the cost-down revisions drop the
# knurl (R2a) and also take the bottom edge to R2 so the floor-to-wall inside corner is square (R2b).
SHELL_VARIANTS = {
    "A": dict(
        part="SHELL",
        out=OUT,
        name="shell_A1_threads",
        floor="Floor-to-wall inside radius R2.",
        n4="   >= 0.8 mm of floor still remains, even under a knurl groove. Do NOT drill through the floor.",
        n7=[
            "7. Palm knurl on the bottom face: 90° V-grooves at ±45°, 2.0 mm pitch, 0.45 mm deep, modelled in the STEP."
        ],
    ),
    "R2a": dict(
        part="SHELL rev R2a (no knurl)",
        out=os.path.join(SCR, "..", "A1-R2a_no_knurl_2026-12-16"),
        name="shell_A1-R2a_threads",
        floor="Floor-to-wall inside radius R2.",
        n4="   1.25 mm of floor remains under the point. Do NOT drill through the floor.",
        n7=["7. Bottom face plain and flat (no knurl). Outer bottom edge R4 all round."],
    ),
    "R2b": dict(
        part="SHELL rev R2b (no knurl, R2 bottom edge)",
        out=os.path.join(SCR, "..", "A1-R2b_no_knurl_R2_bottom_2026-12-16"),
        name="shell_A1-R2b_threads",
        floor="Floor-to-wall inside corner square (note 7).",
        n4="   1.25 mm of floor remains under the point. Do NOT drill through the floor.",
        n7=[
            "7. Bottom face plain and flat (no knurl). Outer bottom edge R2 all round. Floor-to-wall inside",
            "   corner is square: an end-mill corner radius up to R0.5 is fine.",
        ],
    ),
}


def shell_sheet(v):
    V = SHELL_VARIANTS[v]
    s = svg_open(W, Hh)
    s.append(f'<path d="{outline_path()}" fill="#f4f4f4" stroke="black" stroke-width="0.5"/>')
    s.append(
        text(
            OX + 59,
            OY - 205,
            "VIEW A: TOP (looking down on the open side, -Z)",
            3.4,
            "middle",
            "bold",
        )
    )
    # datum + axes
    dx, dy = P(0, -8)
    s.append(line(dx, dy + 6, dx + 14, dy + 6, 0.35))
    s.append(text(dx + 15, dy + 7, "+X", 2.8))
    s.append(line(dx - 6, dy, dx - 6, dy - 14, 0.35))
    s.append(text(dx - 8, dy - 15.5, "+Y", 2.8))
    s += datum_corner(dx, dy)
    # overall dims
    x1, y1 = P(0, -8)
    x2, _ = P(118.1, -8)
    s.append(line(x1, y1 + 14, x2, y1 + 14, 0.2))
    s.append(text((x1 + x2) / 2, y1 + 13, "118.1", 2.8, "middle"))
    _, yt = P(0, 190)
    s.append(line(OX - 14, y1, OX - 14, yt, 0.2))
    s.append(text(OX - 15.5, (y1 + yt) / 2, "198.0", 2.8, "end"))
    xs, ys = P(118.1, 165)
    s.append(text(xs + 2, ys - 3, "sensor", 2.4))
    s.append(text(xs + 2, ys + 0.2, "face", 2.4))
    s.append(text(xs + 2, ys + 3.4, "(windows)", 2.2))

    shell = [h for h in H if h["part"] == "SHELL"]

    def shell_key(h):
        x, y, z = h["origin"]
        grp = 0 if z > 20 else (1 if z > 10 else 2)
        return (grp, -y if grp == 0 else 0, x if grp else 0, y)

    groups = {"lid": [], "uno": [], "imu": []}
    for h in shell:
        z = h["origin"][2]
        groups["lid" if z > 20 else ("uno" if z > 10 else "imu")].append(h)
    order = (
        sorted(groups["lid"], key=lambda h: (h["origin"][1] < 100, h["origin"][0]))
        + sorted(groups["uno"], key=lambda h: (-h["origin"][1], h["origin"][0]))
        + sorted(groups["imu"], key=lambda h: (h["origin"][1], h["origin"][0]))
    )
    rows = []
    for i, h in enumerate(order, 1):
        x, y, z = h["origin"]
        top = h["bbmax"][2] if h["axis"][2] > 0 else h["origin"][2]
        bottom = h["bbmin"][2]
        depth = top - bottom
        kind = "lid screw" if top > 30 else ("UNO Q post" if top > 10 else "IMU boss")
        hx, hy = P(x, y)
        s += thread_symbol(hx, hy, 1.25, 1.5)
        s.append(text(hx + 2.6, hy - 2.2, f"H{i}", 3.0, weight="bold", color="#b00000"))
        rows.append(
            [
                f"H{i}",
                "M3x0.5-6H",
                f"2.5 x {depth:.0f} deep",
                f"{h['thread_len']:.0f}",
                f"Z {top:.0f} ({kind})",
                "from top (-Z)",
                f"{x:.2f}",
                f"{y + 8:.2f}",
            ]
        )
    TX = 175
    s.append(text(TX, 22, "TAPPED HOLES (12)", 4.0, weight="bold"))
    tb, yy = table(
        TX,
        26,
        [
            "Hole",
            "Thread",
            "Tap drill Ø x depth",
            "Thread depth",
            "Starts at face (Z from bottom)",
            "Tap direction",
            "X",
            "Y",
        ],
        rows,
        [11, 25, 31, 21, 52, 25, 16, 16],
    )
    s += tb
    notes = [
        "NOTES",
        "1. Datum: X0 = left outer face, Y0 = front outer face, Z0 = bottom face. The front-left corner is R4.5, so",
        "   X0,Y0 is the virtual sharp corner where the two faces would meet. Hole X/Y in the table are from this point.",
        "2. All 12 tapped holes are blind, ISO metric coarse M3x0.5, tolerance class 6H. Tap from the open (top) side.",
        "3. Hole depth is measured from the face the hole starts on (column 'Starts at face'), which is given as its",
        "   height above Z0. Drill depth = depth to the drill shoulder (full diameter); the drill point is extra.",
        "4. H9 to H12 (IMU bosses): drill shoulder at the floor top (Z 2). A standard 118° point (+0.75) is fine;",
        V["n4"],
        "5. H1 to H5 tap into wall pillars / bosses that rise to the rim (Z 33). H6 to H8 tap into Ø6 posts (top at Z 13).",
        "6. Internal vertical corners R3 unless modelled smaller: R2 at the two screen-bay front corners and where the",
        "   back-left Ø9 pillar meets the walls. " + V["floor"] + " Radii as modelled in the STEP.",
        *V["n7"],
        "8. Through features, see STEP: 3x floor slots (4 x 62 obround), the sensor windows in the right-hand face,",
        "   and the USB-C opening for the UNO Q.",
        "9. As machined, no coating. Deburr; break sharp edges 0.2 max unless modelled.",
        "10. Hole positions per ISO 2768-m; threads per 6H.",
    ]
    for k, n in enumerate(notes):
        s.append(
            text(
                TX,
                yy + 10 + k * 5.0,
                n,
                3.0 if k == 0 else 2.6,
                weight="bold" if k == 0 else "normal",
            )
        )
    s += title_block(W, Hh, V["part"], "Aluminium 6061-T6", "1:1")
    save(s, V["name"], V["out"])
    return order


order = None
for v in SHELL_VARIANTS:
    order = shell_sheet(v)
