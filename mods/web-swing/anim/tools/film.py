# SPDX-License-Identifier: GPL-3.0-only
"""Contact sheets of the test page's player, to judge the animations by eye.

    py film.py <out folder> [name ...]        draws the scenes below (all, or those whose name starts with one of the names)
    options: style=1 (0 off, 1 full, 2 minimal, 3 classic)  fps=60  size=200  view=side,front ...

Needs Pillow and gcc (PATH, or MSYS2 at C:/msys64/mingw64). film.c explains views and scripts."""
import os
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from PIL import Image, ImageDraw

HERE = Path(__file__).resolve().parent
MOD = HERE.parents[1]
GO = "0:yaw=-13,0:pitch=22,0:at=0/-20/20,0:+f,"          # over the first street, falling, aiming at the houses on the right
FAST = GO + "0.3:+fire,2.0:-fire,"                       # let go going up; comes down with speed
RUN = "0:yaw=-13,0:pitch=24,0:at=0/-20/26,0:+f,0.3:+fire,1.7:-fire,1.7:yaw=13,2.1:+fire,3.4:-fire,3.4:yaw=-13,3.8:+fire,5.1:-fire,5.1:yaw=13,5.5:+fire,6.8:-fire,"      # web after web down the street, at each preset of the page
SCENES = {  # name: (views, from, every, count, script)
    "swing1": ("side,front,back", .25, .1, 24, GO + "0.3:+fire,3.0:-fire"),
    "swing2": ("side,front", 3.4, .1, 24, GO + "0.3:+fire,2.0:-fire,3.6:+fire,5.4:-fire,"),
    "hang": ("side,front", 3, .25, 16, "0:yaw=-16,0:pitch=20,0:at=0/-20/20,0.3:+fire"),
    "cast": ("side,front", .3, .0334, 24, GO + "0.3:+fire,3.0:-fire"),
    "turnl": ("back,front", .6, .1, 16, "0:yaw=-16,0:pitch=20,0:at=0/-20/20,0:+f,0.3:+fire,0.6:+l,2.6:-fire"),
    "turnr": ("back,front", .6, .1, 16, "0:yaw=-16,0:pitch=20,0:at=0/-20/20,0:+f,0.3:+fire,0.6:+r,2.6:-fire"),
    "low": ("side,front", .3, .1, 24, "0:yaw=-16,0:pitch=10,0:at=0/-20/6,0:+f,0.3:+fire,3.2:-fire"),
    "ground": ("side,front", .2, .1, 24, "0:yaw=-16,0:pitch=20,0:at=0/-20/0,0:+f,0.5:+fire,2.6:-fire"),
    "tap": ("side,front", .3, .08, 24, "0:yaw=-16,0:pitch=20,0:at=0/-20/0,0.3:+fire,0.45:-fire"),
    "fall": ("side,front", 0, .15, 24, "0:yaw=-16,0:pitch=20,0:at=0/-20/90,0.1:+fire,0.25:-fire"),
    "skidf": ("side,front", 0, 0, 0, "0"), "skidb": ("side,front", 0, 0, 0, "180"), "skidl": ("side,front", 0, 0, 0, "90"), "skidr": ("side,front", 0, 0, 0, "-90"),
    "wall": ("side,back", .3, .0667, 24, "0:yaw=90,0:pitch=20,0:at=0/6/16,0:+f,0.2:+fire,1.4:-fire"),
    "run": ("side,front", .3, .1, 64, RUN), "fast": ("side,front", .3, .1, 64, "0:fast," + RUN), "blazing": ("side,front", .3, .1, 64, "0:blazing," + RUN),
    "idle": ("front,side", .5, .5, 24, "0:yaw=0,0:at=0/-20/0"),
    "walk": ("fixside", 1, .05, 24, "0:yaw=0,0:at=0/-20/0,0.5:+f"),
    "stop": ("fixside,front", .4, .05, 32, "0:yaw=0,0:at=0/-20/0,0.5:+f,1.2:-f"),
    "about": ("fixside,top", 1, .05, 24, "0:yaw=0,0:at=0/-20/0,0.5:+f,1.1:-f,1.1:+b"),
    "jump": ("fixside,front", .9, .05, 32, "0:yaw=0,0:at=0/-20/0,0.5:+f,1.0:+jump,1.1:-jump"),
    "hop": ("side,front", .4, .05, 24, "0:yaw=0,0:at=0/-20/0,0.5:+jump,0.6:-jump"),
    "wear": ("front", .3, .08, 24, "0:yaw=0,0:at=0/-20/0,0.1:wear,0.6:wear"),
}
for m in ("s_tap", "s_run", "s_ball", "s_lazy", "s_leap", "s_twirl"):      # every swing, on a clean way through
    SCENES[m] = ("side,three", .3, .15, 24, GO + f"0:move={m},0.3:+fire,3.8:-fire")
