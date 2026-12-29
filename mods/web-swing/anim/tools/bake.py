# SPDX-License-Identifier: GPL-3.0-only
"""poses.py -> ../wsa_clips_data.c: every clip as evenly spaced keys, turns from the T pose. From tools/anim/bake.py of Web Shooters
(see ../SOURCE.txt), without the tables that fit the clips to that game's character.

    python bake.py                       after changing or updating poses.py, or moves.py (-> ../wsa_moves_data.c, with ../wsa_moves.h)
    python bake.py --check <clips_data.c>   compares every turn with the ones Web Shooters baked (only the file's own numbers are read)"""
import re
import sys
from pathlib import Path

import moves
import poses
import rig
from rig import JOINTS

ANIM = Path(__file__).resolve().parents[1]


def listed():
    """[(id, seconds, loops)] of ../wsa_clips.h, in its order."""
    return [(a, float(b), c == "1") for a, b, c in re.findall(r"X\((\w+), ([\d.]+)f, ([01])\)", (ANIM / "wsa_clips.h").read_text())]


ALL = (("Crown", -.02), ("Head", .11), ("Neck", .09), ("Chest", .13), ("Spine", .12), ("Hips", .12), ("UpperArm_L", .065), ("UpperArm_R", .065),
       ("Forearm_L", .045), ("Forearm_R", .045), ("Hand_L", .035), ("Hand_R", .035))     # rolling over the floor


def frame(clip, t):
    """The solved pose at t: ({joint: turn}, hips' offset, fists)"""
    J, move, grip = rig.solve(clip.at(t))
    if clip.ground:             # the floor: the lowest of feet, hands and knees touches it
        P = rig.fk(J, move)
        low = min(P[k][1] - r for k, r in (("Toe_L", .025), ("Toe_R", .025), ("Foot_L", .08), ("Foot_R", .08), ("Fingers_L", .025), ("Fingers_R", .025), ("Shin_L", .06), ("Shin_R", .06), *(ALL if clip.ground == "all" else ())))
        move = (move[0], move[1] - low / rig.HIP, move[2])
    return J, move, grip


def bake(clip):
    n = max(2, round(clip.seconds * clip.rate))
    keys = [frame(clip, clip.seconds * k / n) for k in range(n if clip.loop else n + 1)]
    for a, b in zip(keys, keys[1:]):                   # neighbours on the same side of the sphere
        for j in JOINTS:
            if rig.dot(a[0][j], b[0][j]) < 0:
                b[0][j] = tuple(-v for v in b[0][j])
    return keys


def baked():
    """[(clip, loops, upper body only, rows of whole numbers)]"""
    want = listed()
    assert {i for i, _, _ in want} == set(poses.CLIPS), {i for i, _, _ in want} ^ set(poses.CLIPS)
    out = []
    for name, seconds, loops in want:
        c = poses.CLIPS[name]
        assert c.seconds == seconds and c.loop == loops, name
        out.append((name, loops, c.upper, [[round(x * 32767) for j in JOINTS for x in J[j]] + [round(x * 8192) for x in move] + [round(g * 8192) for g in grip] for J, move, grip in bake(c)]))
    return out


def check(path):
    text = Path(path).read_text(encoding="utf8")
    theirs = [[int(v) for v in row.split(",") if v] for row in re.findall(r"^    \{([-\d,]+)\},$", text, re.M)]
    ours = [(name, row) for name, _, _, rows in baked() for row in rows]
    assert len(theirs) == len(ours), (len(theirs), len(ours))
    turns, moved = len(JOINTS) * 4, {}
    worst = max(abs(a - b) for (_, x), y in zip(ours, theirs) for a, b in zip(x[:turns] + x[turns + 3:], y[:turns] + y[turns + 3:]))
    for (name, x), y in zip(ours, theirs):
        d = max(abs(a - b) for a, b in zip(x[turns:turns + 3], y[turns:turns + 3])) / 8192
        if d:
            moved[name] = max(moved.get(name, 0), d)
    print(f"{len(ours)} keys: turns and fists differ by at most {worst} / 32767; the hips' offset differs in {len(moved)} clips "
          f"({', '.join(sorted(moved))}), by at most {max(moved.values(), default=0):.3f} hip heights")
    return worst


