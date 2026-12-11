"""Floating desk stand for the Guition JC1060P470 (7", in its factory case), to fit under a monitor 100 mm above the desk.

Two printed parts, hidden behind the screen:
- a frame that screws onto the standoffs in the four corners of the screen's back, with a bar across the middle that
  carries a dovetail rail; the openings above and below the bar leave the USB-C ports on the back free;
- a slim A-frame stand with a matching slot, closed at the left end.  The screen and frame slide in from the right.

Both print without overhangs: the frame flat, face down (the rail's sides lean 30 degrees); the stand on its side,
closed end down, so every wall of its profile is vertical.

Run: /data/state/pa/tools/build123d/bin/python case/screw_stand.py
"""

from math import cos, radians, sin, tan
from pathlib import Path

from build123d import (
    Axis, Box, Color, Compound, Cylinder, Location, Plane, Polygon, Pos, Rot, export_gltf, export_stl, extrude, fillet,
)

# Screen (case outline from Guition's spec sheet; measure the depth)
W, H, T = 181.8, 113.72, 16.4
ACTIVE_W, ACTIVE_H = 155.0, 86.7

# Standoffs in the corners of the case back.  PLACEHOLDERS: measure yours.
HOLE_IN_X, HOLE_IN_Y = 6.0, 6.0   # standoff centre in from the side edges, and from the top and bottom edges
STANDOFF = 0.0       # how far the standoffs stand proud of the case back
SCREW_D, HEAD_D, HEAD_H = 3.4, 6.2, 3.2   # M3 clearance, cap/pan head recess

# Stand
TILT = 35.0          # screen angle from the desk, degrees
LIFT = 5.0           # gap under the screen's lowest corner
PT = 5.0             # frame thickness
INSET = 1.0          # frame edge in from the screen's edge, so it can't be seen from the front
BAR, MID_BAR = 14.0, 26.0   # frame bar width; the middle bar carries the rail
STAND_W = 90.0       # stand width (narrower than the screen leaves more of the back free for cables)
RAIL_W, RAIL_H, RAIL_ANG = 14.0, 5.0, 30.0   # dovetail: width at the plate, height, side lean from square
FIT = 0.3            # dovetail play per side
CAP = 3.0            # closed end of the slot
TOP_STRUT, STRUT = 12.0, 6.0   # profile strut thickness (the top one carries the slot)
TOE_U, TOP_ABOVE = 8.0, 25.0   # stand's top face runs from TOE_U up the screen to TOP_ABOVE past the rail
REAR = 14.0          # rear foot, behind the top of the stand
R_OUT, R_IN = 3.0, 6.0   # profile corner rounding
MAX_H = 90.0

b = radians(TILT)
d = (cos(b), sin(b))      # up the screen's face
n = (sin(b), -cos(b))     # out through the screen's back
y0 = LIFT + T * cos(b)    # height of the screen's bottom front edge


def at(u, v):
    """Side-view point (depth, height) at u up the screen from its bottom edge and v behind its face."""
    return (u * d[0] + v * n[0], y0 + u * d[1] + v * n[1])


def cross(p1, p2, p3, p4):
    """Where line p1-p2 meets line p3-p4."""
    a1, b1 = p2[1] - p1[1], p1[0] - p2[0]
    a2, b2 = p4[1] - p3[1], p3[0] - p4[0]
    c1, c2 = a1 * p1[0] + b1 * p1[1], a2 * p3[0] + b2 * p3[1]
    det = a1 * b2 - a2 * b1
    return ((c1 * b2 - c2 * b1) / det, (a1 * c2 - a2 * c1) / det)


uc = H / 2                           # rail centre, up the screen
PW, PH = W - 2 * INSET, H - 2 * INSET
vb = T + STANDOFF                    # frame front
vs = vb + PT                         # frame back = stand's top face
rail_top = RAIL_W + 2 * RAIL_H * tan(radians(RAIL_ANG))

top = y0 + H * sin(b)
assert top <= MAX_H, f"screen top {top:.1f} mm is above {MAX_H} mm"

# Side views lie in the YZ plane (y = depth, z = height) and extrude across the width (x).
side = Plane(origin=(-STAND_W / 2, 0, 0), x_dir=(0, 1, 0), z_dir=(1, 0, 0))


def trapezoid(v, w0, w1, h):
    """Dovetail cross-section on the plane v behind the face, w0 wide there and w1 wide h further back."""
    return Polygon(at(uc - w0 / 2, v), at(uc + w0 / 2, v), at(uc + w1 / 2, v + h), at(uc - w1 / 2, v + h), align=None)


# Frame, built in the screen's own axes (x across, y into the screen from its face, z up its face), then put in place.
plate = Pos(0, vb + PT / 2, H / 2) * Box(PW, PT, PH)
win_h = (PH - 2 * BAR - MID_BAR) / 2
for sz in (-1, 1):
    plate -= Pos(0, vb + PT / 2, uc + sz * (MID_BAR + win_h) / 2) * Box(PW - 2 * BAR, PT + 1, win_h)
