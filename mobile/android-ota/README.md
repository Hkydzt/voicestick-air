# VoiceStick OTA (Android)

Minimal Android BLE firmware updater for VoiceStick (Protocol OTA v1).

## Build
1. Install Android SDK Platform 35 + Build Tools 35.0.0 (or open in Android Studio).
2. From this directory:
   ```
   gradle assembleDebug
   ```
   or `gradlew assembleDebug` after generating a wrapper.
3. Install `app/build/outputs/apk/debug/app-debug.apk`.

## Use
1. On the device: hold the secondary button for 3 seconds to open the pairing window.
2. Open the app, grant Bluetooth permissions, tap **扫描设备** and select `VS-XXXX`.
3. Wait for "已授权".
4. Tap **选择固件**, choose the app-slot `voice_stick.bin` (not a merged full-flash image).
5. Tap **开始 OTA**; keep the phone near the device. When it reaches 100%, wait for reboot.

## Protocol
Implements `docs/protocol.md` BLE OTA v1:
- service `8f2f0b84-6e6f-4b23-88f7-3a3ceafc5100`
- `ota_rx` `...5104` / `ota_tx` `...5105`
- frames `0x20` begin, `0x21` data, `0x22` end, `0x23` abort; `0x30` state JSON
