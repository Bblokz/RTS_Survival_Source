"""Turns an ArmorPlateAudit log into a ranked report of armour boxes that misread hits, and a draft what-if file that
proposes a box change for each cluster of wrong hits.

  python armor_audit_report.py <ArmorPlateAudit_X.log> <out.md> [<draft_whatif.txt>]

What counts (all from shells fired the way a hostile projectile flies):
- wrong face: a front face resolves a side or rear plate (or the reverse, a rear face resolves a front plate).
- ghost: a shell aimed at one of the vehicle's own aim points flies through it.
- fallback: a hit outside every box; the armour picks the plate with the nearest box centre, so it is a guess.
- probe wrong: the older side/front/rear probe pattern resolved a plate of the opposite side.

Suggestions in the draft what-if (test them with run_armor_audit.sh -ArmorPlateAuditWhatIf=<file>; the report of that
run compares each vehicle with its @whatif copy):
- grow: an existing plate of the right facing that the lookup reaches before the box that wrongly holds the hit. Its
  Make Box Min/Max is widened to include the hits. Only when every hit needs less than GROW_LIMIT_CM.
- add: a new unit-scale plate (unit scale sorts before every legacy box) as a slab fitted to the hits, oriented to
  the face. Type and armour come from the nearest plate of that facing; CHECK lines have none to copy.
A what-if that lowers the wrong faces can still move other hits: compare the probe columns before applying it.
"""
import collections
import math
import re
import sys

try:
    import numpy
except ImportError:
    numpy = None

GROW_LIMIT_CM = 50.0
# Hits of one face and plate closer than this (mesh space, cm) belong to one cluster.
CLUSTER_RADIUS_CM = 45.0
GROW_MARGIN = 2.0
# New slabs: depth behind and in front of the fitted face, and margin around the hits on the face.
SLAB_DEPTH_INSIDE = 15.0
SLAB_DEPTH_OUTSIDE = 10.0
SLAB_FACE_MARGIN = 8.0

VECTOR_COMPONENT = re.compile(r"([XYZ])=(-?[\d.]+)")
ROTATOR_COMPONENT = re.compile(r"([PYR])=(-?[\d.]+)")
SHELL_LINE = re.compile(
    r"RTS_ARMOR_AUDIT shell (\S+) (.+?) (ok|bounce|WRONG_FACE|UNREGISTERED|GHOST|miss) target=(V\([^)]*\)) "
    r"hit=(\S+) at=(V\([^)]*\)|-) face=(\S+) plate=(\S+) raw=(\S+) eff=(\S+)(.*)$")
PLATE_LINE = re.compile(
    r"RTS_ARMOR_AUDIT plate (\S+) slot=(\d+) index=(\d+) type=(\S+) armour=(\S+) addon=(\S+) box_scale=(V\([^)]*\)) "
    r"actor_min=(V\([^)]*\)) actor_max=(V\([^)]*\)) loc=(V\([^)]*\)) rot=(R\([^)]*\)) authored_min=(V\([^)]*\)) authored_max=(V\([^)]*\))")
SUMMARY_LINE = re.compile(r"RTS_ARMOR_AUDIT summary (\S+) modules_finalized=(\d) wrong=(\d+) noted=(\d+) missed=(\d+)")
VEHICLE_LINE = re.compile(r"RTS_ARMOR_AUDIT vehicle (\S+) armour_component=(\d)")
FAIL_LINE = re.compile(r"RTS_ARMOR_AUDIT FAIL (.*)$")
AIM_SUMMARY_LINE = re.compile(r"RTS_ARMOR_AUDIT shellsummary (\S+) hull aim_points=(\S+) shells=")
COMPONENT_LINE = re.compile(r"RTS_ARMOR_AUDIT component (\S+) (\S+) owner_actor=\S+ asset=(\S+) visible=\d query=(\d) "
                            r"shell_response=(\d) registered=(\d)")

MIRRORED_SIDE_TYPES = {"Plate_SideLeft": "Plate_SideRight", "Plate_SideLowerLeft": "Plate_SideLowerRight",
                       "Turret_SideLeft": "Turret_SideRight"}
