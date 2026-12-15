# VR Puppeteer

Puppeteer Unreal characters live with VR controllers. Pick one up, squeeze the trigger to make it talk, drive its face with your iPhone, and record it all to Sequencer.

![Two puppets talking](Plugins/VRPuppeteer/Docs/images/talking.gif)

## Download

Get these from [**Releases**](https://github.com/codyrchildress/VRPuppeteer/releases/latest). Both are for Unreal Engine 5.9 on Windows and already compiled.

| | |
|---|---|
| **VRPuppeteer-Sample** | The whole project with two MushroomBoy puppets on a stage. Unzip and open. **Start here** |
| **VRPuppeteer-Plugin** | The plugin alone. Unzip into your project's `Plugins` folder |

To use the controllers you need SteamVR and Valve Index controllers. Everything on the setup side works without them.

## Guides

1. [Getting started](Plugins/VRPuppeteer/Docs/GETTING_STARTED.md): install and pick up your first puppet
2. [Set up your own character](Plugins/VRPuppeteer/Docs/CHARACTERS.md): from a skeletal mesh to a working puppet
3. [Controls and profiles](Plugins/VRPuppeteer/Docs/CONTROLS.md)
4. [iPhone face](Plugins/VRPuppeteer/Docs/IPHONE_FACE.md)
5. [Recording](Plugins/VRPuppeteer/Docs/RECORDING.md)
6. [Reference](Plugins/VRPuppeteer/Docs/REFERENCE.md) and [troubleshooting](Plugins/VRPuppeteer/Docs/TROUBLESHOOTING.md)

## Your character in four steps

![Steps 1 and 2](Plugins/VRPuppeteer/Docs/images/setup-steps-1-2.png)
![Steps 3 and 4](Plugins/VRPuppeteer/Docs/images/setup-steps-3-4.png)

## How it works

![How it works](Plugins/VRPuppeteer/Docs/images/how-it-works.png)

Controls drive named parts such as `Jaw`, and each character says which of its rig controls answers to that name. So every profile works on every character.

## State of the project

This is an early version (0.1).

- Most testing with real controllers was in monitor mode, on one Valve Index setup. VR Preview has had less.
- The lock-on profiles (Locked Duo + Face, Pass the Face, Solo) pass their automated tests but haven't been tried on real hardware yet.
- MushroomBoy can talk, look around, blink, turn his head and move his arms. He has no brows, smile or walking feet.
- Finger tracking isn't working yet.

## Licence

No licence has been chosen yet, so all rights are reserved for now. You're welcome to look and try it out. Please ask before reusing the code or MushroomBoy in something of your own.
