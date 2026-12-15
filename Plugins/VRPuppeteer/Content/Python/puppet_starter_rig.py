"""
VR Puppeteer: build a starter Control Rig for a character that has none.

The panel's "Make a starter rig" button runs this. From the Python console:

    import puppet_starter_rig
    puppet_starter_rig.make("/Game/MyCharacter/SKM_MyCharacter", "/Game/Puppets/CR_MyCharacter")

The rig sits on the mesh's own bones and has whichever of these the mesh can do:

    Head             the head bone's rotation
    Jaw              the jaw bone; without one, a "mouth open" blendshape
    Eye Aim          a point both eyes look at, ahead of the face
    Blink L / R      blink blendshapes, else the eyelid bones (how far they turn is measured from the skin)
    Brow ..., Smile  blendshapes (ARKit, VRoid and common names)
    Arm L / R IK     the hand; the elbow follows

It is an ordinary Control Rig: open it and add to it. make() replaces nothing: it stops if the asset already exists, unless
you pass rebuild=True, which rebuilds the controls and the graph in place.
"""

import re

import unreal

PREFIX = "[starter rig] "
EYE_AIM_AHEAD = 1.0        # the eye target's distance ahead of the eyes, as a share of the character's height
LID_OVERLAP_DEGREES = 2.0  # past the measured lid-to-lid turn, so a full blink leaves no gap
UPPER_LID_SHARE = 0.66     # the upper lid comes down this much of the turn,
LOWER_LID_SHARE = 0.46     # and the lower lid rises this much (they overlap a little)
LID_BASE_SHARE = 0.3       # a lid's crease ("base") bones turn this much of its turn

# Blendshape names, compared without case, spaces and punctuation. {s} is the side: l / left, r / right.
SHAPES = {
    "Jaw": (["jawopen", "mouthopen", "mouthaa", "fclmtha", "vrcvaa", "aa"], []),
    "Blink {S}": (["eyeblink{s}", "blink{s}", "eyeclose{s}", "fcleyeclose{s}", "eyesclosed{s}"], []),
    "Brow {S}": (["browouterup{s}", "browup{s}", "browraise{s}", "browraiseouter{s}"], ["browdown{s}", "browdrop{s}", "browlower{s}"]),
    "Brow Outer {S}": (["browouterup{s}", "browraiseouter{s}"], ["browdown{s}", "browdrop{s}", "browlower{s}"]),
    "Brow Inner {S}": (["browinnerup{s}", "browraiseinner{s}"], []),
    "Smile": (["mouthsmileleft", "mouthsmileright", "mouthsmilel", "mouthsmiler", "mouthsmile", "smile", "fclmthfun"],
              ["mouthfrownleft", "mouthfrownright", "mouthfrownl", "mouthfrownr", "mouthfrown", "frown", "fclmthsorrow"]),
}


def _log(text):
    unreal.log(PREFIX + text)


def _note(text):
    unreal.log(PREFIX + "note: " + text)


def _plain(name):
    return re.sub(r"[^a-z0-9]", "", str(name).lower())


def _words(name):
    spaced = re.sub(r"([a-z])([A-Z])", r"\1 \2", str(name))
    return [w for w in re.split(r"[^A-Za-z0-9]+", spaced.lower().replace("_", " ")) if w]


def _key(kind, name):
    return f'(Type={kind},Name="{name}")'


def _bone_key(name):
    return unreal.RigElementKey(type=unreal.RigElementType.BONE, name=name)


