# Changelog

All notable changes to the Modern Warfare 2 Android native recompilation project will be documented in this file.

## [Unreleased]

- **The "Before you play" panel scrolls: on a landscape phone 720 dp tall (the Skyth K56) its OK and Don't show again buttons were below the screen, so only Back closed it and it came back at every start (found by the K56 check of 9 December; `GameHelp.kt` is unchanged since before the published build).** The panel is in a `ScrollView` now, 460 dp wide as before and centred with 8 dp above and below. Tested: `GameHelpTest` (a 300 dp screen: the panel is taller than the screen, the view no taller than it, both buttons inside the view and on the screen once it is scrolled to its end, a tall screen needs no scrolling, and the buttons still close it).

- **Black Ops II asks the driver catalog as `bo2`, not as `bo1` (`DriverCatalog.game`, since the commit that made the Black Ops II flavour), and `tools/driver_catalog.py` accepts `bo2` as a report's game.** No report in the catalog names `bo1` or `bo2`, so no driver choice changes today; a report written for Black Ops would have reached Black Ops II and one for Black Ops II could not have been written. `DriverCatalogTest` runs the Thor's and the Flip 2's Turnip over `bo2` as over the other games.

- **The set-up's build sentence says what a slow phone takes: "It usually takes 3 to 15 minutes on a recent phone, and 10 to 41 on a slower one such as the Skyth K56" (all fourteen languages; the sentence said "3 to 15 minutes").** The K56's builds of 9 December: Call of Duty 4 9 min 55 s, World at War 12 min 31 s, Modern Warfare 2 14 min 34 s, Black Ops 18 min 39 s, Modern Warfare 3 20 min 50 s, Black Ops II 27 min 53 s, Ghosts 30 min 22 s, Advanced Warfare 34 min 37 s, Black Ops III 40 min 55 s. Black Ops III's sentence names the Thor's and the Flip 2's times and is as it was.

- **The READMEs of the nine titles carry the K56 check of 9 December: a K56 row for Modern Warfare 3, Modern Warfare 2, Call of Duty 4 and Advanced Warfare; World at War's, Black Ops', Ghosts', Black Ops II's and Black Ops III's figures as measured (World at War 16 in Semper Fi, not 20 to 21; Black Ops III 10 to 11 in a Combine match, not 16; Ghosts without the black patches); the Mali table's "Fixed in the next update" is "Fixed in v0.1.20" (v0.1.15 for Call of Duty 4 and Advanced Warfare); the build times on the K56.** Black Ops' README says what the check found and the published app does as well: on a 6 GB phone Operation 40's first visit can be closed by Android's low-memory killer (game at 3.84 GB; the second visit played at 13.1 FPS). Advanced Warfare's README says how to pass Induction's drop-pod lever (X held about a fifth of a second, twice a second).

- **The eight released titles draw as their published builds did: a draw's vertex index offset (`VGT_INDX_OFFSET`, D3D's BaseVertexIndex) is added to its vertices only for a title that sets `T_INDEX_OFFSET` in `runtime/title.h`, and none of the eight does (`MW2_INDEX_OFFSET=1|0` says otherwise for a run; the renderer's first lines say which). A release measure, not the fix of a known cause.** With the offset added for every title, a Retroid Pocket Flip 2 (Adreno 650, Turnip 27.0.0-R2) logged two GPU faults in 22 Black Ops III plays (the kernel's `kgsl` lines): a GPU hang that lost the device 25 s into the first Shadows of Evil after an update install, and a GPU page fault in a Combine match with bots that the game played through; the published build had none in 19 plays, and with the offset off again none in 14 (four of them from the same seeded first play on one install, offset off, on, on, off: none in either arm). So the offset is the leading suspect, not a proven cause. In Black Ops III it moves only D3D's one-vertex point that draws nothing (its position becomes index 0's instead of not-a-number) and two or three two-vertex point lists a match at offset 65,534, so nothing visible is lost. Not yet tested: where those point lists' vertex fetches land, and Turnip with the not-a-number points (`MW2_FINITE_POSITION=1` with the offset on separates the two); a shipped title gets the offset back only once it has been measured with it on the phones. Tested: `tests/index_offset_titles.cpp` (each title compiled with its value: 0 for the released titles); docs/rendering.md, The vertex index offset.

- **World at War's Resume Game no longer ends in "Unable to read from memory device" (`GAME_SAVE_UNABLE_TO_READ_FROM_DEVICE`) after a checkpoint made at a level's start, and a save already broken that way is put back to the one before it (C0262; found by the update gate of 7 December on an AYN Thor and a Retroid Pocket Flip 2, in v0.1.3's app as in the next one, on a save the game itself had written).** The save is made in two halves: the server's, which the request puts in the save, and the client's (the effects' and the HUD's state), which the client's frame adds a frame or more later (`sub_822C5950`; 85 ms later on Windows). A script's `SaveGame` commits in the call that finishes its request, before the client's half, and `checkpoint_save.cpp` wrote the file at that commit: its header gave the second buffer's length as 0 and the second buffer was 4 bytes. The title reads each buffer whole and takes a read of 0 bytes for a failed device (`sub_822AD2A0`, the error raised in `sub_82212180` from the loader `sub_82212C88`), so Resume Game ended at the level's load, at every try, for a player who had left between the level's first autosave (`AUTOSAVE_LEVELSTART`, 8 s after the level's start save on the Thor: 682,535 bytes there, 682,664 on the Flip) and a later one, which scripts commit after the client's half (`SaveGameNoCommit`, then `CommitSave`; the checkpoint at the beach, which the feature was checked with, is one). The level's start save, one step older, was whole and loaded. Now a commit whose save has no client half leaves its file waiting (`runtime/checkpoint_gate.h`), and the hook on `sub_822C5950` writes it once the byte at +0x10500 of the save says the half is in: the file of the same checkpoint on Windows is 1,112 + 681,324 + 521,347 bytes. A package the title cannot read (a length of 0, a file shorter than its header says) is moved aside as `savegame.svg.bad` when the title mounts it and the backup (`savegame.svg.bak`) takes its place when it is whole; with no whole backup there is no save, which the title meets as a player who has not saved yet (`runtime/kernel/save_mend.cpp`, [docs/saves.md](docs/saves.md)). `XamContentDelete` removes both copies. Tests: `checkpoint-gate` (24 checks) and `save-mend` (44), each failing on the defect it guards against (seven mutants); ctest 72 of 72 and the root's tests-only configuration 39 of 39 in WSL; the Kotlin suites of the Mw2 and Waw flavours 578 tests each, 0 failed, 1 skipped.
  Seen on Windows with the Thor's own files (its `savegame.svg`, 682,535 bytes, and `savegame.svg.bak`, 1,163,177), the parent commit against this branch. Before: Resume Game reads 1,112 bytes, 681,419, then 0 and ends in the error screen; with the level's start save alone, the resumed level's first checkpoint is written as 1,112 + 681,329 + 4 bytes. After: the mount logs "savegame.svg cannot be read by the title (kept as savegame.svg.bad); the save before it is the save again", Semper Fi loads from the 1,163,177-byte save (reads of 1,112, 667,163 and 494,902 bytes), and the next checkpoint is held ("its file waits for it") and written 85 ms later with its second half; a later run resumes from that file (reads of 1,112, 681,324 and 521,347) into the opening scene. On the K56 (a fresh install of the branch's app, scripted): the first checkpoint of Semper Fi is written whole (`AUTOSAVE_LEVELSTART`, 1,112 + 682,526 + 494,300 = 1,177,938 bytes) and Resume Game on it plays the opening scene; the Thor's broken save with its backup is put right at the mount (the broken file kept as `savegame.svg.bad`, Semper Fi loads and plays, the next checkpoint is written whole at 1,204,100 bytes); the same broken save with no backup is refused with no error, the title meeting a player who has not saved (`SaveExists` false, as on a first run), and a new game from the menus starts and writes a whole start save.

- **Call of Duty 4's campaign on a small Mali (K56, Mali-G57 with one shader core): the 960x540 frame no longer opens two render passes for 48 point draws that write nothing, nor loads and stores an unused depth/stencil surface for the colour grade and HUD, and the scene may step down to 50% under GPU load (5 runs a side over the same camera tape; `MW2_MALI_FRAME_PASS=0` restores the old layout).** Same 58% scene: 41.4 → 45.8 frames a second, GPU 24.1 → 21.7 ms; the 50% scene: 51.1 frames a second, 19.5 ms (42%: 56.5, 17.6 ms, kept as an explicit setting for its coarser distant edges). The 1% low frame rate (about 22) did not move. On by default only for Call of Duty 4's campaign on one- or two-core Mali at the 960x540 frame; other titles, chips and frame sizes are unchanged.

- **A first start after an install builds Modern Warfare 3's campaign (Black Tuesday), Advanced Warfare's campaign (Induction) and Black Ops III's zombies (Shadows of Evil) from the app's lists of their pipelines while the level loads, and Call of Duty 4's The Bog builds the sun's shadows' own pipelines with the rest; the lists are used on an Adreno under Turnip (Retroid Pocket Flip 2, AYN Thor) as well as on a Mali of one or two shader cores (K56) (measured from fresh installs on all three: Induction's hold of 8 to 10 s on the K56 is gone, Black Tuesday's 1% low on the AYN Thor rose from 78 and 86 to 104 and 103, The Bog's on the Flip 2 from 44 to 50 to 52 to 55).** A pipeline is two programs and the state they are drawn with, and that state is only in a run's own draws, so a first visit compiled each pipeline at the draw that first asked for it: about 25 at one spot of Black Tuesday on the K56 (a 542 to 653 ms frame in three of three first starts), an 8 to 10 s hold in Induction's opening on the K56 (gone on a second start), 43 to 48 ms frames on the Flip 2 where the adaptive rule turned the sun's shadows on in The Bog, and Shadows of Evil's 1% low halved on the Thor's first run (runs of the three phones before this change). A second start had none of it because of two caches, both gone after an install: the driver's (`pipeline<_mp>.cache*`) and the run's list of every pipeline it built with the programs' microcode (`shader_cache<_mp>.bin` in the app's external files), whose pipelines the warm-up rebuilds behind the title screen -- which is why deleting the driver's cache alone did not bring the Thor's low back (502 pipelines rebuilt in 8.4 s, 486 compiled by the driver, before the menus were through). The lists (`known_<title>.inc`, `tools/known_pipelines.py`) hold keys only -- two program names (hashes of microcode) and the state -- and the same keys were drawn on all three phones (The Bog: 208 and 216 of the K56's 224; Black Tuesday: 450 of 456; Shadows of Evil: 357 of the K56's 434), so one list serves them: `known_mw3.inc` 577 pipelines (4 first visits, K56 and Thor), `known_aw.inc` 405, `known_bo3zm.inc` 531, and The Bog's list gains the Flip 2's 61. What only the sun's shadows draw is marked and built only where they may come on (not on a small Mali under the adaptive rule, not with `MW2_SHADOWS=0`). Advanced Warfare's campaign and Black Ops III's zombies hand their programs over as the others do (D3D's two routines, Modern Warfare 3's word for word: AW `820DB2B8`/`820E54C0`, BO3 title update 5 `826EF850`/`826FC948`; the game libraries export them, so no new game package); Modern Warfare 3's campaign keeps handing every program to the shader workers where no list is used. A program drawn with the generated parameter (many of Black Ops III's) is named and built ahead with it. The list's entries are built in the order its first run drew with them, before a previous run's recorded ones. `MW2_KNOWN_PIPELINES=0` turns it off, `=1` tries it on another device (`docs/switches.md`).
  Tested: `tests/known_pipelines_test.cpp` (the new names, the device and shadow rules, the lists the app carries) and `tests/known_pipelines_tool_test.py` (marks, refusals, devices kept).
  Measured from fresh installs with the list off and on in turn (off, on, on, off; off is `MW2_KNOWN_PIPELINES=0`, what the release before did on these phones): on the Retroid Pocket Flip 2 (Adreno 650, Turnip), The Bog with the adaptive shadows: pipelines built in play 138 to 185 against 3 to 7, the time stood still for pipelines 433 to 688 ms against 64 to 76, the 1% low 44.4 to 49.5 against 51.8 to 55.0 (a warm second start: 53.5), the load 31 s both ways; its longest frame (207 and 263 ms) is the title's own, which warm starts have too. On the AYN Thor (Adreno 740, Turnip), Black Tuesday, 120 s of play: 396 to 496 built in play against 10 to 13, 1.38 to 1.42 s stood still against 49 to 71 ms, the 1% low 78.1 and 85.5 against 104.2 and 103.1, about 1 s longer to reach play (the list is built in the loading screen); that list was recorded partly on that phone and level. On the K56 (Mali-G57, a limit of 24), Black Tuesday and Induction: 262 to 290 built in play against 2 to 8, 2.4 to 12.6 s stood still against 34 to 245 ms, Induction's "Preparing graphics" hold of 8.0 and 10.2 s gone in both runs with the list, Black Tuesday's first-visit hitch at about 62 s 308 and 797 ms against 172 and 141; the 1% low did not move beyond the runs' scatter, and the level comes 3.3 s (Black Tuesday) and 7.3 s (Induction) later. Shadows of Evil has no valid first-run measurement yet (its scripted player goes down within the window).

- **An Adreno now draws the frame through the display's colour table in one rendering instance, as a Mali already did (`MW2_FRAME_DRAWN`, unset now 1 on a Mali and an Adreno; `MW2_FRAME_DRAWN=0` copies the frame and applies the table in a compute pass as before; Retroid Pocket Flip 2, Call of Duty 4's campaign uncapped: 158.4 frames a second against 142.5, the chip 5.94 ms a frame against 6.91).** The copy into the swapchain image and the compute pass over it took the Flip 2's Adreno 650 1.37 of its 8.22 ms a frame; the one instance samples the frame and the table into the swapchain image as a colour attachment. The picture was the same by eye at the same moments of The Bog both ways. With this build the Flip 2's log says `renderer: the frame is drawn through the display's colour table into the image the window is shown (an Adreno)`, and sixteen 95-second starts of The Bog drew through it without an error. The vendor test is `0x5143` beside the Mali's `0x13B5` in `renderer.cpp`; any other chip keeps the copy and the compute pass.

- **A level's first full view no longer waits for its textures on a warm start: the textures the first 240 frames after a load bound are kept as a list, and during the next load each one whose memory holds the same bytes again is uploaded in the loading screen's frames (`MW2_TEXTURES_AHEAD`, on by default on a phone; Retroid Pocket Flip 2, Call of Duty 4's The Bog, eight warm starts each way alternated: the first full view 36.9 to 84.2 ms, median 42.7, against 185.6 to 216.0, median 190.1; a slot's staging buffer at most 16 MB against 91).** The first frames after a load bind every texture of the view for the first time, and each was read, swapped, staged and given an image in the middle of the frame that binds it: half of a 300 ms burst of the ring consumer was `Upload`, the driver's share eight times what it is later, and 757 uploads overflowed their slot's staging into buffers of their own. Nothing a title loads says which textures a frame will bind, so the cache keeps, per executable, each bound fetch constant with the signature of its bytes and four of its words (`runtime/gpu/vulkan/textures_ahead.h`, `textures-ahead-<entry point>.bin` in the app's cache folder, 8,192 entries at most), written off the consumer's thread when those frames are over; during the next load `vk::textures::UploadAhead` looks at 512 entries a frame and uploads, through `Upload` as the first draw would have, each whose memory signs as the list says, at most 4 ms and half the slot's staging buffer a frame and up to three quarters of the texture budget. An entry is uploaded only when its memory holds exactly the bytes its first draw read, so a list can be useless (another level, a moved pool), never wrong, and the watch treats an image uploaded ahead as any other.
  Measured on the Flip 2 (Adreno 650, Turnip) with the same build and `MW2_TEXTURES_AHEAD=0` as the control, a fresh install with the list kept by a first start: 1,027 to 1,046 textures (107 to 109 MB) went up in 148 to 156 ms of the renderer's thread spread over the loading screen, the last 20.5 to 20.8 s before the first world frame; the frame after the first full view 32 to 34 ms against 52 to 59; the full view 0.14 s sooner after the `devmap` (its own frame's saving) and the frames per second after it the same (59.8 and 59.9 medians), the long frames later in the level the title's own on both sides. The first full view and the two frames after it still take about twice a later frame (33 to 43 ms against 16 to 18), each frame slot's first heavy frame paying for its share of the arena and the watch's first registrations of the vertex data (docs/textures.md, Uploaded ahead of a level's first frames). Tests: `textures-ahead` (the list's file, its merge, the course of a load and its 240 frames).

- **The visual check (`tools/visualqa`) can be told that a map has a wall built of blocks of the renderer's block size: there a lattice whose blocks moved since the frame before together with what is round them is said, not judged, and the renderer's blocks, which stand on the frame's own grid or come and go on it, still fail (`Context.block_wall`, `frames.lattice_moved`, docs/visualqa.md).** A frame's blocks are looked for in the frame before within 16 pixels of the 960-wide picture the check reads: they moved with the picture where 80% of them stood out the same way at one shift and what is round them, their own pixels left out, is 0.85 alike there; found a whole block along, they stood (the grid's blocks coming back where others were). A run of lattice frames whose blocks moved so, 2 pixels of a 1920-wide frame or more, in at least half of its frames is a note. With the exception on, the lattices recorded on the phone's own driver fail as they do without it (Modern Warfare 3's Dome: 5 of 246 lattice frames found with what was round them, none moved; Call of Duty 4's Bog: none). No other scenario says it and no number of the block check changed; the labelled set gives the same results as before for every recording in it.
  Tested: `tests/visualqa_test.py` (a wall moving 6 pixels a frame is a note with the exception and fails without it, recorded twice a frame too; a lattice that stands, blocks of one grid that come and go, a chequer that swaps its squares on a bare ground and a lattice that moves exactly a block a frame fail with it; `lattice_moved`'s values).


## [v0.1.21] - 2026-12-08

The eight releases of 8 December 2026 (Modern Warfare 3 and Modern Warfare 2
v0.1.21, Call of Duty 4 and Advanced Warfare v0.1.16, Black Ops III v0.1.5,
World at War and Black Ops v0.1.4, Ghosts v0.1.2), built from `8b9942e3`.
Everything below was under `[Unreleased]` at that commit.

- **The public mirrors' `tests` run counts its 70 checks again: `param-gen-draw`, which needs a Vulkan loader to link, is registered as skipped where there is none instead of not at all (after the sync of 8 December every mirror's `tests` failed on "registered checks: 69, expected: 70": the runner has Vulkan's headers only, `tools/ci_toolchain.sh`).** Where a loader is linked it is built and run as before. Checked in WSL (Ubuntu 24.04): with `find_package(Vulkan)` turned off and the headers named, as the runner has it, 69 registered against 70 before and 70 of 70 after, the check shown as skipped; with the loader (lavapipe) 70 of 70 passed, `param-gen-draw` among them, and the root's tests-only configuration 39 of 39.

- **Touch controls: at a low opacity the letters of A, B, X, Y and the D-pad's arrows stay (C0363: at a low opacity "the A B X Y buttons and the arrows don't have a white indicator" while the other buttons kept theirs; all eight titles, they share one overlay).** The opacity of a control (Menu → Edit controls → Opacity, 5 to 100%) was multiplied into everything `TouchOverlayView` drew for A, B, X, Y (the letter and its shadow, `drawButton`) and for the D-pad (the four arrows, `drawDpad`), so at 5% their letters were drawn at 5% of 255 and 5% of 180: nothing. LB, RB, RT, LT, Start, Back and the stick clicks (LS, RS) draw their main label in plain white whatever the opacity, which is why only those kept a marking. A legend (a letter, an arrow, a caption: A, ▲, RT, FIRE, RUN, ▶) now keeps its own strength at every opacity (`legendColor`/`legendAlpha`): the opacity setting fades the control's body (fill, rim, glow) and the legend stays, for A, B, X, Y, the four arrows, the captions FIRE, AIM, RUN, MELEE and the label of a button that has no special look (Talk). Only a hidden control shown in the editor still dims its legend, to 45%. At the default opacity (40 to 45%) the letters of A, B, X, Y and the arrows are brighter than before, like those of LB, RB and the triggers always were. The stick's own LS/RS on its knob is not a button's legend and still goes with the stick. A unit test (`TouchLegendTest`, Robolectric, draws the default layout and records every string and the alpha it was drawn with) fails on the old drawing (the legends at 45% differ from the legends at 100%; the letter A at 5% is drawn at an alpha of 12 of 255, its shadow at 8) and passes on the new one.
  Seen on an AYN Thor (Adreno 740, 1920x1080) in Modern Warfare 2's and Call of Duty 4's campaigns on this branch's head: screenshots of the same moment at 100%, 50% and 5% before and after, `D:\recomp\TouchLegend\shots\`.

- **A held World at War no longer leaves its main thread at 100% of a core when the screen goes off while one of its job workers is stopped inside a job (AYN Thor, Semper Fi: 100.3% held before, 0.3 to 1.2% in 18 holds after).** The title's wait for the jobs it needs (`sub_8242CDC8` in the campaign, `sub_82413048` in the multiplayer) goes round for ever: it asks its predicate, helps with what the queues hold (`sub_8242CCA8`, the multiplayer's `sub_82412F28`: it clears the workers' event and takes entries the way a lap does), asks again, and nothing in a round waits, sleeps or yields, so none of the places the pause gate holds a thread is in it. The gate stops a worker where it yields, and that can be inside a job: `kill -USR2` stacks of a held Semper Fi, 14 to 18 s into the hold, have guest thread 5 stopped in `NtYieldExecution` (`sub_82383DF8`, under the spin lock `sub_82335A08`, in the job `sub_823D65C8`) and the main thread, which is waiting for jobs, in `sub_8242CDC8`, `sub_8242CCA8`, `sub_8242CB78` and `NtClearEvent` for as long as the game was held, nothing else of the process over 3%. `T_Job_Help` (`runtime/title.h`, both executables; the multiplayer's is the only function of its image with the same instructions and the same 288 bytes) is now hooked at its first line with `kernel::HoldWhileAway()`, as the worker's lap is (`runtime/waw_job_wait.cpp`), so a thread that waits for jobs is stopped where the thread it waits for is.
  Measured on the Thor with the screen off by `KEYCODE_SLEEP` (the same process held and woken over and over in Semper Fi, thread ticks from `/proc`). c90548ca: the first hold of a run, 236 s into the level, 100.8% with the main thread alone at 99.8%; a run of 13 short holds (15 s dark) at other instants had 4 of them at 100.4 to 101.7% (main thread alone) and the rest at 0.5 to 0.8%. With the change: two runs by the first recipe (5 holds, from 239 s into the level) 0.7 to 0.9%, and 13 short holds 0.3 to 1.2%: none of 18 held above 1.2%. The wake is as before: 120 frames a second from 3 s after the key in every hold, the sound's threads standing still while held (`AudioTrack` 156 and 156 ticks, `audio worker` 240 and 241) and running again 9 s after the wake (16 and 29 ticks more), and the picture moving between the pictures taken 1.5, 4 and 9 s after it. `tests/waw_job_wait_test.cpp`: a thread that waits for jobs, alone and with a job held in a yield, stops while the game is held, goes on when it is back and in a kept game; without the held line in the hook all four builds of the test abort at "a held game holds the thread that waits for jobs".

- **A System Link match of Modern Warfare 2 that its host leaves by itself (the screen off for longer than the bound, or End match on the notification) now ends for the players the way the pause menu's End Game ends it: they read the match summary, not the error "Playlist has no entries" (two Windows copies, host and joiner, the host's screen lost by `MW2_PAUSE_AT` with `MW2_AWAY_KEEP=10`: before 2 of 2 joiners on the error, after 2 of 2 on the summary; a hand-made End Game: 2 of 2 on the summary, as before).** The leave at the bound was `disconnect` through the title's console, for every title. The title's reading of a server that has dropped it (`sub_82184910`, which takes the reason the server gave) knows: the match ended (`EXE_MATCHENDED` or `EXE_SERVERQUIT`: `Com_Error(3) EXE_DISCONNECTED` and the match summary), the rounds are done (`roundsdone`: nothing), a migration that failed, and anything else, which is a host that vanished: the title then migrates the host to one of the players left (`sub_82198618`, the playlist's `Migrating host: copying 8 states` and `Choosing next playlist`, `sub_822E5CF8`), and a System Link game has no playlist, so the player read `Com_Error(1) Playlist  has no entries`. A host's raw `disconnect` falls in the last kind [the reason the joiner was given is not logged; read from the player's call stack in one run (`MW2_TRACE_ERRORS=1`), which goes from `sub_82184910` to `sub_82198618` to the playlist's error, and the same three playlist lines in 4 of 4 runs: 2 with a `!disconnect` line, 2 through the bound]. The pause menu's End Game is another route: the menu's response `endround` goes to the server as `cmd mr <server id> -1 endround` (`sub_822E9A90`; the id is the word at 0x82545D60, 16 in every run here and the same number the title's own menu sent), the match ends for everybody, the player sees "Draw" and then the summary, and 10.1 to 10.7 s later the title's own map rotation disconnects the host: the player's log has `Com_Error(3) from 82184AA0: EXE_DISCONNECTED` (the match-ended branch) and the screen stays on the summary. The runtime now sends that when the copy hosts a System Link match that is on (`away::SystemLinkMatch`, told by `UpdateHosting` in `kernel/xam.cpp`: a session that is on from the server spawning its map to `XSessionEnd`) and the title has the id to send it with (`T_DATA_ClServerId`, Modern Warfare 2's multiplayer, the disc's version): `away_policy.h`'s `LeavingAs`, `away.cpp`'s `LeaveTheMatch`. A client, a lobby, a Live party's or private match's host and every other title still send `disconnect` as before (Modern Warfare 3, one run on Windows: the host's `disconnect`, the player's "Host has left the game"). The Leave band is 30 s instead of 5 for the End Game (`kEndMatchSeconds`; the game is held as soon as nobody is heard any more, 11 s after the leave in the runs) so the title is not held before it has disconnected, and the app's wake lock after the leave is 30 s instead of 10 (`AwayNotice.LEAVE_MS`) for the same reason. A leave not yet taken up is taken back with the player's return, End Game's text included. Title update 6's multiplayer has no entry (its executable is not here, so its address is not known): there the leave is `disconnect` as before. Not run on a phone. Tests: `away-policy` (what leaves with what, the longer band, its reset at the end of a spell) and `AwayNoticeTest`; host suite `cmake -S tests` 69 of 69, root tests-only configuration 40 of 40.

- **A Black Ops match kept going with the screen off no longer runs out of voice states (`Com_Error` "ran out of voice states", seen once on an AYN Thor 13 s after the screen went off, the PC player then reading "Lost connection to host"): a kept game's mixer now goes on, unheard.** Black Ops' sound engine hands a sound's voice state (a pool of 222 entries of 180 bytes, `sub_824A9A38` takes one and calls `Com_Error` when none is free) back only from its mixing thread (`sub_824A3DA0`: retire finished sounds, `sub_824AA028`; mix one of six blocks, `sub_824A8F18`; at six blocks ahead wait for the callback to take one). The runtime held the mixer while the game was away even when the game was kept for other players (`away::WaitWhilePaused(evenOnline)` in `runtime/apu/audio.cpp`), so the title went on at ten frames a second, starting sounds, with nothing retiring them. Measured with the new `MW2_TRACE_VOICES=1` (the count in use once a second while away; `docs/switches.md`), a hosted match with six bots and the PC joined, screen off, on an AYN Thor: with the mixer held the count went from 50 to 208 of 222 in 27 s and then sawed between 98 and 208 for the rest of the 100 s (0 mixer callbacks a second); with the mixer going it stayed at a median of 8 and a most of 33 (187 callbacks a second, 48000/256), and the final build 10 and 34. On a PC (Windows, a bots match with the kept state forced and the game sent away for 40 to 90 s at a time, 18 cycles with the old behaviour): the peak was 190 to 214 in every cycle, 8 short of the pool at its worst; with the mixer going, 17 to 42 in 3 cycles. The death itself is a race at that ceiling and was not reproduced here (0 deaths in the 19 held-mixer cycles on the PC and the Thor, the one seen death on the Thor earlier), so the proof is the margin: 222 minus 214 against 222 minus 42. The mixer's frames are dropped at the sink while away (the AAudio stream stays paused) and it costs the Sound Mix thread 4 to 5% of a core kept dark on the Thor; a held game (nobody else in it) still holds the mixer, and the voice capture stays held. `kept-dark-cost` (849c42b3) changes other code (the waits) and merges with this without a conflict; run together on the Thor (this change with it merged) the pool stayed low (median 5, most 25) and a kept Black Ops cost 214% of a core, its 206% plus the mixer, so they need not merge together. The test `away-policy` now says the mixer goes on while players are kept and stops while held.

- **A Black Ops host that is kept with the screen off now costs 206% of an AYN Thor's cores, not 399% (main thread and server 95% -> under 5%, back end 9% -> under 1%; the two job workers stay at 97% each, which is open).** Black Ops' main thread, server, back end and job workers wait for one another by polling an event, yielding and popping batches with no system call between; the runtime sleeps in those waits only on the class of device it measured them on (a Mali of one or two shader cores, `runtime/busy_waits.h`) and leaves them awake elsewhere, because a sleep is a loss where cores are not short. A game that is kept is paced to ten frames a second and not drawn, so there is no frame rate for a sleep to cost, and every thread that polled for a frame spun for the hundred milliseconds between two. While the game is away every device now takes the measured class's waits (`waits::Choose`, asked at each wait: `kernel::Wait`, `kernel::Yield`, `KeDelayExecutionThread`, `jq_wait.cpp`); in front nothing changes and a switch (`MW2_POLL_YIELD`, `MW2_YIELD_SLEEP_US`, `MW2_SLEEP0_YIELD`, `MW2_JQ_WAIT_US`) decides in both states. Measured on an AYN Thor (Black Ops, the PC joined, `MW2_AWAY_KEEP=120`, four 30 s windows): 397.5, 400.8, 399.3, 396.6% before (ThorQueue21, `D:\recomp\ThorQueue21\runs\b2-bo1`) and 206.4, 206.9, 207.2, 206.2% after (`D:\recomp\ThorQueue22\runs\b3-bo1fix`); the process's yields and waits for no time a second 510,000 and 510,000 before (`MW2_TRACE_JQ_HELD`) and 5,900 and 6,000 after; 1,211 frames at ten a second still ran undrawn (1,212 before), the PC's window showed the live match at 76 s and 111 s (HUD clock and score changing) and `disconnect` ran at 120.07 s with the PC told "Host has left the game". What is left: the two job workers (`guest thread 5` and `6`) pop 440,000 to 560,000 times a second each, all of them a batch of `r_draw_lightmap` or `r_draw_decal` whose function answers "not done", and the lap rule (`runtime/jq_wait.cpp`) does not put them to sleep although it is on in that state (200 us a lap): its row needs the same batch bytes at every pop, and these batches' bytes are presumably not the same each time [inference, not read from a dump]. The host test is `busy-waits` (`tests/busy_waits_test.cpp`, `AGameThatIsAwaySleepsOnEveryDevice`); WSL ctest: 69 of 69 (`cmake -S tests`) and 39 of 39 (`-DMW2_TESTS_ONLY=ON`).

- **An Adreno 615 to 619 (Snapdragon 670, 710, 712, 720G, 730, 732G, 480, 690, 695, 750G) is held to a run it can keep, the opt-in uClamp switch is there for it, and the on-device setup takes the disc's executables with one read (changes of a fork's author, cykside/bo3-recomp, taken with his authorship, `4a102557` `879855ab` `e32dcd50` `0571df19` `e1406003` `86b924ec`, adapted to head and to all eight titles; no phone of that class was run, none is here).** The class is read by one rule from the kernel's `gpu_model` (`runtime/adreno_class.h`, `FrameRates.adreno6xxGen1`; "Adreno650v3" is what the Flip 2 says, read on the phone): 615, 616, 618 and 619, not a 610, 612, 620, 630, 640, 642L, 643, 644, 650 or 740 (`tests/adreno_class_test.cpp` and `FrameRatesTest`, one table of chip names). On it Auto starts at 60 and may go to 30 (the app's limit says 60 too: the runtime's governor starts at the first of `MW2_FPS_STEPS` and leaves the limiter at `MW2_FPS_LIMIT`, so the fork's steps alone would have held a 120 Hz screen at 120 while the governor judged it against 60), the shader budget the start compiles is 15 pipelines / 250 ms whatever its memory, and the scene may step to 50%, as every step below 58% only where the chip is half a frame and more behind. The uClamp switch (Settings, off by default, shown on that class only, given to a run on that class only) asks the scheduler for the clamp alone: the fork's call put the game thread back to SCHED_OTHER, nice 0, undoing `RaiseThreadPriority`'s -8 (kernel 5.4 `__setscheduler`, read), which `SCHED_FLAG_KEEP_POLICY | SCHED_FLAG_KEEP_PARAMS` prevents; another chip is left alone (`MW2_UCLAMP=force` tries a kernel), and the Flip 2's kernel 4.19.157 has `CONFIG_UCLAMP_TASK` not set (read from `/proc/config.gz`), where the call is refused before anything changes (read; not run). `GameBuild` hashes while it copies and keeps a note (`.sha`: hash, size and time) that the screens believe only while the file is as it was, the build reads and hashes every byte as before, the copies through a small pool stop with their caller, and the report says how long taking the executables took; the fork's two GameBuild commits did not compile (a variable used outside its scope) and now do. Indonesian: the 18 strings head still lacked. Tests: `tests/` ctest 70 of 70 (the new `adreno-class` among them) and the app's unit suite 574 tests, 0 failed, 1 skipped (as before), both in WSL / on the PC; `perf.cpp` was only syntax-checked with the host's g++. Not measured: what any of it does on a Poco X3 NFC, the setup's time against head's, a run on the Flip 2 with this build.

- **A Mali: grass, bushes, palm crowns and fences no longer turn black for a frame (the K56, Mali-G57 with one shader core, Arm's driver r41p0: Call of Duty 4's The Bog, Modern Warfare 3's and Black Ops' bots).** For a frame or a few, the ground under a clump of grass was black inside straight zigzag edges with the blades drawn over it, a palm's crown had black specks, or a fence or a bush had black patches. That driver writes a cutout's depth where its pixel program discards when the draw is made straight after another with nothing sent between the two: the driver self-test now asks it (a second draw of the cutout's pipeline with nothing sent since the first, with the sets bound again, with the culling set again, with the tests set again) and the K56 answers `lost`, `lost`, `kept`, `kept`; its verdict, its six pixels and the driver form it picks are as they were. Arm's erratum 3809538 is about a pipeline's change, and there is none here. A title's draws never follow each other so; the renderer's do, where a run of draws merged into one hardware draw is cut in two: the index stream's 1 MB chunk ends inside it, two or three times a frame and at another draw each frame, and the second half is a hardware draw that sets nothing. A grass card drawn so before the ground behind it kept the ground out, and the clear colour stayed. On a Mali every hardware draw that sends no depth and stencil tests of its own is now sent the last ones again by the recorder (`MW2_STATE_AT_DRAWS`, 0 turns it off; `runtime/gpu/vulkan/bind_state.h`, `tests/bind_state_test.cpp`). Run on the K56 (6 December 2026): 240 recorded frames of The Bog replayed (the second of two passes signed) are the same 240 frames with the rule at 1 MB and at 64 KB chunks (`MW2_DEBUG_INDEX_CHUNK`) and in five runs, and without it 239 and 180 of them are; with every frame dumped, the frames that differ at 64 KB have black the rule's frame lacks (119 of 121, 108,446 black pixels, the largest patch 5,354 pixels; the other 2 have 134 darker pixels) and none has black that only the rule's frame has; with the rule off the build signs the same 240 frames as the build before it, so the rule changes nothing where it is not on. In play, four scenes of 86 to 116 s with the frames `MW2_FLASH_BLACK` marked and judged by eye (not blind): without the rule 2 patches in The Bog (86 s), 1 in Modern Warfare 3's bots (94 s), none in Call of Duty 4's bots (95 s) and 13 or more in Black Ops' bots (116 s), with it none in 112, 86, 101 and 112 s. The frame rate is the same within the runs' spread (one run of each, the phone at 58 to 87 C). Nothing changes on another vendor's chip: the rule is on only where `MW2_STATE_AFTER_BIND` is. Not looked at yet: any Mali driver but the K56's r41p0, and any Adreno (the self-test and the replay are what a second phone should run).
  Seen on two Adrenos since (6 December 2026): on an AYN Thor (Adreno 740) the driver self-test of all eight drivers the launcher offers gives the same verdict and the same six pixels before and after, with no `bind=` line (it is written for Arm drivers only); on a Retroid Pocket Flip 2 (Adreno 650) 360 of 360 replayed frames of The Bog are identical and the rule sent the tests again 0 times.

- **The first System Link join after a fresh install no longer fails (Advanced Warfare on an AYN Thor: "Unable to join game session" at every first launch, 0 of 12 before this work and 0 of 2 in it, while the second launch joined).** The XDK's `XSessionCreate`, linked into the title (`sub_821959C8` in the disc's multiplayer), sends its request to XAM with `XMsgStartIORequest` and, when it gave no overlapped block, reads the answer from the thread's last error: `GetLastError()` not zero is `ERROR_FUNCTION_FAILED`. The runtime made the session, answered success in the return value and left that word alone, so the title read whatever the thread's last failed call had put there. On a phone that is 2 (`ERROR_FILE_NOT_FOUND`) from the first second of every run: the title's main thread lists the install disc's two packages (`sub_82387658`) and its last `FindFirstFile` there, for a language folder the packages do not have (`dlc2:\english\`), fails. Nothing on that thread sets it again until the saved stats are opened at the System Link menu (`CreateFile` succeeds and sets 0), and a new player has none, so the join's `XSessionCreate` (from `sub_822FBE20`, for `connect`) "failed" though the runtime had made the session; the title never asked for the host's address (`XNetXnAddrToInAddr`), put its two lobbies back and showed the notice. The second launch has the stats file, which is why it joined; the PC copies that joined at a first launch had no packages beside them and their logs no package scan (a PC copy given the two packages with `MW2_DLC_DIR` makes the same scan; its join was not run). `XMsgStartIORequest` without an overlapped block now leaves the request's result as the thread's last error (`runtime/kernel/last_error.h`), which the title's sixteen wrappers of it read (`XSessionCreate`, `Delete`, `Modify`, `Start`, `End`, `JoinRemote`, `LeaveRemote`, `XUserSetContext`, `XUserSetProperty`...; World at War's wrappers read it the same way, not run there); with a block, the answer goes into the block as before. AYN Thor, the PC's Windows build hosting a System Link match with six bots: 6 of 6 fresh-install first launches joined (the team screen 6.6 to 12.1 s after A) and 2 of 2 second launches; android head `f717b8d7` beside them, 0 of 2. Each first launch leaves the same three files as before (`profiles.txt` 71 bytes, `copy0.lock`, `mpdata_<profile>` 37,893 bytes, which differs between any two installs in the same 10 bytes). `MW2_TRACE_LAST_ERROR=1` (`docs/switches.md`) logs where a thread's last error comes from and what each such request finds; `kernel_xam_test` fails without the fix.

- **Held cells of the titles that were not surveyed, and World at War's multiplayer workers asleep in play (measured on an AYN Thor; not turned on).** Held 60 s with the screen off on the head's builds, every cell below 1% of a core with no thread over 3%, the wake in 0.6 to 1.4 s with 115 or more frames a second from 2 s and the sound started: Ghosts (main menu 0.5%, Ghost Stories' cutscene on the hill 0.5%; its multiplayer match of bots 0.5% and the menu after leaving it 0.5%), Call of Duty 4's multiplayer (match 0.6%, menu after leaving it 0.6%), Modern Warfare 2's (0.7%, 0.6%) and Black Ops' (head 0.5%, 0.5%; with the hold 0.5%, 0.5%: the multiplayer's job workers did not go round in those cells, the class above is the menu's and some levels'). World at War's multiplayer workers (`Worker0`, `Worker1`) go round at 74% of a core each in a match of bots; with `MW2_JOB_IDLE_WAIT_US=100` (the switch `runtime/waw_job_wait.cpp` has had in both executables since the hold; the multiplayer's default `T_JOB_IDLE_WAIT_US` stays 0, so it is off) a match of bots alone on the phone, 180 s a run, run as head, 100, 100, head: average 118.8, 119.1, 119.0 and 118.8 frames a second, the slowest hundredth of frames 72.9, 93.5, 89.6 and 85.1, 0.13, 0.04, 0.09 and 0.01% of frames over 16.7 ms and none over 33 ms with the wait; the two workers 74 and 74, 17 and 17, 17 and 18, 75 and 74%, the whole process 399.5, 318.9, 322.3 and 404.6% of a core; input power 10.02, 9.94, 10.18 and 9.57 W (no difference: the freed core went to the main thread and the back end, which ran at 91 and 85% against 81 and 64); battery 30.0 C throughout. The wait costs no frames in that match, so 50 and 200 us were not run. Recommended, not done: make 100 us the multiplayer's default on Android as it is the campaign's (remove `&& !defined(WAW_TITLE_MP)` from the `T_JOB_IDLE_WAIT_US` guard in `runtime/title.h`), after a match with other players in it and one battery-discharge run, which this did not cover. Not run: Modern Warfare 3's multiplayer cell (its menu presses by the clock fell on XBOX LIVE on the Thor) and Black Ops III, whose first start asks for title update 5 and Compatibility Packs 1 and 2 (`docs/BO3-BRINGUP.md`).

- **A held Black Ops now costs 0.6% of a core (it was 199% at its main menu and 100% in a level), measured on an AYN Thor: its two job workers went round batches no held thread could finish, and nothing in that loop is a place the pause gate holds.** The `JQ Worker` threads (guest threads 5 and 6, routine `sub_82545888`, `T_JQ_Run` with `once` 0) pop a batch with `T_JQ_PopBatch` (`sub_825450A8`), run its module's function, put back one that answers not done and pop again, with no wait, sleep or yield between two pops. The new `MW2_TRACE_JQ_HELD=1` (diagnostics; `docs/switches.md`) showed it in the held minute of the main menu: each worker popped 566,000 to 666,000 times a second (126 lines, 65.9 to 127.9 s), every pop took a batch, always one of two the render thread queues (`r_draw_lightmap`, function `825BBFD0`, and `r_draw_decal`, `825BC040`; their functions answer not done while the held back end draws nothing), and the whole process made 0 yields, 0 `Sleep(0)`s and 0 waits for no time in each of those seconds. So the gate's other places (a wait that returns, a sleep, a yield, `VdSwap`) were never reached, and the sleeping wait a K56 has (`MW2_JQ_WAIT_US`, 200 us once a lap) is not one of them either. The pop hook (`runtime/jq_wait.cpp`) now calls `kernel::HoldWhileAway()` as its first line for a worker's own loop: a held game stops its workers between two pops, where the title holds none of its locks; in front, and kept for the others (a match with players in it), it returns at once; a thread that helps with batches while it waits (`once` 1) is left as it was. Call of Duty 4 was clean because it has no such loop (`runtime/title.h` has no `T_JQ_*` for it; its `Worker0` waits on events, which the wait imports hold): what it shares with Black Ops is the Sleep(0) and yield tuning, not the job queue. Six ctest tests, `jq_wait_hold_{sp,mp}_{off,sleeping,traced}` (the real hook against a fake guest and a thread that pops a batch for ever, held and back and kept, for pops that take a batch and pops that find nothing), fail without the change at `a held game holds its worker` and pass with it; WSL ctest: root 39 of 39, `tests/` 69 of 69. On the Thor, held 60 s with the screen off, threads by name from `top -H`: the main menu 199.4% (JQ Worker 1 100, JQ Worker 2 100) before and 0.6% after (no thread over 3%); the campaign level (Operation 40) 99.6% and 100.1% in two runs of the old build and 0.5% in a third (whether a worker goes round depends on where in a frame the pause finds the game), and 0.5, 0.5 and 0.6% in three holds of one run with the change. The wake is as before: the first frame 3.5 s after the key (Android's resume; the old build took 3.4 s), 115 or more frames a second from 4 s, the sound started, the picture alive. Black Ops in play for 180 s, old, new, new, old: 116.8, 117.4, 118.2 and 115.8 frames a second on average, the slowest hundredth of frames 43.3, 44.9, 57.1 and 47.3, 0.79, 0.65, 0.39 and 0.89% of frames over 16.7 ms: unchanged within the spread between two runs of one build. A kept match running its workers is covered by the test only; no second player was in a Black Ops match on a phone.

- **Gyroscope: a switch of its own for left and right, for a console whose gyroscope turns the view the wrong way sideways (aw-recomp#27 and the first hand test of the gyroscope: a Retroid Pocket Flip 2, 5 December 2026, a turn of the console to the right turned the view left and up and down was right; a Poco phone in the issue had left and right right).** **Gyroscope: invert looking left and right** (Settings → Controls under the gyroscope's sliders, and Menu → Touch look and gyroscope in a game; off to begin with; its two strings are in the 13 translations too) turns only the gyroscope's sideways round, on top of Invert looking left and right, which turns a finger and the gyroscope together: a finger never reads it and up and down is untouched (`LookInvert.forGyroscope`, `forGyroscopeIn`, `Prefs.invertGyroHorizontal`; `LookInvertTest`, `LookDirectionTest`). `GyroLook` is not changed, because it already takes sideways as the turn about the world's vertical in the world's frame (the z of `now * inverse(before)`), with no axis of the phone and not the display's rotation in it: `LookDirectionTest` now holds a turn of the hand to the right to a view turning right with the phone flat on either side, upright either way up, on its side either way up, the screen leaned back 30, 45 and 60 degrees, the sensor mounted upside down about X or about Y (Z down), turned half or a quarter of a turn in the case, or in a clamshell's base with the lid at 30 to 60 degrees, in all four display rotations (a model that took sideways about the screen's up axis, or about its normal, instead of about the vertical was right in only 27 and 9 of 200 such cases), and a base or a leaned screen changes up and down in neither landscape. None of those looks left, so none is the Flip. The Flip's sensors at rest (one unit lying on a desk, `tools/sensor_probe.c` run from the shell, nothing installed): the accelerometer reads Z up, the gravity each of the three rotation vectors implies is within 0.5 degrees of it (the reading of a quaternion that would be wrong is 9 to 12 degrees off, a world with Z down 180), and the game rotation vector's yaw follows the gyroscope's own reading about the accelerometer's up in sign and size (1.07 and 1.06 degrees a second over 20 s), so the sensor engine's fusion is as Android defines it; what is left is a gyroscope that turns about other axes than the accelerometer feels gravity along, which a console lying still cannot show and only a hand can (an inference; `docs/android.md`, "The gyroscope", has how to measure it). Not yet felt with the switch on: whether it puts the Flip right is for a hand to say. Also read at rest and not changed: the Flip's gyroscope reads 1.1 degrees a second about the vertical with the console still, a little over the degree a second `GyroLook` takes for a phone lying still, so on a table the view would creep left by about a degree a second (derived from those numbers, not seen in the game).

- **A game that is held with the screen off now costs under 1% of a core in World at War's multiplayer (it was 199%) and in Modern Warfare 2 (it was 9.5%), measured on an AYN Thor; two causes, neither reached by the pause gate.** (1) World at War's multiplayer had its two job workers at 99% of a core each, 199% in all, in a match of bots and in the menu after leaving it, with no wake lock: the worker thread (`sub_82413120`) goes round the lap `sub_82412E58` for ever, as the campaign's does (`sub_8242CEA0`, `sub_8242CBD8`), clearing an event and taking what the 27 queues hold, and never waits, sleeps or yields, and the multiplayer's table (`runtime/title.h`) had no entry for the hook the campaign's lap has (`runtime/waw_job_wait.cpp`; the multiplayer's lap, `T_Job_Add` and queues are the campaign's functions found by their instructions). The hook is now in both executables and its first line holds the worker while the game is held (`kernel::HoldWhileAway`); the multiplayer's idle wait stays off, so in play its workers go round as they did, at 73 to 87% of a core each (measured: 83.8 and 83.8 in a match of bots, 87.2 each in its menu, 73.2 each with the PC's copy in the match). (2) Threads that wait on a waitable timer of 10 ms (due -100000, period 10: Modern Warfare 2's `guest thread 4`, `sub_82378378`, 9% of a core held in its first-run screens and in a level; World at War's multiplayer `guest thread 10` and `11`, `sub_823A3498`, 9.2 and 2.2% once the workers were held) are signalled by the runtime's timer thread before any time runs out, and the gate held a thread only where a wait ran out of time (`kernel::Wait`): the four wait imports now hold their thread after every wait that ends while the game is held (`GuestWait`, `runtime/kernel/sync_objects.cpp`); the runtime's own waits (critical sections, a thread's start gate) are not held. A game kept for the others (`MW2_AWAY_KEEP`) is not held at all and goes on as before. Held 60 s with the screen off on the fixed build: World at War's multiplayer match of bots 0.6% and the menu after leaving it 0.7% (0.74 and 0.78 W at the USB input, GPU 0, no wake lock), Modern Warfare 2's first-run notice screen 0.5% and its campaign level 0.5% (0.68 and 0.76 W); with the workers alone held (the first fix) World at War's multiplayer was still at 11.6 and 11.7%. Back: the first frame 0.6 to 2.2 s after the wake key, 119 frames a second from 1 to 3 s, the sound started again, the picture live. A kept match with the PC's copy joined (the Thor hosts World at War's multiplayer, `MW2_AWAY_KEEP=120` in the game folder's `.env`): the game was kept 120.0 s at 303% of a core (the workers at 97.7 and 97.6%, the match's wake lock `mw2:match-kept`), the match's clock on the PC's screen ran 9:08 to 6:38 in the 148 s between its two pictures, the PC's scoreboard listed the Thor, and the leave at 120 s dropped the PC with "Host has left the game"; held after the leave the game was at 0.6% of a core (0.76 W). `waw_job_wait_{sp,mp}_{off,idle}` and `kernel_wait_hold_test` in the root ctest run the real hook and the real wait imports against a fake guest through front, held, back and kept, and **fail against `f717b8d7`** (the workers never stop, or the multiplayer's table does not build; the imports: `a held game holds the thread`). Not measured: a sleeping wait for the multiplayer's workers in play (`docs/WAW-BRINGUP.md`).

- **When the graphics driver loses the graphics chip and the game closes, the launcher now says so, and no longer calls that driver plain good (a Redmi 12, Mali-G52 MC2, on soulexit's PanVK 1.0.004: it passed the driver test, drew the menu, and at the first 3D picture the game closed and the launcher came back with nothing said).** The first screen back now says the game closed because the graphics driver lost the graphics chip and names the driver; for a driver that is not the phone's own it adds that another driver, or the phone's own, may behave differently. It has Share log on it. The driver's record reads `good; lost the graphics chip in a game on this phone once` (twice, 3 times...) in the log, the report and the driver screen; the driver is still allowed to start and is not switched away by the app, because a lost device can be a one-off. The log's line for the lost device no longer sends a phone to `journalctl -k | grep amdgpu` (a Linux desktop's hint). The game folder's `.env` also passes `PANVK_*`, `PAN_*` and `BIFROST_*` to a PanVK driver, and when the driver wrote `panvk_errors.txt` into the app's folder, Share log carries its last 32 KB. Tested by unit tests and by a host test of the variables; not yet seen on a phone.
  Seen on a phone since (a K56, Mali-G57 r41p0, Android 14, 6 December 2026, Call of Duty 4, this branch merged with android `bab28623`): a `device-lost.txt` made by hand in the format the runtime writes gave the message once in the Graphics driver dialog (not at the next two opens, a cold start and a return from Home) and the driver screen's line with its count (once, ×2, ×3), in English, German and Arabic. The runtime wrote the marker itself, with the game's process number, the device and the driver, before the process ended: `MW2_DEBUG_LOSE_DEVICE=<seconds>` in the game folder's `.env` loses the device on purpose (`docs/switches.md`, `lose-device` in ctest: every Vulkan result is `VK_ERROR_DEVICE_LOST` from that second on, so the run takes its real way out), done twice on the catalog's PanVK (JimVulkan's r10, not soulexit's), the second run started from Play, which still let that driver start; the message named the driver each time, the driver screen counted two for it, and a `panvk_errors.txt` of 44 KB in the app's external folder (made by hand: that build wrote none) came into the shared log as its last 32 KB. That PanVK build did not lose the device by itself on the K56 (it drew one colour for 60 s). `PANVK_*`, `PAN_*` and `BIFROST_*` keys of the `.env` were in the process the driver was opened in (the log's `driver: the environment Turnip is opened in holds ...` line). A normal run on the phone's own driver wrote no marker and showed no message, at 30.8 and 30.9 frames a second against android's 31.0 and 30.8 (Call of Duty 4's Bog, 49 s of the level held in view, two runs each). Not run: a driver that loses the device by itself, any phone but the K56 (the Redmi 12's Mali-G52 and soulexit's PanVK above all), the translations read by a native speaker.
  The K56 showed two wording faults, now fixed: the message pointed to "Settings › Graphics driver", which is not a place in the launcher (the entry is "Help and settings › Graphics driver"; every language now names that path from its own labels for the two, and a unit test fails where a language's message names anything else), and the message for a driver that is not the phone's own put the driver's name and the advice below the fold of a landscape dialog. It now begins with which driver lost the graphics chip and what to do (pick another driver, or the phone's own), and the reason and details follow.

- **`MW2_AWAY_KEEP` in the game folder's `.env` now reaches the run on a phone (it was dropped, and the log said 600 s).** The Android app's run reads `<files>/game/.env` with `settings::LoadDiagnosticSwitches`, which takes a name only when `settings::IsDiagnosticSwitch` lists it (`MW2_TRACE_`, `MW2_PIXEL_`, `MW2_DEBUG_`, `MW2_DUMP_`, `MW2_TIME_`, `MW2_COUNT_` and some sixty exact names; the driver's `FD_`, `TU_`, `IR3_`, `MESA_` have their own loader), and `MW2_AWAY_KEEP`, which `docs/switches.md` told a player to put there, was on neither list; a debug app's `options.txt` takes every `MW2_` name, so the key worked there, and the first device run that tried the `.env` (the phone as a client, `MW2_AWAY_KEEP=120`, the line written into the app's `files/` folder, which is not the game folder `files/game` either) saw 600 s. `IsDiagnosticSwitch` now names it (the app has no setting of that name, so the file overrides nothing the player chose); `tests/driver_variables_test.cpp` has it in its `.env` fixture and checks that it is taken, is on the list, is named in the log line in file order and reads back as 120 through `env::Number` (what `away::Configure` calls), all four failing against the old `settings.cpp`; `docs/switches.md` names the game folder's `.env` and the two log lines that show the key was taken (`settings: the game folder's .env gave the run MW2_AWAY_KEEP=120`, `away: the others are kept 120 s after the screen is lost, not 600 (MW2_AWAY_KEEP)`).

- **The screen-off pause run on the AYN Thor a third time: World at War as the second title, the phone as a client, a menu with the PC searching, and first joins (the branch with the `.env` fix `2222d342`; the PC's Windows builds are the other players; `MW2_AWAY_KEEP=120` from the game folder's `.env`).** `.env`: the build before the fix drops the line (no `settings:` line, no `away:` line, 600 s), the fixed build takes it from `files/game/.env` (`settings: the game folder's .env gave the run MW2_AWAY_KEEP=120`, `away: the others are kept 120 s ...`) and not from `files/.env`, where the first client run had put it. World at War, the Thor hosting with six bots and the PC's copy joined: kept with the lock for 120 s (`:game` 300% of one of eight cores, graphics chip 0.0%, 2.7-4.6 W), then the game's own `disconnect` (`away: the time the others are kept is over`, `cbuf(0): disconnect`, `online: no longer hosting`, 120.0 s after the screen was lost), the PC's copy showed "Notice: Host has left the game", the lock was gone in the next window; **held afterwards at 200% of a core with two worker threads at 98% (2.3-2.45 W, graphics chip 0.0%), against 2% and 0.65 W for Advanced Warfare held** (measured on the branch only; the hold is the 1 December gate's, so head most likely does the same [inference]); back, System Link's menu with 114 frames a second in the first 10 s and the audio stream started. Advanced Warfare as a client of the PC's match: kept 30-38% and 1.2-1.5 W, `disconnect` 120.0 s after the screen was lost, the PC host's scoreboard stopped listing the Thor and its match went on, held at 2.2% and 0.64 W after, back with a usable menu and 114 then 119 frames a second. S1: at Advanced Warfare's System Link menu with the PC hosting and refreshing its list 44 times the game was held (1.7-2.0%, 0.62-0.90 W, no wake lock, no `disconnect`; whether the searches reached the phone is not shown by its log), and Advanced Warfare's lobby sessions exist from the first multiplayer menu, not from System Link's. **The first join of a fresh install failed 6 of 6 times, on the branch (3) and on `android` head (3)** ("Unable to join game session" after the team screen never came in 120 s; the second launch of the same install joined in 6.7 s): not this branch's doing, cause not found. Not run: head's host or client runs, World at War on head, a Live or relay match, any title but these two. Report `D:\recomp\ThorQueue17\report.md`.

- **Review fixes to the screen-off pause (`D:\recomp\ScreenOffReview\review.md`): a recreated activity tells the runtime what it sees, a menu that hears strangers is held, a leave the title did not run is taken back, and the stall watcher does not read the return from a kept spell as a hang.** B1 (blocker): `GameActivity` began every instance believing it had told the runtime `paused=false`, so the instance the system makes when the language, the font size, bold text or (Android 12 and later) the wallpaper changes while the game is away found the gate its predecessor's `onPause` had closed, worked out `paused=false`, took that for nothing to say and never opened it: a frozen or black picture and no sound for good, and a hosted match still leaving at the bound; a new instance now has told nothing (`AwayTold` in `Visibility.kt`: null, never `false`) and tells on its first sync (`AwayToldTest`: a fresh instance tells whatever it works out, the recreated-over-a-spell case among them). S1: any datagram heard kept the game, so a menu that took a stranger's System Link search was kept for up to 630 s under the wake lock and then sent `disconnect`; the policy has a session input now (`away::NoteSessions`, from `UpdateHosting` in `xam.cpp`: any session in `g_sessions`, made or joined) and a copy with none is `Mode::Alone` and held whatever it hears (`AMenuThatHearsStrangersIsHeldNotKept` drives `Resolve`; the old test row of an input `Resolve` could not build is now one it does). Advanced Warfare makes two lobby sessions as System Link's menu opens, so from there on a stranger's search still keeps the copy like a match (docs/multiplayer.md says so). S2: the bound's `disconnect` waited in the console's queue for the title's next input poll, which a title in a level load or a movie does not make, and ran after the player was back; `console::Cancel` takes back the `RunNow` commands not yet taken and `away::Enter` calls it when the spell ends (`console_cancel_test`, `AReturnTakesBackALeaveTheTitleHasNotRun`). N1: `stutters::Away(false)` clears "in play" and the next world frame sets it (a kept game comes back to a lobby that draws no world frame, and the watcher dumped every thread a second after the return); no test, diagnostics only. Not done: N4 (the End match button's channel and wording: it needs a second channel and thirteen drafted translations), N2, N3, N5-N8. Tested in WSL: the root tests-only configuration 29 of 29, `tests/` 68 of 68, the Kotlin unit suite of the Advanced Warfare flavour green; the S1 and S2 tests fail against the old lines (assertions at `AMenuThatHearsStrangersIsHeldNotKept` and `AReturnTakesBackALeaveTheTitleHasNotRun`). Device rows follow with the Thor's runs.

- **The review's fixes and the phone as a client, run on an AYN Thor (Advanced Warfare, the branch with the review's fixes `5e5e76bb`, network LAN; the PC's Windows build hosts a System Link match with six bots in a window and a second PC copy finds and joins it from Join Game's list).** Measured: the activity recreated by `font_scale 0.85` to `1.15` (a change that is not in the manifest's `configChanges`) in play, held with the screen off, and after Home: the frames were back at 117 to 119 a second in the first 13 s each time and the sound said `started` after each return (the build with the fixes only: head and the branch before the fixes were not run, so the freeze itself was not seen on the phone; the Thor's launcher put "Quickstep keeps stopping" over the game after the change made with the screen off). The phone as a client, joined from System Link's Join Game list (the title's own `connect` line; a lobby session's line typed into the console is refused as an Xbox LIVE session), the screen off for 305 s at the default bound: kept, `:game` 33.6% of one of eight cores, the graphics chip 0.0%, 1.25 W of input power against 9.35 W in play, `mw2:match-kept` held in every 30 s window; the PC host's scoreboard listed the Thor 275 s in, and on the wake the game was in the match with 113.8 frames a second in the first 10 s and 119.1 at 30 to 40 s. The first join of a fresh install failed with "Unable to join game session" and the same steps joined the second time (cause not found). **Not run: the client's bound (`MW2_AWAY_KEEP=120` in the game folder's `.env` did not take effect in the debug app, which logged 600 s; `options.txt` carries it), head's client run, the second title's `disconnect`, the first menu's S1 row on a phone, B1 on head and before the fixes.** Report: `D:\recomp\ThorQueue16\report.md`.

- **The root `ctest` (the tests-only configuration) links again: `kernel_threads_test`, `kernel_objects_test`, `kernel_files_test` (and its Advanced Warfare, multiplayer and Ghosts variants), `kernel_dpc_test`, `kernel_xam_test` and `kernel_sync_test` stopped at the link with `undefined reference to waits::PollYield()` and `waits::YieldSleepUs()` since the c3-safe merge (`android` bab28623).** `runtime/kernel/objects.cpp` asks `runtime/busy_waits.cpp` what a wait does on this device, and the root `CMakeLists.txt` linked `objects.cpp` into those eight tests without it (the `tests/` project never links `objects.cpp`, so its tests stayed green and the break was only in the root configuration). Seen in WSL on `android` bab28623 itself and on `screen-off-pause` merged with it; with `busy_waits.cpp` listed beside `objects.cpp` (one `MW2_OBJECTS_SOURCES` in the root `CMakeLists.txt`) the root configuration passes 28 of 28 and `tests/` 68 of 68 on the merged tree. Tests only: no runtime code changed.

- **A game left with its screen off no longer goes on for hours: with nobody else in it it is held, and a hosted or joined match with other players in it is kept going for ten minutes at most, drawing nothing, and then left (found on a Retroid Pocket Flip 2: the owner's own Advanced Warfare, with a hosted System Link match, ran 15.5 hours behind a screen that was off at 218% of a core and the graphics chip 79% busy, 47 C on the charger, its log "49074 s of play at 58.6 frames a second"; this change is tested on the PC and has not been run on a phone).** The pause gate of 1 December (`runtime/away.h`) holds a game that is not in front, and no state of today's head can run a match of bots for hours: the build that phone had most likely predates the gate (the `nativeSetPaused` of v0.1.14, published before the merge, only set a flag and muted the mixer, so the title went on at its own pace with nothing shown, and v0.1.15 is the first release with the gate; the phone was not asked for its version). What the head still had wrong, read in the code: the pause followed `onPause` alone, so a screen that turned off or dozed behind an activity that was never told (a handheld's own screen-off, an always-on display) paused nothing; a game that took another copy's datagram in the last five seconds, a player's or a stranger's System Link search alike, was never held, never bounded and still drew its frames, ten a second, with no wake lock to keep its match going when the phone slept; and nothing told the player. The game is now shown only while the activity is resumed, the display is on and the phone is interactive (`Visibility.kt`: the lifecycle, the display's state, `ACTION_SCREEN_OFF` and `ACTION_SCREEN_ON`). When it is not shown: with nobody else in it (single player, a menu, a match of bots, a host whose players went quiet) it is held, as before; with others in it it goes on for `MW2_AWAY_KEEP` seconds (600) from when the screen was lost, at ten frames a second with nothing drawn (the renderer lets each frame through its stream with its fences and occlusion counts answered and its draws, resolves and swap left out, a frame at a time), under a processor wake lock that ends by itself 30 s after that time, and then leaves the match once (`disconnect` through the title's console) and is held; a client goes the same way and its host sees an ordinary leave; the controls' editor pauses with no end; the on-device game build is not touched. The notification says which (held, kept with the minutes left, ended) and has an End match button, in 13 languages, the translations drafted and not reviewed. The rule is one function, `runtime/away_policy.h` ([android.md](docs/android.md#staying-alive-in-the-background-gameservicekt), [multiplayer.md](docs/multiplayer.md#a-phone-that-goes-to-the-background)). Tested: `away-policy` in ctest (the whole table with both ends of each time, the gate holding a thread exactly when the table says hold, the leave once a spell, End match bringing the end nearer and never further) and `gpu_command_processor_test` (frames undrawn whole, fences and counts still answered, drawing again from the next frame), 28 of 28 (root tests-only configuration) and 61 of 61 (`tests/`); the Kotlin unit suite of the Advanced Warfare flavour (`testAwTu0DebugUnitTest`) 529 tests, 1 skipped, 0 failed, with `VisibilityTest` (6) and `AwayNoticeTest` (10); the changed runtime files compiled for arm64 with the NDK, not linked or run. **Not run: any phone** (none was free), so not the screen-off and background figures of the device plan, not that `disconnect` ends a match in Advanced Warfare or any other title, not that frames skipped whole leave no title waiting on a graphics fence, not the wake lock and the notification, not a second player's view of the end, and not a host's Wi-Fi with the screen off (no Wi-Fi lock is taken).

- **The screen-off pause above, run on an AYN Thor for the first time (Advanced Warfare, a hosted System Link match with six bots, network LAN, the PC's Windows build as the second player; "run on a phone" below now holds for these rows).** Measured: with nobody else in the game, the screen off for 300 s and Home for 300 s hold it as head does (`:game` 2.0% and 1.4% of one of eight cores, the graphics chip 0.0%, 0.73 W of input power against 7.3 W in play, no wake lock) and the notification says "Paused while you are away. Open the game to carry on."; with the PC joined, head kept the match at ten drawn frames a second (`:game` 69%, 2.40 W, no lock, no end), the branch kept it undrawn (51%, 1.46 W, `mw2:match-kept` held, "Your match goes on for the other players while you are away. It ends in 1 min." with the End match button), and at `MW2_AWAY_KEEP=120` the game queued `disconnect` 120.0 s after the screen was lost: the PC's log said "Host has left the game" (`Com_Error(2)`) and it went back to its lobby, the notification said "The match was ended: it can only be kept for so long while you are away. Open the game to carry on.", and the game was at 114 frames a second in the first 10 s after the wake. The PC's pings to the Thor in that spell: 39 ms on average (165 at most) against 13 ms in front, none lost, with a processor lock and no Wi-Fi lock. **Not run on a phone in that first run: the End match button's tap, a client away, a stranger's System Link search heard at a menu, a menu and single player away, the on-device build with the screen off, the controls' editor, a second title, the translations' fit; the bullets below give what a second run on the same Thor found for the ones it ran.**

- **A game that comes back from a spell away (screen off, or another app in front) no longer runs at 30 frames a second for a minute or more, and the end-of-run performance line no longer counts the time away as play (AYN Thor, Advanced Warfare, a hosted System Link match with bots, 120 Hz: after 300 s with the screen off the match ran at 29.7 frames a second, the governor raised it to 60 only 89 s later, and after 300 s in the background it was at 30 again, the run's line saying "849 s of play at 21.0 frames a second"; with the change the first 10 s after a 94 s hold ran at 116 frames a second and 119 after 30 s, the line saying "120 s of play at 118.9 frames a second").** The adaptive governor took the interval between the last frame before the pause gate closed and the first after it opened for one interval of play, so its window held one frame in minutes (0.5 frames a second) and it stepped the rate down on the first frame back ("held to 30 frames a second, not 120: 10 s at 1 frames a second under 120"). The gate counts its closings (`PauseGate::Closes`, `away::Spells`) and `adaptive::IntervalIsPlay` leaves out of the window an interval that held one, and the frames of a game kept away for other players; the window that held the spell has no play in it and is not fed (tests `adaptive` and `pause-gate`). Found on head (68e0905f) and on the branch as pushed, so it is not the screen-off change's: every Home of a phone since the gate shipped did the same.

- **The governor's correction above did not hold where the last swap before a spell away was finished after the gate had closed (AYN Thor, Advanced Warfare's campaign, Seoul, the merged branch 1627a9df: after 64 s with the screen off the game ran at 28.7 frames a second in the first 10 s and 29.8 at 30 to 40 s, and 19 ms after the wake the log said "held to 30 frames a second, not 120: 10 s at 2 frames a second under 120"; again after Home then screen off, 29.7 and 29.8; after Home alone 59.9 and 119.1; head, after each of its three spells, 28.8 to 29.7).** The ring consumer was held 218 ms by the caches `onPause` writes, so the swap in flight when the gate closed was finished after it: `adaptive::Frame` took its clock and its closing count with the gate already closed, and the first frame back, 64 s later, found the count unchanged and the gate open, so the interval counted as play (the window's "1.9 frames a second" was 120 intervals over 65 s). `adaptive::IntervalIsPlay` now takes the gate's state at the interval's first frame too (`awayThen`), and a frame taken while the game is away starts no interval of play (test `adaptive`, the case of the last frame taken away). Measured on the Thor after the change, the same script: after 64 s with the screen off 114.1 frames a second in the first 10 s and 119.1 at 30 to 40 s, after Home (42 s) 116.2 and 119.1, after Home then screen off (75 s) 116.9 and 119.1, no `adaptive:` line at any return, and the run's line "301 s of play at 118.8 frames a second".

- **End match no longer leaves the processor held for the rest of the bound (AYN Thor, Advanced Warfare, a hosted System Link match with the PC's build joined, `MW2_AWAY_KEEP=1200`: `mw2:match-kept` was still held in every 5 s window up to 40 s after the End match button was tapped, the game held at 1.4% of a core).** The plan for the ended state left the wake lock to its own time out, the time the others were to be kept and 30 s (up to 10.5 minutes by default); it now cuts a held lock to 10 s (`AwayNotice.Lock.SHORTEN`, `AwayKeep.shorten`; the leave is five seconds of the game's frames) and takes none (`AwayNoticeTest`). Measured after, the same run with `MW2_AWAY_KEEP=600`: the lock was held in the 5 s window of the tap and gone in the next, `:game` 28% in the window of the tap and 1.4% after, the PC's log "Host has left the game". Where the button is: not in the notification's collapsed card but in its expanded one; the card sits in the shade's Silent section (the channel's importance is low) and its chevron opens it, and the button reads END MATCH (Android upper-cases an action's label; its description is "End match").

- **The screen-off pause, second run on the same AYN Thor (Advanced Warfare; `android` 4e862618 merged in; head against the branch; the figures are the charger's input power and the game process's share of one of eight cores).** A menu and the campaign with the screen off are held on both (`:game` 1.9-2.1%, graphics chip 0.0%, 0.69-0.76 W against 4.2 W and 8.4 W in front; the branch's notification says "Paused while you are away. Open the game to carry on.", head's says "Running."); in the campaign Home, then the screen off: `:game` 1.8% in the first 5 s window and 1.2-1.7% after, graphics chip 0.0%, 0.75 W dark, the picture, the audio and the frame rate back with no stall line; the controls' editor pauses the game under the player's eyes (1.2% for 40 s against 286%, "paused by the app") and Back resumes it (119.0 frames a second in the first 10 s); the on-device build of the game (campaign and multiplayer, 6 min 24 s) went on through Home and the screen off with `mw2:game-build` held to its end and "The game is built. Tap to play." posted with the screen off; a hosted match with the PC joined, kept dark for the whole 600 s: `:game` 53.8%, graphics chip 0.0%, 1.40 W (about 61 mAh at the cell's voltage for the ten minutes, the charger carrying it), `mw2:match-kept` held, and at 600.04 s the game left the match and was held (0.6 W, the lock gone), 114 frames a second in the first 10 s after the wake. **Not run on a phone: a client away (the phone did not join the PC's match in two runs: the PC's windowless menu script never created a System Link game, its two session lines are its lobby's, and the title refuses a join to them as asking for Xbox LIVE), a stranger's System Link search heard at a menu, a second title, head's whole 10 minutes, the translations' fit.**

- **The scene drawn smaller no longer moves the sun's shadows, seen now on an Adreno 740 (AYN Thor, World at War, multiplayer Dome, `MW2_SHADOWS=1`, `MW2_SCENE_SHARE=58,60`, `timescale 0.001`, the game's frames dumped, one run each).** The mean luma of the 58% scene over the whole scene's was 1.0232 on 68e0905f (a long cast shadow on the ground in the whole scene is absent from the 58% one) and 1.0003 on 4e862618, the shadow in the same place at both sizes (35 and 33 stretches of 60 world frames, standard errors 0.0001 and 0.0000).

- **A scene drawn smaller no longer moves the sun's shadows: a sunlit view came out lighter or darker than the same view at full size (World at War's multiplayer on Dome 0.944 of the whole scene's mean luma at 58% and 1.069 at 76%, two spawns; Modern Warfare 2's S.S.D.D. 0.955 at 58%, Ghosts 1.055, Black Ops 0.965, World at War's Little Resistance 1.030; measured on Windows with the window shut and `MW2_NO_MSAA=1` as the app has it; it is what the note of 5 December, "frames of a Dome recording at 76% far brighter", saw; no phone was used).** It is not an exposure: with the sun's shadows off (`MW2_SHADOWS=0`) the same Dome at 76% came out 0.9992. The IW engines' sun shadow map is a surface of 1,024 rows in the scene's 1,040 EDRAM columns (the scene's pitch where the scene is the console's 1024x600, which is where Call of Duty 4, World at War, Modern Warfare 2 and 3 start on a chip that is neither an Adreno 6xx, 832x480, nor a small chip under a 960x540 frame, the K56's 768x432; Ghosts' and Advanced Warfare's logs list a surface of that pitch too), so the renderer drew it in the part of its surface the scene is drawn in, and its depth resolve, 1,024 rows (`resolve: depth -> 17E50000, 1024x1024 of a 1024x2048 surface`, `MW2_TRACE_FRAME`), was stretched out of the scene's rows: `SceneBlit` took any rectangle that reached the scene's 600 rows for the scene's edge and stopped at the part's last row, 455 at 76%, so 455 of the 778 rows drawn were stretched over 1,024; the shadows fell in other places, and the sun's patches on the ground came out larger or smaller by the view. A resolve rectangle that runs on past the scene's by more than the tile a resolve rounds up to (80 columns, 16 rows) is now taken from the share of its own rows, and one inside the scene or at its edge maps as before (`scene_share::PartSpan`, `runtime/scene_share.h`; `scene-share` in ctest holds the scene's own resolve, a tile past it, 1,024 and 2,048 rows and a rectangle inside). Measured after, one run each, the same views at 58%: Dome 0.998 (the mean difference of the blurred pictures 10.97 before, 2.93 after, two whole frames 0.45 apart), S.S.D.D. 0.996, Ghosts 1.009, Little Resistance 0.999, Call of Duty 4 1.005 and Modern Warfare 3 0.998 as before, Black Ops 0.986 (a moving scene, was 0.965), Advanced Warfare's Seoul 0.988 (a moving scene whose frames differ by more than the share does, was 1.017); the Dome at 92% 0.995 and at 76% 1.000, and at 35% 1.014, which the shadows do not explain (the picture's structure is right there, 2.97 against 0.05 for two whole frames). With `MW2_TIGHT_PASSES=1`, the Mali's way of clearing, the Dome at 76% differed from whole by 5.89 before and 1.37 after. Not run: a phone (it concerns a chip whose scene starts at the console's 1024x600, an AYN Thor's, not the K56, whose 768x432 scene has another pitch than the shadow map's), Black Ops III, the survey at 35%, the live pair (a whole run at 58% against a whole run).
  Seen on a phone since (a K56, Mali-G57, 6 December 2026, Black Ops' Nuketown in daylight with the Sun shadows setting on, one recorded stream replayed at 58% and whole, 60 pairs a build): 0.930 of the whole scene's mean luma before (a pair 0.56 to 1.14) and 1.0055 with the change (0.992 to 1.022), so the K56's scene has the fault as well; the sun's shadows are off by default on that phone, and a player meets it only with the setting on. Not run there: Call of Duty 4, Modern Warfare 3, the 35% step, an Adreno.

- **On a phone whose Mali has one or two shader cores (the K56's class), Black Ops and Call of Duty 4 no longer keep a processor core busy in every thread that waits: Black Ops' Team Deathmatch on Nuketown with six bots ran its game threads at 189% of a core instead of 424% and the phone's eight processor threads 68% busy instead of 96%, Call of Duty 4's Crash at 90% instead of 150% (a K56, Mali-G57, two runs each of android 68e0905f and of this branch, alternating; no frame rate was lost: Call of Duty 4 28.4 against 28.4 frames a second, Black Ops 13.2 against 11.6 with the two entries below in the figure; not run on any other phone, on a Mali of two shader cores or on an Adreno, where it is off).** The two titles' threads wait the way the console's six hardware threads allowed: by going round a loop that yields, calls `Sleep(0)`, polls an event that is not set or, in Black Ops' job workers, pops a batch they cannot do again and again. On a phone that loop holds a core the renderer's own threads then lack. A thread that yields again within 50 µs of its last yield now sleeps 100 µs (a `Sleep(0)` counts as a yield in these two titles: every one of the four executables' was read and none is in a sound, input or network routine, `runtime/title.h` lists them by address), a Black Ops job worker that has popped four batches in a row that it had just had, unchanged, sleeps 200 µs once a lap, and in Black Ops a wait for no time that finds nothing yields. What a thread waits for is seen at most 100 µs (200 for a job worker) and the system's lateness after the spin would have seen it, and a thread that did any work between two yields never sleeps. It is on only on Android on such a Mali (`MW2_YIELD_SLEEP_US`, `MW2_POLL_YIELD`, `MW2_SLEEP0_YIELD` and `MW2_JQ_WAIT_US` in the game folder's `.env` say otherwise, `docs/switches.md`); the hooks in the titles' job and shader routines are in every build and are the load of one flag where it is off. Forced on, on Windows (an RTX 5080, three runs of each of Black Ops' multiplayer on Nuketown with six bots): the five busy threads fell from 462 to 492% of a core to 106 to 113% at the title's own 60 frames a second (59.0 to 60.0 off); Call of Duty 4's multiplayer there did not change (539 to 583%): its threads poll without yielding, and its occlusion loop, which takes most of a core on the K56, made 2 to 30 yields in 170 s. On the K56 the branch with the four switches at 0 (one run a scene): 455% and 153% of a core, 12.7 and 28.2 frames a second. Not run: the heat of a long session beside head's (the peak of the 200-second runs is 86 to 88 °C in both builds).

- **A level's first visit on that class of phone compiles its pipelines while the level loads, not at the draw that first asks for each: the renderer's thread stood still for pipelines 0.07 s in Call of Duty 4's Crash against 4.3 s, 0.55 s in Modern Warfare 3's Dome against 11.9 s, 2.4 s in Black Ops' Nuketown against 8.5 s and 0.76 s in Operation 40 against 9.9 s; the 1% low went from 9.8 to 12.0, 7.2 to 9.4, 4.0 to 5.1 and 3.3 to 6.8 frames a second, and Modern Warfare 3's average from 22.0 to 24.2 (a K56, two runs each of android 68e0905f and of this branch, one valid branch run in Operation 40; the other two entries are in these figures; Call of Duty 4's average did not change, 28.4).** A pipeline is a pair of programs and the state they are drawn with, and the state is nowhere in what a title loads, so each pipeline was compiled when a draw first asked, a tenth to a third of a second each on this Mali, three to six hundred of them as a level began. The app now carries a list of a level's pipelines as runs built them (`known_<title>.inc`: 635 for Black Ops' campaign, 470 for its multiplayer, 224 and 197 for Call of Duty 4's, 478 for Modern Warfare 3's multiplayer; `tools/known_pipelines.py` writes them from the K56 runs' logs, the names of the programs (hashes of microcode) and the state, nothing of the game) and the warm-up's threads build a pipeline of it once the title's loader has handed over both of its programs. An entry is the key a draw looks its pipeline up by and is built by the routine the draw's miss uses, so a list can only be late or wasteful, never a wrong or missing pipeline; on the merged head's renderer 469 of Black Ops' 470 were built by the end of a Nuketown run (456 asked before a draw did), 197 of 197 of Call of Duty 4's, 476 of 478 and 633 of 635. **In Modern Warfare 3's multiplayer a program the list has no name for still goes to the shader workers, as it did before the title had a list** (`vk::known::ToWorkers`, held by `tests/known_pipelines_test.cpp` and its eight mutants): the list is Dome's, and another map loads thousands of programs it has no name for that nothing else would compile before the draw that waits for each; on Dome that is 4,590 programs and 38 s of the workers' time where head's workers did 5,205 in 7 s, and 7 of them were drawn with. It is on only where the device makes whole pipelines by dynamic rendering and is a Mali of one or two shader cores (`MW2_KNOWN_PIPELINES=0|1`, `MW2_WARMUP_SPRINT=0|1`). Forced on, on Windows (an RTX 5080, whose depth format is the lists'): 469 of 470 and 196 of 197 built, the pictures as without it. **It does not cost Black Ops' multiplayer frame rate**: the one run of the first gate that suggested it (15.1 frames a second with only the list off against 13.2 with it) was not repeated when the multiplayer was run against itself, three runs each way, alternating, one fresh install a run (a K56, Nuketown with six bots, this branch as defaulted against the same build with `MW2_KNOWN_PIPELINES=0`): the list gave the better figure in each of the three pairs, 14.7 frames a second against 14.1 (medians; the pairs 16.5 and 14.7, 14.7 and 14.1, 13.9 and 12.9), the 1% low 6.4 against 5.6, the slowest hundredth of the frames 126 ms against 150 ms, the graphics chip 66.7 ms a frame against 69.8, the renderer's thread standing still for pipelines 2.5 s against 7.5 s, and 1 pipeline built inside the judged window against 39; with the list off 6 to 60 pipelines were built in each quarter minute of the first minute of play and 11 to 272 draws a quarter minute were skipped for a pipeline still compiling, with it 0 to 13 (so the earlier run's frame rate was not the skipped draws, nor were the draws made; the pairs' spread is as wide as their difference, so a gain is not claimed). The list therefore stays on by default there, as in every title the app has one for (`vk::known::TitleDefault`, the rule `OnByDefault`, held by `tests/known_pipelines_test.cpp` and its seven mutants). Not run: another map of Modern Warfare 3's multiplayer (the case the paragraph above is for), Black Ops' campaign against itself, Call of Duty 4's campaign, an Adreno or another Mali, where it is off.

- **The software decoder of block-compressed textures (what a Mali, or an Adreno under Qualcomm's driver, is given in place of BC sampling) makes a row of whole blocks at a time, sixteen bytes at once (ARM64 NEON, x86-64 SSSE3), with the same bytes as a block at a time; no frame rate moved on the K56 (the branch with `MW2_BC_ROWS=0`: 13.0, 29.3 and 24.4 frames a second in the three scenes of bots, one run each, against 13.2, 28.4 and 24.2 with it), and no figure shows the decoding itself faster.** `tests/bc_decoder_test.cpp` decodes every image both ways and holds the two outputs to each other and to a reference, byte for byte (1,328 checks, none failed: x86-64 SSSE3 in WSL, ARM64 NEON under qemu, and the same test built for arm64 and run on the K56's own processor), and eight mutants of the rows each fail it; the decoder's log line says which path a run uses and `MW2_BC_ROWS=0` goes back. Frame for frame on the K56 (one command stream recorded per title and replayed, 180 swaps, two passes, every frame compared, android 68e0905f against this branch): Call of Duty 4's Crash 360 of 360 frames bit-identical; Black Ops' Nuketown 173 and 172 of 180 in the two passes, the rest differing in 6 to 74 pixels (0.006% of a frame at most) at swaps 149 to 158, the same frames at the same size at which two replays of head itself differ from each other (7 and 10 frames), and `MW2_BC_ROWS=0` removes none of them. Not run: an Adreno's processor.

- **At a frame limit of 90 on a 120 Hz screen with a 60 Hz mode (AYN Thor) the display no longer starts, now and then, flipping between 60 and 120 Hz every second and a half.** The surface voted for the limit itself (90), which SurfaceFlinger scores alike for the 60 and the 120 Hz mode and resolves to the slower one unless the app's window layer has drawn a moment before; on an AYN Thor 3 starts in 46 of Advanced Warfare at a limit of 90 stood at 60 Hz with the frame-rate override of the app at 60 (the run's average fell to 80 frames a second, the game paced by 60 half of the time, until the adaptive governor voted 120 at about 45 s). The surface now votes for the rate of the mode the app asks the system for (`frame_rate::ModeRate`, the rule of `DisplayRate.request`, from the new `MW2_DISPLAY_MODES`): 120 for 90, 60 for 45, the limit itself where it is a mode's rate.

- **A quick tap on a touch button or a pad's button is no longer lost on a phone that runs a title at 30 frames a second or less (Retroid Flip 2, Call of Duty 4: at a limit of 30, a tap of 0 to 6 ms was seen 1 to 4 times in 10 and one of 22 ms 7 in 10, and at 15, in the menu, a tap under 50 ms 1 to 3 times in 10; with the change every tap from 0 ms up was seen, 10 of 10 in every class, on A in the menu at 30 and 15 and on Fire in play at 30 and at 60).** The overlay sends the pad's state when a finger comes down and again when it goes up, and the title asks for the state once a frame (`XamInputGetState`); `android::input::Poll` handed over the state as it stood at that moment, so a press that began and ended between two reads was never seen. A finger's tap is 30 to 100 ms: safe at 60 frames a second (17 ms between reads) and not at 30 (33 ms), 20 (50 ms) or the 12 to 15 that the Mali phones are held to (67 to 83 ms), where the buttons "did not answer" for a quick tap. Now each source (the touch controls, and each physical pad) remembers which buttons and triggers came down since the title's last read (`runtime/tap_latch.h`): one that came down and went up again is handed over as pressed at that read and as released at the next; one that is down at a read is handed over as it is, and is released at the first read after the finger left, so nothing is held longer than before. The D-pad is buttons and goes the same way; a trigger counts when it crosses the title's own button dead zone (33 of 255) and is handed over at its strongest, for one read; the sticks are left as they are. Two taps between two reads are one press (the title is handed a state, not a count, and a gap between them would need a read to hold it). The title asking twice for one frame (within 2 ms) gets the same answer both times. Under the same lock the poll always took, so nothing new is on its path. The debug app's `TouchTrigger` log lines now include the buttons (what the finger sent, on the clock of the game's `buttons:` and `trigger:` lines with `MW2_TRACE_LOOK=1`). `tests/tap_latch_test.cpp` (the rule, on a clock the test sets) and `tests/android_input_test.cpp` (the real `runtime/android/input.cpp` driven on a host; 10 of its 49 checks fail on the code before) run under `ctest`. Not measured: a Mali phone at 12 frames a second, the gyroscope (it is not a button and is not touched), a physical pad's real events (the same code, driven in the test but not by a hand on the phone's own pad).**

- **A quick pull of a controller's trigger, or tap of its D-pad when that is a hat, is no longer lost when the pad sends it as an axis (Retroid Flip 2's own pad, World at War at a limit of 30: by the right trigger's axis a pull of 0 ms was seen 1 time in 10 and one of 6 ms 5 in 10, by the left trigger's 0 and 7 in 10, by the D-pad's hat 1 and 4 in 10; with the change 10 of 10 in every class, and 162 held and repeated presses of A and both triggers in 108 s were each seen once, none doubled or stuck).** The title reads the pad once a frame and the runtime keeps a press that came and went between two reads (`runtime/tap_latch.h`, the entry above), but only one it was told of. A pad's axes reach the app as Android's motion events, and Android hands over what a pad reported between two frames of the app as one event: the newest report is the event's own values and the older ones are its history. `GamepadInput.onMotion` read only the event's own values, so a trigger pulled and let go inside one frame was in the history and nowhere else: a trace of the app on the phone showed such a tap arrive as one event with the pull in its history and the trigger at rest in its own values, and nothing after that (the call to the runtime, the latch, the title's read) ever saw a press. Now every report of the event is read, oldest first (`MotionSamples.kt`), and what is a button on an axis, the two triggers and the hat, is passed on as it was: one call to the runtime for each report that changes one of them and one for the newest report whatever it changes, so a stick on the move or a held trigger is one call as before, and the sticks are the newest report's. A pad that sends its triggers as keys (`KEYCODE_BUTTON_L2`, `KEYCODE_BUTTON_R2`, `PadTriggers.kt`) was not affected: key events are not batched, and a key tap of any length was seen 10 of 10 on the same phone with and without the change. `MotionSamplesTest` (real batched events, built with Robolectric; 5 of its 10 tests fail with only the event's own values read) and `PadReplayTest` (13 tests) run with `gradlew :app:testWawTu0DebugUnitTest`. Not measured: a hand on the pad's own triggers or D-pad (the pad lists both keys and a hat for its D-pad and both an axis and a key for each trigger; which of them a thumb sends is not known).**

- **A Windows run keeps saving its shader cache, not only the first time (Windows only; Android was not affected).** The cache (`MW2_SHADER_CACHE`) is written beside itself and renamed into its place, and the rename (`std::rename`) refuses a place that already has a file on Windows: the first save of a run committed, and every save after it logged `failed to commit shader cache` and left the cache as the first one had it (seen in every Windows run of the reviews of 5 December: the file stayed at the menus' four pipelines). The commit now replaces the file that is there (`file_commit::Replace`, `runtime/file_commit.h`, which is `std::filesystem::rename`, as the pipeline cache's and the other saves are), and the log line carries the reason if it ever fails. ctest `file-commit` writes twice and reads the second content back (14 checks; with `std::rename` in its place 5 of them fail on Windows). The renderer's own save is not run by the test.

- **The frame-rate limit now holds in World at War and Black Ops (all four executables), as it does in Call of Duty 4 and Black Ops III; before, a limit of 45 let about 136 frames a second through and the display paced them (measured on Windows, no window, 60 s of play each: World at War's multiplayer on Dome 136.9 a second under a limit of 45, Black Ops' campaign in Operation 40 135.3; Modern Warfare 2, Modern Warfare 3, Ghosts and Advanced Warfare kept theirs: 43.8 to 45.8).** The title's own limiter, which the game's `com_maxfps` drives, does not hold a limit in these two (the same figure as Call of Duty 4's, where its `Com_Frame` keeps three clocks, one for every third frame), so on a phone a limit of 30 or 45 under a faster display was really the display's rate, with the heat and the battery that costs. The runtime now holds the presents to the limit's period itself (`HoldToLimit`, `runtime/gpu/d3d_hooks.cpp`), with `com_maxfps 0`: 45.0 a second in both (World at War 45.5 and Black Ops 45.3 over a minute of play after the change, against 136.9 and 135.3). Unset, 60 and 30 are not touched. Nothing in the runtime that counts frames changes with it (the weapon timing counts only for the diagnostics; the title's own time is its clock, `r_vsync 0` as before), and a limit at the display's rate was already the display's. Measured in the World at War multiplayer and the Black Ops campaign only; not on a phone yet: a limit of 30 or 45 on a 120 Hz display, in either title, is what to look at before a merge ([docs/rendering.md](docs/rendering.md#more-than-60-frames-a-second)).

- **The launcher's info card (top right) shows its text on a 1080p phone: it was cut to a line and a half after the title (a Retroid Pocket Flip 2, World at War's launcher: "System Link matches that this device hosts, with bots: the entry below. A match..." and the default "This app contains no game. It plays your own copy, built on this device from the ...", 4 December 2026; an AYN Thor has the same size and density; not run on a phone since).** The card had 3 of the right column's 12 layout weights, some 70 dp of a 300 dp column at about 2.4 density, and 24 dp of padding, the title and its bar took most of that; the text was `maxLines=6` with an ellipsis, so only what fitted showed. `activity_main.xml` gives the card 4.5 weights (the nine entries below it are 8% shorter), less padding, and puts the text in a `ScrollView` with its scrollbar always visible, so a text longer than the card (the bots' and the setup's are) is read by swiping it; `MainActivity.showDetail` scrolls it back to the top for the next entry. No layout test exists for the launcher (the unit suite has no screen to measure text on): the card needs a look on the Flip 2 and the Thor, the left column's rows against the right's included.

- **Modern Warfare 3's README says about 4 minutes for the game's build on an AYN Thor, not 5 (the old app's build measured on the Thor on 5 December 2026: 244.0 s, 295 files, eight compilers, 10.8 GB of memory free at the least, thermal status 0); the other build times the READMEs state were checked against the same day's runs and stand.** Measured on the phones with the published apps (the old 0.1.19, 0.1.14 and 0.1.2 builds): the Thor builds Call of Duty 4 in 130.3 s (README: about 2 minutes), Modern Warfare 2 in 172.0 s (about 3), Advanced Warfare's game code in 377.0 s and its title update's library in 194.9 s more, Ghosts in 358.7 s (README: 6 min 12 s), and the Retroid Pocket Flip 2 builds World at War in 271.3 s (README: 4 min 30 s) and Black Ops in 403.5 s (6 min 39 s): none of them differs from its figure by a fifth. The World at War figure of "11 min 28 s" and Black Ops' "17 min 0 s" are the Skyth K56's (Mali-G57), where the READMEs name that phone; they are not the Flip 2's and no README gives them for it. No phone was run for this entry.

- **Ghosts' discs have a row in the setup's disc check: an image of either disc is held to the supported disc's size and SHA-256, as Advanced Warfare's two are (tested by the unit suite; not run on a phone).** `DiscCheck.disc` answered null for Ghosts' title (`415608FC`), so a Ghosts image was held to no size and no SHA-256: the setup said nothing of a cut or damaged copy, the dirty-disc message named no expected size and Repair / rebuild gave no verdict. Both images are 8,738,846,720 bytes (XGD3, the game partition from `0x2080000`); the Game Disc (Disc 1) is `edd69dc0...74d41` and the Install Disc (Disc 2) `1ce5744b...f6eff`, the SHA-256 of the owner's own images (`SHA256SUMS.txt`, as every other row's). `DiscCheckTest.everyTitleHasItsSupportedDisc` has the title's line and counts the install disc's hash among the distinct ones; `docs/android.md` has the row in its table and no longer says Ghosts has none.

- **The LOG screen's header no longer says "none · ... · CPU Decompress (Mali Fallback)" on every phone (found while asking whether an AYN Thor decodes textures on the CPU: it does not; the Thor, a Retroid Pocket Flip 2 and every other phone whose driver offers BC textures sample them in hardware, and only the Mali-G57 K56's driver does not).** `nativeRendererInfo` (`runtime/android/jni.cpp`) builds the header's second line from the renderer's own state, and the LOG screen asks it in the launcher's process, which has no Vulkan device (the game runs in `:game`): the pipeline's defaults, a device named "none" and `textureCompressionBC` false, came out as "none · Dynamic Rendering (VK 1.3) · CPU Decompress (Mali Fallback)" (an AYN Thor's LOG screen after a Ghosts run, 4 December 2026). It answers an empty string now when the process has no device (`vk::pipeline::Ready()`), and `LogSummary` leaves the line out of the header for a blank renderer (`LogSummary.rendererLine`, `LogSummaryTest`). The game's own log still carries the real ones, so nothing is lost from a shared log: "renderer: ready on <device>" and "textures: uploading on <device>; BC hardware sampling=yes/no" are in `game.log`, and the in-game stats box (which asks in the game's process) shows "N/A" for the three entries until the device is up instead of a guess. Nothing about how textures are decoded changes. Tested by the unit suite of the eight flavours; not run on a phone.

- **A Turnip on Android 10 gives the renderer its dynamic rendering commands, and the driver self-test no longer passes a driver the renderer then refuses (a player's report, Discord C0322, World at War: a Redmi Note 8, Adreno 610, Android 10, `turnip-27.0.0-483aff3-api29`, Vulkan 1.3.368; the log said "the device did not give dynamic rendering or dynamic state commands" and nothing was shown). The cause is read in Mesa's and Android's source and the rule is held by a unit test (`device-commands` in ctest); not run on a phone, none here is an Adreno 6xx on Android 10.** Mesa's `vkGetDeviceProcAddr` (`vk_device_entrypoint_is_enabled`) gives a core name (`vkCmdBeginRendering`) only to an instance made for Vulkan 1.3 and an extension's name (`vkCmdBeginRenderingKHR`) only for an extension the device enabled. Android 10's loader answers `vkEnumerateInstanceVersion` with 1.1 whatever the driver is, and the app made its instance for that answer; and Mesa built for Android (the project's API 29 build, `android-strict`) lists no `VK_KHR_` extension that Android allowed after the build's platform, `VK_KHR_dynamic_rendering` from Android 13, though every `VK_EXT_` one: the log's "dynamic rendering yes (extension no), extended dynamic state yes (extension yes)". The device that reported 1.3 was given neither name of `vkCmdBeginRendering` and `vkCmdEndRendering` (the seven state commands came by the names of the extended dynamic state extension, which was listed), and the renderer stopped before its first frame, while the self-test, which draws with render passes and looked up none of them, passed the driver. The instance is now made for Vulkan 1.3 whenever the loader has `vkEnumerateInstanceVersion` (a device works at the lower of that and its own version; a refusal with `VK_ERROR_INCOMPATIBLE_DRIVER` is asked again for the loader's answer), `vk::pipeline::CreateDevice` takes that lower version as the device's own for the core feature structures, the descriptor indexing and depth resolve extensions and the choice of render passes, extended dynamic state is taken as core at 1.3 (it has no feature of its own there), and the nine commands are asked by the names the device was made for, one list in `runtime/gpu/vulkan/device_commands.h` used by the renderer, the self-test, the backdrop, the sharpening pass and the display table (the backdrop and the sharpening pass asked for the extension's names alone, which is why the log also said "the screens are drawn without their backdrop"). The refusal now names what was missing and how the device was made ("the driver gave no vkCmdBeginRendering, vkCmdEndRendering, which the renderer needs (the instance asked for Vulkan 1.1 and the device reports 1.3, so it works at 1.1; VK_KHR_dynamic_rendering not enabled, ...)"), and the self-test ends its device stage with the same function (`device_commands::Refusal`) and a `commands=` line in its report, so a driver the renderer would refuse fails the test with those words. `tests/device_commands_test.cpp` holds it with a fake `vkGetDeviceProcAddr` that follows Mesa's rule: a table with the core names only, the extensions' only, both, and neither; the phone's case under the old instance version (the two rendering commands missing, named) and the new (all nine given); and that no source but the header names the commands. WSL ctest 56 and 27 passed; the changed files were compile-checked with g++ against the Vulkan headers (the Android-only ones with stubs for the NDK's), not built with the NDK. Unproven without the phone: that the game draws, and at what frame rate, on an Adreno 610 once past this point (the self-test's frame is drawn with render passes, not with dynamic rendering), and that an instance made for 1.3 under an older loader is taken by every phone's driver (the specification says a driver of 1.1 or later must; the retry covers a refusal).
  Run on three phones before the merge (5 and 6 December 2026), each against the head of the day: an AYN Thor (Call of Duty 4, the phone's own driver and the launcher's seven), a Retroid Pocket Flip 2 (the bundled Turnip and the phone's own driver) and a K56 (Mali-G57, Modern Warfare 3, a cold and a warm start: the self-test passed with the head's verdict, play began at 46.7 and 40.0 s for 46.5 and 40.2, 24.3 and 26.1 frames a second for 24.6 and 26.4). The only new lines are the device line "under an instance made for 1.3" and the report's `instance=` and `commands=`. Still not run: an Adreno 610 on Android 10, the player's own case.

- **On a Mali the Resolution scale sizes the 3D scene, and says so (four players' reports, Discord C0243, C0321, C0331 and C0332, and bo3-recomp #16: "low resolution is not working", a request for a scale under 35%; a K56 run on 5 December 2026 had 35% and 100% give the same 960x540 swapchain, 28.0 and 28.4 frames a second and the scene at its 58% floor in 98% of the frames; this change is tested on the PC and has not been run on a phone).** A Mali's swapchain is the title's own frame whatever size the window is given (`MW2_WINDOW_FRAME`), so the slider, which sizes the window, reached nothing the game draws, and the dynamic scene (`MW2_SCENE_DYNAMIC`) was already at its floor on a small chip. On a Mali (the app reads the chip's name; every other chip keeps the slider as it was) a value the player sets is now the share of its width the 3D scene starts at and is drawn at most at, through the scene's own switches: `MW2_SCENE_CEILING`, new, with `MW2_SCENE_FLOOR` and `MW2_SCENE_SHARE` and no second scaling path. 100% is what a Mali ran before (the scene whole while the chip has time, drawn smaller while it is late, down to its floor of 58%, or 42% on a Mali that is not under a small chip's frame); under 100% the scene starts at that step and steps down from it to the floor; at or below the floor it is held at what was chosen, and the dynamic scene does not go lower than the value; Dynamic resolution → Off holds the console's scene at the value and Always smaller is the smaller of 70% and the value. The steps are 100, 92, 84, 76, 70, 64, 58, 50, 42 and 35% (the scene gains a 35% step, 268x152 of the K56's 768x432 scene), and a value takes the smallest step at or above it. The menus and the HUD keep their pixels. A Mali player who never moved the slider gets exactly what he had: the slider's 70% default counts as 100% there, for a fresh install and for an update with nothing stored or with the old default stored (a stored value other than 70% can only have come from the slider and counts as the player's; the slider now writes a mark from this version on). The row's text says on a Mali that it sizes the 3D scene (Settings, the Advanced page's line and the game menu, in the 13 languages), and the game menu's row is marked `*` there, since the scene is sized where the game starts. Checked by a host test of the steps and sizes (`tests/scene_share_test.cpp`, `runtime/scene_share.h`) and by Kotlin unit tests (`ResolutionScaleTest`); the K56 run that must show it is in `docs/android.md`.
  Run on the K56 since (6 December 2026, Modern Warfare 3's Black Tuesday, set as a player sets it: launcher, Settings, Advanced): at 50% the scene was 384x216 in every frame and at 35% 268x152, the graphics chip's time fell from 34.9 ms (70%) to 32.8 and 31.1 ms and the frame rate rose from 28.4 to 29.3 and 29.8; the frame stayed 960x540 and the HUD as sharp at every value. Untouched, 100% and 70% drew the scene at 58% in 98.7% of the frames, as the head did (98.5 to 98.7%), one run each. Call of Duty 4, one scripted walk each: untouched 58% in 98.5% of the frames (the head 98.4%), 35% held at 268x152 in every frame with the chip's time at 29.6 ms for 33.4 and 30.8 frames a second for 29.7; the game menu's row reads "Resolution scale (3D scene) *" there.

- **The shader cache no longer keeps the shader modules that only superseded pipelines used, and a note per old program stands in for the module (a Black Ops III phone after an update: 884 shaders for 492 pipelines, 322 of them dead, about 150 ms before the first frame of every start; measured on Windows in World at War's multiplayer, not on a phone).** When the cache is written, the pixel programs a program with the generated parameter took the place of, and the vertex programs only their records used, are left out unless a remaining record names them. The draw needs one thing of the old module, which interpolators it reads, so a 12-byte note per old name follows the records (written only when there is one, the cache version unchanged), and a start from it goes to the new program without translating the old: at the start after the update session, old-name translations at draws were 0 with the modules in the file (e73601a3), 3 with them left out and no note, 0 with the notes; a title that never asks writes the same bytes as before (`tests/superseded_records_test.cpp`). The build under the new names is not made cheap by the driver's cache, as the earlier text had it: the new module is another module to Turnip, and a Black Ops III multiplayer start built 333 pipelines under new names, 329 real compiles, 28.7 s over the worker threads, once.

- **World at War, Black Ops and Black Ops III: smoke, haze and dust that fade where they meet the scene no longer vanish whole for single frames, and no longer show through nearer walls; Black Ops' lamps have their glow, Nuketown its rainbow and the campaign's compass its letters; Black Ops III lights the back of leaves and fences as a back (measured on Windows by replaying one recorded stream a scene both ways: World at War's Dome with six bots, 1,500 frames: the sprites were missing from 314 of the 949 frames they are in, in 50 stretches of 1 to 33 frames, and drawn over nearer things in 2; on an AYN Thor, 420 recorded frames of Dome replayed: missing from 184 of 268; the frame rate there is the same; none of it compared with a console's picture).** These sprites' pixel shaders ask the console for the pixel's own position (`SQ_PROGRAM_CNTL` bit 18: Xenos writes it into the temporary `SQ_CONTEXT_MISC` names) and fetch the scene's depth there to fade against. The shader translator had no such parameter, so the position was (0, 0) and every pixel of every such sprite compared itself with the depth at the screen's top left corner: sky there, the sprite was whole even behind a wall; a beam or a flag there, every sprite behind it was gone. The pixel program is now built with the parameter where a draw asks for it (`shader::Translate`'s `paramGen`, `bindings::ParamGenProgram`), in the title's pixels under a resolution scale and with the scene drawn smaller; the rule for its sign bits is Xenia's. The sign of its first half says which face of a polygon the pixel is on, which is all Black Ops III's lighting programs read of it (237 to 314 programs a scene): without it every face was lit as a front face. A point sprite's coordinates in the parameter's other half are not built (no title here reads them); Call of Duty 4, Modern Warfare 2 and 3, Advanced Warfare and Ghosts never ask for the parameter. `MW2_NO_PARAM_GEN=1` draws as before ([docs/rendering.md](docs/rendering.md#the-pixel-shaders-generated-parameter-the-soft-sprites-depth)).
  Run on a Mali since (a K56, Mali-G57 r41, 6 December 2026, Black Ops III's Combine with bots: two recorded streams replayed with the parameter and without, 270 pairs of the same frame): the picture changes in two places and nowhere else, the hit effect's red sprites (they fade where they were painted over nearer things; up to 0.89% of a frame) and the lighting of one far tree crown's fronds (0.09%); 101 of the first stream's 180 frames are the same bit for bit, the worst differs in 1.06% of its pixels, and no whole surface differs. Not seen there: smoke or dust against a wall, a palm from close by.

- **World at War and Black Ops: the effects' budget is told the frame rate the console's counter reads, so smoke, haze and light shafts no longer blink in and out from one frame to the next (World at War's Dome; measured on Windows only so far, not yet on a phone; Black Ops is built with the same hook and has not been run for it).** Both titles' renderers thin their effects out when a frame's effects cover more than `r_effectLimitMin` million pixels (3), but only while `D3DDevice_GetCounter(D3DCOUNTER_FRAMESPERSECOND)` reads under 59, and the counter is one over the time between the title's last two swaps. On the console a swap waits for the blank and the counter reads 60 or 30; here, at a steady 60 on Windows, it read 53 to 65 and was under 59 in 39% of frames, so the share of elements left out went up and down every frame: in a walk through an empty Dome a share was asked for in 610 of 11,660 frames and elements were left out in 1,616. The counter is now given in whole blanks of the console's 60 (`runtime/blank_locked_rate.h`, `runtime/effect_limit.cpp`): a frame up to a quarter of a blank late is on time, a later one reads 30, then 20. The same walk: under 59 in 42 of 11,730 frames (stutters of 25 ms and more), a share asked for in 4, elements left out in 35. A steady 30 reads 30 in every frame, so there the title thins heavy effects steadily, as it does on the console under 60. `MW2_FRAME_COUNTER_RAW=1` gives the counter as measured, `MW2_TRACE_EFFECT_LIMIT=1` logs a line a second. Test: `blank-locked-rate`.

## [v0.1.20] - 2026-12-05

The eight releases of 5 December 2026 (Modern Warfare 3 and Modern Warfare 2
v0.1.20, Call of Duty 4 and Advanced Warfare v0.1.15, Black Ops III v0.1.4,
World at War and Black Ops v0.1.3, Ghosts v0.1.1), built from `62f3045c` (this
file is the same at `bd02a07c`). Everything below was under `[Unreleased]` at
that commit: every change since v0.1.7 (24 November), including what the
releases of 25 November to 1 December already carried, for which this file had
no section of its own.

- **A Mali's first visit of a level halves its freeze: the pipelines are built side by side, on by default at driver r41, where it was measured (tested on one phone, the K56; any other Mali tries it with `MW2_PARALLEL_PIPELINES=1` in the game folder's `.env`, `=0` turns it off).** A Mali's driver was given one pipeline creation at a time, so a level's 200 to 440 new pipelines were built in a row and each wait fell where the renderer reached its draw: frames of 8 to 19 s on the K56 (Mali-G57, driver r41p0). The merged look-ahead of 3 December (`MW2_MISS_LOOKAHEAD`, which names the pipelines a frame's later draws will ask for) and the compile threads (`MW2_ONE_PIPELINE_CREATION=0`, `MW2_COMPILE_THREADS`, the renderer's thread building one while it stands still: `MW2_MISS_HELP`) were left off, because a second creation thread has crashed a Mali's compiler (a Mali-G52 and a G57 at r49p1) and hung one (a Mali-G68 MC4, October, no release kept), and the phones players report from run other releases (a Galaxy A35's Mali-G68 is at r38p1, mw2-recomp #2): a hang at a level's first visit costs more than a halved freeze gains. They are now on together for an Arm GPU (vendor 0x13B5) under driver release r41 with at least two compile threads (all but one of the performance and efficiency cores, six at most; 6 on the K56), by one rule (`runtime/gpu/vulkan/parallel_pipelines.h`, ctest `parallel-pipelines`, `driver-variables` for the `.env` line; the range is two constants, `kFirstRelease` and `kFirstRefusedRelease`, and widening it is one line): every other chip and every other Mali release is as it was, and a phone with fewer than two compile threads keeps the one it had. **On any other Mali, one line in the game folder's `.env`, `MW2_PARALLEL_PIPELINES=1`, tries it; the start of the log says `vulkan: a Mali's first-visit pipelines are built side by side (...)` or `built one at a time (a Mali driver other than r41: MW2_PARALLEL_PIPELINES=1 tries it; ...)` with the release and the thread count, and the team wants the log either way.** **Measured on the K56 (4 December 2026, a fresh install before every run, the head `457e4850` against the switches on, from the level's start to 60 s into play):** Black Ops Operation 40 stood still for pipelines 14.2 s (69 times) with a longest frame of 8.0 s, now 5.4 s (21) and 3.3 s; Black Ops Nuketown bots 20.9 s (105) and 19.4 s (the multiplayer menu's first frames), now 8.9 s (51) and 5.4 s; Call of Duty 4's The Bog 17.1 s (87) and 17.5 s, now 7.2 and 6.1 s (37 and 36, two runs) and 8.6 and 7.4 s; Crash bots 9.0 s (56) and 9.9 s, now 4.0 s (22) and 5.4 s. The earlier runs (3 December) gave Black Ops III bots 20.6 s of waits and a 15.3 s frame, now 13.3 to 18.5 s and 8.6 to 9.8 s, and World at War's Semper Fi 11.2 s and 9.4 s, now 4.5 s and 5.0 s. It is not gone (the level's own list, built during loading, is the fix, after this release): every first visit still has a frame of 3 to 9 s, and in the first 60 s after the log's "in play" no world frame was longer than 0.6 s in the nine runs (the freeze falls in the load). Frame rate after it, one run each: 12.1 and 9.8 in Operation 40, 11.3 and 12.8 in Nuketown, 24.8 and 26.0 (23.3) in The Bog, 26.3 and 27.8 in Crash (head and branch); the SoC peaked at 85 to 88 °C on the head and 86 to 88 on the branch, throttling alike; the game's own peak memory was up to 0.3 GB more (3.2 to 3.5 GB in Nuketown, 3.6 to 3.8 in Operation 40, 2.7 to 2.8 and 2.9 in The Bog); the harness failed the head's Operation 40 (a black picture for 7.4 s, frozen for 3.8 and 6.4 s) and Nuketown (one frame 43 levels darker) runs and the branch's for pacing only; no crash and no `HANG DETECTED` in nine runs. **Tested on one phone**: no other Mali, and none of Modern Warfare 2, Modern Warfare 3, Advanced Warfare, Ghosts, World at War or Black Ops III with the default. [docs/android.md](docs/android.md#the-interim-a-mali-at-driver-r41-builds-a-first-visits-pipelines-side-by-side), [docs/switches.md](docs/switches.md).

- **A title no longer waits for a network that does not answer: the relay server's start runs beside it (a Retroid Flip 2 on a Wi-Fi that was joined but carried nothing, 4 December 2026: Ghosts sat 40.0 s, Black Ops III 41.0 s and Black Ops 57.4 s at the step "online" before the title started, with a black screen and then the launcher's "no picture yet"; with the same lookup blocked for 40 s, the step "guest" now comes at 1.1 s instead of 40.5 s in Modern Warfare 3, Black Ops and Ghosts on that Flip 2, and a healthy start on an AYN Thor comes at 0.36 s instead of 0.67 s).** The step called `online::Get()` on the thread that starts the title, which ran the relay server's `Open()` (`runtime/online/server.cpp`), whose one `getaddrinfo` of `mw3.yassin.app` has no timeout to set: the system's lookup said "no such address" after 40 to 57 s, once per run (the only `online:` line of the three logs), and only then did the title start, offline; with a network the same step takes 0.3 s, and the rest of the start after it 0.2 s. The start now runs on a thread of its own from the beginning of the run (`online::StartBeside`, `runtime/online/service.cpp`; `online::Lookup` and `online::BackgroundStart`, new headers): the lookup is one in flight at a time, never destroyed and not waited for at shutdown (`online::Stop` runs on every way out of `Run`), a try that has waited 15 s goes on beside the title, a failed try is made again after 5 s, 10, 20, 40 and every 60 s (never for a refused copy, a missing `MW2_SERVER` or no Winsock), and nothing on that thread reads the environment or the saves folder: they are read once on the main thread, after the working directory is settled, and handed to it. **The title waits for the first second of the start when the server's name has not been found (the dead resolver of the incident), and for the end of the start's first try when it has** (a network that works and is distant is a title that starts with the service, as before: a relay 400 ms away that loses a Hello is up at 1.7 s in the loopback test), within the handshake's own limits, 12 s into the run at the worst (`online::Settle`; `MW2_DEBUG_ONLINE_WAIT_MS`, 0 for none, 10 s at most). A title that started without the service is without Xbox LIVE for that run: `online::Live()` is asked once, when the title starts, and kept, so the sign-in, the online player ids and the stats file they select never change under a title that is running; **Xbox LIVE then needs the game started again once the network is back**, and the guide, the friends screen, the sign-in screen's reason and Black Ops III's Play Online text say so. The player's number (the profile's and the copy of the save folder it is) is settled at the start in the same way. What a service that comes up late does bring (`kernel::OnlineArrived`): System Link over the relay and the relay's lists; the lobbies the title made before it are advertised (`kernel::RepublishSessions`); the Ethernet link change is posted for the titles whose link follows the service, never for one whose link is always up or forced, and a notice nobody heard is told to the next listener; the log says once for each of the link, connection and sign-in notices that the title took it. Measured on Windows (Modern Warfare 3 single player against a relay of the test's on the loopback, three runs each, medians; the dead resolver is `MW2_DEBUG_DNS=fail:40`, which the baseline build got too): with a network the title's code starts at 0.81 s before and 1.12 s after (the runs spread 0.76 to 1.54 s on a shared PC), the title screen is seen at 9.17 s before and 8.79 s after; with the resolver blocking 40 s the title's code started at 40.86 s before and 1.04 s after, and the title screen was seen at 48.41 s before and 8.60 s after; with a relay that answers each Hello 0.6 s late the service is up at 1.34 s before and 1.31 s after, and the title starts with it at 1.31 s after against 2.22 s before. Four checks run where the game is not (`online-lookup`, `online-start`, `online-server`, `online-server-exit`: a resolver that blocks, fails, answers late or at once; a relay that is distant, loses a Hello, refuses or says nothing; the start is never delayed past what the name allows, one lookup is in flight, Live is settled once, shutdown is prompt, an exit while the start waits for a Welcome is clean under the address sanitizer). On the phone the same first start after an install had a second wait, the launcher's: the choice of a driver (`DriverAuto.run`) began with the catalog's fetch, whose name lookup was just as unbound, and the start waits for the choice (`MainActivity.gateOnDriver`), so the test harness's 40 s for the game process ran out before the game was started; the lookup is now given up on after 8 s for the first address and for every hop of a redirect (followed by hand, three at most; `NameLookup.kt`, a unit test), the catalog is asked for on a thread of its own and waited for at most 3 s, its file is written whole, and the downloads of a pass after one that found the network not answering are not each made to wait ([docs/multiplayer.md](docs/multiplayer.md#when-the-network-is-slow-or-dead), [docs/android.md](docs/android.md#the-driver-catalog-androiddriverscatalogjson-toolsdriver_catalogpy)). Measured on the phones (a Retroid Pocket Flip 2 with its Wi-Fi off and `MW2_DEBUG_DNS=fail:40`, an AYN Thor on its Wi-Fi; the apps of this change against the same code with only that switch added, first run after an install, 4 December 2026): with the lookup blocked 40 s the step "guest" comes at 1.1 s instead of 40.5 s in Modern Warfare 3, Black Ops and Ghosts, and the first picture at 2.2, 1.3 and 1.8 s instead of 41.6, 40.8 and 41.3 s; on a healthy Wi-Fi the step "guest" comes at 0.36 s instead of 0.67 s in Modern Warfare 3 (five runs each, alternating; the service is up at 0.29 s instead of 0.57 s, and at 0.25 to 0.36 s before the step "guest" in Black Ops and Ghosts too); a relay that does not answer holds the start 5.1 s instead of 5.4 s; with the Wi-Fi off at the start and back later (the service came up at 35 s, and at 20 s with `MW2_DEBUG_DNS=late:20`) no title was taken back to its menu or signed out in the multiplayer menus of Modern Warfare 3, Black Ops, Modern Warfare 2, Ghosts and Advanced Warfare or in Black Ops III's main menu and Zombies, the link notice was taken where the link follows the service, a System Link match started offline in Modern Warfare 3 stayed up and was advertised at the arrival, as were the lobbies of Black Ops III made before it, and a player who picks Xbox LIVE after the arrival is told on the picture that the game must be started again; two minutes in the background on a dead network ended in a resume of the same run with the tries going on. Not proved: Black Ops III's Play Online and Advanced Warfare's after an arrival, a match with bots in play at the arrival in Modern Warfare 3 (the match was at its team choice), a distant or slow link, the first run after an install on a Wi-Fi whose lookup really hangs (the launcher's catalog wait), and the other titles.

- **Advanced Warfare: a pixel program that writes its own depth is translated (Discord C0267 and C0009, "pixel shader B0152EA4B37DCB0B not usable: depth export 61 is not translated yet"); its draws, made while the player aims Armada's weapon with the depth of field on, are no longer skipped, and the sight's aiming mark is sharp where the blur had smeared it to a faint smudge (seen on a Retroid Pocket Flip 2, the Adreno 650 and the Turnip of C0267's log, and on that phone's own driver, and on an AYN Thor). World at War's fog in split screen no longer lies over the walls and the weapon (Windows and an AYN Thor). It is not what C0267's two videos show (the jet's panels are the entry below).** `shader_translator.cpp` refused any pixel program with an export to register 61, the depth, and every draw made with it was skipped as "shader not translated". The program (15 dwords, the technique `dof_depthhack` of `code_post_gfx.ff`: read out of the title's file, it is in none of the shader caches kept on this PC) is three ALU pairs: `saturate(z * c.y / w + c.x)` into the x of export 61 and nothing to the colour. Such a program's module now declares `gl_FragDepth` (`DepthReplacing`) and `gl_FragCoord`: the depth is a function variable that starts as the pixel's own, takes the export's x kept 0 to 1 (a NaN at 0, as Xenia has it) where the instruction's predicate holds, and is stored to `gl_FragDepth` once, at the program's end ([docs/shaders.md](docs/shaders.md#exports)). `Translation::writesDepth` already told the renderer (such a draw keeps its shader where it writes no colour). `tests/depth_export_test.cpp` (`depth-export`) writes three programs from their fields (the real one's shape, one that exports under the predicate, and one whose depth comes from the scalar half with no colour at all, the shape of the other two named below), translates them in every form and runs their modules on a pixel's numbers; it fails on the translator as it was. Every program found on this PC, 47,608 distinct (41,910 pixel and 5,698 vertex, out of 338 shader caches, 40,035 of Advanced Warfare's fastfile containers and 39,026 `MW2_DUMP_SHADERS` files; 5,776,760 translations, a pixel program in 129 forms and a vertex program in 65), translates to the same words with the translator of `origin/android` (the same file from `28013044` to `c07f08bf`) and with this one, but three that were refused in every form and are accepted in every form now: this one and the `particle_zdownsample` of Modern Warfare 2 (`BEB96E2441E4CF74`) and of World at War (`E0FF104CD86EA111`); their 387 modules pass `spirv-val` for Vulkan 1.1 and 1.3. Where Advanced Warfare draws with it: `sanfran_b` (Armada) from the moment the player aims, two or three draws a frame, with the weapon the level gives (its sight is `vm_optics_de_tech`, which only `sanfran_b` and `detroit` hold), from the level's start and from its deck and hangar starts; the other fourteen missions' levels (`seoul`, `recovery`, `lagos`, `fusion`, `detroit`, `greece`, `betrayal`, `irons_estate`, `crash`, `lab`, `sanfran`, `df_fly` and `df_baghdad`, `captured`, `finale`), each played from its start with the aim held again and again (250 s, the trigger five seconds in every twelve; `df_baghdad` in runs of its own), ask for it in no frame. On Windows (RTX 5080, `devmap sanfran_b`, the left trigger held from 100 s): before, the warning 1.3 s after the aim begins and "1659 draws skipped: shader not translated" at the run's end; after, 1,732 draws with the program in 792 frames, all drawn, and no warning. On a phone (Retroid Pocket Flip 2, Adreno 650, Turnip 27.0.0-R2 as in C0267's log; the same level, the trigger held from 100 s and the world stopped at 140 s; an app that still says the warning against this branch's): before, the warning at the first aim after a fresh install and at start-up on the next start, which is where both players' logs have it, and 5,223 and 5,369 draws skipped; after, on Turnip 5,219 draws with the program in 2,393 frames and 5,357 in 2,395, on the phone's own driver 5,292 in 2,396, every one drawn, no warning and no error. In the screenshots the sight's red aiming mark and the lines beside it are sharp where the app before draws them blurred to a faint smudge, the sight's frame being sharp in both. On an AYN Thor (`ed8ae871`, the same level, aiming from 101 s) `B0152EA4B37DCB0B` was asked for 9,201 times and recorded 9,201 times, about two a frame, and the mark is crisp. The rate while aiming is the limit's 60 in every run; the graphics chip's time is not comparable between them (the automatic sun shadows came back on at second 133 of both Turnip runs after, with one frame of 150 to 164 ms and a hundred more draws a frame, and not in the runs before). World at War's `particle_zdownsample` fills the half-size depth buffer its half-resolution particles are tested against, and the title turns those on in split screen (`r_halfParticles` reads 1 with two players and 0 with one). Two players' Nazi Zombies on Windows, the presses of the 28 November session: before, the warning at the level's first frame and 7,766 draws skipped; after, two draws a frame, 7,752 in 3,876 frames, all drawn. Before, and with this translator told to skip the program (`MW2_SKIP_SHADER`), the fog lies as a thick band over the room's walls, the window's bars and the weapon in both views, tested against a buffer nothing had filled; drawn, it is behind what stands in front of it, as it is with one player. On an AYN Thor (Nazi Zombies for two, the second pad `a@2` of `MW2_INPUT_SCRIPT`; `dee921b7` before, `ed8ae871` after): before, no draw and the warning `pixel shader E0FF104CD86EA111 not usable: depth export 61 is not translated yet`, the fog a thick band over the walls, the window's bars and the weapon in both views; after, `E0FF104CD86EA111` asked for 16,004 times and recorded 15,998 times (two a frame, one for each view) and the fog behind them in both; from 185 to 250 s 115.2 FPS and 96.3% on time with the graphics chip at 3.73 ms a frame, against 112.9 FPS, 88.5% and 4.49 ms before. Modern Warfare 2's is asked for where a level's script turns the half-resolution particles on (`SetHalfResParticles`: the blizzard of Cliffhanger and Contingency, the caves, the knife fight), and no run here reached one: turned on from the console in Cliffhanger the title breaks within twenty seconds with the translator as it was and with this one alike (an indirect call to 0BADF00D, `Tried to use '(null)' when it isn't valid`, `Missing decl 'generic' techset '(null)'`), having drawn with the program 478 times in 243 frames, 477 of them drawn, which says nothing of the level as its script plays it (five runs of Cliffhanger's camp and clifftop on the Thor drew it 0 times). **Not proven**: Modern Warfare 2's blizzard as the level's script turns the particles on; whether Detroit draws with the program later than its first four minutes. **And not the cause of what C0267's videos show**: both players' logs say the warning at start-up, where the renderer rebuilds what the phone's shader cache kept from earlier sessions (`PrewarmFromCache`), so it tells that the title once drew with the program, not what was being played (the run in C0267's log presented one frame).

- **Advanced Warfare: the three cockpit panels in the jet mission (Throttle) are see-through on a phone again, not opaque black (a player's report, Discord C0267; seen on an AYN Thor and on a Retroid Pocket Flip 2, on Turnip and on each phone's own driver; not run again on a Mali).** The builds of 1 December drew them black on the Thor and on a Mali-G57 where a PC draws glass. Today's builds draw them as the PC does, with the scene at 58% of its width and whole (25 screenshots a run from 138 to 186 s of `df_fly`, the settings line for line those of the black runs). The change that did it is the partial colour clear of waw-ocean (merged in `e9d85c06`; the entry below: a build of today with that clear taken out draws the panels black again on the Flip 2). The panels are drawn by pixel program `80E2D8F60A2AE2F6` (five draws a frame) from the copy of an offscreen surface that the title clears and draws the panels' symbols into; the gradients change leaves them as they were (0 of 120 replayed frames).

- **Advanced Warfare: the dark picture with white blocks in Terminus, the last mission (the Exo suit's part), and the black jet panels have one cause, the partial colour clear of waw-ocean (`9dc67db3`, merged in `e9d85c06`); both are fixed on android already, and nothing in the code changes here (a player's report, Discord C0267; seen on a Retroid Pocket Flip 2, the player's own chip, an Adreno 650; found by running builds on the phone, the mechanism not traced).** The player's video of the suit (`devmap finale`, "Gideon: Enemies on the overpass!") shows a dark navy picture with the HUD and a few white blocks, where a Windows run of the level shows the flooded city. The build of 1 December (`1e902851`, the source of the release 0.1.14) draws that picture on the Flip 2 with the player's settings line for line (custom preset, 90%, sharpening 80, multisampling on, 120 FPS, sun shadows on, depth of field off, field of view 90) on Turnip 27.0.0-R2, and also with a fresh install's settings, on the phone's own driver (Vulkan 1.1.128), with the player's and multisampling off, and with the player's on the phone's own driver: no setting and no driver avoids it. Today's build (`c07f08bf`) draws the level right with the player's settings, with a fresh install's on both drivers, and with the scene at its smallest share (`MW2_SCENE_SHARE=42`). Bisected with a build of each commit under its own package suffix, 130 s of the level at a screenshot every 2 s: `49915b3b` (the merge before waw-ocean) is dark, `e9d85c06` (waw-ocean) is right. Three rules of that merge's renderer commit (`9dc67db3`) could act in this level, and its report line says how often each does there: 5,560 partial colour clears by a depth-only rectangle (and 2,707 whole ones, which the rule before also made), 5,527 rectangle lists drawn with clipping off and their depth clamped, and 0 draws of a program with a kill that names no register. Head with the partial clears taken out (the `ClearArea` branch of `ClearAliasedColour` skipped) is dark again; head with the depth clamp taken out (`DrawnUnclipped` false) is right. So it is the partial clear, not the clamp and not the kill. The jet's black panels (the entry above, where the fixing change was not known) come back the same way: head with the partial clears taken out draws `df_fly`'s panels opaque black on the Flip 2 (25 screenshots from 138 to 186 s, `MW2_SCENE_SHARE=58,600`). Not traced: which surface it is whose partial clear matters, and why one left uncleared draws a dark picture with white blocks. The draft release 0.1.15 (`f8291d8e`, 1 December) does not contain `e9d85c06`: it still has both faults.

- **Ghosts: a voice language other than English no longer has the Rorke Files' audio read out of English's pack once a level has been played (a player's report, Russian; the fix is proved by the file test, not yet heard on a phone).** Ghosts is built as Advanced Warfare is, and `runtime/kernel/files.cpp` answered a read of a language's `soundfile1.pak` from English's pack past 3,071,908 bytes, once a level's fastfile had been English's (`LANGUAGE_CHATTER_PACK`): the place of Advanced Warfare's squad chatter. English's Ghosts pack (read on the Thor, 11,968,512 bytes) has 268 clips of 4 to 41 KB and then 21 streams of 174 to 813 KB from 2,314,132 bytes in, 19 of them wholly past that place: with a language's own layout those reads came out of other bytes, which fits the player's "the recordings play only right after the game starts, not after a mission". The redirect now belongs to Advanced Warfare alone. Tried on the Thor with the English disc and a Russian voice language: `MW2_LANGUAGE=12`, `russian\rus_prologue.ff` and `rus_soundfile20.pak` answered by English's, and no `rus_soundfile1.pak` read in the level; the Rorke Files screen (0% complete, all eighteen locked) was reached, a file's audio was not (the first is in Ghost Stories after the hill and the scene in space). `kernel_files_ghosts_test` is new.

- **A pixel program that asks for gradients is given the ones the console gives: the glints on Advanced Warfare's flying glass and wreckage are where the console puts them (the opening of Seoul: 97 of 240 frames of a replayed stream change, a thousandth of the picture in each, on Windows and on an AYN Thor alike); nothing a player sees changes in Black Ops (none of 600 replayed frames, and 7 of 300 by two levels of 255) or in Black Ops III (none of 213 replayed frames of its main menu and of a match with bots).** `getGradients` names two components of its source register, as a texture fetch names its coordinates, and answers with each one's change across the screen and then down it, (d/dx a, d/dy a, d/dx b, d/dy b) (Xenia's `ucode.h`: "Source is 2-component. XZ = ddx(source.xy), YW = ddy(source.xy)"). The translator took x and y of the register whatever was named and answered (d/dx x, d/dx y, d/dy x, d/dy y): the two middle answers changed about, in every title. Eight of Advanced Warfare's pixel programs build a normal map's frame out of the answer and reflect a cube map about the bumped normal (flat effect quads); 21 of Black Ops' hand it on to later fetches as their gradients; one of Black Ops III's softens the first and last row of an image by it (pieces of the frames round the menus' and the HUD's boxes, none of which shows those rows in what was replayed); none of Modern Warfare 2's, Call of Duty 4's, World at War's or Modern Warfare 3's has the instruction, nor has any of the 811 programs that a Ghosts campaign level and a match with bots load. Frame rate on the Thor before and after: Advanced Warfare's campaign 114.8 and 114.7 frames a second, Black Ops with bots 112.4 and 115.4 (Black Ops III was not run there). `tests/gradients_test.cpp`; [rendering.md](docs/rendering.md#the-gradients-a-pixel-program-asks-for).

- **The driver catalogue calls PanVK 27.0.0 r10 broken on a Mali-G77 too, not only on a G57 (Discord C0251, waw-recomp #4 and a third player on it: grey streaks on black while the app listed the driver as good).** The build is the same in every log (`git-58f2c55854`, Vulkan 1.4.363), it passes the self-test and makes its swapchain, and then draws flat grey with black marks, as it does on the G57 (the K56, C0130, C0095). It is left out of the app's own choice and out of the list on a G77; the G52 and G76 already fail its self-test, the G610 fails it at `vkCreateDevice` (C0276), and the G68 and G720 passed it and nobody has seen them draw, so none of those is marked. Catalogue version 2026120401; `DriverCatalogTest`. Not run on a phone.

- **The Console box offers only the entries a Windows run saw work in each title (eight players: Discord C0301 and bo3-recomp#13, "the cmd commands don't work", God mode and All weapons in Black Ops III and Advanced Warfare).** The box in the performance card gave every title the same eight entries. Every title was run on Windows in a level started with `map` or its own menus and each entry sent through the console switch: `god`, `give all` and `ufo` took effect in Modern Warfare 2's campaign, Call of Duty 4 (both), World at War (all three modes) and Black Ops' campaign and Zombies, with no `sv_cheats`; Modern Warfare 2's multiplayer answers "Unknown cmd god", Black Ops' multiplayer "Cheats are not enabled on this server", and Modern Warfare 3, Advanced Warfare, Ghosts and Black Ops III did nothing (Ghosts too after `sv_cheats 1`). `cg_drawFPS 1` drew nothing in World at War, Modern Warfare 3, Advanced Warfare's multiplayer and Ghosts; `r_fullbright 1` changed nothing in Advanced Warfare and Ghosts; `cg_fov` did not move Black Ops III's picture; in Black Ops' multiplayer `cg_drawGun 0` and `r_fullbright 1`, and in Black Ops III's Zombies `cg_drawGun 0`, are cheat protected and end the game with a fatal error, so they are left out. `ConsoleBox.chips(game, multiplayer)` shows only what worked, the box does not turn cheats on (a System Link match is no place for them), and the example lines under the box (14 string files) no longer name `cg_drawFPS 1`. The table per title is in [docs/android.md](docs/android.md#the-console-box-consoleboxkt-gameactivityshowconsoledialog). `ConsoleBoxTest` (8 tests). Seen on an AYN Thor (4 December 2026): Modern Warfare 2 and 3, Call of Duty 4, World at War, Black Ops, Advanced Warfare's multiplayer, Ghosts' campaign and Black Ops III's Zombies, English and Arabic; every entry the box offers took effect. Black Ops' campaign and Zombies **no longer offer Full bright** (it turns the whole scene black there, on the phone as on Windows), Black Ops III's box has **no example line** (it takes neither the cheats nor `cg_fov`, and `r_fullbright` typed there is fatal), and Call of Duty 4's God mode is confirmed (log `godmode ON`). Not reached: Advanced Warfare's campaign past its opening drop and Ghosts' and Black Ops III's multiplayer matches.

- **The visual-QA harness lends a phone's content packages by a checked copy, not by `mv` (tools only; Flip 2, 3 December 2026: both Advanced Warfare install-disc packages in `/sdcard/Download/visualqa-aw` were short, 1,853.0 of 2,133.8 MB and 201.4 of 1,981.5 MB, and the game's log said "is incomplete ... it is not used").** `mv` between Download and the test app's folder is a copy and unlink across two mounts (another inode, 6 to 22 s for 2 GB, the date kept): with less free space than the file it ended 1.3 GB long with exit status 0 and the old date, and a copy cut after 3 s left 1.3 GB in the app's folder that the `mv` back put over the whole file (both reproduced with a 2 GB file of random bytes of our own; four whole round trips kept its sha-256). `Device.lend` now records each package's sha-256 and size, needs its size and 256 MB free, copies through a `.part` file, renames it in only when both are right and removes the original only then; `Device.restore_lent` (at `remove` and before the next `provision`) never replaces a whole file in Download, puts back the copy from the app's folder where Download's is missing or short, and stops with the package's name when neither is whole (`LendError`; the app is not removed over it). Cost: about 40 s to 2 minutes more a run with the packages. `tests/visualqa_test.py`: 138 tests, nine of them for the lend and the restore. The same code runs on the Thor and the K56.

- **The visual-QA harness's other match scenarios no longer press the team and class menus by the clock (tools only; Flip 2, 3 December 2026).** `mw2-bots`, `cod4-bots`, `waw-bots`, `aw-match`, `ghosts-bots` and `bo1-bots` now press A only while the screen reads their menus, as `mw3-bots` does, with the words each title's screens read on the Flip 2 (`docs/visualqa.md`: CHOOSE TEAM / AUTO ASSIGN, CHANGE TEAM / WEHRMACHT RED ARMY, CHANGE TEAM / SENTINEL ATLAS, CHANGE LOADOUT / WILDCARD, CHANGE LOADOUT / STRIKE PACKAGE, CHOOSE CLASS / CUSTOM 1 CUSTOM 2 for Black Ops, which has no team menu), send no stick before the match is on screen, list their steps in `steps.txt`, fail by name when a menu is never left, and begin the play window when the match is live; the bots join 36 s after the walk in the three matches that are empty at first. A probe run of each (every screen read logged with its time) showed the clock's first A came 13 s (Ghosts), 38 s (Advanced Warfare) and 50 s (Black Ops) after the menu was up. A fault found on the way: a step's `only_if` of several words was negated as `!a|b|c` ("no a, or b, or c"), which three reads of the menu itself satisfy through `b`; `screen.absent` negates it as `!a&!b&!c`. Flip 2, three runs each: `ghosts-bots` 3 PASS, `bo1-bots` 3 PASS, `mw2-bots` 3 PASS, `cod4-bots` 3 PASS, `waw-bots` 2 PASS and 1 FAIL, `aw-match` 1 PASS and 2 FAIL (a `local-flicker` of one frame, 5 to 7% of the picture, where a wall edge passes in a turn of the walk, the check's known false positive on those two scenarios: the same check failed `waw-bots` in an earlier run of the unchanged script); `steps.txt` lists the same steps in every run and the frame five seconds into play shows the match in all 18. Not changed: the title, main-menu and lobby presses of Advanced Warfare and Ghosts, `aw-shadows` and `ghosts-extinction`. `python tests/visualqa_test.py`: 129 tests, each title's phrases checked against every read of its probe run. Also: the executables are never copied from the owner's installed app unless `--owner-files` says so (`TEST_FILES` has `mw3`, `mw2` and `cod4`; a run without them stops with what to push where).

- **The visual-QA harness no longer lets a slow phone's first-visit hold decide Modern Warfare 3's bots scene (tools only).** On the K56 (Mali-G57) the level's first visit holds the title for 15 s; the `mw3-bots` script pressed A by the clock into the hold and then held the left stick as a walk, which moved the menu's cursor, so three of three runs of the final head sat in the team menu (END GAME? dialog) and read as a 20% slower renderer (the same build, pressed after the hold, passed). `mw3-bots` now presses A only when the screen reads CHOOSE TEAM and then CHOOSE CLASS (a step's `passed` phrase, a bounded retry, `never left team select` / `never left class select` as the failure), writes the walk once the match is on screen and the six bots as a console line 36 s after it. `tests/visualqa_test.py`: the step logic against the screens of a fast phone, of a 15 s hold, of a hold longer than a wait, of the cursor on END GAME and of a menu that never opens. Not yet run on a phone (K56 busy): the recognition's reading of the menus is to be confirmed. The other bots scenarios still press by the clock ([docs/visualqa.md](docs/visualqa.md)).

- **A stall's thread sample is written at [I], no longer at [E] (seen in released players' logs and on the K56 and Thor: 900 to 1,500 `[E]` lines in a run that had no error).** When no world frame has come for a second the stall watch (`WatchForStalls`, `runtime/stutters.cpp`; not on Windows) sends the process `SIGUSR2` and `SampleHandler` (`runtime/crash.cpp`) writes every thread's stack; a first visit's pipelines on a Mali (5 to 20 seconds in one frame) cause one each. Those stacks were `[E]` lines, so the summary a player shares counted every frame as an error of its own and the log read as a crash with none in it. The sample is now `[I]` (the `STALL: no world frame since ...` line stays `[w]`, with the waits); a fault's report and a hang's dump (`MW2_WATCHDOG`, the batch watchdog) stay `[E]`. The level is chosen in `runtime/stack_dump_level.h` (`tests/stack_dump_level_test.cpp`).

- **Call of Duty 4: bots stay in an Xbox LIVE private match, as they do in System Link (a player's report, Backlot; seen on the AYN Thor).** Started from Xbox LIVE, Private Match, Start Match with `MW2_BOTS=6`, every bot joined in the highest free slot and was kicked within 250 ms, the next one joining and going the same way, over and over (205 times in two minutes on Windows; `MW2_TRACE_CBUF=1` shows `tempBanClient 17` after each join, the title's own log `17:Bot Rook EXE_PLAYERKICKED`); in System Link they stayed. It is not the bots' xuid and not the party. The title's script has a stand-in for a stats checksum its code does not have: the end of `Callback_PlayerConnect` (`maps/mp/gametypes/_globallogic.gsc`) kicks, when the dvar `onlinegame` is 1 (Xbox LIVE's party, private or not; System Link has it 0), any client whose `getstat` of 205, 215, 225, 235 or 245 (the first perk of each of the five classes a new profile is given, `mp/stats_init.cfg`) is 0, and leaves alone a client whose `pers["isBot"]` is set. A test client's stats are 8 KB of zeros (`SV_SendClientGameState`, `sub_822052B0`, clears them for a client with the test-client flag), and the script that adds the title's own test clients (`scr_testclients`, `_dev.gsc`) sets that marker as `addtestclient` returns; the bots here are added by `bots.cpp` and never go through it. The script's `kick` (`sub_82255130`, which queues `tempBanClient %i`) is now hooked: the kick of a slot that holds a bot of ours (a client of address type 0 with the port the table of bots gave it, `runtime/bot_slot.h`) is left out and logged, and every other client is kicked as before, a remote player included. Nothing else about how a bot joins changed, and no new game code is needed (the recompiled tree is the same). **Run on Windows** (Call of Duty 4's multiplayer, `MW2_NETWORK=lan`, the disc image read in place, Xbox LIVE, Private Match, Start Match on Backlot, six bots, Team Deathmatch): before, 205 joins, 205 kicks and no bot spawned in 120 s; after, six joins (69.3 to 70.5 s), six kicks left out, no `tempBanClient`, all six spawned and were alive 3 min 34 s into the match with 22 targets down, and the scoreboard 3 min 16 s in lists three bots of each side beside the host, 70 points to 80, each bot with its kills and deaths. System Link, six bots, 150 s: the same 33 join, menu and spawn lines before and after; a private match with no bot, 130 s: the same 30 console lines and no kick before and after. `tests/bot_slot_test.cpp` (ctest `bot-slot`: no player is ever taken for a bot; 47 of 47 pass). **The other titles:** Modern Warfare 2 (`clientkick %i %s`, no `tempBanClient`) and World at War (the same `kick`, `sub_822399D8`) have scripts, read off their discs, with no such check, only a kick of a client that does not spawn in matchmaking games, so their bots are not met by it; Black Ops (`kick`, `sub_823038F0`, the same format) has the title's own bots from Combat Training, not `bots.cpp`'s, and its scripts could not be read (the fastfile's blocks are encrypted); Modern Warfare 3 has none of these strings and its scripts were not read. **Not shown:** the AYN Thor with the fix, a second player joining the LIVE private match, a Find Match this copy hosts (the same kick applies there and is left out the same way), and any run of the other four titles in a LIVE private match.

- **World at War's sea is water out to the horizon, and its surf is no longer blown out white by day (waw-recomp#1, the ocean; the shared renderer, seen on Windows).** Three faults, each pinned with a register trace and target dumps (`MW2_TRACE_CLEARS=2`, `MW2_DUMP_TARGETS`, `MW2_DUMP_RESOLVES`, `MW2_DEBUG_PS`). **A kill with nowhere to write.** A vector `kill` or predicate push whose instruction names no register for its result was left unbuilt with every other fully masked vector operation, though it still discards the pixel or sets the predicate: the title's compiler writes `clip()` and the test of an `if` so (Xenia keeps them, `changed_state`). The sea's pixel program (`680f607b`) jumps over its body past the water's fade distance and ends in `kill_gt c255.zzzz, r2.zzzz`; the pixels it was to discard were written black, a black band from the middle distance to the horizon (Semper Fi's beach at night, `setviewpos -10089 -19110 108 135 0`). **A Clear of a surface that is not whole tiles.** D3D's `Clear` of the 256x150 surface the sea's reflection is blended into is a depth-only rectangle over the tiles it covers whole (240x144 of it) and strips drawn in colour round them, a rectangle list in window coordinates with clipping off at a depth a rounding below nought (-3.7e-9). The rectangle cleared a colour image only where it covered all of it and the strips were clipped away, so that surface was never cleared: each frame was blended over the bloom of the frame before, which is drawn into the same surface, and the sea went white in daylight (Little Resistance's landing). The rectangle now clears the part of the image it covers (`ClearAliasedColour`), and a rectangle list in window coordinates drawn with the title's clipping off (`PA_CL_CLIP_CNTL`) has its depth clamped into the clip volume, as the console's is clamped to the viewport's range (`bindings::UnclippedProgram`). **The wide half of a clearing pair.** It was drawn into the surface with the lowest sample count of its row; World at War's scene is 2x at EDRAM tile 0 with pitch 1040, where its shadow maps' 1x surface of the same pitch also is, so the wide half went into the shadow maps' and the scene's own was cleared over its last 64 columns only (983,040 pixels of the 1x surface black, 38,400 of the scene's). It now goes where the half drawn just before it went. A run's report counts each of these, and what of them the rules before would not have done (`renderer: clears:` and the line after it); `tests/unwritten_acts_test.cpp` holds the translator's two rules, and `tools/xenos_isa.py` prints such a kill (it printed `nop`) and the constant-form scalar operations' real operands.

- **A draw costs the game's render thread about a tenth less (mw3-recomp#23: a Snapdragon 8 Elite held to 81 frames a second of 90 by that thread in Modern Warfare 3's Survival), with every frame the same bit for bit.** Sampled on an AYN Thor, the thread (the ring consumer) spent a draw's 1.7 µs in hash maps and memory walks its small tables were meant to spare it: sized for a few dozen shaders and textures, they overflowed in Survival's 670 shaders, 500 pipelines and few hundred textures. The tables are larger (a draw's shaders and pipeline, a texture slot's answer, a shader load); a texture is bound again without a lookup after a segment, a pool copy or a resolve where its image still has its names; the texture cache finds the images at a range of memory through a list for each 64 KB and not by asking all two thousand; a kept vertex window is tried where the last one from its megabyte was; a packet asks once whether a trace is on; and a draw's first index bytes are asked of memory when its packet is decoded (`MW2_INDEX_PREFETCH`, `MW2_VERIFY_TEXTURE_SPANS`; [docs/rendering.md](docs/rendering.md#what-a-draw-costs-and-what-was-cut), [docs/textures.md](docs/textures.md)). Proved the same: five recorded windows replayed by the build before and after on Windows, 1,100 frames signed alike (Modern Warfare 3's Survival and campaign, World at War, Black Ops III, Advanced Warfare), and the visualqa pass of Modern Warfare 3's three scenarios on the Thor with both. Measured on the Thor in Survival at a 90 limit, six runs of each: the thread's time a frame 8.6 to 9.4% less in seconds of the same number of draws (5.4 to 5.8 ms a frame before, 4.9 to 5.4 after; 7.3 to 7.6 before and 6.9 after in the heaviest seconds), 6% fewer processor cycles, the frame rate and the 1% low as they were (91, 75 to 78: the limit holds them). The aim was a fifth; the rest of a draw's cost is spread thin (the index stream 7%, the draw's state 5%, vertex data 5%, the textures the image pool moves 8%, the memory watch's protection changes 5%), listed in the doc for the next round. On Windows (an i9-14900KF, the two builds replaying each recorded window in adjacent pairs, six pairs a window, a quiet PC, the thread on a P-core): Modern Warfare 3 9.8% less a draw in Survival (0.583 to 0.525 µs) and 9.3% in the campaign, Advanced Warfare 10.0%, Black Ops III 5.6%, World at War 4.7%; a set on an E-core with the PC busy said the same but for World at War, unchanged there.
  After android's look-ahead reader (`MW2_MISS_LOOKAHEAD`) was merged into the branch (021dfed2, 3 December 2026; both had changed the command processor's shader loads): the merged builds sign the five windows' 1,100 frames as the builds before the merge did, and Modern Warfare 3's Survival costs a draw 8.7% less than android without the cuts (7.5 to 9.3 over the four of twelve adjacent pairs that other builds on the PC left alone on both sides, the thread on an E-core).

- **A stretch of the command stream can be recorded and played back without the title, to time the ring consumer on one input and to compare two builds' frames bit for bit (mw3-recomp#23; diagnostics builds, nothing drawn differently).** `MW2_RECORD_STREAM=<file>` keeps the ring's batches as the consumer took them and, before each, the pages of guest memory that changed since the one before (the register aperture, the image, the physical bank up to its high water mark and the blocks of the general heap the graphics chip was shown), with the two heaps' live blocks, the command processor's state and the image pool's copies. `MW2_REPLAY_STREAM=<file>` starts the runtime without the title and has the ring consumer execute the file `MW2_REPLAY_PASSES` times, each pass saying its thread's processor time in the stream, a frame and a draw; `MW2_FRAME_HASHES=<file>` writes what every finished frame's pixels sign as. Modern Warfare 3's Survival on Resistance on Windows, 150 frames from 110 s into a scripted run: 589,588 draws in a file of 1,005 MB; two replays by one build signed all 300 frames the same, and a pass after the first took the consumer 4.08 ms a frame, 1.04 microseconds a draw at the least of three (3.7 to 6.3 ms a frame across runs on a PC busy with other work, so builds are compared by the least of many passes). The cost of a draw is not cut by this: it is the tool for cutting it, and where the time goes is in [docs/rendering.md](docs/rendering.md#timing-the-ring-consumer). Since run with World at War, Black Ops III and Advanced Warfare on Windows and, the file recorded on Windows, by the Android app on an AYN Thor (a phone's replay does not sign the same frames twice while the app's scene follows the load).

- **A driver self-test that Android killed is no longer a driver that failed: the phone keeps its normal driver and the test is made again (a first start on the AYN Thor that came up on a fallback driver, 2 December 2026).** That first start after a fresh install wrote down `turnip-27.0.0-r2: fail: the test's process ended before it began`, `turnip-26.0.0-r8-k11mch1: fail: the driver crashed at making the device` and `system: fail: the driver crashed at vkCreateInstance` against three drivers that pass the test there, and ran the game on the project's API 29 Turnip, ranked fourth. Reproduced on the Thor with the head apps (`.hsf`, 394b9ff1) in 16 fresh installs: in three of them (one on a quiet phone, one during an `adb push` of 6 GB, one after a test's process was killed by hand) Android's low-memory killer was ending every process from adj 50 up (`lowmemorykiller: Kill ... reason: critical pressure and device is low on memory`, 85 to 269 kills in 14 to 34 seconds, 13 GB of memory "available": the 7.7 GB of game files just copied filled the page cache), and the test's process, a started service at adj 500, was killed three to six times in a row, at whatever step it had reached; the system's records (`ApplicationExitInfo`) said `LOW_MEMORY` for each and none left a tombstone. Every death was read as the driver's, so the app settled on whichever driver's test happened to live (ranks 90, 80 and 50) and stayed on it: verdicts are only forgotten when the app, the catalog or the system changes. One test's process killed by its PID (`kill -9`, the system's record `SIGNALED`, signal 9) did the same to Turnip v27.0.0-R2 alone. Now the launcher asks the system how the test's process ended (`DriverSelfTest.exitOf`, `endOf`): an end from outside (killed for memory, signal 9, force-stopped, swiped away, a permission or the package changed), and any end before the test wrote its first step, is **no verdict** (`NO VERDICT: the test's process was ended from outside at making the device (the system's record: killed for memory)`); a crash the system vouches for (`CRASH_NATIVE`, `CRASH`, an exit of its own) fails the driver at its step as before; where the system keeps no record (before Android 11) a death is held against the driver only when the test made straight after it dies at the same step. A test without a verdict is made once more at once; if that says nothing either, nothing is written against the driver, it stays the choice, untested, the drivers ranked after it are not tried in its place, the game starts on it, and the next start tests it again, three starts in a row at the most (`DriverAuto.test`, `DriverAuto.run`, `Prefs.driverUnsettled`). A frame that came out wrong is a verdict however the process ended, so the Mali gate asks as it did; the marker of the app's own ends (`SelfEnds`) is unchanged; Settings → Graphics driver says the test "did not finish" where it said "failed", in all 13 languages. On the Thor with a `.std` build of this, 8 fresh installs: every test killed by PID for eight seconds, one kill, one kill followed by the killer's own storm (224 kills, the second test `killed for memory` at making the device), the push twice (one storm of 164 kills, both tests killed for memory), the app force-stopped mid-test and started again, its task removed, and a quiet phone: every first start ran on Turnip v27.0.0-R2 and showed a picture, three of them "untested", and those three passed the test at their second start. `DriverSelfTestVerdictTest` (12 cases, the Thor's reports among them); the classification table and what was not shown on a phone (Android before 11, a driver that really crashes in the test) are in [docs/android.md](docs/android.md#a-test-that-was-ended-from-outside-is-not-a-verdict). **Not this change:** in 6 of 16 first runs of the game before it (and one second run) the screen stayed one colour for a minute on whatever driver the run was on, Turnip v27.0.0-R2 with a passed test included. That was not the driver's doing: the project's API 29 Turnip, which the original run was on, draws Ghosts' menu on the Adreno 740 in a quiet run forced onto it. Those runs are a hang inside the title, which has a fix of its own on a branch of its own. The catalog is unchanged.

- **Black Ops III: two Compatibility Packs under long file names are both used, not one (Discord C0240, C0228, C0244 and two in chat: "The required content has been added to your Active Downloads").** The runtime listed each package to the title under its file's name cut to 41 characters (the size of the title's `XCONTENT_DATA` file name) and took a name it had already listed for the same package. Packs copied with a long prefix before the hash (`Call of Duty - Black Ops 3 - <site>-4156091D-00000002-<hash>`) all began with the same 41 characters, so only the first one found was listed and the rest were dropped without a word: Add DLC listed Compatibility Packs 1 and 2 (it reads the headers), the log had one `content: mounted dlc1:` and no second one (a console's own names, a bare hash, were never affected: C0138 mounts both), and the title said that required content was added to its downloads. Run on the owner's four real packs under such a prefix (read only, names only changed): Compatibility Pack 2 kept the name, Pack 1, the Giant's package and a map pack were dropped; now they are `…apkvision.or`, `…apkvision.-2`, `-3` and `-4` (`runtime/kernel/content_names.h`; `tests/content_names_test.cpp` has the C0240 names and fails on the old rule). Only a file of the same name, the same package found twice, is left out. For Black Ops III the log now says `content: Compatibility Pack N could not be used: <why>` for a pack 1 or 2 the title is not given, and Add DLC, setup and the log's `map packs:` line name a listed pack the runtime would refuse, with the reason (`<name> is listed but could not be used: its file table cannot be read`, or `<file> ends past the end of the package`, from walking the file table and block chains as the runtime does: `StfsPackage.unreadable`, `StfsPackageTest`), and count it as missing. In all 13 languages. Not shown: a run of the game on a phone with packs under a prefixed name, before and after. Files that did not come from the player's own console are not supported; this only stops the app from losing a pack by its name.

- **A phone whose graphics chip cannot run the games is told at the app's first screen, before a disc image is copied and the game code built (Discord C0226, C0208, C0213, C0215; aw-recomp#25, bo3-recomp#5, mw3-recomp#44: Mali-G52 and G76, `refused: it lacks descriptor indexing`).** Seven or more players copied an 8.7 GB disc image and built the game code before the app said that the phone cannot run the game (C0226 built everything first); the driver self-test knew within seconds, and its answer went to a dialog behind the guided setup. Now the launcher runs that test on the phone's own driver when the app opens (`GraphicsPreflight`), before the setup's disc step (or an older app's install screen) can be entered, and shows one screen: the chip and the driver the phone has, the feature that is missing, that no setting or other graphics driver adds it, and that the games need a Snapdragon 865 or better, or a Mali-G57 or newer, with **Continue anyway** (nothing is hard-blocked on a wrong verdict; remembered for the app, catalogue and system build), **Share log** and **Close**; the verdict is in the log (`first-screen check: UNSUPPORTED: ...`, next to the usual `driver self-test of the phone's own driver [system]` line). It is shown only when no bundled or catalogue driver applies to the chip (every Adreno 6xx and 7xx has Turnip; no Mali has a driver the app chooses by itself) and the phone's own driver failed its test on a required feature (`this graphics chip or its driver lacks <feature>, which the renderer needs`: Vulkan 1.1, descriptor indexing, dynamic or non-uniform texture indexing, shader draw parameters, room for every texture in one set, seventeen interpolators). Not for a feature the renderer can do without (BC textures decoded, render passes), not for a frame drawn wrong (the driver choice and the gate keep that), and not for a test that gave no verdict (its process killed for memory, timed out, never started): those endings never read "lacks", and a test with no verdict is asked again at the next start, twice at the most. Merges with `selftest-no-verdict` (SelfTestDeath) with no second classification: the check reads the same result the self-test returns, and the reason it needs only exists on a verdict. A debug build's `options.txt` is now read in the self-test's process too (`DebugOptions`), so `MW2_TEST_REFUSE_DEVICE=1` shows the screen on a phone that has everything. New strings in all 13 languages. `GraphicsPreflightTest` (the A32's report, every required feature, optional features, no verdict, the catalogue's chips, the K56 with the device forced to refuse), `docs/android.md` (what the renderer asks of a device).

- **The build tools' install question that Android never shows is no longer a dead end: the setup says so and offers Try again, Open install settings and Install by hand, and carries on by itself when the tools are installed (aw-recomp#16 HyperOS, bo3-recomp#3 a TECNO KM7 on Android 15 after 444 s, aw-recomp#17).** The build stopped with "could not install the build tools: Android did not answer the install" and one button, Retry, which asked the same question the same way; players who installed `recomp-toolchain.apk` (release `toolchain-v3` of yassinsolim/mw3-recomp) by hand got through. Now, when the installer refused or nothing answered in 3 minutes, or Android's question has waited 90 seconds for the player (a question that no screen shows), the guided setup's build step (and Repair / rebuild's dialog) says that Android did not install the build tools, that on some phones its question never appears or can't be answered and that nothing is wrong with the disc or the files, with **TRY AGAIN** (Android's question again; a new session when that did not bring it up, or after a refusal the build again), **Open install settings** (this app's own "install unknown apps" switch) and **Install by hand** (the release's file in the browser), and two lines of steps: 1. tap Install by hand, the browser downloads recomp-toolchain.apk; 2. open the file, tap Install, come back, the build carries on by itself. Whenever the app comes back to the front (and twice a second on the setup screen) it looks for the package; when it is installed the leftover question and refusal are dropped and the build starts again. The HyperOS resume (`SetupResume`) is unchanged. A download that did not come keeps its sentence about the connection. New strings in all 13 languages. `ToolsHelpTest` (the states, the buttons, a TECNO and a HyperOS walk-through), `docs/android.md` (the guided setup).

- **Ghosts no longer stops on a black screen about a second into some starts, and a start that stops inside the game is no longer put to the player as the graphics driver's (the AYN Thor, 3 December 2026: with the head apps 6 of 18 first starts after a fresh install and 6 of 45 later ones stopped; with the change none of 31 and none of 79).** The presenter was never stuck: the game's layer got a frame every 8.3 ms all through such a run (`dumpsys SurfaceFlinger --latency`), black with the title's draws in it. Three of the title's threads waited for each other: the main thread, in the menus' Lua and inside the menus' critical section, for the database thread to load a material; the database thread, at its yield, for the event by which the job worker on the console's hardware thread 1 holds the threads that share that hardware thread while it has work; and that worker, in the Lua menus' garbage collection, for the menus' critical section. A phone gives each of them a core, so the hold shares nothing, and it guards no data, so its reset is now left out (`runtime/processor_share.h`, `NtClearEvent`; Modern Warfare 3, Ghosts and Advanced Warfare have the hold; `MW2_SHARE_PROCESSOR=1` takes it as before). A debug build's `MW2_DEBUG_LUI_JOB_HOLD=250` loses the race on demand: with the hold taken 9 of 9 starts of Ghosts' multiplayer stopped (a thread dump of one has the same three waits), with the change none of 10. The first-frames watch now reads how long ago the title last gave a sign of life (`runtime/title_pulse.h`: its main thread asking for a controller, a fastfile read, a draw that asks for a new pipeline): a minute of one colour from a title without one for 30 seconds is said as "The game has stopped" (Start again, Keep waiting, Share log; 13 languages), with a `title:` line in the log and nothing written against the driver; it can only take the driver question's place. Shown on the Thor on three forced stops of a fresh install: the driver's verdict untouched, the next start a picture on the same driver, Start again starting the run again. In play nothing moved: Ghosts' campaign, Modern Warfare 3's campaign and multiplayer and Advanced Warfare's campaign and multiplayer keep the head's rate at 120 Hz (118.0 to 118.8 frames a second), its share of frames on time and its level load times (within 0.1 s), each with the hold's line in its log, and five first starts of Modern Warfare 3 after a fresh install showed a picture. The stop was seen before the change on a Retroid Pocket Flip 2 as well (1 of 5 first starts); the change itself has run on the Thor only, in debug builds, and no executable but Ghosts' multiplayer has ever been seen to stop. `title-pulse` and `processor-share` (ctest), `FrameWatchTest`; the tables and what is not shown: [android.md](docs/android.md#a-start-that-stops-inside-the-title-runtimeprocessor_shareh-runtimetitle_pulseh).

- **Chain-link fences, grass and tree tops are see-through again on a Mali at driver r38 to r44, not grey wires over black cells (mw2-recomp#2, a Galaxy A35, Mali-G68 r38p1, Modern Warfare 2 0.1.19); the cure is the pipeline-bind rule of 1 December, which no released Modern Warfare 2 has, and the driver self-test now asks the driver.** The cause is Arm's erratum 3809538 ("Dynamic render state incorrectly inherited on pipeline change", drivers r38p0 to r44p0, fixed in r44p1): the title's depth prepass draws its solid surfaces for depth alone and then its cutouts with their own pixel program, the colour masked and the alpha test on, all under one depth state, so the renderer set nothing between the two binds; the driver wrote a cutout's depth as it had the solid draw's, where the program discards as well, and nothing behind a fence's cells could be drawn in the colour pass (they keep the scene's clear colour, black). The renderer has set the tests again after every bind on a Mali since acca70d1 (`MW2_STATE_AFTER_BIND`, `bind_state.h`, made for Black Ops III's map); Modern Warfare 2 0.1.19 (4187fc8) and the 0.1.20 draft (4471772) were built before it (neither `libmw2.so` holds the switch's name). On the K56 (Mali-G57, r41p0, inside the erratum) in `so_killspree_favela`, the player's yard, settled pipeline cache: with `MW2_STATE_AFTER_BIND=0` the fences are filled in black in 11 of 16 looks at four views (the same view black and right within one run, as the player wrote), with the rule in none of 16, and without it under static pipeline state (`MW2_FORCE_LEGACY_RENDERING=1`) in none of 4; `MW2_TEST_MASKED_TEST_LOST=1` (the alpha test of colour-masked draws passed everywhere, a diagnostics switch added here) leaves the same pixels on the K56 and on a GeForce. New: on Arm's own driver with the tests dynamic, the self-test's frame draws a cutout after a pipeline bind with the tests left as they were and set again, and the launcher's log says what came of each (`the depth tests after a pipeline bind (a cutout's discard): left as they were: lost (#FF0000, #FF0000); set again: kept (#00FFFF, #FF0000)` on the K56's r41p0 and on Unisoc's r40p0, `kept` twice on Unisoc's r49p1, not asked of r32p0/r34p0 or of any other vendor's driver); it fails no test. Not tried on a Mali-G68 or on r38p1 itself: the player's next log will carry that line. `docs/rendering.md` (a draw), `docs/android.md` (Mali, the self-test), `docs/switches.md`; `tests/selftest_shaders_test.cpp`, `FrameWatchTest`.

- **Modern Warfare 3, Hunter Killer: a swipe steers the underwater vehicle by its own angle (mw3-recomp#31, "the right side does nothing").** The level's script (`ny_harbor_code_sdv.gsc`, read with `MW2_SCRIPT_DUMP`) sets `vehSubmarineControls 2` and holds the camera to the vehicle's nose (`vehCam_yawClamp`/`vehCam_pitchClamp` 0.1): the left stick is the throttle and the vehicle turns by the right stick's rate alone, so an angle added to the view is taken back the frame after. With a finger's turn an angle only (the published build) a swipe did nothing; with the finger's speed on the stick too (89ed0085) the vehicle turned for as long as the finger moved, whatever the distance: on the Flip 2 a flick of 36.7 degrees turned it 4.6, the same 36.7 dragged over 2 s turned it 83.9. What a scene takes back of a turn is now owed to the stick until the scene has turned by it (`mouse_look::OwedStick`, `T_AIM_TURN_OWED`, Modern Warfare 3's campaign only; a finger, the gyroscope and the Windows mouse alike). Flip 2, 60 FPS, real touches: 36.7 asked turned 36.6 as a flick and 36.7 over 2 s, 73.3 turned 73.2, 18.3 up pitched 18.1, 8.3 turned 9.7, and 36.7 with the left stick held forward turned 38.1 (1.6 before); the vehicle follows at its own 33 degrees a second. The Flip's own right stick turns it 30.9 degrees for a second at 76% in both builds. **Fire and the other buttons are the level's doing, not the port's:** the script puts the weapons away at the level's start (`disableweapons`) and gives them back on the submarine's deck, and turns jumping, crouching and sprinting off, so Fire, Aim, the grenades and melee do nothing in the vehicle with a controller either (tried with the Flip's own); every on-screen button reaches the title there (new `buttons:` and `stick: rx` lines of `MW2_TRACE_LOOK`). The ride's one button is Use (X), held beside the submarine to plant the mine. Unchanged: free look in Black Tuesday and in Modern Warfare 2's S.S.D.D. (`tools/touch_look.py` on the Flip: 25.96 degrees for 25.96 asked in every 2 cm swipe, nothing left over, no turn owed). On Windows `MW2_TOUCH_LOOK=1` now takes the place of the mouse's own angle where there is one, so the phones' path can be tried in Modern Warfare 2 and 3 and World at War. **The mine at the ride's end is planted with the touch controls** (Flip 2, `394b9ff1`, the level's `plant_mine_on_sub` start point, every touch a real one on the panel, made by a script): the on-screen left stick held forward and some twenty swipes brought the vehicle beside the submarine some 19 s into the chase, which the level fails at 39.8 s, the game's hint came up and the on-screen X planted the mine, five times in five (three steered by the level script's own figures, drawn by a test mod; two with no mod in the game), and the on-screen Fire emptied a magazine on the submarine's deck afterwards. The hint is up only in a box beside the submarine's mine (from 9.1 m behind it to 3 m ahead, up to 9.1 m to the submarine's right, 1.8 m above or below, the nose within 45 degrees of the submarine's heading); X is read only there, and one 0.05 s frame of it is enough. Not tried: the gyroscope in the vehicle, and the ride between the tunnel and the submarine (the contact mines) by touch ([docs/android.md](docs/android.md#looking-by-touch)).

- **The driver self-test makes a swapchain, so a catalogue or custom driver that draws and cannot show a picture fails it; the phone's own driver is never failed by it (PanVK 26.3.1 on a Mali-G57, G52, G76, G77 and G68: mw2-recomp#2, mw3 #44, aw #25, waw #4, Discord C0208).** The test drew one frame off screen and read it back; PanVK 26.3.1 draws it right and then cannot make the swapchain for the screen (`vkCreateSwapchainKHR failed (-1000072003)`, `VK_ERROR_INVALID_EXTERNAL_HANDLE`: the window's buffers), so the app called it good, a player chose it, and the game showed nothing. Reproduced on the project's K56 (Mali-G57 MC1, r41p0, MW3 0.1.7): the test passed, the run logged the same line and "nothing will be shown". The test now makes a surface and a swapchain as the presenter makes them (`MakeSwapchain`, selftest.cpp: the surface formats, three images, one taken from it) on a window of an `ImageReader` the test's process opens (`DriverTestService`), and writes `drawing=pass` before it and `swapchain=pass` or `swapchain=fail:<the vkCreateSwapchainKHR result>` after it (`stage=swapchain` before a process that dies there). The window is not the game's `SurfaceView`, so the verdict depends on whose driver it is (`DriverSelfTest.settle`): a driver the player chose or the catalogue offers is failed on it, with the Vulkan result in the reason; the phone's own driver that drew the frame right is not, whether the swapchain stage failed, crashed or hung: the game starts, and the log line and the report keep the failure. With it, on the K56: PanVK 26.3.1 `FAILED: the driver would not make a swapchain for the screen (vkCreateSwapchainKHR failed (-1000072003))` and the game is not started on it, the phone's own driver (r41p0) and faux123's PanVK v1.1.9 still pass. The catalogue also marks PanVK 26.3.1 `broken` for Mali-G52 to G77 (the chips it was seen to fail on), so it is not on the Graphics driver list there. Not shown: that the `ImageReader` window fails on a G52, G76 or G77 as the game's surface did (only the K56, a G57, was run).

- **A level's pipelines being built are no longer logged as a hang; and a look-ahead for a Mali's first visit, measured on the K56 and left off.** The hang monitor (`runtime/crash.cpp`) called a ring batch of four seconds a hang unless the consumer was inside a pipeline build at the moment it looked. A Mali's first visit stands still for its pipelines one after another, and a look that fell between two of them wrote `HANG DETECTED: GPU ring batch running for 4704 ms`, the stage `Draw_TexturesFor` and every thread's stack into the log a player shares; the stage was also written by the threads that build pipelines beside the consumer, so it named whichever wrote last. The time the consumer stood still for pipelines in the batch is now counted (`vk::renderer::StoodForPipelines`) and taken off: a hang is four seconds of anything else (`runtime/gpu/batch_watch.h`, ctest `batch-watch`), such a batch is logged as `Pipelines being built: this ring batch has run N ms, M ms of it stood still for K pipelines`, the wait for a worker's pipeline has a stage of its own (`Draw_EnsurePipeline_WaitForWorker`), and only the consumer names the stage (twelve K56 runs: no `HANG DETECTED`, the holds logged as pipelines being built). New and off unless asked: `MW2_MISS_LOOKAHEAD=1` reads the command stream on from a draw whose pipeline is not built, without running it, and gives the pipelines the draws after it will ask for to the compile threads at once and in the frame's order (`gpu::detail::LookAhead`, `vk::renderer::Foresee`), so that with `MW2_ONE_PIPELINE_CREATION=0` and `MW2_COMPILE_THREADS=<n>` a frame's forty new pipelines are built side by side instead of one wait after another, the consumer building too while it stands still (`MW2_MISS_HELP`); `MW2_PIPELINE_NO_OPT=1` asks the driver not to optimise and `MW2_PIPELINE_DELAY_MS` slows a fast machine's compiles, for measuring. The reader is checked against the consumer on streams the test builds (`gpu_command_processor_test`: indirect buffers, predicated packets, shader loads, a ring that wraps and is written while the consumer stands in a draw). **Measured on the K56** (Mali-G57, driver r41p0, caches emptied, the same scripts): with the look-ahead and six threads a Black Ops III bots match stood still for pipelines 13.3 and 18.5 s against 20.6 s, its longest world frame 8.6 and 9.8 s against 15.3 s; World at War's Semper Fi 4.5 s against 11.2 s and 5.0 s against 9.4 s; it named 295, 330 and 115 pipelines and every one was drawn with; no black model, no crash in eight runs. Six threads build twice as many pipelines a second as one on that chip, not six times (two fast cores; 10.1 against 5.1 a second), so the hold is halved at best, and a second creation thread crashed a Mali at driver r49p1: it stays off. With the level's list known beforehand (the recorded list kept and the driver's cache emptied, every pipeline compiled anew during the menus and the load) the longest world frame was 0.6 s and 1.2 s and nothing waited in the visit: lists per level, shipped or fetched, built during the load, are the step that takes the hold away, and are not built ([docs/android.md](docs/android.md#a-first-visit-on-a-mali)).

- **World at War's palms and banana plants are leaves with the sky between them, not white blobs with a glow (PC) or black outlines (a Flip 2) (waw-recomp#1).** The depth prepass of those cards (vertex program `07713512`, pixel program `ac8ad35c`) is a colour+depth draw with every colour channel masked and the alpha test off, and its program cuts the leaves out itself: a `kill_gt` on the texture's alpha less a constant, in an instruction that names no register. That kill was not built (the entry above), so the prepass wrote the depth of the whole card; the sky, drawn after it at depth 0 under GEQUAL, could not draw where a card has no leaf (`MW2_ONLY_SHADER` on the prepass, the sky and the final copy: solid card-shaped silhouettes in front of the sky), and those pixels kept what the surface held: black where the title's clear reached it (the Flip, whose scene is 880 wide), and white with a halo on the PC, where it did not (the entry above) and what the passes after the scene add piled up frame on frame. With the kill built the palms are right under the state the title sets. The rule first written for this, the title's left-over alpha function applied to such a draw though its alpha test was off, is taken out again: it tested a second time what the program discards (the same palms with it and without it, Semper Fi at night at `setviewpos -10089 -19110 108 225 0` and Little Resistance's landing). Xenia's pictures of the same scenes have the sky between the fronds. Diagnostics from the hunt: `MW2_DEBUG_PS`, `MW2_TRACE_CLEARS`, `MW2_TRACE_CC`, `MW2_TRACE_REGS`, and `em=`, `ci=`, `ar=` and the fetch dwords in the flash draw list.

- **Black Ops: a finger's swipe turns the view by its own angle, as in the other ports (bo1-recomp#2, "Camera swipe").** Black Ops had no hook on the title's view either, so its touch look drove the right stick and how far a swipe turned depended on the title's dead zone, acceleration and turn-rate cap. `AimAssist_UpdateGamePadInput` was found in both executables by the shape that found World at War's: the campaign's `sub_82139268` (called by `CL_GamepadMove`, `sub_823EBC58`) and the multiplayer's `sub_82167BD8` (`sub_8224A648`); the angles are at +4 and +16 of its input, the local client at +44, and the sight's zoom factor is the field of view's word at +172 of the aim state (`runtime/title.h`). The campaign has a second way to the view's angles, `sub_82138A00` (a dvar and the client's word at +40 choose it), which Dead Ops Arcade takes; it is hooked too, and is handed the stick at rest while the stick is a finger's turn, or it would turn the view by it a second time. In the campaign and Zombies a finger's turn is on the right stick as well (`T_AimAssist_TurnByStick`, `sub_82137E68`, the stick's axes at +8 and +20), as in Ghosts' and Modern Warfare 3's campaigns, for a scene that reads the stick (the script table has `getnormalizedcameramovement`; Dead Ops Arcade is the scene to try, and what was and was not shown is in `docs/BO1-BRINGUP.md`, open item 7). The Sensitivity option is a dvar here, not the controller's settings, so the Windows mouse is still the stick; `MW2_TOUCH_LOOK=1` now works in every hooked executable (it was Advanced Warfare's campaign alone) and gives a PC the phones' path. On an AYN Thor (Adreno 740) a 2 cm swipe turned the view 26.04 degrees of the 26.04 asked, whether it took 2 seconds, 0.3 or 0.06, in Operation 40, Kino der Toten and a Nuketown match with bots; 1 cm turned 12.98 and 0.1 cm 1.34. On Windows the scripted turns turned the campaign's view exactly (1000 counts 110.0000 degrees, 300 counts 33.0000, nothing added by the title) and in a sight (zoom 0.5713) the same counts turned 62.8454 and 18.8533 degrees.

- **World at War: a finger's swipe turns the view by its own angle, as in the other four ports (waw-recomp#2, a Xiaomi 15).** World at War had no hook on the title's view, so its touch look still drove the right stick (the older swipe: the title's dead zone, its acceleration and its turn-rate cap decided how far a swipe turned). The title's `AimAssist_UpdateGamePadInput` was found in both executables by its shape (no run of Call of Duty 4's instructions matches it): the campaign's `sub_820D24D0` (called by `CL_GamepadMove`, `sub_822C8CF0`; the aim assist states at `824BDA10`, 3644 bytes a client) and the multiplayer's `sub_821252A8` (`sub_821ADF78`; `8249E190`), with Call of Duty 4's input and output (`runtime/title.h`). The two functions that give the Sensitivity option are entered too (`T_CL_ControllerOf`, `T_Gamepad_Settings`), so the Windows mouse is an angle in World at War as in Modern Warfare 2 and 3. Measured on the Retroid Pocket Flip 2 (`tools/touch_look.py`, 60 FPS) in Semper Fi, Nazi Zombies and a Dome match: 2 cm of glass turned 25.96 degrees (asked 25.96) in 2 s, in 0.3 s and in 0.06 s, either way; 1 cm 13.02; 1 mm over a second 1.28; ten swipes there and back and ten seconds untouched left 0.000; aiming at 50% turned 11.76 of 12.98 asked at the pistol's zoom 0.9063 (9.50 at Dome's 0.732); a movement waited 17 to 27 ms for the view. On Windows (`MW2_TRACE_LOOK=1`, `turn<dx>/<dy>`): 1000 counts turned 110.0000 degrees and 300 counts 33.0000 in Dome, and 109.2 and 32.7 in Nazi Zombies. `T_AimAssist_TurnByStick` is not entered: the title's scripts have no builtin that reads the right stick (`getnormalizedcameramovement` is not in its table) and a turret's or a vehicle's view is the view's angles, which the hook feeds (no such scene was played). Black Ops has the same function and is hooked in the entry above.

- **The shaders counter never shows more than 100%, and reaches 100% when the warm-up is done (Discord C0137, aw-recomp#4 and #9).** A player's Advanced Warfare screenshot read `Shaders: 712 / 703 (101%)` (and Modern Warfare 2 `301 / 301 (100%)`), and `shader 99%` stood in the one-line counter at 60 frames a second for a whole run, after an update over an older install. The total counted what was put on the warm-up's queues and the done count what a worker compiled plus, stored over it, what was built before the first frame; an item a worker found built already (a draw's twin of a queued pipeline), being built by another thread, whose shaders an older version's list named and this build lacks, or that the driver refused, was queued and never counted. `runtime/gpu/vulkan/warmup_progress.h` counts both sides in items, finishing each on every way out of the worker's turn; `ShaderProgress.kt` holds what the app shows to done never above the total and 100% only when done is the total. `tests/warmup_progress_test.cpp` and `ShaderProgressTest` cover more done than counted, a list an older version wrote, and totals that change mid-run; not seen on a phone. `docs/android.md`, "The counter".

- **A black screen is no longer called a picture, and a driver whose self-test failed is no longer written down as good (Discord C0138, Black Ops III 0.1.3, a Mali-G57 MC2 at r32p1).** The player's log said "the run's first frames are a picture [panvk-kbase-27.0.0-r10-jimvulkan] (28 looks judged: 21 one colour, 0 speckle)" over a black screen, and `driver self-test system: FAILED: the green texture came out #000000` beside `driver result system: good`. The runtime's look was one colour only when every sample matched the first, so six looks of 998 samples in a thousand black with a handful lit counted as a picture; a look is now one colour from 990 per thousand (`FrameWatch.ONE_COLOUR`, `picture_probe.h` `kOneColour`), and six pictures in a row do not settle a run in which more than half the looks were one colour. The first-frames verdict also wrote "good" over the self-test's failure, which let the launcher's gate ("This phone's graphics driver can't run the game yet") through for good: a failure now stays (`DriverGate.afterFirstFrames`, `Prefs.noteDriverPicture`) and the gate asks until the driver passes a test again or the player says the picture is fine; **Try anyway** works as before. `FrameWatchTest` and `DriverGateTest` run the log's numbers; the Thor's and Flip 2's own starts are still called a picture after 7 to 9 looks. Not tried on a phone. `docs/android.md`, "The watch over a run's first frames".
- **Xbox 360 achievements in all eight ports, kept on the machine and shown over the game ([docs/achievements.md](docs/achievements.md)).** The title's `XUserWriteAchievements` (XGI message `0x000B0008`, `{count, list of {user, id}}`) is recorded once, with its Windows FILETIME, in the game folder's `achievements/<TitleID>.toml` (rexglue's and PortZone's format), written whole before the title is told, so a run killed at once keeps it; `names.toml` and `<id>.png` list every achievement with its texts in each language of the title's own SPA (found by title ID in the XEX, `kernel::Spa`, for every title). A popup (the picture, `<G>G - <name>`, 4 s, fading, queued) is drawn over the top of the game's picture on Windows with the system fonts, and by the app on Android. The log says `achievement: <id> <name> <G>G unlocked` or `already earned`. Windows builds of all eight titles boot and write their lists; a real unlock was seen in Modern Warfare 3.
- **Achievements on Android: the popup, a chime, the Achievements screen and two settings (all titles; the runtime keeps them, see the entries for it).** When a title earns an achievement the app draws a box (icon, "Achievement unlocked", the gamerscore, the name) with Android's own text layout, so every one of the 13 languages is right, Arabic mirrored, and the presenter lays it over the top of the game's picture for four seconds (`AchievementToast`, `NativeBridge.nativeShowToast`); a short two-note chime the app makes itself plays with it (`AchievementChime`, no recording). Settings, Graphics: *Achievement popups* and *Achievement sound*, on by default; the unlock is recorded whichever is off. The launcher's *Achievements* entry (beside Settings and Log) and a page of the game's menu list the game's achievements from its folder's `achievements/` (`names.toml`, `<TitleID>.toml`, the icons; both unlock forms PortZone reads): "N of M · X of Y G", earned first and the newest first, locked ones dimmed, secret ones as "Secret achievement" until earned, "Start the game once to list its achievements." before the game has written `names.toml`. A debug build's `MW2_ACH_TEST=<id>@<seconds>` gives ids for trying it. `AchievementsTest` and `AchievementToastTest` (Robolectric, native graphics), strings in the 13 languages.

- **The game folder's `.env` on Android takes diagnostic and experiment switches, not only Turnip's variables (tips in mw3-recomp#38 and bo1-recomp#1 named it).** Tips asked players to put `MW2_PIXEL_RECORDS=subgroup`, `MW2_PIXEL_UNIFORMS=0` and `MW2_TRACE_LOOK=1` in `.../files/game/.env`, and the app never read that file for `MW2_` switches (only for `FD_`/`TU_`/`IR3_`/`MESA_`, since mw3-recomp#32). `settings::LoadDiagnosticSwitches` now takes `MW2_TRACE_*`, `MW2_PIXEL_*`, `MW2_DEBUG_*`, `MW2_DUMP_*`, `MW2_TIME_*`, `MW2_COUNT_*` and a named list of reports and renderer experiments (`settings::IsDiagnosticSwitch`) from it, and no setting of the app (`MW2_SHADOWS`, `MW2_FPS_LIMIT`, `MW2_NO_AUDIO`, ... stay the app's), so a `.env` copied from a PC build cannot override what the player chose; a switch the app sets itself keeps its value. Each one taken is in the log (`settings: the game folder's .env gave the run ...`) and in the shared report (`switches from .env: ...`). `docs/android.md` and `docs/switches.md` said `MW2_SHADOWS=1` in `.env` keeps the sun's shadows on Android and that `.env` passes `MW2_` switches there; both now say what is true. `tests/driver_variables_test.cpp` covers the allowlist.

- **A first start on a driver nothing is known of waits for the app's test of it, and the log says how near the texture set's end a level comes (proof of the r32p1 fix on the K56).** Run for the first time on a Mali r34p0 driver (the K56 with Unisoc's firmware driver, loaded through the custom-driver path), the game drew black although the test passed "drawn the smaller-set way": with "Start the game when the app opens" the run was started in `onResume` before `considerDriver` had begun, `gateOnDriver` waited only for a pass already running, and the run read `Prefs.driverForms` before the test had stored the form (no `a texture set of 32768 images` line, black from the first frame; the second start was right). `gateOnDriver` now waits for the first pass too (`driverPassDone`). K56 (Mali-G57), Modern Warfare 3 Black Tuesday and Advanced Warfare `df_baghdad` on r34p0 (Unisoc r34p0-01eac0) and MW3 on r32p0: first start after the test, game.log `vulkan: a texture set of 32768 images, not 65536` and the game drawn; the same driver with the stored form removed draws black (mean brightness 0.0-0.4 of 255) in every frame; the K56's own r41p0 passes the usual way, runs no variants, stores no form and draws with 65,536. Is 32,768 enough? The texture cache now logs `textures: N image slots in use of M (the highest id so far)` at each 1,024 to 8,192 and each 4,096 after, and the run's report ends with `N image slots at most in use`, `0 textures refused because the set was full` (the first refusal is logged too): Black Tuesday 1,583-1,684, Survival (Dome) 886 (150 s), AW `df_baghdad` 1,833 and Riot (team deathmatch) 1,242, AW on r34p0 1,760, so the peak is under 6% of 32,768 in 2-4 minute runs; nothing was refused.
- **PanVK 27.0.0 is now really off the Mali-G57's Graphics driver list.** The `broken` report added for the G57 (9e639ebb) took the driver out of the app's own choice (`DriverCatalog.ranked`, `DriverRescue`) but not out of Settings > Graphics driver, which listed every driver that fits the chip: on the K56 at e22feba8 it still offered "PanVK Mali 27.0.0 r10" beside 26.3.1, so a player could install the driver that draws Advanced Warfare grey. The list is now `DriverCatalog.listed` (fits the chip and the Android version, less any a report calls broken for this chip and game); other Malis still list both PanVKs. K56 (Mali-G57 r41p0): the screen shows the phone's own driver and PanVK 26.3.1 only; `DriverCatalogTest` 14/14 with the new case `aDriverCalledBrokenOnTheChipIsNotOnThePlayersList`.
- **Mali phones at driver r32p1 draw the game: the texture set is 32,768 images long where the driver's test says the 65,536 read as black (Discord C0127, C0130, C0132, C0136; mw3-recomp#42, aw-recomp#2 #24, bo3-recomp#2).** Arm's Mali drivers r32p0 to r34p0 sample zero out of an array of 65,535 or more images and draw out of one of 49,152 or fewer, whatever else is changed (reproduced on the K56 with the r32p1 driver of a Dimensity 700's firmware and Unisoc's r32p0 and r34p0; r40p0 and r41p0 draw both). The self-test draws its frame a sixth way, `smaller-set`; where only that way is right the test passes "drawn the smaller-set way", the launcher keeps it (`Prefs.driverForms`) and gives the run `MW2_DRIVER_FORM=smaller-set`, and the renderer, the texture cache and the translated shaders use 32,768 (`vk::pipeline::ImageCount`). A driver that passes the usual way, every Adreno and every newer Mali, is unchanged.
- **Advanced Warfare's left forearm is drawn on a Mali (Throttle on the K56, Mali-G57 r41p0): no new code, the Black Ops III map fix after a pipeline bind (`MW2_STATE_AFTER_BIND`, acca70d1) already did it.** In `df_baghdad` the first-person view model had the wrist ring and a dark sliver where the PC build draws the khaki sleeve and the glove (the weapon was right). At `5a763b33` the arm is there, with the first-visit budget on or off (`MW2_MISS_SHARE_PCT=0`) and a cold pipeline cache; the same build with `MW2_STATE_AFTER_BIND=0` loses it again, as the picture of b1742917 did. So it was the driver not keeping the depth and stencil tests (and the rest of `bind_state.h`) across a bind, not the first-visit budget; skinning and culling were not at fault. `docs/rendering.md#a-draw`.
- **Black Ops III's multiplayer map is drawn whole on a Mali: the world is no longer missing, with the sky, a far mountain and a flat water plane showing through (a Skyth K56, Mali-G57 MC1, the phone's own driver r41p0, Combine, a Team Deathmatch with bots; `MW2_STATE_AFTER_BIND`, acca70d1).** Up to v0.1.3 most of a multiplayer map was not drawn on that phone: its driver does not keep the extended dynamic depth and stencil test state across `vkCmdBindPipeline`, the renderer sent it only where `RB_DEPTHCONTROL` changed, and so the world, drawn where the weapon's stencil bit is clear (`RB_STENCILREFMASK` 00008000, EQUAL), failed its stencil test everywhere after a pipeline change. K56 ladder (bots Team Deathmatch on Combine): `MW2_NO_STENCIL_TEST=1` drew the map over the weapon; the state again at every draw, after every bind, or the depth and stencil tests alone after every bind drew it with the weapon in front of it; the stencil reference and masks alone after binds, or everything at every rendering instance, did not. The rule (`runtime/gpu/vulkan/bind_state.h`, a Mali's default, `MW2_STATE_AFTER_BIND=0|1` for any chip, applied in `DrawInSlot`): the draw that binds a pipeline sets the depth and stencil tests, the stencil reference and masks, culling and depth bias again; elsewhere the commands are what they were. `MW2_NO_STENCIL_TEST=1` (diagnostics) stays beside `MW2_NO_DEPTH_TEST`. With the rule the whole map draws with the weapon in front of it and a bots Team Deathmatch on Combine runs at 16.0 FPS (1% low 6.1; the graphics chip about 62 ms a frame with the scene already at 42% of its size); the same build with `MW2_STATE_AFTER_BIND=0` ran at 18.7 FPS (51 ms) with the map missing. Shadows of Evil and the Best looking preset were not measured on it. The same rule is what mends Modern Warfare 2's fences on a Mali at driver r38 to r44 and Advanced Warfare's left forearm (the entries named for them). `tests/bind_state_test.cpp` (it fails 6 checks with the rule taken out), `docs/rendering.md#a-draw`, `docs/switches.md`, `docs/android.md`, `README-BO3.md`.
- **Mesa variables for Turnip from the game folder's `.env` (mw3-recomp#32, a Poco F6 Pro's garbled picture).** An app's process is started by the system, so a player could not give Turnip an `FD_DEV_FEATURES` or a `TU_DEBUG`; only a debug build's `options.txt` could. The game folder's `.env` now takes lines of `FD_`, `TU_`, `IR3_` and `MESA_` variables (and no others: not the runtime's `MW2_` switches, not `LD_PRELOAD`), set before the driver is opened; the log says `settings: the game folder's .env gave the graphics driver ...` and `driver: the environment Turnip is opened in holds ...`, and the shared performance report has `driver variables: ...`. Meant for `FD_DEV_FEATURES=enable_tp_ubwc_flag_hint=1`, which the player says clears the garble in emulators; **not on by default**. AYN Thor (Adreno 740, Android 13, Turnip 27.0.0-R2), Black Tuesday, 137 s of play, two runs each: 118.7 and 119.1 frames a second without the line, 119.1 and 119.3 with it, the same picture; Mesa logs `Invalid feature` for a made-up name beside it, so the variable is read in the game's process (a name Turnip does not know aborts the game at start). The garble itself was not reproduced and the variable cannot affect the phone's own driver, which the player says garbles too ([android.md](docs/android.md#mesa-variables-for-turnip-the-game-folders-env)). `tests/driver_variables_test.cpp`.

- **A title update that is not the one the app needs is said so, with its number and the file to use, and the disc is no longer blamed for it.** Black Ops III's setup said "This title update does not apply to this disc's default.xex" to players whose disc was the supported one byte for byte and whose update was another (Discord C0116, C0119; one had "title 8"). A package says which update it is in its own header (`PackageCheck`, the version the console writes at 0x358; title update 5 says 5), so Add DLC and setup now read it first and refuse another number with "<name> is title update 8, but this app needs title update 5 (the file named tu00000005_00000000)" (`UpdateNeeds`); a package already in the dlc folder is told the same way and the setup asks for the update again. A game that needs none (Modern Warfare 2 and 3, Call of Duty 4, World at War, Black Ops, Ghosts) says so when one is added, and Advanced Warfare, whose two pressings' packages cannot be told apart by that number, names title update 17 and its files after a failure. The build's own reason is shown on the setup's screen for this failure; "This isn't the supported disc" still leads only when the disc's SHA-256 differs. `UpdateNeedsTest`, `PackageCheckTest`, five new sentences in 14 languages.
- **A Modern Warfare 2 disc of another executable version says what that means.** The app said "executable version 14 and this app supports version 10 (another region, edition or pressing of the disc)" (Discord C0109 follow-up). A version above the one the app takes is now told as a later build (a later pressing or reissue of the disc, or an image with a title update merged in), a version below it as an earlier one, and each says that the app takes only the supported release (USA/Europe, for Modern Warfare 2 the disc's own 1.0.557) and to pick an image of that disc; the other games' discs are told the same way. `DiscRefusalTest`, two new sentences in 14 languages.
- **Setup carries on after HyperOS ends the app when the install permission changes.** On a Poco X8 Pro, allowing installs from the app made the system end it (`[KILL UID] REQUEST_INSTALL_PACKAGES changed.`, a force stop from `com.miui.securitycenter`), and the question about the build tools never came back (aw-recomp#16). The question was kept in the ended process alone. `SetupResume` now keeps past a kill that a question was put, by which process, at which setup step and whether the app was allowed then; at the next start of a screen of the setup, a question left by a process that is gone, with the build tools still not installed, makes the build wanted again and asks again (the permission is checked and logged), and the answer of a session the new one abandoned is no longer taken for the new session's answer, which had taken its question away (`ToolchainInstall.isCurrent`). Not tried on HyperOS ([INFERENCE]: the kill is in the player's log; the cause of the missing question is read from the code). `SetupResumeTest`.
- **Digital L2 and R2 are triggers (Retroid Pocket 5, bo1-recomp#1).** `GamepadInput` read only the analog trigger axes, so a pad whose triggers are switches (`KEYCODE_BUTTON_L2` / `KEYCODE_BUTTON_R2`) had working bumpers and dead triggers. A trigger key is now a full press (255) until it comes up, in every title; the analog path is unchanged, a pad that sends both gives the larger value, and a held key is not let go by the axis report of 0 that every stick movement carries (`PadTriggers`, `PadTriggersTest`). Not tried on a Retroid Pocket 5.

- **The gyroscope looked up where a swipe looks down, in both landscapes of every phone and of the AYN Thor (aw-recomp#11; all titles).** `GyroLook` takes the turn about the screen's left-to-right axis out of the phone's own turn, and that axis is the phone's X only with the display upright. With the display at ROTATION_90 (the phone turned anticlockwise, its natural top edge at the screen's left) the screen's right is the phone's -Y, at ROTATION_270 its +Y; the two were the other way round. A phone's landscape is one of those two (the Thor's panel is 1080 x 1920 and the game runs at ROTATION_90 on it), so tipping the top edge towards you looked down and away looked up, with Invert looking up and down on or off: the switch turns a swipe and the gyroscope together, so it could only move both. Sideways was right (a turn about the world's vertical does not depend on how the screen is turned). The turn is also read from the display the game is on, not the default one, for a game on a handheld's second screen. `LookDirectionTest` builds the phone from the system's own definitions (the rotation vector takes the phone's axes to the world's, ROTATION_90 is a quarter turn anticlockwise) at all four rotations and leaned back, tips it up and down and turns it right and left, and holds each result against a swipe up, down, right and left through all four settings of the two Invert switches: up is up in every row (`TouchLookTest`'s ROTATION_90 and ROTATION_270 expectations had the same two signs and now follow). No game code is built again. Not yet felt with a phone in hand: nobody has tipped a phone at it since the fix (the sensor cannot be driven from a PC; the swipes were driven on the Thor, `MW2_TRACE_LOOK`).
- **Sound that breaks up under a loading level: the sink holds more once the device has played silence (aw-recomp#22, a Snapdragon 730G).** The sound mixer's callback waits for the title's sound threads every 5.3 ms frame, and on a processor with more to do than it has cores for those waits ran 4 to 30 ms, with the thread asleep for them (a mixer frame that took 15 to 30 ms and ran 0.1 ms of it), in bursts while a level loaded behind a story movie. The sink's cushion for that (`audio_cushion.h`) was the third longest late spell of a quarter-minute, so that one or two long ones, a level starting, are not held for half a minute: a movie over a loading level is one or two long spells over and over, never three in a quarter-minute, and each was a gap, the crackle. Now each burst of silence the device plays adds three frames (16 ms) to the cushion, no more often than every 150 ms, up to the 160 ms the sink has; twenty quiet seconds start giving them back, a frame in five; and the mixer fills the sink an eighth fast, not a fiftieth, while it is four frames or more short of the cushion. Silence in a stream's first three seconds, or just after it started again, is the start and is not heard. Latency is unchanged until the device has played silence (the log says `audio: the device played silence (N so far); the sink holds M ms when the mixer is on time`). Reproduced on the AYN Thor with the title held to two fast cores (`MW2_CORES_RING=TITLE=MAIN=0x18`, `SPARE=0x1F`) and a busy loop on each (the Thor's fast cores are much faster than a 730G's; the loops stand in for that), Advanced Warfare's campaign started on Seoul (its 109 s loading movie, the level loading behind it), pipeline cache cleared, underruns from the fifth second to the end of 110 s: 37, 39 and 40 before, 13, 7 and 3 after; the cushion reached 74 ms at most and was given back as the run went quiet. Not run on a 730G. `MW2_TRACE_MOVIES=1` now also logs a mixer frame that came 4 ms or more late, with how long it ran and waited for a core. Tests: `audio_cushion_test`.
- **Menu button: shown / hidden (Settings → Controls and the game's menu), and ◀◀ + ▶ together open the menu by touch.** Players on the on-screen pad asked to hide the MENU button at the top right. Hidden, the menu opens by ◀◀ and ▶ pressed together on the screen (new; the touch counterpart of Select + Start on a controller), by Select + Start on a controller, or by Android's Back. The first time it is hidden a notice says so, once ("Menu hidden. To open it, press ◀◀ and ▶ together (Select + Start on a controller) or use Back."); shown is the default; Edit controls still hides it while editing and gives it back afterwards only if the setting says shown. While it is hidden the first of ◀◀ / ▶ to come down is held back for 250 ms so that the pair never reaches the game as a pause or the scoreboard: a chord sends neither, a lone press reaches the game at most 250 ms later (a quick tap at once on release, for two frames) (`MenuChord.kt`, `MenuButtonSetting.kt`, `TouchOverlayView`, `GameActivity`, `SettingsActivity`; 13 languages; `MenuChordTest`, `MenuButtonSettingTest`). The READMEs' controls sections say how.
- **A driver whose textured draw fails says which feature it was.** The self-test frame is drawn five more ways, one change each, only after a textured draw came out wrong (a test that passes is as long as it was): the images' descriptors written before the set is bound, the set bound again after the write, indexing without `nonuniformEXT`, textures of 64x64 texels, and plain `sampler2D`s outside the 65,536-image set (`selftest.cpp` `Variant`, `selftest_uniform.frag`, `selftest_plain.frag`, `tools/gen_sharpen_shaders.py`). Each one's result is a line of the report and of the launcher's log ("the frame drawn other ways: pre-bind ok, rebind ok, ..."), so the next log from a Mali-G57 or G77 at r32p1 (Discord C0127, C0130, C0132, mw3-recomp #38) names the broken feature; `setprop debug.mw2.selftest_variants 1` draws them on any phone. On the K56 (Mali-G57 r41p0) PanVK 27.0.0 (the catalogue's `panvk-kbase-27.0.0-r10-jimvulkan`) draws Advanced Warfare's intro in grey where the system driver draws it in colour: the grey and black pictures of those players are PanVK's own.
- **The app's own ends of its processes read "ended by the app itself", not "killed by a signal, signal 9".** The game and the driver test are ended with `Process.killProcess`; Android records "killed by a signal" for it, and three players' logs were read as the system killing the game for memory. The app now writes a line before each such end (`SelfEnds.kt`, `files/self-ends.txt`; `GameActivity`, `DriverSelfTest`, `HandOffActivity`) and "How the last runs ended" says "ended by the app itself (the player quit the game)" for the record that matches (`DeviceInfo.exits`, `SelfEndsTest`).
- **The gate's dialog and its "checking" line are in the 13 languages** (`driver_gate_title`, `driver_gate_message`, `driver_gate_try`, `driver_checking`; `LocaleResourcesTest` checks their placeholders and formats like every other string).
- **A phone whose graphics driver failed the app's test is told so before the game starts, not left at a black screen.** Three players on a Mali-G57 MC2 at driver r32p1 (Helio G200, Helio G99, Dimensity 700; Discord C0127, C0130, C0132) could not play: the self-test drew the textures black on their system driver, the launcher said "No graphics driver passed the app's test" in a dialog and left Play enabled, and the game started on that driver. The launcher now shows "This phone's graphics driver can't run the game yet" before a start on a driver whose verdict is a failure (`DriverGate.kt`, `MainActivity.gateOnDriver`, `DriverGateTest`), with Share log, Close and Try anyway (remembered for that failure: `Prefs.driverAccepted`), and the first start of an app waits for the driver's first test instead of racing it. The cause on r32p1 is not known and not reproducible on the K56 (r41p0); the r32p1 findings are in [docs/android.md](docs/android.md#mali).
- **A fault inside the crash report ends the process with the system's report instead of starting the report again.** A player's log (C0127, Modern Warfare 3 0.1.18, Helio G200) was 76 KB of the same report ten times over: a heap that scudo found broken made `malloc` call `abort()` inside the report's `std::string`, bionic's `abort()` unblocks SIGABRT and raises it on the same thread, the handler began the report again, and the fault it began with was in none of the copies. `crash.cpp` now keeps how far a thread's report has got (`t_reporting`): a fault in the dump drops the rest of it and tries the end-of-run reports once, a fault in those writes one line with `write()` and goes to the system's handler, whose tombstone has the backtrace across both reports down to the first fault. `MW2_DEBUG_CRASH_IN_REPORT=1` with `MW2_DEBUG_CRASH_AT=<step>` makes the report abort on purpose ([docs/switches.md](docs/switches.md)).
- **A notice the runtime names is said in the player's language.** `android::Notice` took a text and showed it as it came, in English; the runtime can now send a key (`notice:preparing_graphics`, `runtime/gpu/vulkan/miss_budget.h`) that `NoticeKeys` turns into the app's own string in the 13 languages (`notice_preparing_graphics`, "Preparing graphics for this level (first visit only)…", the Mali first-visit notice below). The sign-in notice (`runtime/signin.cpp`) still sends its English text, which is shown as it is (`NoticeKeysTest`).
- **Ghosts' and Modern Warfare 3's campaigns: a finger's turn is on the right stick as well, for what a scene turns by the stick (C0131, mw3#31).** Since 27 November a finger on the look area turned the view by an angle and the stick not at all; a scripted moment that reads the right stick's value (Ghosts' "Use RS to aim and RT to fire", which swiping could not answer, so the scene was lost and restarted; Modern Warfare 3's Hunter Killer vehicle, whose right-side controls did nothing) saw a stick at rest. The mechanism Advanced Warfare's rail guns got (C0020, `T_AimAssist_TurnByStick`, `runtime/mouse_look.cpp`) is entered for both: Ghosts' `sub_82117E78` and Modern Warfare 3's `sub_820C4088`, the part of the aim assist that turns the view by the right stick (the same shape: the stick at +12 and +24 of the input, the angles at +0 and +4 of the output). A finger's and the gyroscope's turn is also a stick while it moves, the stick's own angles are put back so the view turns by the finger's angle alone as before, and a stick the player holds over is left as it is. Not changed: the other titles (their scripted stick moments, if any, were not looked at), and World at War and Black Ops, which have no view hook and turn by the stick as ever. Not yet proved in the two scenes, which scripted runs did not reach (Loki stops at its sniping, Hunter Killer's opening is free look): on the Flip 2 and the AYN Thor the hook runs in both levels (`MW2_TRACE_LOOK`, "the stick's ... put back") and free look is as before.
- **PanVK 27.0.0 is no longer offered on a Mali-G57.** The driver catalogue had both PanVK builds for every Mali; on the project's K56 (Mali-G57) PanVK 27.0.0 r10 draws Advanced Warfare's intro grey without colour where the phone's own driver draws it in colour, and a player's Mali-G57 MC2 drew grey on it too (Discord C0130). A `broken` report for the G57 takes it off that chip's list (`android/drivers/catalog.json`, `DriverCatalogTest`); PanVK 26.3.1, not tried on a G57, is offered as before.

- **Picture shape: 16:9 or 4:3 (Settings, Graphics, Advanced; `MW2_PICTURE_43=1`).** Players asked for a 4:3 picture (Discord C0107). 4:3 runs the game's own 4:3 mode, as on a console set to a 4:3 TV: the video mode says the TV is not widescreen (`runtime/kernel/video.cpp`, `render::VideoWidescreen`), so the menus and HUD are laid out for 4:3 and the field of view is the 4:3 one, and the presenter shows the frame at 4:3 between black bars (`render::Shown`, `Letterbox`). 16:9 stays the default and its path is unchanged. All eight titles' menus and levels were checked on Windows with it on and off ([docs/gameplay.md](docs/gameplay.md#picture-shape)); it takes effect at the next game start, and Fill screen stretches the 4:3 picture (`PictureShape.kt`, `PictureShapeTest`, the row's text in all 13 languages).
- **An About screen: a tap on the version line at the foot of the launcher shows the unofficial notice, one plain sentence asking for a star on GitHub, and the ways to the game's GitHub page and to Discord (new; all eight apps, in all 13 languages; `AboutTest`).** The sentence is the READMEs' own ("If it runs well for you, a star on GitHub helps others find it."), asked and never required: nothing in the app depends on it (the READMEs say "Nothing is locked behind it"). `About.show` (`About.kt`, set on `MainActivity`'s `versionTag`) opens a dialog titled About with the notice the launcher already carries ("UNOFFICIAL. NOT AFFILIATED WITH ACTIVISION, INFINITY WARD OR MICROSOFT.") and the ask, and three buttons: OPEN ON GITHUB (the page of the repository the app's updates come from, `BuildConfig.UPDATE_REPO`, Modern Warfare 3's where an app has none: `About.repoUrl`; on a device with no browser it does nothing), JOIN OUR DISCORD (the launcher's own entry, `Discord.open`) and Close. The three new strings (`about_title`, `star_ask`, `about_open_github`) are in all 13 languages. `AboutTest` (4 tests) holds the English ask equal to the READMEs' sentence, the three strings in every language (none left as the English one, the ask naming GitHub), the ask one sentence with no placeholder or line break, and the page address; it reads the strings, and the dialog itself has not been seen on a phone in any record here. Made on 1 December 2026 (1078cd22) without an entry in this file.
- **A setup that fails on the wrong disc says so first, and Repair / rebuild shows the disc's SHA-256 verdict.** Black Ops III's setup said only "This title update does not apply to this disc's default.xex." to a player whose disc was the same size as the supported one but not the same bytes (Discord C0111). When the SHA-256 of the disc is known and is not the supported disc's, a failed setup (the disc step's refusal of an executable or a version, the build that stops, the install screen's error) now leads with "This isn't the supported disc (USA/Europe). Use your copy of that release.", the technical reason below it; while the comparison still runs it says that instead of guessing. An image refused for its executable is compared too, so the sentence follows when the comparison ends. The comparison's progress and verdict were only on the setup's screen, so a player who had set the game up never saw that their copy differs: **Repair the game files** and **Build the game code on this device** show the same line and start the comparison when an image has none (`WrongDisc`, `DiscHash.line`, `WrongDiscTest`; the sentences are in the 13 languages).
- **Players' logs say which game they are from, keep the start of a long run, and have times.** `launcher.log` and `game.log` opened with `--- MW2 on Android ---` in every game; they now name the running title (`MW2_TITLE_NAME`, `runtime/title.h`; Modern Warfare 2's own names now start with `MW2`). A report's `game.log` and `launcher.log` that were longer than their share kept only the end, so a long run lost the lines that say what the device and driver were (swapchain, driver, watchdog verdict, the disc's SHA-256): the newest run's first 15,000 characters (10,000 of `launcher.log`) are now kept, with `... N lines cut ...` and the end, and runs of `STUTTER` and `DISPLAY` lines are folded to a line with a count first (`LogSummary.fit`, `LogSummaryTest`). Android's log now starts every line with the seconds since the first (`MW2_LOG_TIME`, on by default there, `MW2_LOG_TIME=0` turns it off), so a line can be matched with what a player saw; the log screen and the share's readers ignore the prefix when they group lines.
- **A Mali's first visit of a level is no longer a grey, stale picture with the HUD's text piled up as noise.** On the K56 (Mali-G57, driver r41p0) the pipelines a first visit needs (200 to 440) were built one at a time while their draws were skipped, and the frames kept what the colour target held before: noise and a grey view for 7 to 38 seconds (S.S.D.D. 7 and 9, Black Tuesday 17 and 18, The Bog 20 and 22, Induction 37 and 38). A Mali now skips at most a tenth of a frame's colour draws for a pipeline still compiling and stands still for the next one's pipeline, asked for before the others, past that (`runtime/gpu/vulkan/miss_budget.h`, `MW2_MISS_SHARE_PCT`; 0 on every other chip, so an Adreno's and a Turnip's draws are what they were), and the app says "Preparing graphics for this level (first visit only)..." over the held picture until it is done. No frame is skipped past the share (the most 6%) and no first visit showed noise. The picture is held for what the level's first frame needs: Black Tuesday 1 s, S.S.D.D. 12 s (one frame of 9), The Bog 17 s (15) and Induction 23 to 24 s (19), where plain compiling at the draw (`MW2_ASYNC_PIPELINES=0`) held Black Tuesday for 5 to 6 s with 69 and 76 frames over 100 ms in the minute (now 18 and 16, async 15), S.S.D.D. 22 s, The Bog 18 s, Induction 24 s. With the caches warm the three are the same game. Two compile threads shortened a first visit's noise from 20 to 22 s to 17 s in The Bog (3 threads 13 s) and are not used: one second thread crashed a Mali-G52's and a G57's compiler at driver r49p1. [docs/android.md](docs/android.md#a-first-visit-on-a-mali) has the table; `miss_budget_test`.
- **Black Ops' "Server script compile error: unknown function" names the function.** The campaign's console prints are compiled out, so the error said only "unknown function" (once, on the Flip 2, at the v0.1.2 gate's Kino der Toten; not again in 115 loads on the AYN Thor, the Flip 2 and Windows). `runtime/engine_log.cpp` hooks the script linker's `LinkThread` (`sub_82435CC8`, `runtime/title.h`) and the error's log adds `the unknown function: <name>`.

- **A draw waits for its pipeline for two display periods, at most 32 ms,
  not a flat 32 ms.** At 120 Hz that is 16.7 ms; at 60 Hz it is 32 ms as
  before, so the Flip 2 is unchanged (`PipelineWaitMicroseconds`,
  `runtime/gpu/vulkan/renderer_pipelines.cpp`; `MW2_PIPELINE_WAIT_MS` still
  says otherwise). The wait is the one that keeps an object on screen (the
  held weapon) from vanishing for a frame while its pipeline builds, but on
  Turnip, which builds whole pipelines (median 66 ms in Black Ops'
  Operation 40), 32 ms met its pipeline in 16 of 37 tries and was four
  blanks at 120 Hz each time. AYN Thor, cache cleared, Operation 40, 110 s of
  the level: the renderer's thread stood still 549 ms (858 and 888 before)
  and 11 seconds held a frame of 30 ms or more (23 and 22). Three fresh
  installs of Advanced Warfare's `aw-shadows` at 120: 0 draws of objects on
  screen skipped, the weapon in the strip of the one flagged frame, visualqa
  PASS twice and one FAIL for 2 single-frame patches on a wall light; a fresh
  Call of Duty 4 campaign start: 0 skipped, the weapon in every shot.

- **BO3 now stops fully in the background, like the other games.** Its
  render thread, `2_Backend`, waits for its last swap's flip by polling
  D3D's pending-swap count in guest code (`sub_82478270`), and D3D retires a
  flip only at a blank: the pause stopped the blank timer at once, the flip
  never came, and the thread spun at 100% of a core on the Retroid Pocket
  Flip 2 for as long as the game was away. The timer now stops only once
  every swap the title made has had the blanks that flip it
  (`runtime/gpu/blank_hold.h`, `blank_hold_test`); the render thread then
  makes one more frame and is held at `VdSwap` like the other titles' frame
  loops. Windows, the main menu held: `2_Backend` 99% to under 0.2%, the
  process 107% to 12%; the AYN Thor at the title screen: 157% in front,
  0.8% in the background with `2_Backend` at 0.0%, 158% back in front
  (v0.1.4 in the background on the Flip 2: 100%). The pause gate is the runtime's, not the Android
  layer's (`runtime/away.h`), and a desktop diagnostics build goes away and
  back on a schedule, `MW2_PAUSE_AT=<s>:<s>`, to measure a title in the
  background on a PC ([docs/android.md](docs/android.md#staying-alive-in-the-background-gameservicekt)).
- **A game left in the background stops, unless other players are in it.**
  Every title went on rendering frames nobody saw behind another app:
  Modern Warfare 3's multiplayer at 240% of an AYN Thor's processor, more
  than in play. The app's pause is now a gate the title's threads are held
  at until it comes back (`runtime/pause_gate.h`, `pause_gate_test`): its
  frame loop at `VdSwap`, the mixer, the ring consumer, the blank timer and
  every wait of the title's that runs out of time (1.2%); the sound stream
  is paused, not closed ([docs/android.md](docs/android.md#staying-alive-in-the-background-gameservicekt)).
  A game that has taken a packet from another copy in the last five
  seconds (`kernel::OthersHeard`) is not held, so the others keep their
  match: it goes on at ten frames a second, unheard
  ([docs/multiplayer.md](docs/multiplayer.md#a-phone-that-goes-to-the-background)).
  The `MW2_STUTTERS` stall watchdog leaves that time out, so a game left in
  the background no longer logs a `STALL` and dumps every thread's stack;
  its timing starts again when the app comes back
  (`runtime/stall_watch.h`, `stall_watch_test`).
- **Visual QA: a level's fade-in and the zombies' Game Over are notes.**
  Black that lies between 2 s before and 15 s after a level came into play
  (each `in play at` of the log) is the level's opening fade, said and not
  failed (Shadows of Evil opens on 5.4 s of it); black later in play, or
  still there after those 15 s, fails as before. In Black Ops III's zombies
  the first `dw: kept stats_zm` line in play marks the game's end (the idle
  scripted player went down); a frozen picture or a stall after it is the
  Game Over screen, the After Action Report and the lobby, and a note
  (`tools/visualqa`, `tests/visualqa_test.py`, docs/visualqa.md).
- **The relay's live counts and Discord messages.** `--stats-port` answers
  `GET /stats` with, for each released game, the players connected, the
  sessions listed and the most at once today and yesterday, sampled every
  30 s and nothing else: no id, address or name (`relay/src/stats.rs`; the
  per-address limit the reports used is shared, `limits.rs`). For
  yassin.app/ports' Live players. `relay/notify/relay_notify.py` posts the
  daily peaks and first-time milestones to a Discord webhook
  ([docs/relay.md](docs/relay.md)).
- **Call of Duty: Ghosts** (Xbox 360, its two discs): the campaign, the
  multiplayer with bots, Extinction and Squads, built as Advanced Warfare is
  ([docs/GHOSTS-BRINGUP.md](docs/GHOSTS-BRINGUP.md)). The app's **EXTINCTION,
  SQUADS** entry starts the multiplayer in either mode with the launch data
  the campaign's menu leaves for it, so neither has to be unlocked first.
  For a first release: README-GHOSTS.md, the v0.1.0 notes, the release
  workflow, the issue forms' option, updates from `yassinsolim/ghosts-recomp`.
- **The online code says less that was read out of the games.** Nothing a
  player sees changes; the lobby stand-in answers the same bytes
  (`tests/demonware_test.cpp`, and a replay of every request the titles were
  seen to send). Its comments no longer name the publisher's classes or the
  executables' addresses, and its trace prints a service's number, not a
  name. The Live service id, Black Ops' archive name and the logon's host
  are what the title itself asks for, not written in the source.
  `tools/xexdump.py` takes the console's key from `XEX_RETAIL_KEY`,
  `XEX_RETAIL_KEY_FILE` or the recompiler's source that the build clones,
  and no longer carries it.
- **A game without one of its files no longer starts itself for ever.** A
  title that ends on an error, is started again and ends on the same error
  within three minutes is said to have a dirty disc, with the last fastfile
  it asked for and did not find, and is not started a third time
  (`kernel/dirty_disc.cpp`, `OnSameErrorAgain`; `kernel_files_test`,
  `DirtyDiscTest`). What a title's other threads leave as launch data after
  it has started its other executable is not kept (`kernel/misc.cpp`).
- **Windows: a run whose window thread does not come back from the graphics
  driver still ends**, 15 seconds after the shutdown began (`main.cpp`);
  `MW2_WINDOW_AT=<x>,<y>` places the window, and the stall report names the
  swapchain's step.
- **Black Ops' app finds its updates**: the update check looked for an asset
  named after Modern Warfare 2 and never offered one (`MainActivity.kt`).
- **MediaTek Mali phones no longer crash once the picture reaches the
  screen (SIGBUS on "vulkan present wait").** Advanced Warfare multiplayer
  on a Mali-G615 r44p1 (C0099/C0102), Modern Warfare 3 on a Mali-G52 with
  PanVK (C0093) and Call of Duty 4 on the same (C0084) all died with SIGBUS
  BUS_ADRALN, pc 0xffffffffffffffff, the frame below being the present wait
  thread's `blr` into `vkWaitForPresentKHR` (libawmp17.so+0x1b7e4c,
  libmw3.so+0x31a7c8 in the released builds). Android's Vulkan loader makes
  every swapchain itself and does not know VK_KHR_present_wait, so it passes
  a driver's present wait through and the driver is handed a swapchain that
  is not its own. On Android the presenter now never enables present wait
  and follows VK_GOOGLE_display_timing, which the loader keeps
  (`runtime/gpu/vulkan/present_clock.h`, `tests/present_clock_test.cpp`);
  the log says when a driver listed it. Not run on a MediaTek phone: the
  K56's driver (Mali-G57 r41p0) does not list present wait, and there AW
  ran on with display timing as before.
- **Advanced Warfare's log says what exposure the title is given.** Every
  3,600th luminance write-back logs its mean, range and NaN count
  (`renderer: the scene's luminance as written back`), for the dark and
  grey late-campaign pictures on MediaTek Mali (aw-recomp #9, #19, C0081),
  where a wrong luminance would make a wrong exposure. On the K56, Throttle
  in three runs: 0.06 or 44,659 at the first write (the level still
  loading), then means 20.7 and 25.8 (0 to 212) in the canyon, its picture
  right; Terminus 216 at its first; no NaN.
- **Advanced Warfare's luminance read-back has its barrier to the host.**
  The copy of the scene's 16x16 luminance that the title's exposure reads
  is followed by a transfer-to-host barrier, as the Vulkan specification
  asks of a buffer the processor reads after the fence
  (`runtime/gpu/vulkan/host_read.h`, `tests/host_read_test.cpp`; the frame
  read-back of the diagnostics takes the same). On a Mali with a command
  stream frontend (the MediaTek phones' G615, G720, G925) the GPU's caches
  are cleaned by commands the Vulkan driver puts where it is asked, and
  without the barrier the title may be given a stale or zero luminance: an
  exposure opened all the way, like the grey wash of Throttle's canyon on a
  Mali-G720 (C0081), or one kept from a bright scene in a dark one. A
  candidate for aw-recomp #9/#19 and C0081/C0108, not seen fixed: the K56
  (Mali-G57, a job manager Mali) draws Throttle's canyon and city and
  Captured's mech section right with or without it, and gives the title
  the luminance the Thor does (canyon means 11-30 against 3-27, the
  cutscene before it 94-144 against 141-147, the mech 0.9-2.3 against
  0.7-3.5); the Thor's canyon is the same picture with it.
- **The performance readout shows no stray quotation marks.** In German,
  Spanish, Indonesian, Italian, Japanese, Korean, Polish, Portuguese
  (Brazil), Russian, Turkish and Chinese (simplified) the battery's charging
  text and the "held to" line's "(auto)" showed a quotation mark on each side
  (`" (charging, 80%)"` read `"(charging, 80%)"`), because the translations
  escaped the quotes inside text Android already takes literally. English,
  French and Arabic were right and are unchanged. `LocaleResourcesTest` now
  fails a translation with a `\"` just inside the `"..."` wrapping.
- **"CoD recompilation build tools" keeps its quotation marks in English.**
  The setup's last screen and the build screen's done text named the tools
  without them: Android drops a string's unescaped `"`, which the thirteen
  translations escape and English did not.
- **A small graphics chip: Advanced Warfare's smaller frame and the scene's
  own rows (measured on a Skyth K56: Unisoc T620, Mali-G57 with one shader
  core, driver r41p0; one run each way of the same build unless said).**
  Two changes, a small chip's or a Mali's alone, and one switch:
  - *Advanced Warfare draws the small chip's 960x540 frame and 768x432 scene*
    (`MW2_SMALL_GPU`, `MW2_RENDER`): the frame is put into the sizes the
    title hands `R_SetVidConfig`, as the scene already was
    (`T_R_SetVidConfigOfSizes`), and its menus and HUD lay out in it. The
    title's two full-screen passes after the scene were 23.5 ms of the
    chip's 52 a frame at 1280x720. Seoul's drop pod: 17.9 frames a second
    and 57.3 ms at the console's frame, 21.5 and 46.7 at 960x540.
    `MW2_RENDER=1280x720` keeps the console's.
  - *A frame held for two blanks can be presented once* (`MW2_HOLD_COPIES=0`,
    off by default): at a limit of 30 on a 60 Hz screen every frame is
    copied into the window and presented twice. Presented once, with the
    next frame waiting for the blanks the system's Choreographer announces,
    the K56 ran more frames but showed each later, the renderer a frame
    further ahead of the screen (three runs each, with the second copy and
    without): Call of Duty 4's The Bog 28.4 and 30.6 frames a second, 63
    and 64 ms from the renderer's finish to the screen; Modern Warfare 3's
    Black Tuesday 24.3 and 28.1, 76 and 92 ms; Modern Warfare 2's S.S.D.D.
    20.9 and 23.6, 90 and 106 ms; Advanced Warfare's Seoul 21.3 and 22.4,
    87 and 109 ms. Holding the renderer back as the full queue had (the
    frame taken only once its blanks and its copy were done) gave the
    frames back too, so the second copy stays.
  - *The scene's passes cover the scene's rows in Modern Warfare 2 and 3*
    (tight passes, a Mali's): both set the scene's stencil once a frame with
    a rectangle over all 1,728 rows of the surface, which counted as a draw
    and made every pass over the scene's surfaces load and store 1,448 rows
    for the 432 the scene has. It is now drawn over the rows anything else
    reaches, as a clearing rectangle is. Presented once: Modern Warfare 3
    26.9 to 27.5 frames a second, 38.2 to 37.2 ms; Modern Warfare 2 23.3 to
    24.4, 44.0 to 41.7. With the second copy, the default (three runs each
    against the release before): Modern Warfare 3 23.8 to 24.3, Modern
    Warfare 2 20.8 to 20.9, within the runs' spread.

  Measured and left out: textures sampled three levels coarser
  (`MW2_MIP_BIAS`, a measurement switch) took 0.3 ms off Call of Duty 4's
  33.8 and 0.8 off Modern Warfare 3's 41.9, so a smaller texture format
  (ETC2, ASTC, 16-bit) would give nothing back; `MW2_RELAXED_PIXELS` made
  no difference in Advanced Warfare either (46.1 against 46.7 ms); a depth
  attachment neither loaded nor stored in the passes that do not use it was
  0.4 ms in Call of Duty 4 and is not kept; the sun's shadows are already
  off on this chip (`MW2_ADAPTIVE`). Advanced Warfare without its depth of
  field (`MW2_DOF=0`) is 6 ms a frame less at the console's frame and
  `r_postfx_enable 0` 9 more, both another picture and neither a default.
  Every shader of seven titles (7,760, each in 1,024 forms) translates to
  the same bytes as before.
- **Everything unlocked, in every game** (`MW2_UNLOCK_ALL`, now on unless it
  is `0`; [docs/unlocks.md](docs/unlocks.md)). The app's Settings has one
  "Unlock everything" switch for every game, on by default, on its last tab
  (MULTIPLAYER, or UNLOCKS in a game without bots), and writes `1` or `0` for
  every title's run; the Windows setup writes `MW2_UNLOCK_ALL=1` into `.env`
  and Modern Warfare 2's launcher has EVERYTHING UNLOCKED on PROFILES. New
  here: Modern Warfare 2's campaign and Special Ops (every mission, the
  Museum, every Special Ops group) and Modern Warfare 3's campaign and Special
  Ops (every mission and every Survival map) open through the title's own
  level unlock cheat and a raised read of the rank, with nothing written to
  the profile; a Survival match's script reads the raised rank as well, and
  what it writes back as experience has the raise taken off. Modern Warfare
  2's multiplayer has the unlock table's check answered (Create a Class, a
  rank 70 weapon and the last camouflage at rank 1, carried in a match and in
  a two-copy match through the relay). Modern Warfare 3's multiplayer no longer tells the title's own
  bookkeeping "unlocked", so a title or emblem earned with the switch on is
  still recorded and nothing is marked as new or unlocked in the stats.
- **Setup carries on after "Allow from this source".** A player who turned the
  switch on in Settings, when Android asked about the build tools, came back
  to "The build tools were not installed" (Android had ended the question and
  reported the session as aborted, "User rejected permissions") or to
  "Waiting for your answer" with no question on the screen, and had to tap
  Retry or Show Android's question again (seen in two of the games on the
  Retroid Pocket Flip 2, Android 13). The app now asks Android's
  question again by itself, once, when it finds the permission given that was
  not when it asked (`ToolchainInstall.kt`, `ToolchainInstallTest`).
- **Advanced Warfare has a Depth of field switch** (Settings → Graphics →
  Advanced, and the game's Menu → Graphics; on by default, the console's
  picture). Aiming down a sight blurs what is near the player (the title's
  own depth of field), and players asked for a way to turn it off. Off is
  `MW2_DOF=0`, the title's `r_dof_enable 0`, said at its first present and
  again live whenever the switch is changed (`live::SetDepthOfField`, the
  switch the runtime already had); it is part of Custom and the presets
  put it back on. Seen on Windows in a bots match (Retreat, the Balanced
  class's Bal-27 with its hybrid sight): with the switch on, the rock
  beside the sight is soft when aiming and sharp from the hip; with
  `MW2_DOF=0` the aimed picture is sharp and the hip picture is the same
  as before ([docs/AW-BRINGUP.md](docs/AW-BRINGUP.md#depth-of-field-switch)).
  Modern Warfare 2, Modern Warfare 3 and Call of Duty 4 have the dvar in
  their executables as well; the switch was checked in Advanced Warfare
  only, so it is offered there only.

### Changed
- **A small graphics chip is offered frame-rate limits of 20 and 25.**
  Where the game is drawn for a small chip (Small graphics chip mode, Auto:
  a Mali of one or two shader cores), Settings and the game's menu offer 20
  and 25 beside 30, 60 and faster; Auto stays the default and still stops
  at 30. Measured on the K56 (60 Hz), one run each, frames a second and
  frames late in about 95 s: The Bog 28.0 and 165 under 30, 25.6 and 34
  under 25, 20.2 and 19 under 20 (D3D's interval of three); Black Tuesday
  23.6 under 30, 25.1 under 25, 15.9 under 20; S.S.D.D. 20.3, 22.1, 14.1.
  Under 20 a frame that misses its third blank waits for a fourth, so 20
  suits only Call of Duty 4 there; an Auto that could go down to 20 held
  all three titles at 14 to 20 and is not taken. The other chips are
  offered what they were (`FrameRates.kt`, `FrameRatesTest`).
- **A small Mali draws Call of Duty 4's models coarser sooner, a Mali's
  depth pass and lit pass agree, and 20 frames a second is a pacing of the
  console's (measured on the K56).** Call of Duty 4 has the PC game's
  `r_lodScaleRigid` and `r_lodScaleSkinned`; the runtime finds the two and
  writes `MW2_LOD_BIAS` into them, and a small graphics chip is given 3
  where nothing asks for more (`runtime/model_detail.cpp`): The Bog's
  opening view went from 4,600 draws and 37.3 ms of the chip a frame to
  34.1 ms, 25.8 to 29.4 frames a second (one run each; 28.2 at 2). The
  vertex modules' position was decorated with number 0, which is
  RelaxedPrecision, where Invariant (18) was meant: a Mali's module now says
  Invariant, and the black holes in the fronds of The Bog's palms at their
  middle meshes are gone; the other forms keep the word they had, byte for
  byte. `MW2_FPS_LIMIT=20` is paced as 30 is,
  by D3D's present interval (three) and the window holding each frame for
  three blanks, for a device that does not reach 30
  (`tests/frame_rate_test.cpp`). Not
  taken: limits on samplers' anisotropy and mip filtering and a mip bias
  (no change on the K56: 35.1 ms either way), leaving out the two dozen
  points a frame that write nothing (33.8 ms against 34.1), and
  `MW2_UNTESTED_PROGRAMS=1` again (34.7 ms against 35.3, and the black
  behind the grass). None of the three titles draws a shadow map on the
  K56 with the sun's shadows off ([switches.md](docs/switches.md)).
- **A Mali is drawn for as a tile-based chip (measured on a Skyth K56:
  Unisoc T620, Mali-G57 with one shader core, driver r41p0).** A rendering
  instance covers the part of its surfaces the draws reach, not all 2,048
  rows of them, and a resolve's clear is of those rows (`MW2_TIGHT_PASSES`);
  a draw that writes no colour stays in the instance open over its depth
  surface (`MW2_DEPTH_ONLY_STAYS`: Modern Warfare 3 went from 27 instances a
  frame over the scene's surfaces to 4); and the scene may step down to 42%
  of its width while the chip is half a frame and more behind at 58%
  (`MW2_SCENE_FLOOR`). The three are a Mali's defaults and off elsewhere,
  where the commands are what they were. A pixel program built without the
  alpha test for draws with the test off (`MW2_UNTESTED_PROGRAMS=1`) is
  there to be asked for and off everywhere: on the K56 it drew Call of Duty
  4's The Bog black behind the grass along the horizon. Measured on the K56
  at the level's opening view against the code before (three runs of the old
  code each, two or three of this): Modern Warfare 3's Black Tuesday from 7.8
  to 13.7 frames a second, Call of Duty 4's The Bog from 14.1 to 17.5
  ([switches.md](docs/switches.md)).
- **A small Mali is given a smaller frame, and every Mali a shorter way to
  the screen (measured on the K56).** The frame went to the window by a
  copy, a compute pass over the copy for the display's colour table, and a
  stretched copy into the swapchain: 6.4 to 7.9 ms and 3 ms of every frame
  on the K56's one shader core, the time `MW2_TIME_PASSES` could not name.
  On a Mali the frame is now drawn through the table into the window's
  image in one rendering instance (`MW2_FRAME_DRAWN`, 1.9 ms), the swapchain
  is the frame's size and the compositor scales it (`MW2_WINDOW_FRAME`), and
  the barriers around what shaders sample name the fragment stage alone
  until a vertex program samples a texture (`MW2_FRAGMENT_READS`). A Mali of
  one or two shader cores, by the kernel's count, is drawn for as a small
  chip (`MW2_SMALL_GPU`, and Small graphics chip mode in Settings: auto, on,
  off, in 14 languages): Call of Duty 4, Modern Warfare 3 and Modern Warfare
  2 draw a 960x540 frame, menus and HUD in it, and a 768x432 scene, so each
  of the title's own full-screen passes is 56% of the pixels (Call of Duty
  4's, three draws, went from 12.4 to 7.1 ms). `MW2_RENDER` takes a frame of
  the console's shape in Call of Duty 4 and Modern Warfare 3 for it.
  A Mali's pixel shaders read their draw's record as texels, as an Adreno's
  under Turnip do (`MW2_PIXEL_TEXELS`: 5 ms of a 43 ms frame there).
  `MW2_RELAXED_PIXELS=1` marks pixel programs' colour arithmetic
  `RelaxedPrecision` and is off everywhere: it changed nothing the K56's
  chip took. Elsewhere than on a Mali the commands, the shaders and the
  swapchain are what they were ([switches.md](docs/switches.md)).
- **On a chip with two big cores the title's threads may use every core.**
  They were held to the two with the renderer's, which were both full while
  six little cores idled: the renderer's thread took 57 ms a frame in Call of
  Duty 4 on the K56 and takes 24 (`runtime/platform.cpp`). A chip with more
  than two performance cores is laid out as before.
- **`MW2_TIME_PASSES` says what ended each rendering instance** and counts
  the draws by alpha test, and names the marks at a resolve's start and a
  submission's end apart.
- **Each game's app has an icon and a name of its own on the home screen.**
  The icons were one emblem in a different accent, hard to tell apart in a
  row. Now each is that emblem made the game's own (`tools/app_icons.py`; no
  game art, logo or font): its colour on the ring and the gunmetal, its old
  mark small above, and its short name on a plate across the ring in
  Oxanium ExtraBold (SIL OFL 1.1), with a monochrome layer for Android 13's
  themed icons. The name under it is the
  short one (`MW3 Port`, `MW2 Port`, `CoD4 Port`, `AW Port`, `BO3 Port`; a
  build under another package `MW3 (.vq)`), and the app itself still shows
  the full title (`game_title`: the notification, the update's download,
  the reports) ([android.md](docs/android.md#the-guided-setup-setupkt-setupactivitykt)).

### Fixed
- **Call of Duty 4's first visit to The Bog no longer stands still on a
  small Mali** (`runtime/gpu/vulkan/shader_translator.cpp`). The water's
  pixel program has three of the sequencer's own loops, which went through
  the dispatcher; a K56's Mali-G57 took 87 to 114 s over that pipeline, and
  with one creation at a time every pipeline after it waited, so the frame's
  surfaces were skipped and the picture stood still, grey or dark red with
  smeared HUD text, from about 70 s of a run with no pipeline cache (every
  such K56 run since MaliPerf2, 0 of the cached ones). Such loops are now
  structured loops: 250 ms. The log names any pipeline draws still wait for
  at exit, and once per pipeline (`runtime/said_once.h`) one a draw asked
  for whose shaders were not loaded, not once per frame.
- **The renderer's thread reads far less texture memory again**
  (`runtime/gpu/vulkan/texture_cache.cpp`). Two things. Since every
  rewritten texture is read where a frame first binds it, the read of only
  the pages written was never taken: the 2 MB model lighting volume was
  read, swapped and staged whole every frame in every title (no run of the
  release suite logged a part read). The bind's read now takes the written
  pages' boxes, as a segment's end did (`MW2_TEXTURE_PARTS=0` reads whole).
  And a fetch constant whose bytes an image is already held of, at another
  address, takes that image instead of a second read, decode and upload: a
  compacting image pool gives a texture a new address at every move
  (`MW2_TEXTURE_SAME_BYTES=0` uploads as before). On the AYN Thor
  (`visualqa.py suite <scenario> --frame-log`, the same `.vq` app with
  `--switch MW2_TEXTURE_PARTS=0` and without, order alternated; frames a
  second of play, seconds under 108 of the seconds played, the slowest
  hundredth of the frame log's world frames, the renderer's thread; every
  run PASS with the same notes both ways):

  | | whole reads | part reads |
  |---|---|---|
  | Modern Warfare 2, S.S.D.D. | 114.2, 17 of 85, 40.3, 4.96 ms | 117.8, 1, 41.1, 4.09 ms |
  | Modern Warfare 3, Black Tuesday | 114.1, 15 of 76, 31.3, 6.02 ms | 116.8, 2, 34.9, 4.59 ms |
  | Call of Duty 4, The Bog | 118.0, 0 of 85, 38.6, 4.79 ms | 118.6, 0, 38.7, 3.44 ms |
  | Advanced Warfare, Induction | 117.7, 1 of 140, 27.9, 4.36 ms | 117.8, 2, 28.8, 3.78 ms |

  (3,700 to 14,000 part reads a run; the same-bytes rule was on in both
  columns, 216 fetch constants in The Bog.)
- **A thumb rolling off "down" onto "right" in the in-game menu changes no
  setting** (`GameMenu.kt`, `MenuPush`). The Graphics page's rows wrap from
  the last to Preset, where one step right of Automatic is Battery saver: 30
  frames a second with the display in its 60 Hz mode. The Thor's owner's
  video shows that in the Zombies menu: the focus runs down the page, lands
  on Preset, which reads Battery saver, and goes back up; the game's counter
  is at 30 and the Thor's own at 60 for 27 s until Preset is put back (his
  log has the same `MW2_FPS_LIMIT=30`). That is what looked like a menu held
  at 60: the same menu ran at 119 for 90 s here. That the step right was a
  rolling thumb is read from the video, not known. A push across now counts
  only while the pad points neither up nor down, hat, stick or keys
  (`MenuPushTest`).
- **A game played from its .iso file no longer loses the file and restarts
  itself without end.** On the owner's AYN Thor, World at War 0.1.1-test kept
  opening and closing. Its runs had no `MW2_DISC_IMAGE` and no `disc image:`
  line, so D:\ was the game folder of two executables. Each run ended
  "Could not find zone 'D:\code_post_gfx.ff'", started itself again to show
  that, and failed at once ("Could not load default asset '$white'"). The
  game folder, the disc images and the chosen image were keys of the shared
  preferences, which the launcher's process and the game's both write whole
  (`MODE_MULTI_PROCESS`), so one process's copy could put back an older file.
  They now live in `files/install-place.properties` (`InstallPlace.kt`):
  every change is read, made and renamed into place under a lock that every
  process takes. They move there once, out of the preferences. The image
  last played from is kept when the setting is emptied. A game folder of
  executables alone with no image set takes the image again
  (`DiscRecovery.kt`): first the image it was played from or chosen, then
  one in that image's folder or in a Download folder, and from the launcher
  any image of this game down the storage that is the whole supported disc.
  When none is found, the run is not started and the player gets "Choose
  the .iso file". Unit tests cover writes from another process and the game
  folder check (`InstallPlaceTest`, `DiscRecoveryTest`).
- **Building the game code on the phone works when the phone's language is
  Arabic (C0069).** A Galaxy S25 Ultra (SM-S938B,
  Android 17) in Arabic failed every build of Advanced Warfare 0.1.11 in
  XenonRecomp with `toml::v3::ex::parse_error: could not determine value
  type`. The jump tables the app adds to the switch-tables file
  (`InTextTables.kt`, Advanced Warfare and Call of Duty 4 among the titles)
  wrote the register with `%d` in the phone's
  language, so the file said `r = ٣`; Persian and Hindi with Devanagari
  digits do the same. They are written in ASCII digits now, as are the build
  report's times (`٢٦٫٠ s`) and the other text the app writes for programs
  (SHA-256 names, console folder names, the default player name's tag). The
  native side calls no `setlocale`. `MachineTextLocaleTest` writes each under
  Arabic, Persian, Hindi (Devanagari) and German. On the Retroid Pocket
  Flip 2 with the system language set to Arabic, an app built from this
  change built both of Advanced Warfare's libraries from nothing in 711 s
  (the four added tables say `r = 8`, `19`, `20`, `10`).
- **A thread's stack that the unwinder cannot finish no longer ends the run
  (C0062), untested on the phone.** A motorola XT2611-1 (Snapdragon SM8845,
  Android 17) died twice of SIGILL (si_code 2, ILL_ILLOPN) in MW3 0.1.16 at
  `libmw3.so+0x55604c`, the `autia1716` with which the NDK's libunwind checks
  a frame's signed return address. It happened as level sp_intro loaded,
  while the stall watch wrote every thread's stack from SIGUSR1. A processor
  with FEAT_FPAC traps a check that fails; without it the walk goes on with
  a bad address. The fault handler's own walk then took the same SIGILL with
  SIGILL blocked, which killed the process before its report. A walk now runs
  under `runtime/unwind_guard.h`: a SIGILL, SIGSEGV or SIGBUS inside it ends
  the walk (the frames so far are printed, with a line saying it ended), and
  the run goes on. Every title's runtime has it. Checked with
  `unwind-guard-test` on the PC, and in qemu-aarch64 `-cpu max`, where the NDK
  r28 libunwind re-checking an already-checked return address takes this
  SIGILL at its `autia1716`.
- **The driver self-test waits for its frame before reading it back, so a
  Mali's own driver passes it.** The test's render pass had no dependency
  from its colour writes to the copy after it, and the copy then read the
  image before a tiler had stored its tiles: every pixel came back black
  (#000000 or #020000), the clear colour too, on every Mali in the players'
  logs (G57, G77, G715, G925), while the game drew on the K56's driver and a
  G715 player played at 60 FPS on his, and the app told them that no driver
  had passed. Seen on a Skyth
  K56 (Mali-G57 MC1, r41p0): 9135b0d2 fails the test with six black pixels,
  this change passes it with all six right
  (`runtime/gpu/vulkan/selftest.cpp`: a subpass dependency to the transfer
  and a barrier from the copy to the host).
- **exit() from a driver or the title ends the run with a report instead of
  a crash in Android's audio library (C0057), untested on the phone.** A
  Retroid Pocket 4 Pro (Mali-G77, Android 13) on its own Vulkan driver died
  of SIGSEGV on a binder thread in `libaudioclient_aidl_conversion.so`,
  reading the audio-format table at address 0x1c8: bucket 57 of 97 in a
  table whose buckets were gone, which is what C++ leaves after the table's
  destructor. Only exit() runs those destructors, and it runs them while
  every other thread carries on; the runtime never calls it (it ends with
  `_exit`, the app kills its process), and the same log has the Mali
  compiler's instruction-selection dump ending `In function:
  __start__position_shader` (LLVM's `Cannot select` error), which LLVM up
  to release 10 follows with exit(1) (abort() from 11 on; which one this
  driver has is not known). Now every audio
  stream that opens, and a second later, registers a handler that runs
  before those destructors: exit() from anywhere logs "exit() was called"
  with the caller's backtrace and the end-of-run reports, and the process
  ends with exit code 6 without destructors (`exit_guard.h`,
  `android/audio.cpp`; the guest's KeBugCheck and HalReturnToFirmware end
  with 6 too, not 4 and 0). The run still ends; what changes is that it no
  longer crashes in the audio library, and the log names who ended it. An
  error the audio stream reports after it was closed no longer reopens it.
  Checked with `exit-guard-test` on the PC, not on a phone.
- **A game with no network chosen listens on the loopback only, and Windows
  no longer asks about it.** With `MW2_NETWORK` unset or `none`, every
  title's sockets were bound to the address it asked for, 0.0.0.0 (Call of
  Duty 4's multiplayer: UDP 31000, 31001 and 31013), so Windows Firewall
  asked about each new build that started, and the network could reach the
  packet parsers of a game that had chosen none. Only Modern Warfare 3's and
  Advanced Warfare's multiplayer kept them on 127.0.0.1; now every title
  does, and drops what it sends anywhere else, as they did: system link
  with `none` stays on the machine, as documented. lan, server and steam
  are unchanged (`NetDll_bind`, `NetDll_sendto`,
  [multiplayer.md](docs/multiplayer.md)). Call of Duty 4's multiplayer on the
  PC, from a new path with no firewall rule: 127.0.0.1 only, no prompt, a
  System Link game created and Backlot loaded; through the relay, a second
  copy listed the first's System Link game, joined, and both spawned in one
  Team Deathmatch.
- **A fix for the Mali-G610 black screen, untested on a Mali phone
  (aw-recomp #2).** A Mali-G610 at driver r32p1 (Dimensity 8100) aborted the
  whole process, "LLVM ERROR: Cannot select ... In function
  __start__position_shader", building the vertex program 798D0AC0CE591FE9
  that Advanced Warfare, Modern Warfare 2 and Modern Warfare 3 share; the
  black screen and "not responding" the player described fit that abort.
  The program sets r0.x to the largest float and exports the square root of
  its negative to the position: a NaN the game makes on purpose to throw the
  vertex away, which Mesa's dump of the module shows folded to a constant
  `(nan, nan, nan, nan)`. On a Mali (vendor 0x13B5) the vertex shaders now
  turn a position with a NaN in any component into one far outside the clip
  volume before the window transform, tested on the bits so that no
  fast-math rule can drop the test (`shader::Translate`'s `finitePosition`,
  `vk::pipeline::FinitePosition`; `MW2_FINITE_POSITION=0|1` says otherwise,
  either way; `translate-shader --finite-position`, and the `vertex` variant of
  `tools/malioc_shaders.py`, give a Mali's module). Every other GPU gets the
  modules it had, word for word: every captured vertex shader of Modern
  Warfare 2, Call of Duty 4, Advanced Warfare, Black Ops III and World at War
  translates to the same SPIR-V as before with the option off
  (`vertex-position` test for the option itself). Nobody here has a
  Mali-G610: what was checked is the module and PC runs with the option forced
  on, not a phone.
- **A failed driver self-test names every pixel that was wrong**, not the
  first (`selftest.cpp`). A Galaxy A35's own Mali-G68 driver (r38p1) failed
  "white blended over red came out #000000" and the log could not say whether
  the other five checks passed.
- **Call of Duty 4: no white bushes, rocks and water at the start of
  Blackout (cod4-recomp #2).** The console does not run an instruction whose
  predicate fails, and the shader translator, which runs every instruction
  and suppresses its writes, still let a predicated scalar `setp` write the
  predicate. The title's sun shadow has one in the half that reads the far
  cascade, so the near cascade's pixels went on into the blend between the
  two and some came out several times too bright. The predicate is now
  stored under the instruction's condition like any other write
  (`StorePredicate`, `predicated-setp-test`). Seen on the PC (RTX 5080) at
  Blackout's start before and after; F.N.G.'s first room is unchanged. Of the
  captured programs only Call of Duty 4's pixel shaders with such a `setp`
  translate to another module
  ([shaders.md](docs/shaders.md#predication)).
- **Advanced Warfare: the rail guns at the end of Armada turn under a finger
  (C0020).** Looking by touch turns the view by an angle, and the level's
  script turns those guns by the rate the right stick is turning the view at
  (the title keeps it beside its aim assist, `sub_82106260`), not by the
  view: the view's angles counted the swipes and the guns stood still, so the
  mission could not be finished without a stick. In the campaign a finger's
  (and the gyroscope's) turn is now on the right stick as well; the function
  that works that rate out runs with it (`T_AimAssist_TurnByStick`,
  `runtime/mouse_look.cpp`), the angles it turned are put back, and the rest
  of the aim assist has a stick at rest, so the view turns by the finger's
  angle alone as before. A stick the player is holding over (a controller's,
  the on-screen one) is left as it is. That stick is scaled for the guns
  (full at 20 degrees a second of swipe): by the view's 260 a whole screen's
  swipe moved them a degree or two. Played to the section's end by touch
  turns alone, both cargo ships, on Windows (`MW2_TOUCH_LOOK=1`, from the
  `rail_gun` start point) and on the Flip 2 by fingers on the glass
  (`adb shell input`); on foot the same swipes turn the view by the same
  angle as the published build on the Flip (25.957 degrees for 2 cm, 2.739
  down the sights), and `MW2_TRACE_LOOK` says what the stick would have
  added and had put back. Every other executable compiles the touched files
  to the objects it had (compared with the commit before, Windows and
  Android, as the two multiplayer executables and Modern Warfare 3).
- **A movie's sound under a busy processor on Android (aw-recomp#6).** Bink's
  sound thread (the title names it "Bink Snd") feeds a movie's sound to
  XAudio2, which plays silence where it is late, and it ran as an ordinary
  game thread beside the frame threads on the performance cores. A player's
  Snapdragon 730G (two fast cores) heard the mission movies break up while
  the level loaded behind them, and normal sound in play. The thread
  now gets Android's audio priority, as XAudio2's own do
  (`kernel::NameThread`, `android::perf::RaiseAudioPriority`). Measured on
  the AYN Thor with the title held to two cores (`MW2_CORES_*=0x18`),
  Seoul's loading movie: the thread at -16, no gap in the movie's sound
  before or after, 112.2 and 110.1 frames a second; the Thor did not
  reproduce the break-up itself, so the 730G is not yet confirmed.
- **A disc read error ("dirty disc") is said instead of closing the app
  without a word (C0033, C0035, C0050).** A title that cannot read part of
  its disc reports a dirty disc and quits; the app closed about two seconds
  later with nothing on screen, and players blamed the graphics driver. Now
  the launcher reads the last run's log when it comes back and, for a run
  that logged `the title reported a dirty disc`, says once that the game
  could not read part of the .iso file, that the image is damaged,
  incomplete or not a copy of the supported disc, that it is not the driver,
  what to do (make the image again from your own disc; the supported disc's
  size; the size of the player's file), with View log and Choose another
  file, in 14 languages and for every game (`DirtyDisc.kt`). The setup
  holds a picked image to the supported disc before the build
  (`DiscCheck.kt`): its size against the whole image's and that of its game
  partition alone, and that every file of the disc lies inside it (an image
  cut short says by how much); one that differs is warned about with what
  was checked, and can be used anyway. An image of the whole disc's size is
  then compared with the supported disc's SHA-256 in the background, with
  progress on the setup's screen; the dirty-disc message says when an image
  was found identical, as the image is then not the cause
  ([android.md](docs/android.md#a-disc-read-error-dirty-disc)).
- **A cut-short image is a dirty disc for Call of Duty 4 as well.** Its
  engine does not ask the console for the error screen: a missing zone is
  `Com_Error` ("Could not find zone"), the message is left as launch data
  and the title starts its own executable again, which the app took for the
  other executable and ran as a new run. That run, the newest in the log,
  said nothing of the disc, and the screen stayed black. The image's reader
  now keeps the files its directories name whose data lies past the end of
  the copy (`Source::CutOff`, `ReadVolume::CutOff`); a title that is refused
  one and then ends on an error this way gets the same line in the log and
  its run ends, instead of starting again (`runtime/kernel/dirty_disc.h`).
- **Black Ops: dead soldiers lie down instead of standing in their bind
  pose.** The title asks whether a pose has a ragdoll with a signed
  "handle > 0", and the handle is the ragdoll body's address, in memory
  from `NtAllocateVirtualMemory`: below 0x80000000 on the console, in the
  general heap above it here, so the ragdoll never posed the skeleton.
  Black Ops' virtual memory is now at 0x40000000, as the console's is; the
  other titles keep their heap
  ([docs/BO1-BRINGUP.md](docs/BO1-BRINGUP.md)).
- **Rumble on the phone's vibrator follows the shot and holds through
  sustained fire (C0031).** The title sets the motors every frame. The app
  started a new 160 ms vibration for every change (24 for one M4 shot in
  Call of Duty 4's The Bog on the Retroid Pocket Flip 2, each one replaced
  17 ms in), and nothing while a speed held: a 1.5 s burst holds the heavy
  motor at full speed for 1.5 s, and the phone vibrated for its first
  160 ms and was still for the next 1.36 s. Now a rise starts at once, rest
  stops at once, a fall is applied at most every 50 ms (8 vibrations for
  that shot), and a held speed is renewed every 120 ms: the burst vibrates
  for its whole 1.9 s on the Flip 2. A pause cancels it (`RumbleMotor.kt`,
  `RumbleMotorTest`). The same in v0.1.14: the title's own rumble did not
  change between v0.1.14 and v0.1.15 (`MW2_RUMBLE_TRACE=1` logs every
  `XamInputSetState`; the same 12 shots traced with both builds' game code
  are the same frames and speeds, [gameplay.md](docs/gameplay.md#controllers)).
- **Black Ops III no longer writes past the end of a reservation.** Its
  console library's heap counts its blocks from 64 KB boundaries and wrote
  two bytes past its 704 KB reservation, into whatever lay behind it (in
  Shadows of Evil a thread's stack block). The console reserves at
  multiples of 64 KB when a reservation asks for large pages, as all of
  this title's do, and so does the kernel now for this title; the other
  titles keep 4 KB. `MW2_RESERVE_GUARD` sees nothing written past any
  reservation in Shadows of Evil, The Giant or a match on Combine, where
  it saw the two bytes in each before (`kernel_memory_bo3_test`;
  [docs/BO3-BRINGUP.md](docs/BO3-BRINGUP.md)).
- **The held weapon no longer vanishes for a few frames on a first visit
  while its new shaders compile.** As its lighting changes (Advanced
  Warfare's Solar, walking into the shade) every part of the weapon and
  arms takes a new vertex and pixel shader at once, seven pipelines, more
  than the compile workers, so their draws were skipped for one to five
  frames. Under "Compile shaders in the background" an object drawn the
  frame before is now drawn with the shaders, pipeline, pixel constants and
  textures it had until its own pipeline is built, with no wait
  (`State::drawn`, `NoStandIn`; `MW2_STAND_IN=0` is the old way). With
  the new shaders' pixel constants and textures the old pair drew the
  weapon black, then cyan, so it reads those of its last frame (every
  texture slot it sampled). On an AYN Thor, fresh installs,
  `aw-shadows`, five runs: no weapon part skipped, no black or cyan frame
  in the frame strips, 117.8–118.4 frames a second (v0.1.15: 117.6), the
  longest frame 77–111 ms (102), but for the suite's run, failed on pacing
  by four 250 ms waits for the window to take a frame (none in any other
  run; the rerun passed). The visualqa suite passes otherwise on both
  phones; the Flip 2's longest frames over v0.1.15 (`cod4-campaign`) are
  the title presenting late with the renderer idle, 76–79 ms on repeats.
  What each object was drawn with is written one draw after the other, a
  frame's, and read only by a draw whose pipeline is compiling
  (`DrawnBefore`): kept in one table that every draw looked up and
  rewrote, it cost Modern Warfare 2 and 3 a frame a second and more on
  the AYN Thor, whose renderer thread is busy all the time
  (`mw2-campaign`, 5,500 draws a frame in play). On the Thor, v0.1.15
  against this, four runs each in turn: `mw2-campaign` 115.2–115.6 frames
  a second against 114.5–115.0 (114.4 and 114.7 with the table),
  `mw3-campaign` 116.2–116.5 against 115.9–116.1 (114.9 twice with the
  table); with nothing kept at all `mw2-campaign` ran 115.1 and 115.5
  between two runs of this at 115.1 and 115.0. The Flip 2 holds 60 in
  both ([docs/rendering.md](docs/rendering.md#pipelines)).
- **Modern Warfare 2 and 3: the glow has its soft edge.** The glow is the
  bright parts of the scene at a quarter size, blurred twice by a pixel
  shader that reads the copy before it through a fetch that linearises.
  The console undoes its own piecewise gamma curve there; the sRGB view
  that stood in for it returned the dark values, which are most of a
  glow, at a third to four fifths (0.93 and 0.82 of the light of the two
  copies measured in `roadkill`). These two titles now sample the copy as
  it is stored and undo the console's curve in the shader
  (`bindings::kPiecewiseReadBack`): the glow round a
  sunlit wall is up to 8 of 255 brighter, 7% of that frame brighter by 1
  or more. Call of Duty 4 and Advanced Warfare bind no such copy and their
  shaders are the same words as before. The curve's numbers are in one
  place for both directions, with a test (`ctest`'s `pwl-gamma`;
  [docs/rendering.md](docs/rendering.md#gamma)). Only the pixel shaders
  that read such a copy undo the curve, in the slot they read it in
  (seven in `roadkill`, two in `trainer`; `bindings::ReadBackProgram`):
  undone after every fetch of every pixel shader, as it first was, the
  two titles' shaders were 17.5% longer (the 1,656 of `trainer`), their
  pipelines took half as long again to compile (`mw2-campaign` on a fresh
  install: 14.0 s to 20.3 s on the AYN Thor, 26.9 s to 38.5 s on the
  Retroid Pocket Flip 2) and the graphics chip a tenth longer a frame (4.7
  to 5.2 ms, 10.7 to 11.3 ms); the Thor's release-gate runs were 113.4 and
  113.6 frames a second against v0.1.15's 115.5 and 115.4. Now every
  other shader is the one v0.1.15 had, bit for bit; on the
  Flip 2 `mw2-campaign` compiles in 27.7 s at 10.9 ms a frame, and a
  second start has them from the shader cache. The glow keeps what
  it gained: of the light of the bright parts, the second blur holds 0.78
  (0.56 through the sRGB view; `trainer` on Windows, the three copies of
  a frame dumped by `MW2_DUMP_RESOLVES`).
- **`setup\setup.cmd` with nobody at the keyboard no longer stops at its
  first question.** Started without `-Yes` from a scheduled task, another
  program or `powershell -NonInteractive`, the script took the run for an
  interactive one and ended in "You cannot call a method on a null-valued
  expression" (every game). Its questions now take their defaults when
  there is nothing to read, as with `-Yes`; answers piped in are still
  read (`tests/setup_noninteractive_test.py`). `setup/setup.sh` already
  looked for a terminal.
- **Advanced Warfare with the title update: Xbox Live said "The Call of
  Duty: Advanced Warfare service is not available at this time".** The
  updated multiplayer asks for its playlists and settings under other
  names than the disc's (`playlists_tu20.aggr`, `social_tu20.cfg`) and
  reads another version of the playlist file, which counts its recipes and
  must hold at least one; the stand-in for the publisher's servers
  answered only the disc's. Every player with the map packs was affected,
  since they shipped. On Windows through the relay, two copies with title
  update 17: Find Match lists the playlists, the second copy finds the
  first's lobby, and a Team Deathmatch on Solar starts for both; the
  disc's multiplayer does the same as before, and Local Play and Exo
  Zombies in System Link with bots are unchanged. Exo Zombies' own Xbox
  Live menu now opens too, but its Find Match lists the multiplayer's
  playlists: play Exo Zombies with others through System Link. The
  runtime only: no rebuild (`tests/demonware_test.cpp`, twice;
  [docs/AW-BRINGUP.md](docs/AW-BRINGUP.md), "Xbox Live with the title
  update").
- **Advanced Warfare's multiplayer with the title update stopped at "unknown
  function" (C0022).** The Exo Zombies bots' script (C0016) was loaded in
  every game type, and it calls into the zombies' own scripts, which only
  Exo Zombies loads; the game links a script as it loads, so the virtual
  lobby behind the menus ended with "unknown function" and the title
  started again showing it. The script is now loaded in the zombies game
  type alone (`runtime/aw_game_type.h`, `tests/aw_game_type_test.cpp`). On
  Windows with title update 17 and the owner's packs: Local Play's lobby
  stopped at the error before, and with the change opens, a Team
  Deathmatch on Retreat starts, and in Exo Zombies (System Link, three
  bots) the bots still buy weapons. The runtime only: no rebuild.
- **Characters were lit from the wrong side; the game code is rebuilt once
  on update.** The recompiler packed animated models' normals and tangents
  with two axes swapped after the games skin them on the processor (and
  its unpack added the fourth component to 3.0 where Xenia adds 1.0), so
  the light seemed to come from the wrong side: in Call of Duty 4's first
  level Gaz, facing a lit window, had his back lit. The pack now matches
  its unpack and Xenia's tests. This changes the game code of Modern
  Warfare 2, Modern Warfare 3, Call of Duty 4, Advanced Warfare and Black
  Ops III, so the app builds it again once after the update, with build
  tools 3 (`toolchain-v3`, the recompiler with the fix)
  ([docs/building.md](docs/building.md#local-changes-to-xenonrecomp);
  before and after on the AYN Thor:
  [docs/rendering.md](docs/rendering.md#characters-normals-the-2_10_10_10-pack)).
  The release tool's gate 4 now refuses build tools made from another
  recompiler patch or commit than the apps'
  (`tests/release_toolchain_test.py`).
- **A game window behind another ran at half its rate on Windows 11**, where
  a covered window's process loses the 1 ms timer: the process now asks to
  keep it (`runtime/platform.cpp`). Every title: Modern Warfare 3's campaign
  built before the change presented 31 to 33 frames a second in its menus
  behind another window, and 60 once the same request was made for that
  process from outside (two runs each way).
- **World at War's multiplayer lost the match it hosted with no network**
  (`EXE_LOSTCONNECTION`): its link reads as up, as Call of Duty 4's does
  (`runtime/kernel/net.cpp`).
- **Black Ops: the screen no longer goes black at a hit (private).** The
  title halves a picture by resolving a surface drawn with one sample a
  pixel as a multisampled one (4x at half the pitch): the graded scene, for
  the blur a first hit lays over the screen, and every frame the surface
  its glow starts from. A surface here is an image per sample count, so the
  resolve found none and was skipped ("resolve of a surface never drawn
  into", 6,720 times in the owner's Thor log), and the blur was of a
  texture nothing had written: Kino der Toten went black for about a second
  at the first hit and faded back as the blur did, with or without
  pipelines compiling. Such a resolve is now a half-size copy of the
  surface that is there (`runtime/gpu/vulkan/renderer_resolve.cpp`). On
  Windows and on the AYN Thor: the hit is the red blur and the room stays
  visible (the Thor's Kino run skipped one resolve where the owner's log
  has 6,720) ([docs/BO1-BRINGUP.md](docs/BO1-BRINGUP.md)).
- **Setup and the installer accept the same Modern Warfare 3 disc.** The app's
  check of a disc took both packagings of the campaign executable
  (`d90bc8d9…`, executable version 22, the bring-up's, and `e94de720…`, the
  USA/Europe disc's, version 2), but the installer in the runtime takes the
  one it was built with, and a test app built without `MW3_XEX_SHA256` fell
  back to `d90bc8d9…` while a release is built with `e94de720…`: a player
  whose disc passed setup's check was refused with "not a disc this build was
  made from". CMake now falls back to `e94de720…` (the release's), and the
  app's check takes the one the build installs (`MW3_XEX_SHA256`, else
  `mw3/tu0`, else the release's), so a disc of the other packaging is refused
  by setup with its version and the one supported. ctest's `xex-hashes`
  (`tests/xex_hashes_test.cmake`) holds the hashes of every game in
  CMakeLists.txt, the app's kit, the release workflow and
  `update_test_apks.sh` together; `KitDiscsTest` has the discs each game's
  setup accepts.

### Added
- **A notice when a mode needs Xbox LIVE and the run is not on it.** The
  title's request to sign the first controller in is answered with why the
  player is not on Xbox LIVE (no network chosen, a network that did not
  start, or one that carries no Xbox LIVE for the game): a screen on Windows
  and Linux, a line over the game on Android
  ([docs/multiplayer.md](docs/multiplayer.md#the-notice-when-a-run-cannot-go-online)).
- **Advanced Warfare: a voice language in Settings (C0023).** Settings →
  Voice language offers the install disc's Spanish (Spain and Latin
  America), French, German, Italian, Brazilian Portuguese, Polish and
  Russian: the story films and the game's menus in that language. The
  squad's battle chatter, the levels' text, the radio during missions and
  multiplayer stay English, as the discs have them only in English, and the
  setting says so. The installer now copies the install disc's language
  folders (about 7 MB each); a game installed before that gets them copied
  from the install disc when a language is chosen, with nothing
  reinstalled. Seen on the AYN Thor told Spanish: Seoul's film in Spanish,
  the menus in Spanish, the drop pod's radio in English, 119.8 frames a
  second against 120.0 told English in the same scene
  ([docs/languages.md](docs/languages.md)).
- **The release tool keeps a game that is not released out of the public
  repositories.** Its files are named in a list the filter drops with them,
  its lines in shared files are marked and taken out, a commit message that
  names it is replaced, and `sync` refuses a mirror in which a path, a
  message or a text still names it
  ([docs/android-releases.md](docs/android-releases.md#games-that-are-not-released),
  `tests/release_unreleased_test.py`).
- **A player's own driver that does not run the game is put to them.** When
  the driver in use is the player's choice and the catalog calls it broken
  for the chip and game (Qualcomm's V@0800.71 on a Snapdragon 8 Elite in
  Advanced Warfare, which crashed in `libllvm-qgl.so` at every start), or
  its last two runs in a row crashed inside the driver's files or before
  their first frame at the driver's start-up steps, the launcher's next
  start asks once: the driver, what happened, the driver recommended for
  the phone, **Use recommended** (the app selects and tests it; the
  player's stays installed), **Keep mine** (not asked again for that
  version) and **Log**. The choice is never switched without the player.
  Runs are judged from Android's record of each end (the tombstone's
  frames, Android 12 on) and the run's own start-up steps and fault report
  in `game.log`; a crash in the game's code does not count
  (`DriverRescue.kt`, `DriverRescueTest` from three players' crashes;
  `MW2_DEBUG_CRASH_IN_DRIVER=1` crashes a run inside the driver to check
  it; docs/android.md, section 6).
- **Exo Zombies bots buy weapons and ammo** (AW title update 17): a script
  of the port's own sends each bot to a weapon station it can afford and
  presses use, so the game's own `wallbuythink` takes its points and gives
  the weapon or refills its ammo; at a station whose trigger its paths do
  not reach (Outbreak's M182 SPR) it uses the station as a press would.
  `MW2_ZOMBIE_BOTS=0` turns it off. Seen with the app's Bots in System Link,
  on Windows and on an AYN Thor to round 3, at 119.6 frames a second against
  119.8 without it; bots do not join Local Play (docs/AW-BRINGUP.md).
- **The app chooses the graphics driver, proves it, and falls back.** Each
  app carries a catalog of drivers with a pinned SHA-256 each
  (`android/drivers/catalog.json`, checked by `tools/driver_catalog.py`),
  reads the phone's chip, takes the best ranked driver for it and the game
  (the copy it carries, or a download, asked for first on mobile data) and
  runs a self-test in a process of its own before using it: the device made
  as a run makes it and a frame drawn off screen and compared, with shaders
  that ask of the driver nothing the renderer's own do not (K11MCH1's
  Turnip v26.0.0 R7 and R8, which run the games, had crashed on a vertex
  shader no game builds; ctest's `selftest-shaders`). A driver that
  fails is written down and the next is tried. A run whose renderer cannot
  start on an app-chosen driver switches to the next and starts again; a
  run that presents frames of one colour for a minute or of moving speckle
  for twenty seconds asks the player ("Is the picture wrong?") and never
  switches by itself. A driver the player chose is kept. The watch's rules
  were measured on 19,006 looks at 102 recordings of the five games: no
  recording is accused wherever the watch begins, and the worst twenty
  seconds hold 6 speckle looks where 32 are wanted
  (`tools/frame_watch_calibrate.py`, `FrameWatchTest`, ctest's
  `picture-probe`; docs/android.md, section 6).
- **Drivers from anywhere.** Settings → Graphics driver takes a zip from a
  file, from an `https://` link, or shared from another app, lists the
  catalog's other drivers for the chip with a download each, warns with the
  SHA-256 before unpacking one the catalog does not know, and self-tests
  whatever arrives. Qualcomm's repackaged drivers are linked to, never
  carried or chosen by the app.
- **Compile all shaders at boot shows how far it is.** The compile before
  the first frame was minutes of a black screen with nothing on it (1,064
  pipelines one at a time on a Galaxy A35's Mali-G68, mw2 #4), which looked
  like a freeze. A card over the screen now counts them with a bar, and says
  whether it is a one-time wait or one that comes back at every start; the
  "no picture yet" message waits while it goes on (`BootCompile.kt`,
  tested in `BootCompileTest`).
- **A Mali keeps its pipeline cache between runs from driver r38 on.** It
  was used within a run only on every Mali, so every start compiled every
  shader again. The reason given in October ("known driver deadlocks") came
  from a change that also removed the lock every creation waited on, and no
  log has shown a reloaded cache failing on a Mali; drivers older than r38
  still keep it within the run unless Settings → Keep pipeline cache between
  runs is on, and `MW2_PERSIST_PIPELINE_CACHE=0` refuses it under any. A
  cache read back now reaches the driver only when the driver's own
  `VkPipelineCacheHeaderVersionOne` names this device and its
  pipelineCacheUUID, besides the runtime's header
  (`runtime/gpu/vulkan/pipeline_cache_rules.h`, tested in
  `tests/pipeline_cache_test.cpp`). A Mali is still given one pipeline
  creation at a time under every driver.
- **Aim when firing (touch)** (off to begin with; Settings → Controls and the
  game's menu, Touch look and gyroscope; asked for by a player who plays with
  touch only and has no third thumb for Aim). The on-screen Fire button also
  aims: pressing it holds the left trigger at once and the right trigger
  after a delay that lets the sights come up (**Aim before the shot**, 200 ms
  to begin with, 0 to 500 ms); letting go of Fire lets go of both. A tap on
  Fire shorter than the delay still shoots (the right trigger is held for at
  least 70 ms, then both go up). Aim already held or toggled on when Fire goes
  down: Fire is what it was, the sights are the player's. Dragging the thumb
  on Fire to look keeps working; a controller, and the tap on the look area,
  are untouched, and the Aim button lights while Fire holds it. The rules are
  in `AimWhenFiring.kt` (`AimWhenFiringTest`), measured on a Retroid Pocket
  Flip 2 in Call of Duty 4's campaign by `tools/aim_fire.py` (Aim at 14 to 24
  ms after the finger, the first shot at 214 to 224 ms, both let go with the
  finger; the sights there take about 240 ms to come up,
  [docs/android.md](docs/android.md#aim-when-firing-touch)); `MW2_TRACE_LOOK=1`
  now also logs `trigger:` lines (what the game's poll saw of the triggers)
  and the time of each `look:` line.
- **Floating movement stick and auto-sprint for touch** (both off to begin
  with; Settings → Controls and the game's menu, Touch look and gyroscope;
  asked for in an issue on the Advanced Warfare repository and by the same
  player as Aim when firing). **Floating movement stick**: the movement stick
  is put down wherever the left thumb first touches the left side of the
  screen where no button is, and the push is measured from there, as
  Call of Duty: Mobile's is (the right half is the look area already, so it is
  the left stick that floats); the base is drawn under the thumb and not at
  all while nothing touches it. **Auto-sprint**: the stick held at 90% of its
  radius or more for 300 ms presses the game's sprint, the left stick's click,
  for the player, and pulling it back below 70% or lifting the thumb lets go;
  the Run button lights while the stick holds it. The rules are in
  `MoveStick.kt` (`MoveStickTest`); `tools/move_stick.py` checks them on a
  phone, and `MW2_TRACE_LOOK=1` now also logs `stick:` lines (the left
  stick's push and its click as the game's poll saw them).
- **Invert looking left and right, and up and down, for touch and the
  gyroscope.** The one switch ("Invert looking up and down", touch only)
  is two: **Invert looking left and right** and **Invert looking up and
  down**, each applied to a finger on the look area and to the gyroscope,
  under Settings → Controls and in the game's menu. Whoever had the old
  switch on has Invert up and down on (their touch look is as it was; the
  gyroscope follows it now). A third switch, **Controller: invert the right
  stick left and right** (off to begin with), is for a physical controller:
  Modern Warfare 2 and 3, Call of Duty 4, Advanced Warfare and Black Ops III
  each have their own invert option for up and down and none for left and
  right, so up and down is left to the game's own option, and the setting
  says so. The signs are in `LookInvert.kt`, tested in `LookInvertTest`.
- **The app in thirteen more languages.** All five apps follow the phone's
  language: Spanish, Portuguese (Brazil), French, German, Italian, Russian,
  Polish, Turkish, Arabic (right to left), Simplified Chinese, Japanese,
  Korean and Indonesian, besides English (`values-<locale>/` in main and in
  each game's flavour). The performance card, the console command dialog,
  the TU6 download and a few install and driver messages, which were written
  in code, are string resources now. `LocaleResourcesTest` checks that every
  translation keeps its English's format placeholders and formats with its
  arguments. The setup screen's buttons grow with a longer label.
- **Black Ops III in the phone's language.** Its disc, title update 5 and
  Compatibility Packs hold nine languages; the runtime now tells the title
  the dashboard language and locale it is given (`MW2_LANGUAGE`,
  `MW2_LOCALE`), and the BO3 app gives the phone's: German, French, Italian,
  Spanish (Spain, or the Americas'), Portuguese (Brazil), Polish and Russian.
  The other four games' discs hold one language, English
  ([docs/languages.md](docs/languages.md)).
- **Black Ops III is set up like the other four games.** Its app's one
  large button, **SET UP THE GAME**, leads through four steps: the disc's
  `.iso`; the player's title update 5 and Compatibility Packs 1 and 2,
  chosen as the console's folder `4156091D` (each package checked, and what
  is still missing or is no Black Ops III package said by name on the
  screen); the build; the optional map packs. It replaces the old install
  screen (still under **Repair / rebuild**). The app has the others' Log as
  a file, Report a problem (the form of `yassinsolim/bo3-recomp`), the
  Discord entry, the update check against that repository's releases, and
  performance reports (the relay takes `bo3` and the mode `zombies`).
- **Our Discord server.** Help, news and requests have a place now:
  [yassin.app/discord](https://yassin.app/discord). Each of the four
  READMEs has a Discord badge at the top and a line under Official
  downloads (bugs still go to GitHub, with the log attached: LOG -> SHARE),
  the issue forms have an "Ask on Discord" link beside the FAQs, and the app
  has **JOIN OUR DISCORD** under Help and settings (all four games), which
  opens the server's link.
- **Releases are announced on Discord.** When a release is published, a
  short message goes to the server's Releases channel: the game, the
  version, whether the game code is built again, the headline changes from
  the notes and the link
  (`.github/workflows/announce-release.yml`, `tools/release/announce.py`).
  `release.py announce --dry-run` prints the message and sends nothing
  ([docs/android-releases.md](docs/android-releases.md#the-discord-announcement)).
- **Anonymous performance reports, if you say yes (all four games on
  Android).** So the settings can be tuned for chips nobody on the project
  owns, the app can send a short report after each session: the phone model,
  chip, graphics chip and driver, Android, app and game version, the game,
  mode and map, the minutes played, the average FPS and 1% low, whether the
  graphics chip or the processor held it back, the graphics settings in use,
  how hot the phone got, and a random number that changes every month.
  Nothing else, and nothing at all unless you turn it on: the app asks once,
  after your first session, on one screen that lists every field and shows an
  example, and only once the server is there to take reports. **Settings,
  Network, Performance reports** has the switch and **Reports sent**, every
  report that left the phone. The server keeps no IP address, deletes
  reports after 12 months, and publishes medians for groups of at least five
  phones at `mw3.yassin.app/perf` ([PRIVACY.md](PRIVACY.md),
  [docs/perf-reports.md](docs/perf-reports.md)).
- **The relay can take those reports** (`--perf-port`, `--perf-db`;
  `relay/src/perf.rs`): `POST /perf`, `GET /perf/summary`, a page at `/perf`,
  SQLite beside it, a rate limit for each address held in memory only, a
  2,048-byte cap. `relay/perf-setup.sh` puts Caddy in front of it and takes
  it away again.

- **Players are told they can remove the build tools.** The setup's
  Ready to play screen, the build-finished message and the four READMEs
  say that **CoD recompilation build tools** can be uninstalled once the
  game is built, only when no port is building (all four share it), and that
  a later update needing a rebuild downloads it again and has Android ask
  to install it.

### Changed
- **A black screen says why in the log.** Ten seconds without a new frame
  on screen (then 20, 40, 80...) writes a `stall:` line naming where the
  frame is held: the title not swapping, the ring consumer stuck in one
  batch, a pipeline the driver is still compiling, or the window thread
  waiting on the driver. Asked by a Retroid Pocket 4 Pro (Mali-G77) whose
  campaign never showed a frame.
- **Phones whose little cores are clocked near their big ones keep the game
  on the big ones.** The cores were sorted by clock, and a Dimensity 1100's
  2.0 GHz Cortex-A55s, 77% of its A78s' 2.6, counted as performance cores:
  the game's threads ran on the four little cores alone. They are sorted by
  the kernel's capacity now, and the log's `cpu:` line says which went where.
- **The public mirrors take Black Ops III's source.** `release.py sync`
  refused every mirror once `bo3` was merged into `android`, for any path
  naming the game. The owner decided Black Ops III goes public, so its code,
  configuration and docs are now mirrored like Advanced Warfare's were
  before its first release; its game folders (`bo3/`, `ppc_bo3*`) are
  dropped by the filter and refused by `tools/check_no_game_files.py` and
  the history check
  ([docs/android-releases.md](docs/android-releases.md#what-must-not-reach-the-public-repositories)).
- **The release's driver gate knows the project's own Turnip.** Since the
  API 29 Turnip went into the apps (`turnip_api29.zip`, for Android 10 and
  the Adreno 8xx), `release.py`'s gate 3 refused every draft: it held every
  driver package to the community Turnip's SHA-256. It now wants both: the
  community one by its SHA-256, the project's by the Mesa commit
  `android/build_turnip.sh` pins (its `meta.json`), and no other
  ([docs/android-releases.md](docs/android-releases.md#the-automated-procedure)).
- **Looking by touch turns the view by your finger, not by a stick (all
  four games on Android).** A player without a controller wrote that "the
  screen sensitivity is bad" and that he did not like "relying on a
  joystick touch control". The look area sent the finger's speed as the
  right stick, smoothed, and the game then treated it as a stick: measured
  in Call of Duty 4, a swipe of 2 cm turned the view between nothing and
  3.4 degrees by how fast it was made, and a slow one not at all. Now the
  whole right half of the screen, beside the buttons, turns the view by
  how far the finger moves: 13 degrees for a centimetre to begin with
  (about half a turn across the screen), the same slow or as a flick and
  at 30 or 60 frames a second, 26.0 degrees for 2 cm on an AYN Thor and a
  Retroid Pocket Flip 2 in every one of the four games, with no dead zone
  and no smoothing. The game takes it as an angle, the way the PC builds
  take the mouse; a sight's zoom slows it as it slows a controller.
  - **Settings**, on the app's start screen (**Settings → Controls**) and
    in a game (**Menu → Touch look and gyroscope**), each felt on the next
    swipe: the sensitivity in degrees a centimetre, up and down as a share
    of sideways, a share while Aim is held, inverting up and down.
  - **Firing while you look**: keep your thumb on **Fire** and drag it; it
    turns the view as the look area does. So do the other buttons on that
    side. **Tap the look area to fire** is an option.
  - **Gyroscope aiming**, off unless you turn it on: turning the phone
    turns the view, always or only while you aim, with its own
    sensitivity. Not yet played with a phone in hand.
  - The right stick that stood in the middle of the look area is hidden
    (**Edit controls** brings it back; the rest of a layout you arranged
    is kept), and the buttons on that side no longer lie over one another
    or run off a 16:9 screen. The look area is the half of the screen it
    is on; drag it across the middle in **Edit controls** for the left.
  - The old "Look sensitivity" sliders and "Look smoothing" are gone:
    they set the stick. Controllers are unchanged. No game code is built
    again. `MW2_TRACE_LOOK=1` logs the view as it turns and
    `tools/touch_look.py` measures it on a phone
    ([docs/android.md](docs/android.md#looking-by-touch)).
- **A bug report's game-code line lists every library, and what each was
  built for.** It named only the disc's campaign and multiplayer, so a log
  could not show whether Advanced Warfare's title-update multiplayer
  (`libawmp17game.so`) was built. It now lists it too (built on this device,
  `MISSING`, or `not needed (no title update added)`), and for every library
  the first twelve digits of the statement it was built for, with whether
  this app takes it or a rebuild is due.
- **The release's update gate is the player's.** The previous published APK
  builds the game code on the device and the release-signed new APK goes
  over it with `pm install -r` from a file on the device; the old
  `adb install -r` check stays as its pre-check
  ([docs/android-releases.md](docs/android-releases.md#the-update-as-a-player-does-it),
  `release.py published-apk`).
- **Setting the game up is one button (all four games on Android).** A new
  player asked which came first, "Build the game code" or "Install the game
  files", and whether the multiplayer was installed by itself: the launcher
  had both as entries of equal weight, in the reverse of the order they are
  done in, beside a Play button that could start nothing yet. Now the large
  button is **SET UP THE GAME** until the game can be played, and opens by
  itself the first time. It leads through numbered screens, each with one
  sentence and one button:
  1. **Pick your disc image**: the `.iso` is found on the device, chosen in
     the Files app, or tapped in a folder. It is checked before anything is
     built, and what is wrong is said in a sentence ("This is Modern Warfare
     3. This app is for Modern Warfare 2.", a disc with the multiplayer cut
     out, a version the app does not support, a cloud file that is not on
     the device). Advanced Warfare asks for its second disc in the same step.
  2. **Build the game**: one button builds the campaign and the multiplayer
     together, with one progress bar and the minutes left. It carries on in
     the background with a notification, and after a restart or a failure
     from where it stopped; a failure is one sentence, **Retry**, and
     **Share log** under it.
  3. **Optional: add your DLC**, skipped with one button.

  Then **PLAY**. The game plays from the `.iso` where it lies, so nothing is
  copied. An app updated over an older version with the game already set up
  opens on the main screen as before, with nothing to do again.
- **The main screen is Play, one line of status and three small groups.**
  "Ready - campaign and multiplayer installed" under **PLAY**; *Play options*
  (Multiplayer, Bots), *Extras* (Add DLC, Mods) and *Help and settings*
  (Graphics driver, Settings, Log, Report a problem, Check for updates,
  Repair / rebuild, Quit). The separate build and install screens are under
  **Repair / rebuild**, for another disc image, copying the files into the
  app or building again. The "TWO STEPS TO PLAY" text with its PC commands
  is gone from the app; PC setup is in each README's advanced section.
- **The first run shows how to open the menu.** One screen over the game:
  Menu at the top right (Select and Start together on a controller), where
  the settings are, how to quit. **OK** closes it, **Don't show again**
  closes it for good.
- **Log → Share sends a file.** `<game>-log-<version>-<date>.txt`, through
  the share list, which a bug report's form takes as an attachment; it went
  as up to 200,000 characters of text, more than an issue can hold. "Copy
  the end of the log" is there for chat apps. **Report a problem** on the
  main screen opens the report form with the game, the app's version and the
  device filled in.

### Docs
- **tools/visualqa: Solar's honeycomb is not a lattice of blocks.** The
  block check counted the wall's round holes and a rack of pipes, a block's
  size from further off, in up to 23 frames of a run of `aw-shadows` on the
  AYN Thor, on `8b7d1a6` as on `fff0519`. A frame's rectangles now have to
  fill 0.86 of their boxes in the middle one (a round hole fills 0.81 to
  0.85, the recorded lattices 0.87 to 1.00); the labelled set is 14 of 14
  caught and 24 of 24 passed with a run of that wall added
  ([visualqa.md](docs/visualqa.md)).
- **docs/AW-BRINGUP.md: the bright frame in Induction's pod** is the title's
  own screens gone for a frame, seen on Windows too when the display paces
  the title at 240 Hz and never at the console's 60; the constant behind it
  is not found. A tester's rectangle in a dash in the air is the slide's
  sprite under another name, which the hook already sizes.
- Issues on the four public repositories are now filed with a form: a bug report (game, app version, device, what happened, steps, the log, an optional screenshot or video) and a performance report (device, game, map or mode, the FPS seen, settings, the log). The log is required, and the form says how to get it (LOG, then SHARE, in the app; after a crash, open the app again first, the last run's log is kept). Blank issues are off, and the issue page links each game's README FAQ. The old text that sent players to the PC launcher's REPORT A BUG is gone (`.github/ISSUE_TEMPLATE/`).
- The four READMEs now have an "Official downloads" section: the only official APKs are on each project's GitHub releases page, re-uploaded APKs and game downloads are not ours, and the game is always built from your own disc.

### Fixed
- **Android records the thread that crashed, not the next watched write.**
  The last fault handler put the system's handlers back for the whole
  process and let the fault happen again, and in that window another
  thread's write to a page the GPU watch keeps read-only (hundreds a second
  while a level loads) went to the system as the crash: a Snapdragon 8
  Elite's AW 0.1.6 log (case C0009) had Qualcomm's shader compiler crash
  on a pipeline worker, the runtime's report of it, and Android's record of
  a SEGV_ACCERR at a page boundary on the title's Database thread. The
  handler now calls the system's from the crashing thread with its siginfo
  and context, and leaves the runtime's installed for the others
  (`runtime/signal_forward.h`, ctest's `signal-forward`). On a Retroid
  Pocket Flip 2, a harness with a crashing thread and a thread writing to a
  watched page: Android named the writing thread 10 times out of 10 the old
  way, the crashing one 8 out of 8 this way.
- **Setup says why a disc image was refused.** `GameBuild.takeFromImage`
  swallowed every exception, so an image that could not be read (moved,
  deleted, its permission taken back, a failing card, no space left while
  the executables were kept) was told with the sentence for a disc of
  another region or edition (a Snapdragon 695 player's AW log, case
  C0015, where the image had most likely become unreadable). The kinds are
  now typed (`DiscRefusal`) and each has its own sentence in the setup's
  disc step and in Repair / rebuild, in the 14 languages: the image is gone
  (pick it again), its permission is (the same, and it says so), it fails
  while it is read, there is no room for the executables (it says how much
  is needed), it is no disc image of this game, an executable of the
  disc's has a version this app has no game code for (it says the version
  found and the ones supported, `versions` in the build kit,
  `android/app/build.gradle.kts`), and an executable of the supported
  version that is not the disc's bytes. The class and message of what was
  thrown go to the setup log's report (`game-build-report.txt`, which Share
  log carries). `DiscRefusalTest`.
- **"The surface will not take an identity transform; the picture may be
  rotated" no longer follows every swapchain remade on a phone held
  landscape.** The presenter does take identity there and the compositor
  turns the frame, which it says once; the warning was the `else` of that
  once and so came at every rotation and resize after the first (an HONOR
  LGN-NX1's log, Snapdragon 695, had it at each of its new surfaces, and the
  log reader listed it among the errors). It is now said only where the
  surface refuses identity (`runtime/gpu/vulkan/surface_transform.h`,
  ctest's `surface-transform`).
- **An Adreno 8xx (Snapdragon 8 Elite) gets the community A8xx Turnip a
  player plays with, in place of the project's own Mesa build.** A player
  on an 8 Elite said the driver the 0.1.6 update brought "doesn't work
  properly" and The412Banner's Turnip v27.0.0-20261121 A8xx does. Unpatched
  Mesa does not yet read the 8 Elite generation's SnapAlloc window buffers
  (Mesa MR 44464, open: a corrupted picture) nor invalidate bindless
  descriptors the a8xx way; the A8xx build carries both fixes. It is
  downloaded and hash-checked by `android/fetch_deps.sh` and
  `setup/setup.ps1` (`turnip_a8xx.zip`, GPL-3.0 as a whole, THIRD_PARTY.md),
  checked by the release's gate 3, and chosen by
  `DriverStore.bundledAssetFor` (`DriverStoreTest`); the project's build
  stays for Android 10 and the 6xx and 7xx keep R2. A player on the
  bundled driver is moved to it; one who picked another keeps theirs. Not
  run on an Adreno 8xx by us
  ([android.md](docs/android.md#snapdragon-8-elite-adreno-830-and-other-adreno-8xx)).
- **Snapdragon 8 Elite (Adreno 830) and the other Adreno 8xx get the
  project's own Turnip.** Qualcomm's driver V@0800.71 crashed in its shader
  compiler (`libllvm-qgl.so`) building one of Advanced Warfare's pipelines
  soon after start-up; the translated shaders are valid and match ones
  the same driver compiles, so nothing in them was changed. The bundled
  driver on an Adreno 8xx is now Mesa `483aff363be` built by
  `android/build_turnip.sh` (it has the a8xx fixes the community R2 lacks)
  in place of R2, chosen by `DriverStore.bundledAssetFor`
  (`DriverStoreTest`). Not yet run on an Adreno 8xx
  ([android.md](docs/android.md#snapdragon-8-elite-adreno-830-and-other-adreno-8xx)).
- **A controller on a phone is player 1, and its progress is saved.** With
  one controller, Modern Warfare 2 and 3, Call of Duty 4 and Advanced
  Warfare could treat it as a second player: "You are not signed in to a
  profile. You will not be able to save your progress", YES did nothing, and
  nothing was saved (six reports). The app gave pad slots to every device
  with gamepad bits in the order Android listed them, and to any device id
  that sent a pad event, and never noticed a device leaving: a Bluetooth pad
  that slept came back under a new id as the second controller. Now
  (`PadSlots.kt`, tested in `PadSlotsTest`) the touch controls, a built-in
  pad and the first physical pad pressed are all player 1; a slot goes only
  to a real pad (an A button or a stick, not virtual) on its first press; the
  app listens for devices added, removed and changed, and a pad back under a
  new id gets its old slot again. Each pad's name, id and slot is a `pad:`
  line in the log. A second pad that the title asks to sign in now is signed
  in on YES (Android draws no sign-in screen: the controller signs in as the
  first free profile, or "Player 2"), so its progress is saved too; the
  Android input path now tells the sign-in code which controller pressed.
- **Setup builds Modern Warfare 2's Windows game.** `setup\setup.cmd -Game mw2`
  refused `-Build pc`, and the configure it would have run could not have
  built it: the disc's version (`tu0`) was set only in the environment, which
  CMake does not read, so the desktop default `tu6` refused the disc's tree
  ("not a TU6 multiplayer tree"), and `-DMW3_LINK_PROBE=ON`, which CMake
  refuses for Modern Warfare 2, was passed for every game. The configure now
  gets `-DMW2_VERSION=tu0` for Modern Warfare 2, and `MW3_RECOMP_ONLY` and
  `MW3_LINK_PROBE` for the other three games only. Modern Warfare 2's Windows
  game is built into `out\pc-mw2` (`mw2.exe`, `mw2mp.exe`, `Campaign.cmd`,
  `Multiplayer.cmd`, its log `mw2.log`), apart from Modern Warfare 3's
  `out\pc`, since two discs in one game folder would mix. `-Dlc` with
  `-Game mw2` no longer always stops (it compared an undefined `$Version`).
  The last lines say how split screen is started, and the phone's step only
  for an Android build. Checked from a fresh clone with
  `setup\setup.cmd -Game <game> -Iso <disc> -Build pc -Yes`: each game's
  Campaign.cmd and Multiplayer.cmd reach their menus, and split screen with
  a second controller reaches a Team Deathmatch in two views.
- **Imported drivers no longer crash at start on Android 11.** Every app's
  library exported libadrenotools' function pointers under the names of the
  linker's own functions (`android_get_exported_namespace` and three more),
  and on a Realme 5 Pro (Adreno 616) a system library called our variable
  and crashed in `vkCreateInstance` with any driver imported. Those
  archives are now linked with `--exclude-libs` into every title's library
  and into `libhook_impl.so` (`cmake/android.cmake`); `readelf` finds none
  of the names exported any more.
- **Snapdragons on Android 10 and 11 get the bundled Turnip.** The app knew
  a Snapdragon only by `Build.SOC_MANUFACTURER`, which Android 12 added;
  below it `QualcommSoc` reads `Build.HARDWARE`, `Build.BOARD` and the
  OpenGL ES renderer (`QualcommSocTest`, with real phones' values). Android
  10 is given a Turnip of its own, Mesa `483aff363be` built for API 29 by
  `android/build_turnip.sh` (every community build needs Android 11's
  libc); Android 11 and later keep v27.0.0-R2. A player who had already
  chosen a driver finds the bundled one in the list, and the black screen's
  message offers it in place of an imported driver that failed. Untested
  on an Android 10 or 11 phone (docs/android.md, "Older Snapdragons").
- **Bots (Modern Warfare 3, Modern Warfare 2, Call of Duty 4): a bot no
  longer hangs in the air for minutes.** A bot that jumped to get past
  something could stay where the jump ended, 40 units over the floor and
  unable to move a unit whatever it pressed, until something killed it
  (seen on Dome, Seatown and Terminal, on the PC and the Flip 2). A bot that
  has not moved at all for three seconds, one of which it pressed to move,
  is now put back where it last walked freely and takes another way; the
  log says `was wedged at ... back to ...`. Measured with six bots on three
  Modern Warfare 3 and five Modern Warfare 2 maps: the bots walk between
  points, chase and change floors without path data
  (`runtime/bots.cpp`, docs/multiplayer.md).
- **Advanced Warfare: the drop pod's screens no longer vanish for a frame.**
  In Induction's pod the screens over the window went and the window showed
  washed white for one frame, a few times a descent (14 times in 150 s at
  250 frames a second on Windows, twice at 60, and on the phones). The
  command processor reads a frame's commands while the title already writes
  the next frame into the textures it rewrites, and such a texture was read
  again at the end of each segment that binds it, by then half the next
  frame's. Every rewritten texture, in every title, is now read where a
  frame first binds it, as Black Ops III's model lighting table already was
  (`MW2_TEXTURES_AT_BIND=0` for the old reads; `MW2_TABLE_AT_BIND` is gone):
  none in six runs on Windows at 60 and 250 frames a second
  (`runtime/gpu/vulkan/texture_cache.cpp`, docs/textures.md).
- **Android (Turnip): a frame slot no longer draws from vertex data it
  copied laps ago.** Where there is no shadow of guest memory each of the
  three frame slots keeps its own copy of the vertex data the title has not
  written, and brings it up to date from the pages the watch says were
  written. The watch refuses a run of such pages as a whole when one of
  them is written too often, and the slot then left the whole run as it
  was, the pages another slot's frame had already had watched again with
  it; the next run's stamp passed them as current. One frame in three then
  drew a model's indices over another's vertices until the title wrote the
  page again. Those pages are now copied (`Refresh`,
  `runtime/gpu/vulkan/renderer_arena.cpp`). With every kept window compared
  against guest memory at its draw: 2 to 25 stale windows a match of
  Advanced Warfare before (Windows with `MW2_NO_SHADOW=1`; 4 on a Retroid
  Pocket Flip 2), none after; 60.0 frames a second on the Flip 2 as before.
  A tester's Advanced Warfare weapon drawn as dark triangles every third
  frame is what this looks like; his fault itself was not reproduced
  (docs/AW-BRINGUP.md).
- **Advanced Warfare: a slide's blur covers the picture at any field of
  view.** A tester at 110 degrees had a blurred rectangle in the middle of
  the screen after a slide, and guessed the blur had not stretched with the
  view. So it is: the title blurs the picture's edges in a slide with a
  sprite ten units ahead of the eye that is sized for its 65 degrees, and at
  110 the sprite's own edges were inside the picture, some 530 by 300 of
  1280 by 720. The runtime now makes that sprite as much larger as the view
  is wider whenever its effect is played (`T_FX_PlayOnTag`,
  `runtime/field_of_view.cpp`), in both multiplayers (seen on Windows and a
  Retroid Pocket Flip 2) and in the campaign (not yet seen in play), so the
  edges of the whole picture are blurred as on the console
  ([gameplay.md](docs/gameplay.md#field-of-view)). The earlier runs that
  did not find it looked at dodges, whose effects have no such sprite.
- **Advanced Warfare: the field of view lasts through a death.** A tester set
  110 in the game menu and had 65 again after every respawn: the app sent
  the title's `cg_fov`, which its scripts put back at each spawn. The
  setting is now the runtime's (`MW2_FOV`, `runtime/field_of_view.cpp`), as
  in Modern Warfare 3's multiplayer, in both builds of the multiplayer
  (the campaign reads the switch as well, and the app keeps `cg_fov`
  there); turning from the hip keeps the console's speed at any view.
  The campaign scales the view's tangents rather than its angle, which that
  executable writes back into its own settings (docs/gameplay.md).
- **The PC launcher's REPORT A BUG opens the right repository.** It sent
  every game's report to `PaulCombal/mw2-recompiled`, the upstream project's
  tracker. It now opens the bug report form of the game's own repository
  (`yassinsolim/mw3-recomp`, `mw2-recomp`, `cod4-recomp` or `aw-recomp`, by the
  build's title), with the game, the version and the machine filled in, and
  the report file is named for the game. The form's Log box stays empty so
  GitHub requires it; the launcher's message says which file to drag into it
  and where it was saved, and names the right issues page when no browser
  opens (`launcher/report.cpp`, `launcher/main.cpp`).
- **Advanced Warfare: the campaign no longer calls your map packs corrupt,
  and a package that is damaged is named.** With eleven or more packs
  added, choosing Campaign ended in the game's own "An installed Content
  Pack is corrupt. It must be deleted to continue." Nothing was corrupt.
  The disc's campaign and multiplayer keep a list of twelve packages, and
  the app listed the player's packs ahead of the install disc's two: with
  eleven packs the second install package fell off the list, the campaign
  missed its files and asked whether a pack was damaged, and a
  Compatibility Pack, whose marker the disc's executables do not know, had
  been noted as one. Each executable is now given only the packages it can
  use (the install disc's and the bonus items go to all three; the map
  packs, the Season Pass and the Compatibility Packs to the updated
  multiplayer), the install disc's are listed first, the newer of two
  copies of one pack is taken, and every title update in the folder is
  tried until one fits the disc. Before that every package is checked
  against the hashes it keeps of itself (its header at each start; every
  block when Add DLC copies it and when setup lists it), and one that is
  damaged, incomplete, another game's or no map pack is left out with a
  sentence that names it, in Add DLC and in the log, which also has a line
  for each package and which executable was given it
  ([docs/dlc.md](docs/dlc.md#what-each-executable-is-given-and-what-is-checked-first)).
  Nothing is built again: the game code built for v0.1.2 is taken as it is.
  The notice was reproduced with the app as it was before the change, on
  Windows, the AYN Thor and the Retroid Pocket Flip 2, with the owner's
  eleven packs (ten do not bring it up), and is gone with the change on
  all three. Exo Zombies stays an entry of the launcher:
  on a console it is in the updated campaign's main menu, and the campaign
  here is the disc's
  ([docs/AW-BRINGUP.md](docs/AW-BRINGUP.md#the-corrupt-content-pack-notice-26-november-2026)).
- **Sound that breaks up when the processor is busy (all four games on
  Android).** With every core kept busy the mixer ran tens of milliseconds
  late several times a second, and what it then mixed in a burst was mostly
  dropped: 152 underruns in 82 seconds of play on the AYN Thor under such a
  load. The output now holds as much more sound as the mixer has been late
  lately (up to 160 ms, gone again within half a minute of the lateness),
  and the mixer's and the decoder's threads run at Android's audio priority.
  Under that load now: 1 underrun in 106 seconds on the Thor, and 12 for 38
  on the Retroid Pocket Flip 2 ([docs/audio.md](docs/audio.md)). A low frame
  rate from the graphics chip alone never broke the sound up.
- **An FPS limit of 30 or 60 no longer costs the sound on a 120 Hz screen
  when the processor is busy (all four games on Android).** For a limit of
  30 or 60 the app puts the display in its 60 Hz mode, which shows them
  evenly and saves power. In that mode an AYN Thor's system gives the game
  about half the share of a busy processor it has at 120 Hz, and the sound
  broke up: 2,427 underruns in a minute of play with a limit of 30 chosen
  and eight busy programs beside the game. Now, once the sound has broken
  up for six seconds in a slower mode, the display is asked for its fastest
  mode again for the rest of the run and the limit stays as you chose it,
  each frame shown for two of the screen's refreshes or four: 7 underruns
  in 67 seconds of play under the same load. The log says so (`adaptive:
  the display is kept at 120 Hz because the sound broke up in a slower
  mode`). The rate the app holds a run to by itself (the FPS limit's Auto,
  below) keeps the fastest mode from the start where the processor is what
  is late
  ([docs/android.md](docs/android.md#what-a-device-is-given-and-what-it-is-measured-for)).
- **No shadow, model or held weapon goes missing for a frame while a
  shader compiles (all four games on Android).** With "Compile shaders in
  the background" on, which it is unless you turned it off, a draw whose
  pipeline was not built yet was skipped until it was. That is meant for
  surfaces seen for the first time, which then come a moment late. It also
  took out things already on screen. The sun's shadow casters and the depth
  pass before the models have no pixel shader of their own, and their
  pipeline was named after whichever one the game had loaded last: each
  time that changed they were a new pipeline, and for the frame or two it
  compiled in every sun shadow was gone, and the models drawn against that
  depth with them (a fuel tank and half a shed wall in Modern Warfare 2's
  Rust, seen through for one frame). And the held weapon blinked when its
  lighting changed its shaders. Now a draw that writes no colour is drawn
  with a pixel shader that does nothing and one blend and mask, so its
  pipeline depends on the vertex shader alone, and it is built at the draw
  and never skipped (9 such pipelines in a first match, 32 to 40 ms in
  all); and a pipeline or two alone are waited for, 32 ms at most
  (`MW2_PIPELINE_WAIT_MS`), before their draws are skipped, while a first
  visit's crowd is skipped as before. On Windows with the Android settings
  (Rust and Afghan with six bots, every frame written and compared with
  its neighbours): 9 frames with something missing in 17 minutes of play
  before, each one a frame where such draws were skipped. On the AYN Thor
  one frame with a wall missing in a 170 s match before and none after; on
  the Retroid Pocket Flip 2 the skipped draws that write no colour went
  from 1,747 to 0. A first Rust match builds 212 pipelines for 228 on the
  Flip 2 and 208 for 229 on the Thor, at the same 60 and 119 frames a
  second. The cost is on a first visit only: the waits are late frames (29
  for 15 on the Flip 2, 41 for 13 on the Thor, none longer than before:
  46 and 43 ms the longest frame for 48 and 46). `MW2_DEPTH_ONLY_PIPELINES=0`
  and `MW2_PIPELINE_WAIT_MS=0` are the old way, and `MW2_FRAME_LOG=<file>`
  writes a line a frame of the draws asked for, drawn and skipped
  ([docs/rendering.md](docs/rendering.md#pipelines)).
- **Call of Duty 4 no longer stops for good the first time a level is played
  on an AYN Thor** (The Bog, 90 to 110 seconds in, a still picture until the
  game was closed; the second visit played). The sun's occlusion count was
  waited for inside Qualcomm's driver, which leaves a query or two of a first
  visit without a count for ever; the count is now read without waiting once
  its frame has finished, and a query the driver never answers counts
  nothing (`runtime/gpu/vulkan/renderer_frame.cpp`, all games share it;
  [docs/rendering.md](docs/rendering.md#occlusion-queries)). Diagnostics
  builds on Android now write every thread's stack at a `STALL`, which is
  how it was found.

### Added
- **Graphics presets, an Advanced page and a performance counter (all four
  games on Android).** **Settings → Graphics** starts with five presets, each
  with one line saying what it does: **Automatic** (the default: the game
  measures the device and settles the frame rate, the 3D scene and the sun
  shadows itself, as before), **Battery saver** (30 FPS, the 3D scene at 70%
  of its width, no sun shadows), **Balanced** (60 FPS, the scene drawn
  smaller only under load, shadows where the frames have room), **Best
  looking** (the screen's rate where the device keeps it, the whole scene at
  the screen's full resolution, shadows on, and twice the size only in a
  game where a minute of play has shown the graphics chip has the time) and
  **Custom**. **Advanced…** has each setting by itself with a line under
  it: resolution scale, frame-rate limit (Auto, 30, 60, and 90 and 120 where
  the screen is that fast), sun shadows (Auto, On, Off), render multiplier,
  dynamic resolution (On, Off, Always smaller) and the graphics driver (the
  app's or the phone's), and **Reset to automatic**. Changing one makes the
  preset Custom, and what was set by hand comes back when Custom is chosen
  again. A preset is only values of the switches the runtime already had,
  and a choice is still never overruled by what is measured. The game's own
  **Menu → Graphics** has the preset and the same settings; the three that
  need the game restarted (render multiplier, dynamic resolution, driver)
  are marked there and say so in Settings. **The performance counter**
  replaces the long statistics line: `118 FPS · 8.5 ms · held by the
  graphics chip`, small, in the top left corner, with what holds the frame
  rate where it is (the limit, the graphics chip or the processor) from the
  runtime's own measurements; a tap still opens the card with the rest. The
  log names the preset and the settings at the start of every run, and its
  line a minute says what the late frames waited for. A frame-rate limit of
  45 is no longer offered; one that was saved stays
  ([docs/android.md](docs/android.md#graphics-settings-the-presets-the-advanced-page-and-the-counter-graphicspresetskt-prefskt)).
- **The app measures what a device keeps instead of going by its chip's
  name (all four games on Android).** The defaults were the ones the two
  devices the project owns were measured to want, an Adreno 740 and an
  Adreno 650, handed out by name: an Adreno 730 or 735 got the 740's whole
  scene and its limit of 120 with nothing ever given up, and players
  reported 20 to 50 frames a second there. Now, from two-second windows of
  play (frames a second, the graphics chip's time, the renderer's thread's):
  the sun's shadows, left on *Chosen for this device*, come on after thirty
  seconds with room for them and go when frames come late; the scene is
  drawn smaller while the chip is late on every chip (down to 58% of its
  width, where an Adreno 6xx alone had it, down to 70%); and with the FPS
  limit on its new **Auto** the run is held to an even 60 or 30 when ten
  seconds did not come near the screen's rate, and goes up again when there
  is room. A limit or shadows you choose stay. On the AYN Thor with Advanced
  Warfare drawn at three times its size: held to 60 after ten seconds at 52
  frames a second, to 30 after ten at 27; with the processor kept busy by
  other programs: held to 60 and back at 120 forty-five seconds after they
  stopped; unloaded, the Thor and the Retroid Pocket Flip 2 run as before
  (118.3 and 60.4 in Seoul, 118.6 and 60.1 in S.S.D.D., by the visual suite:
  ten of ten on the Thor, and on the Flip 2 eight with two failures that are
  the check's own, said in docs/android.md). Not yet done: a device of the
  kind it is for.
  `MW2_ADAPTIVE=0` turns it off; `MW2_FPS_AUTO`, `MW2_FPS_STEPS`
  ([docs/android.md](docs/android.md#what-a-device-is-given-and-what-it-is-measured-for)).
- **A black screen says why.** When the renderer cannot start (no driver, a
  chip that lacks something it needs, named) or no picture has come in 30
  seconds, the app says so over the black screen with the chip, the driver,
  a button for the other driver and **Share log**; before, the game ran on
  without a picture and without a word. And the game's menu has **Share
  performance report**: frame rate, the chip's time a frame, device and
  settings as text.
- **Black Ops III (Xbox 360), started: Windows, and a first boot on
  Android; not for players yet** ([docs/BO3-BRINGUP.md](docs/BO3-BRINGUP.md)).
  - Android, with no PC: Install & Play from the disc image, Add DLC for
    title update 5 and Compatibility Packs 1 and 2 (the multiplayer asks for
    both), and the game code built on the device from the disc and the
    update, started by Add DLC: 8 min 49 s on an AYN Thor and 14 min 2 s on
    a Retroid Pocket Flip 2, the libraries stating what a PC's do. A match
    on Combine: 52 frames a second on the Thor, 32 to 42 on the Flip, the
    graphics chip the limit on both.
  - Both phones on 26 November, the bundled Turnip, every run recorded:
    Shadows of Evil and The Giant at 58 frames a second and a match on
    Combine at 56 on the Thor and the Flip alike, the Thor's from the app's
    own Install & Play and Add DLC. The far end of Shadows of Evil's street
    was flat rectangles for a second on the Flip as the zombies arrived
    (100 frames of 4,271): the image pool's chequerboard moves were taken
    for plain ones and made a frame late, over the neighbouring block
    (`runtime/image_move.cpp`); none in two runs since. Open: a thin streak
    from a zombie's head for a single frame, a few times a match.
  - A thread of this title has the 8,568 bytes of its own the image says,
    not 512 (`runtime/kernel/kernel.cpp`): the rest lay in another thread's
    memory, the engine's lock counts among it.
  - Windows: its multiplayer and zombies executables, as title update 5
    makes them, reach their menus; a multiplayer match against bots and one
    between two PCs through Find LAN Game; the zombies' Shadows of Evil into
    its second round, and The Giant from a player's own pack, read where it
    lies.
  - Android (`com.bo3.recomp`, built from source only): on an AYN Thor the
    menus at 57 to 60 frames a second, a multiplayer match at 43 and Shadows
    of Evil at 56. The game code is one set, made from the disc and title
    update 5; Compatibility Pack 1 and the map packs are only read from the
    `dlc` folder, so no pack ever needs a build. Its game code was built on
    a PC for these runs: the build on the device is written and has not been
    run, and the app's installer does not copy this disc yet.
  - A run under the Vulkan validation layer found a texture slot one shader
    reads both as a volume and along two axes; it is a volume now. The
    shader translator gains `getWeights`, so every game's shaders are
    compiled again once.
- **Modern Warfare 3: your own map packs, Survival maps and Special Ops
  missions.** Copy `Content\0000000000000000\415608CB\00000002` off your
  Xbox 360's hard disk and pick it with **Add DLC → Choose a folder**:
  nothing is built, and no title update is needed. The packs' maps are under
  **BONUS MAPS** in a private match, Local Play and System Link, with bots
  or other players (everybody needs the map's pack); the launcher's new
  **SPEC OPS MAP PACKS** lists the Survival maps and missions your packages
  hold and starts the one you choose. The disc's executables were made
  before any pack and lacked five things the title updates brought, which
  the runtime now supplies: the maps' rows in the menus (and the packs'
  list's cursor and height), the animations of a map's swaying props, the
  soldiers a map's fastfile holds, places for the packs' streamed image and
  sound files, and a mission's English text
  ([docs/dlc.md](docs/dlc.md#modern-warfare-3-map-packs-survival-maps-and-special-ops-missions)).
  On an AYN Thor with the owner's 26 packages: Piazza and Parish with six
  bots at 118.9 and 117.1 frames a second, Survival on Parish at 118.7, the
  mission Iron Clad at 118.3, each recorded and checked by `tools/visualqa`.
  Three pass; on Parish the buildings to one side are missing in some
  frames for 0.4 s after a respawn, which a respawn on a disc map does not
  show: an open fault ([docs/dlc.md](docs/dlc.md#what-is-tested)). A System
  Link game on Piazza between the Thor and a Retroid Pocket Flip 2 through
  the public relay played for three minutes with the same scoreboard on
  both. Nobody is given a map: only what your own packages hold is listed
  or loaded.
- **Add DLC in Modern Warfare 2's and Call of Duty 4's apps, and
  `setup.sh --dlc` / `setup.cmd -Dlc` for both and for Modern Warfare 3.**
  The same copy-the-packages design as Advanced Warfare's. Tested on Windows
  with packages made from each disc's own files, never with a real pack
  (the owner has none): Rust loaded from a package in Modern Warfare 2;
  Call of Duty 4's disc executable mounts a pack and closes it at once and
  then asks the disc alone, so the runtime now looks in the player's
  packages for a fastfile the disc has not, and Shipment loaded from one.
  Add DLC was pressed in both apps on a Retroid Pocket Flip 2 with those
  packages: copied, listed and mounted by the multiplayer (and the notice
  of Advanced Warfare's Compatibility Packs it showed there is gone).
  Setup's `--dlc` for the three older games has been read and
  syntax-checked, not run end to end
  ([docs/dlc.md](docs/dlc.md#what-is-untested)).
- **`tools/release/release.py`: a release is made by one script, behind
  gates.** It filters the branch into the four public mirrors (refusing a
  game file, a blob over 20 MB, a path of a game that is not released, or a
  push that is not a fast-forward), pushes the tags, and checks each
  drafted APK itself: the workflows ended well, no recompiled code and no
  game file, the release key, the Turnip package and libadrenotools inside
  the APK, the game code the published app took still taken (or the notes
  say it is built again), the build tools published first, and notes of
  plain text under 1,450 characters. `publish` wants the report of the
  device gates as well and afterwards fetches every download a player's
  app would ([docs/android-releases.md](docs/android-releases.md#the-automated-procedure)).
- **`tools/visualqa`: every test run is recorded and every frame of it
  checked.** `visualqa.py run <scenario> --device thor` starts a title in a
  level or a match with bots, records the screen (`adb shell screenrecord`)
  beside the run's own frame log and the frames the game writes itself, and
  prints PASS or FAIL with a picture of each fault: whole-frame flicker,
  patches lit or lost for single frames (the sun shadow's wedge), a lattice
  of blocks left out of the picture, black, white-washed and one-colour
  frames in play, ground that goes missing between two frames, a frozen
  picture, stalls, slow seconds and pop-in that lasts. Its numbers were set
  on the recordings of the faults players and testers found, and
  `visualqa.py calibrate` measures them again. `--suite` runs a campaign
  level and a match against bots of each title on both phones and is run
  before a release; a run that was not on the bundled Turnip driver fails.
  A post, a shadow's band or a ribbed wall passing in a fast turn is no
  longer taken for a patch that flashed (it is looked for in the frames
  either side), and with that one such frame in calm play fails a run: the
  faults the suite found were single frames. Advanced Warfare is played
  from its Game Disc's image with test files of its own, on both phones,
  and Survival is judged up to the results screen its first wave ends on
  ([docs/visualqa.md](docs/visualqa.md)).
- **Advanced Warfare: the app says which Compatibility Packs are missing.**
  The updated game needs all six, whichever map packs you bought, and with
  one missing it only showed its own notice that required content had been
  added to your downloads, with nothing to do but return to the main menu:
  a tester with one of the six got no further. The app now looks for them
  itself (each package's `dlccompat<n>.id` marker): **Add DLC** names the
  ones still to add and where they are on the console's disk, its entry on
  the start screen reads **ADD DLC · 2 MISSING**, the log has a `map
  packs:` line, and until all six are there **Multiplayer** stays the
  disc's version instead of stopping at the notice.
- **`MW2_TRACE_AIM=1`** (diagnostics builds, Advanced Warfare's disc
  multiplayer): the held weapon's sprint and aim times from its asset, every
  frame of an aim down the sight and how long it took. It answers a
  tester's question: the weapon that stays put after a sprint and is then
  at the sight within a few frames is the title's own timing (the aim runs
  under the sprint's end at the weapon's "from a sprint" rate; the ASM1:
  200 ms of sprint-out, 300 ms of aim, both begun together), the same on
  Windows ([docs/AW-BRINGUP.md](docs/AW-BRINGUP.md#the-aim-after-a-sprint-26-november-2026)).
- **Advanced Warfare: your map packs and Exo Zombies with the phone alone.**
  **Add DLC → Choose a folder**, pick your console's
  `Content\0000000000000000\41560914` folder (the packs in `00000002` and
  the title update in `000B0000`, which they need), and that is all: the
  app copies the packages and then builds the game code of the updated
  multiplayer itself, in the background with the build's notification, from
  your disc and your title update. No PC and no terminal. On a Retroid
  Pocket Flip 2 the copy of 3.5 GB took under a minute and the build
  5 minutes 58 seconds; the campaign and the disc's multiplayer can be
  played meanwhile, and afterwards Multiplayer is the updated game (1.20)
  and Exo Zombies is in the launcher
  ([docs/dlc.md](docs/dlc.md#advanced-warfare-map-packs-and-exo-zombies),
  [docs/ondevice-build.md](docs/ondevice-build.md#the-multiplayer-a-title-update-makes)).
  `setup -Dlc` on a PC still works and is no longer needed. Not played in
  this run: a match on a pack's map from the library built on the phone.

### Documentation
- **Every mode of every game, checked again on Windows, the AYN Thor and
  the Retroid Pocket Flip 2** ([docs/ANDROID-PROGRESS.md](docs/ANDROID-PROGRESS.md#every-mode-of-every-game-25-and-26-november-2026)).
  Split screen plays on the Flip 2 in all four games and in both Special
  Ops (with a simulated second controller: none was at hand); Modern
  Warfare 2's and 3's Find Match and Modern Warfare 2's private match by
  invitation bring the two devices into one match; Advanced Warfare's Exo
  Survival starts from the campaign's menu in the app. Three things that
  looked broken are the games' own: Modern Warfare 2's Find Match timed
  out only behind a host that took a minute to load on an overloaded PC;
  Call of Duty 4's console `map` needs Start pressed on the title screen
  first ([docs/gameplay.md](docs/gameplay.md#loading-a-level-from-the-command-line));
  and the first run's Brightness screen takes A once the slider was moved.

### Changed
- **An app is no longer built without its graphics driver by accident.**
  The apps bundle the Turnip driver and load it through libadrenotools;
  neither is in the repository (`android/fetch_deps.sh` fetches both). A
  tree without them built an app all the same, which ran on the phone's
  own driver and said so only in its log. On the AYN Thor that is a picture
  in 32-pixel blocks, missing ground and 50 to 80 frames a second where
  Turnip gives 119: test apps built that way were taken for a regression of
  the renderer on 26 November 2026, and none was there (Modern Warfare 3's
  multiplayer with six bots on current code and Turnip: clean, 118.8 frames
  a second). The Gradle build of an app now stops when either piece is
  missing and names it (`bundledDriverCheck`), a tree configured before
  libadrenotools was fetched is configured again, and CMake refuses one
  without it. `-PwithoutBundledDriver=true` builds an app for the phone's
  own driver on purpose; `setup.cmd` passes it, and says so, when the
  driver cannot be downloaded. A release never lacked the driver: the
  workflows fetch it.
- **Modern Warfare 2 holds 120 better: no sun shadows above 60 frames a
  second**, as the other three games already had it (**Settings → Graphics
  → Sun shadows → On** keeps them; at 60 and under nothing changes). On
  the AYN Thor its heaviest views, Team Player's, ran at 80 to 90 frames a
  second with them and run at 102 to 112 without; S.S.D.D. spent 39 seconds
  of 160 under 115 and spends none; the Gulag 63 and 17
  ([docs/android.md](docs/android.md#adreno-7xx-snapdragon-8-gen-2-class)).
- **An update of the app no longer asks you to build the game code again
  unless the code really changed, and then does it for you.** Nothing has
  to be built to get this: the game code you have is taken as it is, in all
  four games.
  - The app checked the game code against the tools it was made with (the
    recompiler, its patch, the configuration), so a change of those stopped
    every game, Modern Warfare 2 and Call of Duty 4 included in November
    although their code came out the same. It now checks the code itself,
    the SHA-256 of what the recompiler wrote (`generated-code`): an update
    whose code is the same costs nothing, and other code is still refused,
    by the runtime, before any of it runs
    ([docs/game-library.md](docs/game-library.md#what-they-agree-on)).
  - When an update does expect other code, an app that builds it on the
    device starts by itself the moment the update is installed, in the
    background with a notification (**Updating the game code**), from the
    disc image chosen before, and compiles only the files that came out
    different. On the AYN Thor with Modern Warfare 2: 22 seconds for a
    change of one function (10 of 111 files), with the app never opened,
    against 3 minutes 14 seconds for both titles from nothing
    ([docs/ondevice-build.md](docs/ondevice-build.md#after-an-update-of-the-app)).
    It runs on the charger or above a battery charge you choose (**Settings
    → Update the game code by itself**, 30% unless changed; it can be turned
    off), and memory and heat hold it back as before.
  - The build fetches and installs the toolchain package itself (the
    separate button is gone). Android asks once whether the app may install
    it; later toolchains replace it with no question.
  - `setup\setup.cmd -GameOnly` (`setup/setup.sh --game-only`) after a
    `git pull` compiles only the files the recompiler wrote differently,
    and installs nothing when the phone has that code already.
- **Advanced Warfare plays from its two disc images where they are.** It
  copied both discs into the app, 12 GB on the device's own storage; now
  **Play from the disc image** is the default, as in the other games: the
  game disc is read through the image, and the install disc's two content
  packages are read in place inside the second image (`MW2_INSTALL_DISC_IMAGE`,
  `ReadVolume::OpenPackage` from an offset;
  [docs/runtime.md](docs/runtime.md)). The app keeps 60 MB of its own.
  Copying is still there, the choice is kept (it used to flip to Copy by
  itself), and **Settings → Change where the game is read from** switches an
  installed game over and offers to remove the copies (11.99 GB on the
  Retroid Pocket Flip 2). Measured there with both images on its SD card
  against the copies on its own storage: Seoul 14.0, 13.7 and 13.9 s from
  the images and 13.9 and 13.7 s from the copies (from `devmap seoul` to
  the first frames of the level), Retreat 7.7, 7.8 and 7.2 s against 7.8,
  7.5 and 7.1 s (from Start Game to the team menu over the map)
  ([docs/AW-BRINGUP.md](docs/AW-BRINGUP.md#played-from-the-two-images-25-november-2026)).
- **Setup installs only on a phone it was told.** A run that asks nothing
  (`-Yes`, `--yes`, or no terminal) installs only on the phone `-Device`
  (`--device`) names, and on none when that phone is not connected: it
  used to take the only phone connected, and another in place of a named
  one that was missing. `-NoInstall` (`--no-install`) builds and touches no
  phone at all. At the keyboard nothing changes: you are asked.
- **The game code has to be built again, once, for all four games.** After
  this update the game does not start with the game code you have: the app
  says that it was built for another version of the app and offers **Build
  on this device** in the same message (a few minutes; your game files and
  saves are kept, and no disc image is asked for). The app fetches new
  build tools first (`toolchain-v2`, 43 MB, over the old ones). With a PC
  instead: `git pull`, then `setup\setup.cmd -GameOnly` (`-Game mw2`,
  `-Game cod4`, `-Game aw`; on Linux `bash setup/setup.sh --game-only`),
  which builds the recompiler again and recompiles by itself. Why: the
  recompiler kept every register of half of Advanced Warfare's and Modern
  Warfare 3's functions in memory for one bit of the processor's state
  that one routine writes
  ([docs/building.md](docs/building.md#local-changes-to-xenonrecomp)).
  With that bit left where it is, Advanced Warfare's Fusion on the AYN Thor
  goes from 115.6 frames a second to 118.8, from 82.9% of frames on time to
  93.1% and from 356 stutters in seven minutes to 95; Modern Warfare 3's
  Black Tuesday there from 88 stutters to 31 and a match with six bots from
  69 to 30; nothing is slower on the Retroid Pocket Flip 2
  ([docs/rendering.md](docs/rendering.md#more-than-60-frames-a-second)).
  Modern Warfare 2's and Call of Duty 4's code comes out the same, but the
  recompiler is part of what the app checks the game code against, so
  theirs is rebuilt too
  ([docs/android-releases.md](docs/android-releases.md#when-the-game-code-has-to-be-rebuilt)).
- **A game code the app refuses leads to the build**: the message's button
  opens **Build the game code** where the app can build it, and the text
  names the device first and the PC second.
- The app's **Open the guide** opens the README's quick start (the link
  named a section no README has), and setup's last line for Advanced
  Warfare names its README.

### Added
- **Advanced Warfare's map packs with one command on Linux:
  `setup.sh --dlc <folder>`.** A tester spent an evening on Linux Mint
  trying to get his own map packs going: `setup.sh` had no `--dlc` (only
  Windows' `setup.cmd -Dlc`), and the updated multiplayer he then built by
  hand stated another build than the app asks for, so the app would not
  load it. `bash setup/setup.sh --game aw --iso <game disc> --install-iso
  <install disc> --dlc <your 41560914 folder>` now does what Windows does:
  it looks at the folder first (no title update in it stops in seconds,
  saying what to copy), makes the update's executable from your disc's and
  your update's patch, recompiles it, builds it into the game code beside
  the other two, checks that it fits the published app and copies your
  packages to the phone. With no phone on USB (`--no-install`, or none
  connected) the last lines say what to carry over by hand. Advanced
  Warfare's README has a section for the three ways, the app's **Add DLC**
  first ([README-AW.md](README-AW.md#map-packs-and-exo-zombies),
  [docs/dlc.md](docs/dlc.md#advanced-warfare-map-packs-and-exo-zombies)).
- **What holds the AYN Thor under 120, scene by scene**, in all four games
  ([docs/android.md](docs/android.md#adreno-7xx-snapdragon-8-gen-2-class)):
  seventeen scenes measured, each thread and the graphics chip beside the
  frame rate. Everything runs at 115 to 119 but Modern Warfare 2's Team
  Player and the Gulag's heaviest seconds, held by the thread that reads
  the game's draw commands and behind it by the graphics chip. Newer
  graphics drivers (Mesa 26.3.1 and Mesa's main branch, built for this),
  the driver's and the renderer's other modes, and the copies of that
  thread given to a second one were measured there and none is faster, so
  none of that changed. In 24 to 30 minutes of play in Modern Warfare 2,
  Modern Warfare 3 and Advanced Warfare the clocks were never held back and
  nothing reset.
- **`MW2_PRESENT_AT_BLANK=1`: a frame on a 120 Hz screen 10 ms sooner, for
  whoever would rather have that than every frame** (Android). The app
  hands the screen one frame at each blank the system announces instead of
  keeping the screen's queue full: 23.5 ms from the graphics chip to the
  screen for 33 on the AYN Thor in light scenes. It is off unless asked
  for, because the full queue is also what covers a frame that takes a
  little too long: Advanced Warfare's Traffic ran at 117.5 to 118.9 frames
  a second with it and at 119.1 without. `MW2_PRESENT_MODE` asks for
  another present mode, to measure with.
- **Advanced Warfare: your own map packs and Exo Zombies.** The packs you
  bought on your Xbox 360 (Havoc, Ascendance, Supremacy, Reckoning, Atlas
  Gorge), with the free Compatibility Packs and the game's title update, are
  read from your own copies off the console's hard disk
  (`Content\0000000000000000\41560914`): the maps are under **Bonus Maps**
  in a private match or System Link, and **Exo Zombies** has its own entry
  in the launcher. The project ships none of it and downloads none. The
  packs are for the updated game, so the multiplayer is built a second time
  from your disc and your update: `setup\setup.cmd -Game aw -Dlc <folder>`
  does that and copies the packages to the phone; the app's **Add DLC**
  copies packages from a folder or the Files app and says what is still
  missing. The updated multiplayer plays with others who have the update,
  as on a console; without the update's package the multiplayer is the
  disc's, as before. Not in it: the campaign with the update, building the
  updated multiplayer's code on the device, `setup.sh` on Linux. With an
  update made for a disc in another language than English (the one tested
  is Latin American Spanish) some of the later packs' descriptions and
  menu labels stay in that language (854 strings, most of them the supply
  drops' gear). Seen on Windows and on the AYN Thor (a pack's map with
  bots, a match against a PC through the project's server and Exo Zombies,
  all at 119 FPS; Exo Zombies' later rounds only with test tools) and on
  the Retroid Pocket Flip 2 (a pack's map against a PC, 60 FPS; Exo Zombies
  not run there)
  ([docs/dlc.md](docs/dlc.md#advanced-warfare-map-packs-and-exo-zombies),
  [docs/AW-BRINGUP.md](docs/AW-BRINGUP.md#map-packs-and-exo-zombies-25-november-2026)).
- `MW2_DLC_DIR` takes several folders, with semicolons between.
- **Call of Duty: Advanced Warfare is published**, as the fourth port, in a
  repository of its own: [aw-recomp](https://github.com/yassinsolim/aw-recomp),
  v0.1.0 (`com.aw.recomp`, the campaign, the multiplayer and Exo Survival
  in one app; `README-AW.md` is its front page, with what was measured and
  what was not). You need both discs as `.iso`: the game disc and the
  install disc. The app builds the game code on the device, asks for the
  install disc after the game disc, and updates itself from that
  repository; `setup\setup.cmd -Game aw` and `setup/setup.sh --game aw`
  now download the published app instead of building one
  (`.github/workflows/android-release-aw.yml`,
  [docs/android-releases.md](docs/android-releases.md)). Known limits, as
  published: no level has been played from start to finish by a person,
  Exo Survival's later waves were reached only with test tools, and the
  campaign saves at every checkpoint where the console did not.
- **A frame reaches the screen sooner**
  ([docs/rendering.md](docs/rendering.md#presenting)), all four games on
  Android. No phone's driver here says when a present is on screen, so the
  game's 60 Hz blank ran on a timer beside the display's, and whenever the
  timer was the faster the renderer ran three frames ahead of the screen;
  at an FPS limit of 30 it always did. The blank now follows the display
  by the times Android's own swapchain keeps (`VK_GOOGLE_display_timing`),
  and at 30 a frame waits for the window to have taken the one before it.
  From the renderer finishing a frame to the frame on screen, Retroid
  Pocket Flip 2: 158 ms to 58 ms at 30, 48 ms to 31 ms at 60, 22.5 ms at
  45 as before; AYN Thor 42, 16 and 16 ms. `MW2_REPORT` says it,
  `MW2_REPORT_SECONDS` for each second with the frame's draws and copies,
  and `MW2_FOLLOW_DISPLAY=0` is the timer again.
- **Fewer drops to 45 frames a second on a Snapdragon 865**
  ([docs/android.md](docs/android.md#the-campaigns-slow-places-24-november-2026)),
  in all four games' campaigns on the Retroid Pocket Flip 2:
  - The 3D scene is drawn in fewer pixels for as long as the graphics chip
    is late with a frame, and at its whole size again afterwards
    (`MW2_SCENE_DYNAMIC`, on for an Adreno 6xx; the HUD and the menus keep
    their pixels). Modern Warfare 2's flight to the Gulag: its worst seconds
    46 frames a second to 54, 67% of its frames on time to 87%. Modern
    Warfare 3's Iron Lady: 40 to 50 after each shell to a steady 60, 116
    late frames in two minutes to 2.
  - The first time a level shows a new view its shaders are compiled on
    every core, not on the three the game itself runs on: Modern Warfare
    3's Mind the Gap ran at 41 to 45 for five seconds there and holds 56 to
    60; Advanced Warfare's Traffic opened at 23 to 49 and opens at 50 to 56.
  - The report's time on the graphics chip read nothing for a minute at a
    stretch after the chip's clock had been put back; it is counted again.
    `MW2_REPORT_SECONDS=1` writes a line for each second of play, to find a
    level's slow places; `MW2_SCENE_SHARE` draws the scene at one size, or
    at two in turn, to compare the pictures.
  The AYN Thor runs as it did (S.S.D.D., Mind the Gap and F.N.G. at 118 to
  119). Not changed: Call of Duty 4's Charlie Don't Surf, which is held by
  the renderer's thread where the helicopters land.
- **Advanced Warfare on a phone's efficiency cores**
  ([docs/AW-BRINGUP.md](docs/AW-BRINGUP.md#frame-rate-on-the-two-devices-24-november-2026)):
  the title keeps six threads busy at once and all were held to the
  performance cores, four on an AYN Thor, which were 97% busy in Fusion
  while the other three idled. Its job workers may now run on the
  efficiency cores too (`T_FRAME_PROCESSORS`): 107 frames a second to 115
  there. `MW2_REPORT` says how long each thread stood ready to run with no
  core, and `MW2_TRACE_PACING_FROM` starts the pacing trace late.
- **Fewer clears on a tiling GPU**: the EDRAM clear idiom clears a depth
  target only when something was drawn into it since its last clear, and a
  draw under a scissor at its reset value no longer grows its targets to
  the limit (Advanced Warfare on the Retroid Pocket Flip 2: 13.2 ms of GPU
  a frame to 12.8). `MW2_TIME_PASSES` lists the idiom's clears.
- **Sharpening, and what else was tried of the newer graphics techniques**
  ([docs/rendering.md](docs/rendering.md#sharpening-on-the-way-to-the-window)):
  a Sharpening setting in every title's app (Settings, Graphics; off by
  default) draws the frame to the screen through FSR 1's RCAS filter
  instead of a linear copy, at the screen's full size (`MW2_SHARPEN=<1 to
  100>`, every build). Against the same views drawn at twice the size it
  is 1.8 to 2.9 dB nearer than the app's default path at full strength,
  for 0.35 ms (Retroid Pocket Flip 2) to 0.5 ms (AYN Thor) more GPU a
  frame; the Thor gives up three frames a second in 84 where its GPU is
  the limit. Snapdragon GSR 1 and FSR 1's EASU were built, measured and
  not kept (no nearer than RCAS, the second at more than twice the cost),
  and so was frame generation from two frames (a frame 17 to 18 ms later
  on screen, the HUD smeared where the world moves behind it); the
  temporal upscalers, variable-rate shading and Qualcomm's frame
  extrapolation are set out there with what each would need.
- **Settings changed in the game, in all four titles**
  ([docs/android.md](docs/android.md#the-menu-over-the-game-gamemenukt),
  [docs/ANDROID-PROGRESS.md](docs/ANDROID-PROGRESS.md#the-menu-over-the-game-24-november-2026)):
  the app's menu over a running game is a panel of its own beside the
  picture, worked by touch or by a controller (Select and Start together
  open it), with a Graphics page: display resolution, FPS limit, sun
  shadows, sharpening, field of view, detail at distance (Modern Warfare 2), texture
  memory, the frame-rate line and Fill the screen change as they are
  chosen, without leaving the level; the internal render multiplier and
  multisampling are marked as taking effect at the next start. Every
  choice is the launcher's Settings' own (`Prefs`). Behind it the runtime
  takes `MW2_FPS_LIMIT`, `MW2_SHADOWS`, `MW2_FOV`, `MW2_LOD_BIAS` and
  `MW2_TEXTURE_BUDGET_MB` under a running title
  (`NativeBridge.nativeApplyOption`, `runtime/live_options.h`). Quit asks
  on a page a controller can answer, and the bots are a row.
- **Advanced Warfare: Exo Survival's Find Match and Combat Readiness
  Program on a relay**
  ([docs/AW-BRINGUP.md](docs/AW-BRINGUP.md#exo-survival-under-xbox-live-combat-readiness-program-24-november-2026-windows)).
  The playlists now have the title's categories
  (`relay/playlists_aw.info`): Exo Survival's Find Match lists Exo
  Survival, where it listed Team Deathmatch and Free-for-all and opened a
  Team Deathmatch lobby, and two copies on Windows meet by it and play
  round 1; Combat Readiness Program starts a Team Deathmatch with one
  player and the host's bots. The multiplayer's Find Match reads as
  before. Seen on Windows only.
- `setup\setup.ps1` writes Advanced Warfare's Windows settings (`.env`)
  with the relay and `MW2_UNLOCK_ALL=1`, as Modern Warfare 3's.
- **Advanced Warfare's checkpoints are kept**
  ([docs/AW-BRINGUP.md](docs/AW-BRINGUP.md#checkpoints-the-left-trigger-setupsh-24-november-2026),
  [docs/saves.md](docs/saves.md#advanced-warfares-checkpoints)): the title
  writes a checkpoint to the save only at the pause menu's Save and Quit,
  so a campaign left any other way resumed at the level's start. The
  runtime now gives the title's own `savegame_lastcommit` whenever a
  checkpoint is committed; Resume Game after the app was stopped goes on
  from the checkpoint, on Windows and on the Retroid Pocket Flip 2, in a
  release-signed build too. `MW2_NO_CHECKPOINT_WRITE=1` keeps the
  console's way. `setup.sh` has been run from end to end for this title
  (5 min 46 s on Ubuntu under WSL2, installed on the Flip 2).
  `MW2_INPUT_LIVE=<file>` (diagnostic) is an input script written while
  the game runs. Still open: a level played from start to end without a
  start point. Fixed with it: a tap on the middle of the touch LT pressed
  the D-pad on the Flip 2 (where touch controls overlap, the touch is the
  nearer one's, in every title's app); `setup.sh` pushed one of Advanced
  Warfare's two packages; and `setup.sh` stopped at libadrenotools when
  run a second time, for every title.
- **Advanced Warfare's multiplayer on the two devices, the rest**
  ([docs/AW-BRINGUP.md](docs/AW-BRINGUP.md#the-rest-on-the-devices-24-november-2026)):
  the AYN Thor and the Retroid Pocket Flip 2 meet by Xbox LIVE's Find
  Match through the relay (119 and 60 frames a second); Exo Survival
  starts from the campaign's own menu entry on both, and the two play it
  together through the relay; a bot leaves a full match for a joining
  player. Exo Survival's rounds 2 to 5 and its Exo upgrade station were
  seen with a test harness that keeps the player alive, which is not in
  the source: the title has no cheat for it, and without one the players
  driven here were killed in round 1.
- **Advanced Warfare's frame rate, measured on both devices**
  ([docs/AW-BRINGUP.md](docs/AW-BRINGUP.md#frame-rate-on-the-two-devices-24-november-2026)):
  `MW2_SCENE` for both of its executables, and an 832x480 scene on an Adreno
  6xx as in the other titles (Seoul's drop pod on the Retroid Pocket Flip 2:
  57.8 frames a second at the console's scene, 59.5 with it); at 60 on a
  60 Hz display the display paces it, not the guest's blank (79% of frames
  on time to 95%). On the AYN Thor the campaign's first level and a bot
  match hold 118 to 119 at the 120 cap, without the sun's shadows as
  Modern Warfare 3; its heavier Fusion is 108.
- **Advanced Warfare's campaign, a level's end and the Flip 2**
  ([docs/AW-BRINGUP.md](docs/AW-BRINGUP.md#a-levels-end-the-next-level-the-flip-2-24-november-2026)):
  on Windows Seoul's ending plays into its After Action Report and on into
  Atlas, from a start point of the level's own script (`set start
  seoul_finale_scene_start` before `devmap seoul`), and Atlas goes on to
  its training exercise. The Retroid Pocket Flip 2 plays New Game into
  Seoul, Resume Game and Atlas from Mission Select at 60 frames a second,
  from an app that one unattended `setup.ps1 -Device` run built and
  installed (8 min 43 s from the two disc images), and from game code it
  built itself (12 min 41 s, [docs/ondevice-build.md](docs/ondevice-build.md)).
  Known: a checkpoint within a level is reached and reloaded after a
  failure, and is not written to the save, so Resume Game starts the level
  again.
- **Call of Duty: Advanced Warfare, started**
  ([docs/AW-BRINGUP.md](docs/AW-BRINGUP.md)): titles `aw` and `awmp`, for
  Windows and Android (`com.aw.recomp`, built by `setup\setup.cmd -Game aw
  -Iso <game disc> -InstallIso <install disc>`; nothing is published). Both
  executables recompile clean, the install disc's two content packages are
  mounted as the game expects, and the campaign reaches its main menu and
  plays its first level on Windows and on the AYN Thor, with its exposure
  right (the scene's luminance is written back for it). The app's installer
  takes the two disc images one after the other. A first run's Brightness
  and Safe Area screens want an adjustment (a direction) before they take A.
  `tools/check_aw_xex.py`, `tools/extra_instructions.py`,
  `tools/ctr_branch_extents.py`.
- **Advanced Warfare's stepped-over instructions, checked.** The twelve
  instructions and the two half-float unpacks its configuration replaces by
  calls (`runtime/recomp/ppc_extra_instructions.cpp`) are compared with
  their definitions, element order included, by
  `tests/ppc_extra_instructions_test.cpp`: cases worked out by hand, every
  half float there is, and random sweeps against a model written in the
  console's terms. All fourteen are as defined (run on x86-64, with and
  without optimisation); none needed a change.
- **Advanced Warfare's Xbox LIVE menu, on a relay.** Its logon to the
  publisher's servers (one HTTPS request through XHttp, answered inside the
  game), the lobby, the playlists (`relay/playlists_aw.info`: Team
  Deathmatch and Free-for-all on the disc's thirteen maps) and its
  matchmaking, which lists and finds sessions through the relay's listings.
  Seen with two copies on Windows through `mw3.yassin.app`: Find Match into
  one match, and a private match joined by invitation. The relay needs no
  change. `MW2_UNLOCK_ALL` answers its item check again, which applies
  under Live. Exo Survival starts from launch data (the mode the campaign's
  menu hands over) and was played by one copy and by two through the relay,
  round 1 only. Nothing of this was run on a device
  ([docs/AW-BRINGUP.md](docs/AW-BRINGUP.md)).
- `setup/setup.sh` builds Advanced Warfare on Linux (`--game aw`; with
  `--install-iso` the install disc's two packages are read out of its image
  and copied to the phone).
- `MW2_AUDIO_DUMP=<file.wav>` writes the title's mix as it submits it, for
  checking the sound of a run nobody listened to
  ([docs/switches.md](docs/switches.md)).
- **Advanced Warfare's multiplayer plays a System Link match on Windows**
  ([docs/AW-BRINGUP.md](docs/AW-BRINGUP.md#the-multiplayer)): hosted from
  Create Game on Ascend, Bio Lab, Detroit and Retreat, and joined by a second
  copy over the local network. `MW2_BOTS`, `MW2_BOT_SKILL`, `MW2_BOT_TEAMS`
  and the console's `bots` line set the title's own bots (11 at most), which
  use the maps' paths and the exo's jumps. The title has a network link when
  a service started and its sockets are the service's, as Modern Warfare
  3's. Its streamed textures are no longer noise (`T_Image_FlushMove`).
  Create a Class needs no unlock switch in System Link: a new profile's
  Pick 13 is full and its weapons have no padlock. On the AYN Thor and the
  Retroid Pocket Flip 2 a hosted match with 6 bots holds 119 and 60 frames a
  second (Retreat, Detroit, Comeback), and the two play one match through
  the relay, each hosting in turn. Not working yet: Xbox LIVE.
- **Advanced Warfare: a join is no longer lost while the level loads.** A
  copy joining a match says nothing while its first frames of the level
  compile their shaders (6 to 11.5 seconds on Windows), and the title's
  host drops a player after 10 (`sv_timeout`): "Server Disconnected", on
  the local network as through the relay, by chance. A host built from this
  source waits as long as the title waits for a player still connecting, 40
  seconds (`runtime/aw_server.cpp`). The relay is unchanged. A copy silent
  for twenty seconds or more still gives up by itself.

### Fixed
- **Advanced Warfare: the sun's far shadows are there in every frame.** With
  Sun shadows on, shadows a few metres from the player and beyond, a
  building's on the ground, came and went for single frames while standing
  still (a tester's "yellow wedge" on Solar; Riot the same). The title
  writes the nearest depth into the middle of the far shadow map, the part
  the near map covers, once before the map's casters and once after the
  command buffer a worker recorded for them has run; the renderer answered
  either by emptying every depth image, so the map held only the casters
  drawn after the second: none when the worker had finished in time, some
  or all when the title had to draw them itself. Such a rectangle is now
  left undrawn (`runtime/gpu/vulkan/renderer_draw.cpp`,
  [rendering.md](docs/rendering.md)). The app only; the game code is as it
  was.
- **An invitation goes only to the player you choose.** "Invite network
  players" in the pause menu, the lobby's Invite and F6 on Windows invited
  everyone the game could hear, and through the server that is everybody
  playing there: a stranger's copy got one in testing. Now you get a list
  of the players heard (**Invite a network player** in the app, the
  friends screen on Windows) and the one you pick is the only one invited.
  Through the server a private match is also no longer announced to
  everyone: only the players you invited are told where it is, so nobody
  else can list it under "Join network game" or join it. On your own
  network it is still shown to everyone there. A friend on an older
  version can still be invited; to join you from his pause menu without an
  invitation he needs this one. Checked on a Retroid Pocket Flip 2 through
  `mw3.yassin.app`, with two copies on a PC set to accept invitations and
  somebody else's copy on the server: the one tapped joined the lobby and
  the match, the other two heard nothing
  ([docs/multiplayer.md](docs/multiplayer.md#lan-and-server)). The server
  itself is unchanged.
- **Advanced Warfare: Combat Readiness Program has its bots.** The match
  started with you alone in it and was forfeited after twenty seconds. The
  mode is the game's practice match, three bots a side, and it fills when
  the playlist says so; ours did not (`relay/playlists_aw.info`). On a
  Flip 2 the match now plays at 60 FPS beside and against bots. The app's
  **Bots**, when not at None, still sets how many
  ([docs/AW-BRINGUP.md](docs/AW-BRINGUP.md#exo-survival-under-xbox-live-combat-readiness-program-24-november-2026-windows)).
- **System Link between two devices that do not find each other: the app
  says why.** Our two test devices stopped hearing each other over LAN,
  and the cause was the network, not the game: one was on the router's
  Wi-Fi and the other on a second router's (a mesh system with a network
  of its own). LAN only reaches devices on the same Wi-Fi network. With
  nobody heard, "Join network game" and "Invite a network player" now ask
  whether both devices are on the same Wi-Fi and point to **NETWORK:
  Online**, which joins two networks; the READMEs' troubleshooting and
  [docs/multiplayer.md](docs/multiplayer.md#lan-and-server) say the same.
  On one network LAN works as before: an AYN Thor listed and joined a
  PC's System Link match (119 FPS).
- **A rare freeze for good in the middle of play, in all four games.** The
  runtime watches the memory the game hands the GPU by making its pages
  read-only, and a game thread that writes to one makes it writable again.
  A thread put aside in the middle of that, while another thread wrote to
  the page and the renderer watched it again, could leave the page
  read-only and recorded as writable: every later write to it then failed
  and was tried again for ever, with the picture stopped. The next write to
  such a page now puts it right (`runtime/gpu/memory_watch.cpp`). It was
  found in a title still being brought up, which stopped there in two
  matches of six and in none of the thirteen played since. No freeze of the
  four published games has been traced to it, but they run the same code
  and could have met it. App only: no game code is built again. On an AYN
  Thor, Modern Warfare 2 (S.S.D.D.) drew the same frames with and without
  it at the same speed, Call of Duty 4 (The Bog) and Advanced Warfare
  (Lagos) played, and Modern Warfare 3 was run in its menus only.
- **Advanced Warfare at 2x and 3x: the picture in a level was a white
  wash.** With **Settings → Internal render multiplier** above 1x
  (`MW2_SCALE`) the menus and the lobby were right and a match was all but
  white, on the AYN Thor and on Windows. The title works its exposure out
  from a 16x16 surface of the scene's luminance that it reads from memory,
  and the write-back that gives it one was left out under a scale: the
  title took every scene for pitch dark. The surface is now read at its
  drawn size and each texel written as the mean of the four or nine drawn
  for it ([docs/rendering.md](docs/rendering.md#resolution-scale)).
- **Add DLC said "No map packs here yet" for the whole of a copy** from a
  folder chosen with the system's picker (the screen's resume wrote over
  "Copying…"): a quarter of an hour of it with a console's whole folder.
- **`setup.sh` and Advanced Warfare's two discs.** Given the install disc
  as `--iso`, setup refused its `default.xex` as "Unsupported" and left it
  in `aw/tu0`, where the next run found it and refused the right disc too.
  A refused executable is now deleted, the two images given the wrong way
  round are taken the right way round, and the message otherwise says which
  option takes which disc.
- **`setup.sh` and the system's programs.** The programs it needs are
  checked before anything else and named with the one command that
  installs them (apt, dnf, pacman or zypper). It offers to run that
  command only at a keyboard: with `--yes` it used to start `sudo` and wait
  for a password nobody was there to type. A failing `apt-get update` (a
  third-party repository's expired key) no longer stops it.
- **`setup.sh --xex-dir` naming the repository's own folder** (`aw/tu0`)
  stopped at `cp: ... are the same file`.
- **The sound no longer falls behind the picture the longer you play, in all
  four games on Android.** The mixer made its 256-sample frames every 5333
  microseconds on the system's clock, 62 samples in a million more than a
  device plays, and what was made beyond what was played stayed in the
  output's queue for good: 3.3 ms more every minute on the Retroid Pocket
  Flip 2 and 3.7 on the AYN Thor (the queue from 4 to 41 ms in ten minutes
  there), so the sound of everything was a tenth of a second late after half
  an hour and 170 ms late, where the queue is full, after about fifty
  minutes. A cutscene's speech against its lips is where it shows, and a
  Bink movie's too: the title times a movie's pictures to the sound it has
  handed over, not to what is heard. Now the mixer follows the device (half
  a hundredth slower while the queue holds more than it does when both are
  on time, as much faster while it is empty), and the queue is 6.7 ms after
  ten minutes as at the start there, and on the Flip 2 a movie started ten
  minutes in has its sound 17 ms after its picture (12 ms for one started
  after thirty seconds). A mixer frame that came late (a level
  starting, pipelines compiling) used to be passed over, which left every
  sound then playing that much behind until it ended (107 ms in one level
  start on the Thor, 60 ms over two minutes of a loading movie on the Flip
  2): it is mixed now, and the frames mixed late are not played once the
  queue is back to what it holds on time. Measured with `MW2_TRACE_MOVIES=1`
  (new: a movie's pictures, the mixer's frames and the output's queue on one
  clock, [docs/switches.md](docs/switches.md)) against the movie's own sound
  track found in `MW2_AUDIO_DUMP`'s file; [docs/audio.md](docs/audio.md).
  An application update, with nothing to build again.
- **The log says when the device keeps the sound off its low-latency
  output.** A system-wide equaliser or sound effect does that, and so do
  Bluetooth headphones; the sound is then a tenth of a second and more
  behind the picture whatever the game does (a movie's sound 124 ms after
  its picture on the AYN Thor with JamesDSP on, 36 ms with it off).
- **A folder of disc images is taken as that, in all four games.** A player
  who keeps his `.iso` files in a folder of their own
  (`<SD card>/Roms/xbox 360/Call Of Duty - Advanced Warfare/`) and chose that
  folder was treated as having chosen a disc's extracted files: the build
  screen said there was no `default.xex` in it, and the install screen
  switched to **Copy the game files into the app** and failed the same way.
  Now the images in a chosen folder are told by what is in them (the title's
  number in the executable, Advanced Warfare's install disc by its package
  folder) and taken: both of Advanced Warfare's at once. The browser says
  that an `.iso` can be tapped, a folder with nothing of this game says so,
  and when a folder really is extracted files the install screen says why
  **Play from the disc image** is greyed out instead of only switching.
- **A disc image is found wherever it lies.** The build screen and the
  launcher looked in the Download folders only; they now look through the
  device's storage and each memory card, four folders deep, for an image of
  this game under whatever name. Advanced Warfare's install disc is found
  with its game disc, and the two can be selected together in the Files app.
- The app's browser lost the way back to the device's own storage once a
  memory card had been opened; the top of each storage now lists the others.
- **Advanced Warfare no longer flickers.** A few times a second one frame
  was brighter than its neighbours, the whole picture with the HUD (seven
  times in eight seconds of the multiplayer's lobby and ten in twelve
  seconds of a match on a Retroid Pocket Flip 2; the logs of Windows runs
  show it too). The game's Brightness reached the screen for those
  frames only: the rest were shown through a plain ramp, because a block
  the game's graphics library reads at every frame was left as the stack
  had it. It is filled now, so every frame has the game's Brightness and
  the picture is a little brighter than before; lower
  **Options > Brightness** if you had raised it to make up. Modern Warfare
  3 never showed its own Brightness for the same reason and does now;
  Modern Warfare 2 and Call of Duty 4 are unchanged
  ([docs/rendering.md](docs/rendering.md#gamma)).
- **Call of Duty 4 holds an FPS limit of 45**, set in the game's menu or
  before the start: its own limiter let three frames through in the time
  of one (136 a second, which the display then paced), so the runtime
  holds its presents to the limit instead: 45.0 on both devices.
- **The on-screen controls stay off** (and every other choice made in the
  game stays made): the launcher and the game are two processes with one
  preference file, each wrote its own stale copy over the other's, and a
  write still queued when the game's process was killed was lost. The
  file is read again when the other process has written it, and the game
  waits for its writes before it ends. With them off, the Menu button and
  Select and Start on a controller still open the menu that turns them on.
- Settings offered Detail at distance in Call of Duty 4 and Advanced
  Warfare, which have no such hook; it is Modern Warfare 2's alone.
- **Advanced Warfare: wall panels drawn as coloured noise for a whole
  match, now and then.** The title draws some moves of its streamed
  images' pool in pieces; the copy was made at the first piece and the
  move forgotten, so a later piece could be taken for the next move to
  the same place, whose copy was then made too early, from memory the
  pool had not filled yet (4 to 146 times in 150 seconds on each of the
  thirteen multiplayer maps; seen as noise once, on Bio Lab's outside in
  Exo Survival). A move is now held until its last piece
  (`runtime/image_move.cpp`,
  [docs/AW-BRINGUP.md](docs/AW-BRINGUP.md#wall-panels-as-coloured-noise-24-november-2026)).
  Modern Warfare 2 and 3 draw every move in one piece and are unchanged.
- **Advanced Warfare: Create a Class had padlocks under Xbox LIVE on a
  phone.** The app set `MW2_UNLOCK_ALL` for Modern Warfare 3 only; it now
  sets it for Advanced Warfare's multiplayer too, with its own switch in
  Settings ("Unlock all items", on unless turned off).
- `NtCreateSemaphore` read its counts from the registers of Windows' call,
  which has an access mask this console's has not (Modern Warfare 3 imports
  it too).
- **Advanced Warfare: textures drawn as coloured noise.** The title's pool
  of streamed images moves a block by having the GPU copy it, which the
  renderer does not do; the copy is now made as it is for the earlier
  titles (`T_Image_FlushMove`, `runtime/image_move.cpp`). Buildings, faces
  and the drop pod of the first level were wrong from its first minute.
- **Setup no longer installs on a phone nobody chose.** With more than one
  phone connected, a run that asks nothing (`-Yes` / `--yes`, or no
  keyboard) and names none (`-Device` / `--device`) took whichever adb
  listed first, and for Advanced Warfare copied 4 GB to it. It now installs
  on none, says the build is ready and prints the command for each phone.
  With somebody at the keyboard, or one phone, nothing changes
  (`setup/setup.ps1`, `setup/setup.sh`).

## [v0.1.7] - 2026-11-24

Modern Warfare 3's and Modern Warfare 2's v0.1.7 and Call of Duty 4's
v0.1.2, from the same commit.

### Highlights
Each game's release notes, in plain text.

Modern Warfare 3, v0.1.7

- No PC needed: build the game code on your device in about 5 to 8 minutes.
  Install the app, choose Build on this device, pick your disc image (.iso)
  with the Files app, and tap Build. The app fetches the compiler once (43
  MB), then works in the background with a progress bar: you can pause it,
  use other apps or lock the screen. Measured: 4 min 40 s on an AYN Thor
  (Snapdragon 8 Gen 2), 8 min on a Retroid Pocket Flip 2 (Snapdragon 865, 8
  GB). A PC still works as before (setup.cmd, or setup.sh on Linux).
- Play straight from the disc image. Install & Play no longer copies 7 GB:
  the game reads its files out of the .iso where it lies, on the device or
  on an SD card, and is ready in a second. Loading takes the same time as
  from copied files. Copying is still a choice, and Settings, Files moves an
  installed game either way.
- The image is chosen once: Install & Play uses the one you picked for the
  build.
- Your own map packs (experimental): the multiplayer lists and mounts the
  downloadable content packages you copy from your own console into a dlc
  folder. Tried with test packages only; no real map pack yet.
- The start screen names the two steps of setting up, says which is done,
  and leads to the first.
- A hot device or one short of memory builds with fewer compilers instead of
  stopping; a build Android interrupts carries on by itself.

The game package built for v0.1.0 to v0.1.6 still fits: nothing to build
again.

Modern Warfare 2, v0.1.7

- No PC needed: build the game code on your device in about 3 to 6 minutes.
  Install the app, choose Build on this device, pick your disc image (.iso)
  with the Files app, and tap Build. The app fetches the compiler once (43
  MB), then works in the background with a progress bar: you can pause it,
  use other apps or lock the screen. Measured: 3 min on an AYN Thor
  (Snapdragon 8 Gen 2), 5 min 30 s on a Retroid Pocket Flip 2 (Snapdragon
  865, 8 GB). A PC still works as before (setup.cmd, or setup.sh on Linux).
- Play straight from the disc image. Install & Play no longer copies 7 GB:
  the game reads its files out of the .iso where it lies, on the device or
  on an SD card, and is ready in a second. Loading takes the same time as
  from copied files. Copying is still a choice, and Settings, Files moves an
  installed game either way.
- The image is chosen once: Install & Play uses the one you picked for the
  build.
- Your own map packs (experimental): the multiplayer lists and mounts the
  downloadable content packages you copy from your own console into a dlc
  folder. A test package played Rust; no real map pack has been tried yet.
- The start screen names the two steps of setting up, says which is done,
  and leads to the first.
- A hot device or one short of memory builds with fewer compilers instead of
  stopping; a build Android interrupts carries on by itself.

The game package built for v0.1.0 to v0.1.6 still fits: nothing to build
again.

Call of Duty 4, v0.1.2

- No PC needed: build the game code on your device in about 2 to 4 minutes.
  Install the app, choose Build on this device, pick your disc image (.iso)
  with the Files app, and tap Build. The app fetches the compiler once (43
  MB), then works in the background with a progress bar: you can pause it,
  use other apps or lock the screen. Measured: 2 min 12 s on an AYN Thor
  (Snapdragon 8 Gen 2), 3 min 49 s on a Retroid Pocket Flip 2 (Snapdragon
  865, 8 GB). A PC still works as before (setup.cmd, or setup.sh on Linux).
- Play straight from the disc image. Install & Play no longer copies 7 GB:
  the game reads its files out of the .iso where it lies, on the device or
  on an SD card, and is ready in a second. Loading takes the same time as
  from copied files. Copying is still a choice, and Settings, Files moves an
  installed game either way.
- The image is chosen once: Install & Play uses the one you picked for the
  build.
- Your own map packs (experimental): the multiplayer lists and mounts the
  downloadable content packages you copy from your own console into a dlc
  folder. Tried with test packages only; no real map pack yet.
- The start screen names the two steps of setting up, says which is done,
  and leads to the first.
- A hot device or one short of memory builds with fewer compilers instead of
  stopping; a build Android interrupts carries on by itself.

The game package built for v0.1.0 and v0.1.1 still fits: nothing to build
again.

### Added
- **Build the game code on the device itself**
  ([docs/ondevice-build.md](docs/ondevice-build.md)): no PC and no GitHub,
  for all three games. The launcher's two steps lead with **Build on this
  device**; the build screen takes the disc's two executables from a disc
  image chosen with the Files app (on the device or a memory card, no
  storage permission), from one in Download or from the installed game
  files, installs the toolchain package from its release, and recompiles,
  compiles and links in the background with a progress bar, the time left,
  pause and carry on. Whole builds: Modern Warfare 2 in 3 minutes on an AYN
  Thor and 5 and a half on a Retroid Pocket Flip 2 (8 GB), Modern Warfare 3
  in 4 min 40 s and 8, Call of Duty 4 in 2 min 12 s and 3 min 49 s. Played
  on what was built: Call of Duty 4's F.N.G. on both devices, and a System
  Link match hosted in each game. The library is loaded from the app's own
  storage; a game package built on a PC still works. After an update that
  needs new game code the same entry builds it again, with no disc image.
  - **The toolchain package has a release of its own**
    ([docs/android-releases.md](docs/android-releases.md#the-toolchain-release)):
    `toolchain.yml` builds `recomp-toolchain.apk` from sources on a GitHub
    runner (45 minutes), signs it with the release key and drafts the
    pre-release `toolchain-v1` in Modern Warfare 3's public repository, with
    the licences, every notice and the recompiler's whole source (it is
    under the GPL-3.0). `setup/toolchain.json` names the release, the
    version and the APK's SHA-256; an app downloads that file, hands it to
    Android's installer only when the hash is the list's, and uses only a
    package of that version. `MW2_TOOLCHAIN_URL` and
    `tools/serve_test_release.py --toolchain` try it before it is published.
  - The disc image is chosen once: the one the build took the executables
    from is what Install & Play offers, a document on a memory card
    included.
  - Memory and heat were made to happen on the Flip 2: with 1.3 GB free the
    build ran seven compilers and then eight again; with 0.4 GB Android
    ended it and it started again by itself and finished; at a reported
    47 °C it ran four, at 51 °C one.
- **Building the game code without a Windows PC**
  ([docs/BUILD-WITHOUT-PC.md](docs/BUILD-WITHOUT-PC.md)).
  - `setup/setup.sh`: setup for Linux, for all three games
    (`bash setup/setup.sh --game mw2 --iso <file>`). It fetches a pinned JDK
    and the Android SDK and NDK into `.toolchain/`, reads and checks the
    executables, recompiles, builds the game package, downloads the
    published app and installs both over adb (`--device`). The number of
    compilers follows the free memory, and it says how much memory and time
    the build took. Android only; the Windows game stays `setup.ps1`'s.
    Tested on Ubuntu 24.04 (WSL2) from a fresh clone for Modern Warfare 2:
    2 minutes 32 seconds, 3.3 GB of memory in use at most, the same
    statement as the Windows build's, and the package starts the game on a
    Retroid Pocket Flip 2. One compiler takes 320 MB at most.
  - With no PC at all: the app's **Settings → Files → Prepare files for
    building online** writes the disc's two executables into Download (from
    the installed game files, or read out of the disc image), and the
    workflow in `setup/recomp-builder/` (the template repository
    `yassinsolim/recomp-builder`) builds the game package from them in the
    player's own private repository. It refuses to run in a public
    repository and keeps the package as a draft release, which only the
    owner can see. Not yet run on GitHub from start to finish, and not in
    the READMEs until it has been.
  - The app's messages about missing or outdated game code name both.
- The build tools for building the game code on the phone, as a package of
  their own (`com.recomp.toolchain`, `android/toolchain`,
  `tools/toolchain/build.sh`): clang and lld 19.1.7, XenonRecomp and
  XenonAnalyse for arm64 Android, with Android's headers from AOSP and LLVM's
  libraries built from source, nothing of the NDK's. Modern Warfare 2's game
  library builds with it on an AYN Thor in a minute and a half and on a
  Retroid Pocket Flip 2 in two and a half, and states what the PC's states
  ([docs/ondevice-build.md](docs/ondevice-build.md)).
- `tools/check_no_game_files.py` refuses a tracked APK and any tracked file
  over 20 MB.
- **Play from the disc image, on the device or a memory card (all three
  games, Android).** Install & Play no longer copies 7 GB: the game reads its
  files out of the `.iso` where it is, and only the two executables and the
  start screen's picture (11 MB) go into the app. The image may be in
  `Download`, on a memory card, or anywhere the Files app reaches (the app
  keeps the permission and reads through the open document, so no all-files
  access is needed). Copying the files into the app is still a choice on the
  install screen, and **Settings → Files → Change where the game is read
  from** moves an installed game either way, offering to delete the 7 GB of
  copies. Saves, settings, mods, camouflage packs and an update's files stay
  in the app, and a file there is read before the image's. Measured on a
  Retroid Pocket Flip 2 (cold file cache, two runs each): Modern Warfare 2's
  S.S.D.D. loads in 3.6 s from the image on the device, 3.7 s from copied
  files and 3.8 s from the image on a memory card (exFAT, 59 MB/s); The Gulag
  in 6.2, 6.3 and 6.9 s; no late frames in the half minute after either.
  From the image: Modern Warfare 2's Terminal (multiplayer) 5.9 to 6.5 s,
  Modern Warfare 3's Survival on Resistance 13.2 to 13.5 s, Call of Duty 4's
  F.N.G. 5.1 s with its high mips read from the image's `highmip` folder
  (`runtime/kernel/volume.{h,cpp}`, `kernel/files.cpp`, `DiscImage.kt`,
  `InstallActivity.kt`; [docs/android.md](docs/android.md#the-game-files),
  [docs/runtime.md](docs/runtime.md#files)).
- **Your own map packs (experimental).** The multiplayer of each game lists,
  mounts and reads the downloadable content packages a player copies from
  their own console into a `dlc` folder, where they lie, with the licence
  bits the package carries. Tested with synthetic packages made from a disc's
  own files (Modern Warfare 2 played Rust out of one); **no real map pack has
  been tried**, and Modern Warfare 2's and 3's were made for a later game
  version than the disc's. What to supply, what the runtime does and what is
  untested: [docs/dlc.md](docs/dlc.md).
- **The two steps of setting up, said first.** The app is published without
  the game's code, and a player who installed it alone ran Install & Play and
  only then read "The game code is not on this device". The launcher now
  shows both steps with which is done (1. build the game code, on the device
  or on a PC; 2. Install & Play), in a dialog at the start while the game
  code is missing, with **Build on this device** and a button to the
  README's new **Two steps to play** section, which each of the three
  READMEs now opens with.
- The file browser lists a memory card at the top of the device's storage.

### Tests
- `kernel_files_test`: a synthetic disc image (by path and by descriptor)
  under the game folder, and a synthetic content package mounted as a drive;
  `kernel_xam_test`: the downloadable content enumerator. Both were built
  with the NDK and run on an arm64 Android device.

### Fixed
- Install & Play offered another game's disc image when it was the only one
  in Download (Modern Warfare 3's, to Modern Warfare 2's app): the image
  the build screen checked comes first.
- "1 compilers at once".

## [v0.1.6] - 2026-11-24

Modern Warfare 3's and Modern Warfare 2's v0.1.6 and Call of Duty 4's
v0.1.1, from the same commit.

### Highlights
Each game's release notes, in plain text.

Modern Warfare 3, v0.1.6

- Private matches and invitations work through the server. Joining a
  private match ended in "Unable to join game session"; the pause menu now
  has Invite network players and Join network game.
- A name of your own online. Every device was "Player 1". The name is now
  your device's (for example "AYN Thor 5DF4") until you type one, and the
  multiplayer asks once at its first start.
- The start screen says when the system holds the screen under the FPS
  limit (an AYN Thor put back to 60 Hz) and how to change it: Settings,
  Display, Smooth Display, or the refresh rate tile in the quick settings.
- Join network game lists every player, two of one name included.
- After a new graphics driver or a lost driver cache, the pipelines of maps
  played before are compiled on the fast cores during menus and loading:
  413 in 5.7 s on a Retroid Pocket Flip 2, where they took 39.9 s.
- A tidier update dialog: the notes as a list, and whole. You see it from
  the next update on.
- The launcher no longer starts the game again after you quit, when Android
  had closed the launcher during the run.
- The bots run on code now shared by all three games; they play as before.

The game package built for v0.1.0 to v0.1.5 still fits: nothing to build
again.

Modern Warfare 2, v0.1.6

- A name of your own online. Every device was "Player 1". The name is now
  your device's (for example "AYN Thor 5DF4") until you type one, and the
  multiplayer asks once at its first start.
- The start screen says when the system holds the screen under the FPS
  limit (an AYN Thor put back to 60 Hz) and how to change it: Settings,
  Display, Smooth Display, or the refresh rate tile in the quick settings.
- Join network game lists every player, two of one name included.
- A tidier update dialog: the notes as a list, and whole. You see it from
  the next update on.
- Small CPU savings in the renderer: its look-ups went from 9% of the
  render thread's time to 5% in S.S.D.D. The frame rate is the same within
  what two runs differ by.
- After a new graphics driver or a lost driver cache, the pipelines of maps
  played before are compiled on the fast cores during menus and loading.
- The launcher no longer starts the game again after you quit, when Android
  had closed the launcher during the run.
- The bots run on code now shared by all three games; they play as before.

The game package built for v0.1.0 to v0.1.5 still fits: nothing to build
again.

Call of Duty 4, v0.1.1

- Bots. On the start screen: Multiplayer, then BOTS, to choose how many (up
  to 17) and how good. Host a System Link match and they join it, pick a
  team and a class, fight, score, and leave to make room when a player
  joins. The pause menu changes their number in a match. Six on Crash
  played a ten-minute match at 60 FPS on a Retroid Pocket Flip 2.
- Their limits: the maps have no path data for them, so they feel their way
  round walls; no grenades or objectives. They join only the matches your
  device hosts.
- Xbox LIVE Find Match in Free-for-all, and a private match joined from the
  pause menu (Join network game), were played between two devices through
  the server.
- Quitting after INSTALL & PLAY stays in the launcher: it started the game
  again when Android had closed the launcher during the run.
- A name of your own online. Every device was "Player 1". The name is now
  your device's (for example "AYN Thor 5DF4") until you type one, and the
  multiplayer asks once at its first start.
- The start screen says when the system holds the screen under the FPS
  limit (an AYN Thor put back to 60 Hz) and how to change it: Settings,
  Display, Smooth Display, or the refresh rate tile in the quick settings.
- A tidier update dialog: the notes as a list, and whole. You see it from
  the next update on.

The game package built for v0.1.0 still fits: nothing to build again.

### Added

- **Bots in Call of Duty 4's multiplayer.** The launcher's **Bots** entry,
  Settings → Multiplayer and the pause menu's **Bots in my matches** are in
  Call of Duty 4's app as well: choose how many (up to 17) and how good,
  host a System Link game, and the bots join it, pick a team and a class,
  fight, score and leave to make room when a player joins. On the PC:
  `MW2_BOTS` (up to 23: this game's server has 24 slots), `MW2_BOT_SKILL`,
  `MW2_BOT_TEAMS`. `runtime/bots.cpp` plays all three games' bots now; Call
  of Duty 4's addresses are in `runtime/title.h` with how each was found
  ([docs/multiplayer.md](docs/multiplayer.md#call-of-duty-4s-bots)). The game
  package built for v0.1.0 still fits: nothing to build again.
- **A name of your own online.** Every device was "Player 1". The name is now
  the device's until you give one (its model and four characters, "AYN Thor
  5DF4"), and the first start of the multiplayer asks for it. On Windows
  setup offers the computer's name the same way.
- **The launcher says when the screen is held under the FPS limit** (an AYN
  Thor put back to 60 Hz), and where to change it; the note in the game fits
  the two lines Android shows of it.
- **Modern Warfare 3: Invite network players and Join network game** in the
  pause menu whenever it plays through a relay.

### Fixed
- **Join network game lists every player.** Two players with the same name
  were one line; they are told apart by their ids now.
- **Modern Warfare 3's private match can be joined** (and an invitation to it
  accepted). It ended in "Unable to join game session" after twenty seconds.
- **The update's notes** are shown as a list with titles, without Markdown's
  signs, and whole.
- **The launcher does not start the game again** after a Quit when Android
  had ended the launcher under the run.
- **After a new graphics driver or a lost driver cache** the pipelines a
  previous run recorded are compiled on the fast cores while a menu or a
  loading screen is up: 413 of them in 5.7 s on a Retroid Pocket Flip 2
  where they took 39.9 s.

### Changed
- **The ring consumer's look-ups, measured on the AYN Thor**
  ([ANDROID-PROGRESS.md](docs/ANDROID-PROGRESS.md#the-ring-consumer-profiled-on-the-ayn-thor-24-november-2026)).
  The vertex ranges a frame slot keeps are two rows in the order of their
  starts in place of trees, and the ranges met once a table; the shaders,
  pipelines and shader loads asked for lately are found by their hash before
  the maps are; an address' heap block is remembered by its megabyte. By
  simpleperf the look-ups go from 9% of the consumer's time to 5% in Modern
  Warfare 2's S.S.D.D.; the frame rate is what it was within what two runs
  differ by (Team Player 82.2 to 83.9 frames a second before, 81.5 to 85.7
  after), and the picture is the same.

## [v0.1.5] - 2026-11-23

Modern Warfare 3's and Modern Warfare 2's v0.1.5, and Call of Duty 4's first
release, v0.1.0, from the same commit.

### Highlights
Modern Warfare 3 and Modern Warfare 2 (plain text: the app's update dialog
shows a release's notes as they are written).

- Online: each copy now uses a network port of its own, so two devices on
  the same Wi-Fi can both reach the server. Before, the second one timed
  out ("did not answer within 5 seconds") and stayed offline.
- A memory leak in the shared online code is fixed. It ended long Call of
  Duty 4 matches; ten-minute Modern Warfare 3 and 2 matches showed no sign
  of it.
- Setup moves the game files aside in a second when it replaces an app
  signed with another key, instead of copying 6 to 8 GB out and back.

The game package built for v0.1.0 to v0.1.4 still fits: nothing to build
again.

### Added
- **Call of Duty 4: Modern Warfare, a third game**, with a public repository
  of its own, `yassinsolim/cod4-recomp`, whose releases carry its app
  (`com.cod4.recomp`, v0.1.0 first; `README-COD4.md` is that repository's
  README). `setup\setup.cmd -Game cod4` builds the game code from your own
  disc for Android and Windows and downloads the published app, which
  updates itself from there. The campaign and a System Link match play;
  `docs/COD4-BRINGUP.md` says what has been checked and what has not.

### Fixed
- **Call of Duty 4, before its first release**: the larger campaign levels load
  instead of ending in "Out of memory"; the multiplayer starts on Android,
  and a System Link search finds a host on another device; a core no longer
  spins waiting for the sun's occlusion count at 120 frames a second.
  Measured on the AYN Thor and the Retroid Pocket Flip 2
  (`docs/COD4-BRINGUP.md`). Modern Warfare 2 and 3 are unchanged.
- Call of Duty 4's multiplayer: the app's pause menu no longer offers Modern
  Warfare 2's Max rank, Unlock all and Prestige entries, which write that
  game's stats file.
- Setup, replacing an app signed with another key (all three games): the
  game files and saves are moved aside beside the app's folder, a rename
  that takes a second, where the place it used before made Android copy all
  6 to 8 GB out and back (minutes, and long enough to time out).
- **Online from a second device on the same Wi-Fi** (all three games): every
  copy came to the relay from the same port, and behind some routers the
  second one in a household got no answer ("did not answer within 5
  seconds") and stayed offline until restarted. Each copy now uses a port
  the system picks.
- **Call of Duty 4's Xbox LIVE Find Match** through a relay: the playlists
  offered were Modern Warfare 2's, with maps this game does not have, and a
  Team Deathmatch lobby stayed at "Match beginning in: 0" because the host's
  read of the players' skill was never answered in a form it takes. It has
  its own playlists (Team Deathmatch and Free-for-all on the disc's sixteen
  maps) and the read is answered with no rows. Two players who search in the
  same second no longer end in a lobby each.
- **Call of Duty 4's multiplayer ended every match after about five
  minutes** on a 120 Hz device (ten on a 60 Hz one) with "Xbox 360 Error 6
  while trying to enumerate lsp title servers", and the host's screen stayed
  black: memory the game takes each frame while it looks for a Live server
  was never given back.
- Call of Duty 4's app: the campaign's entry no longer says Special Ops,
  which this game does not have.
- The launcher (all three games) no longer starts the game a second time
  when you quit the run that INSTALL & PLAY started.
- The repository's "MW3 validation" checks build and run again: the fakes
  of two unit tests had fallen behind the runtime (`kernel_xam_test` had no
  stand-in for the voice chat, the network trace and the lobby server;
  `gpu_command_processor_test`'s `Swap` had the old signature).

## [v0.1.4] - 2026-11-23

### Highlights
- **Bots in Modern Warfare 2's multiplayer.** Set them under Multiplayer →
  BOTS on the start screen (how many, up to 17, and how good), then host a
  System Link or private match. They join, pick a team and a class, fight,
  score, and leave to make room for real players. The pause menu changes
  their number in a match; Settings → Multiplayer has the same settings.
- **Their limits**: the maps have no path data for them, so they feel their
  way round walls and are easier to find on a small map. No grenades,
  killstreaks or objectives yet. The disc version only, which is what this
  app is. They join only the matches your device hosts.
- **Modern Warfare 3's bots run on the code Modern Warfare 2's now share.**
  How they fight and score, and the rule that a bot leaves to make room for
  a player, are unchanged.

The game package built for v0.1.0 to v0.1.3 still fits: nothing to build
again.

### Added
- **Bots in Modern Warfare 2's multiplayer.** The launcher's **Bots** entry
  and Settings → Multiplayer are in Modern Warfare 2's app as well: choose
  how many (up to 17) and how good, start a System Link or private match, and
  the bots join it, pick a team and a class, fight, score and leave to make
  room when a player joins. In a match the app's pause menu changes the
  number. On the PC: `MW2_BOTS`, `MW2_BOT_SKILL`, `MW2_BOT_TEAMS`. The disc
  version only, which is what the app is; `runtime/bots.cpp` plays both
  games' bots now, and Modern Warfare 2's addresses are in `runtime/title.h`
  with how each was found ([docs/multiplayer.md](docs/multiplayer.md#modern-warfare-2s-bots)).
  Modern Warfare 2's bots are handed a full load of ammunition when they have
  fired their last round; they would otherwise face their target for the rest
  of their lives.

### Changed
- Modern Warfare 2's multiplayer, disc version, diagnostics builds:
  `MW2_ENGINE_LOG` shows the title's other three prints as well (the server's
  reasons for refusing a connect among them).

## [v0.1.3] - 2026-11-23

### Highlights
- **Custom camos are remembered again.** Since v0.1.2 the choice was dropped
  at every start, so a pack's camouflage showed as plain Gold. Pick yours
  once more after updating.
- **Pack camos shine like Gold** instead of looking near black. The packs
  are unchanged: nothing to fetch or import again.
- **Modern Warfare 3's campaign**: Resume Game no longer stays black after
  the briefing when a mod is switched on.
- **Windows build**: it links again.

The game package built for v0.1.0 to v0.1.2 still fits: nothing to build
again.

### Fixed
- **Resume Game in the campaign no longer stops on a black screen when a mod
  is on.** With any mod turned on in the mods folder (a multiplayer-only one
  included), resuming a campaign save made without it played the briefing
  and then stayed black at 0 FPS; v0.1.2 does the same. The room set aside
  for the mods' scripts lay under the game's own, and a save holds every
  script's position by its distance from the start. The room now lies above
  them, so the game's scripts are where the save expects them. New Game and
  Mission Select were not affected.
- **A pack camouflage stays on the weapon after a restart.** In v0.1.2 a
  camouflage chosen from a pack (the project's own thirteen included) was
  drawn in the run it was chosen in and was plain Gold from the next start
  on, in Create a Class too. At sign-in the game's menus tidy every custom
  class, and on a phone that happened before the stats had loaded; the app
  took it for the player choosing no camouflage and forgot the choice.
  Choose the camouflage once more after updating. The log now says what the
  weapons wear whenever it changes, and why a choice was dropped.
- **Camo packs no longer look near black on a weapon.** A pack camouflage is
  drawn through Gold's image, whose alpha is Gold's gloss; a PC mod's maps
  are opaque, which the game read as a mirror's gloss, so Interstellar and
  Bubble Gum showed only pinpoints of light. A picture without alpha of its
  own is now drawn with Gold's gloss. The packs themselves are unchanged:
  nothing to fetch or import again.
- The Windows build links again (`platform::CoreCount` had no Windows
  definition).

## [v0.1.2] - 2026-11-22

### Highlights
- **Far fewer stutters, and none of the long ones.** Shaders compile in the
  background and what is compiled is saved as you play; a network thread
  that took a whole processor core in every multiplayer match now sleeps.
  A first Seatown match on an AYN Thor: 550 hitches to 91, the longest
  463 ms to 68.
- **Unlock all covers everything in Modern Warfare 3's multiplayer**: every
  strike package, fifteen custom classes, all camouflages (Settings,
  Multiplayer; on unless you switch it off). Your stats are not changed.
- **Bots are easy to find**: a Bots entry under Multiplayer on the start
  screen, a Multiplayer tab in Settings, and the pause menu changes their
  number in a match.
- **Camo packs**: every camouflage of every pack is an entry of its own
  below Gold, and nothing of the game's is replaced. Camo packs (Settings,
  Multiplayer) adds any PC pack from a .zip, .iwd or .iwi files, and
  fetches Solid Colours and Bubble Gum by Sloth, credited with his threads.
- **Animated camos**: a still camouflage can scroll, shimmer or cycle its
  hue.
- **Less texture memory** on Turnip: compressed textures stay compressed.

The game package built for v0.1.0 or v0.1.1 still fits: nothing to build
again.

### Changed
- **Unlock all covers the strike packages**: every Assault, Support and
  Specialist streak can be ticked and is given in a match (they needed the
  rank's unlock tokens: only each package's first three could be chosen).
  Also **fifteen custom classes** instead of five, and the **Marine and
  Winter camouflages**. As before nothing is written to the stats. Prestige
  Mode and its shop are left as earned. `MW2_TRACE_UNLOCKS=1` (diagnostics
  builds) logs what the title asks and would have answered.
- **The camo packs' credits list the pack the app carries** before the
  multiplayer has first copied it into the game folder.
- A camouflage's preview follows the focused row in the same frame.
- `pack.json` has no `permission` line; `camos/options.txt` holds the
  player's choices about packs.
- **The hosted camo packs are in the public repository's `camo-packs`
  release** (`yassinsolim/mw3-recomp`; `release` in `setup/camo-packs.json`):
  setup and the app's *Get the project's packs* fetch them from there, and
  the project's own pack links to that repository
  ([docs/android-releases.md](docs/android-releases.md#the-camo-packs-release)).

### Fixed
- **Far fewer stutters, and none of the long ones** (both games, most of all
  multiplayer on a Snapdragon with Turnip). On an AYN Thor a first Seatown
  match went from 550 late frames in four and a half minutes, the longest
  463 ms, to 91 and 68 ms; a second session from 436 and 1.3 s to 54 and
  81 ms. Modern Warfare 2's Afghan: 286 and 814 ms to 86 and 83 ms.
  - A network thread that never slept took a whole processor core in every
    multiplayer session, usually the one the renderer was held to.
  - Shaders new to a level are compiled on up to three threads and never on
    the renderer's; its surfaces appear over the first two or three seconds
    of a first visit instead of every frame waiting for one.
  - What is compiled is saved every ten seconds, when the game is paused and
    when its window goes, so a game swiped away or killed keeps it; a level
    played before is ready within a second of the start.
  - Turnip samples compressed textures itself (a quarter of the texture
    memory), and Modern Warfare 3's lighting volume is read in parts.
  - New switches: `MW2_COMPILE_THREADS`, `MW2_ONE_PIPELINE_CREATION`,
    `MW2_ADRENO_BC=sw` (docs/switches.md).

### Added
- **Bots are on the start screen** (Modern Warfare 3 multiplayer): a
  **Bots** entry under **Multiplayer** sets how many, how good and whether
  they all play against the players, and shows what is set. They were at the
  end of Settings' Graphics page, below Sound. Settings has a
  **Multiplayer** tab now (Bots, Unlocks, Matches, Match options), and the
  pause menu changes the number of bots in a match. Bots join the matches
  this device hosts: System Link, Create Game, or a private match.
- **Any PC camo pack, without clashes** (Modern Warfare 3 multiplayer). Every
  camouflage of every pack is an entry of its own below Gold, named with its
  pack (`SOLID - RED`, `INTERSTELLAR - SLOTH`): a PC mod's replacement of
  Gold or of one of the game's camouflages becomes a new camouflage, so the
  game's thirteen stay as they are and two packs made for the same slot are
  two entries. The list is no longer held to forty.
- **Adding a pack**: the app's Camo packs screen (Settings, Multiplayer) adds
  one from a `.zip`, `.iwd` or loose `.iwi` files and converts it on the
  phone, lists each pack with previews, author and link, and switches packs
  off; `setup -CamoPacks <folder>` (or `setup\camo-packs\`) converts zip, rar,
  7z, iwd and loose files in any layout. `tools/import_pack.py` works out
  what each image was made for by its name.
- **Packs by Sloth and jdhruv**, credited with their threads: Solid Colours
  and Bubble Gum are fetched by setup and the app; Interstellar, Exclusion
  Zone, Classic Camos and Diamond, which follow other Call of Duty games'
  camouflages or the game's own textures, are imported from the player's own
  download. Diamond's whole-weapon skins become one camouflage with a tile a
  weapon.
- **Animated camos**: a still camouflage can scroll, shimmer or cycle its
  hue (`"animation"` in pack.json), drawn by the port's renderer. *Animate
  Gold-type camos (Sloth's style)* gives every camouflage made for Gold the
  scrolling look of Sloth's Animated Camos Mod; *Animate* on a pack does it
  for that pack.

## [v0.1.1] - 2026-11-21

### Highlights
The game package built for v0.1.0 still fits: nothing to build again.

- **Faster on every Adreno.** Modern Warfare 3's Survival: 116 to 118
  frames a second on an AYN Thor at 120 Hz (it was 87), 59 to 60 on a
  Retroid Pocket Flip 2 (46). Modern Warfare 2: S.S.D.D.'s opening 100 to
  106 on the Thor, Team Player's flight 53 to 59.5 on the Flip 2.
- **The FPS cap follows the screen**: 120 on a 120 Hz panel, 60 on a 60 Hz
  one. A cap saved before is dropped once.
- **Adreno 6xx**: both games draw an 832x480 scene.
- **Modern Warfare 3 leaves the sun's shadows out above 60**; Sun shadows
  in Settings (Graphics) gives them back.
- **Shaders**: no freeze of seconds at a level's first visit while they
  compile, and the compiled ones are kept past 64 MB.
- **The start screen shows your game's own artwork**, from your disc.
- **Online**: the host of a match no longer freezes at its first frame,
  and Modern Warfare 2's Find Match lists its playlists.
- **Install & Play** starts the game on a slower phone too.
- **A clear message when the game code is missing**, and better crash logs
  to share.
- **No missing scenery** in Team Player.
- **Detail at distance** (Modern Warfare 2; Settings, Graphics): coarser
  models sooner.
- **Map vote** (Modern Warfare 3 multiplayer): the game modes the disc left
  unfinished are not offered.
- **Mali**: a G57 or newer meets every requirement on paper; a G52, G72 or
  G76 is refused.

### Changed
- **The FPS cap starts at the screen's own rate**: 120 on a 120 Hz panel (AYN Thor), 60 on a 60 Hz one. Modern Warfare 3 on an Adreno 6xx no longer starts at 30, since it now draws 56 to 58 under a cap of 60 there. A cap saved before this is dropped once, since the old defaults were saved as readily as a choice (a Thor was left at 60 and a Flip 2 at 30); one chosen from now on is kept.
- **Modern Warfare 3 holds those caps better.** On an Adreno 6xx it draws the 832x480 scene Modern Warfare 2 already had there (`MW2_SCENE` now works in Modern Warfare 3): Survival on the Flip 2 from 55.8 frames a second with 37% of them on time to 59.9 with 77%. Above 60 it leaves the sun's shadows out: Survival on the Thor from 106.0 with 37% on time to 118.2 with 87%, Black Tuesday from 114.9 to 118.4. **Sun shadows** in Settings (Graphics) gives them back, or takes them away anywhere ([docs/android.md](docs/android.md#adreno-7xx-snapdragon-8-gen-2-class)).
- **A first visit to a level no longer freezes for seconds** while its shaders compile: the renderer builds one overdue pipeline a frame, not hundreds in one. The longest frame of a first Survival match went from 7.0 s to 91 ms on the Flip 2 and from 5.8 s to 81 ms on the Thor; the first seven seconds run slowly instead.
- **A screen the system holds under the FPS limit** (the AYN Thor's display setting at 60 Hz) is drawn one frame a blank, not 125 a second to show 60, and the app says at the start of a run that the screen is set to 60 Hz ([docs/switches.md](docs/switches.md), `MW2_FPS_LIMIT`).
- **The launcher's corner credit is the same in both apps**: "Built on
  mw2-recompiled · mw2-android · XenonRecomp". Modern Warfare 3's named the
  runtime and Modern Warfare 2's one author; who wrote each is in the
  README's credits.
- **Modern Warfare 2's app has its own launcher emblem**
  (`android/app/src/mw2/res/drawable`): two stencil bars in a blue ring.
  Both apps drew the amber three-bar one and could only be told apart by
  name on one home screen.
- `MW2_TRACE_MATCH` also says where each player landed.
- **No draw is skipped for want of frame arena**
  ([docs/rendering.md](docs/rendering.md#a-frame-larger-than-its-slots-share)).
  Modern Warfare 2's Team Player skipped 34,000 draws in a flight of two
  minutes on the AYN Thor and 8,500 on the Retroid Pocket Flip 2
  (`draws skipped: frame arena full`): frames with the far buildings and the
  sky missing at the level's start, after a checkpoint loaded again and
  whenever a frame slot's kept vertex data had filled its share. A draw its
  slot's share has no room for is now made in the next slot, after a
  submission, and a slot keeps vertex data by blocks of guest memory that
  lie apart, uses their places again, copies written pages again one by one
  and lets the ranges it has not drawn from lately go first. The same flight,
  S.S.D.D. and Modern Warfare 3's Survival skip none on either device.
- **The arena as texels on every Adreno under Turnip**, not the 6xx alone
  (`MW2_VERTEX_TEXELS`, `MW2_PIXEL_TEXELS`,
  [docs/android.md](docs/android.md#adreno-7xx-snapdragon-8-gen-2-class)).
  On the AYN Thor's Adreno 740, both against neither: 7.4 ms of GPU a frame
  for 9.1 in S.S.D.D.'s opening, 10.4 for 13.2 at Team Player's heavy views,
  and Modern Warfare 3's Survival at 108 frames a second for 87 (8.5 ms for
  10.9), with the same picture.
- **A pixel shader on an Adreno 6xx reads its draw's record as texels**
  ([docs/shaders.md](docs/shaders.md#the-module-interface),
  `MW2_PIXEL_TEXELS=0|1`; the default there under Turnip, off elsewhere,
  where a module is the same bytes as before). A lit surface's pixel shader
  fetched 26 to 44 single dwords of the storage buffer a pixel, asked each
  texture its size and computed a reciprocal pair and an `exp2` for it. The
  record now holds one texel a texture with the slot's word, the fetch
  constant's LOD bias and exponent adjust and one over the image's size,
  and the alpha test's four words are one fetch. On the Retroid Pocket
  Flip 2, Modern Warfare 2's Team Player holds 59 to 60 frames a second at
  its heavy views for 48 to 51 (15.3 ms of GPU a frame for 18.5), and its
  flight is 59.5 with 87.9% of the frames on time for 56.6 and 69.3%, its
  first half 59 for 51; S.S.D.D., Terminal and Rust hold 59.9 to 60.0. The
  picture is the same. Modern Warfare 3 there: Survival with the limit at
  60 is 58.2 frames a second for 46.1 and Black Tuesday's opening 55.8 for
  46.3; at its limit of 30 it holds 30 with 6 to 7 ms less of GPU a frame.
- **Windows: the mouse is a mouse** ([docs/runtime.md](docs/runtime.md#the-mouse)).
  It turned the view by driving the right stick, through the title's
  response curve and turn acceleration: a thousand counts in a second
  turned 28 degrees where the PC game turns 110, and a slow hand hardly
  turned it at all. The counts are now an angle added to the view where the
  title works it out, in the disc's four executables: 0.022 degrees a count
  times `MW2_MOUSE_SENSITIVITY`, the title's Sensitivity option and a
  sight's zoom.
- **Windows: the mouse works the menus.** With a menu up the left button is
  A, the right one B and the wheel the d-pad. In Modern Warfare 3 the cursor
  is let go and points: what is under it has the focus and a click acts on
  it. In the world the wheel switches weapon.
- **Escape** opens the pause menu (Start) in the world and goes back (B) in
  a menu; it was the Back button. Tab and Backspace still are.
- **A vertex shader on an Adreno 6xx reads the frame arena as texels**
  ([docs/shaders.md](docs/shaders.md#the-module-interface),
  `MW2_VERTEX_TEXELS=0|1`; the default there under Turnip, off elsewhere,
  where a vertex shader's module is the same bytes as before). Turnip reads
  a storage buffer one dword a fetch on that chip, three instructions each,
  and a vertex's loads waited on each other four deep. A float constant is
  now one texel of a buffer view, the draw table's entry two texels that
  hold what the vertex loads next, and vertex data four dwords a texel.
  Modern Warfare 2's commonest vertex shader went from 207 instructions
  and 45 fetches a vertex to 99 and 11, the lit world's from 348 and 61 to
  204 and 16; what a vertex computes is the same and so is the picture. On
  the Retroid Pocket Flip 2, Team Player's flight is 56.4 frames a second
  with 69% of the frames on time for 53.0 and 55%, its heavy views 50 to
  53.5 for 44 to 46; S.S.D.D., Terminal and Rust hold 59.5 to 59.9. Modern
  Warfare 3 there holds its 30 either way with 1.5 to 2 ms less of GPU a
  frame (Survival 25.3 to 23.8 ms, Black Tuesday 25.1 to 23.1, Seatown with
  bots 20.0 to 18.3), and with the limit at 60 Survival is 46.4 frames a
  second for 42.3 and Black Tuesday 45.3 for 42.1; the picture is the same.
- **The Retroid Pocket Flip 2 at 60, measured again**
  ([docs/android.md](docs/android.md#modern-warfare-2-there-60-frames-a-second)):
  Turnip's autotune, `sysmem`, `nobin`, `nolrz` and `noearlypreamble`,
  TurnipZ 0.4.0, image compression by image class and a depth clear that
  keeps LRZ change nothing in Modern Warfare 2's Team Player; Turnip 24.1.0
  R18 and `gmem` are slower. No default changed. With vertex data in host
  byte order S.S.D.D. holds 59.8 frames a second for five minutes, Terminal
  59.5, Rust 59.4, and Team Player's flight 52.6: its opening is still 37
  to 50.
- **Mali, worked out without one** ([docs/android.md](docs/android.md#mali),
  [docs/TESTING-MALI.md](docs/TESTING-MALI.md)): `tools/check_device_report.py`
  walks the runtime's start-up checks against a phone's report from
  vulkan.gpuinfo.org, and `tools/malioc_shaders.py` compiles every translated
  shader with Arm's Mali Offline Compiler. A Mali-G57 or newer meets every
  requirement and its compiler takes every shader of both games; a Mali-G52,
  G72 or G76 has no descriptor indexing and is refused. A Mali is given a
  draw record a pixel (`MW2_PIXEL_RECORDS`) and its pixel constants as a
  uniform block; Turnip is not loaded where the chip is not an Adreno; the
  mirror-once address mode has its extension enabled; and the log's
  `device:` line names the chip, the driver and every fallback chosen.
- **Renderer, measured on the AYN Thor at 120 Hz with Modern Warfare 2**
  ([docs/ANDROID-PROGRESS.md](docs/ANDROID-PROGRESS.md), 2026-11-20): a
  segment of the frame that nothing was uploaded for goes on in the command
  buffer and rendering instance of the one before (`MW2_JOIN_SEGMENTS=0` is
  the old behaviour); a texture the title rewrites a few pages of is read
  again and staged in those pages only (`MW2_TEXTURE_PARTS=0`); an Adreno has
  a pixel shader's float constants as a uniform block (`MW2_PIXEL_UNIFORMS`);
  no fence status is asked for without a shadow of guest memory. S.S.D.D.
  flown for five minutes: 115.9 frames a second, 85% of them a display
  period apart; its opening 84.7 to 93.1.
- **Renderer: what a vertex loads** ([docs/shaders.md](docs/shaders.md)):
  a vertex program loads a word of its constant table once for each block
  of constants it reads instead of at every constant, its window transform
  as one vec4, one dword for a vertex fetch, and exchanges a dword's bytes
  in two steps. 66 loads from the arena a vertex became 27. On the AYN Thor
  Modern Warfare 2's S.S.D.D. opening went from 93.7 to 104.1 frames a
  second and Team Player's heaviest views from 65 to 71; the Retroid Pocket
  Flip 2 is not measured yet. `MW2_SHADER_STATS` counts the loads by kind.
- **Renderer: vertex data in host byte order**
  ([docs/rendering.md](docs/rendering.md#vertex-data-in-host-byte-order)):
  where there is no shadow of guest memory (Turnip) the renderer exchanges
  the bytes of vertex data as it copies it into the arena, as each fetch
  constant's endianness says, and the vertex shaders load a dword as it
  lies instead of exchanging it for every vertex. On the AYN Thor Modern
  Warfare 2's S.S.D.D. opening went from 103.3 to 105.9 frames a second,
  Team Player's heaviest views from 11.5 to 11.0 ms for the scene, and
  Modern Warfare 3's Survival from 87.3 to 91.7 frames a second; on the
  Retroid Pocket Flip 2 Team Player's views went from 17.0 to 15.8 ms and
  42.7 to 45.6 frames a second. The picture is the same. `MW2_HOST_ORDER=0`
  is the old behaviour; `translate-shader --host-order` builds that form of
  a shader. Vertex attributes in place of arena loads were measured with
  it and lost on both the Adreno 740 and the 650, so they are not here.
- **Adreno 6xx: Modern Warfare 2 starts at 60 frames a second**, without the
  sun's shadows and with an 832x480 scene under the 1280x720 frame
  (`Prefs.fpsLimit`, `MW2_SHADOWS`, `MW2_SCENE`). On a Retroid Pocket Flip 2
  S.S.D.D. ran at 43 frames a second with the cap at 60; it runs at 58 over
  five minutes, Terminal and Rust at 59, three frames in four and nine in ten
  on time ([docs/android.md](docs/android.md#adreno-6xx-snapdragon-865-class)).
  Modern Warfare 3 still starts at 30 there.
- **A pixel shader's float constants are a uniform block on a device without
  subgroup ballot in the fragment stage** (`shader::PixelConstants`,
  `bindings::kPixelConstants`, [docs/shaders.md](docs/shaders.md#the-module-interface)):
  there every pixel fetched each constant it read from the arena, some forty
  fetches a pixel, a quarter of the GPU's frame on an Adreno 650 (21.2 ms to
  15.4 on S.S.D.D.). Set 2 is bound again at a draw whose pixel constants
  differ from the last's, which ends the run of draws before it: one join in
  thirty. `MW2_PIXEL_UNIFORMS=0|1` says otherwise on any device.
- **A frame slot keeps the vertex data it copies where there is no shadow of
  guest memory** (Turnip: `renderer_arena.cpp`, `gpu::watch::TrackSteady`,
  [docs/rendering.md](docs/rendering.md#vertex-data-kept-without-the-shadow)):
  every draw copied its vertex windows there, half of the ring consumer's
  time on a Snapdragon 865, and Team Player's did not fit a slot's share of
  the arena, so its sky and far buildings were not drawn. `MW2_KEEP_VERTICES=0`
  copies as before. A phone of 7 GB and more has the 384 MB arena.
- **The driver's pipeline cache is written to its file when it has grown**,
  not after every five pipelines the warm-up found in it (`SaveCache`).
- **`MW2_SCENE=<w>x<h>`** (`runtime/render_size.cpp`): the 3D scene the title
  draws before it copies it into its frame, by itself, the frame and with it
  the HUD and the menus staying as they are. `MW2_RENDER` and it now reach
  the disc version of Modern Warfare 2 as well (`runtime/title.h`).

### Fixed
- **Setup on a phone without the game files yet** (`setup/setup.ps1`) says
  so about the camouflage packs of other authors, as it meant to. It said
  "could not copy the camouflage packs: adb.exe failed with exit code 1":
  the test for the game folder was a failed command when the folder was
  not there, which is every first install.
- **The Play card after Install & Play** says the game is installed and
  which version, not "Game Disc Detected ... Ready for one-click setup",
  which it kept from before the install.
- **A match no longer freezes on a write the runtime answers for ever**
  (`runtime/gpu/memory_watch.cpp`, [docs/rendering.md](docs/rendering.md#the-shadow-of-guest-memory)).
  A page of guest memory could be left marked as written while still
  read-only, when it was copied again between the two steps of making a range
  writable for the image pool's moves, or between the two steps of a write
  fault's answer. The next write to it faulted, was answered as handled, and
  faulted again: the title's render backend spun there and the picture
  stopped. Seen on the AYN Thor hosting a Find Game match of Modern Warfare 2
  with the Retroid Pocket Flip 2, at the match's first frame; the other
  player was dropped with "Server connection timed out".
- **Modern Warfare 2's Find Game has its playlists on a relay that has none
  for it** (`runtime/online/server.cpp`, [docs/relay.md](docs/relay.md)): the
  project's relay is started without a playlists file, and FIND MATCH listed
  nothing ("Maximum party size of 0"). A relay that says it has none now
  leaves each copy the list its release was built with, as Modern Warfare 3
  and Steam already had.
- **Install & Play starts the game on a slower phone**
  (`Prefs.gameDirectory`): the installer started the game before the game
  folder's setting was on disk, and the game's process, which reads the file,
  said "The game files are not installed" (Retroid Pocket Flip 2, first
  install).
- **Windows, the mouse**: `Alt+Tab` no longer opens the scoreboard (its Tab
  was taken as the pad's Back before the window lost the keyboard), and
  with the scoreboard up the mouse still turns the view and fires, the
  cursor staying hidden, as the controller does there. Found with real
  Windows input (`SendInput`) in Modern Warfare 3's multiplayer, window and
  fullscreen ([runtime.md](docs/runtime.md#the-mouse)).
- An imported Turnip asked to disassemble its shaders
  (`IR3_SHADER_DEBUG=disasm`) aborted the game at the first pipeline: the
  driver's file redirect had no `dev` folder for the `/dev/null` its
  disassembler opens.
- **A game package holds its own game's libraries only**
  ([docs/game-library.md](docs/game-library.md)): setup kept both games'
  libraries in one folder and packaged the folder, so a PC that had built
  both made a 98 MB Modern Warfare 2 package of what is 40 MB.
- **The driver's pipeline cache is bounded and no longer begun again**
  ([docs/rendering.md](docs/rendering.md#the-drivers-cache-in-several-files),
  `MW2_PIPELINE_CACHE_MB`): a cache file over 64 MB was not loaded, by this
  runtime's own limit and not the driver's, and every pipeline was compiled
  again (633 of them in 54 s of a 100 s run on an AYN Thor, one frame of
  2.9 s). On Android the cache is now several files under a budget of
  64 MB; the ones nothing is found in go, and the log and a report count
  the pipelines found and compiled. A second run of Modern Warfare 2's
  S.S.D.D. compiles 0 to 2 of 1,574, Modern Warfare 3's Survival 1 to 3 of
  513.
- **MW3 multiplayer: a vote does not offer the game modes the disc left
  unfinished** (`runtime/map_vote.cpp`): One Flag CTF, Arena, Global
  Thermonuclear War and the two that do not start were drawn with the
  others unless `MW2_MAP_VOTE_MODES` said which.
- **A run that is not started says why in the log**, not on the screen
  alone. The first report from a Mali phone was a `game.log` that ended
  after the surface's two lines: no crash, but the app showing "The game
  code is not on this device" after Install & Play, with nothing logged.
  The log now has `app: the run was not started: ...`, and Install & Play
  and the launcher's Multiplayer entry say the game code is missing instead
  of starting a run that cannot go.
- **A fault's report reaches the log before the process ends**
  (`runtime/crash.cpp`, `runtime/android/log.cpp`). On Android it is printed
  through a pipe another thread reads into `game.log`, and the process
  exited without waiting for that thread; `abort()` (a driver giving up, an
  uncaught exception) was not reported at all.

### Added
- **The start screen shows the game's own artwork** once the game files are
  installed (`DiscArt.kt`, `BackdropView.kt`): the backdrop the console's
  dashboard shows for the disc, `nxebg.jpg` in the disc's `nxeart` package,
  which the installer already copies. It is read from the player's own
  files on the phone and kept in the app's private folder: never in the
  APK, never in the repository. Without the game files the launcher keeps
  its haze, and the home-screen icon stays the project's emblem.
- `MW2_COUNT_PRIMITIVES=1`: at exit, the draws and triangles of a frame in
  play, by culling, pass and size of draw.
- `MW2_INPUT_SCRIPT` takes the mouse on Windows (`at<x>/<y>`, `click`,
  `turn<dx>/<dy>`), `MW2_TRACE_POINTER` lists what a menu offers the
  pointer, and `MW2_TRACE_MATCH` says how far down a player looks
  ([docs/switches.md](docs/switches.md)).
- `MW2_SHADER_IR=<dir>` (with `MW2_SHADER_STATS=1`): what the driver
  compiled each vertex shader to, a file each -- on Turnip the NIR and the
  ir3 assembly, binning variant apart.
- **Detail at distance** (Modern Warfare 2; Settings, Graphics;
  `MW2_LOD_BIAS`, [docs/rendering.md](docs/rendering.md#detail-at-distance)):
  models change to their coarser meshes at half or a quarter of the
  console's distances, and nothing disappears sooner. The console's by
  default. On the AYN Thor the opening of S.S.D.D. runs at 111 frames a
  second at half against 102.
- **A report from a phone says what it is and how the run ended**
  ([docs/android.md](docs/android.md#what-the-log-share-holds),
  [docs/TESTING-MALI.md](docs/TESTING-MALI.md)). The Log screen's Share
  opens with the app's version, the phone, its chip, memory, GPU and driver,
  and whether the game code package is there; then Android's own record of
  how the last runs ended (killed for memory, crashed, exited), with a
  native crash's signal and backtrace out of the system's tombstone.
  `game.log` has a `step:` line before each part of start-up, a fault's
  report names the last one and covers `abort()`, and
  `MW2_DEBUG_CRASH_AT=<step>` faults at one on purpose.

## [v0.1.0] - 2026-11-20

### Added
- **Modern Warfare 2 on Android: one app that updates itself**
  ([docs/MW2-ANDROID.md](docs/MW2-ANDROID.md), [README-MW2.md](README-MW2.md)):
  the campaign, Special Ops and the multiplayer are one app (`com.mw2.recomp`,
  the `mw2` flavour; `libmw2.so`, `libmw2mp.so`) built without the game's
  code, as Modern Warfare 3's is, and published from `yassinsolim/mw2-recomp`
  (`.github/workflows/android-release-mw2.yml`); the recompiled code is the
  package `com.mw2.recomp.game`, which `setup\setup.cmd -Game mw2` builds from
  the disc. The game's menu entries between the campaign and the multiplayer
  restart the run with the other library, and one copy of the game files
  serves both. Setup installs the published app, or builds it when there is
  no release yet, and copies the saves of the two apps of old. Title update 6
  still builds as an app for each title (the `campaign` and `multiplayer`
  flavours). `-DMW3_BOTH_TITLES` is now `-DMW2_BOTH_TITLES`, and
  `-Pmw3Suffix` `-PappSuffix`.
- **MW3 on Android: an app that updates itself** ([docs/game-library.md](docs/game-library.md),
  [docs/android-releases.md](docs/android-releases.md)): the app is built
  without the game's code and published from the public repository's
  releases; the recompiled code is a package of its own
  (`com.mw3.recomp.game`) that `setup\setup.cmd` builds from the disc and
  the app loads. The two are checked against each other when the game starts,
  and a game package built for another version is refused with what to do
  (`setup\setup.cmd -GameOnly`). The app looks for a newer release when it
  starts and from Check for updates, shows the notes and installs it over
  itself (the download used to finish and never install: its broadcast was
  not received).
- **Modern Warfare 2 on Android, again** ([docs/MW2-ANDROID.md](docs/MW2-ANDROID.md)):
  the campaign and multiplayer apps build from the disc's executables with
  `setup\setup.cmd -Game mw2`, carry the Turnip driver Modern Warfare 3's app
  carries and use it by default on Qualcomm phones (the phone's own driver
  left surfaces out for minutes while it compiled their pipelines), and each
  launcher finds the other app (it looked for a package name the apps never
  had). The disc's campaign has its player position (`runtime/title.h`), so
  recorded flights and `MW2_TRACE_VIEWPOS` work in it.
- **MW3 multiplayer: match options** (`runtime/match_options.cpp`; the app's
  "Match options"): Game Setup shows the Alternate Modes the disc hides (Gun
  Game, Infected, One in the Chamber, Juggernaut, Team Juggernaut, Drop Zone)
  and its two class menus; the host sets gravity, movement speed, jump
  height, unlimited sprint and fall damage for its matches (`MW2_MATCH_*`,
  `match ...` on the host's console), sent to every player; `MW2_CUT_MODE`
  starts three modes the disc left unfinished
  ([docs/MW3-MP-BRINGUP.md](docs/MW3-MP-BRINGUP.md#match-options)).
- **MW3 multiplayer: field of view** (`MW2_FOV`, the app's slider): lasts
  through every spawn, with the turn rate from the hip unchanged and a
  sight's following the wider view ([docs/gameplay.md](docs/gameplay.md#field-of-view)).
- **MW3 multiplayer: map vote and rotation** (`MW2_MAP_VOTE=1`,
  `MW2_MAP_ROTATION`, `MW2_MAP_VOTE_MODES`, `MW2_MAP_VOTE_SECONDS`,
  `runtime/map_vote.cpp`; the app's "Vote for the next map after my matches",
  off by default): a System Link or private match this copy hosts ends in a
  vote between three maps and game types, answered with the tactical, use or
  lethal button, and the winner loads with every player and bot still in the
  match instead of everyone being dropped to a menu
  ([docs/multiplayer.md](docs/multiplayer.md#the-next-map)).
- **MW3 multiplayer: camouflage packs** (`runtime/mw3_custom_camos.cpp`,
  `runtime/camo_packs.cpp`, `tools/import_pack.py`; `MW2_CUSTOM_CAMOS=0` turns
  it off): the camouflages of the packs in the game folder's `camos` are
  listed below Gold in Create a Class, each with its own name, preview and
  description, chosen per class and weapon and drawn on the weapon in a
  match. None of the game's camouflages is replaced and only Gold is written
  to the stats. The project's own pack of thirteen is drawn by
  `tools/camo_gen.py --pack` at set-up (new styles: nebula, neon grid, toxic,
  magma, glitch, aurora, frost) and never committed; a pack of somebody
  else's is fetched from its author's link by `setup/setup.ps1`
  (`setup/camo-packs.json`) or made from a PC mod by `tools/import_pack.py`,
  and credited in the game and under the app's Settings, Camo packs. One
  custom camouflage is drawn at a time on a device, and other players see
  Gold ([docs/textures.md](docs/textures.md#camouflage-packs)).
- **MW3: a mods folder** (`<game>/mods/<name>/`, turned on in `mods/mods.txt`;
  `runtime/mods.cpp`): a mod's `.gsc` scripts replace the fastfiles' own by
  path or add new ones, `scripts/` scripts run `main()` and `init()` as a
  level starts, and other files replace raw files. Scripts are compiled in
  the game by gsc-tool (xensik, GPL-3.0), since this build loads compiled
  scripts only. `MW2_SCRIPT_DUMP` writes the game's scripts as source,
  `MW2_TRACE_MODS` logs what the game asks for. The launcher's MODS installs
  and toggles a script mod. Host only; experimental
  ([docs/mods.md](docs/mods.md)).
- **MW3 on Android: one app for the whole game** (`com.mw3.recomp`): the
  campaign with Special Ops and the multiplayer are two native libraries in
  one APK (`libmw3.so`, `libmw3mp.so`; `-DMW3_BOTH_TITLES=ON`,
  `cmake/android.cmake`), with one copy of the game files. The launcher
  offers both; the game's own menu entries between the two restart the run
  with the other library (`HandOffActivity`). The separate multiplayer app is
  now only the two-players-on-one-device test copy (`-Instance 2`). Run on
  an AYN Thor: both launcher entries, and the hand-off in both directions
  ([docs/MW3-MP-BRINGUP.md](docs/MW3-MP-BRINGUP.md#one-app-two-libraries)).
- **GPUs without subgroup ballot in pixel shaders** (the Retroid Pocket
  Flip 2's Adreno 650 under Turnip) draw the game instead of running it with
  a black screen: there a pixel shader reads its own draw record and indexes
  its textures non-uniformly, the form before the waterfall. Devices with
  ballot keep the waterfall; the log names the form at start
  ([docs/shaders.md](docs/shaders.md)).
- **Adreno 6xx (Retroid Pocket Flip 2): a level no longer resets the
  device, and Modern Warfare 3 holds 30 frames a second there.** Turnip is
  started without image compression (`TU_DEBUG=noubwc`), which hard-reset
  the device as a level's world was first drawn; the FPS cap starts at 30
  and the sun's shadows off (`MW2_SHADOWS`), the two things that turn 25
  uneven frames a second into 30 even ones
  ([docs/android.md](docs/android.md#adreno-6xx-snapdragon-865-class)).
- **`MW2_FPS_LIMIT=30` is the console's pacing at half rate**: every frame
  on screen for two blanks of a 60 Hz display, instead of the title's
  limiter, whose 33 ms frames showed for one blank or three every second or
  so ([docs/switches.md](docs/switches.md)).
- **MW3 multiplayer: bots** (`MW2_BOTS=<n>`, `MW2_BOT_SKILL`, `MW2_BOT_TEAMS`,
  `runtime/bots.cpp`; the app's "Bots in my matches"): the host's server adds
  computer players through the test-client path the executable kept, they
  choose a team and a class through the stock menus, shoot at the enemies
  they see and walk towards the nearest one. Host only; a bot leaves when a
  player needs its slot. `bots <n>`, `bots +`, `bots -` on the host's console
  ([docs/switches.md](docs/switches.md)).
- **MW3 multiplayer: voice chat** (`MW2_VOICE=1`, `runtime/kernel/voice.cpp`;
  the app's "Voice chat", off by default): the headset the title's voice
  library asks XAM for, made of the microphone (SDL, or AAudio on Android)
  and the game's sound output. Push-to-talk by default (T, or the on-screen
  Talk button); the Android app asks for the microphone only when voice chat
  is turned on. Speech passes through the relay unencrypted. The earpiece is
  8 kHz, and a profile with no stored voice volume reads as 100, where it
  read as 0 and silenced every other player
  ([docs/multiplayer.md](docs/multiplayer.md#voice-chat)).
- **One-command Windows setup** (`setup/setup.cmd`, `setup/setup.ps1`): fetches
  pinned, hash-checked tools into `.toolchain/`, asks for the player's own disc
  image, checks its executables (`tools/check_mw3_xex.py`), recompiles them and
  builds the Android apps and/or the Windows game, then optionally installs
  them over adb; `-Check` reports prerequisites without changing anything.
  The README is rewritten for players (status, quick start, online play,
  credits, disclaimer); `THIRD_PARTY.md` lists every component's licence.
- **Skin tools** (`tools/iwi_match.py`, `tools/camo_gen.py`): match texture
  dumps to the user's own PC `.iwi` files and write the user's modded images
  under the dumps' keys; draw original procedural camos (carbon, voronoi,
  marble, digital, iridescent, plasma, animated variants)
  ([docs/textures.md](docs/textures.md#making-skins)).
- **MW3 multiplayer: unlock everything** (`MW2_UNLOCK_ALL=1`,
  `runtime/mw3_unlock_all.cpp`; the app's "Unlock all camos and items", on by
  default): the title's unlock checks answer yes, in the menus and where a
  match checks a spawning player's class, so a chosen camouflage is on the
  weapon in play; the stats are not changed
  ([docs/MW3-MP-BRINGUP.md](docs/MW3-MP-BRINGUP.md#everything-unlocked)).
- **Modern Warfare 3's multiplayer executable builds as a title of its own**
  (`MW2_TITLE=mw3mp`, `config/MW3MP.toml`, `runtime/title.h`, the `mw3mp`
  Android flavour, `com.mw3.recomp.mp`): recompiled, linked and packaged, not
  yet run, and without a network
  ([docs/MW3-MP-BRINGUP.md](docs/MW3-MP-BRINGUP.md)). The recompiler patch
  gained the nine VMX halfword instructions that executable uses.
- **MW3 multiplayer network hardening** (`runtime/title.h`, the fix files of
  [docs/security.md](docs/security.md#modern-warfare-3-multiplayer)): MW2's
  multiplayer fixes located in `iw5mp_ship.exe` and wired, three shown absent
  in IW5, and two IW5-only fixes (`runtime/partystate_fragment_index.cpp`, the
  snapshot glass state in `runtime/glass_piece_count.cpp`). Compiled, not yet
  run; the title's network stays off.
- **Texture replacement (skins)** (`runtime/gpu/texture_replace.cpp`,
  `runtime/png.cpp`, `runtime/gpu/vulkan/texture_cache.cpp`): a PNG or PNM
  named by a texture's content key, in `replace/` in the game folder or
  `MW2_TEXTURE_REPLACE=<dir>`, is uploaded in that texture's place.
  `MW2_DUMP_TEXTURES=<dir>` now works in every build and names its files by
  that key, as PNG ([docs/textures.md](docs/textures.md#texture-replacement-skins)).

### Fixed
- **Walls no longer stay undrawn on a first visit** (`runtime/gpu/vulkan/renderer_pipelines.cpp`,
  `PipelineWhenReady`): with pipelines compiled in the background
  (`MW2_ASYNC_PIPELINES`, the Android app's default) a draw was skipped for as
  long as its pipeline took to reach the front of the worker's queue, and the
  phones' drivers are given one creation at a time. On a Retroid Pocket Flip 2
  (Adreno 650) with empty caches a first Seatown match skipped 298,275 draws
  and left walls, ground and props out for up to 288 frames, ten seconds of
  seeing through them. A draw now waits 20 frames at most, and then the
  consumer builds its pipeline itself: the same match skips 37,790 draws, none
  for longer than 20 frames, at the cost of one long frame as a place is first
  seen (4.4 s at the first spawn there). With the caches a run leaves behind
  nothing is built at a draw and the match holds 30.0 frames a second.
- **The Windows build holds the mouse** (`runtime/gpu/vulkan/presenter.cpp`,
  `runtime/kernel/input.cpp`): the cursor used to walk out of the window as
  the player looked round, and stop turning the view at the screen's edge.
  The window now takes the mouse in SDL's relative mode while it has the
  keyboard; `Alt+Tab` or `F2` lets it go. Mouse look is a turn of so many
  degrees a count (`MW2_MOUSE_SENSITIVITY`) whatever the frame rate, and a
  slow hand is no longer lost in the stick's dead zone
  ([docs/runtime.md](docs/runtime.md#input)).

### Changed
- **Consecutive draws that change no state are one hardware draw**
  (`runtime/gpu/vulkan/renderer_draw.cpp`, `renderer_arena.cpp`,
  `shader_translator.cpp`): the GPU's cost on Adreno is per hardware draw, and
  an entry of a `vkCmdDrawMultiIndexedEXT` was one. A run of indexed draws is
  now one `vkCmdDrawIndexed` over 32-bit indices that name each draw's entry in
  a draw table, through which a vertex finds its draw's record
  ([docs/rendering.md](docs/rendering.md#the-recorder-thread)). The renderer
  now needs non-uniform indexing of sampled images as well as subgroup ballot
  in pixel shaders. `MW2_NO_MERGE=1` makes every draw a hardware draw of its
  own. Cached shaders of earlier builds are not reused.
- **A pixel shader runs once for each draw its subgroup holds**
  (`shader_translator.cpp`, [docs/shaders.md](docs/shaders.md#the-module-interface)):
  merged draws had made the record, and with it every constant's address and
  texture index, a value per pixel, which nearly doubled the pixel work of a
  frame on Adreno. The program is now the body of a loop that takes one
  record a pass, so they are one value for the subgroup again.

## [v0.0.2-alpha] - 2026-10-18

### Highlights
- **Release tags with a suffix are now read.** `v0.0.2-alpha` was a tag the
  launcher's update check could not parse at all, so it answered "its
  description is not one" and no player was ever offered it — as every
  `v0.1.0-alpha.N` release before this one went unoffered.
- The apk says which release it is, instead of "1.0".
- Faster software decoding of block-compressed textures on Mali and Adreno
  (BC2 10.1 → 4.7 ms per 2048x2048 decode).

### Added
- **`launcher/version.h`**: release tags compared as semantic versioning orders
  them — `0.0.2-alpha < 0.0.2-beta < 0.0.2 < 0.0.3-alpha`, with `alpha.10` after
  `alpha.9` and not before it, and a tag that is not a version refused rather
  than ordered somewhere. `update::Look` uses it (`launcher/update.cpp`).
- **`tests/version_test.cpp`** (`ctest` name `version`): the order above, the
  project's own published tags, and the shapes that are not versions.
- **`tools/bc_bench.cpp`**, built as `bc-bench`: how long one 2048x2048
  software BC decode takes per format. The figures quoted in
  `runtime/gpu/vulkan/bc_decoder.cpp` come from it.
- **`MW2_VERSION_NAME`** (and `MW2_VERSION_CODE`) in `android/app/build.gradle.kts`:
  the release the apk was built from, taken from the tag by `build-apk.yml`.

### Changed
- **BC decoder, row at a time** (`runtime/gpu/vulkan/bc_decoder.cpp`): BC2, BC3
  and BC5 walked all sixteen pixels of a block with a computed x, y and shift;
  they now take a row from a word already loaded, with the block's masked
  colours and lifted alphas made once. On a 2048x2048 decode (best of 12,
  `bc-bench`): BC2 10.1 → 4.7 ms, BC3 7.1 → 6.4 ms, BC5 6.7 → 6.4 ms, BC1
  unchanged at 3.8 ms. The output is byte for byte what it was —
  `tests/bc_decoder_test.cpp` compares it against a decoder written from the
  formats themselves.
- **`versionCode` 15 → 16**, so Android installs this over v0.0.2.
- **`.github/workflows/release.yml`**: a tag that is not a version now fails the
  run before anything is published — a release tag the launcher cannot read is
  a release nobody is offered — and a tag with a suffix after its version is
  drafted as a pre-release, which is what keeps GitHub's "latest release" (the
  one the launcher asks for) on a version everyone can install.
- **`docs/building.md`**: the list of harnesses and `ctest`'s checks, which said
  three targets where there were four and now are five.

### Fixed
- **A build with no release tag no longer compares itself against the newest
  release.** The empty version parsed as no numbers, which every version sorts
  above, so an unreleased build was offered an update it should not have been
  (`update.h` says such a build does not update; now it does not).

### Notes
- GitHub's "latest release" — the endpoint the launcher reads — is never a
  pre-release, so publishing `v0.0.2-alpha` as a pre-release reaches players
  through the releases page and the apk, not through the in-launcher updater.
  That is the intended behaviour for an alpha; a pre-release build being
  *offered* pre-releases would need the list endpoint instead.

---

## [v0.0.2] - 2026-10-13

### Highlights
- Comprehensive fixes for Qualcomm Snapdragon (Adreno) chips.
- Compatibility floor lowered to **Vulkan 1.0**.
- ARM64 CPU thread affinity for Prime (Cortex-X) cores.
- TBDR mobile tile rendering optimizations.
- Virtual Filesystem (VFS) mod directory overlay (`mods/`).
- Ingestion security hardening for disc extraction and archives.

### Added
- **ARM64 CPU Affinity**: Pinned main game loop to the Prime Core (Cortex-X), command recorder to Performance Cores, and background worker to Efficiency Cores via Bionic `sched_setaffinity` (`runtime/platform.cpp`).
- **Mod Directory Overlay**: Added support for offline Bot Warfare GSC mods and loose assets located in `MW2_MOD_DIR` or `<GameRoot>/mods/` (`runtime/kernel/files.cpp`).
- **Pillar Architecture Documentation**: Created technical specifications for CPU affinity, Vulkan mobile pipeline, memory budgeting, and bots/netcode in `docs/pillars/`.
- **In-Game FOV Control**: Merged upstream FOV slider support and camera adjustments.

### Fixed
- **Snapdragon / Adreno BC Texture Bug**:
  - Automatically routes BC1–BC5 textures through SIMD software decoding on Qualcomm GPUs (`vendorID == 0x5143`) to avoid hardware 1-bit alpha sampling defects.
  - Representation-safe texture uploads and restaging in `runtime/gpu/vulkan/texture_cache.cpp`: decompression failures are explicitly caught and reported, preventing black terrain, flashing vegetation, and black skybox artifacts.
- **Vulkan 1.0 Support**:
  - Manifest hardware requirement lowered to `0x400000` (`android/app/src/main/AndroidManifest.xml`).
  - Dynamic capability detection and fallback to classic Vulkan 1.0 render passes and negative viewport extensions.
- **TBDR Mobile RenderPass Optimization**:
  - Configured `VK_ATTACHMENT_STORE_OP_DONT_CARE` on stencil and depth targets in `runtime/gpu/vulkan/renderer_targets.cpp`, eliminating tile memory spilling.
- **Archive Extraction Hardening**:
  - Fixed order-of-operations bug in `tools/fetch_asset.py` where temporary file was deleted before reading header bytes.
  - Implemented zip-bomb bounds (50,000 entries and 15 GiB limit).
- **XDVDFS Disc Extraction Hardening**:
  - Added sector bounds validation against total image size (`tools/xdvdfs.py`).
  - Added directory cycle detection and recursion depth limits.
  - Enforced destination path containment using `os.path.realpath` to prevent path traversal.
  - Added truncated read validation.
- **CI & Release Determinism**:
  - Made manual APK builds artifact-only by default and enforced explicit release tag validation (`.github/workflows/build-apk.yml`).

---

## [v0.0.1] - 2026-10-10

### Added
- Initial release of the native Modern Warfare 2 recompilation port for Android ARM64 (`com.mw2.recomp.sp`).
- XenonRecomp static PowerPC recompiler generating 64-bit ARM machine code (`libmw2.so`).
- Vulkan renderer backend supporting mobile TBDR architectures.
- Low-latency AAudio native sound sink at 48 kHz stereo.
- Integrated Android launcher with on-screen touch controls, gamepad support, and XDVDFS ISO installer.
- Custom GPU driver installer (`libadrenotools`) in `DriverStore.kt`.
