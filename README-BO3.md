[![Latest release](https://img.shields.io/github/v/release/yassinsolim/bo3-recomp?label=release)](https://github.com/yassinsolim/bo3-recomp/releases/latest) [![Downloads](https://img.shields.io/github/downloads/yassinsolim/bo3-recomp/total?label=downloads)](https://github.com/yassinsolim/bo3-recomp/releases) [![Join our Discord](https://img.shields.io/badge/Discord-join%20our%20server-5865F2?logo=discord&logoColor=white)](https://yassin.app/discord) **Help, news and requests: [join our Discord](https://yassin.app/discord).**

# BO3 Recompiled: Call of Duty: Black Ops III on Android
[![Black Ops III running natively on an AYN Thor: the flyover that opens Shadows of Evil, then the start of a solo game](docs/media/bo3-cutscene.avif)](https://github.com/yassinsolim/bo3-recomp/releases/latest)

*Recorded on an AYN Thor, played from the author's own disc: the rainy city flyover that opens Shadows of Evil, then the player's starting alley in a solo Zombies game, 105 FPS on average there (the app's own counter, top left).*

A native Android port of *Call of Duty: Black Ops III*, recompiled from
**your own Xbox 360 disc and title update**: the multiplayer and the zombies
in one app. It is not an emulator and nothing is streamed: the console's code
is translated ahead of time by [XenonRecomp](https://github.com/hedge-dev/XenonRecomp)
and compiled for your device, with a small runtime standing in for the console
(Vulkan graphics, audio, controllers). It is the newest of the ports and
the least played: **read [Known limits](#known-limits) before you start**.

> **Unofficial fan project.** Not affiliated with or endorsed by Activision,
> Treyarch or Microsoft. This repository contains no game data, no executables
> and no code made from them. You bring your own disc image and your own
> console's title update; everything built from them stays on your own
> devices. **Never upload or share the game code package, the APKs built from
> it, the extracted files or the generated code**: they contain the game.

**If it runs well for you, a star on GitHub helps others find it.** Questions, device reports and news: [our Discord](https://yassin.app/discord).

Other games: [Modern Warfare 3](https://github.com/yassinsolim/mw3-recomp)
(also builds for Windows) · [Modern Warfare 2](https://github.com/yassinsolim/mw2-recomp) ·
[Call of Duty 4](https://github.com/yassinsolim/cod4-recomp) ·
[Advanced Warfare](https://github.com/yassinsolim/aw-recomp) ·
[World at War](https://github.com/yassinsolim/waw-recomp) ·
[Black Ops](https://github.com/yassinsolim/bo1-recomp) ·
[Ghosts](https://github.com/yassinsolim/ghosts-recomp)

**Supported devices** (tested = run by the project; nothing else is):

| Device | Chip, GPU | Android | Tested | Measured FPS in Black Ops III |
|---|---|---|---|---|
| AYN Thor (120 Hz) | Snapdragon 8 Gen 2, Adreno 740 | 13 | **yes** | 103 to 118 |
| Retroid Pocket Flip 2 (60 Hz) | Snapdragon 865, Adreno 650 | 13 | **yes** | 59 to 60 |
| Any other Snapdragon | Adreno 6xx, 7xx, 8xx | 10 or later | no | none measured |
| Skyth K56 (60 Hz) | Unisoc T620, Mali-G57 MC1 | 14 | **yes, playable but slow** | 10 to 11 in a Combine match with three bots a side, 11 in Shadows of Evil (Automatic); 7 to 8 with Best looking; the whole map drawn |
| Other Mali, Xclipse, PowerVR | not measured with this game; Mali-G52, G72, G76 and older not supported | 10 or later | no | none measured |

## Quick start

No PC is needed to build, but you need two things off your own Xbox 360:

- your *Black Ops III* disc as an `.iso` file (8.7 GB), on the device (the
  Downloads folder is fine) or on its SD card;
- the folder `Content\0000000000000000\4156091D` from the console's hard
  drive (4 GB with two map packs, 2 GB without), which holds the free **title
  update 5** (in `000B0000`) and **Compatibility Packs 1 and 2** (in
  `00000002`, beside your map packs). The disc alone has no maps: the console
  downloads these with the update, and the game is built from them.
  [How to copy them off the console](#copying-the-title-update-off-your-console).

1. **Install the app** from [Releases](https://github.com/yassinsolim/bo3-recomp/releases/latest)
   and open it. It opens on **Set up the game**.
2. **Pick your disc image.** An `.iso` in Downloads is usually found by
   itself: tap **USE THIS FILE**. Otherwise tap **CHOOSE THE .ISO FILE** and
   tap it. The app checks that it is the right game, and only reads it.
3. **Add your title update.** Tap **CHOOSE THE 4156091D FOLDER** and pick the
   folder you copied off the console (or **Choose the files** and select
   them). The app copies this game's packages, checks each against its own
   hashes, and says by name what is still missing or what is not a Black
   Ops III package.
4. **Build the game.** Tap **BUILD THE GAME** and wait: about 8 minutes on
   the AYN Thor and 14 on the Retroid Pocket Flip 2. The multiplayer and the
   zombies are built together. The first time, Android asks to allow
   notifications and to install the app's build tools: the screen says what
   to tap. Keep the charger in; you can leave the app, and a notification
   shows how far it is.
5. **Play.** Map packs in the folder you chose are added already; tap
   **CONTINUE WITHOUT DLC** or add more, then **PLAY**. **PLAY** starts the
   multiplayer; **ZOMBIES** is under *Play options*.

| Step 1: your disc image | Step 2: your title update | Step 3: the build |
|---|---|---|
| ![Step 1 of the setup: Pick your disc image](docs/images/readme/bo3-setup-1.png) | ![Step 2 of the setup: Add your title update, with what is still needed](docs/images/readme/bo3-setup-2.png) | ![Step 3 of the setup: Build the game, with one progress bar](docs/images/readme/bo3-setup-3.png) |

| Step 4: your map packs (optional) | Ready to play |
|---|---|
| ![Step 4 of the setup: Optional: add your map packs](docs/images/readme/bo3-setup-4.png) | ![The setup's last screen: Ready to play, with the button Play](docs/images/readme/bo3-setup-5.png) |

The app updates itself. If an update needs the game built again, the app
does it by itself in the background, or the large button says **UPDATE THE
GAME**; nothing is asked for again.

Once the game is built you can uninstall **CoD recompilation build tools**
in Android Settings to save space. All the ports share it: uninstall it only
when none of them is building. If a later update needs the game built again,
the app downloads the tools again and Android asks you to install them.

**If it runs well for you, a star on GitHub helps others find it.** Nothing is locked behind it. Questions, device reports and news: [our Discord](https://yassin.app/discord).

## Official downloads

- The only official APKs are on this project's [GitHub releases page](https://github.com/yassinsolim/bo3-recomp/releases).
- APKs re-uploaded elsewhere (file hosts, Reddit, Discord mirrors) are not ours. They may be modified or out of date, so we can't help with problems they cause.
- The game is never provided. Build it from your own disc image and your own console's title update. We don't link to download sites, and we can't help with downloaded copies.
- Reporting a problem: [open an issue](https://github.com/yassinsolim/bo3-recomp/issues/new/choose) and attach the log (LOG -> SHARE in the app, or **REPORT A PROBLEM**).
- Help, news and requests: our Discord [yassin.app/discord](https://yassin.app/discord). For bugs, attach your log (LOG -> SHARE).
- Privacy: nothing about you or your phone is sent anywhere unless you turn on anonymous performance reports, which are off until you say yes. What they hold, and what is never sent: [PRIVACY.md](PRIVACY.md).

## FAQ

**Why does it want my title update?** On the Xbox 360 the disc of *Black Ops
III* has only the game's core files: its multiplayer maps, the zombies and
the menus came with title update 5 and Compatibility Packs 1 and 2, which the
console downloads. Both of the app's halves are built from the disc's
executables as the update patches them, and the packs are read where they
lie. Without both Compatibility Packs the multiplayer only says that required
content has to be downloaded; the app names any pack still missing, or listed
and unusable, and why.

**Build or install?** Neither is a choice: tap the one large button (**SET UP
THE GAME**, later **CONTINUE SETUP**). It asks for your `.iso`, then your
title update, then builds the game. The game plays from the `.iso` where it
is; the update and packs are copied into the app.

**Where's my .iso?** The app contains no game and downloads none. The `.iso`
is the copy you made of your own disc. Put it on the device, in Downloads or
on the SD card, and keep it there. If the app says a file is another game or
a version it does not support, it is not the disc this app is for (see
[What you need](#what-you-need)).

**It's slow, or the screen is black.** Open the app, tap **LOG**, then
**SHARE**, and choose **Share the log file**. Then tap **REPORT A PROBLEM**
(or [open an issue](https://github.com/yassinsolim/bo3-recomp/issues/new/choose))
and attach that file.

## What you need

- **Your own *Call of Duty: Black Ops III* Xbox 360 disc as an `.iso`** (the
  USA/Europe release of 2015, 8.7 GB). Normal PC disc drives can't read Xbox
  360 discs, so the dump has to come from a drive that can. Any other disc is
  refused rather than built wrong.
- **Title update 5 and Compatibility Packs 1 and 2** from your console's
  hard drive (below). Map packs (The Giant, Awakening) are optional.
- **An Android 10 or newer device with a Snapdragon 865 or better**, 8 GB of
  RAM recommended. Tested: AYN Thor (Snapdragon 8 Gen 2) and Retroid Pocket
  Flip 2 (Snapdragon 865). On the project's own Mali phone (a Skyth K56,
  Mali-G57 MC1) it is playable but slow: a multiplayer match draws the whole
  map at about 10 to 11 FPS (Known limits); Mali-G52, G72, G76 and older are
  refused at start-up.
- **Space:** the `.iso` stays where it is; the title update and packs take
  2 to 4 GB in the app, and the build needs about 1 GB free while it works.

## Copying the title update off your console

Either way the files are only read, and they stay yours.

- **With the drive in a PC.** Take the hard drive out of the console,
  connect it with a SATA-to-USB adapter, and open it with a tool that reads
  the console's FATX format (FATXplorer, Xplorer360 and others). Copy the
  folder `Content\0000000000000000\4156091D` from its data partition to the
  phone. Windows offers to format the drive when it is connected: do not.
  This gets everything, the title update included.
- **With a USB drive.** On the console: Settings, Storage, the hard drive,
  Games and Apps, *Black Ops III*; copy its items (the Compatibility Packs
  and map packs) to a USB drive the console formatted, and open that drive
  on a PC with Horizon, USB XTAF Explorer or a similar tool. The title
  update may not be listed there; then use the way above.

More on the files and what the app checks: [docs/dlc.md](docs/dlc.md).

## Supported devices and what to expect

| Device | Tested? | What to expect in Black Ops III |
|---|---|---|
| AYN Thor (Snapdragon 8 Gen 2, Adreno 740, 120 Hz) | **yes, every release** | 103 to 118 FPS (Shadows of Evil 103.5, The Giant 114.1, multiplayer on Combine 118.3) |
| Retroid Pocket Flip 2 (Snapdragon 865, Adreno 650, 60 Hz) | **yes, every release** | 59 to 60 FPS (Shadows of Evil 59.7, The Giant 59.4, multiplayer on Combine 60.3) |
| Any other Snapdragon (Adreno 6xx, 7xx, 8xx) | no | Unknown. Tell us with a performance report |
| Skyth K56 (Unisoc T620, Mali-G57 MC1, 60 Hz) | yes, 1 and 9 December 2026 | **Playable but slow.** Setup and the 36-minute build work (40 min 55 s on 9 December, on a hot phone); the title screen runs at 47 to 52 FPS and the menus at 13 to 20, a bots match on Combine at 10 to 11 FPS (16.0 measured on 1 December), Shadows of Evil at 11.4 (1% low 3.7), with the whole map drawn; with Best looking 7.2 and 7.9 |
| Other Mali, Xclipse, PowerVR | no | Not measured with this game |

## What works

Measured on 27, 28 and 29 November 2026 on an AYN Thor (Snapdragon 8 Gen 2,
120 Hz) and a Retroid Pocket Flip 2 (Snapdragon 865, 60 Hz) with the app's
defaults; frames a second of play, from the game's log. The Thor's setup (the
release-signed app) and its three runs (the same code) are from 29 November.
The zombies were played by a test drive to round 1, not by a person. Other
hardware is untested.

| | | Measured |
|---|---|---|
| Setting up with no PC, from a fresh install | ✅ | Flip 2: the disc on the SD card, the `4156091D` folder copied in 93 s, the game built in 14 min 0 s. Thor, the release-signed app: the game built in 8 min 7 s (486.9 s) |
| Zombies: Shadows of Evil | ✅ | 59.7 FPS on the Flip 2, 103.5 on the Thor |
| Zombies: The Giant (your map pack) | ✅ | 59.4 FPS on the Flip 2, 114.1 on the Thor |
| Zombies: Der Eisendrache (Awakening) | ⚠️ | to `Game Over` in round 1: 57.6 FPS on the Flip 2, 102.7 on the Thor (an older build, 27 November) |
| Multiplayer: Team Deathmatch on Combine, local match | ✅ | 60.3 FPS on the Flip 2, 118.3 on the Thor |
| Multiplayer: the other maps and modes | ⚠️ | on Windows all 16 maps and every mode the 360 has load and play; on the phones only Combine, Spire and Rise were played (Rise: 57.1 on the Flip 2, 110.9 on the Thor, 27 November) |
| Freerun | ✅ | all four courses on the Flip 2, 56.8 to 57.3 FPS; the first on the Thor, 110.5 (27 November) |
| Looking by touch | ✅ | both phones: a 2 cm swipe turned the view 26 degrees of the 26 asked, slow or as a flick |
| Two players, the project's server or LAN | ⚠️ | **Play Online** (Public Match, Find Match; the zombies' Join Public Game) through the project's server: a Team Deathmatch on Combine and a Zombies game on Shadows of Evil, between two copies on Windows and between Windows and an AYN Thor; not tried between two phones or with more than two players. **Find LAN Game** (under Play Local) as before |

## Known limits

This is a first release. What has **not** been shown:

- **The Thor does not hold 120**: about 103 to 118 frames a second in what
  was measured; the Flip 2 holds its 60.
- **The zombies were played to round 1 and 2 by a test drive**, not through
  by a person; on the phones Shadows of Evil, The Giant and Der Eisendrache
  only to round 1.
- **A thin streak from a zombie's head** shows for one frame now and then in
  Shadows of Evil (one to nine frames in a match of 4,000 on the Flip 2).
- **A graphics-chip fault on the Flip 2, cause not yet found.** A test
  build of v0.1.6 that added each draw's vertex index offset to its
  vertices (the console's rule, which v0.1.5 never applied) met two of
  them in 22 plays on a Retroid Pocket Flip 2: once the device was lost 25
  s into the first Shadows of Evil after the update, once in a Combine
  match the kernel logged a GPU page fault and the game went on. v0.1.6
  therefore draws as v0.1.5 did, a precaution and not a found cause: with
  it, none in 14 plays, and v0.1.5 none in 19.
- **Online play is the project's own server or your own network**, not Xbox
  LIVE. With *Online* chosen in the app's Settings (the default) the game
  opens signed in to the project's server: **Multiplayer**, Public Match,
  Find Match and a playlist, or **Zombies**, Join Public Game, find the
  other players there; the playlists are this project's own, of the disc's
  maps, and what you unlock is kept on your device. The **Store** has
  nothing to sell and says so. **LAN** or **Off** under NETWORK in
  Settings opens the game signed out. **Play Local** leads to **Find LAN
  Game**, which lists the lobbies on your own network.
- **Mali: playable but slow on the one Mali tested.** On a Skyth K56
  (Unisoc T620, Mali-G57 MC1, Android 14, the phone's own driver r41p0) the
  release-signed app sets up from the disc and title update, its driver
  self-test passes and the game builds on the phone in 36 min on 1 December
  (v0.1.3) and 40 min 55 s on 9 December (v0.1.6, a phone at 80 to 87 C).
  The menus draw correctly (title screen 47 to 52 FPS, the multiplayer
  menu 13 to 19 and the LAN lobby 19 to 20, Automatic preset; the game is
  held to 30, so Android's frame counter reads twice what the game draws).
  Up to v0.1.3 most of a
  multiplayer map was not drawn (the sky and a flat water plane showed
  through): the phone's driver does not keep the depth and stencil tests
  across a change of pipeline, and the world failed its stencil test. Since
  v0.1.4 the app sets those tests again on a Mali, and on a Mali only, and
  the whole map draws with the weapon in front of it. A Team Deathmatch on
  Combine with three bots a side ran at 16.0 FPS (1% low 6.1) on 1
  December; later measurements on 7 and 9 December, of the published build
  (10.9, and 11.0 to 11.3) and of the next update (11.5, and 9.3 to 10.4
  over a whole match), put it at 10 to 11, so
  that figure is out of date. Shadows of Evil ran at 11.4 FPS (1% low 3.7,
  the graphics chip 89 ms a frame) over 61 s with Automatic, and with Best
  looking Combine ran at 7.2 FPS and Shadows of Evil at 7.9.
- **Only two devices play it at full speed.** Anything that is not a
  Snapdragon with an Adreno GPU may not start at all, or may draw wrong.

What has been checked and what is open, in detail:
[docs/BO3-BRINGUP.md](docs/BO3-BRINGUP.md).

**Everything is unlocked** from the start (Settings → Unlocks → "Unlock
everything", on by default); what you earn yourself is kept
([docs/unlocks.md](docs/unlocks.md)).

## Graphics settings

**Settings → Graphics** has the same five presets as the other ports
(Automatic, Battery saver, Balanced, Best looking, Custom), each with a line
that says what it does, and **Advanced…** has each setting by itself. In a
game, **Menu → Graphics** has the same. The small line in the top left
corner is the performance counter: frames a second, the time a frame takes
and what holds it back.

## Touch controls

No controller is needed: the stick at the bottom left moves, dragging on the
right half of the screen looks, and **Menu → Edit controls** moves, resizes
or hides any button. **Menu → Touch look and gyroscope** sets how fast the
view turns and the optional gyroscope. How it works:
[docs/android.md](docs/android.md#looking-by-touch).
**Menu button: shown / hidden** (**Settings → Controls** and the game's menu)
hides the Menu button; then press ◀◀ and ▶ together on the screen (Select +
Start together on a controller) or use Android's Back to open the menu.

## Troubleshooting

| Problem | What to do |
|---|---|
| "Still needed: Title update 5" | The update is the file in `4156091D\000B0000` on the console's hard drive. Copy the whole `4156091D` folder and choose it again |
| "… is title update 8, but this app needs title update 5 (the file named tu00000005_00000000)" | The package is another update than the one the app is made for (a console that updated further keeps others, and a folder may hold several). The disc is not the trouble. Use the file named `tu00000005_00000000` in `4156091D\000B0000`, which says title update 5, and add it again |
| "Still needed: Compatibility Pack 2" (or 1) | They are in `4156091D\00000002` beside the map packs. Add the folder or the files again |
| "… is damaged" or "… is incomplete: copy it again from your console" | The copy of that one file went wrong. Copy it again from the console and add it again |
| "None of those files is a Black Ops III package" | The files have no extension and names of letters and digits, in `Content\0000000000000000\4156091D` |
| "This is …, but not a version of the disc this app supports" | The `.iso` is not the USA/Europe disc this port was made for |
| "Your .iso file is not where it was" | The SD card is out, or the `.iso` was moved: put it back, or tap the large button and pick it again |
| The build stopped or failed | Tap **Retry**: what was done is kept. If it fails again, tap **Share log** and attach the file to an issue |
| Black screen | Within half a minute the app says why: try the other driver it offers and send **Share log** |
| Low frame rate or choppy sound | **Menu → Share performance report** after a minute of play |

<details>
<summary><b>For developers</b></summary>

This is the same code as [mw3-recomp](https://github.com/yassinsolim/mw3-recomp);
the repositories differ only in which app their releases carry.

- How it works: [docs/BO3-BRINGUP.md](docs/BO3-BRINGUP.md),
  [docs/ANDROID-ARCHITECTURE.md](docs/ANDROID-ARCHITECTURE.md),
  [docs/runtime.md](docs/runtime.md), [docs/rendering.md](docs/rendering.md).
- The app and the game code are two packages, checked against each other when
  the game starts: [docs/game-library.md](docs/game-library.md). The app
  carries no game code; `tools/check_runtime_apk.py` refuses one that does.
- Releasing: [docs/android-releases.md](docs/android-releases.md). Changes:
  [CHANGELOG.md](CHANGELOG.md).
- `tools/check_no_game_files.py` refuses commits that carry game data. Never
  commit or publish anything from `bo3/`, `ppc_*/`, `out/` or a build folder.
- Building on a PC (`setup.ps1 -Game bo3`) does not exist for this game yet:
  the app builds it.

</details>

## Credits

The same as [mw3-recomp's](https://github.com/yassinsolim/mw3-recomp#credits):
[mw2-recompiled](https://github.com/PaulCombal/mw2-recompiled),
mw2-android and [flavinxs0/mw2-android](https://github.com/flavinxs0/mw2-android),
[XenonRecomp](https://github.com/hedge-dev/XenonRecomp),
[Xenia](https://github.com/xenia-project/xenia), [LLVM](https://github.com/llvm/llvm-project),
[libadrenotools](https://github.com/bylaws/libadrenotools) and
[Mesa Turnip](https://gitlab.freedesktop.org/mesa/mesa). The reading of the
game's DLC licence follows Black Ops II's port
([spartansprm/BO2-Android-xbox360](https://github.com/spartansprm/BO2-Android-xbox360));
no code was copied. Licences: [THIRD_PARTY.md](THIRD_PARTY.md).

## Licence

The code in this repository is licensed under the
[GNU General Public License v3.0 only](LICENSE), as the projects it derives
from are. Third-party components keep their own licences
([THIRD_PARTY.md](THIRD_PARTY.md)).

## Disclaimer

This is an unofficial fan project. It is not affiliated with, endorsed by or
sponsored by Activision, Treyarch or Microsoft. *Call of Duty* and *Call of
Duty: Black Ops III* are trademarks of Activision Publishing, Inc.; *Xbox 360*
and *Xbox LIVE* are trademarks of Microsoft. No game content is distributed
here: you need your own legally obtained copy of the game and its title
update, and what you build from them is for your own use only.