plate = fillet(plate.edges().filter_by(Axis.Y), radius=3)
local_yz = Plane(origin=(-STAND_W / 2 + CAP, 0, 0), x_dir=(0, 1, 0), z_dir=(1, 0, 0))
plate += extrude(local_yz * Polygon((vs - 0.01, uc - RAIL_W / 2), (vs - 0.01, uc + RAIL_W / 2),
                                    (vs + RAIL_H, uc + rail_top / 2), (vs + RAIL_H, uc - rail_top / 2), align=None),
                 amount=STAND_W - CAP, dir=(1, 0, 0))
for sx in (-1, 1):
    for sz in (-1, 1):
        hole = Pos(sx * (W / 2 - HOLE_IN_X), 0, H / 2 + sz * (H / 2 - HOLE_IN_Y))
        plate -= hole * Pos(0, vb + PT / 2, 0) * Rot(90, 0, 0) * Cylinder(SCREW_D / 2, PT + 1)
        plate -= hole * Pos(0, vs - HEAD_H / 2 + 0.01, 0) * Rot(90, 0, 0) * Cylinder(HEAD_D / 2, HEAD_H)
plate_print = plate.rotate(Axis.X, 90)                   # face down, rail up
plate_print = plate_print.translate((0, 0, -plate_print.bounding_box().min.Z))
screen_loc = Location((0, *at(0, 0)), (1, 0, 0), TILT - 90)
plate = screen_loc * plate

# Stand: an A-frame seen from the side.
A = at(TOE_U, vs)
C = at(uc + TOP_ABOVE, vs)
R = (C[0] + REAR, 0.0)
outer = [(A[0], 0.0), A, C, R]
i_top = (at(0, vs + TOP_STRUT), at(100, vs + TOP_STRUT))
i_base = ((0, STRUT), (100, STRUT))
rx, ry = R[0] - C[0], R[1] - C[1]
ln = (rx * rx + ry * ry) ** 0.5
off = (ry / ln * STRUT, -rx / ln * STRUT)    # inwards from the rear strut
i_rear = ((C[0] + off[0], C[1] + off[1]), (R[0] + off[0], R[1] + off[1]))
inner = [cross(*i_top, *i_base), cross(*i_top, *i_rear), cross(*i_base, *i_rear)]

profile = fillet(Polygon(*outer, align=None).vertices(), R_OUT) - fillet(Polygon(*inner, align=None).vertices(), R_IN)
stand = extrude(side * profile, amount=STAND_W, dir=(1, 0, 0))
stand -= Pos(CAP, 0, 0) * extrude(side * trapezoid(vs - 0.01, RAIL_W + 2 * FIT, rail_top + 2 * FIT, RAIL_H + FIT + 0.01),
                                  amount=STAND_W, dir=(1, 0, 0))

# Check the fit.
screen = screen_loc * Pos(0, T / 2, H / 2) * Box(W, T, H)
glass = screen_loc * Pos(0, -0.25, H / 2) * Box(ACTIVE_W, 0.5, ACTIVE_H)
for a, b_, name in ((stand, screen, "stand/screen"), (plate, screen, "plate/screen"), (stand, plate, "stand/plate")):
    clash = (a & b_).volume
    assert clash < 0.01, f"{name} overlap {clash:.2f} mm3"

out = Path(__file__).resolve().parent.parent / "models"
out.mkdir(exist_ok=True)
stand_print = stand.rotate(Axis.Y, -90)                    # on its side, closed end down
stand_print = stand_print.translate((0, 0, -stand_print.bounding_box().min.Z))
export_stl(plate_print, str(out / "screw-stand-v2-frame.stl"))
export_stl(stand_print, str(out / "screw-stand-v2.stl"))

stand.color, plate.color = Color(0.85, 0.85, 0.82), Color(0.55, 0.6, 0.65)
screen.color, glass.color = Color(0.12, 0.12, 0.13), Color(0.1, 0.25, 0.45)
stand.label, plate.label, screen.label, glass.label = "stand", "frame", "screen", "display"
export_gltf(Compound(children=[stand, plate, screen, glass]), str(out / "screw-stand-v2-with-screen.glb"), binary=True)

for name, part in (("stand", stand_print), ("frame", plate_print)):
    s = part.bounding_box().size
    print(f"{name} prints {s.X:.1f} x {s.Y:.1f} x {s.Z:.1f} mm, {part.volume / 1000:.0f} cm3")
print(f"screen top {top:.1f} mm above the desk; stand {stand.bounding_box().size.Z:.1f} mm tall,"
      f" {stand.bounding_box().size.Y:.1f} mm deep")
