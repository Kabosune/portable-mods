# SPDX-License-Identifier: MIT
"""poses.py -> ../core/sp_clips_data.c, ../core/sp_clips.h and the table in ../CLIPS.md.   python -B bake.py"""
from pathlib import Path

import body
from poses import CLIPS

HERE = Path(__file__).resolve().parents[1]
VALUES = len(body.JOINTS) * 4 + 5
KINDS = dict(loop="SP_CLIP_LOOP", once="SP_CLIP_ONCE", sweep="SP_CLIP_SWEEP")


def keys(clip):
    n = max(2, round(clip.seconds * clip.rate))
    rows, last = [], None
    for i in range(n if clip.kind == "loop" else n + 1):
        q, move, grip = body.solve(clip.at(clip.seconds * i / n))
        if clip.floor:
            move = (move[0], move[1], move[2] - body.lowest(q, move) / body.HIP)
        if last:        # neighbours on the same side: (q) and (-q) are the same rotation
            q = {j: v if sum(a * b for a, b in zip(v, last[j])) >= 0 else tuple(-a for a in v) for j, v in q.items()}
        last = q
        rows.append([round(v * 32767) for j in body.JOINTS for v in q[j]] + [round(v * 8192) for v in (*move, *grip)])
    return rows


def main():
    table, rows = [], []
    for name, c in CLIPS.items():
        k = keys(c)
        table.append(f'    {{ "{name}", {c.seconds}f, {KINDS[c.kind]}, {c.holds}, {int(c.floor)}, {len(rows)}, {len(k)} }},')
        rows += k
    note = "/* Written by tools/bake.py from tools/poses.py. Do not edit. */"
    (HERE / "core/sp_clips.h").write_text(f"""// SPDX-License-Identifier: MIT
{note}
#ifndef SP_CLIPS_H
#define SP_CLIPS_H

/* Each name is also what sp_clip_find() takes, without SP_ and in lower case. */
typedef enum sp_clip {{
{chr(10).join(f"    SP_{n.upper()}," for n in CLIPS)}
    SP_CLIPS
}} sp_clip_t;

#endif /* SP_CLIPS_H */
""", newline="\n")
    (HERE / "core/sp_clips_data.c").write_text(f"""// SPDX-License-Identifier: MIT
{note}
#include "sp_clips_data.h"

/* name, seconds, kind, hands that hold on, on the ground, first key, keys */
const sp_clip_data_t sp_clip_data[SP_CLIPS] = {{
{chr(10).join(table)}
}};

const int16_t sp_clip_key[{len(rows)}][SP_KEY_VALUES] = {{
{chr(10).join("    { " + ", ".join(map(str, r)) + " }," for r in rows)}
}};
""", newline="\n")
    page = HERE / "CLIPS.md"
    if page.exists():
        a, mid, z = page.read_text(encoding="utf8").replace("<!-- table -->", "\0").split("\0")
        lines = ["| Clip | Length | Kind | Hands holding on | What it looks like |", "| :--- | :--- | :--- | :--- | :--- |"]
        lines += [f"| `{n}` | {'0..1' if c.kind == 'sweep' else f'{c.seconds} s'} | {dict(loop='loop', once='one-shot', sweep='sweep')[c.kind]} | {('-', 'right', 'both')[c.holds]} | {c.look} |" for n, c in CLIPS.items()]
        page.write_text(a + "<!-- table -->\n" + "\n".join(lines) + "\n<!-- table -->" + z, encoding="utf8", newline="\n")
    print(f"{len(CLIPS)} clips, {len(rows)} keys, {len(rows) * VALUES * 2 // 1024} KB")


if __name__ == "__main__":
    main()
