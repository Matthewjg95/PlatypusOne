"""Re-drill the camera holes of the printed A-sled to the real IMX219 pattern.

The Fusion sled assumed a 21 x 20 mm camera hole pitch "estimated from the
photo", with the lens centred on the board. The Arducam B0183 (and B0394)
is a drop-in for the Raspberry Pi Camera Module v2. That board's official
drawing (RPI-CAM-V2_1, RP-008149-DS-1) gives:
  board 25 x 23.862; 4x Ø2.2 holes, 2 mm in from the edges, 21 x 12.5 pitch;
  lens centred across the 25 mm width, 9.462 mm from the connector edge,
  i.e. 0.1 mm off the inner hole row.

The shell's lens window is fixed (y 172, z 15). Connector-up would put the
board's lower edge at z 0.6, under the z 2 floor. So the board mounts
CONNECTOR DOWN: board z 5.54..29.40, FFC leaves the bottom edge with 3.5 mm
to the floor.

Holes (axis +X, from the board face x 106.1, Ø1.5 x 6 for M2 self-tapping):
  y 161.5 / 182.5, z 14.90 (lens row) and z 27.40 (outer row).

Usage: python fix_sled_camera_holes.py <sled_print.stl> <out.stl>
Needs: trimesh, manifold3d.
"""

import sys

import numpy as np
import trimesh
from trimesh.creation import box, cylinder

FACE_X = 106.1  # camera board face on the sled
PLATE_X = 114.1  # back of the 2 mm front plate (plate is 114.1..116.1)
LENS_Y, LENS_Z = 172.0, 15.0
HOLE_DY = 21.0
LENS_FROM_CONN = 9.462  # Pi v2 drawing
ROW_PITCH = 12.5
HOLE_FROM_EDGE = 2.0
BOARD_H = 23.862
HOLE_D, HOLE_DEPTH = 1.5, 6.0
BOSS_D = 4.6
SLED_TOP = 29.0

# connector edge at the bottom
board_z0 = LENS_Z - LENS_FROM_CONN
inner_row = board_z0 + BOARD_H - HOLE_FROM_EDGE - ROW_PITCH  # = 14.90
outer_row = board_z0 + BOARD_H - HOLE_FROM_EDGE  # = 27.40
ys = (LENS_Y - HOLE_DY / 2, LENS_Y + HOLE_DY / 2)


def x_cyl(d, x0, x1, y, z, sections=48):
    c = cylinder(radius=d / 2, height=x1 - x0, sections=sections)
    c.apply_transform(trimesh.transformations.rotation_matrix(np.pi / 2, [0, 1, 0]))
    c.apply_translation([(x0 + x1) / 2, y, z])
    return c


def main(src, dst):
    s = trimesh.load(src)

    def u(a, b):
        return trimesh.boolean.union([a, b], engine="manifold")

    def d(a, b):
        return trimesh.boolean.difference([a, b], engine="manifold")

    # 1. remove the old upper bosses (z 22.7..27.3) behind the plate
    for y in ys:
        cut = box(extents=[PLATE_X - FACE_X + 0.2, BOSS_D + 0.4, BOSS_D + 0.4])
        cut.apply_translation([(FACE_X + PLATE_X) / 2 - 0.1, y, 25.0])
        s = d(s, cut)
    # 2. fill the old lower holes in the foot (z 5)
    for y in ys:
        s = u(s, x_cyl(HOLE_D + 0.4, FACE_X + 0.01, FACE_X + HOLE_DEPTH + 0.2, y, 5.0))
    # 3. new bosses from the board face to the plate, clipped at the sled top
    for z in (inner_row, outer_row):
        for y in ys:
            b = x_cyl(BOSS_D, FACE_X, PLATE_X + 0.5, y, z)
            clip = box(extents=[20, 20, 40])
            clip.apply_translation([FACE_X + 5, y, SLED_TOP - 20])
            s = u(s, trimesh.boolean.intersection([b, clip], engine="manifold"))
    # 4. new pilot holes
    for z in (inner_row, outer_row):
        for y in ys:
            s = d(s, x_cyl(HOLE_D, FACE_X - 1, FACE_X + HOLE_DEPTH, y, z))

    assert s.is_watertight
    s.export(dst)
    print(
        f"rows z {inner_row:.2f} / {outer_row:.2f}, y {ys[0]} / {ys[1]}, "
        f"board z {board_z0:.2f}..{board_z0 + BOARD_H:.2f}; volume {s.volume:.1f}"
    )


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
