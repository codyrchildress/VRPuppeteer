# Controls and profiles

A **profile** decides what each control does. Switch profiles any time from the wrist menu or the **Tools > VR Puppeteer** panel.

## Everywhere

| Control | Does |
|---|---|
| Grip | Grab what your hand touches, or what its laser points at. Let go to release |
| Left stick pressed straight down, held 0.4 s | Wrist menu |
| Both sticks pressed together | Bring your hands back in front of the camera |

**Wrist menu:** it appears above your left hand. In VR, point the right laser at an item. In monitor mode, move your right hand over it until it turns yellow. Pull the right trigger to choose. It has the profiles, Record, Reset face, Recenter and Camera mode.

The puppet you grabbed last is the one the face controls work. Before your first grab they work every puppet.

## Flying the camera (monitor mode)

| Control | Does |
|---|---|
| W A S D, Q / E | Move, down / up |
| Right mouse button + mouse | Look around |
| Shift, mouse wheel | Faster, change speed |
| R | Bring your hands back in front of the camera |
| C | Camera mode: left stick flies, right stick turns and rises, grip on empty space drags the world. Press C again to leave |

## Profiles

### Hand Puppet

![Hand Puppet controls](images/controls-hand-puppet.png)

One puppet. This is the one you start in.

**Face Detail** takes over while you hold left B:

| Control | Does |
|---|---|
| Right stick up / down | Inner brows. They stay where you leave them |
| Right stick left / right | Outer brows. They stay too |
| Right trackpad | Smile up / down, mouth corners left / right. Stays when you lift your thumb |
| Left trigger | Squint |
| Right A | Blink |
| Right stick click | Ease the face back to neutral |

### Two Puppets Dialogue

One puppet per hand, and both hands work the same way: trigger talks, stick looks around, A blinks, trackpad smiles or frowns, and a harder grip squashes.

### Body Pose

Grab a puppet in another profile first, then switch. Both hands move its arms. The right trigger talks, the left trigger closes the eyes, the right stick looks around and the left stick walks it. There's no grabbing here.

### Locked Duo + Face

One puppet per hand, with the [iPhone](IPHONE_FACE.md) for the face.

| Control, each hand | Does |
|---|---|
| Grip, then squeeze hard | Lock on: open your hand and the puppet still follows. Squeeze hard again to unlock |
| Grip while locked | Move your hand without the puppet, to get comfortable |
| B | Give this puppet your iPhone face, or take it back. It keeps its last expression |
| Stick click | Ease a kept expression back to neutral |
| Trigger, A, stick, trackpad | Talk, blink, look, smile, when the phone doesn't have this face |

A puppet that isn't talking looks at the one that is.

### Pass the Face

As Locked Duo + Face, but one press of B moves your face from one puppet to the other.

### Solo: Body + Face

One puppet. Lock on with the right hand and your iPhone face follows. The left hand can lock on to an arm or the head. The right trigger flaps the head back on top of your real jaw, on rigs that have a `Reverse_Jaw` control.

## Make your own profile

![The panel](images/panel.png)

1. Open **Tools > VR Puppeteer**. Pick a profile on the right and press **Duplicate**.
2. **Add mapping** adds ready-made ones, such as a jaw, blinks or brows. Or add one by hand.
3. Changes apply straight away, even during Play. Press **Save profile** to keep them.

The important fields of a mapping:

| Field | Meaning |
|---|---|
| Source A | The control to read, such as `R.Trigger` ([all channels](REFERENCE.md#channels)) |
| Target Control | The part to move, such as `Jaw` ([all contracts](REFERENCE.md#contracts)) |
| Target Puppet | The last one grabbed, the one in the left or right hand, or the one with the live face |
| Input Min/Max, Output Min/Max | Set Output Max to 0.5 and the jaw opens half as far |
| Hold Pose | Keep the value when you let go |

**Checks** lists mistakes. "No puppet definition binds a contract" only means that nobody in this level has that part. MushroomBoy has no brows, for example.

Profiles also set what happens on release (drop, hover or snap to the ground), the eyes, automatic blinking and the squash.
