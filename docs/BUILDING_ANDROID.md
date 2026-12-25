# Build rr95 for Android

You can build the APK on Windows, Linux or macOS.

1. Install [Android Studio](https://developer.android.com/studio) and Python 3.11.4 or newer. In Android Studio's SDK Manager, install Android SDK Platform 36. On Linux and macOS, also install CMake 3.24+, Ninja and `curl`.
2. Open a terminal in the rr95 source folder and download the other dependencies. You only need to do this once.

   ```bash
   python scripts/setup_android.py
   ```

3. Build the APK.

   ```bash
   python scripts/build_android.py
   ```

On Linux and macOS, the command may be `python3`. The script prints the path of each APK when it finishes. The release APK is `android/app/build/outputs/apk/release/app-release.apk`. [Install it](#install) and [add your game files](../README.md#android).

The first build takes longer because Gradle downloads its own files. If NDK 28.2.13676358 is missing, Gradle downloads it into your Android SDK. You must have accepted the SDK licenses.

<details>
<summary>Build without Android Studio</summary>

Install JDK 17 or newer and an Android SDK with Platform 36. Set `JAVA_HOME` to the JDK and `ANDROID_HOME` to the SDK.

Also set them if the script cannot find Android Studio or its SDK. On Linux, it only looks for Android Studio in `/opt/android-studio`.

</details>

## Where files are stored

These downloads and caches stay in the `.tools` folder inside the source folder:

| Folder | Contents |
|---|---|
| `.tools/downloads` | Downloaded archives |
| `.tools/android` | SDL3, FluidSynth, liblzma and GCE-Math |
| `.tools/cmake`, `.tools/ninja` | CMake and Ninja, on Windows only |
| `.tools/gradle-home` | Gradle, its plugins and its caches |
| `.tools/tmp` | Temporary files |

Build output goes into the `android` folder, mostly `android/app/build` and `android/app/.cxx`. The script also writes `android/local.properties`. Git ignores all of these.

The JDK, the Android SDK and the NDK stay where they are installed. The Android build tools keep the debug key in the `.android` folder in your home folder.

## Debug and release builds

A release build is the default. For a debug build, name the Gradle task:

```bash
python scripts/build_android.py assembleDebug
```

The APK is `android/app/build/outputs/apk/debug/app-debug.apk`. The native code is optimized in both builds. Only the debug build accepts [test arguments](#test-arguments). To build both, use `assembleDebug assembleRelease`.

The script passes other options to Gradle, such as `--stacktrace`. Use `--jobs 2` to limit how many Gradle workers run at once.

## Build one ABI

An ABI is a processor type. The APK holds `arm64-v8a` for phones and tablets, and `x86_64` for the emulator, ChromeOS and Intel tablets. To build faster, choose one:

```bash
python scripts/build_android.py assembleDebug --abis arm64-v8a
```

32-bit ABIs are not supported.

## Sign with your own key

Without your own key, release builds are signed with your computer's debug key. They install and run, but each computer has a different debug key. Android only updates an app when the new APK has the same key. Use your own key for any APK you share.

1. Create a key with `keytool` from the JDK. Keep the file outside the source folder and make a backup.

   ```bash
   keytool -genkeypair -keystore rr95-release.jks -alias rr95 -keyalg RSA -keysize 4096 -validity 10000
   ```

2. Create `android/keystore.properties`. `keytool` asks for one password, so use it for both password lines. Use forward slashes in the path, on Windows too. A relative path starts at the `android` folder.

   ```properties
   storeFile=/path/to/rr95-release.jks
   storePassword=your password
   keyAlias=rr95
   keyPassword=your password
   ```

3. Build the release APK again.

Git ignores `android/keystore.properties`, and `.jks` and `.keystore` files inside `android`. Never commit any of them.

<a id="install"></a>
## Install with adb

`adb` is in the SDK's `platform-tools` folder. Turn on USB debugging on the device, connect it and run:

```bash
adb install -r android/app/build/outputs/apk/release/app-release.apk
```

Debug and release builds are the same app to Android, so one replaces the other. If the signing keys differ, the install fails until you uninstall rr95. Uninstalling also deletes the game files, settings and saves on the device.

<a id="test-arguments"></a>
## Pass test arguments

A debug build takes rr95's command line options from the `arguments` string array of `LauncherActivity`. Add your game files first. Separate the arguments with commas:

```bash
adb shell am start -S -n io.github.yaminmahdi.rr95/.LauncherActivity --esa arguments --autopilot,--race-speed,4
```

`-S` stops a running game first, because the arguments only apply when the game starts. The options are listed in `usage()` in `src/app/main.c`. An argument that contains a comma does not work here, so `--touch` cannot be used. Use `adb shell input tap` or `adb shell input swipe` to test touches.

Release builds ignore the arguments.

## Find the log

Both builds write `rr95.log`, next to the `RoadRash` folder that the app shows. Each start replaces the old log.

```bash
adb pull /sdcard/Android/data/io.github.yaminmahdi.rr95/files/rr95.log
```

You can also copy it over USB with file transfer (MTP). For more detail in a debug build, pass `--trace`. If adding the game files fails, the reason is in Android's own log:

```bash
adb logcat -s rr95
```

## Test file imports on a computer

Run the JVM tests from the source folder with the same SDK and JDK you use to build the app.

```bash
python scripts/build_android.py testDebugUnitTest
```

The tests use generated folders, ZIPs and CD images. They cover incomplete copies, cancellation and recovery without requiring a phone or any game files.

## Test the touch code on a computer

Two tests cover the touch controls. They need no Android device and no game files. `touch_core` checks the layout, the fingers and the steering. `touch_controls` checks the options, the drawing and what the game receives.

**Linux:** Install the [requirements for a local build](BUILDING_LINUX.md), then run:

```bash
cmake -S . -B build/linux -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/linux --target rr95_touch_core_tests rr95_touch_controls_tests
ctest --test-dir build/linux --output-on-failure -R "^touch_"
```

`touch_controls` needs a display. Without one, put `SDL_VIDEODRIVER=offscreen` before `ctest`.

**Windows:** Run the [normal build](BUILDING.md). It runs every test, including these two.
