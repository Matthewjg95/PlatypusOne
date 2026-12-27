"""Sensor mount A2: the A1 sled with the camera holes moved to the real IMX219 pattern.

A1 (Fusion release 2026-12-15) used CamHoleDY x CamHoleDZ = 21 x 20, "estimated
from the photo", with the lens assumed centred on a 25 x 24 board. The Arducam
B0183/B0394 is a drop-in for the Raspberry Pi Camera Module v2. That board's
official drawing (RPI-CAM-V2_1, RP-008149-DS-1) gives:
  board 25 x 23.862; 4x Ø2.2 holes, 2 mm in from the edges, 21 x 12.5 pitch;
  lens centred across the 25 mm width, 9.462 from the connector edge
  (0.1 mm off the inner hole row).
The shell's lens window is fixed (y 172, z 15). Connector-up would put the
board's lower edge at z 0.6, under the z 2 floor, so A2 mounts the board
CONNECTOR DOWN (board z 5.54..29.40).

Edits, all in assembly coordinates (camera board face x 106.1, plate back x 114.1):
  - remove A1's upper camera bosses (y 161.5 / 182.5, z 25)
  - fill A1's lower camera holes in the foot (z 5)
  - add Ø4.6 bosses from x 106.1 to the plate at z 14.90 and z 27.40
    (the outer pair stands 0.7 above the plate top, to z 29.7, for wall over the hole)
  - drill the holes: machined Ø1.6 x 6 (M2x0.4 tap, 5 full thread),
    print Ø1.5 x 6 (M2 self-tapping)

Usage:
  python make_A2.py step  <A1_6061.stp>       <out.stp>
  python make_A2.py print <A1_print_PETG.stl> <out.stl>
Needs: cadquery-ocp (step); trimesh + manifold3d (print).
"""
import sys

FACE_X, PLATE_X = 106.1, 114.1
LENS_Y, LENS_Z = 172.0, 15.0
HOLE_DY, ROW_PITCH, HOLE_FROM_EDGE = 21.0, 12.5, 2.0
BOARD_H, LENS_FROM_CONN = 23.862, 9.462
BOSS_D, HOLE_DEPTH = 4.6, 6.0
OLD_BOSS_Z, OLD_FOOT_Z = 25.0, 5.0

board_z0 = LENS_Z - LENS_FROM_CONN                                  # connector edge down
ROWS = (board_z0 + BOARD_H - HOLE_FROM_EDGE - ROW_PITCH,            # 14.90 (lens row)
        board_z0 + BOARD_H - HOLE_FROM_EDGE)                        # 27.40
YS = (LENS_Y - HOLE_DY / 2, LENS_Y + HOLE_DY / 2)                   # 161.5, 182.5
HOLES = [(FACE_X, y, z) for z in ROWS for y in YS]


def step(src, dst, hole_d=1.6):
    from OCP.STEPControl import STEPControl_Reader, STEPControl_Writer, STEPControl_AsIs
    from OCP.BRepAlgoAPI import BRepAlgoAPI_Cut, BRepAlgoAPI_Fuse
    from OCP.BRepPrimAPI import BRepPrimAPI_MakeBox, BRepPrimAPI_MakeCylinder
    from OCP.gp import gp_Pnt, gp_Ax2, gp_Dir
    from OCP.ShapeUpgrade import ShapeUpgrade_UnifySameDomain
    from OCP.Interface import Interface_Static

    def xcyl(d, x0, x1, y, z):
        return BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(x0, y, z), gp_Dir(1, 0, 0)), d / 2, x1 - x0).Shape()

    def box(x0, y0, z0, x1, y1, z1):
        return BRepPrimAPI_MakeBox(gp_Pnt(x0, y0, z0), gp_Pnt(x1, y1, z1)).Shape()

    def op(cls, a, b):
        o = cls(a, b); o.Build(); assert o.IsDone(); return o.Shape()

    r = STEPControl_Reader(); r.ReadFile(src); r.TransferRoots(); s = r.OneShape()
    for y in YS:                                            # old upper bosses
        h = BOSS_D / 2 + 0.2
        s = op(BRepAlgoAPI_Cut, s, box(FACE_X - 0.1, y - h, OLD_BOSS_Z - h, PLATE_X, y + h, OLD_BOSS_Z + h))
    for y in YS:                                            # fill old foot holes
        s = op(BRepAlgoAPI_Fuse, s, xcyl(2.0, FACE_X, FACE_X + HOLE_DEPTH + 0.3, y, OLD_FOOT_Z))
    for (x, y, z) in HOLES:                                 # new bosses
        s = op(BRepAlgoAPI_Fuse, s, xcyl(BOSS_D, FACE_X, PLATE_X + 0.5, y, z))
    for (x, y, z) in HOLES:                                 # tap drill
        s = op(BRepAlgoAPI_Cut, s, xcyl(hole_d, FACE_X - 1, FACE_X + HOLE_DEPTH, y, z))
    u = ShapeUpgrade_UnifySameDomain(s, True, True, True); u.Build(); s = u.Shape()
    Interface_Static.SetCVal_s("write.step.schema", "AP214IS")
    Interface_Static.SetCVal_s("write.step.unit", "MM")
    w = STEPControl_Writer(); w.Transfer(s, STEPControl_AsIs); w.Write(dst)


def print_stl(src, dst, hole_d=1.5):
    import numpy as np
    import trimesh
    from trimesh.creation import box, cylinder

    def xcyl(d, x0, x1, y, z):
        c = cylinder(radius=d / 2, height=x1 - x0, sections=64)
        c.apply_transform(trimesh.transformations.rotation_matrix(np.pi / 2, [0, 1, 0]))
        c.apply_translation([(x0 + x1) / 2, y, z]); return c

    U = lambda a, b: trimesh.boolean.union([a, b], engine="manifold")
    D = lambda a, b: trimesh.boolean.difference([a, b], engine="manifold")
    s = trimesh.load(src)
    for y in YS:
        c = box(extents=[PLATE_X - FACE_X + 0.1, BOSS_D + 0.4, BOSS_D + 0.4])
        c.apply_translation([(FACE_X + PLATE_X) / 2 - 0.05, y, OLD_BOSS_Z]); s = D(s, c)
    for y in YS:
        s = U(s, xcyl(2.0, FACE_X, FACE_X + HOLE_DEPTH + 0.3, y, OLD_FOOT_Z))
    for (x, y, z) in HOLES:
        s = U(s, xcyl(BOSS_D, FACE_X, PLATE_X + 0.5, y, z))
    for (x, y, z) in HOLES:
        s = D(s, xcyl(hole_d, FACE_X - 1, FACE_X + HOLE_DEPTH, y, z))
    assert s.is_watertight and len(s.split()) == 1
    s.export(dst)


if __name__ == "__main__":
    mode, src, dst = sys.argv[1:4]
    (step if mode == "step" else print_stl)(src, dst)
    print("rows z", [round(z, 2) for z in ROWS], "y", YS, "board z %.2f..%.2f" % (board_z0, board_z0 + BOARD_H))
