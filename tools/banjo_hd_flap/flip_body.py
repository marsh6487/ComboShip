"""Skinned arm and leg poses for the HD backflip."""

import math


# Sample the fitted jump rig for the arms and legs independently. The
# backflip tracks still supply the hip turn, Kazooie's wings and deployment.
# Each key is (flip phase, (jump arms, jump legs, minimum elbow flex in degrees)).
OPEN = (0.67, 0.68, 22)
ENTER = (
    (0.0, (0.19, 0.16, 38)),
    (0.12, (0.48, 0.21, 42)),  # Sink into the crouch and sweep the hands back.
    (0.1837, (0.59, 0.46, 18)),
    (0.27, (0.67, 0.67, 12)),  # Drive the hands overhead as the legs extend.
    (0.45, (0.19, 0.565, 80)),  # Bring both hands and knees in through the turn.
    (0.54, (0.25, 0.553, 72)),
    (0.69, (0.61, 0.64, 28)),  # Unfold the legs as Kazooie opens her wings.
    (0.7866, OPEN),
    (0.8566, (0.80, 0.80, 22)),
    (0.922, (0.21, 0.91, 62)),  # Absorb the landing before standing back up.
    (1.0, (1.0, 1.0, 0)),
)
EXIT = (
    (0.0, OPEN),
    (0.47, (0.80, 0.80, 22)),
    (1.0, (0.80, 0.80, 22)),
)


def sample_keys(keys, phase):
    for (start, first), (end, second) in zip(keys, keys[1:]):
        if phase <= end:
            t = min(max((phase - start) / (end - start), 0.0), 1.0)
            t = t * t * (3.0 - 2.0 * t)
            return tuple(a + (b - a) * t for a, b in zip(first, second))
    return keys[-1][1]


def flip_body_pose(clip, phase):
    if clip == "flip_enter":
        return sample_keys(ENTER, phase)
    if clip == "flip_hold":
        recoil = 0.5 * (1.0 - math.cos(math.tau * phase))
        return tuple(value + recoil * change for value, change in zip(OPEN, (-0.025, -0.015, 9)))
    if clip == "flip_exit":
        return sample_keys(EXIT, phase)
    return None
