"""Check that the models meet what the code snaps to them: belts, pipes, wires and signs."""

from pathlib import Path
import math
import re


ROOT = Path(__file__).resolve().parents[1]
MODELS = ROOT / "assets" / "models"
SOURCE = ROOT / "TeleportLogistics" / "Source" / "TeleportLogistics" / "Private"


def triangles(name):
    """In Unreal's axes: the OBJ import negates Y."""
    points, faces = [], []
    for line in (MODELS / f"SM_Teleporter{name}.obj").read_text().splitlines():
        if line.startswith("v "):
            x, y, z = map(float, line.split()[1:4])
            points.append((x, -y, z))
        elif line.startswith("f "):
            faces.append([int(token.split("/")[0]) - 1 for token in line.split()[1:]])
    return [[points[i] for i in face] for face in faces]


def hits(faces, axis, first, second):
    """Where a line along the axis (x, y or z: 0, 1, 2) crosses the model; first and second are its place on the other two."""
    j, k = [i for i in range(3) if i != axis]
    found = []
    for a, b, c in faces:
        area = (b[k]-c[k])*(a[j]-c[j]) + (c[j]-b[j])*(a[k]-c[k])
        if abs(area) < 1e-8:
            continue
        u = ((b[k]-c[k])*(first-c[j]) + (c[j]-b[j])*(second-c[k]))/area
        v = ((c[k]-a[k])*(first-c[j]) + (a[j]-c[j])*(second-c[k]))/area
        if min(u, v, 1-u-v) >= -1e-6:
            found.append(u*a[axis] + v*b[axis] + (1-u-v)*c[axis])
    return found


building, travel = ((SOURCE / f"TeleportLogistics{name}.cpp").read_text() for name in ("Building", "Travel"))


def placed(source, pattern):
    """A place the code gives, read from it."""
    found = re.findall(pattern + r"FVector\(([-\d., ]+)\)", source)
    assert found, pattern
    return [tuple(map(float, each.split(","))) for each in found]


item_sign, fluid_sign, hub_sign = placed(building, r"AddSignMount\(")
travel_sign, = placed(travel, r"Point->SetRelativeLocation\(")
belt, = placed(building, r"Belt->SetRelativeLocation\(")
pipe, = placed(building, r"Pipe->SetRelativeLocation\(")
hub_wire, = placed(building, r"Power->SetRelativeLocation\(")
travel_wire, = placed(travel, r"Power->SetRelativeLocation\(")
model = {name: triangles(name) for name in ("ItemInput", "ItemOutput", "FluidInput", "FluidOutput", "Hub", "TravelHub")}

for name in ("ItemInput", "ItemOutput"):
    for y in range(-81, 82, 27):
        for z in range(115, 256, 20):  # above the belt, inside the opening
            front = max(hits(model[name], 0, y, z), default=None)
            assert front is not None and front <= belt[0] + .1, (name, "belt mouth blocked, or open right through", y, z, front)
for name in ("FluidInput", "FluidOutput"):
    for radius in (3, 25, 45, 60):
        for i in range(12):
            angle = (i + .37)*math.tau/12
            front = max(hits(model[name], 0, radius*math.cos(angle), pipe[2] + radius*math.sin(angle)), default=None)
            assert front is not None and front <= pipe[0] + .1, (name, "pipe port blocked, or open right through", radius, front)
for name, (x, y, z) in (("ItemInput", item_sign), ("ItemOutput", item_sign), ("FluidInput", fluid_sign),
                        ("FluidOutput", fluid_sign), ("Hub", hub_sign), ("TravelHub", travel_sign)):
    for dy in (-40, 0.3, 40):
        for dz in (-5, 0.3, 5):  # the back of a sign lies on the pad, which faces -X
            wall = min((h for h in hits(model[name], 0, y + dy, z + dz) if h > x - 60), default=1e9)
            assert abs(wall - x) < 1, (name, "sign point off its pad", dy, dz, wall, x)
for name, (x, y, z) in (("Hub", hub_wire), ("TravelHub", travel_wire)):
    top = max(hits(model[name], 2, x + .2, y + .3), default=-1e9)
    assert abs(top - z) < 2.5, (name, "wire end off its mast", top, z)
for token in ("Belt->SetRelativeRotation(FRotator::ZeroRotator);", "Pipe->SetRelativeRotation(FRotator::ZeroRotator);",
              "Power->SetRelativeRotation(FRotator(0, 180, 0));"):
    assert token in building, token
print("PASS: belts and pipes run clear to where they join and stop at a closed back; signs lie on their pads; wires end on their masts")
