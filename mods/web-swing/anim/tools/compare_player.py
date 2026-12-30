# SPDX-License-Identifier: GPL-3.0-only
"""Runs the original's own animation player (src/anim.c of Web Shooters) next to web_swing_anim.c and measures how far the joints are
apart. For re-syncing; nothing of the original is copied into this repository.

Full plays its own moves above the ported ones, so here Classic, which does not, stands in for it.

    python compare_player.py <clone of oot-remake-modding at the commit in ../SOURCE.txt> [random flights] [first]

Both get this module's skeleton. In a temporary copy of anim.c, its two tables that were measured on that game's character (HEAD, SOLE)
are replaced with the skeleton's, and the clips are ours. Needs gcc or clang on PATH."""
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import rig

ANIM = Path(__file__).resolve().parents[1]
MOD = ANIM.parent


def main():
    src = Path(sys.argv[1]) / "mods/web-shooters/src"
    cc = shutil.which("gcc") or shutil.which("clang")
    with tempfile.TemporaryDirectory() as t:
        t = Path(t)
        code = (src / "anim.c").read_text(encoding="utf8")
        head = "static const struct { float r, top; V3 hold[2]; float back; } HEAD[2] = { %s, %s };" % ((
            "{ .15f, .22f, { { -.09f, .33f, .11f }, { .08f, .24f, .16f } }, .5f }",) * 2)
        sole = "static const V3 SOLE[2][2] = { %s, %s };" % (("{ { 0, -.084f, -.06f }, { 0, -.084f, .17f } }",) * 2)
        code, a = re.subn(r"static const struct \{ float r, top;.*?\n\};", head, code, flags=re.S)
        code, b = re.subn(r"static const V3 SOLE\[2\]\[2\] = .*?;", sole, code, flags=re.S)
        assert a == b == 1, "anim.c has changed: look for HEAD and SOLE"
        (t / "anim.c").write_text(code, encoding="utf8")
        for f in ("anim_data.h", "clips.h", "web.h"):
            shutil.copy(src / f, t / f)
        core = Path(sys.argv[1]) / "tests/web-shooters-anim/harness.c"
        (t / "harness.c").write_text(core.read_text(encoding="utf8").replace("../../mods/web-shooters/src/anim.c", "anim.c"), encoding="utf8")
        (t / "kaegae.h").write_text("#pragma once\n#include <stdbool.h>\n#include <stddef.h>\n#include <stdint.h>\nconst char *kae_game_version(void);\nuintptr_t kae_game_base(void);\n"
                                    "int64_t kae_field(const char *);\nint kae_readable(const void *, size_t);\nvoid *kae_sym(const char *);\n")
        one = "{0,0,0,1}"
        fit = "{ .hip = %sf, .thigh = %s, .a = { %s }, .b = { %s }, .fa = { %s }, .fb = { %s } }"
        fits = [fit % (rig.HIP, th, ",".join([one] * 20), ",".join([one] * 20), ",".join([one] * 30), ",".join([one] * 30)) for th in ("-1", "0")]
        data = (ANIM / "wsa_clips_data.c").read_text().replace('#include "wsa_clips.h"', '#include "anim_data.h"')
        data = data.replace("wsa_clip_data_t", "WebAnimClip").replace("WSA_CLIP_COUNT", "WEB_CLIP_COUNT").replace("WSA_KEY_VALUES", "WEB_KEY_VALUES")
        data = data.replace("wsa_clip_data", "web_anim_clip").replace("wsa_clip_key", "web_anim_key")
        data += "const char *const web_anim_joint[WEB_JOINTS] = { %s };\nconst char *const web_anim_finger[WEB_FINGERS] = { %s };\n" % (
            ",".join(f'"{j}"' for j in rig.JOINTS), ",".join(['"none"'] * 30))
        data += "const int8_t web_anim_parent[WEB_JOINTS] = { %s };\nconst WebAnimFit web_anim_fit[2] = { %s };\n" % (",".join(map(str, rig.PARENT)), ", ".join(fits))
        (t / "data.c").write_text(data)
        flags = ["-std=gnu11", "-O2", "-w"]
        subprocess.run([cc, *flags, f"-I{t}", f'-DHARNESS="{(t / "harness.c").as_posix()}"', "-Dweb_log=theirs_log", "-c", str(ANIM / "tools/compare_player.c"), "-o", str(t / "a.o")], check=True)
        subprocess.run([cc, *flags, f"-I{t}", "-c", str(t / "data.c"), "-o", str(t / "b.o")], check=True)
        exe = t / "compare.exe"
        ours = [MOD / f for f in ("core/web_swing.c", "anim/web_swing_anim.c", "anim/wsa_clips_data.c", "anim/wsa_motion.c", "anim/wsa_moves_data.c", "fx/web_swing_fx.c", "fixtures/original_host.c", "anim/test_parity_with_layers.c")]
        subprocess.run([cc, *flags, "-DWS_COMPARE_PLAYER", f"-I{MOD / 'core'}", *map(str, ours), str(t / "a.o"), str(t / "b.o"), "-lm", "-o", str(exe)], check=True)
        sys.exit(subprocess.run([str(exe), *(sys.argv[2:] or ["60"])]).returncode)


if __name__ == "__main__":
    main()