MIRRORED_SIDE_TYPES.update({right: left for left, right in list(MIRRORED_SIDE_TYPES.items())})


def parse_vector(text):
    if text in ("-", "V(0)"):
        return (0.0, 0.0, 0.0)
    values = {axis: float(value) for axis, value in VECTOR_COMPONENT.findall(text)}
    return (values.get("X", 0.0), values.get("Y", 0.0), values.get("Z", 0.0))


def parse_rotator(text):
    values = {axis: float(value) for axis, value in ROTATOR_COMPONENT.findall(text)}
    return (values.get("P", 0.0), values.get("Y", 0.0), values.get("R", 0.0))


def parse_triplet(text):
    return tuple(float(value) for value in text.split(","))


def format_triplet(values):
    return ",".join(("%.1f" % value).rstrip("0").rstrip(".") if abs(value) >= 0.05 else "0" for value in values)


class Shell:
    def __init__(self, match):
        (self.vehicle, self.label, self.verdict, _target, hit, at, self.face, self.plate, raw, _eff,
         rest) = match.groups()
        self.grid = self.label.split()[0]
        self.component = hit.split("/")[-1] if "/" in hit else hit
        self.actor_point = parse_vector(at)
        self.raw = float(raw)
        fields = dict(token.split("=", 1) for token in rest.split() if "=" in token)
        self.slot = int(fields["slot"]) if fields.get("slot", "-") != "-" else None
        self.box = int(fields["box"]) if fields.get("box", "-") != "-" else None
        self.grow = None
        if "grow" in fields:
            index, point, cm = fields["grow"].split(":")
            self.grow = (int(index), parse_triplet(point), float(cm))
        self.mesh_point = parse_triplet(fields["add"]) if "add" in fields else None
        self.reference = int(fields["ref"]) if "ref" in fields else -1


class Vehicle:
    def __init__(self, name):
        self.name = name
        self.has_armour = True
        self.plates = {}
        self.shells = []
        self.probe_wrong = 0
        self.probe_noted = 0
        self.aim_points = []
        # Registered meshes that block shells: (component, mesh asset).
        self.armour_meshes = []

    def count(self, predicate):
        return sum(1 for shell in self.shells if predicate(shell))

    @property
    def wrong(self):
        return [shell for shell in self.shells if shell.verdict == "WRONG_FACE"]

    @property
    def ghosts(self):
        return self.count(lambda shell: shell.verdict == "GHOST")

    @property
    def fallbacks(self):
        return self.count(lambda shell: shell.box == -1)

    @property
    def score(self):
        return len(self.wrong) + self.ghosts + self.probe_wrong


def read_log(path):
    vehicles = collections.OrderedDict()
    failures = []

    def vehicle(name):
        if name not in vehicles:
            vehicles[name] = Vehicle(name)
        return vehicles[name]

    with open(path, encoding="utf-8", errors="replace") as handle:
        for line in handle:
            if "RTS_ARMOR_AUDIT" not in line:
                continue
            match = SHELL_LINE.search(line)
            if match:
                shell = Shell(match)
                vehicle(shell.vehicle).shells.append(shell)
                continue
            match = PLATE_LINE.search(line)
            if match:
                (name, slot, index, plate_type, armour, _addon, scale, actor_min, actor_max, loc, rot, box_min,
                 box_max) = match.groups()
                vehicle(name).plates[(int(slot), int(index))] = {
                    "type": plate_type, "armour": float(armour), "scale": parse_vector(scale),
                    "actor_min": parse_vector(actor_min), "actor_max": parse_vector(actor_max),
                    "loc": parse_vector(loc), "rot": parse_rotator(rot), "min": parse_vector(box_min),
                    "max": parse_vector(box_max)}
                continue
            match = SUMMARY_LINE.search(line)
            if match:
                name = match.group(1).split("#")[0]
                vehicle(name).probe_wrong += int(match.group(3))
                vehicle(name).probe_noted += int(match.group(4))
                continue
            match = AIM_SUMMARY_LINE.search(line)
            if match:
                vehicle(match.group(1)).aim_points = match.group(2).split(";")
                continue
            match = COMPONENT_LINE.search(line)
            if match:
                name, component, asset, _query, _response, registered = match.groups()
                if registered == "1" and (component, asset) not in vehicle(name).armour_meshes:
                    vehicle(name).armour_meshes.append((component, asset))
                continue
            match = VEHICLE_LINE.search(line)
            if match:
                vehicle(match.group(1)).has_armour = match.group(2) == "1"
                continue
            match = FAIL_LINE.search(line)
            if match:
                failures.append(match.group(1).strip())
    return vehicles, failures


