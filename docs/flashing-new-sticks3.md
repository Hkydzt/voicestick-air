# Flashing a new M5Stack StickS3 for the first time

This guide is for a **new or factory-firmware** M5Stack StickS3 (ESP32-S3-PICO-1-N8R8, 8 MB flash / 8 MB PSRAM, 135×240 ST7789, ES8311, BMI270) that has never run VoiceStick. It turns the board into a VoiceStick device over USB serial.

> StickS3 only (`-B build-ui`, `m5stack_stick_s3`). Magiclick 2P5, VoiceStick C3 and SF32 images and partitions differ — do not reuse these addresses.

## Fastest path: flash the merged image from the repo (recommended)

The repo provides **`dist/VoiceStick-0.6.46-merged.bin`** (0x2BF130 bytes, SHA-256 `1AD48A1584D0F667D90A22A0AC0DA29CF0A32822282A7D7A50929CB5A3D1C52F`). It already contains the four pieces packed at their offsets — just write the single file at **`0x0`**, no need to remember four addresses.

Enter Download Mode first (Step 1 below), then from the repo root (COM5 is an example; open the ESP-IDF environment first):

```powershell
cd D:\ESP_Project\voicestick_repo
python -m esptool --chip esp32s3 -p COM5 -b 460800 --before default-reset --after hard-reset write-flash --erase-all --flash-mode dio --flash-freq 80m --flash-size 8MB 0x0 dist\VoiceStick-0.6.46-merged.bin
```

`--erase-all` erases the factory firmware first, then writes the merged image from `0x0` — one command for a new board (plus entering Download Mode). Success looks like `Wrote 0x2BF130 bytes ... at 0x00000000` / `Hash of data verified.`. Note: **this merged image is for USB serial only, not an OTA package** (client OTA still takes `voice_stick.bin`).

If your esptool lacks `--erase-all`: run `python -m esptool --chip esp32s3 -p COM5 erase_flash`, then drop `--erase-all` and run the command above. The manual four-piece section below is a fallback for understanding.

To regenerate the merged image (maintainers, from `firmware\build-ui`; in PowerShell `@flash_args` must be quoted): `python -m esptool --chip esp32s3 merge-bin -o ..\..\dist\VoiceStick-0.6.46-merged.bin "@flash_args"`.

## Why a new board is different

- New boards ship with **M5Stack’s own firmware** (UiFlow2 / ESP-Claw demos or similar), not VoiceStick. Its version, partition table and NVS differ from ours. Do **not** compare the version shown on the M5Stack screen with our `VERSION` (currently 0.6.46).
- VoiceStick uses the two-OTA-slot layout from `firmware/partitions_ota.csv`:

  | Partition | Offset | Size |
  | --- | ---: | ---: |
  | bootloader | `0x0` | — |
  | partition table | `0x8000` | 0x1000 |
  | otadata | `0xD000` | 0x2000 |
  | ota_0 (app) | `0x10000` | 0x300000 |
  | ota_1 (app) | `0x310000` | 0x300000 |
  | storage | `0x610000` | 0x1F0000 |

- M5Stack’s factory firmware (and the old single-app partition table) does **not** contain our 3 MB `ota_0` / `ota_1` slots. Writing only `voice_stick.bin` at `0x10000` leaves the old partition table and otadata in place: the board may not boot, stay on the factory screen, or have no OTA slots.
- First time therefore needs: **erase the whole flash → write all four pieces at the offsets below → reboot**. `erase_flash` wipes the factory firmware and its settings permanently (use M5Burner or M5Stack’s official firmware to go back).
- After the first success, update normally with Windows client WiFi OTA or BLE “Update from Local Firmware File…”. No cable and no full erase needed again.

## Preparation

- A **USB-C data cable** (not charge-only), plugged directly into a USB port on the computer.
- A StickS3 build from the ESP-IDF v6.x environment described in [README](../README.md): `firmware/build-ui` should contain `bootloader/bootloader.bin`, `partition_table/partition-table.bin`, `ota_data_initial.bin`, `voice_stick.bin`.
- Check `firmware/build-ui/flash_args` looks like this (paths are relative to `firmware/build-ui`):

```text
--flash-mode dio --flash-freq 80m --flash-size 8MB
0x0 bootloader/bootloader.bin
0x8000 partition_table/partition-table.bin
0xd000 ota_data_initial.bin
0x10000 voice_stick.bin
```

- Exit the VoiceStick desktop client first (the BLE link will drop; serial is not affected).

## Step 1 — enter Download Mode

