[![Latest release](https://img.shields.io/github/v/release/yassinsolim/ghosts-recomp?label=release)](https://github.com/yassinsolim/ghosts-recomp/releases/latest) [![Downloads](https://img.shields.io/github/downloads/yassinsolim/ghosts-recomp/total?label=downloads)](https://github.com/yassinsolim/ghosts-recomp/releases) [![Join our Discord](https://img.shields.io/badge/Discord-join%20our%20server-5865F2?logo=discord&logoColor=white)](https://yassin.app/discord) **Help, news and requests: [join our Discord](https://yassin.app/discord).**

![Ghosts Recompiled: an original drawing of the app's emblem, no game art](docs/images/readme/ghosts-preview.svg)

# Ghosts Recompiled: Call of Duty: Ghosts on Android
[![Ghosts running natively on an AYN Thor: the prologue](docs/media/ghosts-cutscene.avif)](https://github.com/yassinsolim/ghosts-recomp/releases/latest)

*Recorded on an AYN Thor, played from the author's own discs: the opening of the prologue, 120 FPS on average (the app's own counter, top left).*

A native Android port of *Call of Duty: Ghosts* (2013), recompiled from
**your own two Xbox 360 discs**: the campaign, the multiplayer with bots,
Extinction and Squads in one app. It is not an emulator and nothing is
streamed: the console's code is translated ahead of time by
[XenonRecomp](https://github.com/hedge-dev/XenonRecomp) and compiled for your
device, with a small runtime standing in for the console (Vulkan graphics,
audio, controllers). It is a first release and little played: **read
[Known limits](#known-limits) before you start**.

> **Unofficial fan project.** Not affiliated with or endorsed by Activision,
> Infinity Ward or Microsoft. This repository contains no game data, no
> executables and no code made from them. You bring your own disc images;
> everything built from them stays on your own devices. **Never upload or
> share the game code package, the extracted files or the generated code**:
> they contain the game.

**If it runs well for you, a star on GitHub helps others find it.** Questions, device reports and news: [our Discord](https://yassin.app/discord).

Other games: [Modern Warfare 3](https://github.com/yassinsolim/mw3-recomp)
(also builds for Windows) · [Modern Warfare 2](https://github.com/yassinsolim/mw2-recomp) ·
[Call of Duty 4](https://github.com/yassinsolim/cod4-recomp) ·
[Advanced Warfare](https://github.com/yassinsolim/aw-recomp) ·
[Black Ops III](https://github.com/yassinsolim/bo3-recomp) ·
[World at War](https://github.com/yassinsolim/waw-recomp) ·
[Black Ops](https://github.com/yassinsolim/bo1-recomp)

**Supported devices** (tested = run by the project; nothing else is):

|Device|Chip, GPU|Tested|Measured FPS in Ghosts|
|---|---|---|---|
|AYN Thor (120 Hz)|Snapdragon 8 Gen 2, Adreno 740|**yes**|118 to 119|
|Retroid Pocket Flip 2 (60 Hz)|Snapdragon 865, Adreno 650|**yes**|60|
|Any other Snapdragon|Adreno 6xx, 7xx, 8xx|no|none measured|
|Skyth K56 (60 Hz)|Unisoc T620, Mali-G57 MC1|**yes, slow**|60 at the title, 26 in Ghost Stories, 24 in a Prison Break match with six bots (Automatic); 9 with Best looking|
|Other Mali, Xclipse, PowerVR|not measured with this game; Mali-G52, G72, G76 and older not supported|no|none measured|

Per mode: [Supported devices and what to expect](#supported-devices-and-what-to-expect).

## Quick start

No PC is needed. *Ghosts* came on **two discs**, and the port needs both:
the **game disc** (Disc 1) and the **install disc** (Disc 2), each as an
`.iso` file of 8.7 GB, on the device (the Downloads folder is fine) or on
its SD card. That is 17.5 GB: a device without that much free space needs a
memory card.

1. **Install the app** from [Releases](https://github.com/yassinsolim/ghosts-recomp/releases/latest)
   and open it. It opens on **Set up the game**.
2. **Pick your two disc images.** An `.iso` in Downloads is usually found
   by itself: tap **USE THIS FILE**. Otherwise tap **CHOOSE THE .ISO FILE**
   and tap it (you can select both at once). With both in one folder the
   second is taken along; if not, the app asks for it next. The app checks
   that they are the right game, and only reads them.
3. **Build the game.** Tap **BUILD THE GAME** and wait. The campaign and the
   multiplayer (with Extinction and Squads) are built together. The first
   time, Android asks to allow notifications and to install the app's build
   tools: the screen says what to tap. Keep the charger in; you can leave
   the app, and a notification shows how far it is.
4. **Play.** Tap **PLAY** for the campaign. **MULTIPLAYER**, **BOTS** and
   **EXTINCTION, SQUADS** are under *Play options*. The game's first start
   asks for the brightness and the screen margins before its menu: that is
   the game.

The app updates itself from this repository's releases. The game plays from
the two `.iso` files where they are: keep both there.

**What the install disc is for.** The game disc has every level and map.
The install disc holds one package the console copied to its hard disk: the
campaign's loading movies and one pack of streamed images. The app reads it
out of the install disc's image; without it the campaign is not complete.

**If it runs well for you, a star on GitHub helps others find it.** Nothing is locked behind it. Questions, device reports and news: [our Discord](https://yassin.app/discord).

## Official downloads

- The only official APKs are on this project's [GitHub releases page](https://github.com/yassinsolim/ghosts-recomp/releases).
- APKs re-uploaded elsewhere (file hosts, Reddit, Discord mirrors) are not ours. They may be modified or out of date, so we can't help with problems they cause.
- The game is never provided. Build it from your own disc images, dumped from discs you own. We don't link to download sites, and we can't help with downloaded copies.
- Reporting a problem: [open an issue](https://github.com/yassinsolim/ghosts-recomp/issues/new/choose) and attach the log (LOG -> SHARE in the app).
- Help, news and requests: our Discord [yassin.app/discord](https://yassin.app/discord). For bugs, attach your log (LOG -> SHARE).
- Privacy: nothing about you or your phone is sent anywhere. This game's app sends no performance reports at all yet ([PRIVACY.md](PRIVACY.md) says what the other ports' opt-in reports hold).

## FAQ

**Where are my .iso files?** The app contains no game and downloads none.
The two `.iso` files are the copies you made of your own Xbox 360 discs. Put
both on the device, in Downloads or on the SD card, and keep them there: the
game reads them every time you play. If the app says a file is another game
or a version it does not support, it is not the disc this app is for (see
[What you need](#what-you-need)).

**Which disc is which?** Give the app both and it sorts them out. Disc 1 is
the game disc, Disc 2 the install disc.

**Is multiplayer included?** Yes: one build makes the campaign and the
multiplayer. **PLAY** starts the campaign; **MULTIPLAYER**, **BOTS** and
**EXTINCTION, SQUADS** are under *Play options*.

**Where are Extinction and Squads?** Tap **EXTINCTION, SQUADS** and pick
one. On a console they are in the campaign's main menu, Extinction only once
it is unlocked; here both are offered from the start.

**The game says a file could not be read.** One of the two images is not
where it was, or is a cut-short copy: the app says which file the game asked
for. Copy the image again.

**It's slow, or the screen is black.** Open the app, tap **LOG**, then
**SHARE**, and choose **Share the log file**. Then tap **REPORT A PROBLEM**
(or [open an issue](https://github.com/yassinsolim/ghosts-recomp/issues/new/choose))
and attach that file.

## What you need

- **Both of your own *Call of Duty: Ghosts* Xbox 360 discs as `.iso` files**:
  the USA/Europe release of 2013 as it is on the discs (no title update),
  each image 8,738,846,720 bytes. Normal PC disc drives can't read Xbox 360
  discs, so the dumps have to come from a drive that can. Any other disc is
  refused rather than built wrong.
- **An Android 10 or newer device with a Snapdragon 865 or better**, 8 GB of
  RAM recommended, and 17.5 GB free for the two images (or a memory card).
  Tested: AYN Thor (Snapdragon 8 Gen 2) and Retroid Pocket Flip 2
  (Snapdragon 865). On the project's own Mali phone (a Skyth K56, Mali-G57
  MC1) it sets up and builds, but plays at only about 24 to 26 FPS
  (Known limits); Mali-G52, G72, G76
  and older are not supported.
- **Languages.** The app follows the phone's language (fourteen languages);
  the game was run in English only.

## Supported devices and what to expect

Measured on 1 December 2026 with the app's default graphics preset, driven
by a scripted controller; the figure in brackets is the slowest two seconds
of the run. Squads is from 30 November.

| | Retroid Pocket Flip 2 (Adreno 650, 60 Hz) | AYN Thor (Adreno 740, 120 Hz) |
|---|---|---|
| Main menu | 60 | 119 |
| Campaign: Ghost Stories | 59.9 over 121 s (53.0) | 118.4 over 60 s (106.6) |
| Multiplayer: Team Deathmatch on Prison Break, 3 bots a side | 59.9 over 181 s (55.7) | 118.0 over 181 s (96.5) |
| Extinction: Point of Contact, the drill planted at the first hive | 60.0 over 121 s (57.3) | 117.7 over 120 s (77.3) |
| Squads: Safeguard on Prison Break | 60.0 over 60 s (59.0) | not measured |

The Skyth K56 (Mali-G57 MC1, 60 Hz), with the Automatic preset and the
release-signed app of the next update, set up from both discs and built the
game itself (30 min 22 s): title screen 60 FPS, Ghost Stories 26.1 over 181
s (13.1), a Prison Break match with three bots a side 23.6 over the last 172
s of it (the match from its start 19.7, 4.4); with Best looking, Ghost
Stories 9.3 and Prison Break 9.0. No black patches in Ghost Stories. Squads
and Extinction were not run again on it.

The release gate of v0.1.0, also 1 December: the release-signed app set up
from the two disc images and built the game on the phone (Thor 6 min 12 s,
Flip 2 10 min 37 s), then played from that build. Thor: Ghost Stories 118.8
over 241 s (102.7), Team Deathmatch on Prison Break with six bots 118.1
over 120 s (104.6), Extinction 118.8 over 120 s (109.7). Flip 2: Ghost
Stories 59.9 over 181 s (49.6), the same match 59.7 over 181 s (47.8),
Squads' Safeguard 60.0 over 60 s (59.5).

## What works

| | | Seen |
|---|---|---|
| Setup from the two disc images | ✅ | Thor and Flip 2: both images in one folder, one tap takes both, the game built on the phone (Thor 6 min 12 s, Flip 2 10 min 37 s), played from the images with nothing copied. The K56 too, in 30 min 22 s |
| Campaign: the menus, New Game, Ghost Stories | ✅ | Thor and Flip 2: the loading movie out of the install disc's package, the opening played, a checkpoint written; Resume Game loads it (Thor) |
| Multiplayer with bots (the game's own, from **BOTS**) | ✅ | Thor and Flip 2: Team Deathmatch on Prison Break, three bots a side, the bots score |
| Extinction (from **EXTINCTION, SQUADS**) | ✅ | Thor and Flip 2: Point of Contact alone, the drill planted and the hive drilled, the aliens fought to the match's end. The first hive destroyed on the Flip 2 the day before and on PC |
| Squads | ⚠️ | Flip 2 and PC: Safeguard starts and plays; see Known limits |
| Online (Find Match, Private Match) | ⚠️ | PC only, through the project's relay: two copies met in a public and in a private Team Deathmatch. Not tried between phones |
| Everything unlocked | ✅ | PC: weapons, attachments, perks and the ten squad members read as unlocked with 0 Squad Points; nothing is written to your profile, and turning the switch off brings the prices back |
| Field of view, looking by touch | ✅ | Thor: both in a match and in Ghost Stories |

## Known limits

This is a first release. What is **not** right, or has not been shown:

- **Squads, Safeguard: no round with enemies was survived.** Round 1 is the
  mode's twenty-second loot round and ends as it should. In round 2, the
  first with enemies, the project's scripted player was downed after one or
  two kills every time, so a wave's end and what follows it were never
  seen. The Friendly Bots setting of the lobby puts nobody beside you.
  Nothing points at a fault of the port, but nobody has shown there is none.
- **No match was played as a squad member unlocked by the switch.** The
  other nine squad members can be chosen and given loadouts at 0 Squad
  Points; a match as one of them was not played.
- **No level was played from start to finish.** Only the first level's
  opening was played; most of the eighteen were never opened.
- **Extinction beyond the first hive was not played**, and only alone.
- **Once, Extinction stayed black from the start.** In one start of the
  release gate's tests on the Flip 2 the game drew nothing and loaded no
  textures for the whole run; the next start played. The cause is not
  known: if it happens to you, quit from the menu, start again and
  **Share log**.
- **Sound was never judged by ear**: the mixer runs and drops nothing, and
  that is all that was measured.
- **The other languages on the install disc were not tried.**
- **No title update, no map packs.** The app takes the discs' content only.
- **Online play was not tried on a phone against another player.**
- **No performance reports** from this game yet, opt-in or otherwise.
- **Mali: it runs, but slowly.** On the
  one Mali phone tested, a Skyth K56 (Unisoc T620, Mali-G57 MC1, 60 Hz,
  Android 14, the phone's own driver, whose self-test passed), the
  release-signed v0.1.3 app took both discs with one tap and built the game
  in 30 min 22 s, longer than the app's "3 to 15 minutes" for a recent phone
  (395 files, eight compilers, 2.9 GB of memory free at the least). The
  Automatic preset held the game to 30 FPS, which the phone did not reach.
  The title screen ran at 60 FPS. Ghost Stories ran at 26.1 FPS over 181 s
  of play (the slowest hundredth of frames 13.1; the graphics chip 38 ms a
  frame), and a Local Play Team Deathmatch on Prison Break with three bots
  on each side at 23.6 FPS over the last 172 s of the match (19.7 from its
  start, 4.4, while shaders compiled under the team and loadout menus). With
  Best looking Ghost Stories ran at 9.3 FPS and Prison Break at 9.0. Every
  run was held back by the graphics chip, not the processor. The picture
  was right: foliage, rocks and ground drawn whole, with no black patch in
  10 frames of Ghost Stories with either preset (the v0.1.0 run saw large
  black patches there; their cause was not found). Extinction, measured on
  v0.1.0 at 25.4 FPS over 174 s
  (11.4 for the slowest hundredth of frames), was not run again. Squads and
  a longer session were not tried on it.
- **Only three devices have run it.** Anything that is not a Snapdragon
  with an Adreno GPU, or the one Mali above, may not start at all.
- **Windows only (building from source): a second copy's window can stay
  frozen.** With other games' windows on the same desktop, NVIDIA's Vulkan
  driver at times does not return from creating the window's swapchain; the
  copy shows no frame. It is not this game's code and does not happen on
  Android. A run that hangs this way while closing now ends by itself after
  15 seconds; one that hangs at its first frame has to be ended by hand.

What has been checked and what is open, in detail:
[docs/GHOSTS-BRINGUP.md](docs/GHOSTS-BRINGUP.md).

**Everything is unlocked** from the start (Settings → Unlocks → "Unlock
everything", on by default); what you earn yourself is kept
([docs/unlocks.md](docs/unlocks.md)).

## Graphics settings and touch controls

**Settings → Graphics** has the same five presets as the other ports
(Automatic, Battery saver, Balanced, Best looking, Custom) and an
**Advanced…** page; in a game, **Menu → Graphics** has the same. No
controller is needed: the stick at the bottom left moves, dragging on the
right half of the screen looks, and **Menu → Edit controls** moves, resizes
or hides any button ([docs/android.md](docs/android.md#looking-by-touch)).
**Menu button: shown / hidden** (**Settings → Controls** and the game's menu)
hides the Menu button; then press ◀◀ and ▶ together on the screen (Select +
Start together on a controller) or use Android's Back to open the menu.

## Troubleshooting

| Problem | What to do |
|---|---|
| "This is …, but not a version of the disc this app supports" | The `.iso` is not the USA/Europe disc this port was made for |
| The app asks for the second disc | Give it the other image: it needs the game disc and the install disc |
| "Your .iso file is not where it was" | The SD card is out, or an `.iso` was moved: put it back, or tap the large button and pick it again |
| "The game could not read your disc image" | An image is cut short or damaged; the message names the file. Copy the image again |
| The build stopped or failed | Tap **Retry**: what was done is kept. If it fails again, tap **Share log** and attach the file to an issue |
| Black screen | Within half a minute the app says why: try the other driver it offers and send **Share log** |

<details>
<summary><b>For developers</b></summary>

This is the same code as [mw3-recomp](https://github.com/yassinsolim/mw3-recomp);
the repositories differ only in which app their releases carry.

- How it works: [docs/GHOSTS-BRINGUP.md](docs/GHOSTS-BRINGUP.md),
  [docs/ANDROID-ARCHITECTURE.md](docs/ANDROID-ARCHITECTURE.md),
  [docs/runtime.md](docs/runtime.md), [docs/rendering.md](docs/rendering.md).
  The game is built as Advanced Warfare is: that game's Xbox 360 build is a
  later build of the same engine.
- Building on a PC: `setup\setup.cmd -Game ghosts -Iso <game disc> -InstallIso <install disc>`
  (Windows, 5 min 44 s) or `bash setup/setup.sh --game ghosts --iso <game disc> --install-iso <install disc>`
  (Linux; 7 min 4 s from a fresh clone under WSL).
- The app and the game code are two packages, checked against each other when
  the game starts: [docs/game-library.md](docs/game-library.md). The app
  carries no game code; `tools/check_runtime_apk.py` refuses one that does.
- Releasing: [docs/android-releases.md](docs/android-releases.md). Changes:
  [CHANGELOG.md](CHANGELOG.md).
- `tools/check_no_game_files.py` refuses commits that carry game data. Never
  commit or publish anything from `ghosts/`, `ppc_*/`, `out/` or a build folder.

</details>

## Credits

The same as [mw3-recomp's](https://github.com/yassinsolim/mw3-recomp#credits):
[mw2-recompiled](https://github.com/PaulCombal/mw2-recompiled),
mw2-android and [flavinxs0/mw2-android](https://github.com/flavinxs0/mw2-android),
[XenonRecomp](https://github.com/hedge-dev/XenonRecomp),
[Xenia](https://github.com/xenia-project/xenia), [LLVM](https://github.com/llvm/llvm-project),
[libadrenotools](https://github.com/bylaws/libadrenotools) and
[Mesa Turnip](https://gitlab.freedesktop.org/mesa/mesa). Licences:
[THIRD_PARTY.md](THIRD_PARTY.md).

## Licence

The code in this repository is licensed under the
[GNU General Public License v3.0 only](LICENSE), as the projects it derives
from are. Third-party components keep their own licences
([THIRD_PARTY.md](THIRD_PARTY.md)).

## Disclaimer

This is an unofficial fan project. It is not affiliated with, endorsed by or
sponsored by Activision, Infinity Ward or Microsoft. *Call of Duty* and *Call
of Duty: Ghosts* are trademarks of Activision Publishing, Inc.; *Xbox 360*
and *Xbox LIVE* are trademarks of Microsoft. No game content is distributed
here: you need your own legally obtained copy of the game, and what you build
from it is for your own use only.
