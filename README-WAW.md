[![Latest release](https://img.shields.io/github/v/release/yassinsolim/waw-recomp?label=release)](https://github.com/yassinsolim/waw-recomp/releases/latest) [![Downloads](https://img.shields.io/github/downloads/yassinsolim/waw-recomp/total?label=downloads)](https://github.com/yassinsolim/waw-recomp/releases) [![Join our Discord](https://img.shields.io/badge/Discord-join%20our%20server-5865F2?logo=discord&logoColor=white)](https://yassin.app/discord) **Help, news and requests: [join our Discord](https://yassin.app/discord).**

# WaW Recompiled: Call of Duty: World at War on Android
[![World at War running natively on an AYN Thor: the opening of Semper Fi](docs/media/waw-cutscene.avif)](https://github.com/yassinsolim/waw-recomp/releases/latest)

*Recorded on an AYN Thor, played from the author's own disc: the opening of Semper Fi, 119 FPS on average (the app's own counter, top left).*

A native Android port of *Call of Duty: World at War*, recompiled from
**your own Xbox 360 disc**: the campaign, Nazi Zombies and the multiplayer
with bots in one app. It is not an emulator and nothing is streamed: the
console's code is translated ahead of time by
[XenonRecomp](https://github.com/hedge-dev/XenonRecomp) and compiled for your
device, with a small runtime standing in for the console (Vulkan graphics,
audio, controllers). It is a first release and the least played of the
ports: **read [Known limits](#known-limits) before you start**.

> **Unofficial fan project.** Not affiliated with or endorsed by Activision,
> Treyarch or Microsoft. This repository contains no game data, no
> executables and no code made from them. You bring your own disc image;
> everything built from it stays on your own devices. **Never upload or share
> the game code package, the extracted files or the generated code**: they
> contain the game.

**If it runs well for you, a star on GitHub helps others find it.** Questions, device reports and news: [our Discord](https://yassin.app/discord).

Other games: [Modern Warfare 3](https://github.com/yassinsolim/mw3-recomp)
(also builds for Windows) · [Modern Warfare 2](https://github.com/yassinsolim/mw2-recomp) ·
[Call of Duty 4](https://github.com/yassinsolim/cod4-recomp) ·
[Advanced Warfare](https://github.com/yassinsolim/aw-recomp) ·
[Black Ops III](https://github.com/yassinsolim/bo3-recomp) ·
[Black Ops](https://github.com/yassinsolim/bo1-recomp) ·
[Ghosts](https://github.com/yassinsolim/ghosts-recomp)

**Supported devices** (tested = run by the project; nothing else is):

| Device | Chip, GPU | Android | Tested | Measured FPS in World at War |
|---|---|---|---|---|
| AYN Thor (120 Hz) | Snapdragon 8 Gen 2, Adreno 740 | 13 | **yes** | 103 to 118 |
| Retroid Pocket Flip 2 (60 Hz) | Snapdragon 865, Adreno 650 | 13 | **yes** | 57 to 60 |
| Any other Snapdragon | Adreno 6xx, 7xx, 8xx | 10 or later | no | none measured |
| Skyth K56 (60 Hz) | Unisoc T620, Mali-G57 MC1 | 14 | **yes, slow** | 16 in Semper Fi, 18 in a System Link match with six bots (Automatic); 8 with Best looking |
| Other Mali, Xclipse, PowerVR | not measured with this game; Mali-G52, G72, G76 and older not supported | 10 or later | no | none measured |

## Quick start

No PC is needed. You need your own *Call of Duty: World at War* disc as an
`.iso` file, on the device (the Downloads folder is fine) or on its SD card.

1. **Install the app** from [Releases](https://github.com/yassinsolim/waw-recomp/releases/latest)
   and open it. It opens on **Set up the game**.
2. **Pick your disc image.** An `.iso` in Downloads or on the SD card is
   usually found by itself: tap **USE THIS FILE**. Otherwise tap **CHOOSE
   THE .ISO FILE** and tap it. The app checks that it is the right game, and
   only reads it.
3. **Build the game.** Tap **BUILD THE GAME** and wait. The campaign (with
   Nazi Zombies) and the multiplayer are built together. The first time,
   Android asks to allow notifications and to install the app's build tools:
   the screen says what to tap. Keep the charger in; you can leave the app,
   and a notification shows how far it is.
4. **Play.** Tap **Continue without DLC** (map packs are not supported in
   this game yet), then **PLAY** for the campaign. **NAZI ZOMBIES**,
   **MULTIPLAYER** and **BOTS** are entries of their own on the app's start
   screen.

The app updates itself. If an update needs the game built again, the app
does it by itself in the background, or the large button says **UPDATE THE
GAME**; no disc image is asked for again.

Once the game is built you can uninstall **CoD recompilation build tools**
in Android Settings to save space. All the ports share it: uninstall it only
when none of them is building.

**If it runs well for you, a star on GitHub helps others find it.** Nothing is locked behind it. Questions, device reports and news: [our Discord](https://yassin.app/discord).

## Official downloads

- The only official APKs are on this project's [GitHub releases page](https://github.com/yassinsolim/waw-recomp/releases).
- APKs re-uploaded elsewhere (file hosts, Reddit, Discord mirrors) are not ours. They may be modified or out of date, so we can't help with problems they cause.
- The game is never provided. Build it from your own disc image, dumped from a disc you own. We don't link to download sites, and we can't help with downloaded copies.
- Reporting a problem: [open an issue](https://github.com/yassinsolim/waw-recomp/issues/new/choose) and attach the log (LOG -> SHARE in the app).
- Help, news and requests: our Discord [yassin.app/discord](https://yassin.app/discord). For bugs, attach your log (LOG -> SHARE).
- Privacy: this app sends nothing about you or your phone anywhere. The anonymous performance reports the other ports can send are not in this one yet ([PRIVACY.md](PRIVACY.md)).

## FAQ

**Where is Nazi Zombies?** On the app's start screen: **NAZI ZOMBIES**
starts Nacht der Untoten, the map on the disc, straight away. On a console
it appears at the end of Mission Select only once the campaign is finished;
the entry does not touch your campaign progress.

**Can two play Zombies together?** On one device, in split screen: in the
game choose **Cooperative**, **Split-Screen**, let the second controller
press A to join, and set **Game Mode** to Nazi Zombies. The game lists that
mode only once the campaign is finished, as the console does. Two devices in
one game have not been tried: see [Known limits](#known-limits).

**Is multiplayer included?** Yes: one build makes the campaign and the
multiplayer. **MULTIPLAYER** starts it; tap **BOTS** first and choose how
many, then host a **System Link** game. Bots join only matches your device
hosts.

**Where's my .iso?** The app contains no game and downloads none. The `.iso`
is the copy you made of your own Xbox 360 disc. Put it on the device, in
Downloads or on the SD card, and keep it there: the game reads it every time
you play. If the app says a file is another game or a version it does not
support, it is not the disc this app is for (see
[What you need](#what-you-need)).

**It's slow, or the screen is black.** Open the app, tap **LOG**, then
**SHARE**, and choose **Share the log file**. Then tap **REPORT A PROBLEM**
(or [open an issue](https://github.com/yassinsolim/waw-recomp/issues/new/choose))
and attach that file. See [Known limits](#known-limits) and
[Troubleshooting](#troubleshooting).

## What you need

- **Your own *Call of Duty: World at War* Xbox 360 disc as an `.iso`**
  (7.8 GB; 7,835,492,352 bytes for the disc this was made with).
- **The version:** the USA/Europe disc of 2008, as it is on the disc (no
  title update). Its two executables are checked by their SHA-256
  (`default.xex` `a2ab3112…`, `default_mp.xex` `d0559721…`); any other disc
  is refused rather than built wrong. Other regions' discs and the Platinum
  Hits pressing were not tried: if yours is refused, tell us which it is.
- **How to dump it.** Normal PC disc drives can't read Xbox 360 discs. The
  two ways that give a whole `.iso`: a console you have modified yourself,
  copying the disc to a USB drive; or a PC drive with firmware that reads
  Xbox 360 discs. Either way the result is one `.iso` file of the whole
  disc. A folder of files extracted from the disc works as well, but can
  only be copied into the app (6.8 GB). We can't help with getting an
  image any other way.
- **An Android 10 or newer device with a Snapdragon 865 or better**, 8 GB of
  RAM recommended. Tested: AYN Thor (Snapdragon 8 Gen 2) and Retroid Pocket
  Flip 2 (Snapdragon 865). On the project's own Mali phone (a Skyth K56,
  Mali-G57 MC1) it sets up and plays at about 16 to 18 FPS (Known
  limits); Mali-G52, G72, G76 and older are refused at start-up.
- **About 8 GB free** for the disc image, on the device or an SD card, plus
  about 1 GB on the device's own storage while the game is built. The game
  plays from the image where it is and copies nothing but its two
  executables (10 MB).
- **Languages.** The app follows the phone's language: English, Spanish,
  Portuguese (Brazil), French, German, Italian, Russian, Polish, Turkish,
  Arabic, Simplified Chinese, Japanese, Korean and Indonesian. The game's
  own text and voices are the disc's. The translations of this app's own
  entries were read for sense, not by native speakers.

## What works

Measured on 28 and 29 November 2026 on an AYN Thor (Snapdragon 8 Gen 2,
120 Hz) and a Retroid Pocket Flip 2 (Snapdragon 865, 60 Hz) with the app's
defaults and the bundled Turnip driver. Other hardware is untested. Every
row is a run of a few minutes; where a row says "scripted", a script held
the controller.

| | | Measured |
|---|---|---|
| Campaign: New Game from the menus, Semper Fi (the briefing, the camp, the rescue, the village fight) | ✅ | Flip 2: 59.4 FPS in play, 96.7% of frames on time. Thor: 116.5 FPS over five runs, 4 to 8% of the time under 108; the village fight is the slowest part |
| Campaign: checkpoints and Resume Game | ✅ | Flip 2 (scripted): Semper Fi to its first autosave in the village, the app closed, a Nazi Zombies match, the app closed, then Resume Game: the player stands where the autosave was made. Again with the release-signed app and the game built on the device, on both: the checkpoint at the beach after the rescue, the app force-stopped, Resume Game back at the beach. A checkpoint is written to the save as the game makes it, so closing the app any way keeps it. One level, one checkpoint. The first checkpoint of a level, made a few seconds in, was written before the game had finished making the save and could not be read back (Resume Game: "Unable to read from memory device"): fixed after v0.1.3 (a save of that kind is put back to the one before it), seen on Windows and on a phone (the K56) |
| Campaign: a second level (Eviction) | ⚠️ | on Windows only: it loads and plays, 55 to 60 FPS |
| Nazi Zombies: Nacht der Untoten from the app's entry | ✅ | Flip 2: 58.9 FPS, zombies come through the windows and are killed (500 to 1020 points). Thor: 117.7 FPS |
| Nazi Zombies: rounds, points, buying a door | ⚠️ | on Windows: rounds 1 to 4, an Insta-Kill, the first door bought for 1000. On the phones only the first rounds |
| Nazi Zombies for two, split screen | ⚠️ | Flip 2: a match from the menus to "Game Over, You Survived 1 Round" and back to the lobby, 57.4 FPS. The first player played by touch; the second controller was scripted (none was at hand) |
| Multiplayer: a System Link match your device hosts | ✅ | Thor: Dome, Team Deathmatch, 117.4 FPS (scripted) |
| Multiplayer with bots (**Bots**, up to 17) | ✅ | Flip 2: seven bots on Dome, both teams filled, the score at 120 to 120, 59.4 FPS. Thor: six bots on Dome (scripted, visualqa), 117.4 FPS |
| Touch controls | ✅ | Flip 2, Semper Fi: walk, turn, aim, crouch, grenade, fire (each press one round) and reload, 59.9 FPS |
| Setting up with no PC: the disc image found by itself, the game built on the device | ✅ | A fresh install of the release-signed app on both: the image was found by itself (on the Flip 2's SD card, in the Thor's Download folder), the build tools were downloaded and installed (Android asked for notifications, to allow the install, and to install), and the game was built in 4 min 30 s on the Flip 2 (4.0 GB of memory free at least, battery 32.5 °C) and 2 min 34 s on the Thor (9.9 GB, 29 °C): 172 files, eight compilers. New Game then opened Semper Fi from what was built, at 60 and 119 FPS |
| Recorded and every frame checked (`tools/visualqa`): Semper Fi's village fight, Nacht der Untoten's first rounds, Dome with six bots | ✅ | All three pass on both, on the bundled Turnip driver. Flip 2: 60.4, 59.9 and 60.3 FPS, the longest frame 88, 66 and 65 ms; with the save and sound fixes (dd313f5) 60.4, 59.9 and 60.2. Thor: 113.6, 117.6 and 117.4 FPS, the longest frame 48, 72 and 79 ms; the village fight, a first visit while the screen was recorded, is the slowest part |
| Sound | ✅ | the game's mix in the campaign, Nazi Zombies and the multiplayer, on Windows and both phones: no clipping, not noise (spectral flatness 0.0001 to 0.005; 0.38 to 0.56 before the fix). whisper transcribes Semper Fi's briefing and the hut's dialogue on all three. Played from the disc image, the dialogue and music files are found (none missing on either phone). On Windows nearly every frame is dropped before the sound device; not explained yet |

## Known limits

This is a first release. What has **not** been shown:

- **No level has been played from start to finish by a person.** Semper Fi
  has been played from its start through the village fight on both phones;
  Eviction was opened on Windows. The other thirteen levels load from the
  same code and were never opened. Expect a level somewhere that stops you.
- **Saving was checked on one level.** Semper Fi's checkpoint at the beach
  comes back with Resume Game on both phones after the app was closed; no
  other level's was tried, and Mission Select after a finished level was not.
- **Nazi Zombies is the disc's one map**, Nacht der Untoten. Verrückt, Shi
  No Numa and Der Riese came as paid map packs with a title update, and
  neither is supported. On the phones only the first rounds were played; a
  wall weapon and the mystery box were not tried anywhere.
- **Online play was seen on Windows, and once with a phone.** With the
  network set to a relay (**Settings**, **Network**, **Online**), two PC
  copies met in the multiplayer's Find Match and System Link, in the co-op
  campaign's Find Match (the start of "Blood & Iron") and in Nazi Zombies'
  Find Match; a PC and an AYN Thor met in Nazi Zombies. Two phones were not
  tried, no match or level was played to its end, and private matches were
  not tried ([docs/multiplayer.md](docs/multiplayer.md#world-at-war-online-29-november-2026)).
  Without a relay, co-op is split screen on one device, which needs a second
  controller; it was tried with a scripted one.
- **Map packs and the title update are not supported.** Skip **Add DLC**.
- **The frame rate is not locked.** The Flip 2 holds 57 to 60. The Thor
  runs Semper Fi's village fight at about 103 to 110 and the rest at 116 to
  118: the game's own worker threads keep the processor busy there, not the
  graphics chip. The first visit to a level stutters while its graphics are
  compiled; later visits reuse what was.
- **Mali: it runs, at about 16 to 18 FPS.** On the one Mali phone tested, a
  Skyth K56 (Unisoc T620, Mali-G57 MC1, 60 Hz, Android 14, the phone's own
  driver, whose self-test passed), the release-signed v0.1.5 app set up from
  the disc (its own download of the build tools included), built the game
  in 12 min 31 s (172 files, eight compilers, 3.2 GB of memory free at the
  least) and played with the Automatic preset: a small chip's 960x540 frame
  with the scene drawn at 768x432, so the picture is soft. The title screen
  runs at 60 FPS. Semper Fi (opened with the console's `devmap mak`) ran at
  15.9 FPS over 183 s of play (the slowest hundredth of frames at 5.1 FPS;
  the graphics chip 63 ms a frame), and a System Link match on Airfield with
  six Regular bots at 17.8 FPS (7.2) over 183 s. With Best looking it is 8:
  Semper Fi 8.3 FPS, Airfield 8.6. The older figure of 20 to 21 FPS in
  Semper Fi, measured on v0.1.1, does not hold: the published app already
  ran about 16 in the same scene on this phone. Nacht der Untoten was not
  measured again. The game is playable only in the sense that it runs, and
  it is not smooth. The pictures were right: the night beach, huts, Airfield
  with the bots, the kill feed and the minimap all drawn. A longer session
  was not tried on it.
- **Only three devices have run it.** Anything that is not a Snapdragon
  with an Adreno GPU, or the one Mali above, may not start at all.
- **The Windows build exists but is not released**: `setup\setup.cmd -Game
  waw -Build pc` makes it from your disc ([below](#pc-setup-and-other-ways-advanced)).

What has been checked and what is open, in detail:
[docs/WAW-BRINGUP.md](docs/WAW-BRINGUP.md).

## Tips

- **Everything is unlocked** from the start (Settings → Multiplayer →
  "Unlock everything", on by default); what you earn yourself is kept
  ([docs/unlocks.md](docs/unlocks.md)).

- **Bots.** Tap **Bots** on the app's start screen, choose how many, then
  **Multiplayer** and host a **System Link** game.
- **Settings** are on the app's start screen: controls, graphics, files. In
  a game, the pause menu has **Edit controls** and **Graphics**. The presets
  and the Advanced page are the other ports'
  ([Advanced Warfare's README](https://github.com/yassinsolim/aw-recomp#graphics-settings)
  describes them); in this game they were run at their defaults only.
- **The performance counter** is the small line in the top left corner of
  the game: frames a second, the time one frame takes, and what holds the
  frame rate where it is.
- **AYN Thor stuck at 60 Hz?** Turn on **Settings → Display → Smooth
  Display** in Android, or the refresh-rate tile in the quick settings.
- **Free the space, or keep it.** Played from the image, the game needs the
  `.iso` where it is (an SD card is fine) and almost nothing on the device's
  own storage. Copied into the app (**Repair / rebuild**), it needs about
  7 GB there and the `.iso` can go.

## Touch controls

No controller is needed for one player. The same as in the other ports:

- **Move** with the stick at the bottom left; **look** by dragging anywhere
  on the right half of the screen.
- **Fire** is a button: press it, and keep your thumb down to turn while
  you fire. **Aim** is a toggle at the top left.
- **Reload** is **X**. Hold a button for a moment rather than flicking it:
  a touch shorter than one frame is not seen by the game.
- **Menu → Touch look and gyroscope** sets the speed and the inversion,
  **Menu → Edit controls** moves, resizes or hides any button. The same is
  under **Settings → Controls** on the app's start screen.
- **Settings → Controls** (and the game's menu) can hide the Menu button;
  then press ◀◀ and ▶ together on the screen (Select + Start together on a
  controller) or use Android's Back to open the menu.

How it works: [docs/android.md](docs/android.md#looking-by-touch).

## Troubleshooting

| Problem | What to do |
|---|---|
| "The game is not built yet" or "The game has to be built first" | Tap the large button on the main screen: it builds the game |
| The app says the file is another game, or a version it does not support | The `.iso` is not the USA/Europe disc this port was made for ([What you need](#what-you-need)) |
| "Your .iso file is not where it was" | The SD card is out, or the `.iso` was moved or deleted: put it back, or tap the large button and pick it again |
| Android did not ask to install the build tools, or you tapped Cancel | Tap **Retry**. If Android says the app isn't allowed to install unknown apps: **Settings**, turn on **Allow from this source**, go back once, then **Install** |
| The build stopped or failed | What was done is kept: tap **Retry**. If it fails again, tap **Share log** under it and attach the file to an issue |
| Nazi Zombies is "Locked" in the co-op lobby's Game Mode | The game unlocks it there when the campaign is finished. Alone, use the app's **NAZI ZOMBIES** entry |
| "You must have an active network connection" in the campaign's Cooperative menu | The game was started with no network: set **Settings**, **Network**, **Online** and start it again. **Split-Screen** needs none |
| Reload or another button does nothing by touch | Hold it for a moment: a very short tap is not seen |
| Black screen, or a picture of noise | The app says why, or asks whether the picture is wrong, with the graphics chip and driver: take the driver it offers (or pick one in **Settings → Graphics driver**) and send **Share log** |
| Low frame rate or choppy sound | Send the log (LOG → SHARE) with your device's name and the level |
| Crash on a non-Qualcomm phone | Untested hardware; the app's **Log** screen says what happened |
| `setup.cmd` problems | Logs are in `out\logs\`; use a short path such as `C:\waw`; accept the USB debugging prompt on the phone |

Bug reports are welcome with the log (the app's **Log** screen), the device
and the level.

<details>
<summary><b>For developers</b></summary>

This is the same code as [mw3-recomp](https://github.com/yassinsolim/mw3-recomp);
the repositories differ in which app their releases carry and which games'
sources they hold.

- How it works: [docs/WAW-BRINGUP.md](docs/WAW-BRINGUP.md),
  [docs/ANDROID-ARCHITECTURE.md](docs/ANDROID-ARCHITECTURE.md),
  [docs/runtime.md](docs/runtime.md), [docs/rendering.md](docs/rendering.md),
  [docs/building.md](docs/building.md).
- The app and the game code are two packages, checked against each other when
  the game starts: [docs/game-library.md](docs/game-library.md). The app
  carries no game code; `tools/check_runtime_apk.py` refuses one that does.
- Asset-free tests: `cmake -S . -B build-tests -G Ninja -DMW2_TESTS_ONLY=ON && cmake --build build-tests && ctest --test-dir build-tests`
- Releasing: [docs/android-releases.md](docs/android-releases.md). Changes:
  [CHANGELOG.md](CHANGELOG.md).
- `tools/check_no_game_files.py` (also `--staged`, as a pre-commit check)
  refuses commits that carry game data. Never commit or publish anything from
  `waw/`, `ppc_*/`, `out/` or a build folder.

</details>

## PC setup and other ways (advanced)

The app builds the game by itself; you need none of this to play. It is for
building on a PC instead, and for the Windows game.

- **Windows PC**: get the code (`git clone https://github.com/yassinsolim/waw-recomp.git C:\waw`,
  a short path without spaces), connect the phone over USB with USB debugging
  on, and run

  ```
  setup\setup.cmd -Game waw -Iso "D:\Games\World at War.iso" -Install -PushIso
  ```

  It downloads what it needs into `.toolchain\` (only Microsoft's C++ Build
  Tools are installed system-wide, with your leave), checks both
  executables, builds the game code and the app and installs them. For this
  game setup builds the app itself rather than downloading the released
  one, so an app it installed does not update from Releases: install the
  released APK over nothing, not over it. `-Build pc` makes the Windows
  game in `out\pc-waw` (4 minutes 16 seconds on the PC it was measured on):
  `waw.exe` for the campaign and Zombies, `wawmp.exe` for the multiplayer.
  `-Check` lists what it would do and changes nothing.
- **Linux PC**: `bash setup/setup.sh --game waw --iso ~/World-at-War.iso
  --install` has the same entries and **was not run**.
- **GitHub builds it for you**: not available for this game.

How the on-device build works: [docs/ondevice-build.md](docs/ondevice-build.md).

## Credits

This port stands on the work of others:

- [mw2-recompiled](https://github.com/PaulCombal/mw2-recompiled) by Paul
  Combal and contributors: the runtime, the recompilation pipeline, the relay
  and the online play all of this grew from
- mw2-android, the original Android port by Player124413 and OpenPort-Labs
  (its repository no longer answers), and its fork
  [flavinxs0/mw2-android](https://github.com/flavinxs0/mw2-android) by
  flavinxs0 and contributors: the Android layer
- [XenonRecomp](https://github.com/hedge-dev/XenonRecomp) (hedge-dev): the
  PowerPC recompiler
- [Xenia](https://github.com/xenia-project/xenia): the reference for the
  console's behaviour, and its FFmpeg branch's XMA decoder
- [LLVM](https://github.com/llvm/llvm-project) (clang and lld in the on-device
  build tools) and [AOSP bionic](https://android.googlesource.com/platform/bionic)'s headers
- [libadrenotools](https://github.com/bylaws/libadrenotools) and
  [Mesa Turnip](https://gitlab.freedesktop.org/mesa/mesa) (builds by
  [StevenMXZ](https://github.com/StevenMXZ/Adreno-Tools-Drivers)): the
  graphics driver on Adreno
- [mw3recomp](https://github.com/the-drk/mw3recomp) by DrK: the *Modern
  Warfare 3* desktop bring-up this runtime also carries
- [mw3-recomp](https://github.com/yassinsolim/mw3-recomp), this project: the
  renderer and Android work since, the app that updates itself and the game
  code as a package of its own

The full list of credits
([mw3-recomp's README](https://github.com/yassinsolim/mw3-recomp#credits))
and the licences: [THIRD_PARTY.md](THIRD_PARTY.md).

## Licence

The code in this repository is licensed under the
[GNU General Public License v3.0 only](LICENSE), as the projects it derives
from are. Third-party components keep their own licences
([THIRD_PARTY.md](THIRD_PARTY.md)).

## Disclaimer

This is an unofficial fan project. It is not affiliated with, endorsed by or
sponsored by Activision, Treyarch or Microsoft. *Call of Duty* and *Call of
Duty: World at War* are trademarks of Activision Publishing, Inc.; *Xbox 360*
and *Xbox LIVE* are trademarks of Microsoft. No game content is distributed
here: you need your own legally obtained copy of the game, and what you build
from it is for your own use only.