def cluster(shells):
    """Single-linkage clusters of hits in mesh space."""
    groups = []
    for shell in shells:
        joined = [group for group in groups
                  if any(math.dist(shell.mesh_point, other.mesh_point) <= CLUSTER_RADIUS_CM for other in group)]
        merged = [shell]
        for group in joined:
            merged.extend(group)
            groups.remove(group)
        groups.append(merged)
    return groups


def rotator_from_axes(x_axis, y_axis, z_axis):
    """FMatrix::Rotator for an orthonormal basis (pitch, yaw, roll in degrees)."""
    pitch = math.degrees(math.atan2(x_axis[2], math.hypot(x_axis[0], x_axis[1])))
    yaw = math.degrees(math.atan2(x_axis[1], x_axis[0]))
    sp, cp = math.sin(math.radians(pitch)), math.cos(math.radians(pitch))
    sy, cy = math.sin(math.radians(yaw)), math.cos(math.radians(yaw))
    # Y axis of FRotationMatrix(pitch, yaw, 0).
    y_without_roll = (-sy, cy, 0.0)
    roll = math.degrees(math.atan2(numpy.dot(z_axis, y_without_roll), numpy.dot(y_axis, y_without_roll)))
    return pitch, yaw, roll


def fit_slab(points, face):
    """A box around the hits, oriented to their face: (location, rotation, box_min, box_max) in mesh space."""
    centre = [sum(axis) / len(points) for axis in zip(*points)]
    if numpy is None:
        mins = [min(axis) for axis in zip(*points)]
        maxs = [max(axis) for axis in zip(*points)]
        box_min = [mins[i] - centre[i] - SLAB_FACE_MARGIN for i in range(3)]
        box_max = [maxs[i] - centre[i] + SLAB_FACE_MARGIN for i in range(3)]
        return centre, (0.0, 0.0, 0.0), box_min, box_max
    outward = numpy.array({"rear": (-1.0, 0.0, 0.0), "left": (0.0, -1.0, 0.0),
                           "right": (0.0, 1.0, 0.0)}.get(face, (1.0, 0.0, 0.0)))
    offsets = numpy.array(points) - numpy.array(centre)
    x_axis = outward
    if len(points) >= 3:
        # The hits lie on a face: its normal is the direction they spread least in.
        _, spread, basis = numpy.linalg.svd(offsets, full_matrices=False)
        normal = basis[-1]
        if spread[1] > 1.0 and abs(numpy.dot(normal, outward)) >= 0.5:
            x_axis = normal if numpy.dot(normal, outward) > 0 else -normal
    # The slab's Y stays as close to the mesh's Y (X for side faces) as the normal allows.
    reference = numpy.array((0.0, 1.0, 0.0) if face in ("front", "rear") else (1.0, 0.0, 0.0))
    y_axis = reference - numpy.dot(reference, x_axis) * x_axis
    y_axis /= numpy.linalg.norm(y_axis)
    z_axis = numpy.cross(x_axis, y_axis)
    local = offsets @ numpy.vstack((x_axis, y_axis, z_axis)).T
    box_min = [local[:, 0].min() - SLAB_DEPTH_INSIDE, local[:, 1].min() - SLAB_FACE_MARGIN,
               local[:, 2].min() - SLAB_FACE_MARGIN]
    box_max = [local[:, 0].max() + SLAB_DEPTH_OUTSIDE, local[:, 1].max() + SLAB_FACE_MARGIN,
               local[:, 2].max() + SLAB_FACE_MARGIN]
    return centre, rotator_from_axes(x_axis, y_axis, z_axis), box_min, box_max