class _Builder:
    """One rig under construction: its hierarchy, its Forward Solve graph and the execution chain through it."""

    def __init__(self, rig, mesh):
        self.rig, self.mesh = rig, mesh
        self.h, self.hc = rig.get_hierarchy(), rig.get_hierarchy_controller()
        self.graph = rig.get_controller_by_name("RigVMModel")
        self.controls = []
        self.row = 0

    # --- hierarchy

    def reset(self):
        for k in list(self.h.get_all_keys()):
            if "CONTROL" in str(k.type) or "CURVE" in str(k.type):
                self.hc.remove_element(k)
        self.rig.set_preview_mesh(self.mesh)
        self.hc.import_bones_from_asset(self.mesh.get_path_name(), "None", True, True, False, False)
        self.bones = [str(k.name) for k in self.h.get_all_keys() if "BONE" in str(k.type)]
        if not self.bones:
            raise RuntimeError("the mesh's bones could not be read")
        graph = self.graph.get_graph()
        for n in list(graph.get_nodes()):
            if "Forward" not in n.get_node_title() and n.get_name() != "BeginExecution":
                self.graph.remove_node(n)
        begin = next((n for n in graph.get_nodes() if "Forward" in n.get_node_title() or n.get_name() == "BeginExecution"), None)
        begin = begin or self.graph.add_unit_node_from_struct_path("/Script/ControlRig.RigUnit_BeginExecution", "Execute", unreal.Vector2D(0, 0), "BeginExecution")
        self.last = self._exec(begin)

    def rest(self, bone):
        return self.h.get_global_transform(_bone_key(bone), True)

    def parent(self, bone):
        return str(self.h.get_first_parent(_bone_key(bone)).name)

    def _add_control(self, name, parent, settings, value):
        key = self.hc.add_control(name, _bone_key(parent), settings, value, False, False)
        if not key or str(key.name) != name:
            raise RuntimeError(f"could not add the control '{name}'")
        self.controls.append(name)
        return key

    def transform_control(self, name, parent, at, size):
        s = unreal.RigControlSettings()
        s.control_type = unreal.RigControlType.EULER_TRANSFORM
        s.display_name = name
        s.shape_name = "Circle_Thin"
        s.shape_color = unreal.LinearColor(1.0, 0.75, 0.1, 1.0)
        key = self._add_control(name, parent, s, unreal.RigHierarchy.make_control_value_from_euler_transform(unreal.EulerTransform()))
        offset = at.make_relative(self.rest(parent))
        self.h.set_control_offset_transform(key, offset, True, True, False, False)
        self.h.set_control_offset_transform(key, offset, False, True, False, False)
        self.h.set_control_shape_transform(key, unreal.Transform(scale=unreal.Vector(size, size, size)), True, False)

    def float_control(self, name, parent, low, high):
        s = unreal.RigControlSettings()
        s.control_type = unreal.RigControlType.FLOAT
        s.display_name = name
        s.shape_visible = False
        s.minimum_value = unreal.RigHierarchy.make_control_value_from_float(low)
        s.maximum_value = unreal.RigHierarchy.make_control_value_from_float(high)
        self._add_control(name, parent, s, unreal.RigHierarchy.make_control_value_from_float(0.0))

    # --- graph

    @staticmethod
    def _exec(node):
        return next(p.get_pin_path() for p in node.get_pins() if p.get_name() in ("ExecutePin", "ExecuteContext"))

    def node(self, struct, name, pins, column=1, chain=True):
        n = self.graph.add_unit_node_from_struct_path(struct, "Execute", unreal.Vector2D(350 * column, 260 * self.row), name)
        if n is None:
            raise RuntimeError(f"could not add the node {name}")
        for pin, value in pins.items():
            if not self.graph.set_pin_default_value(f"{name}.{pin}", value, True):
                raise RuntimeError(f"could not set {name}.{pin}")
        if chain:
            self.link(self.last, self._exec(n))
            self.last = self._exec(n)
        return n

    def link(self, a, b):
        if not self.graph.add_link(a, b):
            raise RuntimeError(f"could not connect {a} to {b}")

    def read_transform(self, control):
        name = "Get" + control.replace(" ", "")
        self.node("/Script/ControlRig.RigUnit_GetTransform", name, {"Item": _key("Control", control), "Space": "GlobalSpace"}, 1, False)
        return name + ".Transform"

    def read_float(self, control):
        name = "Get" + control.replace(" ", "")
        self.node("/Script/ControlRig.RigUnit_GetControlFloat", name, {"Control": control}, 1, False)
        return name + ".FloatValue"


def _find_shapes(wanted, available, side=None):
    """The mesh's own blendshape names for the wanted plain ones, or the first spelling that exists for a side."""
    out = []
    for w in wanted:
        for s in ((side, {"l": "left", "r": "right"}[side]) if side else ("",)):
            name = available.get(w.replace("{s}", s))
            if name and name not in out:
                out.append(name)
                if side:
                    return out
    return out


def _lid_rows(b, side):
    """The eyelid bones on one side: {upper, upper base, lower, lower base}, by the words in their names."""
    rows = {"upper": [], "upper base": [], "lower": [], "lower base": []}
    sides = {"l": ("l", "left"), "r": ("r", "right")}[side]
    for bone in b.bones:
        words = _words(bone)
        if not any("lid" in w for w in words) or not any(s in words for s in sides):
            continue
        joined = "".join(words)
        row = "upper" if any(w in joined for w in ("upper", "top", "tp", "lidup")) else "lower" if any(w in joined for w in ("lower", "bottom", "bt", "lidlow", "liddown")) else None
        if row:
            rows[row + (" base" if "base" in words else "")].append(bone)
    return rows