1. Connect the StickS3 to the PC with the USB-C cable.
2. **Press and hold the power button (the reset button on the side) until the green LED inside blinks, then release** — this is Download Mode. A single click powers on / resets; double-click powers off; long press is required here. See [M5Stack StickS3 official documentation](https://docs.m5stack.com/en/core/StickS3).
3. In Windows Device Manager → Ports (COM & LPT), a `USB Serial Device (COMx)` (or `USB JTAG/serial debug unit (COMx)`) should appear. Windows 10/11 normally has the driver; no CP210x driver is needed.
4. Note the COM port and verify (COM5 is an example — use your actual port):

```powershell
python -m esptool --chip esp32s3 -p COM5 chip_id
```

   It should print `Chip is ESP32-S3 ...`. If no port appears or connection fails: try another data cable/USB port, replug then repeat the long press; close serial monitors and other programs using the port. Holding the button while plugging in USB is another option.

## Step 2 — erase the whole flash (manual four-piece path; included by `--erase-all` for the merged image)

Open the ESP-IDF environment per the README, then from the repo’s `firmware` directory:

```powershell
$env:IDF_TOOLS_PATH='C:\Espressif'
$env:IDF_PYTHON_ENV_PATH='C:\Espressif\tools\python\v6.0\venv'
. 'C:\esp\6.0\v6.0\esp-idf\export.ps1'
cd D:\ESP_Project\voicestick_repo\firmware
python "$env:IDF_PATH\tools\idf.py" -B build-ui -p COM5 erase-flash
```

Without `idf.py`, the equivalent is:

```powershell
python -m esptool --chip esp32s3 -p COM5 erase_flash
```

Wait for `Erase flash ...` to finish. If the COM port disappears or fails afterwards, repeat Step 1 to re-enter Download Mode.

## Step 3 — manual four-piece write (fallback; prefer the merged image above)

Recommended, from the `firmware` directory:

```powershell
python "$env:IDF_PATH\tools\idf.py" -B build-ui -p COM5 flash
```

This reads `build-ui/flash_args` and writes the four pieces automatically. Direct esptool also works (**cd to `firmware\build-ui` first** because paths in `flash_args` are relative to it):

```powershell
cd D:\ESP_Project\voicestick_repo\firmware\build-ui
python -m esptool --chip esp32s3 -p COM5 -b 460800 --before default-reset --after hard-reset write-flash --flash-mode dio --flash-freq 80m --flash-size 8MB '@flash_args'
```

Expanded form (also from `firmware\build-ui`):

```powershell
python -m esptool --chip esp32s3 -p COM5 -b 460800 --before default-reset --after hard-reset write-flash --flash-mode dio --flash-freq 80m --flash-size 8MB 0x0 bootloader\bootloader.bin 0x8000 partition_table\partition-table.bin 0xd000 ota_data_initial.bin 0x10000 voice_stick.bin
```

| Offset | File | Purpose |
| ---: | --- | --- |
| `0x0` | `build-ui/bootloader/bootloader.bin` | bootloader |
| `0x8000` | `build-ui/partition_table/partition-table.bin` | our dual-OTA partition table |
| `0xD000` | `build-ui/ota_data_initial.bin` | initial OTA boot data |
| **`0x10000`** | **`build-ui/voice_stick.bin`** | **VoiceStick app firmware (0.6.46)** |

**Do not write only `voice_stick.bin` at `0x10000`**: the new board’s partition table and otadata are not ours; the first 3 pieces are missing and there are no OTA slots. Keep `--flash-size 8MB` / `--flash-mode dio` / `--flash-freq 80m` unchanged.

## Step 4 — verify

- esptool should end with `Hash of data verified.` and `Hard resetting via RTS pin...`.
- The device should reboot to the VoiceStick boot UI; Windows Bluetooth can find `VS-XXXX`.
- Settings should report firmware **0.6.46**. From now on use client WiFi/BLE OTA for updates.

## Troubleshooting

| Symptom | Cause / fix |
| --- | --- |
| `Could not open port COMx` / `Access is denied` | Wrong port, charge-only cable, or the port is in use. Change cable, close serial monitors, retry. |
| `Failed to connect to ESP32-S3: No serial data received` | Not in Download Mode. Long-press the power button until the green LED blinks, then release; try another USB port/cable; holding the button while plugging in also works. |
| Boot reports `invalid header: 0xffffffff` | app was not written at `0x10000`, or `voice_stick.bin` was omitted. Redo Step 3. |
| Still shows the factory UiFlow / ESP-Claw screen after flashing | Partition table/otadata were not overwritten. Run `erase-flash` first and write all four pieces (do not use `app-flash` alone). |
| Try Windows client “Update from Local Firmware File…” on a new board | Not possible. The new board has no VoiceStick BLE service and no OTA slots yet; do the USB process above first. |
| An old VoiceStick with a single-app partition table | Also needs one USB erase and the four-piece flash above to get `ota_0`/`ota_1`. |

After the first success, **do not erase again for normal updates**. Normal updates keep settings; only `erase-flash` wipes Wi-Fi, pairing, etc.