"""Contact sheets of played scenes from four sides, to check by eye.

    python -B preview.py out_dir [scene:from:to[:style[:preset]] ...]     needs gcc or clang, and Pillow"""
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

HERE = Path(__file__).resolve().parent
POSES = HERE.parents[1] / "swing-poses"
SOURCES = [HERE / "preview.c", HERE / "rope_anim.c", *(HERE.parent / "core" / f"{n}.c" for n in ("rope_line", "rope_swing", "rope_motion")),
           POSES / "core/swing_poses.c", POSES / "core/sp_clips_data.c", POSES / "courier/courier.c"]
W, H, VIEWS, FRAMES, TITLE = 170, 200, 4, 10, 40
ALL = ["run_stop:0.5:3.2", "jump:0.8:2.0", "city:0.3:4.0", "city:4:9", "pendulum:0:6", "pendulum:6:12", "line_jump:0.8:3.2", "dive:0:6", "long_fall:0:6.5", "land_soft:0.2:1.2",
       "land_firm:0.2:1.4", "land_hard:0.2:1.8", "roll:0.2:1.6", "slide:0.1:2.4", "wall_touch:0.4:2.4", "wall_brace:0.1:1.3", "wall_slam:0.1:1.5", "wall_side:0:1.6", "wall_up:0.2:1.8",
       "wall_kick:0.2:1.6", "wall_line:0.2:2.4", "ground_start:0.8:2.8"]


def main():
    out = Path(sys.argv[1])
    out.mkdir(parents=True, exist_ok=True)
    font = ImageFont.load_default(12)
    with tempfile.TemporaryDirectory() as tmp:
        exe = str(Path(tmp) / "preview.exe")
        subprocess.run([shutil.which("gcc") or shutil.which("clang"), "-std=c11", "-O2", *map(str, SOURCES), "-lm", "-o", exe], check=True)

        def one(job):
            scene, a, b, *more = job.split(":")
            style, preset = (more + ["2", "0"][len(more):])[:2]
            r = subprocess.run([exe, scene, a, b, str(FRAMES), style, preset], check=True, capture_output=True)
            page = Image.new("RGB", (W * FRAMES, H * VIEWS + TITLE), (40, 44, 52))
            page.paste(Image.frombytes("RGB", (W * FRAMES, H * VIEWS), r.stdout), (0, TITLE))
            pen = ImageDraw.Draw(page)
            for i, line in enumerate(r.stderr.decode().split("\n")[:FRAMES]):
                t, mode, clip, speed = line.strip().split("|")
                pen.text((i * W + 4, 3), f"{t} s  {speed}  {mode}\n{clip}", (240, 240, 240), font)
            page.save(out / (job.replace(":", "_").replace(".", "") + ".png"))

        with ThreadPoolExecutor(8) as pool:
            list(pool.map(one, sys.argv[2:] or ALL))


if __name__ == "__main__":
    main()
