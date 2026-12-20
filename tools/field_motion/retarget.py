"""Bake the two CMU 09 conversation performances for the Pab rest pose."""
import hashlib
from pathlib import Path
import re
import subprocess
import sys

import numpy as np
from scipy.spatial.transform import Rotation as R

pack, skeleton, work, output = map(Path, sys.argv[1:])
output.mkdir(parents=True, exist_ok=True)
rest = work / "field-rest.txt"
subprocess.run([pack, skeleton, rest], check=True)
rows = [line.rsplit(None, 8) for line in rest.read_text().splitlines()]
names = [row[0] for row in rows]
parents = [int(row[1]) for row in rows]
bind = np.array([row[2:] for row in rows], dtype=float)
world = []
for i, parent in enumerate(parents):
    rotation = R.from_quat(bind[i, 3:])
    world.append(rotation if parent < 0 else world[parent] * rotation)


def performance(subject, sha):
    path = work / f"{subject}_09.bvh"
    if hashlib.sha256(path.read_bytes()).hexdigest() != sha:
        raise ValueError(f"Unexpected recording: {path}")
    header, data = path.read_text().split("MOTION")
    joints = re.findall(r"(?:ROOT|JOINT) (\w+)", header)
    # The first frame is the calibration pose. Decimate from 120 to 60 Hz.
    angles = np.loadtxt(data.splitlines()[3:])[1::2, 3:].reshape(-1, len(joints), 3)
    rotations = {j: R.from_euler("ZYX", angles[:, k], degrees=True)
                 for k, j in enumerate(joints)}
    poses = np.tile(bind, (len(angles), 1, 1))
    torso = rotations["LowerBack"] * rotations["Spine"] * rotations["Spine1"]
    # Keep a planted lower body. Transfer torso motion relative to initial heading.
    tilt = torso * torso[0].inv()
    spine = names.index("Spine3")
    poses[:, spine, 3:] = (world[parents[spine]].inv() * tilt * world[spine]).as_quat()
    for side, sign in [("Left", 1), ("Right", -1)]:
        source = torso * rotations[side + "Shoulder"]
        parent = tilt * world[names.index(side + "Shoulder")]
        for segment in ["Arm", "ForeArm"]:
            joint = side + segment
            i = names.index(joint)
            source = source * rotations[joint]
            # BVH limb axes are signed X. Pab uses local +X on both sides.
            direction = source.apply([sign, 0, 0])
            axis = world[i].apply([1, 0, 0])
            swing = R.from_quat(np.column_stack((np.cross(axis, direction), 1 + direction @ axis)))
            target = swing * world[i]
            poses[:, i, 3:] = (parent.inv() * target).as_quat()
            parent = target
    return poses


def save(name, poses):
    source = work / (name + ".txt")
    np.savetxt(source, poses.reshape(-1, 7), header=str(len(poses)), comments="")
    subprocess.run([pack, skeleton, source, output / (name + ".ozz")], check=True)


a = performance(18, "4f275ce0ee30fbe91bfcc74dbdd98fd8260763f21baa9df279ade2a2710b670b")
b = performance(19, "6587116fc5acb95d8e8a7f181acf74ea425b5198063719a73fc230a0c279e146")
neutral = b[6]
save("contact", np.stack([neutral, neutral]))
for name, capture in [("explain", a), ("respond", b), ("listen", b)]:
    # Additive quaternion relative to the neutral contact pose, eased at the seam.
    result = np.zeros_like(capture)
    ref = R.from_quat(neutral[:, 3:])
    for i, frame in enumerate(capture):
        t = min(i / 19, (len(capture)-1-i) / 22, 1)
        delta = ref.inv() * R.from_quat(frame[:, 3:])
        if name == "listen":
            # Preserve subtle weight shifts. Exclude the later speaking gesture.
            delta = ref.inv() * R.from_quat(capture[min(i, 24), :, 3:])
            t *= 0.45
        result[i, :, 3:] = R.from_rotvec(delta.as_rotvec() * t*t*(3-2*t)).as_quat()
    save(name, result)
