<h3 align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/rr95-dark.webp">
    <img src="assets/rr95-light.webp" alt="RR95" width="240">
  </picture>
  <br>
  rr95 is an enhanced source port of <em>Road Rash for Windows 95</em>.
</h3>

<p align="center">
  <a href="https://github.com/xzyxzy/rr95/releases/latest"><img alt="Platform: Windows (x86)" src="https://img.shields.io/badge/platform-Windows%20(x86)-0078D4?style=flat-square&labelColor=30363d"></a>
  <a href="LICENSE"><img alt="License: AGPLv3" src="https://img.shields.io/badge/license-AGPLv3-8957e5?style=flat-square&labelColor=30363d"></a>
  <a href="https://github.com/xzyxzy/rr95/releases/latest"><img alt="Downloads" src="https://img.shields.io/github/downloads/xzyxzy/rr95/total?style=flat-square&label=downloads&color=2ea043&labelColor=30363d"></a>
  <a href="https://discord.gg/XzjT5M6E8y"><img alt="Discord" src="https://img.shields.io/discord/881470103357653042?style=flat-square&logo=discord&logoColor=white&label=discord&color=5865F2&labelColor=30363d"></a>
</p>

<p align="center">
  <a href="#features"><b>Features</b></a> ·
  <a href="#play"><b>Play</b></a> ·
  <a href="#online-play"><b>Online play</b></a> ·
  <a href="#roadmap"><b>Roadmap</b></a> ·
  <a href="#credits"><b>Credits</b></a>
</p>

## About

rr95 is a source port of the 1996 PC game that runs on modern Windows, Linux and Android using the files from your own copy.
It fixes long-standing bugs and adds widescreen racing at up to 120 FPS, modern controller support,
and more ways to customize your rider and your races.

