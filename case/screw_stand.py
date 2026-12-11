"""Floating desk stand for the Guition JC1060P470 (7", in its factory case), to fit under a monitor 100 mm up.

Three printed parts, hidden behind the screen:
- a frame that screws onto the four corner standoffs on the screen's back (M2 x 6).  It rings the raised box in the
  middle of the back, so the USB-C ports, Ethernet jack and pin header on that box stay free;
- two slim A-frame legs that slide onto dovetail rails on the frame's left and right bars, from the outside.  Each
  slot is closed at the leg's outer end, so the legs stop in place and between them the screen can't slide sideways.
The cables plug straight into the back of the box and drop to the desk between the legs.

Screen dimensions are from Guition's structure drawing (JC1060P470C_I_W_Y.zip, 3-Structure_Diagram).

All three print without supports: the frame flat, face down (only the rails' sides lean, 30 degrees from upright);
the legs on their sides, closed end down, so every wall of their profile is upright.

Run: /data/state/pa/tools/build123d/bin/python case/screw_stand.py
"""

from math import cos, degrees, hypot, radians, sin, tan
from pathlib import Path

from build123d import (
    Axis, Circle, Color, Compound, Cylinder, JernArc, Line, Location, Plane, Polygon, Pos, RectangleRounded, Rot, Wire,
    export_gltf, export_stl, extrude, fillet, sweep,
)

# Screen, from Guition's drawing: x across (right, seen from the front) and y up from the middle of the case, depth
# back from the glass.
W, H = 181.80, 113.72           # case outline
CASE_T, CASE_R = 8.00, 4.5      # case depth, corner radius
ACTIVE_W, ACTIVE_H = 155.01, 86.72
POST_X, POST_Y = 83.0, 49.5     # corner standoffs, 166.00 x 99.00 mm apart, with M2 brass inserts
POST_D, POST_H = 5.4, 5.00      # standoff diameter, height above the case back
BOX_X, BOX_Y = (-62.20, 62.46), (-37.45, 37.19)   # raised box in the middle of the back
BOX_H, BOX_R = 8.38, 5.1
RJ45_X, RJ45_Y, RJ45_H = (-38.80, -21.66), (-3.70, 12.57), 4.00   # Ethernet jack, proud of the box
USB = ((-47.90, 18.75), (-47.80, 6.05))   # USB-C ports in the box: Full speed (the mixer's), High speed
USB_SLOT = (6.5, 12.35)                   # their openings
PLUG = (7.0, 12.5, 32.0)        # room kept behind each port: plug thickness, width, length with strain relief

SCREW_D, HEAD_D, HEAD_H = 2.5, 5.4, 2.5   # M2 clearance; recess for a pan head or a washer

# Stand
TILT = 35.0          # screen angle from the desk, degrees
LIFT = 5.0           # gap under the frame's lowest edge
PT = 5.0             # frame thickness
INSET = 1.0          # frame edge in from the screen's edge, so it can't be seen from the front
OPEN_X, OPEN_Y, OPEN_R = 64.6, 42.0, 6.0   # frame opening, half sizes: 2 mm beside the box, 5 above and below it
RAIL_W, RAIL_H, RAIL_ANG = 14.0, 5.0, 30.0   # dovetail: width at the frame, height, side lean from square
FIT = 0.3            # dovetail play per side
CAP = 3.0            # closed outer end of each leg's slot
TOP_STRUT, STRUT = 12.0, 6.0   # leg profile strut thickness (the top one carries the slot)
TOE_U, TOP_ABOVE = 12.0, 25.0  # legs' top face: TOE_U up the screen (above the lower screws) to TOP_ABOVE past the rail
REAR = 14.0          # rear foot, behind the top of the leg
R_OUT, R_IN = 3.0, 6.0   # profile corner rounding
MAX_H = 90.0

b = radians(TILT)
d = (cos(b), sin(b))      # up the screen's face
n = (sin(b), -cos(b))     # out through the screen's back
vf = CASE_T + POST_H      # frame front, on the standoffs
vs = vf + PT              # frame back = legs' top face
y0 = LIFT - INSET * sin(b) + vs * cos(b)   # height of the glass's bottom edge, with the frame's lowest edge LIFT up
uc = H / 2                # rails, halfway up the screen
LEG_X = (OPEN_X, W / 2 - INSET)   # each leg is as wide as the frame's side bar
lean = tan(radians(RAIL_ANG))
rail_top = RAIL_W + 2 * RAIL_H * lean
slot_w = RAIL_W + 2 * FIT / cos(radians(RAIL_ANG))   # the rail grown by FIT all round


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


def slab(x, u, w, h, r, v, t):
    """Rounded w x h plate centred at x across and u up the screen, from v to v + t behind the face (screen axes)."""
    face = Plane(origin=(x, v, u), x_dir=(1, 0, 0), z_dir=(0, -1, 0)) * RectangleRounded(w, h, r)
    return extrude(face, amount=t, dir=(0, 1, 0))


