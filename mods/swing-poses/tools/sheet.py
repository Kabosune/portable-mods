# SPDX-License-Identifier: MIT
"""Contact sheets of every clip: ../sheets/*.png. Seen from the right (it faces left to right) and from the front.

    python -B sheet.py            needs a C compiler (gcc or clang) and Pillow"""
import shutil
import subprocess
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

from poses import CLIPS

HERE = Path(__file__).resolve().parents[1]
W, H, FRAMES, TITLE = 150, 190, 8, 30
SHEETS = {
    "hanging_1": [n for n in CLIPS if n.startswith("hang_") and "still" not in n][:4],
    "hanging_2": [n for n in CLIPS if n.startswith("hang_") and "still" not in n][4:] + ["hang_still", "hang_still_both"],
    "reaching_up": [n for n in CLIPS if n.startswith(("reach_", "push_"))],
    "tricks_1": [n for n in CLIPS if n.startswith(("flip_", "cartwheel"))],
    "tricks_2": [n for n in CLIPS if n.startswith(("barrel", "leap_long", "spin", "recline", "hop", "leap_off"))],
    "tricks_quick": [n for n in CLIPS if n.startswith("quick_")],
    "in_the_air": [n for n in CLIPS if n.startswith(("air_", "fall_", "dive_"))],
    "landing": [n for n in CLIPS if n.startswith("land_")],
    "wall_and_ground": [n for n in CLIPS if n.startswith(("wall_", "line_", "slide_", "run_"))],
}
assert sorted(sum(SHEETS.values(), [])) == sorted(CLIPS)


def compiler():
    found = shutil.which("gcc") or shutil.which("clang")
    if not found:
        raise SystemExit("no gcc or clang on PATH")
    return found


def main():
    font = ImageFont.load_default(17)
    with tempfile.TemporaryDirectory() as tmp:
        exe = str(Path(tmp) / "sheet.exe")
        c = [str(HERE / f) for f in ("tools/sheet.c", "courier/courier.c", "core/swing_poses.c", "core/sp_clips_data.c")]
        subprocess.run([compiler(), "-std=c11", "-O2", *c, "-lm", "-o", exe], check=True)
        with ThreadPoolExecutor(6) as pool:
            strips = dict(zip(CLIPS, pool.map(lambda n: subprocess.run([exe, n, str(FRAMES), "2"], check=True, capture_output=True).stdout, CLIPS)))
    for sheet, names in SHEETS.items():
        page = Image.new("RGB", (W * FRAMES, (2 * H + TITLE) * len(names)), (46, 50, 58))
        pen = ImageDraw.Draw(page)
        for i, name in enumerate(names):
            y, c = i * (2 * H + TITLE), CLIPS[name]
            pen.text((8, y + 5), f"{name}   ({'0 to 1' if c.kind == 'sweep' else f'{c.seconds} s, ' + ('loop' if c.kind == 'loop' else 'one-shot')})   {c.look}", (240, 240, 240), font)
            page.paste(Image.frombytes("RGB", (W * FRAMES, 2 * H), strips[name]), (0, y + TITLE))
        (HERE / "sheets").mkdir(exist_ok=True)
        page.quantize(96, dither=Image.Dither.NONE).save(HERE / "sheets" / f"{sheet}.png", optimize=True)
        print(sheet, page.size)


if __name__ == "__main__":
    main()