**This fork, [rr95-android](https://github.com/YaminMahdi/rr95-android)**, adds the Android app, and internet and LAN races through
[Oldkid.net Online Play](https://github.com/Patrick-Working/okplay) (okplay) on Windows and Android. Online play
comes from [rr95-online](https://github.com/Patrick-Working/rr95-online). See [Online play](#online-play).

## Features

<p align="center">
  <img src="docs/images/features.png" alt="Feature screenshots coming soon" width="100%">
</p>

#### Look and sound

- **Display:** widescreen up to 32:9, any window size, borderless fullscreen on any monitor, upscaled menu art, sharp text, moving clouds like the 3DO, the Saturn sky and up to 120 FPS. Distant riders and traffic stay smooth and detailed. You can see up to twice as far down the road.
- **Sound:** choose PC MIDI, 3DO, PS1 or band songs for races, with optional HQ music and effects. Sound Mix has separate volume sliders for menu music, pedestrian voices and videos.
- **Video:** add restored bike showroom footage and play hi-res cutscenes from your copy of the 30th Anniversary Edition. No extra codecs needed.

#### Playing

- **Controls:** Xbox and PlayStation controllers work out of the box with the Anniversary layout, vibration and matching on-screen button prompts. Use the taunt button to rile up a nearby rival.
- **Touch:** on-screen steering stick, buttons or tilt control, with adjustable size, opacity, layout, auto-gas and vibration on Android.
- **Saves:** preview each Big Game career's rider, bike, level and cash when you save or load.
- **Online play:** race Mano-à-Mano over the internet or your LAN through [Oldkid.net Online Play](docs/ONLINE_PLAY.md), with smoother riders at internet delays. Built into the Android app, optional on Windows.
- **Gameplay:** choose colors for your biker and bike, then ride solo without a cop in sight or start behind 250 rivals itching for a fight. Beat them all to earn the *Crowd Control* achievement.

#### Fixes and setup

- **Fixes:** corrects original PC bugs in steering, leaning, Klub grudges and cop placement. It also restores the missing pedestrian sprites on The City's right fork.
- **Setup:** no disc needed, settings in a plain `rr95.ini`, and a menu to switch between the game's five languages.

## Play

rr95 does not include the game files. To play, use your own copy of either supported PC release:

- **Road Rash for Windows 95** (original 1996 CD-ROM)
- **Road Rash 30th Anniversary Edition** for Windows (GOG or Steam)

### Windows

1. Unzip the rr95 [release ZIP](https://github.com/xzyxzy/rr95/releases/latest) into its own folder, or [build rr95 from source](docs/BUILDING.md).
2. Run `rr95.exe`. It looks for your game files and asks you to choose their folder if it cannot find them.

### Linux and Steam Deck

Desktop Linux and Steam Deck use the same `rr95-linux-x64.tar.gz` archive. If you have the source, [build the archive on Linux](docs/BUILDING_LINUX.md).

On Steam Deck, switch to Desktop Mode first. Extract the archive where you want to keep rr95. Leave the executable, libraries and `rr95data` together.

- **Desktop Linux** - Run `./rr95/rr95` from the folder where you extracted the archive.
- **Steam Deck** - In Steam, choose **Add a Game > Add a Non-Steam Game**, browse to `rr95/rr95` and add it. Leave Proton off. Return to Gaming Mode and open rr95 under **Library > Non-Steam**.

If rr95 cannot find Road Rash, use `--data-dir "/path/to/Road Rash"` in Steam's **Launch Options** or after the desktop command. Use the full path to the folder containing `DATA`, `IMAGES`, `AUDIO` and `TEXT`.

### Android

rr95 runs on Android 7.0 (API 24) or newer on 64-bit devices: `arm64-v8a` for phones and tablets, and `x86_64` for emulators, ChromeOS and Intel tablets. It needs OpenGL ES 2.0, and the app ID is `com.mlab.road.rash`.

#### Build Android APKs

Install Android Studio, Android SDK Platform 36 and Python 3.11.4 or newer. On Linux and macOS, also install CMake 3.24 or newer, Ninja and `curl`. From the repository root, run setup once and build a release APK.

```bash
python3 scripts/setup_android.py
./build.sh --release
```

On Windows, use `python` for setup. Run `./build.sh` in Git Bash or use `python scripts/build_android.py` with the same flags in PowerShell.

To bundle your own game files, put the complete `AUDIO`, `DATA`, `IMAGES` and `TEXT` folders directly under `assets/data/`. The build leaves those folders in place.

| Command | Result |
|---|---|
| `./build.sh --release` | Builds a release APK. Includes game files if all four folders are present. |
| `./build.sh --both` | Builds two release APKs, one with game files and one without. Requires all four folders. |
| `./build.sh --with-data` | Builds a release APK with game files. Fails if any folder is missing. |
| `./build.sh --without-data` | Builds a release APK without game files, even when all four folders are present. |
| `./build.sh --debug` | Builds a debug APK using the same folder detection as `--release`. |

**Paired releases** from `--both` are saved in `build/releases/`.

- `Road_Rash_v1.2.0-release.apk` includes your game files.
- `Road_Rash_v1.2.0-no-game-files.apk` asks for game files on a fresh install.

**Single builds** go to `android/app/build/outputs/apk/release/` or `android/app/build/outputs/apk/debug/`. Single release builds use the same filename with or without game files, so use `--both` to keep both versions.

By default, each APK supports both `arm64-v8a` and `x86_64`. Add `--abis arm64-v8a` to build for ARM64 only. See the [Android build guide](docs/BUILDING_ANDROID.md) for SDK setup, signing and testing.

#### Install

1. Copy the APK to your device and open it. Allow your file manager or browser to install unknown apps if Android asks. With USB debugging enabled, run `adb install -r path/to/your.apk` using the APK path printed by the build script.
2. Open **Road Rash**. If the APK was built with your game files in `assets/data`, the first start copies them into private storage and opens the game without showing the file screen. Otherwise, add your game files as described below and tap **Play**. From then on, opening Road Rash starts the game right away.
3. To return to the file screen, touch and hold the Road Rash icon and choose **Game files** (Android 7.1 or newer).

Release builds are signed with your computer's debug key at `~/.android/debug.keystore` (`%USERPROFILE%\.android\debug.keystore` on Windows) unless you set up your own key. To sign with your own key, keep its `.jks` file in the project folder, for example `rr95-release.jks`, and point `storeFile` in `android/keystore.properties` to it as described in the [build guide](docs/BUILDING_ANDROID.md#sign-with-your-own-key). The key and properties files are ignored by Git; never commit them. Keep that key to install updates over an older build. Earlier test builds used the app ID `io.github.yaminmahdi.rr95`; the renamed app installs separately and cannot see files, settings or saves from that build.

#### Add your game files

If your APK was built with `assets/data`, its game files are copied into private storage automatically on the first start, so the file screen never appears. To replace them or add optional media later, touch and hold the Road Rash icon and choose **Game files** (Android 7.1 or newer).

To build an APK that carries the game, put complete `DATA`, `IMAGES`, `AUDIO` and `TEXT` folders in `assets/data` before building. Without them, open Road Rash and use one of these methods:

- **Choose folder** - Select your Road Rash folder, the one that contains `DATA`, `IMAGES`, `AUDIO` and `TEXT`. It may be inside another folder, such as `Downloads` or an extracted archive. File and folder names are not case-sensitive.
- **Choose ZIP or CD image** - Select a ZIP of that folder, or an `.iso` or `.bin` image of the 1996 CD. A `.bin` image must be a raw 2352-byte-per-sector image, not a `.cue` sheet.
- **USB** - Connect the device to a computer and turn on file transfer (MTP). Copy the `DATA`, `IMAGES`, `AUDIO` and `TEXT` folders to `Android/data/com.mlab.road.rash/files/RoadRash` on the device. The app shows the same path. Recent Android versions refuse `adb push` into this folder, so use MTP or the buttons above. rr95 plays directly from this folder, so keep it.

Both buttons copy the files into the app's private storage, check the copy and leave your originals untouched. Keep a backup of your originals. You can cancel an import; a partial copy is discarded and your previous import stays in place. rr95 needs the following files and folders before it will start:

| Folder | Required to start |
|---|---|
| `DATA/` | `GLOBAL.RSC`, `FAMILIES.RSC`, `BIKESPEC.RSC`, `PALETTE.RAW`, plus the rest of the original `DATA` files |
| `IMAGES/` | `SPLASH.RRI`, `MAIN.RRI`, `MATTE.BOB`, plus the rest of `IMAGES` |
| `AUDIO/` | `MUSIC/` and `EFFECTS/`, with their files |
| `TEXT/` | `ENU.DLL`, `BADLOC.DLL`, `FUTB.DLL`, `FUTD.DLL`, `FUTR.DLL`, plus the rest of `TEXT` |

Those are only the files rr95 checks before starting, so copy the complete original folders to keep every track, bike, sound and text. The import buttons also accept a folder or ZIP containing an `rr95data` folder with optional media, such as upscaled menu art or high-quality music and sound effects. If you import only extras, rr95 adds them and still asks for the game. Import extras again whenever you want to add more.

#### Storage, settings and updates

- rr95 keeps imported game files, including files packed into the APK, in private app storage. Once an import finishes, you can remove the original folder, ZIP or image from your device. To replace imported files later, choose **Game files** and import the new copy; the current copy stays until the new one is complete.
- A first start with bundled game files needs enough free space for the unpacked files plus some temporary headroom. The first launch takes longer while the files are copied; later starts open the game directly.
- The optional USB folder stays at `Android/data/com.mlab.road.rash/files/RoadRash`. Android deletes it when you uninstall rr95.
- Settings, saves and optional media live in private app storage. `rr95.ini` holds the settings; change them in the game's menus, because you cannot edit the file from a file manager. Uninstalling rr95 deletes its game files, settings and saves.
- The app's only permissions are vibration, network access (for online and LAN races) and Wi-Fi broadcasts (to find LAN races). It needs no storage permission because it uses Android's file picker and its own folders.
- Each game start writes `rr95.log` next to the `RoadRash` folder, at `Android/data/com.mlab.road.rash/files/rr95.log`. It replaces the previous log. Include it when reporting a problem.

#### Touch controls

- **Steering:** with the default stick, put your thumb on the left side of the screen and a stick appears under it. Push it to the outer ring to lean. If you fall off, the stick walks you back to your bike. Two on-screen arrows and tilt steering are also available.
- **Buttons:** gas, brake, punch, kick, backhand, nitro and taunt are on the right. You can slide from gas to an attack and keep the throttle open. **Get Off** appears when you stop. Pause is in the top corner.
- **Menus:** a D-pad sits beside the menu on the left, with **OK** and **Back** on the right, so you can move through the menus like on a controller. Hold a direction to keep stepping, or slide your thumb around the D-pad to change direction. You can still tap menu items directly. The top-left **Exit** button asks for confirmation. Choose **Cancel** to keep playing. The left-handed layout swaps the two sides.
- **Options:** pause a race and tap **Controls**, or tap the round button at the top right of a menu. Choose the stick, two buttons or tilt for steering, and set the steering sensitivity. You can also turn on automatic gas or the left-handed layout, change the size and opacity, turn off vibration, and drag each button to a new place with **Move Buttons**.

Controllers and keyboards still work. By default, the touch controls hide while you use one and come back when you touch the screen.

#### Display and video

Races run at up to 120 FPS, fill the screen edge to edge on phone shapes up to 21:9, and draw around display cutouts while the system bars stay hidden. rr95 asks Android for the display mode closest to 120 Hz at the current resolution. For smoother racing on a slower device, choose 480p in the display settings. Menus keep the original 4:3 art between blurred sides unless you add the optional widescreen menu art.

Android cannot play the MP4 videos from the 30th Anniversary Edition or the restored showroom videos. It plays the original AVI videos if your copy has them.

See the [settings guide](docs/SETTINGS.md) for options and their defaults.

## Online play

rr95 races Mano-à-Mano over the internet ("Oldkid.net Online") or your LAN ("Oldkid.net LAN") through
[okplay](https://github.com/Patrick-Working/okplay). Windows and Android use different parts of it:

| | Windows | Android |
|---|---|---|
| okplay part | `okplay.dll`, a separate file beside `rr95.exe` | [`oknative`](https://github.com/Patrick-Working/okplay/tree/main/oknative), okplay's code for native games, built into the app |
| Setup | [steps below](#online-play-on-windows) | none |
| Update okplay | replace `okplay.dll` | install a newer APK |
| Races with | rr95 on Windows, and the Steam/GOG edition and 1996 CD release with okplay's `wsock32.dll` | other Android devices |

Both have okplay's Road Rash netcode fixes, race passwords and the relay for players who can't connect directly.
Phones and PCs have separate race lists, so they don't see each other's online races.

### Online play on Android

Choose **Mano-à-Mano > Host** or **Join**, then **Oldkid.net Online** or **Oldkid.net LAN**. All players need an
APK with online play (1.1.0 or newer). [Online play on Android](docs/ONLINE_PLAY.md#on-android) explains how phones
connect, what other players can see and how to use your own room server.

The app contains [`third_party/oknative`](third_party/oknative/README.md) (room list, direct connections and relay),
[ENet](third_party/enet) (transport) and [`third_party/okplay`](third_party/okplay) (netcode fixes);
`src/online` connects them to the game.

### Online play on Windows

rr95 doesn't contain `okplay.dll`: it loads the file from its own folder when online play is on, so a newer
`okplay.dll` (server changes, netcode fixes) needs no new rr95 build. Without it, rr95 plays the original game's
network modes.

**1. Build rr95 with okplay.** Follow [Build rr95 on Windows](docs/BUILDING.md), but take the source from
[this fork](https://github.com/YaminMahdi/rr95-android) (`git clone https://github.com/YaminMahdi/rr95-android.git`) and add
`--with-okplay` to the build:

```powershell
python scripts/setup_tools.py
python scripts/build.py --config Release --with-okplay
```

That also downloads the pinned `okplay.dll` from [okplay's GitHub release](https://github.com/Patrick-Working/okplay/releases),
checks its SHA-256 and puts it beside `build\release\bin\rr95.exe` (`python scripts/get_okplay.py` does just
that step). That's all - see step 4.

**2. Or get `okplay.dll` yourself.** Any okplay with the game API works (okplay v0.8.9 / okplay.dll 0.3.17 or newer):

- the newest on its own: [okplay.dll](https://github.com/Patrick-Working/okplay/releases/latest/download/okplay.dll),
- in the [oldkid.net](https://oldkid.net/aoe2net/) download's `rr95` folder, or
- build it: install [MSYS2](https://www.msys2.org/), then in an **MSYS2 MINGW32** shell:

  ```sh
  pacman -S --needed git mingw-w64-i686-gcc mingw-w64-i686-binutils
  git clone https://github.com/Patrick-Working/okplay.git
  cd okplay
  bash env.sh                              # shows what it found
  bash okplay/wsock/build_okplay_dll.sh    # makes okplay/wsock/bin/okplay/okplay.dll
  ```

**3. Put it beside rr95.** Copy `okplay.dll` into the folder with `rr95.exe`. An `okplay.ini` beside it is
optional (every setting has a default); okplay's settings are listed in [docs/ONLINE_PLAY.md](docs/ONLINE_PLAY.md).

**4. Race.** With `okplay.dll` there, online play is on: **Mano-à-Mano > Host** or **Join** shows **Oldkid.net
Online** and **Oldkid.net LAN** (**Restroom > Options > Online Play > Original** switches it off). Hosts can set
a password; everything is typed in the game, with keyboard or controller. More in
[docs/ONLINE_PLAY.md](docs/ONLINE_PLAY.md).

You can race players of the Steam/GOG edition and the 1996 CD release who use okplay's `wsock32.dll`.

## Roadmap

Windows builds default to 32-bit. You can also build for [Windows x64](docs/X64_PORT.md), [Linux](docs/BUILDING_LINUX.md) and [Android](docs/BUILDING_ANDROID.md). A PS Vita port is planned.

Follow what we're working on next on the **[RR95 roadmap board](https://github.com/users/xzyxzy/projects/2)**.

## Credits

### Contributors

- **xzy** ([@xzyxzy](https://github.com/xzyxzy))
- **peemosa** ([@peemosa](https://github.com/peemosa))

### Thanks

- **Maarten**, for convincing us to decompile instead of port, consulting and providing reviews

### Built on

- The game source comes from the [rr95decomp](https://github.com/xzyxzy/rr95decomp/tree/main/src) decompilation,
  verified against the retail executable with [reccmp](https://github.com/isledecomp/reccmp).
- Online play uses [okplay](https://github.com/Patrick-Working/okplay): `okplay.dll` on Windows, and `oknative` and the
  Road Rash netcode fixes in the Android app, over [ENet](http://enet.bespin.org/).

## License

rr95 is licensed under the [GNU Affero General Public License v3.0](LICENSE) (AGPLv3).
The bundled JPEG code retains the [Independent JPEG Group's license and notices](src/game/jpeg/README), and the bundled [dr_mp3](third_party/dr_mp3/LICENSE.txt) code retains its own notice. The Android app also contains [ENet](third_party/enet/LICENSE) and [oknative](third_party/oknative/LICENSE) (MIT) and [okplay's Road Rash netcode fixes](third_party/okplay/LICENSE) (LGPL 2.1 or later). The Liberation fonts in `assets/rr95data/FONTS` keep their [SIL Open Font License](assets/rr95data/FONTS/LICENSE-Liberation.txt).

Android builds and Linux builds with FluidSynth include `GM.sf2`. The bank carries the notice "Copyright 1996 Roland Corporation U.S."

<sub>Road Rash is a trademark of Electronic Arts. rr95 is not affiliated with or endorsed by Electronic Arts.</sub>
