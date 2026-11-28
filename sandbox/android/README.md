# Portable Mods Testing Sandbox — Android Build Guide

Builds the full C/C++20 `sandbox/` (`quake-movement`, `weighty-aim`, `free-aim`, `fpv-drone` / `libfpv`, Jolt Physics, SDL3, Dear ImGui) into an installable `arm64-v8a` Android `.apk` using OpenGL ES 3.0.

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
- **Touch controls & menu:** Always-reachable top-right `MENU` / `FPV` / `RESET` pills + virtual left stick, right look drag pad (or Mode-2 right gimbal in FPV), and thumb action buttons. Built through `TouchInputAdapter` for drop-in integration with `mods/touch-controls/`.
- **Gyroscope aiming:** Uses SDL3's `SDL_SENSOR_GYRO` / `SDL_SENSOR_ACCEL` remapped to landscape orientation (`SensorDisplayOrientation`) and feeds directly into `weighty-aim` GyroWiki. Enable via `MENU -> Sandbox -> Gyro Aim Mode`.
