# Call of Duty: World at War: bring-up

Treyarch's game of 2008 on its branch of the IW3 engine, which this runtime
already runs as Call of Duty 4 ([COD4-BRINGUP.md](COD4-BRINGUP.md)). This is
the log of what was found, what was done and what has been seen to work. A
statement is **verified** (run, with what was seen), **derived** (read out of
the executable, not run) or **open**.

Nothing from the disc is in the repository: `waw/`, `ppc_waw/`, `ppc_waw_mp/`
and the switch tables are git-ignored (`tools/check_no_game_files.py`).
Evidence is in `C:\Users\solim\mw3-android-work\private-captures\waw\`.

## The disc

`Call of Duty - World at War (USA, Europe).iso`, 7,835,492,352 bytes
(SHA-256 `6064e91a...5a8f3e`), read with `tools/xdvdfs.py` and never written
to. The XDVDFS partition starts at `0xFD90000`; the root directory is at
sector 1783934.

| | |
|---|---|
| Files | 16,733 in 6.80 GB: 90 in the root, 3,212 in `highmip/`, 13,431 `.xma` in `SFX/`, `Stream/`, `battlechatter/` and `voiceovers/` |
| Fastfiles (`.ff`) | 67, 2.90 GB: `code_post_gfx`, `common`, `ui` and their `_mp` twins; 15 campaign levels (`mak`, `pel1`, `pel1a`, `pel1b`, `pel2`, `oki2`, `oki3`, `pby_fly`, `see1`, `see2`, `sniper`, `ber1`, `ber2`, `ber3`, `ber3b`) with `intro_pac`, `outro`, `credits`; **`nazi_zombie_prototype`** (Nacht der Untoten, 91 MB); 13 multiplayer maps (`mp_airfield` to `mp_suburban`), each with a `_load.ff` |
| Image pack | none: the textures are in the fastfiles, their top mips in `highmip/*.hi` (1.23 GB) |
| Sound | loose `.xma` files, 1.00 GB, streamed by path |
| Movies | 20 `.bik`, 1.65 GB |
| Executables | `default.xex` (5,562,368 bytes) and `default_mp.xex` (5,406,720 bytes) |

| | `default.xex` | `default_mp.xex` |
|---|---|---|
| Original name | `CoD.exe` | `CoDMP.exe` |
| SHA-256 | `a2ab3112c97c6e41203e557cef8f30fe4e58aeee3dc77e6804a7426013a53954` | `d0559721e86aabb9ca38720504719d36b4873827960a7efb0e87cc562d6abce9` |
| Title id | `4156081C` | `4156081C` |
| Media id | `36b8bc5bee2837aba5b2d1a117723718` | the same |
| Version, base version | `00000008`, `00000008` | the same |
| Build (the title's own print) | `1.0.1325 CL(227937) CODAB2 Sat Sep 27 20:21:18 2008` | not run yet |
| Image base, size | `82000000`, `2F30000` | `82000000`, `40B0000` |
| Entry point | `82384158` | `8238F5B0` |
| `.text` | `820D0000`, `3A0EBC` bytes | `820D0000`, `38734C` bytes |
| Compression, encryption | raw blocks, retail key | the same |
| Static libraries (XDK 2.0.7645.64) | XMP, D3D9, D3DX9, XGRAPHC, XAPILIB, XBOXKRNL, XAUD, XNET, XONLINE, XHV, LIBCPMT | the same with D3D9LTCG and XAUDLTCG |
| Imports | `xam.xex`, `xboxkrnl.exe`: 238 functions | 237 |

It is the disc's own build, no title update. The campaign, co-op, **Nazi
Zombies' first map and thirteen multiplayer maps are on the disc**: none needs
a title update to start. The later zombie maps (Verrückt, Shi No Numa, Der
Riese) and the map packs' multiplayer maps came as paid downloads that need a
title update: the owner would copy the title update and the Map Pack 1 to 3
packages (`Content\0000000000000000\4156081C\000B0000` and `00000002`) off his
console. **Open**: none of that was looked at.

Bink is linked in, as in Call of Duty 4. Of the 238 imports 27 are logging
stubs (`gen_kernel_stubs.py`): the Io*/Stfs* device calls, `RtlUnwind`,
`__C_specific_handler`, two keyboard and marketplace screens and a few more.
None was reached in the runs below.

## Recompiling

XenonRecomp at the pinned commit `ddd128bc` with `patches/xenonrecomp-mw2.patch`,
`config/WAW.toml` and `config/WAWMP.toml`, `MW2_TITLE=waw` / `wawmp`
(`tools/title.py`), executables in `waw/tu0/`. **Verified** on this PC:

| | campaign | multiplayer |
|---|---|---|
| Jump tables | 265 (264 from XenonAnalyse, 1 from `tools/intext_switch_tables.py`) | 244 (none added) |
| Functions | 21,577 | 20,752 |
| Source files written | 90 | 86 |
| Switch-case errors, first run | 700 at 39 sites | 538 at 40 sites |
| Leaf-function extents (`tools/fixbounds.py`) | 39 | 39 |
| Switch-case errors now | 0 | 0 |
| Instructions the recompiler does not know | 0 | 0 |

- The eight register helpers, `setjmp` and `longjmp` were found by
  `tools/port_hooks.py --version tu0` from MW2's disc executable: each
  matches once with MW2's size.
