[![Latest release](https://img.shields.io/github/v/release/yassinsolim/bo1-recomp?label=release)](https://github.com/yassinsolim/bo1-recomp/releases/latest) [![Downloads](https://img.shields.io/github/downloads/yassinsolim/bo1-recomp/total?label=downloads)](https://github.com/yassinsolim/bo1-recomp/releases) [![Join our Discord](https://img.shields.io/badge/Discord-join%20our%20server-5865F2?logo=discord&logoColor=white)](https://yassin.app/discord) **Help, news and requests: [join our Discord](https://yassin.app/discord).**

![BO1 Recompiled: an original drawing of the app's emblem, no game art](docs/images/readme/bo1-preview.svg)

# BO1 Recompiled: Call of Duty: Black Ops on Android
[![Black Ops running natively on an AYN Thor: the opening of Operation 40](docs/media/bo1-cutscene.avif)](https://github.com/yassinsolim/bo1-recomp/releases/latest)

*Recorded on an AYN Thor, played from the author's own disc: the opening of Operation 40, 115 FPS on average (the app's own counter, top left).*

A native Android port of *Call of Duty: Black Ops* (2010), recompiled from
**your own Xbox 360 disc**: the campaign, Zombies and the multiplayer with
bots in one app. It is not an emulator and nothing is streamed: the console's
code is translated ahead of time by [XenonRecomp](https://github.com/hedge-dev/XenonRecomp)
and compiled for your device, with a small runtime standing in for the console
(Vulkan graphics, audio, controllers). It is a first release and little
played: **read [Known limits](#known-limits) before you start**.

> **Unofficial fan project.** Not affiliated with or endorsed by Activision,
> Treyarch or Microsoft. This repository contains no game data, no executables
> and no code made from them. You bring your own disc image; everything built
> from it stays on your own devices. **Never upload or share the game code
> package, the extracted files or the generated code**: they contain the game.

**If it runs well for you, a star on GitHub helps others find it.** Questions, device reports and news: [our Discord](https://yassin.app/discord).

Other games: [Modern Warfare 3](https://github.com/yassinsolim/mw3-recomp)
(also builds for Windows) · [Modern Warfare 2](https://github.com/yassinsolim/mw2-recomp) ·
[Call of Duty 4](https://github.com/yassinsolim/cod4-recomp) ·
[Advanced Warfare](https://github.com/yassinsolim/aw-recomp) ·
[Black Ops III](https://github.com/yassinsolim/bo3-recomp) ·
[World at War](https://github.com/yassinsolim/waw-recomp) ·
[Ghosts](https://github.com/yassinsolim/ghosts-recomp)

**Supported devices** (tested = run by the project; nothing else is):

| Device | Chip, GPU | Android | Tested | Measured FPS in Black Ops |
|---|---|---|---|---|
| AYN Thor (120 Hz) | Snapdragon 8 Gen 2, Adreno 740 | 13 | **yes** | 107 to 118 |
| Retroid Pocket Flip 2 (60 Hz) | Snapdragon 865, Adreno 650 | 13 | **yes** | 57 to 60 |
| Any other Snapdragon | Adreno 6xx, 7xx, 8xx | 10 or later | no | none measured |
| Skyth K56 (60 Hz) | Unisoc T620, Mali-G57 MC1 | 14 | **yes, slow** | 13 in Operation 40, 12 in a Nuketown match with six bots (Automatic); 6 with Best looking |
| Other Mali, Xclipse, PowerVR | not measured with this game; Mali-G52, G72, G76 and older not supported | 10 or later | no | none measured |

## Quick start

You need your own *Black Ops* disc as an `.iso` file (7.8 GB), on the device
(the Downloads folder is fine) or on its SD card.

1. **Install the app** from [Releases](https://github.com/yassinsolim/bo1-recomp/releases/latest)
   and open it. It opens on **Set up the game**.
2. **Pick your disc image.** An `.iso` in Downloads or on the SD card is
   usually found by itself: tap **USE THIS FILE**. Otherwise tap **CHOOSE THE
   .ISO FILE** and tap it. The app checks that it is the right game, and only
   reads it.
3. **Build the game.** Tap **BUILD THE GAME** and wait. The campaign (with
   Zombies) and the multiplayer are built together. The first time, Android
   asks to allow notifications and to install the app's build tools: the
   screen says what to tap. Keep the charger in; you can leave the app.
   *Measured: 3 minutes 52 seconds on an AYN Thor, 6 minutes 39 seconds on a
   Retroid Pocket Flip 2.*
4. **Play.** Tap **PLAY**. This port plays the disc's own content, so the
   setup does not ask for map packs. The game's first start asks for the
   brightness, the sound and the screen margins before its menu: that is
   the game.

The app updates itself from this repository's releases. The game plays from
the `.iso` where it is: keep it there.

**If it runs well for you, a star on GitHub helps others find it.** Nothing is locked behind it. Questions, device reports and news: [our Discord](https://yassin.app/discord).

## Official downloads

- The only official APKs are on this project's [GitHub releases page](https://github.com/yassinsolim/bo1-recomp/releases).
- APKs re-uploaded elsewhere (file hosts, Reddit, Discord mirrors) are not ours. They may be modified or out of date, so we can't help with problems they cause.
- The game is never provided. Build it from your own disc image, dumped from a disc you own. We don't link to download sites, and we can't help with downloaded copies.
- Reporting a problem: [open an issue](https://github.com/yassinsolim/bo1-recomp/issues/new/choose) and attach the log (LOG -> SHARE in the app).
- Help, news and requests: our Discord [yassin.app/discord](https://yassin.app/discord). For bugs, attach your log (LOG -> SHARE).
- Privacy: nothing about you or your phone is sent anywhere. This game's app sends no performance reports at all yet ([PRIVACY.md](PRIVACY.md) says what the other ports' opt-in reports hold).

## FAQ

**Where's my .iso?** The app contains no game and downloads none. The `.iso`
is the copy you made of your own Xbox 360 disc. Put it on the device, in
Downloads or on the SD card, and keep it there: the game reads it every time
you play. If the app says a file is another game or a version it does not
support, it is not the disc this app is for (see [What you need](#what-you-need)).

**Is multiplayer included?** Yes: one build makes the campaign and the
multiplayer. **PLAY** starts the campaign; **ZOMBIES**, **MULTIPLAYER** and
**BOTS** are under *Play options*.

**Where are the Zombies maps?** Tap **ZOMBIES** and pick one: Kino der Toten,
"Five" or Dead Ops Arcade, the three on the disc. A console unlocks the last
two as you play; here all three are offered. The later maps were downloads
and are not supported.

**It's slow, or the screen is black.** Open the app, tap **LOG**, then
**SHARE**, and choose **Share the log file**. Then tap **REPORT A PROBLEM**
(or [open an issue](https://github.com/yassinsolim/bo1-recomp/issues/new/choose))
and attach that file.

## What you need

- **Your own *Call of Duty: Black Ops* Xbox 360 disc as an `.iso`**: the
  USA/Europe release of 2010 as it is on the disc (no title update),
  7,838,695,424 bytes. Normal PC disc drives can't read Xbox 360 discs, so
  the dump has to come from a drive that can. Any other disc is refused
  rather than built wrong.
- **An Android 10 or newer device with a Snapdragon 865 or better**, 8 GB of
  RAM recommended. Tested: AYN Thor (Snapdragon 8 Gen 2) and Retroid Pocket
  Flip 2 (Snapdragon 865). On the project's own Mali phone (a Skyth K56,
  Mali-G57 MC1) it sets up and builds, but plays at only about 12 to 13 FPS
  (Known limits); Mali-G52, G72, G76 and older are refused at start-up.
- **The `.iso` stays on the device or its SD card**: the game plays straight
  from it and copies nothing but its two executables.
- **Languages.** The app follows the phone's language (fourteen languages);
  the game is English.

## Supported devices and what to expect

| Device | Tested? | Measured in Black Ops |
|---|---|---|
| Retroid Pocket Flip 2 (Snapdragon 865, Adreno 650, 60 Hz) | **yes** | With sound, the project's recorded checks: Kino der Toten 59.8 FPS over 113 s, Operation 40 56.7 over 124 s (slowest two seconds 42.1), Nuketown with six bots 59.3 over 185 s. Dead Ops Arcade 59.6 over 60 s in the release app. U.S.D.D. to its end 58.6 over 480 s (36.7) |
| AYN Thor (Snapdragon 8 Gen 2, Adreno 740, 120 Hz) | **yes** | With sound, the recorded checks: Kino der Toten 115.9 FPS over 113 s (slowest two seconds 103.9), Operation 40 106.9 over 124 s (75.3), Nuketown with six bots 114.2 over 188 s (75.7). In the release app "Five" 116.3 over 60 s (73.4) and Dead Ops Arcade 118.1 over 60 s (103.7) |
| Any other Snapdragon (Adreno 6xx, 7xx, 8xx) | no | Unknown |
| Skyth K56 (Mali-G57 MC1, 60 Hz) | **yes, slow** | Not smooth, graphics-chip bound: Operation 40 13.1 FPS over 198 s (second visit; slowest hundredth of frames 5.4), Nuketown with six bots 11.8 (3.9), the title and main menu 8.5; with Best looking 5.6, 6.6 and 4.6. Set-up and the 18 min 39 s on-device build worked. Operation 40's first visit can be closed by Android's low-memory killer (Known limits) |
| Other Mali, Xclipse, PowerVR | no | Not measured with this game; Mali-G52, G72, G76 and older are not supported |

## What works

Measured on 28 and 29 November 2026 with the app's defaults, a test build of
this version set up from the disc image on each phone, driven by a scripted
controller. "PC" is the same code built for Windows. The recorded checks are
the project's own ([docs/visualqa.md](docs/visualqa.md)): a run is recorded
and every frame is looked at for flicker, blocks, missing ground, black
frames and stalls.

| | | Seen |
|---|---|---|
| Sound | ✅ | Flip 2, the mix written to a file in Operation 40, Kino der Toten and a Nuketown bots match: speech recognised in all three (the campaign's dialogue, Kino's opening narration, the multiplayer's announcer), tonal like speech and music and not noise (spectral flatness 0.0004 to 0.002, where white noise is about 0.5), nothing clipped, no sound file asked for and not found. A frame of sound for every one asked for (3 to 15 dropped of 30,018 to 37,550). Earlier builds of this port were silent |
| Campaign: the menus, New Game, Operation 40 | ✅ | Thor and Flip 2: the briefing, the bar and the street, recorded and checked, no fault found |
| Campaign: a level's end into the next | ✅ | Flip 2 and PC: U.S.D.D. played to its end, Executive Order loaded by itself and played |
| Saves, Resume Game | ✅ | PC only: the save written, Resume Game loads it |
| Zombies: Kino der Toten | ✅ | Thor and Flip 2: recorded and checked, no fault found, 115.9 and 59.8 FPS. PC: a wall weapon bought, round 6 |
| Zombies: "Five" | ✅ | Thor and Flip 2, from the release app's Zombies entry: its opening scene, then in play (the Thor 116.3 FPS over 60 s). In a test build started the same way on the Flip 2: 500 to 900 points at 59.5 FPS over 90 s, with a test command that kept the player alive. PC: 500 to 3,520 points |
| Zombies: Dead Ops Arcade | ✅ | Thor and Flip 2, from the release app's Zombies entry: the first round completed, 118.1 and 59.6 FPS over 60 s. PC the same |
| Multiplayer with bots (the game's own, from **BOTS**) | ✅ | Thor and Flip 2: Team Deathmatch on Nuketown with six bots, recorded and checked, no fault found |
| Split Screen, System Link | ⚠️ | PC only: a Split Screen match and a System Link match start and play |
| Setting up from the disc image in the app | ✅ | Thor and Flip 2, the release-signed app freshly installed: two steps, the disc image (in Downloads, on the SD card) found by itself, the game built on the phone in 3 min 52 s and 6 min 39 s, the campaign started. On both "Five" and Dead Ops Arcade started from the Zombies entry with that code |

## Known limits

This is a first release. What has **not** been shown:

- **Operation 40 does not hold the Thor's 120**: 106.9 FPS on average, 75.3
  in its slowest two seconds. In the level 39 of 111 seconds are under 108:
  5 while shaders compile for the first time, the others mostly in the
  street, where the renderer's thread needs up to 10.8 ms a frame and
  120 FPS allows 8.3. The main menu's room runs at 97 FPS. Played a second
  time in the same install the level ran at 114.6 FPS with 19 slow
  seconds of 112 (the first time 109.3 with 40).
- **No level was played from start to finish by a person.** One short level
  was played to its end by a script; most of the fifteen were never opened.
- **Operation 40 on the Flip 2 dips the first time it is played**: 56.7 FPS
  on average, 42.1 in its slowest two seconds. Three things, measured: the
  game's main menu (the room, before the level) runs at 46 FPS there, the
  graphics chip's limit; in the level 7 of the 12 slow seconds are shaders
  compiling for the first time; the rest is the street's fight. Played a
  second time in the same install the level ran at 60.2 FPS with one slow
  second of 110 (the first time 59.2 with 6).
- **Zombies from the app's entry start with the game's opening movie**, a
  minute long, as the game starts on a console; Start on a controller skips
  it (the map then loads 14 s after the start, not 60). "Five" then plays
  its own opening scene. A bots match loads at once.
- **A level started over an existing save asks "Save Device Selected"**:
  choose Retry Save.
- **No title update, no map packs or later Zombies maps.**
- **Online play was seen with one phone.** With the network set to a relay
  (**Settings**, **Network**, **Online**), an AYN Thor and a PC met by Find
  Match in a Team Deathmatch and in Zombies on Kino der Toten, as two PC
  copies did. Two phones were not tried and no match was played to its end.
  Find Match joins a lobby of any playlist: you play what its host chose.
  With no network, Xbox LIVE's entries say why they cannot go online
  ([docs/multiplayer.md](docs/multiplayer.md#black-ops-online-29-november-2026)).
- **No performance reports** from this game yet, opt-in or otherwise.
- **Mali: it runs, but at about 12 to 13 FPS.** On the one Mali phone tested,
  a Skyth K56 (Unisoc T620, Mali-G57 MC1, 60 Hz, Android 14, the phone's own
  driver, whose self-test passed), the release-signed v0.1.5 app found the
  disc in Downloads by itself, checked it and built the game in 18 min 39 s,
  longer than the app's "3 to 15 minutes" for a recent phone (239 files, eight
  compilers, 3.0 GB of memory free at the least).
  The Automatic preset held the game to 30 FPS, which the phone did not
  reach. The title screen and main
  menu ran at 8.5 FPS over 61 s on the first start (the slowest hundredth of
  frames 4.2; the graphics chip 103 ms a frame). Operation 40's second visit
  ran at 13.1 FPS over 198 s of play (the slowest hundredth of frames 5.4;
  the graphics chip 80 ms a frame), and a Team Deathmatch on Nuketown with
  six Regular bots at 11.8 FPS over 184 s (3.9; 87 ms a frame). With Best
  looking the menu runs at 4.6 FPS, Operation 40 at 5.6 and Nuketown at 6.6.
  Every run was held back by the graphics chip, not the processor. This is
  not playable smoothly. The pictures were drawn right: the bar's cutscene,
  the HUD, Nuketown with its bots, the minimap. Kino der Toten, measured on
  v0.1.1 at 15.6 FPS (58 ms a frame), was not measured again. A longer
  session was not tried on it.
- **Known issue: on a 6 GB phone, Operation 40's first visit can be closed
  by Android's low-memory killer.** On the Skyth K56 (5.8 GB) Android closed
  the game about 69 s into the level, while the game held 3.84 GB; the
  second visit played at 13.1 FPS. The published app peaks the same (3.7 to
  3.9 GB in the same level), so this is not new in this update, and it is
  not fixed.
- **Only three devices have run it.** Anything that is not a Snapdragon with
  an Adreno GPU, or the one Mali above, may not start at all.

What has been checked and what is open, in detail:
[docs/BO1-BRINGUP.md](docs/BO1-BRINGUP.md).

**Everything is unlocked** from the start (Settings → Unlocks → "Unlock
everything", on by default); what you earn yourself is kept
([docs/unlocks.md](docs/unlocks.md)).

## Graphics settings and touch controls

**Settings → Graphics** has the same five presets as the other ports
(Automatic, Battery saver, Balanced, Best looking, Custom), a sixth of its
own, **Lowest** (no sun shadows, no depth of field, a smaller 3D scene: for
a device the others are too much for; the main menu's room is darker under
it, since the lamp over its table goes with its shadow), and an
**Advanced…** page; in a game, **Menu → Graphics** has the same. No
controller is needed: the stick at the bottom left moves, dragging on the
right half of the screen looks, and **Menu → Edit controls** moves, resizes
or hides any button ([docs/android.md](docs/android.md#looking-by-touch)).
The touch controls were not tried in this game.
**Menu button: shown / hidden** (**Settings → Controls** and the game's menu)
hides the Menu button; then press ◀◀ and ▶ together on the screen (Select +
Start together on a controller) or use Android's Back to open the menu.

## Troubleshooting

| Problem | What to do |
|---|---|
| "This is …, but not a version of the disc this app supports" | The `.iso` is not the USA/Europe disc this port was made for |
| "Your .iso file is not where it was" | The SD card is out, or the `.iso` was moved: put it back, or tap the large button and pick it again |
| The build stopped or failed | Tap **Retry**: what was done is kept. If it fails again, tap **Share log** and attach the file to an issue |
| Black screen | Within half a minute the app says why: try the other driver it offers and send **Share log** |

<details>
<summary><b>For developers</b></summary>

This is the same code as [mw3-recomp](https://github.com/yassinsolim/mw3-recomp);
the repositories differ only in which app their releases carry.

- How it works: [docs/BO1-BRINGUP.md](docs/BO1-BRINGUP.md),
  [docs/ANDROID-ARCHITECTURE.md](docs/ANDROID-ARCHITECTURE.md),
  [docs/runtime.md](docs/runtime.md), [docs/rendering.md](docs/rendering.md).
- Building on a PC: `setup\setup.cmd -Game bo1` (Windows, 4 min 16 s with
  the recompiled code there) or `bash setup/setup.sh --game bo1` (Linux;
  5 min 26 s from a fresh clone under WSL). `-Build pc` was not tried.
- The app and the game code are two packages, checked against each other when
  the game starts: [docs/game-library.md](docs/game-library.md). The app
  carries no game code; `tools/check_runtime_apk.py` refuses one that does.
- Releasing: [docs/android-releases.md](docs/android-releases.md). Changes:
  [CHANGELOG.md](CHANGELOG.md).
- `tools/check_no_game_files.py` refuses commits that carry game data. Never
  commit or publish anything from `bo1/`, `ppc_*/`, `out/` or a build folder.

</details>

## Credits

The same as [mw3-recomp's](https://github.com/yassinsolim/mw3-recomp#credits):
[mw2-recompiled](https://github.com/PaulCombal/mw2-recompiled),
mw2-android and [flavinxs0/mw2-android](https://github.com/flavinxs0/mw2-android),
[XenonRecomp](https://github.com/hedge-dev/XenonRecomp),
[Xenia](https://github.com/xenia-project/xenia), [LLVM](https://github.com/llvm/llvm-project),
[libadrenotools](https://github.com/bylaws/libadrenotools) and
[Mesa Turnip](https://gitlab.freedesktop.org/mesa/mesa). A Windows
recompilation of this game exists,
[LucioXerus/bo1-recomp](https://github.com/LucioXerus/bo1-recomp); its README
was read for facts and no code was copied. Licences: [THIRD_PARTY.md](THIRD_PARTY.md).

## Licence

The code in this repository is licensed under the
[GNU General Public License v3.0 only](LICENSE), as the projects it derives
from are. Third-party components keep their own licences
([THIRD_PARTY.md](THIRD_PARTY.md)).

## Disclaimer

This is an unofficial fan project. It is not affiliated with, endorsed by or
sponsored by Activision, Treyarch or Microsoft. *Call of Duty* and *Call of
Duty: Black Ops* are trademarks of Activision Publishing, Inc.; *Xbox 360*
and *Xbox LIVE* are trademarks of Microsoft. No game content is distributed
here: you need your own legally obtained copy of the game, and what you build
from it is for your own use only.
