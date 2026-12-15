# Set up your own character

You need a skeletal mesh in your project. The plugin builds the rest: a simple Control Rig if you don't have one, the bindings, the grab points and the actor in your level. No VR hardware is needed for any of this.

## 1. Check what your character has

![What a character needs](images/what-a-character-needs.png)

Only the head bone is required for a starter rig. Whatever else is missing just doesn't move, and the tool tells you so.

Bones are found by name. Names in the style of the Unreal mannequin, Mixamo, VRoid, Character Creator and Blender (`hand.L`) are understood. The character should face +Y in its own space, which is how Unreal characters normally import.

> Not skinned yet? A mesh that isn't weighted to its bones can be carried and dropped, but its face and arms won't move.

## 2. Make the puppet

Open a level, then **Tools > VR Puppeteer > Character setup**.

![Steps 1 and 2](images/setup-steps-1-2.png)

1. Type a **Name** and pick the **Skeletal mesh**.
2. Choose the rig:
   - **No Control Rig:** press **No rig yet? Make a starter rig**. It is saved as `CR_<Name>` and filled in for you.
   - **You have one:** pick it under **Control Rig**. Modular rigs work too.
3. Press **Create puppet**. It saves `DA_<Name>`, the puppet definition, and puts the puppet in the level in front of the camera.

The list shows what was found. **Note** means a feature this character doesn't have. **Warning** and **Problem** need a look.

## 3. Try it

![Steps 3 and 4](images/setup-steps-3-4.png)

With the puppet selected, drag the sliders. Each one works one part of the face. **Reset** puts everything back.

Then save the level and press Play. Your character answers to the same controls as MushroomBoy.

## 4. Adjust it

Double-click `DA_<Name>` in the Content Browser.

| To change | Edit |
|---|---|
| Mouth opens too little or too much | **Controls > Jaw > Rig Max** (degrees; the sign is the direction) |
| Mouth opens the wrong way | Flip the sign of **Rig Max**, or pick another rotation under **Value Kind** |
| How far the eyes turn | **Eye Look Range**: left/right, up, down, in degrees |
| Hard to grab | **Grab Points > Radius**, in cm, or a different **Bone** |
| Which rig control a part uses | **Controls > Rig Control** |

After a change, press **Check**. MushroomBoy was set up with these same steps, then adjusted: a bigger grab area at `spine_03`, a jaw that opens 25° and a smaller look range.

## Using your own Control Rig

**Guess bindings** matches controls by name: `Jaw`, `Head`, `Eye Aim`, `Blink L`, `Brow L`, `Brow Inner L`, `Brow Outer L`, `Smile`, `Arm L IK` and the same with `R`. It replaces the definition's bindings and grab points, so press it before adjusting by hand.

If a control has another name:

1. Press **Copy control names** and paste the list somewhere.
2. In `DA_<Name>`, add an entry under **Controls**. **Contract Name** is the plugin's name for the part, such as `Jaw` ([full list](REFERENCE.md#contracts)). **Rig Control** is the name from your list, exactly, including any module prefix: `Face/jaw`.
3. Set **Value Kind** to match the control: **Float** for a number, **Transform** for something you place in space (head, eye aim, arm IK), or one of the rotations for a jaw that turns.
4. Set the range. **Contract Min/Max** is what comes in and **Rig Min/Max** is what the control gets. Jaw is 0 to 1 coming in, perhaps 0 to 22 degrees going out.
5. If an arm has an IK/FK switch, put it in **Enable Bool While Driven**.
6. Press **Check**.

Give each part its own control. If two contracts write to the same number control, the last one wins.

## Growing a starter rig

`CR_<Name>` is an ordinary Control Rig. Open it, add controls, then bind them as above. The plugin adds four nodes for puppet rigs, described in the [reference](REFERENCE.md#rig-nodes).

Blendshapes don't have to be there from the start. If you add some to the mesh later, delete `CR_<Name>` and make the starter rig again, or add a **Puppet Drive Shapes** node yourself.

When a puppet's mesh has blendshapes that Unreal hasn't marked as morph curves, the plugin marks them. Save the mesh if the editor asks.

## Walking feet (advanced)

A starter rig doesn't walk. Its character glides with its feet under it, as MushroomBoy does. Stepping feet need a **Modular Control Rig** with leg modules:

1. Build a Modular Control Rig from Unreal's own modules. The leg modules must be called `Leg L` and `Leg R`, the root module `root`, and the mesh needs `root`, `foot_l` and `foot_r` bones. The walk looks for the controls `root/Global`, `Leg L/IK` and `Leg R/IK`.
2. Show plugin content in the Content Browser, then add `/VRPuppeteer/Rigs/CRM_PuppetLocomotion` as the **first** module, so the legs solve after it. Connect it to the `root` bone.
3. Create the puppet with that rig, or press **Guess bindings**. The `Airborne` contract should appear.

Select the module in the rig to change its stride, step height and speed. If the mesh has a physics asset with thighs, the legs also hang loose when you lift the puppet.

## From Python

```python
import unreal
import puppet_starter_rig
puppet_starter_rig.make("/Game/Robin/SKM_Robin", "/Game/Puppets/CR_Robin")
setup = unreal.PuppetCharacterSetupLibrary
actor, results = setup.create_puppet("Robin", unreal.load_asset("/Game/Robin/SKM_Robin"),
    unreal.load_asset("/Game/Puppets/CR_Robin"), "/Game/Puppets", unreal.Vector(0, 0, 0))
for r in results:
    print(r.severity, r.text)
```
