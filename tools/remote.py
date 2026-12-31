#!/usr/bin/env python3
"""Web bridge forwarding uARM's Tungsten T3 display and input into T3 Code."""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import queue
import signal
import struct
import subprocess
import sys
import threading
import time
from http import HTTPStatus
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import urlparse

ROOT = Path(__file__).resolve().parent.parent
BUILD = ROOT / "build"

SDL_KEYS = {
    "f1": 1073741882,
    "calendar": 1073741882,
    "f2": 1073741883,
    "contacts": 1073741883,
    "f3": 1073741884,
    "tasks": 1073741884,
    "f4": 1073741885,
    "memo": 1073741885,
    "f5": 1073741886,
    "voice": 1073741886,
    "super": 1073741886,
    "up": 1073741906,
    "down": 1073741905,
    "left": 1073741904,
    "right": 1073741903,
    "center": 13,
    "return": 13,
    "select": 13,
    "hotsync": 1073741898,
    "home": 1073741898,
}

OSK_NORMAL = ["1234567890", "qwertyuiop", "asdfghjkl/", "zxcvbnm.-:"]
OSK_SHIFT = ["!@#$%^&*()", "QWERTYUIOP", "ASDFGHJKL?", "ZXCVBNM_+;"]
OSK_SYMBOLS = "~`|\\[]{}<>=,'\";?:+_$#@!%&*/()-^.,01234567"


def osk_special_x(index: int) -> int:
    return int((index + 0.5) * 320 / 7)


