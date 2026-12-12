# Portable Mods Testing Sandbox — Android Build Guide

Builds the full C/C++20 `sandbox/` (`quake-movement`, `weighty-aim`, `free-aim`, `pogo-action`, `fpv-drone` / `libfpv`, Jolt Physics, SDL3, Dear ImGui) into an installable `arm64-v8a` Android `.apk` using OpenGL ES 3.0.

## Prerequisites

1. **Submodules initialized:**
   ```powershell
   git submodule update --init
   git -C mods/fpv-drone/vendor/libfpv submodule update --init
   ```
2. **JDK 17+** (`JAVA_HOME` pointing to your JDK 17 installation, e.g. `C:\Program Files\Java\jdk-17`).
3. **Android SDK + NDK + CMake (>= 3.24):**
   - Android SDK Platform `android-35` (`platforms;android-35`)
   - Android SDK Build-Tools (`build-tools;35.0.0`)
   - Android NDK (`ndk;28.2.13676358` or `ndk;27.2.12479018`)
   - Android SDK CMake `>= 3.24` (e.g. `cmake;3.31.1`)
   - Android Platform-Tools (`platform-tools` for `adb`)
   - Set `ANDROID_HOME` (or create `sandbox/android/local.properties` with `sdk.dir=C\:\\Users\\<user>\\AppData\\Local\\Android\\Sdk`).

### Quick Command-Line Setup (without Android Studio)

```powershell
# Example installing Android Command-Line Tools into %LOCALAPPDATA%\Android\Sdk
$sdk = "$env:LOCALAPPDATA\Android\Sdk"
$env:ANDROID_HOME = $sdk
$env:JAVA_HOME = "C:\Program Files\Java\jdk-17"
# After extracting Android cmdline-tools to $sdk\cmdline-tools\latest:
& "$sdk\cmdline-tools\latest\bin\sdkmanager.bat" --licenses
& "$sdk\cmdline-tools\latest\bin\sdkmanager.bat" "platform-tools" "platforms;android-35" "build-tools;35.0.0" "ndk;28.2.13676358" "cmake;3.31.1"
```

## Build & Install Debug APK

```powershell
cd sandbox\android
$env:JAVA_HOME = "C:\Program Files\Java\jdk-17"
$env:ANDROID_HOME = "$env:LOCALAPPDATA\Android\Sdk"
.\gradlew.bat assembleDebug
```

Output APK path:
```text
sandbox\android\app\build\outputs\apk\debug\app-debug.apk
```

Install onto a USB-connected phone (with USB Debugging enabled):
```powershell
adb devices
adb install -r app\build\outputs\apk\debug\app-debug.apk
```

## Runtime Notes

- **Writable storage:** Settings (`sandbox_settings.ini`), CSV telemetry, and `libfpv` data are stored under `SDL_GetPrefPath("Kabosune", "PortableModsSandbox")` and auto-saved on app background/termination.
- **Touch controls & menu:** Driven by the pure-C11 [`mods/touch-controls`](../../mods/touch-controls/README.md) core through `TouchInputAdapter`: FPS **Two-Thumb** (floating move stick, look pad, drag-to-aim Fire, Jump/Crouch/ADS/Dash) or **Claw** preset, automatic **FPV Mode-2** dual gimbals (non-centering throttle, Arm, Flight Mode, Cam). Always-reachable `Reset` / [Pogo](../README.md#pogo-action-mode-p) (then `FPV`, then `FPS`) / `Menu` (or `Close`) pills (>= 48dp). While the Tuning Panel or libfpv overlay is open only the pills are claimed, so every other touch drives Dear ImGui. Preset, look sensitivity, scale (0.7-1.5), opacity (0.25-1.0), left-handed mirror and phone gyro aim live in `MENU -> Sandbox -> Touch Controls` and persist in `sandbox_settings.ini`.
- **Gyroscope aiming:** Uses SDL3's `SDL_SENSOR_GYRO` / `SDL_SENSOR_ACCEL` remapped to landscape orientation (`SensorDisplayOrientation`) and feeds directly into `weighty-aim` GyroWiki. Enable via `MENU -> Sandbox -> Gyro Mode` (or the `Phone Gyro Aim` toggle). The Android build defaults Gyro Space to `Local (Yaw)` (desktop defaults to `Player`); vertical is 75% of horizontal, and the full gyro settings set (acceleration presets, button mode, World space, calibration prompt, Advanced auto-calibrate/pause/smoothing/tightening/relax, live readouts under Advanced -> Diagnostics) persists in `sandbox_settings.ini`. World and Player space need the accelerometer; without one they fall back to local yaw and the panel says so. The Gyro Button binding is a gamepad input, so on a phone with no gamepad keep Gyro Button Mode on `Always On`. **Flick Stick** (default off) sits under the gyro settings in the same panel and persists in the same ini; it acts on a gamepad's right stick, so it only matters on Android with a controller attached (touch look keeps its swipe pad). The app is already edge-to-edge immersive fullscreen (`Theme.NoTitleBar.Fullscreen` + sticky immersive flags in `SandboxActivity`); the desktop `fullscreen` ini key has no effect on Android. Gyro Mode and Flick Stick on/off are written to the ini the moment they change (and everything is saved again on pause / terminate), so they come back on the next launch.
