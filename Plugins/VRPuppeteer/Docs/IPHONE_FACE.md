# iPhone face

Epic's free **Live Link Face** app sends your face to the puppet: jaw, blinks, brows, smile, eyes and head turn. The puppet moves whichever of these it has.

## Connect

1. Put the PC and the iPhone on the same network.
2. Open **Tools > VR Puppeteer > Face capture (iPhone)**. It shows this PC's address.
3. In Live Link Face, choose **Live Link (ARKit)**. In its Live Link settings, add a target with that address and port **11111**.
4. If Windows asks whether Unreal may use the network, allow it on private networks.
5. The panel says **tracking** once your face arrives.
6. Relax your face, look at the phone and press **Calibrate neutral**.

It works during Play, and in the viewport if the level has a **Puppet Editor Input Host**.

## Use it

- In any ordinary profile, the phone takes over the face of the puppet you grabbed last. Cover the camera and the controllers take it back after half a second.
- With two puppets, use **Locked Duo + Face** or **Pass the Face** ([controls](CONTROLS.md#locked-duo--face)).
- **Mirror** makes the puppet a reflection of you.

## Test without a phone

This sends a made-up face that talks, winks, smiles and turns its head. It needs Python 3.

```powershell
python Plugins/VRPuppeteer/Scripts/fake_live_link_face.py
```

If that works and your phone doesn't, the problem is the network: check the address, the port and the firewall.

If the Live Link window already has an Apple ARKit source, or Live Link Hub is running, it holds port 11111. The plugin then reads the face from Live Link instead.