def new_plate_type(face, slot, reference_plate):
    if reference_plate is not None:
        return reference_plate["type"], reference_plate["armour"], False
    if face == "front":
        return ("Turret_Front" if slot > 0 else "Plate_Front"), 0.0, True
    if face == "rear":
        return ("Turret_Rear" if slot > 0 else "Plate_Rear"), 0.0, True
    side = "Left" if face == "left" else "Right"
    return ("Turret_Side" + side if slot > 0 else "Plate_Side" + side), 0.0, True


def get_mirrored_side_fix(vehicle, slot, face, plate_type, group):
    """A side face that resolves the other side's plate, from one box lying on the hit's side: that box's type is
    swapped. Returns (index, type it should have) or None."""
    if face not in ("left", "right") or plate_type not in MIRRORED_SIDE_TYPES:
        return None
    boxes = {shell.box for shell in group}
    if len(boxes) != 1 or min(boxes) < 0:
        return None
    index = boxes.pop()
    plate = vehicle.plates.get((slot, index))
    if plate is None or plate["type"] != plate_type:
        return None
    side_sign = -1.0 if face == "left" else 1.0
    near, far = sorted((plate["actor_min"][1] * side_sign, plate["actor_max"][1] * side_sign))
    # Most of the box must lie on the hit's side; a box spanning the whole width is a coverage problem instead.
    if far <= 0.0 or -near > 0.3 * (far - near):
        return None
    return index, MIRRORED_SIDE_TYPES[plate_type]


def suggest(vehicle):
    """Clusters of wrong hits with a grow or add suggestion each, and the what-if lines that apply them."""
    findings, grows, adds, retypes = [], {}, [], {}
    by_key = collections.defaultdict(list)
    for shell in vehicle.wrong:
        if shell.mesh_point is not None:
            by_key[(shell.slot, shell.face, shell.plate)].append(shell)
    for (slot, face, plate), shells in sorted(by_key.items(), key=lambda item: -len(item[1])):
        for group in cluster(shells):
            actor_points = [shell.actor_point for shell in group]
            region = (tuple(min(axis) for axis in zip(*actor_points)), tuple(max(axis) for axis in zip(*actor_points)))
            retype = get_mirrored_side_fix(vehicle, slot, face, plate, group)
            grow_indices = {shell.grow[0] for shell in group if shell.grow}
            growable = (len(grow_indices) == 1 and all(shell.grow for shell in group)
                        and max(shell.grow[2] for shell in group) <= GROW_LIMIT_CM)
            finding = {"slot": slot, "face": face, "plate": plate, "count": len(group), "region": region,
                       "grids": collections.Counter(shell.grid for shell in group),
                       "fallback": sum(1 for shell in group if shell.box == -1)}
            if retype is not None:
                index, new_type = retype
                retypes[(slot, index)] = new_type
                finding["fix"] = "plate %d.%d is typed %s but sits on the %s side: retype it %s" % (
                    slot, index, plate, face, new_type)
            elif growable:
                index = grow_indices.pop()
                grows.setdefault((slot, index), []).extend(shell.grow[1] for shell in group)
                finding["fix"] = "grow plate %d.%d (%s), up to %.0f cm" % (
                    slot, index, vehicle.plates.get((slot, index), {}).get("type", "?"),
                    max(shell.grow[2] for shell in group))
            else:
                references = collections.Counter(shell.reference for shell in group if shell.reference >= 0)
                reference_plate = vehicle.plates.get((slot, references.most_common(1)[0][0])) if references else None
                plate_type, armour, needs_check = new_plate_type(face, slot, reference_plate)
                location, rotation, box_min, box_max = fit_slab([shell.mesh_point for shell in group], face)
                adds.append((slot, plate_type, armour, needs_check, location, rotation, box_min, box_max, len(group)))
                finding["fix"] = "add %s %.0f on slot %d%s" % (plate_type, armour, slot,
                                                              " (CHECK: no plate of this facing to copy)" if needs_check else "")
            findings.append(finding)
    lines = []
    for (slot, index), new_type in sorted(retypes.items()):
        lines.append("# side plate typed for the other side")
        lines.append("%s plate %d %d type %s" % (vehicle.name, slot, index, new_type))
    for (slot, index), points in sorted(grows.items()):
        plate = vehicle.plates.get((slot, index))
        if plate is None:
            continue
        box_min = [min([plate["min"][axis]] + [point[axis] - GROW_MARGIN for point in points]) for axis in range(3)]
        box_max = [max([plate["max"][axis]] + [point[axis] + GROW_MARGIN for point in points]) for axis in range(3)]
        lines.append("# grow %s %.0f to cover %d hits" % (plate["type"], plate["armour"], len(points)))
        lines.append("%s plate %d %d boxmin %s" % (vehicle.name, slot, index, format_triplet(box_min)))
        lines.append("%s plate %d %d boxmax %s" % (vehicle.name, slot, index, format_triplet(box_max)))
    next_index = collections.Counter(slot for slot, _ in vehicle.plates)
    for slot, plate_type, armour, needs_check, location, rotation, box_min, box_max, count in adds:
        index = next_index[slot]
        next_index[slot] += 1
        lines.append("# add a slab for %d hits%s" % (count, " -- CHECK type and armour" if needs_check else ""))
        lines.append("%s plate %d add %s %s" % (vehicle.name, slot, plate_type,
                                                ("%.0f" % armour) if armour > 0 else "30"))
        lines.append("%s plate %d %d loc %s" % (vehicle.name, slot, index, format_triplet(location)))
        lines.append("%s plate %d %d rot %s" % (vehicle.name, slot, index, format_triplet(rotation)))
        lines.append("%s plate %d %d boxmin %s" % (vehicle.name, slot, index, format_triplet(box_min)))
        lines.append("%s plate %d %d boxmax %s" % (vehicle.name, slot, index, format_triplet(box_max)))
    return findings, lines