def write_moves():
    """moves.py -> ../wsa_moves.h and ../wsa_moves_data.c"""
    rows, table, ids, at = [], [], [], 0
    for name, c in moves.MOVES.items():
        keys = [[round(x * 32767) for j in JOINTS for x in J[j]] + [round(x * 8192) for x in move] + [round(g * 8192) for g in grip] for J, move, grip in bake(c)]
        rows.append(f"    /* {name} */")
        rows += ["    {" + ",".join(map(str, v)) + "}," for v in keys]
        table.append(f"    {{ {{ {at}, {len(keys)}, {int(c.loop)}, 0 }}, {c.seconds}f, \"{name}\" }},")
        ids.append(f"    WSM_{name},")
        at += len(keys)
    (ANIM / "wsa_moves.h").write_text(f"""// SPDX-License-Identifier: GPL-3.0-only
/* Made by tools/bake.py from tools/moves.py (written by hand for this module). Don't edit. Private: wsa_motion.c plays them. */
#ifndef WSA_MOVES_H
#define WSA_MOVES_H

#include "wsa_clips.h"

typedef enum wsm_move {{
{chr(10).join(ids)}
    WSM_COUNT
}} wsm_move_t;

typedef struct wsm_move_data {{ wsa_clip_data_t keys; float seconds; const char* name; }} wsm_move_data_t;

extern const wsm_move_data_t wsm_move_data[WSM_COUNT];
extern const int16_t wsm_move_key[][WSA_KEY_VALUES];

#endif /* WSA_MOVES_H */
""", newline="\n")
    (ANIM / "wsa_moves_data.c").write_text(f"""// SPDX-License-Identifier: GPL-3.0-only
/* Made by tools/bake.py from tools/moves.py (written by hand for this module). Don't edit. */
#include "wsa_moves.h"

/* first key, keys, loops, 0; seconds; name */
const wsm_move_data_t wsm_move_data[WSM_COUNT] = {{
{chr(10).join(table)}
}};

const int16_t wsm_move_key[{at}][WSA_KEY_VALUES] = {{
{chr(10).join(rows)}
}};
""", newline="\n")
    print(f"{len(ids)} moves, {at} keys, {at * (len(JOINTS) * 4 + 5) * 2 // 1024} KB")


def main():
    if len(sys.argv) == 3 and sys.argv[1] == "--check":
        sys.exit(check(sys.argv[2]) > 1)
    write_moves()
    rows, table, at = [], [], 0
    for name, loops, upper, keys in baked():
        rows.append(f"    /* {name} */")
        rows += ["    {" + ",".join(map(str, v)) + "}," for v in keys]
        table.append(f"    {{ {at}, {len(keys)}, {int(loops)}, {int(upper)} }}, /* {name} */")
        at += len(keys)
    (ANIM / "wsa_clips_data.c").write_text(f"""// SPDX-License-Identifier: GPL-3.0-only
/* Made by tools/bake.py from tools/poses.py (poses written by hand for Web Shooters). Don't edit. */
#include "wsa_clips.h"

/* first key, keys, loops, upper body only */
const wsa_clip_data_t wsa_clip_data[WSA_CLIP_COUNT] = {{
{chr(10).join(table)}
}};

const int16_t wsa_clip_key[{at}][WSA_KEY_VALUES] = {{
{chr(10).join(rows)}
}};
""", newline="\n")
    print(f"{len(table)} clips, {at} keys, {at * (len(JOINTS) * 4 + 5) * 2 // 1024} KB")


if __name__ == "__main__":
    main()