def _lids(b, side, eye):
    """Blink with eyelid bones. Returns what was found, or None when there are no lids that can be measured."""
    rows = _lid_rows(b, side)
    if not rows["upper"] or not rows["lower"]:
        return None
    S = side.upper()
    middle = lambda names: sorted(names)[len(names) // 2]
    # The lids swing about the eye's centre: the bone they hang from when it sits at the eye, else the eye itself.
    pivot = b.parent(middle(rows["upper"]))
    near = 0.02 * max(b.height, 1.0)
    for candidate in (pivot, b.parent(pivot) if pivot in b.bones else "", eye):
        if candidate in b.bones and (b.rest(candidate).translation - b.rest(eye).translation).length() < near:
            pivot = candidate
            break
    report, axis, angle = unreal.PuppetRigSetupLibrary.measure_lid_closure(b.mesh, pivot, middle(rows["upper"]), middle(rows["lower"]))
    unreal.log(f"eyelids {S}: {report}")
    if angle <= 0.0:
        return None
    angle += LID_OVERLAP_DEGREES
    b.float_control(f"Blink {S}", b.head, 0.0, 1.0)
    value = b.read_float(f"Blink {S}")
    turns = {"upper": UPPER_LID_SHARE, "upper base": UPPER_LID_SHARE * LID_BASE_SHARE, "lower": -LOWER_LID_SHARE, "lower base": -LOWER_LID_SHARE * LID_BASE_SHARE}
    column = 2
    for row, share in turns.items():
        if rows[row]:
            name = f"Lid{S}_{row.replace(' ', '_')}"
            b.node("/Script/VRPuppeteerRuntime.RigUnit_PuppetCloseLid", name, {
                "Lids": "(" + ",".join(_key("Bone", n) for n in rows[row]) + ")", "Pivot": _key("Bone", pivot),
                "Axis": f"(X={axis.x:.6f},Y={axis.y:.6f},Z={axis.z:.6f})", "Angle": f"{angle * share:.3f}"}, column)
            b.link(value, f"{name}.Amount")
            column += 1
    b.row += 1
    return f"{sum(len(r) for r in rows.values())} eyelid bones, closing {angle:.0f} degrees (measured)"


def make(mesh_path, rig_path, rebuild=False):
    """Build a starter rig for mesh_path at rig_path (e.g. "/Game/Puppets/CR_MyCharacter"). Returns the saved asset."""
    mesh = unreal.load_asset(mesh_path)
    if not isinstance(mesh, unreal.SkeletalMesh):
        raise RuntimeError(f"{mesh_path} isn't a skeletal mesh")
    exists = unreal.EditorAssetLibrary.does_asset_exist(rig_path)
    if exists and not rebuild:
        raise RuntimeError(f"{rig_path} already exists")
    rig = unreal.load_asset(rig_path) if exists else unreal.ControlRigBlueprintFactory.create_new_control_rig_asset(rig_path)
    if rig is None:
        raise RuntimeError(f"could not create {rig_path}")

    find = lambda part: str(unreal.PuppetCharacterSetupLibrary.find_body_bone(mesh, part))
    b = _Builder(rig, mesh)
    b.reset()
    b.height = mesh.get_bounds().box_extent.z * 2.0
    size = b.height / 100.0  # control shapes scale with the character
    b.head = find("Head")
    if b.head == "None":
        raise RuntimeError("the mesh has no head bone (looked for head, Head, mixamorig_Head, ...)")
    neck = b.parent(b.head)
    available = {_plain(n): str(n) for n in mesh.get_all_morph_target_names()}
    used_shapes = []

    b.transform_control("Head", neck if neck in b.bones else b.head, b.rest(b.head), 18 * size / 10)
    head = b.read_transform("Head")
    b.node("/Script/ControlRig.RigUnit_SetRotation", "SetHead", {"Item": _key("Bone", b.head), "Space": "GlobalSpace"}, 2)
    b.link(head + ".Rotation", "SetHead.Value")
    b.row += 1
    _log(f"Head: turns '{b.head}'")

    # One Puppet Drive Shapes node clears every shape the rig uses; the controls then add to them.
    clear = None

    def drive(control, positive, negative, two_way):
        nonlocal clear
        if clear is None:
            clear = "ClearShapes"
            b.node("/Script/VRPuppeteerRuntime.RigUnit_PuppetDriveShapes", clear, {}, 3)
        for shape in positive + negative:
            if shape not in used_shapes:
                b.hc.add_curve(shape, 0.0, False, False)
                used_shapes.append(shape)
        b.float_control(control, b.head, -1.0 if two_way else 0.0, 1.0)
        value = b.read_float(control)
        names = lambda shapes: "(" + ",".join(f'"{s}"' for s in shapes) + ")"
        node = "Drive" + control.replace(" ", "")
        b.node("/Script/VRPuppeteerRuntime.RigUnit_PuppetDriveShapes", node, {"Positive": names(positive), "Negative": names(negative), "bAdd": "True"}, 2)
        b.link(value, node + ".Amount")
        b.row += 1
        _log(f"{control}: blendshape{'s' if len(positive + negative) > 1 else ''} {', '.join(positive + negative)}")

    jaw = find("Jaw")
    mouth = _find_shapes(SHAPES["Jaw"][0], available)[:1]
    if jaw != "None":
        b.transform_control("Jaw", b.parent(jaw), b.rest(jaw), 8 * size / 10)
        value = b.read_transform("Jaw")
        b.node("/Script/ControlRig.RigUnit_SetTransform", "SetJaw", {"Item": _key("Bone", jaw), "Space": "GlobalSpace"}, 2)
        b.link(value, "SetJaw.Value")
        b.row += 1
        _log(f"Jaw: moves '{jaw}'")
    elif mouth:
        drive("Jaw", mouth, [], False)
    else:
        _note("no jaw bone and no mouth-open blendshape, so the mouth can't open")

    eyes = {s: find(f"Eye_{s.upper()}") for s in "lr"}
    if "None" not in eyes.values():
        middle = (b.rest(eyes["l"]).translation + b.rest(eyes["r"]).translation) * 0.5
        # Unreal characters face +Y in their own space; if the left eye isn't on +X, use the eyes themselves to tell.
        across = b.rest(eyes["l"]).translation - b.rest(eyes["r"]).translation
        ahead = unreal.Vector(-across.y, across.x, 0.0)
        ahead.normalize()
        b.transform_control("Eye Aim", b.head, unreal.Transform(location=middle + ahead * (b.height * EYE_AIM_AHEAD)), 5 * size / 10)
        for i, s in enumerate("lr"):
            b.node("/Script/VRPuppeteerRuntime.RigUnit_PuppetAimAt", f"Aim{s.upper()}", {"Item": _key("Bone", eyes[s]), "Target": _key("Control", "Eye Aim")}, 2 + i)
        b.row += 1
        _log(f"Eye Aim: turns '{eyes['l']}' and '{eyes['r']}'")
    else:
        _note("no left and right eye bones, so the eyes can't look around")

    for s in "lr":
        S = s.upper()
        shapes = _find_shapes(SHAPES["Blink {S}"][0], available, s)
        if shapes:
            drive(f"Blink {S}", shapes, [], False)
            continue
        lids = _lids(b, s, eyes[s]) if eyes[s] != "None" else None
        if lids:
            _log(f"Blink {S}: {lids}")
        else:
            _note(f"no blink blendshape or measurable eyelid bones on the {'left' if s == 'l' else 'right'}, so that eye can't blink")

    inner_both = available.get("browinnerup")
    for s in "lr":
        S = s.upper()
        for control in ("Brow {S}", "Brow Outer {S}", "Brow Inner {S}"):
            up, down = (_find_shapes(names, available, s) for names in SHAPES[control])
            if control == "Brow Inner {S}" and not up and inner_both and s == "l":
                up = [inner_both]  # ARKit has one shape for both inner brows: the left control drives it
            if up or down:
                drive(control.replace("{S}", S), up, down, True)
    smile, frown = (_find_shapes(names, available) for names in SHAPES["Smile"])
    if smile or frown:
        drive("Smile", smile, frown, True)
    if not any(c.startswith("Brow") for c in b.controls):
        _note("no brow blendshapes, so the brows won't move")
    if "Smile" not in b.controls:
        _note("no smile blendshapes, so no smile or frown")
    if clear:
        b.graph.set_pin_default_value(f"{clear}.Positive", "(" + ",".join(f'"{s}"' for s in used_shapes) + ")", True)

    root = b.bones[0]
    forward = ahead if "None" not in eyes.values() else unreal.Vector(0.0, 1.0, 0.0)
    for s in "lr":
        S = s.upper()
        upper, lower, hand = (find(f"{part}_{S}") for part in ("UpperArm", "LowerArm", "Hand"))
        if "None" in (upper, lower, hand):
            _note(f"no {'left' if s == 'l' else 'right'} arm bones, so that arm can't be posed")
            continue
        b.transform_control(f"Arm {S} IK", root, b.rest(hand), 8 * size / 10)
        b.node("/Script/VRPuppeteerRuntime.RigUnit_PuppetReach", f"Reach{S}", {
            "Upper": _key("Bone", upper), "Lower": _key("Bone", lower), "End": _key("Bone", hand), "Target": _key("Control", f"Arm {S} IK"),
            "Bend": f"(X={-forward.x:.4f},Y={-forward.y:.4f},Z={-forward.z:.4f})"}, 2)
        b.row += 1
        _log(f"Arm {S} IK: reaches with '{upper}', '{lower}', '{hand}'")

    rig.recompile_vm()
    if not unreal.EditorAssetLibrary.save_loaded_asset(rig, only_if_is_dirty=False):
        raise RuntimeError(f"could not save {rig_path}")
    _log(f"saved {rig_path}: {len(b.controls)} controls")
    return rig
