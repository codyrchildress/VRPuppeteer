# Getting started

There are two downloads on the [Releases page](https://github.com/codyrchildress/VRPuppeteer/releases):

- **VRPuppeteer-Sample**: a ready-to-open project with two MushroomBoy puppets on a small stage. Start here.
- **VRPuppeteer-Plugin**: just the plugin, for a project of your own.

Both are already compiled for Unreal Engine 5.9 on Windows, so you don't need Visual Studio.

## Try the sample

1. Unzip it and double-click `VRPuppeteer.uproject`. The first start compiles shaders and takes a while.
2. The stage opens with two MushroomBoys on it.

**No headset nearby?** Open **Tools > VR Puppeteer**, click a MushroomBoy in the level and drag the sliders under **Character setup**. He talks and blinks in the viewport.

**With a headset**, choose one of these two ways. Start SteamVR and turn on both controllers first.

| | In VR | Monitor mode |
|---|---|---|
| You look at | the headset | your screen, with the controllers in your hands |
| Start it | Open the project, then **Play > VR Preview** | Close the editor, double-click `Launch_MonitorMode.bat`, then press **Play** (not VR Preview) |
| Good for | being on stage with the puppets | desk work and recording |

SteamVR must be the active OpenXR runtime (SteamVR > Settings > OpenXR).

## Your first performance

![Controls](images/controls-hand-puppet.png)

1. In monitor mode, hold both controllers side by side toward the screen and press **both sticks** together. Your hands appear in front of the camera.
2. Point the right hand's laser at a MushroomBoy, or reach into him, and close the **right grip**. Move him around.
3. Squeeze the **right trigger** to make him talk, and push the **right stick** to make him look around.
4. Let go of the grip. He drops and squashes as he lands.
5. Press the **left stick straight down and hold it** for the menu. Choose **Two Puppets Dialogue** and grab one puppet in each hand.

[Controls and profiles](CONTROLS.md) lists the rest, including how to fly the camera.

## Add the plugin to your own project

1. Close your project. Unzip the download so you have `YourProject/Plugins/VRPuppeteer/VRPuppeteer.uplugin`.
2. Open the project. If **VR Puppeteer** isn't already on in **Edit > Plugins**, turn it on and restart.
3. Open **Tools > VR Puppeteer**. If **Character setup** shows a **Set up project** button, press it and restart the editor. It adds the controller bindings to your project's Enhanced Input settings.
4. In **Project Settings > Rendering**, turn on **Support Compute Skin Cache**. The landing squash needs it.
5. In the level's **World Settings**, set **GameMode Override** to **PuppetGameMode**.
6. Put a **Puppet Editor Input Host** actor in the level if you want the controllers to work in the viewport without pressing Play.
7. [Set up a character](CHARACTERS.md).

For monitor mode, start the editor with `-xrtrackingonly`:

```powershell
& "C:\Program Files\Epic Games\UE_5.9\Engine\Binaries\Win64\UnrealEditor.exe" "C:\Path\To\YourProject.uproject" -xrtrackingonly
```

## Build from source

Cloning the repository gives you source without binaries. With Visual Studio and its C++ game tools installed, open `VRPuppeteer.uproject` and accept the offer to rebuild.

You also need Visual Studio if you want to package a standalone game with the plugin in it. The downloads hold editor binaries only.
