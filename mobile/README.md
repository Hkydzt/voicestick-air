# Mobile

## Android OTA app

Source: `android-ota/`  
Built test APK: `../dist/VoiceStickOTA-1.0-debug.apk`

Minimal BLE OTA v1 updater for VoiceStick. It does **not** need Wi-Fi: the phone writes the app-slot firmware over BLE. Use the app-slot `voice_stick.bin`, not a merged full-flash image.

Build:

```powershell
$env:ANDROID_HOME='C:\Android\sdk'
.gradle-8.9\bin\gradle.bat assembleDebug --no-daemon
```

Run: install `app/build/outputs/apk/debug/app-debug.apk` on Android 6+.
