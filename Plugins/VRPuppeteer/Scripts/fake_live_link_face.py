"""
VR Puppeteer: a stand-in for the iPhone: sends Live Link Face (ARKit) packets, exactly as the app does, so the face
pipeline can be checked without a phone, or a network problem told apart from a puppet problem.

Plain Python 3, no Unreal needed. Run it from a terminal (not the editor's Python console):
  python fake_live_link_face.py                      # 60 fps to 127.0.0.1:11111 for 30 s
  python fake_live_link_face.py --host 192.168.1.20 --seconds 0   # another PC, until Ctrl+C

The fake face loops through a 6-second performance:
  0-2 s  talk: the jaw opens and closes at 3 Hz;
  2-3 s  blink both eyes, then wink the left;
  3-4 s  smile, then frown; brows up, then down;
  4-6 s  look left / right / up, then turn the head left, nod down and tilt left (+20 deg each, as radians).
The head angles follow the app's signs, as checked on a phone: +yaw = the performer turns to their
left, +pitch = chin up, +roll = the top of the head toward their RIGHT (the plugin flips roll into Face.HeadRoll).
"""

import argparse
import math
import socket
import struct
import time

NAMES = [
    "EyeBlinkLeft", "EyeLookDownLeft", "EyeLookInLeft", "EyeLookOutLeft", "EyeLookUpLeft", "EyeSquintLeft", "EyeWideLeft",
    "EyeBlinkRight", "EyeLookDownRight", "EyeLookInRight", "EyeLookOutRight", "EyeLookUpRight", "EyeSquintRight", "EyeWideRight",
    "JawForward", "JawLeft", "JawRight", "JawOpen",
    "MouthClose", "MouthFunnel", "MouthPucker", "MouthLeft", "MouthRight", "MouthSmileLeft", "MouthSmileRight", "MouthFrownLeft",
    "MouthFrownRight", "MouthDimpleLeft", "MouthDimpleRight", "MouthStretchLeft", "MouthStretchRight", "MouthRollLower",
    "MouthRollUpper", "MouthShrugLower", "MouthShrugUpper", "MouthPressLeft", "MouthPressRight", "MouthLowerDownLeft",
    "MouthLowerDownRight", "MouthUpperUpLeft", "MouthUpperUpRight",
    "BrowDownLeft", "BrowDownRight", "BrowInnerUp", "BrowOuterUpLeft", "BrowOuterUpRight",
    "CheekPuff", "CheekSquintLeft", "CheekSquintRight", "NoseSneerLeft", "NoseSneerRight", "TongueOut",
    "HeadYaw", "HeadPitch", "HeadRoll", "LeftEyeYaw", "LeftEyePitch", "LeftEyeRoll", "RightEyeYaw", "RightEyePitch", "RightEyeRoll",
]
INDEX = {n: i for i, n in enumerate(NAMES)}
assert len(NAMES) == 61


def string(s):
    b = s.encode("utf-8")
    return struct.pack(">i", len(b)) + b


def packet(device, subject, frame, fps, values):
    """Version 6: version, device id, subject, frame time (frame, subframe, rate num, rate den), count, floats. Big-endian."""
    return (struct.pack(">B", 6) + string(device) + string(subject)
            + struct.pack(">ifii", frame, 0.0, fps, 1) + struct.pack(">B", len(values))
            + struct.pack(">" + "f" * len(values), *values))


def bump(t, start, length):
    """0 -> 1 -> 0 over [start, start + length]."""
    if t < start or t > start + length:
        return 0.0
    return math.sin(math.pi * (t - start) / length)


def face(t):
    v = [0.0] * 61
    t = t % 6.0
    v[INDEX["JawOpen"]] = 0.55 * max(0.0, math.sin(2 * math.pi * 3 * t)) if t < 2.0 else 0.0
    both = bump(t, 2.0, 0.3)
    v[INDEX["EyeBlinkLeft"]] = max(both, bump(t, 2.5, 0.4))
    v[INDEX["EyeBlinkRight"]] = both
    v[INDEX["MouthSmileLeft"]] = v[INDEX["MouthSmileRight"]] = bump(t, 3.0, 0.5) * 0.8
    v[INDEX["MouthFrownLeft"]] = v[INDEX["MouthFrownRight"]] = bump(t, 3.5, 0.5) * 0.6
    up = bump(t, 3.0, 0.5)
    down = bump(t, 3.5, 0.5)
    v[INDEX["BrowInnerUp"]] = up * 0.7
    v[INDEX["BrowOuterUpLeft"]] = v[INDEX["BrowOuterUpRight"]] = up * 0.6
    v[INDEX["BrowDownLeft"]] = v[INDEX["BrowDownRight"]] = down * 0.6
    # Look to the performer's left: left eye looks out, right eye looks in. Then right, then up.
    left, right, look_up = bump(t, 4.0, 0.5), bump(t, 4.5, 0.5), bump(t, 5.0, 0.3)
    v[INDEX["EyeLookOutLeft"]] = v[INDEX["EyeLookInRight"]] = left * 0.7
    v[INDEX["EyeLookInLeft"]] = v[INDEX["EyeLookOutRight"]] = right * 0.7
    v[INDEX["EyeLookUpLeft"]] = v[INDEX["EyeLookUpRight"]] = look_up * 0.6
    rad = math.radians(20.0)
    v[INDEX["HeadYaw"]] = rad * bump(t, 4.0, 0.7)
    v[INDEX["HeadPitch"]] = -rad * bump(t, 4.7, 0.6)
    v[INDEX["HeadRoll"]] = -rad * bump(t, 5.3, 0.6)  # tilt left, in the app's sense
    return v


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--host", default="127.0.0.1")
    ap.add_argument("--port", type=int, default=11111)
    ap.add_argument("--fps", type=int, default=60)
    ap.add_argument("--seconds", type=float, default=30.0, help="0 = until Ctrl+C")
    ap.add_argument("--subject", default="FakePhone")
    args = ap.parse_args()

    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    print(f"Sending fake Live Link Face packets to {args.host}:{args.port} at {args.fps} fps as '{args.subject}'. Ctrl+C stops.")
    start = time.perf_counter()
    frame = 0
    try:
        while args.seconds <= 0 or time.perf_counter() - start < args.seconds:
            t = time.perf_counter() - start
            sock.sendto(packet("fake-device-0001", args.subject, frame, args.fps, face(t)), (args.host, args.port))
            frame += 1
            time.sleep(max(0.0, start + frame / args.fps - time.perf_counter()))
    except KeyboardInterrupt:
        pass
    print(f"Sent {frame} packets.")


if __name__ == "__main__":
    main()
