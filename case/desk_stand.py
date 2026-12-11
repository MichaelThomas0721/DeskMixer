"""Low desk stand for the Guition JC1060P470 (7", in its factory case), to fit under a monitor 100 mm above the desk.

One solid wedge, printed the way it stands: the profile only ever rises from the bed (no overhangs, no supports).
The screen rests on a ledge at the front, leans back on the wedge and is kept from sliding by a low lip.
A channel down the middle leaves room for a cable from the back or bottom edge.

Run: /data/state/pa/tools/build123d/bin/python case/desk_stand.py
"""

from math import cos, radians, sin
from pathlib import Path

from build123d import (
    Box, Color, Compound, Location, Plane, Polygon, Pos, extrude, export_gltf, export_stl,
)

# Screen (measure yours: the case outline is from Guition's spec sheet, the depth is an estimate)
W, H, T = 181.8, 113.72, 16.4   # width, height, depth of the cased screen
ACTIVE_W, ACTIVE_H = 155.0, 86.7

# Stand
TILT = 35.0          # screen angle from the desk, degrees
CLR = 0.6            # play around the screen's bottom edge
UNDER = 4.0          # material under the screen's lowest corner
LIP_T, LIP_RISE = 4.0, 4.0   # lip in front of the screen: thickness, height above the screen's bottom edge
REST = 60.0          # how far up the screen's back the wedge reaches
TAIL = 96.0          # foot length behind the screen's bottom front edge (keeps it from tipping back when touched)
FOOT = 4.0           # foot thickness at the back
NOSE = 6.0           # slope of the front face
CHAN_W, CHAN_FLOOR = 40.0, 3.0   # cable channel width, floor thickness
MAX_H = 90.0         # must clear the monitor (100 mm) with room to spare

b = radians(TILT)
d = (cos(b), sin(b))      # up the screen face (towards the back)
n = (sin(b), -cos(b))     # into the screen, from its face to its back
Tp = T + CLR


def add(p, v, k=1.0):
    return (p[0] + v[0] * k, p[1] + v[1] * k)


# Side profile: x is depth (front to back), y is height.  P0 = screen's bottom front edge.
P0 = (0.0, UNDER - n[1] * Tp)                # lowest screen corner (bottom back) sits UNDER above the desk
B0 = add(P0, n, Tp)                          # bottom back edge of the screen, on the ledge
B1 = add(B0, d, REST)                        # top of the wedge, on the screen's back
lip_x = P0[0] - CLR / 2
profile = [
    (lip_x - LIP_T - NOSE, 0.0),
    (lip_x - LIP_T, P0[1] + LIP_RISE),
    (lip_x, P0[1] + LIP_RISE),
    (lip_x, P0[1]),
    P0, B0, B1,
    (TAIL, FOOT),
    (TAIL, 0.0),
]

top = P0[1] + H * sin(b)
depth = TAIL - profile[0][0]
assert top <= MAX_H, f"screen top {top:.1f} mm is above {MAX_H} mm"

# The profile lies in the YZ plane (y = depth, z = height) and is extruded across the width (x).
side = Plane(origin=(-W / 2, 0, 0), x_dir=(0, 1, 0), z_dir=(1, 0, 0))
stand = extrude(side * Polygon(*profile, align=None), amount=W, dir=(1, 0, 0))

# Cable channel: from the ledge to the back, down to a thin floor.  Open on top, so it prints without overhangs.
chan_len = TAIL - P0[0] + 1
stand -= Pos(0, P0[0] + chan_len / 2, CHAN_FLOOR + 50) * Box(CHAN_W, chan_len, 100)

out = Path(__file__).resolve().parent.parent / "models"
out.mkdir(exist_ok=True)
export_stl(stand, str(out / "desk-stand.stl"))

# Preview with the screen in place.
S0 = add(P0, n, CLR)   # resting on the wedge
screen_loc = Location((0, S0[0], S0[1]), (1, 0, 0), TILT - 90)
screen = screen_loc * Pos(0, T / 2, H / 2) * Box(W, T, H)       # local: y into the screen, z up its face
glass = screen_loc * Pos(0, -0.25, H / 2) * Box(ACTIVE_W, 0.5, ACTIVE_H)
stand.color, screen.color, glass.color = Color(0.85, 0.85, 0.82), Color(0.12, 0.12, 0.13), Color(0.1, 0.25, 0.45)
stand.label, screen.label, glass.label = "stand", "screen", "display"
export_gltf(Compound(children=[stand, screen, glass]), str(out / "desk-stand-with-screen.glb"), binary=True)

bb = stand.bounding_box()
print(f"stand {bb.size.X:.1f} x {bb.size.Y:.1f} x {bb.size.Z:.1f} mm, volume {stand.volume / 1000:.0f} cm3")
print(f"screen top {top:.1f} mm above the desk, footprint depth {depth:.1f} mm")