def row(vehicle):
    by_grid = collections.Counter(shell.grid for shell in vehicle.wrong)
    return "| %s | %d | %d | %d | %d | %d | %d | %d |" % (
        vehicle.name, vehicle.score, by_grid["front"], by_grid["hull"], by_grid["turret"], vehicle.ghosts,
        vehicle.probe_wrong, vehicle.fallbacks)


def write_report(vehicles, failures, log_path, report_path, whatif_path):
    base = [vehicle for name, vehicle in vehicles.items() if "@" not in name]
    whatif = {name.split("@")[0]: vehicle for name, vehicle in vehicles.items() if name.endswith("@whatif")}
    audited = [vehicle for vehicle in base if vehicle.has_armour and vehicle.shells]
    flagged = sorted((vehicle for vehicle in audited if vehicle.score > 0), key=lambda vehicle: -vehicle.score)
    out = ["# Armour audit report", "", "Log: `%s`" % log_path, "",
           "%d vehicles audited, %d with wrong faces, ghosts or wrong probes. %d without an armour component. "
           "%d failed to load." % (len(audited), len(flagged), sum(1 for vehicle in base if not vehicle.has_armour),
                                   len(failures)), "",
           "Columns: wrong-face shells on the hull front grid, at the hull aim points (all around) and on turret "
           "grids; ghosts (aim-point shells that fly through); wrong probes (older side/front/rear pattern); "
           "fallback hits (outside every box, resolved by nearest box centre).", ""]
    if whatif:
        out += ["## What-if comparison", "",
                "A vehicle is marked REGRESSED when its wrong faces or wrong probes go up; check those before applying. More "
                "noted probes means more side hits near a corner now read front (usually fine).", "",
                "| Vehicle | wrong faces | ghosts | wrong probes | noted probes | fallback hits | verdict |",
                "|---|---|---|---|---|---|---|"]
        for name, after in whatif.items():
            before = vehicles.get(name)
            if before is None:
                continue
            regressed = len(after.wrong) > len(before.wrong) or after.probe_wrong > before.probe_wrong
            verdict = "REGRESSED" if regressed else "better" if len(after.wrong) < len(before.wrong) else "same"
            out.append("| %s | %d -> %d | %d -> %d | %d -> %d | %d -> %d | %d -> %d | %s |" % (
                name, len(before.wrong), len(after.wrong), before.ghosts, after.ghosts, before.probe_wrong,
                after.probe_wrong, before.probe_noted, after.probe_noted, before.fallbacks, after.fallbacks, verdict))
        out.append("")
    out += ["## Ranking", "", "| Vehicle | score | front grid | hull aims | turret grid | ghosts | wrong probes | fallback |",
            "|---|---|---|---|---|---|---|---|"]
    out += [row(vehicle) for vehicle in flagged]
    ghosted = [vehicle for vehicle in flagged if vehicle.ghosts]
    if ghosted:
        out += ["", "## Ghost shells", "",
                "Shells aimed at the vehicle's own aim points that fly through it: the collision the shell traces "
                "(simple collision, or the complex mesh for complex-as-simple meshes) has a hole there, or the aim "
                "point sits outside the hull. Fix the collision or move the aim points (`GetAimOffsetPoints`); "
                "boxes cannot help.", "",
                "| Vehicle | ghosts per aim point (of 36) | registered meshes |", "|---|---|---|"]
        for vehicle in sorted(ghosted, key=lambda vehicle: -vehicle.ghosts):
            per_aim = collections.Counter(int(shell.label.split("aim=")[1].split()[0]) for shell in vehicle.shells
                                          if shell.verdict == "GHOST")
            out.append("| %s | %s | %s |" % (
                vehicle.name, ", ".join("%s: %d" % (vehicle.aim_points[index] if index < len(vehicle.aim_points)
                                                    else index, count) for index, count in sorted(per_aim.items())),
                ", ".join("%s (%s)" % mesh for mesh in vehicle.armour_meshes)))
    out += ["", "## Clusters and suggested fixes", ""]
    draft = ["# Draft what-if from %s. Every line is a guess: run it, compare, then edit the Blueprint." % log_path]
    for vehicle in flagged:
        findings, lines = suggest(vehicle)
        if not findings:
            continue
        out.append("### %s" % vehicle.name)
        out.append("")
        for finding in findings:
            region_min, region_max = finding["region"]
            out.append("- %d %s hits on slot %d read `%s` (actor X %.0f..%.0f, Y %.0f..%.0f, Z %.0f..%.0f; %s%s): %s" % (
                finding["count"], finding["face"], finding["slot"], finding["plate"], region_min[0], region_max[0],
                region_min[1], region_max[1], region_min[2], region_max[2],
                ", ".join("%s %d" % item for item in finding["grids"].items()),
                ", %d fallback" % finding["fallback"] if finding["fallback"] else "", finding["fix"]))
        out.append("")
        draft.append("")
        draft.append("# %s" % vehicle.name)
        draft += lines
    no_armour = [vehicle.name for vehicle in base if not vehicle.has_armour]
    if no_armour:
        out += ["## No armour component", ""] + ["- %s" % name for name in no_armour] + [""]
    if failures:
        out += ["## Failed", ""] + ["- %s" % failure for failure in failures] + [""]
    with open(report_path, "w", encoding="utf-8") as handle:
        handle.write("\n".join(out) + "\n")
    if whatif_path:
        with open(whatif_path, "w", encoding="utf-8") as handle:
            handle.write("\n".join(draft) + "\n")
    return flagged


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 2
    vehicles, failures = read_log(argv[0])
    flagged = write_report(vehicles, failures, argv[0], argv[1], argv[2] if len(argv) > 2 else None)
    print("vehicles=%d flagged=%d report=%s" % (len(vehicles), len(flagged), argv[1]))
    return 0


sys.exit(main(sys.argv[1:]))