- The two words in front of a function with an exception handler are data
  (`invalid_instructions`, as Advanced Warfare's configuration has them):
  without them the recompiler made functions of them that ran into the next
  function's jump tables.
- No `[[midasm_hook]]`: this executable has neither of Call of Duty 4's two
  unknown AltiVec instructions.

Both link for Windows (llvm-mingw): `waw.exe` and `wawmp.exe`.

## The title blocks (`runtime/title.h`, `WAW_TITLE`, `WAW_TITLE_MP`)

Built as Call of Duty 4 is: `MW3_TITLE` beside `WAW_TITLE`
(`CMakeLists.txt`, `MW2_IS_WAW`). Each entry was found in World at War's own
executables and the comments there say how: `T_Com_Error`, `T_Cbuf_AddText`,
`T_Com_Printf`, `T_R_VideoSizes`, `T_D3D_Present`, `T_D3D_ArenaWait`, Bink's
three, the device offsets (the present interval at 13596 and the progress
block at 10896, where MW2 has them) and the three kernel data imports.

What the runtime needed beside the table:

- **The guest heap starts at `87000000`**: the multiplayer's image ends at
  `860B0000` (`runtime/guest_memory.h`).
- **The kernel's variables** (`InstallKernelVariables`, as for Advanced
  Warfare): this D3D9 enters `VdHSIOCalibrationLock` as the device is made,
  and with the import record left as the file has it the first run stopped
  there, in `RtlEnterCriticalSection` (sub_8236AD50), before the first frame.
- **`RtlCompareStringN`** is implemented (`runtime/kernel/misc.cpp`); the
  title's device code called the stub 23 times at start.
- **`MmQueryAddressProtect`** answers what was set, as for Call of Duty 4
  (the same physical memory pool; derived, not measured apart).
- **Timer resolution under Windows 11** (`runtime/platform.cpp`, every
  title). The title's back end starts a frame only once the swap before it is
  retired (its swap callback, sub_823F8F50, asks for the blank after the last;
  the back end polls `QuerySwapStatus`). With the game's window behind
  another, Windows 11 ignores `timeBeginPeriod(1)`, the ring consumer's 0.1 ms
  sleep took 15 ms, the swap reached D3D's flip handler a blank late, and the
  title ran at 31 frames a second. The process now opts out of that
  throttling: 60 (below). **Verified for another title**: Modern Warfare 3's
  campaign as built before the change, started the same way with its window
  behind another, presented 31 to 33 frames a second in its menus; with the
  same request made for that process from outside (`SetProcessInformation`,
  `timer-ab\optout.ps1`) 60, two runs each way (`timer-ab\a1.log`, `b1.log`,
  `a2.log`, `b2.log`). The change stays for every title.
- **The multiplayer's network link reads as up** (`runtime/kernel/net.cpp`,
  as Call of Duty 4's): without it the menus say "You must have an active
  network connection" and a match hosted from the console ends in
  `EXE_LOSTCONNECTION` as the player connects.

## What has been seen to work

### Windows (`waw.exe game\default.xex game`, RTX 5080)