class EmulatorBridge:
    """Manages the headless uARM subprocess, LCD BMP cache, and input queue."""

    def __init__(self, keep_sd: bool = False) -> None:
        self.keep_sd = keep_sd
        self.bmp_path = BUILD / "remote-screen.bmp"
        self.event_path = BUILD / "remote-event"
        self.next_path = BUILD / "remote-next"
        self.log_path = BUILD / "remote-emulator.log"

        self.lock = threading.Lock()
        self.proc: subprocess.Popen[bytes] | None = None
        self.log_file = None
        self.slider_open = True
        self.last_bmp: bytes | None = None
        self.last_etag = ""
        self.last_mtime_ns = 0
        self.started_at = 0.0
        self._stop = threading.Event()
        self._queue: queue.Queue[tuple[str, int, int, float]] = queue.Queue()
        self._worker = threading.Thread(target=self._drain_events, daemon=True)
        self._worker.start()

    def start(self) -> None:
        with self.lock:
            self._stop_locked()
            BUILD.mkdir(parents=True, exist_ok=True)
            for path in (self.bmp_path, self.event_path, self.next_path):
                path.unlink(missing_ok=True)
            self.last_bmp = None
            self.last_etag = ""
            self.last_mtime_ns = 0
            self.slider_open = True
            self.started_at = time.time()

            env = dict(
                os.environ,
                T3_INPUT=str(self.event_path),
                T3_BMP=str(self.bmp_path),
                SDL_VIDEODRIVER=os.environ.get("SDL_VIDEODRIVER", "dummy"),
            )
            self.log_file = self.log_path.open("w", encoding="utf-8", errors="replace")
            if self.keep_sd and (BUILD / "test.img").exists() and (BUILD / "src/uarm/uARM").exists() and (BUILD / "ram.bin").exists() and (BUILD / "blank.bin").exists():
                cmd = [
                    str(BUILD / "src/uarm/uARM"),
                    "-r",
                    str(BUILD / "blank.bin"),
                    "-s",
                    str(BUILD / "test.img"),
                ]
                env["T3_RAM"] = str(BUILD / "ram.bin")
            else:
                cmd = ["bash", "tools/emulator.sh"]

            self.proc = subprocess.Popen(
                cmd,
                cwd=str(ROOT),
                env=env,
                stdout=self.log_file,
                stderr=subprocess.STDOUT,
            )

    def _stop_locked(self) -> None:
        while not self._queue.empty():
            try:
                self._queue.get_nowait()
                self._queue.task_done()
            except queue.Empty:
                break
        if self.proc is not None:
            if self.proc.poll() is None:
                try:
                    self._write_raw_event("q", 0, 0)
                    self.proc.wait(timeout=3)
                except Exception:
                    self.proc.terminate()
                    try:
                        self.proc.wait(timeout=3)
                    except subprocess.TimeoutExpired:
                        self.proc.kill()
                        self.proc.wait()
            self.proc = None
        if self.log_file is not None:
            try:
                self.log_file.close()
            except Exception:
                pass
            self.log_file = None
        for path in (self.event_path, self.next_path):
            path.unlink(missing_ok=True)

    def stop(self) -> None:
        self._stop.set()
        with self.lock:
            self._stop_locked()

    def _write_raw_event(self, kind: str, a: int, b: int) -> None:
        self.next_path.write_text(f"{kind} {a} {b}", encoding="ascii")
        self.next_path.replace(self.event_path)

    def _drain_events(self) -> None:
        while not self._stop.is_set():
            try:
                kind, a, b, settle = self._queue.get(timeout=0.1)
            except queue.Empty:
                continue
            try:
                proc = self.proc
                if proc is None or proc.poll() is not None:
                    continue
                self._write_raw_event(kind, a, b)
                deadline = time.monotonic() + 4.0
                while self.event_path.exists() and time.monotonic() < deadline:
                    if proc.poll() is not None or self._stop.is_set():
                        break
                    time.sleep(0.01)
                if settle > 0:
                    time.sleep(settle)
            finally:
                self._queue.task_done()

    def enqueue(self, kind: str, a: int, b: int, settle: float = 0.05) -> None:
        self._queue.put((kind, a, b, settle))

    def touch(self, action: str, x: int = -1, y: int = -1) -> None:
        max_y = 479 if self.slider_open else 319
        if action in ("down", "move", "tap"):
            cx = max(0, min(319, int(x)))
            cy = max(0, min(max_y, int(y)))
            if action == "tap":
                self.enqueue("p", cx, cy, 0.08)
                self.enqueue("p", -1, -1, 0.08)
            else:
                self.enqueue("p", cx, cy, 0.02)
        elif action == "up":
            self.enqueue("p", -1, -1, 0.04)
        else:
            raise ValueError(f"unsupported touch action: {action}")

    def key(self, key_name: str, action: str = "press", use_super: bool = False) -> None:
        code = SDL_KEYS.get(key_name.lower())
        if code is None:
            raise ValueError(f"unknown key: {key_name}")
        voice = SDL_KEYS["f5"]
        if action == "down":
            self.enqueue("k", code, 1, 0.04)
        elif action == "up":
            self.enqueue("k", code, 0, 0.04)
        elif action == "press":
            if use_super and code != voice:
                self.enqueue("k", voice, 1, 0.08)
                self.enqueue("k", code, 1, 0.08)
                self.enqueue("k", code, 0, 0.08)
                self.enqueue("k", voice, 0, 0.08)
            else:
                self.enqueue("k", code, 1, 0.08)
                self.enqueue("k", code, 0, 0.08)
        else:
            raise ValueError(f"unsupported key action: {action}")

    def set_slider(self, is_open: bool) -> None:
        self.slider_open = bool(is_open)
        self.enqueue("s", 1 if self.slider_open else 0, 0, 0.12)

    def type_osk(self, text: str) -> None:
        """Type ASCII text using Palm T3 Omarchy's on-screen keyboard."""
        y0 = (480 if self.slider_open else 320) - 108
        special_y = y0 + 96

        def osk_tap(x: int, y: int) -> None:
            self.enqueue("p", x, y, 0.07)
            self.enqueue("p", -1, -1, 0.09)

        for ch in text:
            if ch == " ":
                osk_tap(osk_special_x(3), special_y)
                continue
            if ch in ("\n", "\r"):
                osk_tap(osk_special_x(5), special_y)
                continue
            if ch in ("\b", "\x7f"):
                osk_tap(osk_special_x(4), special_y)
                continue
            found = False
            for row, chars in enumerate(OSK_NORMAL):
                idx = chars.find(ch)
                if idx >= 0:
                    osk_tap(idx * 32 + 16, y0 + row * 21 + 10)
                    found = True
                    break
            if found:
                continue
            for row, chars in enumerate(OSK_SHIFT):
                idx = chars.find(ch)
                if idx >= 0:
                    osk_tap(osk_special_x(0), special_y)
                    osk_tap(idx * 32 + 16, y0 + row * 21 + 10)
                    found = True
                    break
            if found:
                continue
            idx = OSK_SYMBOLS.find(ch)
            if idx >= 0:
                osk_tap(osk_special_x(2), special_y)
                osk_tap((idx % 10) * 32 + 16, y0 + (idx // 10) * 21 + 10)
                osk_tap(osk_special_x(2), special_y)

    def read_frame(self) -> tuple[bytes | None, str]:
        try:
            st = self.bmp_path.stat()
        except FileNotFoundError:
            return self.last_bmp, self.last_etag
        if st.st_mtime_ns != self.last_mtime_ns or self.last_bmp is None:
            try:
                data = self.bmp_path.read_bytes()
            except OSError:
                return self.last_bmp, self.last_etag
            if len(data) >= 54 and data[:2] == b"BM":
                bf_size = struct.unpack_from("<I", data, 2)[0]
                if bf_size == len(data):
                    self.last_bmp = data
                    self.last_mtime_ns = st.st_mtime_ns
                    self.last_etag = f'"{hashlib.blake2b(data, digest_size=8).hexdigest()}"'
        return self.last_bmp, self.last_etag

    def status(self) -> dict:
        proc = self.proc
        running = proc is not None and proc.poll() is None
        returncode = None if proc is None else proc.poll()
        log_text = ""
        if self.log_path.exists():
            try:
                log_text = self.log_path.read_text(encoding="utf-8", errors="replace")
            except OSError:
                pass
        lines = [
            line
            for line in log_text.splitlines()
            if not line.startswith(("TSC read ", "TSC write "))
        ]
        ready = "T3: RGB565 display ready" in log_text
        has_frame = self.read_frame()[0] is not None
        return {
            "running": running,
            "pid": proc.pid if proc is not None else None,
            "returncode": returncode,
            "ready": ready,
            "hasFrame": has_frame,
            "slider": "open" if self.slider_open else "closed",
            "width": 320,
            "height": 480 if self.slider_open else 320,
            "queueDepth": self._queue.qsize(),
            "frameMtimeMs": self.last_mtime_ns // 1_000_000,
            "uptimeSec": round(time.time() - self.started_at, 1) if self.started_at else 0.0,
            "logTail": "\n".join(lines[-40:]),
        }


INDEX_HTML = r"""<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Palm T3 Omarchy · uARM Remote</title>
<style>
  :root {
    --bg: #0f111a;
    --panel: #171924;
    --panel-2: #1d2030;
    --border: #2f354d;
    --fg: #c0caf5;
    --muted: #7f8bb2;
    --blue: #7aa2f7;
    --green: #9ece6a;
    --gold: #e0af68;
    --red: #f7768e;
    --pink: #bb9af7;
    --shell: #222634;
    --shell-edge: #38405a;
  }
  * { box-sizing: border-box; }
  body {
    margin: 0;
    background: radial-gradient(circle at top, #181c2b 0%, var(--bg) 65%);
    color: var(--fg);
    font-family: ui-sans-serif, system-ui, -apple-system, Segoe UI, Roboto, sans-serif;
    min-height: 100vh;
    display: flex;
    justify-content: center;
    padding: 16px;
  }
  .layout {
    display: grid;
    grid-template-columns: auto minmax(280px, 380px);
    gap: 20px;
    align-items: start;
    max-width: 980px;
    width: 100%;
  }
  @media (max-width: 820px) {
    .layout { grid-template-columns: 1fr; justify-items: center; }
  }
  .handheld-wrap {
    display: flex;
    gap: 10px;
    align-items: flex-start;
  }
  .side-rail {
    display: flex;
    flex-direction: column;
    gap: 8px;
    padding-top: 72px;
  }
  .side-btn {
    writing-mode: vertical-rl;
    transform: rotate(180deg);
    background: var(--panel-2);
    color: var(--fg);
    border: 1px solid var(--shell-edge);
    border-radius: 8px 0 0 8px;
    padding: 12px 6px;
    font-size: 11px;
    font-weight: 600;
    letter-spacing: 0.04em;
    cursor: pointer;
    user-select: none;
  }
  .side-btn.active {
    background: #2b3556;
    border-color: var(--blue);
    color: #fff;
    box-shadow: 0 0 0 1px var(--blue);
  }
  .palm {
    background: linear-gradient(180deg, #2b3042 0%, #1d2130 55%, #171a26 100%);
    border: 1px solid var(--shell-edge);
    border-radius: 26px 26px 34px 34px;
    padding: 16px 18px 20px;
    box-shadow: 0 22px 48px rgba(0, 0, 0, 0.55), inset 0 1px 0 rgba(255,255,255,0.08);
    display: flex;
    flex-direction: column;
    align-items: center;
    gap: 14px;
  }
  .palm-head {
    width: 100%;
    display: flex;
    justify-content: space-between;
    align-items: center;
    font-size: 11px;
    color: var(--muted);
    letter-spacing: 0.08em;
    text-transform: uppercase;
    padding: 0 4px;
  }
  .led {
    width: 8px;
    height: 8px;
    border-radius: 50%;
    background: var(--gold);
    display: inline-block;
    margin-right: 6px;
    box-shadow: 0 0 8px currentColor;
  }
  .led.ready { background: var(--green); color: var(--green); }
  .led.down { background: var(--red); color: var(--red); }
  .screen-bezel {
    background: #090b10;
    padding: 8px;
    border-radius: 10px;
    border: 1px solid #3c4460;
    box-shadow: inset 0 2px 10px rgba(0,0,0,0.85);
    position: relative;
  }
  .viewport {
    position: relative;
    overflow: hidden;
    border-radius: 3px;
    background: #000;
    transition: height 160ms ease;
    touch-action: none;
    cursor: crosshair;
  }
  #lcd {
    display: block;
    image-rendering: pixelated;
    image-rendering: crisp-edges;
    user-select: none;
    -webkit-user-drag: none;
  }
  .overlay-msg {
    position: absolute;
    inset: 0;
    display: flex;
    align-items: center;
    justify-content: center;
    background: rgba(15, 17, 26, 0.82);
    color: var(--fg);
    font-size: 13px;
    text-align: center;
    padding: 16px;
    pointer-events: none;
  }
  .overlay-msg.hidden { display: none; }
  .controls-bar {
    width: 100%;
    display: grid;
    grid-template-columns: 1fr 1fr auto 1fr 1fr;
    align-items: center;
    gap: 8px;
    padding-top: 2px;
  }
  .hw-btn {
    background: linear-gradient(180deg, #2d3348 0%, #202434 100%);
    border: 1px solid #414968;
    color: var(--fg);
    border-radius: 12px;
    height: 36px;
    font-size: 11px;
    font-weight: 600;
    cursor: pointer;
    user-select: none;
    display: flex;
    flex-direction: column;
    align-items: center;
    justify-content: center;
    line-height: 1.1;
  }
  .hw-btn small { font-size: 9px; color: var(--muted); font-weight: 500; }
  .hw-btn:active, .hw-btn.pressed {
    background: #364166;
    border-color: var(--blue);
    transform: translateY(1px);
  }
  .dpad {
    display: grid;
    grid-template-columns: 30px 34px 30px;
    grid-template-rows: 26px 30px 26px;
    gap: 3px;
    align-items: center;
    justify-items: center;
    background: #141722;
    padding: 5px;
    border-radius: 18px;
    border: 1px solid #353c56;
  }
  .dpad button {
    width: 100%;
    height: 100%;
    border-radius: 8px;
    border: 1px solid #3c4563;
    background: #252a3d;
    color: var(--fg);
    font-size: 11px;
    cursor: pointer;
    padding: 0;
  }
  .dpad button:active { background: #364166; border-color: var(--blue); }
  .dpad .center { border-radius: 50%; background: #2d3654; border-color: var(--blue); font-weight: 700; }
  .panel {
    background: var(--panel);
    border: 1px solid var(--border);
    border-radius: 14px;
    padding: 14px;
    display: flex;
    flex-direction: column;
    gap: 12px;
  }
  .panel h2 {
    margin: 0;
    font-size: 14px;
    display: flex;
    align-items: center;
    justify-content: space-between;
  }
  .row {
    display: flex;
    gap: 8px;
    flex-wrap: wrap;
    align-items: center;
  }
  .btn {
    background: var(--panel-2);
    border: 1px solid var(--border);
    color: var(--fg);
    border-radius: 8px;
    padding: 6px 10px;
    font-size: 12px;
    cursor: pointer;
  }
  .btn:hover { border-color: var(--blue); }
  .btn.active { background: #283354; border-color: var(--blue); color: #fff; }
  .btn.danger:hover { border-color: var(--red); color: var(--red); }
  .type-form {
    display: flex;
    gap: 6px;
  }
  .type-form input {
    flex: 1;
    background: #10121b;
    border: 1px solid var(--border);
    color: var(--fg);
    border-radius: 8px;
    padding: 7px 10px;
    font-size: 12px;
    font-family: ui-monospace, SFMono-Regular, Menlo, monospace;
  }
  .meta {
    display: grid;
    grid-template-columns: repeat(2, 1fr);
    gap: 6px 12px;
    font-size: 12px;
    color: var(--muted);
  }
  .meta strong { color: var(--fg); font-weight: 600; }
  .log {
    background: #0d0f17;
    border: 1px solid #252a3d;
    border-radius: 8px;
    padding: 8px;
    margin: 0;
    font-family: ui-monospace, SFMono-Regular, Menlo, monospace;
    font-size: 11px;
    line-height: 1.35;
    color: #9aa5ce;
    height: 220px;
    overflow: auto;
    white-space: pre-wrap;
    word-break: break-word;
  }
  .hints {
    font-size: 11px;
    color: var(--muted);
    line-height: 1.45;
  }
  kbd {
    background: #23283b;
    border: 1px solid #3c4563;
    border-radius: 4px;
    padding: 1px 4px;
    font-size: 10px;
    color: var(--fg);
  }
</style>
</head>
<body>
<div class="layout">
  <div class="handheld-wrap">
    <div class="side-rail">
      <button id="btn-voice" class="side-btn" title="Voice / Menu (F5)">VOICE</button>
      <button id="btn-super" class="side-btn" title="Latch Super (Voice) for next arrow/center press">SUPER</button>
    </div>
    <div class="palm">
      <div class="palm-head">
        <span><span id="led" class="led"></span>Palm Tungsten T3</span>
        <span id="coords">320×480</span>
      </div>
      <div class="screen-bezel">
        <div id="viewport" class="viewport" style="width:320px;height:480px;">
          <canvas id="lcd" width="320" height="480"></canvas>
          <div id="overlay" class="overlay-msg">Booting Palm T3 Omarchy in uARM…</div>
        </div>
      </div>
      <div class="controls-bar">
        <button class="hw-btn" data-key="f1" title="Calendar (F1) · Files">F1<small>Files</small></button>
        <button class="hw-btn" data-key="f2" title="Contacts (F2) · Rotate">F2<small>Rotate</small></button>
        <div class="dpad" aria-label="5-way navigator">
          <span></span>
          <button data-key="up" title="Up">▲</button>
          <span></span>
          <button data-key="left" title="Left">◀</button>
          <button class="center" data-key="center" title="Center / Select">●</button>
          <button data-key="right" title="Right">▶</button>
          <span></span>
          <button data-key="down" title="Down">▼</button>
          <span></span>
        </div>
        <button class="hw-btn" data-key="f3" title="Tasks (F3) · Fullscreen">F3<small>Full</small></button>
        <button class="hw-btn" data-key="f4" title="Memos (F4) · Notes">F4<small>Notes</small></button>
      </div>
    </div>
  </div>

  <div class="panel">
    <h2>
      <span>uARM Remote Session</span>
      <span id="status-badge" style="font-size:12px;color:var(--gold)">Booting…</span>
    </h2>

    <div class="row">
      <button id="btn-slider" class="btn active">Slider: Open (320×480)</button>
      <button id="btn-scale" class="btn">Scale: 1.25×</button>
      <button id="btn-restart" class="btn danger">Restart uARM</button>
    </div>

    <div class="meta">
      <div>State: <strong id="m-state">starting</strong></div>
      <div>Queue: <strong id="m-queue">0</strong></div>
      <div>Uptime: <strong id="m-uptime">0s</strong></div>
      <div>Frames: <strong id="m-frames">0</strong></div>
    </div>

    <form id="type-form" class="type-form">
      <input id="type-input" type="text" placeholder="Send via on-screen keyboard (open OSK first)…" autocomplete="off">
      <button class="btn" type="submit">Send</button>
    </form>

    <div class="hints">
      Click or drag on the LCD for stylus input. Keyboard shortcuts:
      <kbd>↑↓←→</kbd> D-pad, <kbd>Enter</kbd> Center, <kbd>Esc</kbd> Voice/Menu,
      <kbd>Alt</kbd>+<kbd>↑↓←→</kbd>/<kbd>Enter</kbd> Super chords,
      <kbd>F1</kbd>–<kbd>F5</kbd> hardware buttons.
    </div>

    <pre id="log" class="log">Waiting for uARM output…</pre>
  </div>
</div>

<script>
(() => {
  const lcd = document.getElementById("lcd");
  const ctx = lcd.getContext("2d");
  const viewport = document.getElementById("viewport");
  const overlay = document.getElementById("overlay");
  const coordsEl = document.getElementById("coords");
  const ledEl = document.getElementById("led");
  const badgeEl = document.getElementById("status-badge");
  const logEl = document.getElementById("log");
  const btnSlider = document.getElementById("btn-slider");
  const btnScale = document.getElementById("btn-scale");
  const btnRestart = document.getElementById("btn-restart");
  const btnVoice = document.getElementById("btn-voice");
  const btnSuper = document.getElementById("btn-super");
  const typeForm = document.getElementById("type-form");
  const typeInput = document.getElementById("type-input");

  let scale = 1.25;
  let sliderOpen = true;
  let superLatched = false;
  let pointerDown = false;
  let lastMoveSent = 0;
  let frameCount = 0;
  let lastEtag = "";
  let frameInFlight = false;

  function applyGeometry() {
    const h = sliderOpen ? 480 : 320;
    viewport.style.width = `${Math.round(320 * scale)}px`;
    viewport.style.height = `${Math.round(h * scale)}px`;
    lcd.style.width = `${Math.round(320 * scale)}px`;
    lcd.style.height = `${Math.round(480 * scale)}px`;
    btnSlider.textContent = sliderOpen ? "Slider: Open (320×480)" : "Slider: Closed (320×320)";
    btnSlider.classList.toggle("active", sliderOpen);
    btnScale.textContent = `Scale: ${scale}×`;
    coordsEl.textContent = `320×${h}`;
  }

  async function postJson(path, body) {
    const res = await fetch(path, {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify(body),
    });
    return res.json();
  }

  function pointerToLcd(ev) {
    const rect = viewport.getBoundingClientRect();
    const x = Math.max(0, Math.min(319, Math.floor((ev.clientX - rect.left) / scale)));
    const maxY = sliderOpen ? 479 : 319;
    const y = Math.max(0, Math.min(maxY, Math.floor((ev.clientY - rect.top) / scale)));
    return { x, y };
  }

  viewport.addEventListener("pointerdown", (ev) => {
    ev.preventDefault();
    viewport.setPointerCapture(ev.pointerId);
    pointerDown = true;
    const { x, y } = pointerToLcd(ev);
    coordsEl.textContent = `(${x}, ${y})`;
    postJson("/api/touch", { action: "down", x, y });
  });

  viewport.addEventListener("pointermove", (ev) => {
    const { x, y } = pointerToLcd(ev);
    coordsEl.textContent = `(${x}, ${y})`;
    if (!pointerDown) return;
    const now = performance.now();
    if (now - lastMoveSent < 45) return;
    lastMoveSent = now;
    postJson("/api/touch", { action: "move", x, y });
  });

  function endPointer(ev) {
    if (!pointerDown) return;
    pointerDown = false;
    try { viewport.releasePointerCapture(ev.pointerId); } catch {}
    postJson("/api/touch", { action: "up" });
  }
  viewport.addEventListener("pointerup", endPointer);
  viewport.addEventListener("pointercancel", endPointer);

  document.querySelectorAll("[data-key]").forEach((el) => {
    el.addEventListener("click", () => {
      const key = el.getAttribute("data-key");
      const useSuper = superLatched;
      if (superLatched) {
        superLatched = false;
        btnSuper.classList.remove("active");
      }
      postJson("/api/key", { key, action: "press", super: useSuper });
    });
  });

  btnVoice.addEventListener("click", () => {
    postJson("/api/key", { key: "f5", action: "press" });
  });

  btnSuper.addEventListener("click", () => {
    superLatched = !superLatched;
    btnSuper.classList.toggle("active", superLatched);
  });

  btnSlider.addEventListener("click", async () => {
    sliderOpen = !sliderOpen;
    applyGeometry();
    await postJson("/api/slider", { open: sliderOpen });
  });

  btnScale.addEventListener("click", () => {
    scale = scale === 1 ? 1.25 : scale === 1.25 ? 1.5 : scale === 1.5 ? 2 : 1;
    applyGeometry();
  });

  btnRestart.addEventListener("click", async () => {
    overlay.textContent = "Restarting uARM…";
    overlay.classList.remove("hidden");
    lastEtag = "";
    await postJson("/api/restart", {});
  });

  typeForm.addEventListener("submit", async (ev) => {
    ev.preventDefault();
    const text = typeInput.value;
    if (!text) return;
    typeInput.value = "";
    await postJson("/api/type", { text: text + "\n" });
  });

  window.addEventListener("keydown", (ev) => {
    if (document.activeElement === typeInput) return;
    const map = {
      ArrowUp: "up",
      ArrowDown: "down",
      ArrowLeft: "left",
      ArrowRight: "right",
      Enter: "center",
      Escape: "f5",
      F1: "f1",
      F2: "f2",
      F3: "f3",
      F4: "f4",
      F5: "f5",
    };
    const key = map[ev.key];
    if (!key) return;
    ev.preventDefault();
    const useSuper = ev.altKey || superLatched;
    if (superLatched) {
      superLatched = false;
      btnSuper.classList.remove("active");
    }
    postJson("/api/key", { key, action: "press", super: useSuper });
  });

  async function pollFrame() {
    if (frameInFlight) return;
    frameInFlight = true;
    try {
      const q = lastEtag ? `?etag=${encodeURIComponent(lastEtag)}` : "";
      const res = await fetch(`/frame.bmp${q}`, { cache: "no-store" });
      if (res.status === 200) {
        lastEtag = res.headers.get("ETag") || "";
        const blob = await res.blob();
        const bmp = await createImageBitmap(blob);
        ctx.drawImage(bmp, 0, 0);
        bmp.close();
        frameCount += 1;
        document.getElementById("m-frames").textContent = String(frameCount);
        overlay.classList.add("hidden");
      }
    } catch {
      // Ignore transient poll errors while restarting.
    } finally {
      frameInFlight = false;
    }
  }

  async function pollStatus() {
    try {
      const res = await fetch("/status", { cache: "no-store" });
      const st = await res.json();
      const isOpen = st.slider === "open";
      if (isOpen !== sliderOpen) {
        sliderOpen = isOpen;
        applyGeometry();
      }
      document.getElementById("m-state").textContent = st.ready
        ? "ready"
        : st.running
          ? "booting"
          : `stopped (${st.returncode})`;
      document.getElementById("m-queue").textContent = String(st.queueDepth);
      document.getElementById("m-uptime").textContent = `${st.uptimeSec}s`;
      ledEl.className = "led " + (st.ready ? "ready" : st.running ? "" : "down");
      badgeEl.textContent = st.ready
        ? "Desktop Ready"
        : st.running
          ? "Booting Linux…"
          : "Emulator Stopped";
      badgeEl.style.color = st.ready
        ? "var(--green)"
        : st.running
          ? "var(--gold)"
          : "var(--red)";
      if (!st.hasFrame && st.running) {
        overlay.textContent = "Booting Palm T3 Omarchy in uARM…";
        overlay.classList.remove("hidden");
      }
      const atBottom = logEl.scrollTop + logEl.clientHeight >= logEl.scrollHeight - 16;
      logEl.textContent = st.logTail || "Waiting for uARM output…";
      if (atBottom) logEl.scrollTop = logEl.scrollHeight;
    } catch {}
  }

  applyGeometry();
  pollStatus();
  pollFrame();
  setInterval(pollFrame, 120);
  setInterval(pollStatus, 750);
})();
</script>
</body>
</html>
"""


def make_handler(bridge: EmulatorBridge):
    class Handler(BaseHTTPRequestHandler):
        def log_message(self, fmt: str, *args) -> None:
            return

        def _send_json(self, payload: dict, status: int = 200) -> None:
            body = json.dumps(payload).encode("utf-8")
            self.send_response(status)
            self.send_header("Content-Type", "application/json")
            self.send_header("Cache-Control", "no-store")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def _read_json(self) -> dict:
            length = int(self.headers.get("Content-Length", "0"))
            raw = self.rfile.read(length) if length > 0 else b"{}"
            return json.loads(raw.decode("utf-8"))

        def do_GET(self) -> None:
            path = urlparse(self.path).path
            if path in ("/", "/index.html"):
                body = INDEX_HTML.encode("utf-8")
                self.send_response(HTTPStatus.OK)
                self.send_header("Content-Type", "text/html; charset=utf-8")
                self.send_header("Cache-Control", "no-store")
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)
                return
            if path == "/frame.bmp":
                data, etag = bridge.read_frame()
                if data is None:
                    self.send_response(HTTPStatus.NO_CONTENT)
                    self.send_header("Cache-Control", "no-store")
                    self.end_headers()
                    return
                query = urlparse(self.path).query
                client_etag = self.headers.get("If-None-Match")
                if not client_etag and query:
                    from urllib.parse import parse_qs

                    client_etag = (parse_qs(query).get("etag") or [None])[0]
                if etag and client_etag == etag:
                    self.send_response(HTTPStatus.NO_CONTENT)
                    self.send_header("ETag", etag)
                    self.send_header("Cache-Control", "no-store")
                    self.end_headers()
                    return
                self.send_response(HTTPStatus.OK)
                self.send_header("Content-Type", "image/bmp")
                self.send_header("ETag", etag)
                self.send_header("Cache-Control", "no-store")
                self.send_header("X-Slider-State", "open" if bridge.slider_open else "closed")
                self.send_header("Content-Length", str(len(data)))
                self.end_headers()
                self.wfile.write(data)
                return
            if path == "/status":
                self._send_json(bridge.status())
                return
            self._send_json({"error": "not found"}, HTTPStatus.NOT_FOUND)

        def do_POST(self) -> None:
            path = urlparse(self.path).path
            try:
                data = self._read_json()
                if path == "/api/touch":
                    bridge.touch(
                        str(data.get("action", "tap")),
                        int(data.get("x", -1)),
                        int(data.get("y", -1)),
                    )
                    self._send_json({"ok": True})
                    return
                if path == "/api/key":
                    bridge.key(
                        str(data["key"]),
                        str(data.get("action", "press")),
                        bool(data.get("super", False)),
                    )
                    self._send_json({"ok": True})
                    return
                if path == "/api/slider":
                    bridge.set_slider(bool(data.get("open", True)))
                    self._send_json({"ok": True, "slider": "open" if bridge.slider_open else "closed"})
                    return
                if path == "/api/type":
                    bridge.type_osk(str(data.get("text", "")))
                    self._send_json({"ok": True})
                    return
                if path == "/api/restart":
                    bridge.start()
                    self._send_json({"ok": True})
                    return
                self._send_json({"error": "not found"}, HTTPStatus.NOT_FOUND)
            except (KeyError, ValueError, json.JSONDecodeError) as exc:
                self._send_json({"ok": False, "error": str(exc)}, HTTPStatus.BAD_REQUEST)

    return Handler


def main() -> int:
    parser = argparse.ArgumentParser(description="Forward uARM Tungsten T3 display and input over HTTP for T3 Code.")
    parser.add_argument("--host", default="127.0.0.1", help="Bind address (default: 127.0.0.1)")
    parser.add_argument("--port", type=int, default=8733, help="HTTP port (default: 8733)")
    parser.add_argument("--keep-sd", action="store_true", help="Reuse existing build/test.img instead of recreating it")
    args = parser.parse_args()

    bridge = EmulatorBridge(keep_sd=args.keep_sd)
    bridge.start()

    server = ThreadingHTTPServer((args.host, args.port), make_handler(bridge))

    def shutdown(_signum, _frame) -> None:
        threading.Thread(target=server.shutdown, daemon=True).start()

    signal.signal(signal.SIGINT, shutdown)
    signal.signal(signal.SIGTERM, shutdown)

    print(f"Palm T3 uARM remote bridge listening on http://{args.host}:{args.port}", flush=True)
    try:
        server.serve_forever()
    finally:
        server.server_close()
        bridge.stop()
    return 0


if __name__ == "__main__":
    sys.exit(main())
