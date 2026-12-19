# VoiceStick Air

English · [简体中文](README_ZH.md)

VoiceStick Air is a BLE voice-input and air-mouse device built on M5Stack StickS3 (ESP32-S3).
It records speech, runs ASR + optional local LLM polish, pastes the result into the
focused input box, and doubles as a BLE air-mouse with tilt gestures, a wheel mode and
short UI sound cues.

> This repository is a **maintained fork** of [78/voicestick](https://github.com/78/voicestick).
> It is not intended to be merged back upstream. Upstream is used only as a source of
> useful fixes/features that we selectively sync in.

## Current status

- Firmware / app version: **0.6.49**
- Primary target: **M5Stack StickS3**, 135×240 ST7789, BMI270 IMU, ES8311 audio
- Windows client is the main tested desktop client; macOS/Linux sources are kept in the repo
- BLE is the only air-mouse transport (the earlier WiFi/UDP mouse path was removed)

## Feature overview

### Voice input
- Primary click: start recording; click again to stop (click-to-talk, default).
- Firmware captures 16 kHz mono PCM from ES8311, encodes Opus and streams over BLE.
- Client supports VoiceStick Cloud and OpenAI Realtime ASR.
- Two-stage **polish**: intent extraction then de-duplicated rewrite, with a deterministic
  local de-dup fallback when no LLM key is configured.
- Overlay shows listening / recognizing / polishing states; the final draft can be edited,
  sent (primary click / **Send**) or cancelled (side click / **Cancel**).
- Confirmation can be immediate, countdown, or manual; default is 1 s countdown.
- Shake-to-delete removes the last phrase, both while recording and in the confirmation
  draft. Deleted phrases are tracked so later ASR partials/finals cannot bring them back.
- Press Return after paste by default. Auto-enter can be disabled in settings.

### Air mouse and tilt
- **Primary triple-click** toggles mouse mode.
- BLE mouse frames use the binary 0x11 frame at 200 Hz, 2M PHY and a 7.5 ms connection
  interval with latency 0. The client applies a One-Euro filter for smooth, low-latency
  cursor movement.
- Mouse-mode buttons:
  - primary single = left click
  - primary double = left double-click
  - primary long hold = left button down (drag)
  - secondary single = right click
  - secondary double = one wheel step
  - secondary long hold = tilt up/down scrolls the wheel
- **Normal-mode wheel mode**: hold the primary button to enter wheel mode (screen shows
  “滚轮模式：校准中，请保持不动”, then “滚轮模式：倾斜滚动” plus a ding). Tilt forward/back to
  scroll; release to exit. In normal mode the wheel scrolls the focused input’s window; in
  mouse mode it follows the mouse cursor.
- Conditional tilt gestures: while the side button is held in normal mode, left/right tilt
  can trigger task prev/next. Tilt sampling only runs while the side button is held.

### Device UI
- LVGL status screens: idle, listening, transcribing, confirmation, error, mouse mode.
- Battery percentage and charging marker in the top bar.
- Real-time estimated current is shown as small text `~NNmA` **only on the idle screen**,
  so it never overlaps recognition/polish text.
- Long confirmation text is rendered in a clipped viewport and auto-scrolls down then back
  up in a slow loop, so long polished text is never cut off.
- Screen policy: ~15 s to dim, ~35 s to backlight off; connected idle deep sleep after
  **5 min**, disconnected deep sleep after **60 s**. Any real activity wakes/dims-restores it.
  Mouse mode uses the last real cursor movement (>=20 px/s) as activity, so static gyro
  noise cannot keep it awake.

### Sound cues
- Recording start: rising two-note C6→E6; stop: falling E6→C6.
- Mouse mode enter/exit: up/down two-note.
- Mouse calibration complete: single ding.
- Polish complete: E6→G6.
- Shake delete: short tick (played only after capture has stopped, to avoid disturbing I2S).
- Errors: low descending two-note.
- Volume is configurable in Settings (0/20/40/60/80/100 %, including mute) and is stored
  in the client config, sent to the device as `audio.volume`.

### Power estimation
- M5PM1 has no current-sense ADC; current values are **software estimates** based on the
  base current plus screen, BLE, WiFi, recording and mouse state.
- Firmware accumulates estimated mAh per boot, sends `power.stats` every 60 s and exposes
  `power.get_stats`.
- Windows tray tooltip shows “功耗≈XmA / 本次 Y mAh”. Deep sleep stops BLE and the timer, so
  no data is sent while asleep and the session counter restarts after wake.

## Button map (normal mode)

| Gesture | Default action |
| --- | --- |
| primary single | Start / stop recording (click-to-talk) |
| primary double | Cancel current recognition / restore last input |
| primary long hold | Wheel mode (tilt to scroll, release to exit) |
| primary triple | Toggle mouse mode |
| secondary single | Focus / cycle to the next editable input field |
| secondary long hold | Task switch (configurable) + side-held tilt gestures |

All eight normal-mode cells (primary/secondary × single/double/triple/long) can be remapped in **Settings → Button Gestures…** and are stored in `[button_gestures]`; `none` really means no action. Tilt mappings live in `[tilt_gestures]`.

## Settings (Windows client)

ASR provider + API key, default output profile, send confirmation mode, auto-enter,
hotwords (with “generate from history”), 潤色 model / base URL / API key / output language,
overlay font and size, theme color (accent), mouse sensitivity X/Y, **sound volume**,
button/tilt gestures, debug audio cache and device log viewer.

## Repository layout

- `firmware/` — ESP-IDF project; boards under `firmware/boards/` (StickS3, Magiclick 2P5, C3)
- `desktop/windows/` — Windows C++/Win32 client (main client)
- `desktop/macos/`, `desktop/linux/` — other desktop clients
- `desktop/shared/` — shared gesture/tilt/audio helpers and tests
- `hardware/` — KiCad projects and enclosure files
- `docs/` — protocol, release process, BLE notes, standards and test plans
- `tools/` — build/flash/serial/BLE helper scripts

## Hardware target (StickS3)

- MCU: ESP32-S3-PICO-1-N8R8, 8 MB flash / 8 MB PSRAM
- Front button GPIO11 (`primary`), side button GPIO12 (`secondary`), PMIC IRQ GPIO13
- IMU: BMI270 over I2C (accel + gyro)
- Audio: ES8311, 16 kHz / 16 bit / mono, I2S
- Display: 135×240 ST7789, LVGL; backlight GPIO38
- PMIC: M5PM1 (voltage + charging status only, no current ADC)

Other supported boards: Magiclick 2P5 (128×128 LCD, ES8311) and VoiceStick C3 v1
(ESP32-C3, PDM mic, WS2812 status LED).

## Build

### Firmware (ESP-IDF v6.x)
```powershell
$env:IDF_TOOLS_PATH='C:\Espressif'
$env:IDF_PYTHON_ENV_PATH='C:\Espressif\tools\python\v6.0\venv'
. 'C:\esp\6.0\v6.0\esp-idf\export.ps1'
cd firmware
python "$env:IDF_PATH\tools\idf.py" -B build-ui build
python "$env:IDF_PATH\tools\idf.py" -B build-ui -p COMx flash
```
Other boards: `-B build-voicestick-c3` / `-B build-magiclick-2p5`.

> **First flash for a new M5Stack StickS3** (still on factory firmware): read [docs/flashing-new-sticks3.md](docs/flashing-new-sticks3.md) first. **Recommended: flash the merged `dist/VoiceStick-0.6.49-merged.bin` at `0x0` (one command).** The manual path needs a USB full erase then the four offsets (bootloader, partition table, ota_data_initial, app) — not just the app at `0x10000`.

### Windows client
Exit VoiceStick first, then:
```powershell
$env:CMAKE_BUILD_PARALLEL_LEVEL='1'
tools\build_windows.ps1 -Test
```
Output: `desktop/windows/build-msvc/VoiceStick.exe`. Tests cover protocol parsing,
gesture handling and coordinator state machines.

## Documentation
- [docs/README.md](docs/README.md) — documentation index (English / 中文)
- [docs/protocol.md](docs/protocol.md) — BLE protocol (v2, current)
- [docs/new_feature_test_plan.md](docs/new_feature_test_plan.md) — test checklist

## Fork maintenance and syncing upstream

Remotes in this checkout:
- `origin` = `https://github.com/Hkydzt/voicestick` (our fork; push daily work here)
- `upstream` = `https://github.com/78/voicestick` (official; **fetch only**, no push)

Upstream is never merged wholesale (the histories are unrelated). To adopt a useful upstream
fix/feature:

1. `git fetch upstream`
2. Inspect the specific commit: `git show <hash>`
3. Cherry-pick or port it manually: `git cherry-pick <hash>` (or copy the minimal change)
4. Build and test, then `git push origin main`

Only port changes that match this fork's hardware/features; do not overwrite the fork with
upstream snapshots.