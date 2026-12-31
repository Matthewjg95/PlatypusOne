"""Reads a STEP file with OpenCascade and says whether a CAD user can work with it.

    python tools/capture_to_step/check_step.py FILE.step [FILE.step ...]

Needs build123d (pip install build123d). Independent of the C++ writer: checks one closed,
valid solid in millimetres and lists its faces, so that holes show up as cylinders.
Exit code: 0 all files good, 1 a file is not.
"""

import sys
from collections import Counter

from build123d import GeomType, import_step


def check(path: str) -> bool:
    shape = import_step(path)
    solids = shape.solids()
    if len(solids) != 1:
        print(f"{path}: BAD, {len(solids)} solids")
        return False
    solid = solids[0]
    size = solid.bounding_box().size
    kinds = Counter(str(face.geom_type).rsplit(".", 1)[-1].lower() for face in solid.faces())
    diameters = sorted(2 * f.radius for f in solid.faces() if f.geom_type == GeomType.CYLINDER)
    good = bool(solid.is_valid) and solid.volume > 0
    print(f"{path}: {'good' if good else 'BAD'}")
    print(f"  size {size.X:.3f} x {size.Y:.3f} x {size.Z:.3f} mm, volume {solid.volume:.3f} mm3")
    print(f"  faces {dict(kinds)}, cylinder diameters {[round(d, 3) for d in diameters]}")
    return good


if __name__ == "__main__":
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    results = [check(path) for path in sys.argv[1:]]
    sys.exit(0 if all(results) else 1)
