# Reference

![How it works](images/how-it-works.png)

| Piece | Asset or class |
|---|---|
| Profile | `PuppetProfile`, in `/VRPuppeteer/Profiles` |
| Puppet definition | `PuppetDefinition`, one `DA_<Name>` per character |
| The character in a level | `PuppetActor`: mesh, Control Rig and Puppet component |
| VR player | `PuppeteerPawn`, spawned by `PuppetGameMode` |
| Controllers in the viewport, without Play | `PuppetEditorInputHost` |

## Contracts

| Contract | Range | Moves |
|---|---|---|
| `Jaw` | 0 to 1 | Opens the mouth |
| `Reverse_Jaw` | 0 to 1 | Flaps the head up, like a sock puppet |
| `Blink_L`, `Blink_R` | 0 to 1 | Closes an eye |
| `Brow_L`, `Brow_R` | -1 to 1 | The whole brow |
| `Brow_Inner_L/R`, `Brow_Outer_L/R` | -1 to 1 | One end of the brow |
| `Mouth_Smile` | -1 to 1 | Frown to smile |
| `Mouth_Corner_L`, `Mouth_Corner_R` | -1 to 1 | One mouth corner |
| `Custom_Squint_L`, `Custom_Squint_R` | 0 to 1 | Squint. Any name of your own works like this |
| `Head` | transform | Turns the head |
| `Eye_Target` | transform | The point the eyes look at |
| `Arm_L_IK`, `Arm_R_IK` | transform | A hand |
| `Airborne` | 0 to 1 | 0 walking, 1 feet off the ground. For the walk module |

Profiles can also drive these, which need no binding: `Eye_Look_X`, `Eye_Look_Y` (-1 to 1, the edges of the look range), `Head_Yaw`, `Head_Pitch`, `Head_Roll` (degrees, added to `Head`) and `Squash` (1 is normal).

## Channels

Controller channels start with `L.` or `R.`:

`Trigger`, `Trigger.Click`, `Trigger.Touch`, `Grip`, `GripForce`, `Thumbstick.X`, `Thumbstick.Y`, `Thumbstick.Click`, `Thumbstick.Touch`, `Trackpad.X`, `Trackpad.Y`, `Trackpad.Touch`, `TrackpadForce`, `A`, `A.Touch`, `B`, `B.Touch`, `Pose`, and `Curl.Thumb`, `Curl.Index`, `Curl.Middle`, `Curl.Ring`, `Curl.Pinky`.

Others: `Hands.Distance`, `Face.Tracked`, `Face.HeadYaw`, `Face.HeadPitch`, `Face.HeadRoll` and all 52 ARKit values, such as `Face.JawOpen` and `Face.MouthSmileLeft`.

The panel's **Channels (live)** section shows what is arriving.

## Rig nodes

For your own Control Rig graphs:

| Node | Does |
|---|---|
| Puppet Aim At | Turns an eye toward a target, from its rest pose |
| Puppet Close Lid | Swings eyelid bones closed by an amount |
| Puppet Drive Shapes | Drives blendshapes from one value, with one set for positive and one for negative |
| Puppet Reach | Upper arm, forearm and hand reach for a target |

## Modules

| Module | Contents |
|---|---|
| `VRPuppeteerRuntime` | Input, profiles, grabbing, the puppet component, takes, rig nodes |
| `VRPuppeteerLiveLink` | Monitor-mode tracking and the iPhone receiver |
| `VRPuppeteerEditor` | The panel, character setup, profile checks, baking |

## Automated tests

Close the editor, then:

```powershell
& "C:\Program Files\Epic Games\UE_5.9\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "C:\Path\To\VRPuppeteer.uproject" -ExecCmds="Automation RunTests VRPuppeteer; Quit" -unattended -nullrhi -nohmd
```