| | State | Evidence |
|---|---|---|
| Starts; Treyarch logo, main menu (Solo, Cooperative, Multiplayer, Options), Solo Campaign, warning, difficulty, the introduction movie | **verified** | `pc-first-boot-menu-intro-sheet.png`, `pc-first-boot.log` |
| Semper Fi (`MW2_CONSOLE="26:devmap mak"`): the briefing movie, the level loads and its opening scene is drawn | **verified** | `pc-mak-semper-fi-sheet.png`, `pc-mak.log` |
| 60 frames a second in the menus and in Semper Fi's opening | **verified** after the timer change (59 to 60 presents every second of a 60 s run); 31 before | the log's `presents per second` lines |
| Semper Fi's opening scene plays through to the rescue (150 s run, 52 to 60 presents a second in the level); the menu then offers Resume Game | **verified** | `pc-mak-60fps-rescue-sheet.png`, `pc-mak-60fps.log` |
| The pad walks, turns and fires in Semper Fi (`MW2_INPUT_SCRIPT`, 280 s): past the rescue the view moves through the village under the script's sticks; the level writes `Start Level Save`, `AUTOSAVE_LEVELSTART` and `AUTOSAVE_AUTOSAVE`; no unimplemented import, no guest fault | **verified** | `pc-mak-played-sheet.png`, `pc-mak-played.log` |
| Resume Game: Solo, Resume Game, "Resume Game? Yes" loads the save (`G_LoadGame`) and Semper Fi plays on | **verified** | `pc-resume-game-sheet.png`, `pc-resume-game.log` |
| Resume Game goes back to the checkpoint (`runtime/checkpoint_save.cpp`, [saves.md](saves.md#advanced-warfares-checkpoints)). Before: only `Start Level Save` reached the device, the autosaves were committed in memory, and Resume Game in a later run began Semper Fi at its opening (`viewpos` -9867 -19116 108; this is what the row above saw without telling the two apart). Now each commit is written (`content: a checkpoint was committed; writing it to the save device`, 5 ms): `AUTOSAVE_AUTOSAVE` at 168 s with the player at -10089 -19110 108, the run ended, and Resume Game in the next puts the player there | **verified** | `D:\recomp\WawSave\pc0\runs` (before), `pc1\runs` (after): `A.log`, `B.log` |
| A checkpoint made at a level's start (`AUTOSAVE_LEVELSTART`, 8 s after the level's start save) cannot be resumed: Resume Game ends in "Unable to read from memory device" at `mak`'s load (C0262; the update gate's Thor and Flip, the old app too). Cause: the save's client half (`sub_822C5950`, 85 ms after the commit) was not in the file `checkpoint_save.cpp` wrote at the commit (header length B 0, 4 bytes), and the title's read of 0 bytes is its device error (`sub_822AD2A0`). The later checkpoints (`SaveGameNoCommit`, `CommitSave`) were whole, which is why the row above held. Now the file waits for the client's half (`checkpoint_gate.h`), and an unreadable package is replaced by its backup at the mount (`kernel/save_mend.cpp`) | **verified** on Windows: the Thor's own saves before (reads 1,112, 681,419, 0, then `Com_Error(1) ... GAME_SAVE_UNABLE_TO_READ_FROM_DEVICE`) and after (repaired at the mount, Semper Fi loads from the 1,163,177-byte save; the next checkpoint written with both halves, 1,112 + 681,324 + 521,347 bytes, and resumed from); **verified** on the K56: a fresh checkpoint written whole (1,112 + 682,526 + 494,300 bytes) and resumed into the opening scene, the Thor's broken save put right at the mount and played from, the same save with no backup refused without an error | `D:\recomp\WawSaveRead\evidence\pc`, `...\evidence\k56` |
| A second level, Eviction (`devmap ber2`, 150 s): the briefing movie, the level, the PPSh fires under the script (284 to 71 rounds), 55 to 60 presents a second; no unimplemented import | **verified** | `pc-ber2-eviction-sheet.png`, `pc-ber2-eviction.log` |
| Nazi Zombies, Nacht der Untoten (`MW2_CONSOLE="26:devmap nazi_zombie_prototype"`, driven with `MW2_INPUT_LIVE`): the level starts with 500 points and round 1; zombies come through the windows and attack; knife kills (130) and pistol hits (10) add points, 500 to 3130; rounds 1 to 4 on the tally; an Insta-Kill is picked up and counts down; the pistol fires and reloads (32 to 24 rounds). 58 to 60 presents a second in play | **verified** | `pc-zombies-rounds-sheet.png`, `pc-zombies-rounds.log` |
| Zombies: buying. A step back from the "Help" door the prompt "Press & hold X to Open Door [Cost: 1000]" is drawn; with 1020 points X held there opens the door, 20 points are left and the next room is entered (`setviewpos 190 540 61 100 0`; pressed against the door itself there is no prompt, which is what an earlier try met) | **verified** | `pc-zombies-door-bought-sheet.png`, `pc-zombies-door-bought.log` |
| Zombies from the menu. The disc's menus list Nacht der Untoten at the end of Solo, Mission Select, once the profile's `mis_01` reaches `mis_01_unlock` (15: the campaign finished); a new profile's Solo menu has New Game and Mission Select with Semper Fi alone. With `set mis_01 20` typed at the main menu, Mission Select lists the fifteen missions and Nacht der Untoten; chosen there with the pad, the level starts with 500 points. The co-op lobbies' game mode (`ui_gametype zom`, `zombiemode 1`) is the other way in (derived from `ui.ff`, not run) | **verified** | `pc-zombies-from-menu-sheet.png`, `pc-zombies-from-menu.log` |
| Zombies from the launcher (`MW2_CONTENT_LEVEL=nazi_zombie_prototype`, `runtime/waw_zombies.cpp`): `devmap nazi_zombie_prototype`, what the menu's entry runs, is queued as the title's start-up ends (its last command, `splitscreencontrols`, is the cue); the profile's progress is not touched. Unattended: logo, loading screen, the level with 500 points | **verified** | `pc-zombies-launcher-sheet.png`, `pc-zombies-launcher.log` |
| Co-op, split screen: Nazi Zombies for two. Cooperative, Split-Screen; the second pad's A joins ("Player 2", `a@2` in `MW2_INPUT_LIVE`); Settings, Game Mode lists Nazi Zombies once `mis_01` reaches 15 ("Locked" before; `set mis_01 20` here); Start Match. Two views, each with 500 points; both pads walk, turn and fire (32 to 24 rounds), a zombie downs one player ("needs to be revived"); 56 to 60 frames a second by the frame counter (no window: `MW2_WINDOW=0`). Two things stood in the way. The back end waits for a view's occlusion count in the middle of the frame (`T_D3D_QueryWait`, sub_82405778), and the count's draws went out with the frame: the level stood still as it began (`pc-coop-zombies-hang-backtrace.txt`); the ring consumer now submits them when the ring runs dry during that wait. And the surface the half-size effects are drawn into was never cleared, so each view was white (`pc-coop-zombies-before-clear-fix.png`): its clear names it at 4x and half the pitch, which the clear redirection knew for 2x surfaces only (`renderer_draw.cpp`). Split-screen Semper Fi (Competitive Co-Op) starts the same way and was not played | **verified** | `pc-coop-zombies-lobby.png`, `pc-coop-zombies-two-views.png`, `pc-coop-zombies-played-sheet.png`, `pc-coop-zombies.log` |
| The clear redirection for a 4x clear of a 1x surface is the renderer's, shared by every title: does another title take it? The renderer says once when it does (`renderer: a 4x clear of pitch 280 at tile 1915 is drawn into the 1x surface of pitch 560 there`), and the rows of such a rectangle are doubled only then | **verified** that none does in what was run: the line is in the split-screen log here and in no log of Modern Warfare 2, Modern Warfare 3, Call of Duty 4 or Advanced Warfare, on Windows (the four campaign scenarios of `visualqa.py windows`, no fault of the picture) and on the phones (the suite with this change: AYN Thor, 9 of 10 pass and `aw-shadows` fails `local-flicker` as it does without the change; Retroid Pocket Flip 2, the 7 of Modern Warfare 2, Modern Warfare 3 and Call of Duty 4 pass, Advanced Warfare's 3 not run there) | `pc-coop-zombies-4x-clear-line.txt`, `pc-coop-zombies-two-views-final.png` |
| Multiplayer: the menus (Xbox LIVE, Split-Screen, System Link, Options); a System Link match hosted from the console (`MW2_INPUT_SCRIPT="18:start"`, `MW2_CONSOLE="30:set onlinegame 0;30.5:set systemlink 1;33:map mp_dome"`): Dome loads, Team Deathmatch, a team is chosen, the player spawns, walks, turns and fires, the scoreboard shows; 58 to 60 presents a second | **verified** | `pc-mp-systemlink-dome-sheet.png`, `pc-mp-systemlink-dome.log` |
| Multiplayer bots (`MW2_BOTS=7`, `runtime/bots.cpp`). IW's test clients are whole in this executable: SV_AddTestClient is sub_82281F08, the one user of `connect "\cg_predictItems...\name\Larry%d...` (the earlier note here, that the image has no such line, was wrong). The forty-odd entries were read out of it beside Call of Duty 4's (`runtime/title.h`, the multiplayer's block, says where each is from); the sight trace takes no bounds here, and the class menu answers with Call of Duty 4's names (`assault_mp`...). A System Link match on Dome: seven bots join, take a team and a class, spawn, walk, see and fire; 33 "was firing at ..., who went down" lines in 150 s unattended, 58 to 60 presents a second; with the player in it, the kill feed, a bot killing the player and the scoreboard with the bots' kills | **verified** | `pc-mp-bots-dome-sheet.png`, `pc-mp-bots-dome.log`, `pc-mp-bots-dome-unattended.log` |
| Sound | the mix is whole now, **by ear open**. `MW2_AUDIO_DUMP` of a Resume Game run before: every float was three bytes of one sample and one of the next (the frame submitted began five bytes into the mixer's buffer; [audio.md](audio.md#render-driver-apuaudiocpp) has why), noise when read as what was played. With the callback's thread on hardware thread 4: finite, none over 1.3, and as continuous from one 256-sample frame to the next as inside one (0.0033 against 0.0032 mean step, front left) | `pc0\runs\B.wav`, `pc1\runs\B2.wav` |

No unimplemented import was reached, no unknown GPU opcode and no guest fault.
`Com_Error(7)` with an empty text is raised once as a level starts and the
level starts all the same.

### `setup\setup.cmd -Game waw` (and `setup/setup.sh --game waw`)

**Verified** on this PC, from the disc image, with the checkout's recompiler:
`-Build pc` checks both executables (`tools/check_waw_xex.py`), recompiles
them to the tested counts (90 files and 265 jump tables; 86 and 244; no
recompiler error), copies the disc and builds `waw.exe` and `wawmp.exe` in
`out\pc-waw` in 4 minutes 16 seconds; the multiplayer it built hosted the
match above without `MW2_NET_LINK`. `-Build android -Dev -Suffix .waw` builds
the game code's package and the app (`out\waw-game.waw.apk`, 38 MB;
`out\waw.waw-debug.apk`, 13.5 MB). The app is built here: none is published,
and the `.env` setup writes names no relay. `setup.sh` has the same entries
and was not run (no Linux here).

### Android (`com.waw.recomp`, the `waw` flavour)

The app carries both libraries as Call of Duty 4's does, the build kit has
the game (`kitGames`, the two hashes above) and `config/abi/waw`, `wawmp`
record the recompiled trees. Runs through `tools/visualqa/device.py`'s
provisioning (the disc image in the phone's Download folder, the two
executables beside it, `options.txt`), `MW2_REPORT=1`:

| | Retroid Pocket Flip 2 (Snapdragon 865, Adreno 650, Turnip 27.0.0-R2, 60 Hz) | AYN Thor (Adreno 740, Turnip 27.0.0-R2, 120 Hz) |
|---|---|---|
| Starts; the logo, title screen, main menu, Solo Campaign, difficulty | **verified** (`flip-mak-played-sheet.png`) | **verified** (`thor-mak-played-sheet.png`) |
| Semper Fi (`MW2_CONSOLE="34:devmap mak"`, 230 s): the briefing, the opening scene, the rescue, then the pad walks, turns and fires through the village | **verified**: 59.4 frames a second in play, 96.7% of frames on time, the longest 69 ms; the graphics chip at work 65% of the time, 11.0 ms a frame; 203 pipelines compiled at a draw (first visit); no unimplemented import (`flip-mak-played.log`) | **verified**: 108.7 frames a second in play, 70.5% on time and 99.0% within two periods, the longest 304 ms (first visit); the chip at work 54%, 5.0 ms a frame; the script's walk ends on a grenade (`thor-mak-played.log`) |
| Nazi Zombies (`devmap nazi_zombie_prototype`, `god`, the knife every second, 210 s): zombies come and are killed | **verified**: 500 to 1020 points; 58.9 frames a second in play, 94.2% on time, the longest 81 ms (`flip-zombies-sheet.png`, `flip-zombies.log`) | **verified**: 500 to 760 points; 117.7 frames a second, 92.3% on time, the longest 69 ms; the chip at work 42%, 3.6 ms a frame (`thor-zombies-sheet.png`, `thor-zombies.log`) |
| The multiplayer: a System Link match hosted from the console (Dome, Team Deathmatch; team, class, spawn, walk, fire) | not run | **verified**: 117.4 frames a second in play, 93.2% on time (`thor-mp-systemlink-dome-sheet.png`, `thor-mp-systemlink-dome.log`) |
| The multiplayer with bots, set in the app: the launcher's Bots entry, "Bots in my matches: 7" (`botCount` 7), Multiplayer; a System Link match on Dome hosted from the console, 200 s | **verified** (`b8b63c3`): `bots: MW2_BOTS: 7 in the matches this copy hosts, Regular, filling both teams`, seven joined, entered and spawned (three and four a team), the score at 120 to 120 with the player walking and firing; 59.4 frames a second in play, 97.4% on time, the longest 152 ms (first visit: 255 pipelines compiled at a draw); the chip at work 62% of the time, 10.4 ms a frame (`flip-bots-setting.png`, `flip-mp-bots-dome.png`, `flip-mp-bots-dome.log`) | not run |
| The app's own setup (the app and its game code installed with `adb install`, nothing else put there but the disc image, on the memory card) | **verified**: step 1 names the image it found itself ("Found on this device: World at War.iso"), Use this file, Continue without DLC, "Ready to play": the app took the two executables out of the image (10 MB) and plays from it. The launcher then has Multiplayer, Bots and Nazi Zombies (`flip-app-install-touch-sheet.png`) | not run |
| Touch controls | **verified**: Nazi Zombies started from the launcher's entry (`MW2_CONTENT_LEVEL` in the log), 60 frames a second on the app's counter; the on-screen fire button fired three rounds, a drag on the right half turned the view, the left stick walked to the window. The campaign from Play: Start, Solo, New Game, the warning and the difficulty with the on-screen A, into Semper Fi, in play at 59 (`flip-zombies-launcher-touch.log`, `flip-semperfi-touch.png`, `flip-semperfi-touch.log`). Walking and firing by touch in Semper Fi itself was not captured | not run |
| Touch controls in Semper Fi (`devmap mak`, the briefing skipped with the on-screen A; `adb shell input` on the on-screen controls once the rescue is over, `viewpos` every three seconds) | **verified** (`b8b63c3`): the left stick walks (221 units, -10201.8 -18951.8 to -10152.7 -18736.3, and 160 more crouched); a drag on the right half turns (yaw 75.5 to 67.3); LT held aims down the sights; B crouches (the eye from 99.6 to 79.6); RB throws a grenade (4 to 3 on the counter, the arm and the burst in the picture); 59.7 frames a second in play. RT and X were pressed and the counter does not show a round gone or a reload: firing and reloading by touch in the campaign are **open** (they are seen in Zombies, above) (`flip-semperfi-touch-controls-sheet.png`, `flip-semperfi-touch-controls-hud.png`, `flip-semperfi-touch-controls.log`) | not run |
| What the counter shows of a shot in Semper Fi, for the open touch test above (Windows, the scripted pad: RT 1.2 s, then X) | not run again: the Flip was not free. The earlier test held Fire while the three-second hold of Aim, sent by another `adb shell input`, was still down, and the counter was not on screen after it, which on Windows it is after any shot; `MW2_TRACE_LOOK=1` (`trigger:` lines) and the debug app's `TouchTrigger` lines in logcat say whether the press reached the pad | Windows, **verified**: the counter is hidden until a shot, then shows the rounds loaded as ticks and the rounds carried as a number; the weapon after the rescue fires once a pull, so 1.2 s of RT is one tick, and X puts one round back: 72 to 71 carried (`pc-semperfi-fire-reload-hud-sheet.png`) |
| Firing and reloading by touch in Semper Fi, again (`84de9c3` and this branch; `devmap mak`, `MW2_TRACE_LOOK=1`, `adb shell input` on the on-screen controls after the rescue: Fire for 350 ms three times, a tap on X, a tap on Aim, which is a toggle, Fire twice, Aim again; then Fire three times, X held 150 ms, Fire twice, a tap on X) | **verified**, firing without Aim and with it, and reloading: every press of Fire is in logcat (`TouchTrigger: rt down`, `up`) and in the game's poll within 17 ms (`trigger: lt 0 rt 1`, then `lt 1 rt 1` with Aim on), and each took one round off the counter, which comes on screen at the first shot: 8 ticks to 7, 6 and 5, then 4 and 3 down the sights. X held 150 ms reloads: 5 ticks and 72 carried to 8 and 69. X by `input tap` does not (twice: the ticks and the number as before): it lifts the finger in the millisecond it put it down, the app hands the pad's state on at each touch event and the game reads the pad once a frame, so a press shorter than a frame is not seen, which is what the earlier test's X was. 59.9 frames a second in play (`flip-fire-sheet.png`, `flip-fire-ticks.png`, `flip-fire-logcat.txt`, `flip-fire-triggers.txt`, `flip-fire.log`, `flip-reload-ticks.png`, `flip-reload.log`) | not run |
| Nazi Zombies for two in split screen (`84de9c3`; from the menus: Cooperative, Split-Screen, the second player joined with A, Game Mode Nazi Zombies, which the list has once `mis_01` is 20, Start Match. The first player by touch, the second by the scripted second pad, `a@2` and the like in `MW2_INPUT_LIVE`: no second controller was attached, and the menus were driven by the scripted first pad) | **verified**: the lobby lists both, the level shows the two views side by side as on Windows (`renderer: a 4x clear of pitch 240 at tile 1958 is drawn into the 1x surface of pitch 480 there`), the first player walked, turned and fired by touch (8 to 5 rounds), the second turned and fired (7 to 5), each sees the other's name; the zombies came through the windows and the match ended at "Game Over, You Survived 1 Round" with the scores, back to the lobby. 57.4 frames a second over 87 s of play with a frame written to the card every 60 (which is the stall once a second in the log), 57 to 59 on the app's counter; no unimplemented import (`flip-coop-sheet.png`, `flip-coop-1-lobby.png` to `-4-later.png`, `flip-coop-zombies.log`) | not run |
| Semper Fi with the job workers waiting (`T_JOB_IDLE_WAIT_US` 100, [runtime/waw_job_wait.cpp](../runtime/waw_job_wait.cpp); the same app with `MW2_JOB_IDLE_WAIT_US=0` and unset in turn, the 232 s run above, 154 s of play each; two installs, the second after an `adb push` of the game folder that ended on an error) | not run | **verified**: 117.1, 116.4, 116.0, 116.9 and 116.3 frames a second with the wait (the first and the fourth first visits, the fourth with simpleperf attached) against 114.5, 113.5 and 110.5 without; under nine tenths of 120 for 4 to 8% of the time against 16, 25 and 27%; the slowest two seconds 98.3 to 105.7 against 86.6 to 93.4. Profiled with the wait (15 s of the village fight): 51,235 samples against 60,653, each worker 6.7% of them against 16.8, `NtClearEvent` 0.6% of all in a worker against 11.0 (`thor-mak-jobwait-*.log`, `thorp-w100-comm.txt`) |
| What holds Semper Fi under 120 | | **verified**: the processor, not the graphics chip. First visit 108.7 frames a second, second visit (pipelines out of the cache: 278 ms of compiling for 11,860) 110.1: the compiling is not it. The opening scene holds 117.9; the village fight 103 or so. The chip is at work 57% of the time (5.2 ms a frame) and the scene stays at 100% of its width, so the adaptive scale has nothing to give; the frames "waited for the processor" 43% of the time. The title's main thread takes 79% of a core and three of its worker threads 75, 74 and 68%, with the ring consumer (56%) and the recorder on the same five fast cores: 4.3 cores' worth on five, and each of those threads stands ready and waiting 17 to 44% of the time. No cheap fix was found: the three slower cores are a third as fast, and what the workers do with their 75% was not read (`thor-mak-cold.log`, `thor-mak-warm.log`) |
| Resume Game at the checkpoint (a fresh install of the debug app under `.ws`; Semper Fi by the scripted pad for 262 s, the app stopped, a Nazi Zombies match of 120 s, the app stopped, then Start, Solo, Resume Game, Yes) | **verified**: `AUTOSAVE_LEVELSTART` and `AUTOSAVE_AUTOSAVE` are each written as they are committed (17 to 24 ms a write, 1.28 MB); the Zombies match commits `nazi_zombie_prototype-zombie_start` and writes nothing, `savegame.svg` the same size and time after it; Resume Game puts the player at -10089 -19110 108, where the autosave was made, on the beach by the burning huts, at 59 to 61 frames a second. With the hook as first written the Zombies match's save replaced the campaign's (`ev\first`), hence `T_SAVE_NAME_KEPT_IN_MEMORY`. Before all of it: the opening scene again (WawPolish's `runB-game.log`) (`D:\recomp\WawSave\ev`: `runA-game.log`, `zombies-game.log`, `runB-game.log`, `runB-60s-resumed.png`) | not run |
| Sound | the mix as dumped (`MW2_AUDIO_DUMP`, 262 s of Semper Fi): whole floats, none beyond 1.05, as continuous across the 256-sample frames as inside them; the village fight's 30 s at -22.8 dBFS RMS, 140 of 2.88 million stereo samples over full scale. The dump before the change, read as it was played, was noise: 42% of that window's samples at full scale ([audio.md](audio.md#render-driver-apuaudiocpp)). **By ear: open** (`ev\runA-audio.wav`; 30 s to listen to, `D:\recomp\WawSave\semperfi-30s-fixed.wav`, from the first of the two runs) | not run; by ear **open** |

The app's unit tests run for this flavour as for the others
(`gradlew :app:testWawTu0DebugUnitTest`).

### Looking by touch and by mouse (waw#2, 2 December 2026)

`runtime/mouse_look.cpp`'s hook on `AimAssist_UpdateGamePadInput` (the function
`CL_GamepadMove` gives the view's two angles to once a frame) is defined for both
executables in `runtime/title.h`, so a finger, the gyroscope and the Windows mouse
turn the view by an angle, as in the other ports. Until then World at War's touch
look drove the right stick (waw-recomp#2).

| | State | Evidence |
|---|---|---|
| The function, found by its shape in the two recompiled trees (the 5 `mr r4,rX; mr r3,rY` calls after two float copies input +4, +16 to output +0, +4 and a local client x 3644): campaign `sub_820D24D0`, multiplayer `sub_821252A8`, one caller each (`CL_GamepadMove`, `sub_822C8CF0` and `sub_821ADF78`, which also call `CL_ControllerOf` and `Gamepad_Settings`) | **derived**, then **verified** by the rows below | `D:\recomp\WawTouchLook\scratch\find_pattern2.py` |
| The turn rates (`sub_820D17A8`, MP `sub_821245A0`): zoom factor at +96 of the state, sight blend at +104, the Sensitivity option at +4 of the controller's settings (campaign `sub_822CB610` and `sub_82294C68`, multiplayer `sub_821B2848` and `sub_822D4EC0`) | **derived**; the zoom is **verified** (0.9063 in Zombies and Semper Fi, 0.732 in Dome, as the `look:` lines say) | `ev\flip-look-*\game.log` |
| Retroid Pocket Flip 2 (Adreno 650, 60 Hz), `tools/touch_look.py` waw-zombies, waw-campaign (Semper Fi) and waw-bots (Dome): 2 cm turned 25.96 of 25.96 asked at 2 s, 0.3 s and 0.06 s, right and left; 1 cm 13.02; 1 mm over 1 s 1.28; ten there and back 0.000 left over, ten seconds untouched 0.000; aiming 11.76 of 12.98 (zoom 0.9063), Dome 9.50 (0.732); Fire held and dragged -24.4 right, 12.2 down; the movement waited 17 to 27 ms | **verified** | `D:\recomp\WawTouchLook\ev\flip-look-waw-zombies`, `flip-look-waw-campaign`, `flip-look-waw-bots` (`run.log`, `report.json`, `game.log`) |
| Windows (`waw.exe`, `wawmp.exe`; `MW2_TRACE_LOOK=1`, `MW2_INPUT_SCRIPT` `turn<dx>/<dy>`): Dome, 1000 counts right 110.0000 degrees, 300 down 33.0000, with the sights up (zoom 0.732) 80.52; Nazi Zombies 109.2 and 32.7 (its first 1000 counts turned 63: pending counts older than a quarter second are dropped, and the level was still hitching at the start of play: inferred, not rerun); the Sensitivity option read as 1.0. Dome's dumped frames turn with the angles (right, back, down, the sights up) | **verified** | `ev\pc\mpdome3\run.log`, `sheet.png`; `ev\pc\zombies\run.log` (`MW2_NETWORK=lan`, `MW2_NAME` for the multiplayer: without them the match ends in `XBOXLIVE_SIGNEDOUTOFLIVE` or stays at the team menu) |
| `T_AimAssist_TurnByStick` | **not needed, derived**: no script builtin reads the right stick (`getnormalizedmovement` is in the table, `getnormalizedcameramovement` is not; the helicopter dvars are Call of Duty 4's too), and a turret's or a vehicle's view comes from the view's angles, which the hook feeds. Not played: the tank, the PBY and the turret scenes | |

The APK that was run on the phone (`com.waw.recomp.wtl`) was built before
`T_CL_ControllerOf` and `T_Gamepad_Settings` were added; they are reached only
by the mouse (Windows), so a phone cannot tell.

### Trees and the ocean (waw#1, 2 December 2026): not Adreno 8xx alone

The reports (POCO F7, a Snapdragon 8 Gen 3 handheld, App 0.1.2: "the trees and the
ocean are not rendering correctly", several drivers tried) were looked at with
the same camera on the Flip 2 (Adreno 650, Turnip 27.0.0-R2) and the PC (RTX 5080):
Semper Fi at night (`setviewpos -10089 -19110 108 <yaw> 0`, yaw 0 to 315 by 45) and
Little Resistance's landing run (a scripted view, daylight).

- **PC**: the palms and banana plants are blown out white with a glow along the
  fronds, at night and by day; the night sea (yaw 135 and 180) looks as the Flip's.
- **Flip 2, night**: the same palms are dark and plausible.
- **Flip 2, daylight (Little Resistance)**: the beach palms are pale with black
  outlines, like ink, and the surf is white; the PC has the same scene with white
  glowing palms. Neither is the game's picture (the palms should be green).
- So the foliage picture is wrong on the PC and, in daylight, on the Flip: it is
  not specific to Adreno 8xx or to a Turnip build, and it can be worked on from the
  PC. One of the two reporters has an Adreno 750, a 7xx like the Thor's 740.
- Leads, **inferred, none tried**: the renderer reads the alpha-to-mask bit
  (`RB_COLORCONTROL` bit 4) only to decide whether a draw has colour
  (`WritesNoColour`) and sets no `alphaToCoverageEnable` in any pipeline, and
  Android runs with `MW2_NO_MSAA=1`; the alpha test is a pixel-shader specialization
  (`renderer_draw.cpp`); guest colour format 3 (2_10_10_10 float, range to 31.9) is
  listed in [rendering.md](rendering.md) as `A2B10G10R10_UNORM`, so values over 1
  clip where the title expects them; pale fronds with black edges are what the
  alpha-tested leaf textures look like when their transparent white texels show;
  `MW2_SKIP_SHADER` / `MW2_ONLY_SHADER` on the pixel shaders that `kill`, with the
  frames below, is the way to find the draws.
- Pictures: `D:\recomp\WawTouchLook\ev\flip-scan` and `ev\pc\scan` (`sheet.png`,
  `pc_scan###.png`), `ev\trees_pc_vs_flip_scan225.png`, `ev\pel1_pc_vs_flip.png`,
  `ev\flip-pel1`, `ev\pc\pel1\frames` (landing run, frames 6720 to 7140).
- **Found, 2 December 2026 (branch `waw-ocean`, Windows)**: none of the leads
  above. Three faults of the shared renderer, the first of which is the palms'
  cause as well:
  - A vector `kill` whose instruction names no register was not built
    (`xenos::Alu::VectorActs`). The sea's program `680f607b` ends in one for
    the pixels past its fade distance, which were written black: the dark
    band to the horizon at night. The palms' depth prepass `ac8ad35c` ends
    in a `kill_gt` on its texture's alpha less a constant the same way, so
    it wrote the depth of whole cards.
  - The 256x150 surface the sea's reflection is blended into (EDRAM tile
    2008) was never cleared: D3D's `Clear` of it is a depth-only rectangle
    over 240x144 and strips in colour with clipping off at z -3.7e-9, and
    neither reached the image. Each frame was blended over the last frame's
    bloom, drawn into the same surface: the white surf by day.
  - The wide half of the scene's clearing pair went into the shadow maps' 1x
    surface at the same tile and pitch; the scene's own was cleared over 64
    columns.
  - Switched off one at a time in a test build (Little Resistance's landing
    and the Semper Fi beach): without the kill the far sea is black; without
    the partial clear the surf is white; the strips' clamp and the pair's
    rule change nothing that shows in those views (the strips are the
    surface's last 16 columns and 6 rows, and the scene is drawn over whole
    every frame) and are what the console does.
  - Pictures and traces: `D:\recomp\WawOcean\ev` (`README.txt`).

## Open, in order

1. Co-op: split-screen Zombies with a second controller in a player's
   hands (the phone's run above had the scripted pad for the second
   player); the co-op campaign played through a level. Online, two copies
   meet in the multiplayer's Find Match and System Link and in the campaign
   executable's Co-Op Campaign and Nazi Zombies
   ([multiplayer.md](multiplayer.md#world-at-war-online-29-november-2026));
   open there: two phones, a match or a level to its end, private matches,
   the co-op host's one `Com_Error(7)` at a level's start.
2. Zombies: a wall weapon and the box.
3. Semper Fi on the AYN Thor: the title's worker threads wait by spinning.
   Profiled on the device on 28 November 2026 (`simpleperf record -g`,
   15 s of the village fight, 114.7 frames a second in play;
   `thor-mak-simpleperf-threads.txt`, `-children.txt`, `.log`): the main
   thread has 18% of the samples, the two workers 17% each, the back end
   15%, the occlusion thread 11%, the ring consumer 8%. Two thirds of a
   worker's time (11.0 of 16.8) is `NtClearEvent`, called every lap of its
   loop (sub_8242CBD8 through sub_8237BD88) whether there is a job or not:
   the handle table's lock and the dispatcher's, taken and given back; its
   jobs (sub_8242C870) are 4.1. The main thread waits for the jobs the
   same way (sub_8242CDC8, 8.6 of its 14.9). So about four processor
   threads' worth runs on five fast cores, and each thread stands ready
   and waiting 18 to 35% of the time. Tried and not kept: a shared lock
   for the handle look-up measured 111.4 frames a second on the same run
   (`thor-mak-reader-lock-trial.log`), no faster. Since: the workers wait.
   The loop (sub_8242CEA0 calls sub_8242CBD8 for ever) has no wait of its
   own, the console giving each worker a hardware thread, and one function
   (sub_8242CF40) puts every entry into the queues; a worker that has
   found nothing for 100 microseconds now waits until that function has
   counted an entry in, or a millisecond has passed, and does not wait
   while a queue still counts one (`runtime/waw_job_wait.cpp`, the
   campaign's executable on Android only; `MW2_JOB_IDLE_WAIT_US`).
   116.5 frames a second over five runs against 112.8 over three without,
   and a third to a fifth of the time under 108 (the table above). The
   main thread's own wait for its jobs (sub_8242CDC8) still goes round;
   other waits before a worker sleeps (20, 500 microseconds) were not
   measured.
   The multiplayer's executable has the same loop (sub_82413120 calls
   sub_82412E58 for ever; the lap, the add function sub_824131C0 and the
   queues at 0x85FEBD00 are the campaign's, found by their instructions,
   `runtime/title.h`) and had no hook: held with the screen off, both workers
   took 99% of a core each (199% of the game's process on the AYN Thor, in a
   match with bots and in the menu after it). Its lap's first line now holds
   them while the game is held (`runtime/waw_job_wait.cpp`,
   `tests/waw_job_wait_test.cpp`); the idle wait stays off there, so in play
   they go round as before: 85% of a core each in a match with bots (84.8 and
   84.8 over 12 s) and 87% each in its menu, two cores of heat for every
   multiplayer player. A sleeping wait there would have to end at the same
   place the campaign's does (`T_Job_Add`'s count of entries), and was not
   measured.
4. Done: the launcher's report target is World at War's own repository
   and form option (`launcher/report.cpp`, compiled with this title's
   defines; the repository is private until the owner releases it).
5. The downloadable maps and the title update. DLC is hidden until the map
   packs and the title update are proven: the app offers no DLC step in its setup (two
   steps, the disc and the build) and no Add DLC in the launcher, as Black
   Ops' does (`Dlc.offered`, `SetupStepsTest`); the packs need the title
   update, which this port does not run.
6. The app's Nazi Zombies text: the thirteen translations were read for
   sense on 28 November 2026, without a native reader. French, Korean and
   Turkish were put in the register the rest of each file uses (vous, 해요,
   sen) and Turkish names the campaign as the app's entry does (Hikâye).
   Still doubtful: "Mission Select" is translated in each language though
   the disc's menu may say it in English; Arabic's word for a console
   (الجهاز المنزلي) is one of two the main file uses.