def along_x(x0, length, section):
    """Extrude a side-view section (depth, height) across from x0."""
    return extrude(Plane(origin=(x0, 0, 0), x_dir=(0, 1, 0), z_dir=(1, 0, 0)) * section, amount=length, dir=(1, 0, 0))


def trapezoid(v, w0, w1, h):
    """Dovetail cross-section on the plane v behind the face, w0 wide there and w1 wide h further back."""
    return Polygon(at(uc - w0 / 2, v), at(uc + w0 / 2, v), at(uc + w1 / 2, v + h), at(uc - w1 / 2, v + h), align=None)


top = y0 + H * sin(b)
assert top <= MAX_H, f"screen top {top:.1f} mm is above {MAX_H} mm"


def mid(a):
    return (a[0] + a[1]) / 2


def span(a):
    return a[1] - a[0]


# The screen, in its own axes (x across, y back from the glass, z up its face from the bottom edge).
face_at = CASE_T + BOX_H          # back of the raised box, where the ports are
screen = slab(0, uc, W, H, CASE_R, 0, CASE_T)
screen += slab(mid(BOX_X), uc + mid(BOX_Y), span(BOX_X), span(BOX_Y), BOX_R, CASE_T, BOX_H)
screen += slab(mid(RJ45_X), uc + mid(RJ45_Y), span(RJ45_X), span(RJ45_Y), 0.5, face_at, RJ45_H)
for x, y in USB:
    screen -= slab(x, uc + y, *USB_SLOT, USB_SLOT[0] / 2 - 0.05, face_at - 2, 2.1)
for sx in (-1, 1):
    for sz in (-1, 1):
        post = Pos(sx * POST_X, CASE_T + POST_H / 2, uc + sz * POST_Y) * Rot(90, 0, 0)
        screen += post * Cylinder(POST_D / 2, POST_H)
        screen -= post * Cylinder(1.0, POST_H + 0.1)
glass = slab(0, uc, ACTIVE_W, ACTIVE_H, 0.5, -0.3, 0.3)
room = [slab(x, uc + y, PLUG[0], PLUG[1], 2.0, face_at, PLUG[2]) for x, y in USB]   # where plugs go
plug = slab(USB[0][0], uc + USB[0][1], PLUG[0], PLUG[1], 2.0, face_at, 24.0)       # the mixer's cable, for the preview
plug += Pos(USB[0][0], face_at + 24 + 4, uc + USB[0][1]) * Rot(90, 0, 0) * Cylinder(2.8, 8)

# Frame
frame = slab(0, uc, W - 2 * INSET, H - 2 * INSET, CASE_R - INSET, vf, PT)
frame -= slab(0, uc, 2 * OPEN_X, 2 * OPEN_Y, OPEN_R, vf - 1, PT + 2)
for sx in (-1, 1):
    for sz in (-1, 1):
        hole = Pos(sx * POST_X, 0, uc + sz * POST_Y)
        frame -= hole * Pos(0, vf + PT / 2, 0) * Rot(90, 0, 0) * Cylinder(SCREW_D / 2, PT + 1)
        frame -= hole * Pos(0, vs - HEAD_H / 2 + 0.01, 0) * Rot(90, 0, 0) * Cylinder(HEAD_D / 2, HEAD_H)
rail = Polygon((vs - 0.01, uc - RAIL_W / 2), (vs - 0.01, uc + RAIL_W / 2),
               (vs + RAIL_H, uc + rail_top / 2), (vs + RAIL_H, uc - rail_top / 2), align=None)
rail_len = span(LEG_X) - CAP - 0.4      # from the opening out to just short of the legs' closed ends
for x0 in (OPEN_X, -OPEN_X - rail_len):
    frame += along_x(x0, rail_len, rail)
frame_print = frame.rotate(Axis.X, 90)                   # face down, rails up
frame_print = frame_print.translate((0, 0, -frame_print.bounding_box().min.Z))

screen_loc = Location((0, *at(0, 0)), (1, 0, 0), TILT - 90)
screen, glass, frame, plug = (screen_loc * s for s in (screen, glass, frame, plug))
room = [screen_loc * r for r in room]

# Legs: an A-frame seen from the side, as wide as the frame's side bar.
A = at(TOE_U, vs)
C = at(uc + TOP_ABOVE, vs)
R = (C[0] + REAR, 0.0)
outer = [(A[0], 0.0), A, C, R]
i_top = (at(0, vs + TOP_STRUT), at(100, vs + TOP_STRUT))
i_base = ((0, STRUT), (100, STRUT))
rx, ry = R[0] - C[0], R[1] - C[1]
ln = hypot(rx, ry)
off = (ry / ln * STRUT, -rx / ln * STRUT)    # inwards from the rear strut
i_rear = ((C[0] + off[0], C[1] + off[1]), (R[0] + off[0], R[1] + off[1]))
inner = [cross(*i_top, *i_base), cross(*i_top, *i_rear), cross(*i_base, *i_rear)]
profile = fillet(Polygon(*outer, align=None).vertices(), R_OUT) - fillet(Polygon(*inner, align=None).vertices(), R_IN)
slot = trapezoid(vs - 0.01, slot_w, slot_w + 2 * (RAIL_H + FIT + 0.01) * lean, RAIL_H + FIT + 0.01)
leg_w, slot_len = span(LEG_X), span(LEG_X) - CAP + 1
leg_r = along_x(LEG_X[0], leg_w, profile) - along_x(LEG_X[0] - 1, slot_len, slot)
leg_l = along_x(-LEG_X[1], leg_w, profile) - along_x(-LEG_X[1] + CAP, slot_len, slot)

