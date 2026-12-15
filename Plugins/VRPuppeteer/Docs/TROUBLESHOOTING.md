# Troubleshooting

## My character

| Problem | Try |
|---|---|
| A slider does nothing | Press **Check**. If it's clean, open the rig and move the control by hand. If the mesh stays still there too, it isn't skinned to that bone |
| "No head bone" | Rename the bone to `head`, or use your own Control Rig |
| The mouth swings sideways or inward | `DA_<Name>` > Controls > Jaw: change **Value Kind** or the sign of **Rig Max** |
| Eyes or head face the wrong way | The character should face +Y in its own space. If it can't, change **Forward Yaw** on the Puppet component |
| "Already exists" | The name is taken. Pick another, or delete the old `CR_` or `DA_` asset |
| It glides instead of stepping | Expected without a walk module: [Walking feet](CHARACTERS.md#walking-feet-advanced) |
| No squash when it lands | Turn on **Support Compute Skin Cache** in Project Settings > Rendering |

## Controllers

| Problem | Try |
|---|---|
| Nothing in monitor mode | Start with `Launch_MonitorMode.bat`, with SteamVR already running. Press Play, not VR Preview |
| Hands move but buttons don't | **Character setup > Set up project** if it's showing, then restart the editor |
| Hands are somewhere odd | Press both sticks together, or R |
| The sticks move the camera, not the puppet | You're in camera mode. Press C |
| The face controls work the wrong puppet | Grab the one you want |
| Finger curl stays at zero | SteamVR isn't passing on finger tracking. Nothing important uses it |

When Play stops, `Saved/Logs` gets a **Puppet input summary** with a **Never changed** line: the controls that never sent anything.

## The editor

- **An `IsInGameThread()` message** in the log about a second after monitor mode starts comes from Unreal's own Live Link XR. It's harmless.
- **"Missing or built with a different engine version"** means the downloads don't match your Unreal. They are for 5.9 only.

Still stuck? [Open an issue](https://github.com/codyrchildress/VRPuppeteer/issues) and attach the log from `Saved/Logs`.
