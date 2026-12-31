"""Drive uARM's T3 touchscreen, hardware keyboard and slider and save LCD output."""

import os, subprocess, time
from pathlib import Path

b = Path("build").resolve()
bmp = b / "screen.bmp"
events = b / "event"
log = b / "emulator.log"
for path in (bmp, events):
    path.unlink(missing_ok=True)
proc = subprocess.Popen(
    ["bash", "tools/emulator.sh"],
    env=dict(os.environ, T3_INPUT=str(events), T3_BMP=str(bmp)),
    stdout=log.open("w"),
    stderr=subprocess.STDOUT,
)


def wait_for(condition, seconds=8):
    start = time.monotonic()
    while not condition():
        if proc.poll() is not None or time.monotonic() - start > seconds:
            raise RuntimeError(log.read_text()[-800:])
        time.sleep(0.04)


def event(kind, x, y):
    temp = b / "next"
    temp.write_text(f"{kind} {x} {y}")
    temp.replace(events)
    if kind == "q":
        assert proc.wait(timeout=8) == 0
        events.unlink(missing_ok=True)
        return
    wait_for(lambda: not events.exists())
    time.sleep(0.20)


def tap(x, y):
    event("p", x, y)
    event("p", -1, -1)


def shot(name):
    time.sleep(0.55)
    out = b / (name + ".png")
    for i in range(10):
        if (
            subprocess.run(
                [
                    "magick",
                    str(bmp),
                    *(
                        ["-crop", "320x320+0+0", "+repage"]
                        if name in ("menu", "closed")
                        else []
                    ),
                    str(out),
                ],
                stderr=subprocess.DEVNULL,
            ).returncode
            == 0
        ):
            break
        time.sleep(0.05)
    else:
        raise RuntimeError("LCD capture failed")
    print(out, flush=True)


try:
    wait_for(
        lambda: "T3: RGB565 display ready, 2 input devices" in log.read_text(), 100
    )
    text = log.read_text()
    assert all(
        s in text
        for s in [
            "boot/zImage: OK",
            "boot/initramfs.gz: OK",
            "system/rootfs.squashfs: OK",
            "T3: starting desktop",
        ]
    )
    assert "Oops:" not in text and "Kernel panic" not in text
    time.sleep(1)
    shot("open")
    tap(100, 100)
    shot("keys")
    for c in "uname":
        for row, keys in enumerate(
            ["1234567890", "qwertyuiop", "asdfghjkl/", "zxcvbnm.-:"]
        ):
            if c in keys:
                tap(keys.index(c) * 32 + 16, 382 + 21 * row)
    tap(252, 468)
    tap(295, 468)
    shot("terminal")
    event("k", 1073741886, 1)
    event("k", 1073741905, 1)
    event("k", 1073741905, 0)
    event("k", 1073741886, 0)
    shot("focus")
    event("s", 0, 0)
    shot("closed")
    event("k", 1073741886, 1)
    event("k", 1073741886, 0)
    shot("menu")
    event("k", 1073741886, 1)
    event("k", 1073741886, 0)
    event("s", 1, 0)
    tap(8, 8)
    shot("launcher")
    tap(260, 290)
    shot("tools")
    tap(36, 466)
    tap(60, 290)
    shot("themes")
    tap(100, 355)
    shot("forest")
    tap(160, 290)
    shot("demo")
    shot("motion")
    assert (b / "demo.png").read_bytes() != (b / "motion.png").read_bytes()
    tap(160, 200)
    shot("desktop-forest")
    tap(260, 300)
    tap(16, 403)
    time.sleep(2)
    shot("notes")
    event("q", 0, 0)
finally:
    if proc.poll() is None:
        proc.kill()
    proc.wait()

# Check that a real write to the emulated SD survives stopping Linux.
note = subprocess.check_output(
    [
        "build/host/usr/bin/mtype",
        "-i",
        str(b / "test.img"),
        "::/PalMarchy/home/Notes/desk.txt",
    ]
)
assert note == Path("rootfs/home/Notes/desk.txt").read_bytes() + b"q", note
assert "cmd 17 (" in log.read_text() and "cmd 24 (" in log.read_text()
saved = subprocess.check_output(
    ["build/host/usr/bin/mtype", "-i", str(b / "test.img"), "::/PalMarchy/home/.theme"]
)
assert saved.strip() == b"3", saved
print("SD controller read, persistent note and theme writes passed")