# The mixer's cable: out of the plug, bending down onto the desk and away to the back.
r_c, bend = 2.0, 12.0
p0 = at(uc + USB[0][1], face_at + 24 + 8)
dip = radians(90) - b                        # the cable leaves the plug this far below level
p1 = (p0[0] + n[0] * (p0[1] - r_c - bend * (1 - cos(dip))) / cos(b), r_c + bend * (1 - cos(dip)))
arc = JernArc(p1, n, bend, degrees(dip))
run = Wire([*Line(p0, p1).edges(), *arc.edges(), *Line(arc @ 1, ((arc @ 1).X + 80, r_c)).edges()])
run = Plane(origin=(USB[0][0], 0, 0), x_dir=(0, 1, 0), z_dir=(1, 0, 0)) * run
cable = sweep(Plane(origin=run @ 0, z_dir=run % 0) * Circle(r_c), path=run)

# Check the fit.
pairs = [(frame, screen, "frame/screen")]
for leg in (leg_l, leg_r):
    pairs += [(leg, screen, "leg/screen"), (leg, frame, "leg/frame")]
pairs += [(r, part, "plug room/stand") for r in room for part in (frame, leg_l, leg_r)]
for a, b_, name in pairs:
    clash = (a & b_).volume
    assert clash < 0.01, f"{name} overlap {clash:.2f} mm3"
plug_low = min(r.bounding_box().min.Z for r in room)
assert plug_low > 5, f"plugs reach {plug_low:.1f} mm from the desk"
assert frame.bounding_box().min.Z > LIFT - 0.1 and abs(leg_r.bounding_box().min.Z) < 0.01

out = Path(__file__).resolve().parent.parent / "models"
out.mkdir(exist_ok=True)
prints = {"frame": frame_print}
for name, leg, turn in (("leg-left", leg_l, -90), ("leg-right", leg_r, 90)):
    part = leg.rotate(Axis.Y, turn)                       # on its side, closed end down
    prints[name] = part.translate((0, 0, -part.bounding_box().min.Z))
for name, part in prints.items():
    export_stl(part, str(out / f"screw-stand-v3-{name}.stl"))

# All three on one plate for the P1S: the frame at the back, the legs in front of it.
GAP, BED = 10.0, 240.0     # space between parts; the part of the 256 mm bed kept clear of the purge line
fb = prints["frame"].bounding_box()
plate = [Pos(-fb.center().X, (fb.size.Y + GAP) / 2 - fb.center().Y, 0) * prints["frame"]]
for side, name in ((-1, "leg-left"), (1, "leg-right")):
    lb = prints[name].bounding_box()
    to = (side * (lb.size.X + GAP) / 2 - lb.center().X, -(lb.size.Y + GAP) / 2 - lb.center().Y, 0)
    plate.append(Pos(*to) * prints[name])
plate = Compound(children=plate)
pb = plate.bounding_box()
assert pb.size.X <= BED and pb.size.Y <= BED and abs(pb.min.Z) < 0.01, f"plate {pb.size.X:.0f} x {pb.size.Y:.0f} mm"
export_stl(plate, str(out / "screw-stand-v3-plate.stl"))

leg_l.color = leg_r.color = Color(0.85, 0.85, 0.82)
frame.color, screen.color, glass.color = Color(0.55, 0.6, 0.65), Color(0.12, 0.12, 0.13), Color(0.1, 0.25, 0.45)
plug.color = cable.color = Color(0.3, 0.3, 0.32)
for part, label in ((leg_l, "left leg"), (leg_r, "right leg"), (frame, "frame"), (screen, "screen"), (glass, "display"),
                    (plug, "USB-C plug"), (cable, "USB cable")):
    part.label = label
export_gltf(Compound(children=[leg_l, leg_r, frame, screen, glass, plug, cable]),
            str(out / "screw-stand-v3-with-screen.glb"), binary=True)

for name, part in prints.items():
    s = part.bounding_box().size
    print(f"{name} prints {s.X:.1f} x {s.Y:.1f} x {s.Z:.1f} mm, {part.volume / 1000:.0f} cm3")
print(f"plate {pb.size.X:.1f} x {pb.size.Y:.1f} mm")
leg_bb = leg_r.bounding_box()
print(f"screen top {top:.1f} mm above the desk; legs {leg_bb.size.Z:.1f} mm tall, {leg_bb.size.Y:.1f} mm deep")
print(f"plugs end {plug_low:.1f} mm above the desk at the lowest; frame {frame.bounding_box().min.Z:.1f} mm up")
