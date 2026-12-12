[![Latest release](https://img.shields.io/github/v/release/yassinsolim/mw3-recomp?label=release)](https://github.com/yassinsolim/mw3-recomp/releases/latest) [![Downloads](https://img.shields.io/github/downloads/yassinsolim/mw3-recomp/total?label=downloads)](https://github.com/yassinsolim/mw3-recomp/releases) [![Join our Discord](https://img.shields.io/badge/Discord-join%20our%20server-5865F2?logo=discord&logoColor=white)](https://yassin.app/discord) **Help, news and requests: [join our Discord](https://yassin.app/discord).**

# MW3 Recompiled: Modern Warfare 3 on Android and PC
[![Modern Warfare 3 running natively on an AYN Thor: the opening of Persona Non Grata](docs/media/mw3-cutscene.avif)](https://github.com/yassinsolim/mw3-recomp/releases/latest)

*Recorded on an AYN Thor, played from the author's own disc: the campaign's opening, 109 FPS on average (the app's own counter, top left).*

A native Android (and Windows PC) port of *Call of Duty: Modern Warfare 3*,
recompiled from **your own Xbox 360 disc**. It is not an emulator and nothing
is streamed: the console's code is translated ahead of time by
[XenonRecomp](https://github.com/hedge-dev/XenonRecomp) and compiled for your
device, with a small runtime standing in for the console (Vulkan graphics,
audio, controllers).

> **Unofficial fan project.** Not affiliated with or endorsed by Activision or
> Microsoft. This repository contains no game data, no executables and no code
> made from them. You bring your own disc image; everything built from it stays
> on your own devices. **Never upload or share the APKs, the extracted files or
> the generated code**: they contain the game.

**If it runs well for you, a star on GitHub helps others find it.** Questions, device reports and news: [our Discord](https://yassin.app/discord).

Other games: [Modern Warfare 2](https://github.com/yassinsolim/mw2-recomp) ·
[Call of Duty 4](https://github.com/yassinsolim/cod4-recomp) ·
[Advanced Warfare](https://github.com/yassinsolim/aw-recomp) ·
[Black Ops III](https://github.com/yassinsolim/bo3-recomp) ·
[World at War](https://github.com/yassinsolim/waw-recomp) ·
[Black Ops](https://github.com/yassinsolim/bo1-recomp) ·
[Ghosts](https://github.com/yassinsolim/ghosts-recomp)

**Supported devices** (tested = run by the project on every release; nothing else is):

| Device | Chip, GPU | Android | Tested | Measured FPS in Modern Warfare 3 |
|---|---|---|---|---|
| AYN Thor (120 Hz) | Snapdragon 8 Gen 2, Adreno 740 | 13 | **yes** | 118 to 119 |
| Retroid Pocket Flip 2 (60 Hz) | Snapdragon 865, Adreno 650 | 13 | **yes** | 60 |
| Any other Snapdragon | Adreno 6xx, 7xx, 8xx | 10 or later | no | none measured |
| Skyth K56 (60 Hz) | Unisoc T620, Mali-G57 MC1 | 14 | **yes, slow** | 22 in Black Tuesday, 24 in a Dome match with six bots (Automatic); 9 to 11 with Best looking |
| Other Mali, Xclipse, PowerVR | Other Mali untested; Mali-G52, G76 and older not supported | 10 or later | no | none measured |

What to expect, and the reports players sent: [Supported devices and what to expect](#supported-devices-and-what-to-expect).

## Quick start

No PC is needed. You need your own *Modern Warfare 3* disc as an `.iso` file,
on the device (the Downloads folder is fine) or on its SD card.

1. **Install the app** from [Releases](https://github.com/yassinsolim/mw3-recomp/releases/latest)
   and open it. It opens on **Set up the game**.
2. **Pick your disc image.** An `.iso` in Downloads is usually found by
   itself: tap **USE THIS FILE**. Otherwise tap **CHOOSE THE .ISO FILE** and
   tap it. The app checks that it is the right game, and only reads it.
3. **Build the game.** Tap **BUILD THE GAME** and wait: about 4 minutes on
   the AYN Thor, 8 on the Retroid Pocket Flip 2, 21 on a Skyth K56. The campaign and the
   multiplayer are built together. The first time, Android asks to allow
   notifications and to install the app's build tools: the screen says what
   to tap. Keep the charger in; you can leave the app, and a notification
   shows how far it is.
4. **Play.** Skip **Add your DLC** unless you have map packs, then tap
   **PLAY**.

| 2. Pick your disc image | 3. Build the game | 4. Play |
|---|---|---|
| ![Step 1 of the setup: Pick your disc image, with the .iso found on the device and the button Use this file](docs/images/readme/mw3-setup-1.png) | ![Step 2 of the setup: Build the game, with one progress bar](docs/images/readme/mw3-setup-2.png) | ![The setup's last screen: Ready to play, with the button Play](docs/images/readme/mw3-setup-3.png) |

The app updates itself. If an update needs the game built again, the app
does it by itself in the background, or the large button says **UPDATE THE
GAME**; no disc image is asked for again.

Once the game is built you can uninstall **CoD recompilation build tools**
in Android Settings to save space. All the ports share it: uninstall it only
when none of them is building. If a later update needs the game built again,
the app downloads the tools again and Android asks you to install them.

**If it runs well for you, a star on GitHub helps others find it.** Nothing is locked behind it. Questions, device reports and news: [our Discord](https://yassin.app/discord).

## Official downloads

- The only official APKs are on this project's [GitHub releases page](https://github.com/yassinsolim/mw3-recomp/releases).
- APKs re-uploaded elsewhere (file hosts, Reddit, Discord mirrors) are not ours. They may be modified or out of date, so we can't help with problems they cause.
- The game is never provided. Build it from your own disc image, dumped from a disc you own. We don't link to download sites, and we can't help with downloaded copies.
- Reporting a problem: [open an issue](https://github.com/yassinsolim/mw3-recomp/issues/new/choose) and attach the log (LOG -> SHARE in the app).
- Help, news and requests: our Discord [yassin.app/discord](https://yassin.app/discord). For bugs, attach your log (LOG -> SHARE).
- Privacy: nothing about you or your phone is sent anywhere unless you turn on anonymous performance reports, which are off until you say yes. What they hold, and what is never sent: [PRIVACY.md](PRIVACY.md).

## FAQ

**Build or install?** Neither is a choice any more: tap the one large button
(**SET UP THE GAME**, later **CONTINUE SETUP**). It asks for your `.iso`,
then builds the game. Nothing is copied: the game plays from the `.iso`
where it is. The separate build and install screens of older versions are
under **Repair / rebuild**, and you only need them to change something.

**Is multiplayer included?** Yes. One build makes the campaign (with Special
Ops) and the multiplayer, and the main screen then says "Ready - campaign
and multiplayer installed". **PLAY** starts the campaign; **MULTIPLAYER** is
under *Play options*.

**Where's my .iso?** The app contains no game and downloads none. The `.iso`
is the copy you made of your own Xbox 360 disc. Put it on the device, in
Downloads or on the SD card, and keep it there: the game reads it every time
you play. If the app does not find it by itself, tap **CHOOSE THE .ISO
FILE**, or **Look in a folder** and open the folder it is in. If the app
says the file is another game or a version it does not support, it is not
the disc this app is for (see [What you need](#what-you-need)).

**It's slow, or the screen is black.** Open the app, tap **LOG**, then
**SHARE**, and choose **Share the log file**. Then tap **REPORT A PROBLEM**
(or [open an issue](https://github.com/yassinsolim/mw3-recomp/issues/new/choose))
and attach that file. The first visit to a level may stutter while its
graphics are compiled; see [Tips](#tips) and [Troubleshooting](#troubleshooting).

## What you need

- **Your own *Modern Warfare 3* disc as an `.iso`** (about 8 GB). Normal PC
  disc drives can't read Xbox 360 discs, so the dump has to come from a drive
  that can. The app takes the USA/Europe disc (its executable is version 2);
  any other is refused rather than built wrong, the campaign's other
  packaging (version 22) too: an app built on a PC that has it takes it (see
  [Troubleshooting](#troubleshooting)).
- **An Android 10 or newer device with a Snapdragon 865 or better**, 8 GB of
  RAM recommended. Tested: AYN Thor and Retroid Pocket Flip 2; a Skyth K56
  (Mali-G57 MC1) runs it at 22 to 24 FPS. Other Mali GPUs from the G57 up are
  untested; Mali G52 and G76 (and older) are not supported.
- **About 8 GB free** for the disc image, on the device or an SD card, plus
  about 1 GB while the game is built.
- **Languages.** The app follows the phone's language: English, Spanish,
  Portuguese (Brazil), French, German, Italian, Russian, Polish, Turkish,
  Arabic, Simplified Chinese, Japanese, Korean and Indonesian. The game is in
  its disc's language, English on the USA/Europe disc
  ([docs/languages.md](docs/languages.md)).

## Will my phone run it?

**It is built and tested for a Snapdragon 865 or better. Below that, or on
a Mali, nobody has played it comfortably yet.** The project's own devices
are two Snapdragons and one Mali phone, a Skyth K56, where it plays slowly;
what is said below of other chips is what players' logs showed.

- **The least a phone needs:** Android 10 or newer, 8 GB of RAM recommended,
  and a graphics chip whose driver offers Vulkan with descriptor indexing
  (the app checks at start-up and says what is missing; the log's `device:`
  line names it). The slowest chip tested is the Snapdragon 865 (Adreno 650),
  at 60 FPS.
- **Below the Snapdragon 865** the game starts if the driver allows and runs at
  fewer frames, in proportion to how much slower the graphics chip is. The app
  gives up sun shadows, then the 3D scene's pixels, then frame rate by itself
  ([below](#on-a-device-we-have-not-tested)), but there is a floor that
  settings do not lower, and there is no OpenGL version to fall back on: the
  games draw with Vulkan, and a second renderer is not planned.
- **Mali.** From the G57 up (Dimensity, Exynos, Tensor, Helio G96 and G99) a
  chip meets the requirements on paper. Mali-G52, G72, G76 and older (Helio G80
  to G95, Exynos 9611 and 9820, Kirin 980 and 990) have no descriptor indexing
  and are refused at start-up. The project has one Mali phone, a Skyth K56
  (Mali-G57 MC1), where the game plays at 22 to 24 FPS; the rest of Mali is
  fixed from players' logs. So far:

| Phone | What the player saw | Where it stands |
|---|---|---|
| Mali-G610 MC6 (Dimensity 8100), driver r32 | Black screen, then "not responding", in Advanced Warfare, Modern Warfare 2 and 3 | The log shows the driver's shader compiler aborting on one of our vertex shaders, whose position is a NaN the game makes on purpose to hide a vertex. The next update has a fix for the Mali-G610 black screen, untested on a Mali phone; this row will say so when a player confirms it |
| Mali-G68 MC5 (Exynos 1380, Galaxy A35), driver r38 | Modern Warfare 2 at 20 to 30 FPS with the scene at 70%, some dark textures | The speed is the chip's: 35 to 43 ms a frame. The dark textures: the phone's own driver fails the app's test picture, which another (community) driver passes; not settled |
| Mali-G57 MC2 (Helio G99, Galaxy A07), driver r54 | Modern Warfare 3 under 10 FPS | Not playable: the chip has two shader cores, the Galaxy A35's five need 35 to 43 ms a frame |
| Mali-G57 MC1 (Unisoc T620, a K56), driver r41p0 | The first visit to a level showed a stale or grey picture, the HUD's text piled up as noise, for 7 to 38 seconds | Fixed in v0.1.20: a first visit to a level holds the picture while graphics are prepared (about 1 second in Black Tuesday, more in other levels), with a "Preparing graphics for this level" notice in the app's language, then plays whole; the second visit is not held. The next update also builds Black Tuesday's pipelines from a list the app carries, while the level loads |

- **Find out in two minutes:** install the app, start the game, and after a
  few minutes of play open **Menu → Share performance report**. "The graphics
  chip N ms a frame" tells you: under 16 ms a frame, 60 FPS is within reach;
  33 ms, 30 FPS; over 50 ms, it will not be playable. On a Mali, please send
  it: logs are how a phone nobody here owns gets fixed.

## Supported devices and what to expect

Three devices are tested by the project. Nothing else is:
what is said of other devices below is what their players reported, and no
more.

| Device | Tested? | What to expect in Modern Warfare 3 |
|---|---|---|
| AYN Thor (Snapdragon 8 Gen 2, Adreno 740, 120 Hz) | **yes, every release** | 118 to 119 FPS |
| Retroid Pocket Flip 2 (Snapdragon 865, Adreno 650, 60 Hz; the Retroid Pocket 5 has the same chip) | **yes, every release** | 60 FPS |
| Snapdragon 6 Gen 1 (Adreno 710) | no | a player's video of it running exists; nothing measured |
| An unnamed device | no | one player reported only a black screen (before the app said why) |
| Any other Snapdragon (Adreno 6xx, 7xx, 8xx) | no | Unknown. Expect less than a tested device of the same class, and tell us ([below](#on-a-device-we-have-not-tested)) |
| Skyth K56 (Unisoc T620, Mali-G57 MC1, 60 Hz) | **yes, slow** | 22 FPS in Black Tuesday and 24 in a Dome match with six bots (Automatic); 9 to 11 with Best looking. The game builds on the phone in 21 minutes |
| Other Mali, Xclipse, PowerVR | no | Unknown; see [Will my phone run it?](#will-my-phone-run-it) |

### On a device we have not tested

The app does not go by the chip's name. It measures the play in front of you
and gives up, in this order, what the device has no time for:

1. **Sun shadows** (Settings → Graphics → Advanced → Sun shadows, *Auto*):
   on only once half a minute of play has held its frame rate with room to
   spare, off again when frames come late with them.
2. **The 3D scene's pixels**: drawn at 92% down to 58% of its size while the
   graphics chip is late with a frame, and whole again when it is not. The
   HUD and the menus keep theirs.
3. **The frame rate** (Advanced → Frame-rate limit, *Auto*): from the
   screen's fastest rate down to an even 60 or 30 when ten seconds in a row
   did not come near it, and up again when there is room. A limit you choose
   yourself is kept whatever happens, and so are shadows you turn on or off.

The sound keeps its own time: where the processor is too busy to mix it on
time, it is buffered further ahead rather than left to crackle. An FPS limit
of 30 or 60 puts a faster screen in its 60 Hz mode, which saves power; if
the sound breaks up there (on the AYN Thor it does when other programs keep
the processor busy), the screen goes back to its fastest mode for the rest
of the run and your limit stays.

The app picks the graphics driver for your phone's chip by itself, tests it
before the game starts, and keeps any driver you choose yourself
(**Settings → Graphics driver**, where you can also import one from a file,
a link, or another app's Share). If the screen stays black or shows only
speckle, the app says so, names the graphics chip and the driver, and offers
the next driver and **Share log**. If it runs badly,
open the game's **Menu → Share performance report** after a minute or two of
play: it sends the frame rate, the graphics chip's time a frame, the device
and your settings as text, which is what we need to do anything about it.


## What works

Measured on an AYN Thor (Snapdragon 8 Gen 2, 120 Hz) and a Retroid Pocket
Flip 2 (Snapdragon 865, 60 Hz) with the app's defaults. Other hardware is
untested.

| | | Measured |
|---|---|---|
| Campaign and Special Ops | ✅ | Black Tuesday 118 FPS on the Thor, 60 on the Flip; Survival 118 and 60 |
| Multiplayer: System Link | ✅ | Thor and Flip in one match, 119 and 60 FPS |
| Multiplayer: Find Match, through the project's server (not Xbox LIVE) | ✅ | Free-for-all, Thor and Flip, 119 and 60 FPS |
| Bots in matches your device hosts | ✅ | 0 to 17; they join, fight and score |
| Everything unlocked, and extra camos | ✅ | multiplayer items and classes, and every Survival map; "Unlock everything" in Settings, on by default ([docs/unlocks.md](docs/unlocks.md)); chosen camos show in matches |
| Split screen (multiplayer and Special Ops) | ⚠️ | works on Windows with two controllers. Flip 2, the second controller simulated (none was at hand): a Team Deathmatch at 60 FPS, Survival for two at 48 |
| Windows PC | ⚠️ | Survival, split screen, System Link and Find Match between two copies play; campaign not tested there |
| Voice chat | ❔ | built, not tested |

Sources and methods: [docs/android.md](docs/android.md),
[docs/multiplayer.md](docs/multiplayer.md).

## Graphics settings

**Settings → Graphics** has five presets. Pick one; each says what it does.

| Preset | What it does |
|---|---|
| **Automatic** (the default) | The game measures your device as you play and settles the frame rate, the 3D scene and the sun shadows by itself |
| **Battery saver** | 30 FPS, a smaller 3D scene, no sun shadows: the least heat and the longest play on a charge |
| **Balanced** | 60 FPS, the 3D scene drawn smaller only while the graphics chip is late, sun shadows where there is room for them |
| **Best looking** | The screen's own rate where your device keeps it, the whole 3D scene at the screen's full resolution, sun shadows on. It is drawn at twice the size only once play has shown the graphics chip has the time |
| **Custom** | What the Advanced page says |

**Advanced…** has each setting by itself, with a line under each: resolution
scale, frame-rate limit (Auto, 30, 60, and 90 and 120 where the screen is
that fast), sun shadows (Auto, On, Off), render multiplier, dynamic
resolution and the graphics driver (the Turnip driver the app carries, or
the phone's own). What you choose there is kept whatever the game measures,
and makes the preset Custom. **Reset to automatic** puts them all back.

In a game, **Menu → Graphics** has the same. The preset, the frame-rate
limit, sun shadows and the resolution scale change as you choose them.
Render multiplier, dynamic resolution and graphics driver are marked `*`
there: they take effect the next time the game starts.

**The performance counter** is the small line in the top left corner of the
game: frames a second, the time one frame takes, and what holds the frame
rate where it is: the limit, the graphics chip or the processor. Turn it
off or on in Settings → Graphics, or in the game's Menu → Graphics.

## Tips

- **Playing from the ISO.** The game reads its files out of the `.iso` where it
  lies, on the device or an SD card, so keep it there. **Settings → Files**
  copies the game into the app instead (about 7 GB more) and moves it back.
- **AYN Thor stuck at 60 Hz?** Turn on **Settings → Display → Smooth Display**
  in Android, or the refresh-rate tile in the quick settings. The dual-screen
  assistant can turn it off again after a restart.
- **Your own map packs (DLC).** Copy
  `Content\0000000000000000\415608CB\00000002` off your Xbox 360's hard
  disk, then **Add DLC → Choose a folder** in the app: nothing is built and
  no PC is needed. The packs' multiplayer maps are under **BONUS MAPS** at
  the top of the map list, and their Survival maps and Special Ops missions
  under **SPEC OPS MAP PACKS** in the launcher. Online, every player needs
  the map's pack. The app has no packs and fetches none:
  [docs/dlc.md](docs/dlc.md#modern-warfare-3-map-packs-survival-maps-and-special-ops-missions).
- **Custom camos.** **Settings → Multiplayer → Camo packs** adds a pack from a
  file or fetches the project's: [docs/textures.md](docs/textures.md#camouflage-packs).
- **Bots.** Tap **Bots** under Multiplayer, then **System Link → Create Game →
  Start Game**; bots only join matches your device hosts.
- **Settings** are on the app's start screen: network, multiplayer, files,
  graphics. In a game, the pause menu has **Edit controls**.
- **Online** play goes through the project's relay at `mw3.yassin.app:3074`,
  which sees your IP address like any game server
  ([docs/relay.md](docs/relay.md)). **LAN** plays on your own WiFi only.
- The first visit to a level may stutter while its graphics are compiled;
  later visits reuse what was.

## Touch controls

No controller is needed. The same in all four games:

- **Move** with the stick at the bottom left. **Floating movement stick**
  puts it under your thumb wherever you touch the left side, and
  **Auto-sprint** presses sprint for you when you hold the stick at its edge
  (both under **Settings → Controls**, off to begin with).
- **Look** by dragging anywhere on the right half of the screen. The view
  turns by how far your finger moves: the same swipe is the same turn
  whether it is slow or a flick, at 30 frames a second or 120. There is no
  stick to push and no dead zone to get past.
- **Fire while you aim**: press **Fire** and keep your thumb down; dragging
  it turns the view as it does on the look area. The other buttons on that
  side do the same. Or turn on **Tap the look area to fire**.
- **Aim** is a toggle at the top left: tap to raise the sight, tap again to
  lower it. Short of a thumb for it, turn on **Aim when firing**: Fire raises
  the sight too and the shot follows a moment later.
- **Make it yours.** In a game, **Menu → Touch look and gyroscope** sets how
  fast the view turns (13° for a centimetre of swipe to begin with, about
  half a turn across the screen), up and down against sideways, how much
  slower it is while aiming, and inverts left and right and up and down (a
  finger and the gyroscope); each is felt on the
  next swipe. **Menu → Edit controls** moves, resizes or hides any button,
  and brings back a right stick if you want one. The same settings are
  under **Settings → Controls** on the app's start screen.
- **Hide the Menu button.** **Settings → Controls** (and the game's menu)
  has **Menu button: shown / hidden**. With it hidden, press ◀◀ and ▶
  together on the screen to open the menu (Select + Start together on a
  controller), or use Android's Back. The first time you hide it the game
  says so.
- **Invert on a controller.** **Settings → Controls** (and the game's menu)
  has **Invert looking left and right** and **up and down** for a finger
  and the gyroscope, and a third switch for a physical controller's right
  stick, left and right only: the game's own invert option does up and down
  there, so turn that one on in the game, not here.
- **Gyroscope aiming** (off to begin with): turning the phone turns the
  view, always or only while you aim, on top of your finger or a
  controller's stick.

How it works and what was measured:
[docs/android.md](docs/android.md#looking-by-touch).

## Troubleshooting

| Problem | What to do |
|---|---|
| "The game is not built yet" or "The game has to be built first" | Tap the large button on the main screen: it builds the game |
| "This is Modern Warfare 3, but its executable is version N and this app supports version 2" | The `.iso` is a disc build this port was not made for: the app installs the USA/Europe disc's executable, and the message names the version found and the one supported (the bring-up's other packaging, version 22, is accepted only by an app built on a PC that has it, see [tools/check_mw3_xex.py](tools/check_mw3_xex.py)) |
| "Your .iso file is not where it was", "Android no longer lets this app read …", "… could not be read to the end", "There is not enough free space on this device …" | The `.iso` was moved or deleted or its SD card is out; the permission to read it was taken back; the file, its card or its drive is failing (pick it again, or copy it to the phone's own storage first); or the phone has no room for the executables (the message says how much) |
| The build stopped or failed | What was done is kept: tap **Retry**. If it fails again, tap **Share log** under it and attach the file to an issue |
| Android did not ask to install the build tools, or you tapped Cancel | Tap **Retry**. If Android says the app isn't allowed to install unknown apps: **Settings**, turn on **Allow from this source**, go back once, then **Install** |
| Stuck at 60 Hz on the AYN Thor | See Tips: Smooth Display |
| Can't connect online, or friends don't see your game | **Settings → Network** on **Online** (restart the game after changing it); everyone on the same app version; the host must have *started* the match |
| System Link: the other device's game is not listed, or the overlay says `LAN: 0` | Both devices must be on the same Wi-Fi network, behind the same router. With two routers, a mesh's second network or a guest network they cannot hear each other: set **Settings → Network** to **Online** on both (restart the game) |
| "Your .iso file is not where it was" | Put the `.iso` back (SD card, moved file), or tap the large button and pick it again |
| Black screen, or a picture of noise | The app says why, or asks whether the picture is wrong, with the graphics chip and driver: take the driver it offers (or pick or import one in **Settings → Graphics driver**; **The phone's own driver** there goes back) and send **Share log** |
| Low frame rate or choppy sound | **Menu → Share performance report** in the game after a minute of play, and send it; see [Supported devices](#supported-devices-and-what-to-expect) |
| Crash on a non-Qualcomm phone | Untested hardware; the app's **Log** screen says what happened |
| `setup.cmd` problems | Logs are in `out\logs\`; use a short path such as `C:\mw3`; accept the USB debugging prompt on the phone |

Bug reports are welcome with the log file (**LOG**, then **SHARE**, or
**REPORT A PROBLEM** on the main screen).

<details>
<summary><b>For developers</b></summary>

The port: [docs/ANDROID-ARCHITECTURE.md](docs/ANDROID-ARCHITECTURE.md),
[docs/MW3-BRINGUP.md](docs/MW3-BRINGUP.md),
[docs/MW3-MP-BRINGUP.md](docs/MW3-MP-BRINGUP.md),
[docs/runtime.md](docs/runtime.md), [docs/rendering.md](docs/rendering.md),
[docs/audio.md](docs/audio.md), [docs/multiplayer.md](docs/multiplayer.md),
[docs/building.md](docs/building.md),
[docs/ANDROID-PROGRESS.md](docs/ANDROID-PROGRESS.md),
[docs/MW3-LOCAL-RUN.md](docs/MW3-LOCAL-RUN.md). Guest addresses are in
`runtime/title.h`; recompiler settings in `config/MW3.toml` and
`config/MW3MP.toml`.

- The app and the game code are two packages, checked against each other when
  the game starts: [docs/game-library.md](docs/game-library.md). The app
  carries no game code; `tools/check_runtime_apk.py` refuses one that does.
- Asset-free tests: `cmake -S . -B build-tests -G Ninja -DMW2_TESTS_ONLY=ON && cmake --build build-tests && ctest --test-dir build-tests`
- Releasing: [docs/android-releases.md](docs/android-releases.md). Changes:
  [CHANGELOG.md](CHANGELOG.md).
- `tools/check_no_game_files.py` (also `--staged`, as a pre-commit check)
  refuses commits that carry game data. Never commit or publish anything from
  `mw3/`, `ppc_*/`, `out/` or a build folder.

</details>

## PC setup and other ways (advanced)

The app builds the game by itself; you need none of this to play. It is for
building on a PC instead, and for the Windows game.

<details>
<summary><b>Other ways to install</b></summary>

- **Windows PC**: get the code (`git clone https://github.com/yassinsolim/mw3-recomp.git C:\mw3`,
  a short path without spaces; no Git yet? `winget install --id Git.Git -e`,
  then a new window), double-click `setup\setup.cmd` and answer its
  questions (Android and/or PC, where your `.iso` is). It downloads what it
  needs into `.toolchain\`, builds `out\mw3-game.apk` and installs it with the
  app on a phone connected over USB with USB debugging on. For the Windows game
  too, choose PC: start `out\pc\Campaign.cmd` or `out\pc\Multiplayer.cmd`
  (settings in `out\pc\.env`, all of them in [docs/switches.md](docs/switches.md)).
  Split screen needs two controllers (the keyboard and mouse are the first
  one's): in `Multiplayer.cmd`'s menu choose SPLIT SCREEN and press A at each.
  `setup\setup.cmd -Build pc -Iso "D:\Games\MW3.iso" -Yes` asks nothing.
  Microsoft's C++ Build Tools are needed; setup offers to install them.
  After an app update that needs new game code: `git pull`, then
  `setup\setup.cmd -GameOnly`. `-Check` lists what it would do and changes
  nothing.
- **Linux PC** (tested on Ubuntu 24.04, WSL2 included):

  ```sh
  git clone https://github.com/yassinsolim/mw3-recomp.git && cd mw3-recomp
  bash setup/setup.sh --iso ~/Downloads/MW3.iso
  ```

  Android only. `--game-only` rebuilds the game code after an update.
- **GitHub builds it for you** (no PC, a private repository of your own): not
  available yet.

Every way, step by step: [docs/BUILD-WITHOUT-PC.md](docs/BUILD-WITHOUT-PC.md).
How the on-device build works and what was measured:
[docs/ondevice-build.md](docs/ondevice-build.md).

</details>

## Credits

This port stands on the work of others:

- [mw2-recompiled](https://github.com/PaulCombal/mw2-recompiled) by Paul
  Combal and contributors: the runtime, the recompilation pipeline, the relay
  and the online play this grew from
- [mw3recomp](https://github.com/the-drk/mw3recomp) by DrK: the MW3 desktop
  bring-up
- mw2-android (OpenPort-Labs; its repository no longer answers) and its fork
  [flavinxs0/mw2-android](https://github.com/flavinxs0/mw2-android)
  (GuruMachanica, flavinxs0 and contributors): the Android layer
- [XenonRecomp](https://github.com/hedge-dev/XenonRecomp) (hedge-dev): the
  PowerPC recompiler
- [Xenia](https://github.com/xenia-project/xenia): the reference for the
  console's behaviour, and its FFmpeg branch's XMA decoder
- [LLVM](https://github.com/llvm/llvm-project) (clang and lld in the on-device
  build tools) and [AOSP bionic](https://android.googlesource.com/platform/bionic)'s headers
- [OpenAssetTools](https://github.com/Laupetin/OpenAssetTools) and
  [pc2xbox360mw2ools](https://github.com/slanginbeans/pc2xbox360mw2ools): zone
  structure definitions
- [libadrenotools](https://github.com/bylaws/libadrenotools) and
  [Mesa Turnip](https://gitlab.freedesktop.org/mesa/mesa) (builds by
  [StevenMXZ](https://github.com/StevenMXZ/Adreno-Tools-Drivers)): custom GPU
  drivers on Adreno
- [SDL](https://github.com/libsdl-org/SDL), [Dear ImGui](https://github.com/ocornut/imgui),
  [zlib](https://github.com/madler/zlib), [FFmpeg](https://ffmpeg.org/),
  [Vulkan-Headers](https://github.com/KhronosGroup/Vulkan-Headers), the
  [RenderDoc](https://github.com/baldurk/renderdoc) API header, and the Barlow
  and Michroma fonts
- [LibertyRecomp](https://github.com/OZORDI/LibertyRecomp) and
  [gta4-ps4](https://github.com/plastikman/gta4-ps4): related recompilation work
- Camouflage packs: [Sloth](https://forum.plutonium.pw/user/sloth)
  (SadSlothXL) for Solid Colours, Bubble Gum, Interstellar, Exclusion Zone,
  Classic Camos and the Animated Camos Mod whose look the Animate option
  follows, and [jdhruv](https://forum.plutonium.pw/user/jdhruv) for Diamond
  (threads and licences: [docs/textures.md](docs/textures.md#camouflage-packs))

Their licences: [THIRD_PARTY.md](THIRD_PARTY.md).

## Licence

The code in this repository is licensed under the
[GNU General Public License v3.0 only](LICENSE), as the projects it derives
from are. Third-party components keep their own licences
([THIRD_PARTY.md](THIRD_PARTY.md)).

## Disclaimer

This is an unofficial fan project. It is not affiliated with, endorsed by or
sponsored by Activision, Infinity Ward, Sledgehammer Games or Microsoft.
*Call of Duty* and *Modern Warfare* are trademarks of Activision Publishing,
Inc.; *Xbox 360* and *Xbox LIVE* are trademarks of Microsoft. No game content
is distributed here: you need your own legally obtained copy of the game, and
what you build from it is for your own use only.
