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
  <a href="#roadmap"><b>Roadmap</b></a> ·
  <a href="#credits"><b>Credits</b></a>
</p>

## About

rr95 is a source port of the 1996 PC game that runs on modern Windows, Linux and Android using the files from your own copy.
It fixes long-standing bugs and adds widescreen racing at up to 120 FPS, modern controller support,
and more ways to customize your rider and your races.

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
- **Saves:** preview each Big Game career's rider, bike, level and cash when you save or load.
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

rr95 needs Android 7.0 or newer and a 64-bit ARM or x86 device. The app does not include the game.

1. Copy the rr95 APK to your device, open it and allow the install if Android asks. If you have the source, [build the APK](docs/BUILDING_ANDROID.md).
2. Open rr95 and add your game files in one of these ways:
   - **Choose folder** - Pick your Road Rash folder, the one that contains `DATA`, `IMAGES`, `AUDIO` and `TEXT`.
   - **Choose ZIP or CD image** - Pick a ZIP of that folder, or an `.iso` or `.bin` image of the 1996 CD.
   - **USB** - Connect the device to a computer and turn on file transfer (MTP). Copy everything in your Road Rash folder to the folder shown in the app, `Android/data/io.github.yaminmahdi.rr95/files/RoadRash`. Recent Android versions refuse `adb push` into this folder, so use MTP or the buttons above.
3. Tap **Play**. From then on, rr95 starts the game right away.

The two buttons copy the files into the app. Keep a backup of your originals. After a USB copy, rr95 plays from that folder, so keep it. To change the files later, hold the rr95 icon and tap **Game files** (Android 7.1 or newer). The buttons also accept a folder or ZIP that contains an `rr95data` folder with optional media. Uninstalling rr95 deletes the game files, settings and saves from the device.

Change settings in the game's menus. On Android, `rr95.ini` is in the app's private storage, where you cannot edit it.

#### Touch controls

- **Steering:** put your thumb on the left side of the screen and a stick appears under it. Push it to the outer ring to lean. If you fall off, the stick walks you back to your bike.
- **Buttons:** gas, brake, punch, kick, backhand, nitro and taunt are on the right. You can slide from gas to an attack and keep the throttle open. **Get Off** appears when you stop. Pause is in the top corner.
- **Options:** pause a race and tap **Controls**, or tap the round button at the top right of a menu. Choose the stick, two buttons or tilt for steering, and set the steering sensitivity. You can also turn on automatic gas or the left-handed layout, change the size and opacity, turn off vibration, and drag each button to a new place with **Move Buttons**.

Controllers and keyboards still work. The touch controls hide when you use one and return when you touch the screen.

#### Screen and videos

Races widen the view to fill phone screens up to 21:9. For smoother racing on a slower device, choose 480p in the display settings. Menus keep the original 4:3 art between blurred sides, unless you add the optional widescreen menu art.

Android cannot play the MP4 videos from the 30th Anniversary Edition or the restored showroom videos. It plays the original AVI videos if your copy has them.

See the [settings guide](docs/SETTINGS.md) for options and their defaults.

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

## License

rr95 is licensed under the [GNU Affero General Public License v3.0](LICENSE) (AGPLv3).
The bundled JPEG code retains the [Independent JPEG Group's license and notices](src/game/jpeg/README), and the bundled [dr_mp3](third_party/dr_mp3/LICENSE.txt) code retains its own notice. The Liberation fonts in `assets/rr95data/FONTS` keep their [SIL Open Font License](assets/rr95data/FONTS/LICENSE-Liberation.txt).

Android builds and Linux builds with FluidSynth include `GM.sf2`. The bank carries the notice "Copyright 1996 Roland Corporation U.S."

<sub>Road Rash is a trademark of Electronic Arts. rr95 is not affiliated with or endorsed by Electronic Arts.</sub>