for m in ("t_layout", "t_cork", "t_gainer", "t_stride", "t_barrel", "t_reach", "t_double", "t_grab", "t_rest", "t_wheel", "t_hop"):
    SCENES[m] = ("side,three", 3.0, .0667, 24, GO + f"0:move={m},0.3:+fire,3.05:-fire")


def compiler():
    gcc = Path("C:/msys64/mingw64/bin/gcc.exe")
    env = dict(os.environ)
    if gcc.exists():
        env["PATH"] = f"{gcc.parent}{os.pathsep}{env['PATH']}"
        return str(gcc), env
    return "gcc", env


def build(out, extra=()):
    gcc, env = compiler()
    exe = out / "film.exe"
    src = [HERE / "film.c", MOD / "web/courier.c", MOD / "web/pad.c", MOD / "core/web_swing.c", *sorted((MOD / "anim").glob("ws*.c")), MOD / "anim/web_swing_anim.c",
           MOD / "fx/web_swing_fx.c", MOD / "fx/web_swing_sound.c"]
    objects = [str(out / f"{p.stem}.o") for p in src]
    with ThreadPoolExecutor(6) as pool:
        list(pool.map(lambda x: subprocess.run([gcc, "-std=gnu11", "-O2", "-w", *extra, "-c", str(x[0]), "-o", x[1]], check=True, env=env), zip(src, objects)))
    subprocess.run([gcc, *objects, "-lm", "-o", str(exe)], check=True, env=env)
    return exe, env


def main():
    out = Path(sys.argv[1])
    out.mkdir(parents=True, exist_ok=True)
    opts = dict(a.split("=", 1) for a in sys.argv[2:] if "=" in a and ":" not in a)
    names = [a for a in sys.argv[2:] if "=" not in a]
    exe, env = build(out)
    style, fps, size = opts.get("style", "1"), opts.get("fps", "60"), int(opts.get("size", 200))
    jobs = []
    for name, (views, start, every, count, script) in SCENES.items():
        if names and not any(name.startswith(n) for n in names):
            continue
        if name.startswith("skid"):                     # fly down the street, land fast, the camera turned: the slide goes that way
            script = f"0:yaw=-16,0:pitch=20,0:at=0/-20/16,0:+f,0.3:+fire,1.7:-fire,1.9:-f,1.9:yaw={script}"
            start, every, count = 2.9, .0834, 24
        if "script" in opts:
            script = opts["script"]
        start, every, count = float(opts.get("from", start)), float(opts.get("every", every)), int(opts.get("count", count))
        for view in opts.get("view", views).split(","):
            jobs.append((f"{name}_{view}", view, start, every, count, script))

    def one(job):
        name, view, start, every, count, script = job
        ppm = out / f"{name}.ppm"
        r = subprocess.run([str(exe), str(ppm), style, fps, str(size), view, str(start), str(every), str(count), script], capture_output=True, text=True, env=env)
        if r.returncode:
            return f"{name}: {r.stderr or r.returncode}"
        im = Image.open(ppm).convert("RGB")
        d = ImageDraw.Draw(im)
        for i, line in enumerate(r.stdout.splitlines()):
            t, mode, clip, *rest = line.split(" ")
            d.text((i % 8 * size + 3, i // 8 * size + 2), f"{t} {mode} {clip}", fill=(20, 20, 60))
            d.text((i % 8 * size + 3, i // 8 * size + size - 13), " ".join(rest), fill=(20, 20, 60))
        im.save(out / f"{name}.png")
        ppm.unlink()
        return f"{name}.png"
    with ThreadPoolExecutor(max(2, (os.cpu_count() or 4) * 3 // 4)) as pool:
        for line in pool.map(one, jobs):
            print(line)


if __name__ == "__main__":
    main()
