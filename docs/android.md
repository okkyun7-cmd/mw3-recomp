# Android Port Documentation

This document describes the architecture, hardware compatibility, build pipeline, and runtime configuration for running **Modern Warfare 2 (2009)** natively on Android.

---

## 1. Architecture Overview

Rather than running through a traditional emulator (which introduces heavy instruction translation overhead), the Android port uses ahead-of-time compiled C++ generated directly from the Xbox 360 executable:

```
Xbox 360 default.xex  --->  XenonRecomp  --->  Recompiled C++ (ppc/)
                                                     |
                                            Android NDK (Clang 18)
                                                     |
                                                libmw2.so
                                                     |
               +-------------------------------------+------------------------------------+
               |                                                                          |
    Launcher Process (UI)                                                      Game Process (:game)
  - MainActivity.kt (Kotlin)                                                 - GameActivity.kt
  - Disc discovery & installation                                            - Native Vulkan ANativeWindow
  - Custom driver selection (Turnip)                                         - Dedicated game worker thread
  - Global preferences                                                       - Low-latency AAudio engine
                                                                             - Virtual touch gamepad overlay
```

### Dual-Process Isolation
The app is structured into two separate processes in the Android manifest:
1. **The Launcher Process** (`com.mw2.recomp.sp`): Renders the setup, preferences, driver installer, and log viewer. It stays alive independently of the game run.
2. **The Game Process** (`com.mw2.recomp.sp:game`): Hosts the recompiled guest runtime and Vulkan presentation context. Because guest Xbox 360 threads cannot be gracefully unwound mid-frame without risking driver faults, exiting the game terminates the `:game` process cleanly without crashing the launcher.

---

## 2. Hardware Compatibility & GPU Requirements

### System Requirements
- **Architecture**: 64-bit ARM (`arm64-v8a`). 32-bit devices are strictly unsupported due to the guest's 4 GiB virtual address space reservation.
- **Operating System**: Android 10 or later (API level 29+). Fully compatible with 16 KB memory page kernels on Android 14 and 15.
- **RAM**: tested on 8 GB (Retroid Pocket Flip 2) and 16 GB (AYN Thor). The game's process uses about 1.8 to 2.3 GB in play (measured on the Flip 2), so 6 GB should do; 4 GB has not been tried and is likely to be closed by Android in the background or mid-game.
- **Storage**: ~7-8 GB free internal storage for game assets.

### GPU & Vulkan Driver Requirements
The renderer requires **Vulkan 1.1** with descriptor indexing: one set holds every texture, updated after it is bound and indexed non-uniformly ([What the renderer asks of a device](#what-the-renderer-asks-of-a-device)). Dynamic rendering and extended dynamic state (Vulkan 1.3, or their extensions) are used where a driver has both; without them it draws through render passes.

#### Compatibility by SoC / GPU Architecture

| SoC Family | GPU Architecture | Compatibility Status | Notes |
| **Qualcomm Snapdragon (Flagship & Mid-Range)** | Adreno 6xx, 7xx (SD 865–8 Gen 3, **SD 778G / 778G+**, 782G, 7 Gen 1/2/3, 7+ Gen 2/3) | **Supported (100% Native)** | Vulkan 1.3 supported out of the box via stock drivers or sideloadable Mesa **Turnip** drivers (`Adreno 642L` on 778G+ has complete Turnip support). Solid 60 FPS at 720p/1080p. |
| **Qualcomm Snapdragon (Entry Mid-Range)** | Adreno 619, 710 (SD 695, SD 6 Gen 1, SD 4 Gen 2) | **Supported (30–60 FPS)** | Supports Turnip and stock Vulkan 1.1/1.3. Playable with 60%–75% resolution scale. |
| **Qualcomm Snapdragon (older mid-range)** | Adreno 610-619 (SD 662 / 665 / 680, 675, 710 / 712, 720G / 730 / 732G, 750G) | **Expected to run with Turnip; untested** | Their stock drivers of 2019-21 (512.502, 512.530) have no descriptor indexing and are refused; Turnip has it on every Adreno 6xx, and the app now gives these phones its bundled Turnip on Android 10 and 11 too ([Older Snapdragons](#older-snapdragons-adreno-610-619-android-10-and-11)). 20-30 FPS on an SD 7xx, by benchmark ratios to the Snapdragon 865 ([older-hardware.md](drafts/older-hardware.md#6-what-frame-rate-to-promise)). |
| **Google Tensor** | Mali-G78, Mali-G710, Mali-G715 (Pixel 6, 7, 8, 9) | **Expected to run; no phone tested** | Meets every requirement by its driver's report, every shader compiles with Arm's compiler ([Mali](#mali)). |
| **Samsung Exynos** | AMD RDNA2 / RDNA3 Xclipse (Exynos 2200, 2400) | **Supported (100%)** | Native Vulkan 1.3 driver support. |
| **MediaTek Dimensity, Samsung Exynos with Mali (Valhall and later)** | Mali-G57, G68, G77, G78, G610, G615, G710, G715, G720, Immortalis-G715 / G720 / G925 (Dimensity 700 to 9400, Helio G99, Exynos 1280 to 2100) | **Expected to run; no phone tested** | Driver r26 and later. Vulkan 1.1 drivers (r26 to r38) draw through render passes; BC textures are decoded by the runtime ([Mali](#mali)). |
| **MediaTek Helio, older Exynos and Kirin (Mali Bifrost and Midgard)** | Mali-G31, G51, G52, G71, G72, G76, T-series (Helio G80 to G95, Exynos 9611 / 9820, Kirin 980 / 990) | **Not supported** | No descriptor indexing: 256 sampled images a stage, where the renderer binds every texture of the cache in one set. The run ends at start-up and the log's `device:` line says why. |

### Mali

No phone with a Mali has run this build. The Mali testing in this repository's history (the `fix/mali-runtime-stability` and `diagnose-mali-texture-bugs` branches, a Mali-G68 MC4 and a Poco X6 Pro's Mali-G615, October 2026) was of the renderer before 29 October, when it bound a draw's textures per draw: what those testers found is still here (render passes for Vulkan 1.1 drivers, one pipeline creation at a time, the pipeline cache not reloaded from disk, BC textures decoded in software, branches translated as selections because Mali's compiler took minutes over a loop and a switch, three swapchain images), and nothing since has been seen on one. What follows was established on a PC.

**The Android Emulator cannot stand in for one.** Its guest has no GPU driver of its own: gfxstream serialises the guest's Vulkan calls and replays them on the host's driver ([Android Open Source Project, Cuttlefish GPU acceleration](https://source.android.com/docs/devices/cuttlefish/gpu): "OpenGL and Vulkan API calls are forwarded directly to the host"). The 111 reports the SDK's emulator images have filed at vulkan.gpuinfo.org name the host's chip and vendor, for example [`Goldfish GFXStream (NVIDIA GeForce RTX 3080 Laptop GPU)`, vendor NVIDIA](https://vulkan.gpuinfo.org/displayreport.php?id=52206), or llvmpipe and SwiftShader where there is none. On this PC it would be the RTX 5080's driver, limits and shader compiler under another name; and the app is `arm64-v8a` only, which an x86 system image does not load.

**Driver reports.** `tools/check_device_report.py` walks the checks the runtime makes at start-up against the report a real phone filed at [vulkan.gpuinfo.org](https://vulkan.gpuinfo.org) and says what the runtime would do with each: `python tools/check_device_report.py 53552=Mali-G57 53386=Mali-G78` (a number is a report's id there). Run on 31 Mali reports and four Adreno ones as controls (2026-11-20):

| GPU | Drivers checked | Verdict | The renderer's paths there |
|---|---|---|---|
| Mali-G57, G68 | r26, r32 (Vulkan 1.1) | runs | render passes, BC in software, no shadow of guest memory |
| Mali-G57, G68 | r38 (1.3) | runs | dynamic rendering, BC in software, no shadow |
| Mali-G57, G68 | r49, r54 (1.3) | runs | dynamic rendering, BC in software, shadow |
| Mali-G77, G78 | r32, r38 (1.1) | runs | render passes, BC in software, no shadow |
| Mali-G78 | r38 (1.3), r54 (1.4) | runs | dynamic rendering, BC in software; shadow from r44 |
| Mali-G77 | r32 (1.1), r49 (1.3), r56 (1.4) and Mesa 26.3's PanVK (1.3), all Retroid Pocket 4 Pro | runs | r32, the phone's own driver: render passes, BC in software, no shadow. r49: dynamic rendering, shadow. r56 and PanVK: dynamic rendering, BC sampled by the driver, shadow |
| Mali-G610, G710 | r32, r38 (1.1) | runs | render passes, BC in software, no shadow |
| Mali-G610, G710, G715 | r38 (1.3), r54 (1.3, 1.4) | runs | dynamic rendering, BC in software; shadow from r44 |
| Mali-G615, G720, Immortalis-G715, G720, G925 | r38, r44, r49 (1.3) | runs | dynamic rendering, BC in software; shadow from r44 |
| Mali-G52, G76 | r26, r32, r49 | **refused** | no descriptor indexing (256 sampled images a stage) |
| Adreno 650, stock and Turnip | 512.819, Mesa 26.0 | runs | a draw record a pixel (no fragment subgroup ballot), no shadow: as the Retroid Pocket Flip 2 does |
| Adreno 740, stock and Turnip | 512.819, Mesa 25.3 | runs | a draw record a subgroup, no shadow: as the AYN Thor does |

On every Mali that runs: D24S8 depth, 16:1 anisotropy, robust buffer access, 2x and 4x multisampling with a first-sample depth resolve, 32-bit indices, 128 interpolator components, half a million or more update-after-bind images and samplers, storage buffers of 256 MB (to r38) or 2 GB. Never there: multi-draw and present wait, and before r54 graphics pipeline libraries and non-seamless cube maps. Two warnings on most: the 16_16 and 16_16_16_16 unorm texture formats are sampled but not filtered linearly (a match of MW3's multiplayer uploads neither), and 32-bit float render targets do not blend (neither game draws into one).

**The Retroid Pocket 4 Pro** (Dimensity 1100: Mali-G77 MC9, four Cortex-A78 at 2.6 GHz and four A55 at 2.0 GHz, 8 GB) runs its own driver at r32p1, Vulkan 1.1.177 ([report 27598](https://vulkan.gpuinfo.org/displayreport.php?id=27598)), and that is the "Vulkan 1.1" the launcher shows. Its r49p1, r56p0 and PanVK reports ([49869](https://vulkan.gpuinfo.org/displayreport.php?id=49869), [53281](https://vulkan.gpuinfo.org/displayreport.php?id=53281), [53511](https://vulkan.gpuinfo.org/displayreport.php?id=53511)) are drivers other apps load for themselves, which this one does not: on a Mali the app opens the system's driver whatever Settings > Graphics driver says. On r32 the memory types are device-local and host-visible, coherent (type 0) or cached and not coherent (type 1): the read-backs ask for cached and coherent, find neither, and take type 0. Until 27 November the CPU's clusters were told apart by clock, under three quarters of the fastest being a little core, and the A55s' 2.0 GHz is 77% of 2.6: the title's threads, the command recorder and the texture readers were all held to the four A55s, the A78s left to the ring consumer. The clusters are now told apart by the kernel's `cpu_capacity` where every core has one (`platform.cpp`), as `perf.cpp` already did, and the log's `cpu:` line says which cores went where. A first report from one (v0.1.12, campaign) was a black screen whose overlay never counted a frame: its log is what says why.

**A Mali-G57, G77 or G610 at driver r32p1 draws the self-test's textures black, and the game black (cases C0127, C0130, C0132, C0136, C0095, C0104, mw3 #38 #42, aw #2 #24, bo3 #2): Arm's drivers r32p0 to r34p0 sample zero out of an array of 65,536 images.** Players' logs from Helio G99/G200 and Dimensity 700 (Mali-G57 MC2), Dimensity 1200 (G77 MC9) and Dimensity 8100 (G610 MC6) phones, all `v1.r32p1-01eac0`, say the same of `selftest.cpp`: the flat, blended, depth-tested and compute draws are right, and the two draws that take their texture out of the 65,536-image set sample zero ("the green texture came out #000000, not #00FF00"; "the alpha test's kept half came out #1A334C", the clear colour). Reproduced on the K56 (Mali-G57, kernel driver r41p0, UK 11.38) with userspace drivers from firmware dumps, loaded instead of its own (2 December 2026): MediaTek's r32p1-01eac0 for the Dimensity 700 (the K56 had to be shown as that chip's G57, product 0x9093 for 0x9091, and its 72-byte atoms handed to the kernel as Arm's 64; a test harness only, never the app), and Unisoc's r32p0-01eac0 and r34p0-01eac0, which load as they are. All three fail exactly as the players' phones, through the app's own self-test as well (r34p0 as an imported driver): written before or after the bind, bound again, indexed uniformly or by a constant, 64x64 textures, at index 5 or 65,535, with or without update-after-bind and partially bound, as combined image samplers. Only the size of the array matters: 65,535 or 65,536 images read as zero, 49,152, 40,001, 32,769, 32,768 and fewer draw; the 4,096 samplers do not matter. Unisoc's r40p0 and the K56's own r41p0 draw them all. The self-test draws the frame with a set of 32,768 images too (the `smaller-set` way, `bindings::kSmallerImageCount`); where only that way is right the test passes, the launcher gives the run `MW2_DRIVER_FORM=smaller-set` and the renderer makes its texture set that long (`vk::pipeline::ImageCount`). Every other driver keeps the 65,536. The firmware drivers were kept on the PC and never committed. PanVK on the G57 MC2 passes the self-test but draws a grey picture with black dots or a black screen (C0130, C0132); on the G610 it does not make a device (27) or draws the test black (26.3). A driver that still fails is not started on without saying so (`DriverGate.kt`: "This phone's graphics driver can't run the game yet", with Share log and Try anyway, which is remembered for that failure), and the first start waits for the driver's first test.

**The smaller texture set in a game, on the K56 (2 December 2026).** Unisoc's firmware drivers load through the app's custom-driver path (`libadrenotools`; a build without it cannot load a driver that needs `libutils.so`), and the app's own `.k56f` debug builds were run on them. r34p0 and r32p0: the self-test says `passed drawn the smaller-set way`, `driverForms` holds `smaller-set`, game.log says `vulkan: a texture set of 32768 images, not 65536` and Black Tuesday (MW3) and `df_baghdad` with its opening ride and the forearm (AW) are drawn; with the stored form removed from the preferences the same driver draws black. r41p0: no variant runs, no form is stored, 65,536 images, the game as before. A run on a driver of which nothing is known waits for its test before it starts, also when "Start the game when the app opens" starts it (`MainActivity.gateOnDriver`, `driverPassDone`); before that the first run on an untested driver started with no form and was black, the second was right. How much of the set a level uses is in game.log: `textures: N image slots in use of M (the highest id so far)` at each 1,024 (each 4,096 from 8,192), `textures: N image slots at most in use of M ..., K textures refused because the set was full` in the report, and `textures: the bindless set is full ...` once if one is refused. Peaks, in 2 to 4 minute runs on the K56: Modern Warfare 3 Black Tuesday 1,583 and 1,684, Survival on Dome 886, Advanced Warfare `df_baghdad` 1,833 and Riot 1,242, `df_baghdad` on r34p0 1,760, Black Tuesday on r34p0 1,189 (150 s): under 6% of 32,768.

**Shaders.** `tools/malioc_shaders.py` translates each program as the runtime would and compiles it with Arm's Mali Offline Compiler (Arm Performance Studio 2026.6, malioc 2026.5.0: the Mali driver's own compiler, r51p0 for the Mali-G57 to G78 and r56p1 from the G610 on). The programs: the 13,919 pixel shaders of MW2's fastfiles (`zone-shaders --dump`), the 309 vertex and 799 pixel shaders five MW2 levels draw with and the 228 and 376 a match of MW3's multiplayer does (`MW2_DUMP_SHADERS`, PC build), each pixel shader in the three forms a device can be given. For the Mali-G57, G68, G77, G78, G610, G710, G715 and the Immortalis-G720 and G925 **malioc refused none of them** (the fastfiles' on the G57, G78, G715 and G925). A Mali-G76 or G52 compiles the vertex shaders and the record-a-subgroup form and refuses the record-a-pixel form (`Unsupported capability (5307)`, non-uniform indexing), which is the report check's verdict from the other side. What it costs there (MW2's five levels; the Mali-G57's numbers are the G77's, and the G68's and G78's but for a few more spills):

| Pixel shader | Mali-G57: median / 95th / most load-store cycles | spills | Mali-G715 | spills | Immortalis-G925 | spills |
|---|---|---|---|---|---|---|
| a record a subgroup, constants in the arena | 40 / 74 / 113 | 516 of 799 | 38 / 63 / 92 | 449 | 38 / 63 / 93 | 391 |
| a record a subgroup, constants uniform | 26 / 48 / 78 | 335 | 26 / 42 / 58 | 213 | 26 / 41 / 58 | 164 |
| a record a pixel, constants uniform (a Mali's) | 27 / 47 / 69 | 211 | 26 / 42 / 58 | 198 | 26 / 41 / 58 | 133 |

Every shader is bound by its loads and stores, not arithmetic or texturing. Nine pixel shaders in ten use more than 32 work registers, which halves the shader core's thread occupancy on these GPUs, and a quarter still spill to the stack. No shader was refused, so the translator's output was not changed; what that register pressure costs in frames is for a phone to say. A vertex shader is 19 to 21 cycles and spills nothing up to the Mali-G715; on the Immortalis-G720 and G925 the same module is 46 and three in four are at half occupancy. Not compiled: the two small modules the runtime builds by hand (the backdrop's fragment shader and the display table's compute shader). malioc compiles and counts; it draws nothing, so it says nothing about the picture.

**What a Mali is given that another device is not** (`pipeline.cpp`, each named in the log's `device:` line):

- **A draw record a pixel.** A Mali offers the subgroup ballot to fragment shaders, in subgroups of 16, and the pixel shader that takes one record a subgroup has never run on one. The form that reads each pixel's own record has no subgroup operations, is the one the Adreno 650 draws whole levels with, and costs no more by malioc. `MW2_PIXEL_RECORDS=subgroup` is the other form, for a tester to compare.
- **Pixel constants in a uniform block** (`MW2_PIXEL_UNIFORMS`), as on an Adreno: by malioc a third fewer load and store cycles in the median pixel shader.
- **The pipeline cache is kept between runs from driver r38 on**, and not under older drivers unless the player asks (Settings, `MW2_PERSIST_PIPELINE_CACHE=1`; `=0` refuses it under any). It was off on every Mali from October 2026 on the word of "known driver deadlocks", but the change that turned it off (6089570, a hang at 97% of the boot compile on a Mali-G68 MC4, no driver version or log kept) also took away the lock every creation waited on, so which of the two hung was never shown; the cache within a run came back the same day and works on Malis, and no log has since shown a reloaded cache failing on one. Arm's own advice is to save and reload it, and a Mali's `pipelineCacheUUID` changes with every driver release (vulkan.gpuinfo.org). Before the driver sees a blob its header has to name this device, driver version and UUID, and so does the driver's own `VkPipelineCacheHeaderVersionOne` at the start of it (`pipeline_cache_rules.h`, tests/pipeline_cache_test.cpp). Pipelines are still created one at a time on a Mali under every driver: with the lock gone, the same Mali-G68 MC4 hung in its compiler with two under way (11bcf04), and a Mali-G52/G57 under r49p1 has been seen to crash the same way elsewhere.
- **Compile all shaders at boot** shows a card over the black screen with the count, and says whether the wait comes back at the next start (`BootCompile.kt`). On a Galaxy A35 (Mali-G68, r38p1) it is 1,064 pipelines at 60 to 500 ms each: three to five minutes the first time.
- **Turnip is not loaded.** The bundled Turnip is only ever made the default on a Qualcomm chip (`DriverStore.installBundledDefault`), and a Turnip chosen by hand or restored from another phone's settings is refused where the chip is not an Adreno (`driver.cpp`): the log says so and the system's Vulkan is used.
- **The depth and stencil tests set again after every pipeline bind** (`MW2_STATE_AFTER_BIND`), with the stencil reference and masks, culling and the depth bias: Arm's drivers r38p0 to r44p0 do not keep that dynamic state across a bind (Arm's erratum 3809538), the K56's (Mali-G57 MC1, r41p0) among them. Without it Black Ops III's map was not drawn there, Advanced Warfare's left forearm was missing, and Modern Warfare 2's chain-link fences, grass and tree tops were grey wires over black cells, as on a Galaxy A35 (Mali-G68, r38p1; mw2-recomp #2, version 0.1.19, built before the rule) ([rendering.md](rendering.md#a-draw)). The self-test's line in the log says what the driver in use does: `the depth tests after a pipeline bind (a cutout's discard): left as they were: lost (...); set again: kept (...)`.
- **And sent again before every hardware draw that sends none of its own** (`MW2_STATE_AT_DRAWS`). The K56's driver also writes a cutout's depth where its program discards in a draw made straight after another with nothing sent between the two, and a run of the title's draws merged into one hardware draw becomes that where the index stream's chunk ends inside it, at another draw each frame; a draw that binds set 2 alone for its float constants is such a draw as well. Call of Duty 4's grass was black triangles with the blades drawn in them, and its palm crowns had black specks, for a frame or a few ([rendering.md](rendering.md#a-draw) has the replays and the runs with and without the rule). The self-test's line goes on with what the driver in use does: `a second draw straight after it: lost (...); a second after the sets bound again: lost (...); a second after the culling set again: kept (...); a second after the tests set again: kept (...)` ([rendering.md](rendering.md#a-draw)).

**Not verified, and only a phone can:** that anything is drawn at all, and correctly: the driver's handling of the 65,536-image update-after-bind set, non-uniform indexing in both stages, the draw tables' 32-bit indices and base vertices, render passes with these on r26 to r38; frame rate and heat; the shadow of guest memory, which no Android device has had (an Adreno's storage buffers reach 128 MB); the driver's BC sampling where r54 and later offer it; whether the pipeline cache reloads on current drivers. [TESTING-MALI.md](TESTING-MALI.md) is what to ask a tester for.

**What the first logs from Mali phones said (28 and 29 November 2026; nobody here has these phones, so each is a reading of a log).**

| Phone | Game, driver | What the log shows | Reading |
|---|---|---|---|
| Dimensity 8100, Mali-G610 MC6 ([aw-recomp #2](https://github.com/yassinsolim/aw-recomp/issues/2)) | Advanced Warfare 0.1.7, r32p1 (Vulkan 1.1.177); the player says Modern Warfare 2 and 3 did the same | Black screen, then "not responding". The log ends in `LLVM ERROR: Cannot select ... In function: __start__position_shader` while building the pipeline of vertex program `798D0AC0CE591FE9`, and the process starts again | **Ours to work around.** That program sets r0.x to the largest float (`PRED_SET_CLRs`) and exports the square root of its negative to the position: a NaN the game makes on purpose to throw the vertex away, which the driver folds to a constant `(nan, nan, nan, nan)` that its compiler cannot select. On a Mali (vendor 0x13B5) the vertex shaders now turn a position with a NaN in it into one far outside the clip volume before the window transform, tested on the bits so that no fast-math rule removes the test (`vk::pipeline::FinitePosition`, `MW2_FINITE_POSITION=0\|1` either way; `shader_translator.cpp`, `vertex-position` test). Every other GPU gets the modules it had, word for word. A fix for the Mali-G610 black screen, untested on a Mali phone |
| Exynos 1380, Mali-G68 MC5, Galaxy A35 ([mw2-recomp #2](https://github.com/yassinsolim/mw2-recomp/issues/2)) | Modern Warfare 2 0.1.9 to 0.1.14, r38p1 (Vulkan 1.3.219) | Draws the game; 28.5 frames a second at 139 s on 0.1.13 and 21.6 on 0.1.14 with the scene at 70%, the graphics chip 35 to 43 ms a frame and the frames waiting for it 100% of the time. The app's own test frame fails on the phone's driver (white blended over red came out `#000000`), and passes on PanVK 26.3.1 and 27.0.0 | The speed is **the device**: 30 FPS is the ceiling at this size. The failed test frame is a **driver bug, or a case the test finds and the games do not** (the screenshots show a mostly right picture with dark patches); the log named only the first wrong pixel, and now names all. PanVK 27.0.0 r10 (JimVulkan) passed the frame and is in the catalog, not chosen by the app; nobody has played on it |
| Helio G99, Mali-G57 MC2, Galaxy A07 ([mw3-recomp #5](https://github.com/yassinsolim/mw3-recomp/issues/5)) | Modern Warfare 3 0.1.8, r54p1 (Vulkan 1.3), 5.6 GB with 0.7 to 2.3 GB free | The game runs and builds about 1,500 pipelines on demand; 4,413 sound underruns; the player tried four community drivers; one run was killed for memory (3.2 GB resident) | **The device.** The G68 MC5 above needs 35 to 43 ms a frame at 70% with five shader cores; a G57 MC2 has two, so under 10 FPS is what its size predicts (an estimate from the core count, not a measurement), before the memory a 5.6 GB phone leaves the game |

#### What the renderer asks of a device

In the order the runtime checks them; `tools/check_device_report.py` is the same list, executable.

| | Required: the run ends without it | Preferred: the fallback |
|---|---|---|
| Version | Vulkan 1.1 (SPIR-V 1.3 modules) | 1.3's dynamic rendering and extended dynamic state, or their extensions: else render passes, framebuffers and static pipeline state |
| Features | descriptor indexing (sampled images update after bind, partially bound, update unused while pending), `shaderSampledImageArrayDynamicIndexing` and `...NonUniformIndexing`, `shaderDrawParameters` | `robustBufferAccess` (a warning), `textureCompressionBC` (decoded at upload by `bc_decoder.cpp` into RGBA8, RG8, R8; always on an Adreno), `occlusionQueryPrecise`, `samplerAnisotropy`, subgroup ballot in the fragment stage (else a record a pixel), `pipelineCreationCacheControl` (else the cache is one file), graphics pipeline libraries (else whole pipelines), multi-draw, non-seamless cube maps, mirror clamp to edge, present id and wait |
| Limits | 65,536 update-after-bind sampled images and 4,096 samplers a stage and a set, 68 vertex output and fragment input components, three descriptor sets, two storage buffers a stage, one dynamic uniform buffer of 4 KB, `maxStorageBufferRange` x 3 of at least 32 MB | `maxStorageBufferRange` of 1 GB for the shadow of guest memory (else vertex data is copied into the arena), 32-bit index values (else 256 draw table entries) |
| Formats | D24S8 or D32S8 as a depth attachment; RGBA8 and A2B10G10R10 drawn into, blended and sampled; RGBA8 as a storage image and blitted; each texture format of [textures.md](textures.md) sampled | 2x or 4x samples with a first-sample depth resolve (else 1x; off on Android unless asked) |
| Not used | push constants in the pipeline layout (the backdrop's own layout has 64 bytes), timeline semaphores, 64-bit integers or atomics in shaders, tessellation, geometry shaders | |


#### The first screen's check (`GraphicsPreflight.kt`)

A phone whose own driver lacks a required feature used to find out after the
player had copied an 8.7 GB disc image and built the game code (seven or more
players with a Mali-G52 or G76: C0226, C0208, C0213, C0215, aw#25, bo3#5,
mw3#44; the log said `refused: it lacks descriptor indexing`). The launcher
now runs the driver self-test on the phone's own driver when the app first
opens, before the guided setup's disc step (or an older app's install screen)
can be entered, and shows **one screen** when no driver can run the game:

> **This phone can't run the game.** No setting and no other graphics driver can
> add what the game's renderer needs here. The games need a Snapdragon 865 or
> better, or a Mali-G57 or newer. Graphics chip: Mali-G52 MC2. Driver: Mali-G52
> MC2 v1.r26p0, Vulkan 1.1.131. Missing: descriptor indexing. If you think this is
> wrong, tap Continue anyway.

with **Continue anyway** (nothing is hard-blocked on a wrong verdict; it is
remembered for this app, catalogue and system build), **Share log** and **Close**.
The text and the three buttons scroll together in one body (`ScrollDialog`): the
system dialog's own button bar does not scroll, and at the largest font in
landscape it cut two of three buttons off (K56, font scale 2.0). The build-tools
help uses the same.
The rule (`GraphicsPreflight.decide`):

- no driver of the app's own choosing applies to the chip: `DriverCatalog.ranked` with `auto` entries only has nothing but the phone's own (every Adreno 6xx and 7xx has Turnip, from Android 10; no Mali entry is `auto`, so none has one); and
- the test of the phone's own driver gave a verdict, and it is a failure whose reason is `this graphics chip or its driver lacks <feature>, which the renderer needs` (`vk::pipeline::CreateDevice`'s list in the table above: Vulkan 1.1, descriptor indexing, dynamically indexed textures, shader draw parameters, non-uniformly indexed textures, room for every texture in one set, seventeen interpolators).

Not for a feature in the preferred column (the renderer falls back), not for a
frame that came out wrong (the driver choice and the gate deal with that), and
not where the test says nothing of the driver: its process killed, timed out or
never started. Those endings never read "lacks": the native test writes that
line only after the driver has answered (`DriverSelfTest.parse` turns every end
without a result line into "crashed", "hung" or "ended", and on
`selftest-no-verdict` into a result with `verdict` false), and a test with no
verdict is asked again at the next start, `GraphicsPreflight.MAX_TRIES` times.
The verdict is in the launcher's log: `driver self-test of the phone's own
driver [system]: ...` (the same line the driver choice writes) and `first-screen
check: UNSUPPORTED: ...`, `... continues anyway`, or `... has every feature`.

To see the screen on a phone that has everything: a debug build reads
`options.txt` in the app's external files folder in the self-test's process too
(`DebugOptions`), so `MW2_TEST_REFUSE_DEVICE=1` there refuses the device as one
without descriptor indexing is, and the screen says `descriptor indexing
(MW2_TEST_REFUSE_DEVICE)`. Remove the file afterwards: the game reads it too.

---

## 3. SoC Tuning & Performance Optimization

Modern mobile SoCs use heterogeneous CPU clusters (e.g., 1 Prime + 3 Gold + 4 Silver, or 2+2+4 on Tensor). Left to the default OS scheduler, critical guest threads can be scheduled onto low-frequency efficiency cores.

### Core Affinity (`runtime/platform.cpp`, `runtime/android/perf.cpp`)
- At startup, the runtime queries `/sys/devices/system/cpu/cpu*/cpufreq/cpuinfo_max_freq` to identify the fastest CPU cores.
- The ring consumer, which parses every draw of a frame and is the one stage the title's render thread waits on, is pinned to the prime core and has it to itself. The title's main thread, the guest threads, the command recorder and the texture readers are pinned to the performance cores; a thread takes the cores of the thread that started it, so the presenter, the guest's blank and the audio worker are there too. (With the main thread on the prime core they all were, and the consumer got two thirds of it: 61.7 against 74.4 FPS in Survival on the AYN Thor at 120 Hz.)
- Efficiency cores (Cortex-A55 / A510) are reserved for background OS services and audio downmix processing.

### What a device is given, and what it is measured for

The project owns two devices, an AYN Thor (Adreno 740, 120 Hz) and a Retroid Pocket Flip 2 (Adreno 650, 60 Hz), and until 26 November 2026 what a run started with was what those two were measured to want, chosen by the chip's name. Players of other chips then reported Advanced Warfare at 20 to 30 frames a second with choppy sound on a Snapdragon 8s Gen 3 (Adreno 735) whose Call of Duty 4 ran at 120, 50 on a Snapdragon 8 Gen 1 (Adreno 730), and a black screen on a device nobody named. None of those devices is here; what follows was built and measured on the two that are, with a load put on them to stand in for a weaker one.

**What each device was given before**, and where it came from:

| | Adreno 650 (the Flip 2) | Adreno 710, 730, 735, 750 | Adreno 740 (the Thor) | not an Adreno, or nothing said |
|---|---|---|---|---|
| FPS limit (`Prefs.displayLimit`) | the screen's fastest of 30, 45, 60, 120 | the same: 120 on most of their screens | 120 | the same |
| Driver (`DriverStore`) | the bundled Turnip on any Qualcomm chip, Android 12 on | the same, whether or not that Turnip knows the chip | the bundled Turnip | the system's |
| Sun shadows, unset | off: an Adreno 6xx | off above a limit of 60, **on** at 60 and under | off at 120 | as the 7xx |
| The scene | 832x480 in Modern Warfare 2 and 3 and Advanced Warfare | the console's 1024x600 | 1024x600 | 1024x600 |
| The scene drawn smaller while the chip is late | yes | **no** | no | no |
| Turnip's image compression | off (it resets the device) | on | on | |
| Texture cache, upload arena, vertex shadow, shaders compiled at the start | by the device's memory and cores (`perf.cpp`): a sixth of memory up to 1 GB (1.5 GB from 12 GB), 192 to 384 MB, the shadow above 6 GB, 15 to 40 pipelines | the same | the same | the same |
| Resolution 70%, no multisampling | every device | | | |

So an Adreno 730 or 735 on a 120 Hz screen was held to 120 with the console's scene at its whole size whatever it drew, and at 30 frames a second showed them at uneven steps of the game's time; on a 60 Hz screen it had the sun's shadows as well, which the 740 has the room for. Nothing was ever given back.

**What a device is given now** (`runtime/adaptive.h`, `MW2_ADAPTIVE`, on under Android) is decided by two-second windows of play -- world frames one after another; a menu, a loading screen or a movie says nothing -- from the frames a second, the graphics chip's time a frame by its own clock reckoned at its fastest clock (`gpu_time.h`), and the renderer's thread's time without its waits (`report.h`). What is given up, in order:

1. **The sun's shadows**, where the player left them to the app. Off at the start of a run; on once thirty seconds held 97% of their rate (thirty, since a level's opening view is its lightest: with ten the Thor at 120 was given them in Seoul and S.S.D.D. for the seconds until the first heavy view took them away) with the scene whole, the chip under 55% of a frame's time and the renderer's thread under 60% (the shadows cost a fifth to a third of both); off again when four seconds come under 90% of the rate with them, or the moment the scene would otherwise be drawn smaller. Not tried again for a minute, then two, four, up to sixteen, when they went within a minute of coming on.
2. **The scene's pixels** (`MW2_SCENE_DYNAMIC`, [rendering.md](rendering.md#the-scene-drawn-smaller-under-load)): on every chip now, in the titles and at the sizes that have it (not under the internal render multiplier), and down to 58% of its width where it stopped at 70%. An Adreno 6xx still starts from 832x480: the title makes its surfaces before a frame can be measured.
3. **The frame rate**, where the player has chosen no limit (the FPS limit's **Auto**, which a fresh install has; `MW2_FPS_AUTO`). The run starts at the screen's fastest rate and may be held to any rate the screen shows evenly -- every mode's rate and its half, down to 30 (`Prefs.fpsSteps`, `MW2_FPS_STEPS`: 120, 60, 30 on the Thor; 60, 30 on the Flip 2). Down after ten seconds in a row under 90% of the rate, with the scene already at its smallest or the chip not what is late, to the slowest step that gives up no more than 12% of what was being drawn: 62 frames a second under 120 become an even 60, 85 stay as they are, 25 go straight to 30. Up a step after thirty seconds with the chip and the renderer's thread under 70% of the faster step's frame; a step up that does not hold for a minute is tried again after two, four, up to sixteen. The player is told in a line on the screen.

A limit the player sets, in Settings or the game's menu, stays whatever the device does, and so do shadows set On or Off; Auto in either place hands them back. Every change is a line of the log (`adaptive: held to 60 frames a second, not 120: 10 s at 52 frames a second under 120 (the window: ...)`), and once a minute of play a `performance:` line sums the run up, since a run the player ends is killed and says nothing at its end. The rule itself has no clock and no device in it and is checked on windows nobody measured (`tests/adaptive_test.cpp`).

**The display's mode** goes with the rate or does not, whoever set the rate (`Governor::Display`, `GameActivity.followHeldRate`). A rate the display has a slower mode for is shown there a frame a blank, evenly and for less power (`DisplayRate.request`: the slowest mode that shows it). But the slower mode is not only the display's. With eight busy shells beside the game an AYN Thor's system gives the game 16 to 17% of the processor while the display runs at 120 Hz and 8 to 9% in its 60 Hz mode, whichever build it is and whatever put the display there, and the mixer then makes 60 to 75% of the sound in time. Seoul under that load: 111 underruns in a minute of play in the release build at 120 Hz, 2,427 in the release build with a limit of 30 chosen, and on this change before this rule 1,269 with a limit of 30 chosen and 1,208 once Auto had held the run to 60 and the display had followed. So:

- held with the **graphics chip** late (85% of a frame's time or more when the rate went down), the display follows the rate: a run the chip holds back loses nothing in the slower mode;
- held with the **processor** late, the display keeps its fastest mode and each frame stays for two of its blanks or four, until the rate is back at its first step;
- and whatever put the display in a slower mode, a limit the player chose as well, it is asked for its fastest again, for the rest of the run, once the sound has broken up there: two underruns a second for six seconds in a row (14 to 49 a second on the Thor under that load, one in two seconds at the most where the sound is whole; a level starting stops the mixer for a second or two).

The log says which: `adaptive: held to 60 frames a second, not 120: ...; the display follows the rate`, `...; the display is kept at 120 Hz because the processor is late`, `adaptive: the display is kept at 120 Hz because the sound broke up in a slower mode (its 60 Hz mode: 5 underruns in the last 2 s)`; the performance report has a `display mode:` line. What keeping the mode costs, measured on the Thor with Seoul held to 60 and nothing beside it: the frames are not as even, since the guest's 60 Hz clock is not the panel's 119.1 Hz halved -- 87 to 89 of 97 frames were on screen for 16.7 ms and the rest in pairs of 8.3 and 25.0, where the 60 Hz mode had 97 of 97 -- and the phone drew 872 mA from USB where it drew 751 in the 60 Hz mode (25 samples each, of 340 to 1,750 mA, and the 60 Hz run had the sun's shadows on): about a sixth more, which is within what the samples spread.

**Measured on the two devices, 26 November 2026** (`.dev` debug builds, the bundled Turnip). The first four rows are the visual suite's own figures, on `821d28f` before and on this change after; the loads are 150 s runs of the suite's Seoul.

| | before | now |
|---|---|---|
| Thor, Advanced Warfare's Seoul | 118.3 | 118.3; the shadows not on: no thirty seconds in a row had the room for them |
| Thor, Modern Warfare 2's S.S.D.D. | 118.7 | 118.6 |
| Flip 2, Seoul | 60.4 | 60.4 |
| Flip 2, S.S.D.D. | 60.1 | 60.1 |
| Thor, Seoul at three times its size (the chip 19 to 38 ms a frame) | 38.5 under a limit of 120 | held to 60 after ten seconds at 52, to 30 after ten at 27; the display follows the rate into its 60 Hz mode; no underrun |
| Thor, Seoul with eight busy shells (the processor 98% busy) | 45.6 under 120; 152 underruns in 82 s of play | held to 60 after ten seconds at 65, to 30 after ten at 26; the display kept at 120 Hz because the processor is late; 1 underrun in 106 s of play |
| Thor, the same, the shells stopped 110 s into the run | | held to 60 at 66 s and back to 120 at 155 s: thirty seconds with room for it, once the minute after the step down had passed; 3 underruns in 256 s of play |
| Thor, the same shells, an FPS limit of 30 chosen (the display in its 60 Hz mode) | 2,427 underruns a minute of play | the display back at 120 Hz 16 s into the run because the sound broke up; 7 underruns in 67 s of play |
| Flip 2, Seoul at twice its size (the chip 33 to 38 ms) | 28.2 under 60 | held to 30 after ten seconds at 28 |

The visual suite on this change (rebased on `0120f88`, both phones, the ten scenarios each): the Thor passed all ten at 117.4 to 119.1 frames a second (117.2 to 119.2 on `821d28f`); the Flip 2 ran 59.7 to 60.4 with two failures that are not the picture's. `mw2-bots`, `local-flicker` at 101.2 s: a near pillar leaving the left edge of the picture in a turn, there the frame before and gone the frame after. `mw3-campaign`, `black` at 149.0 s: the walk took the player into an unlit doorway in Black Tuesday for nine seconds, the weapon, the sight and the HUD drawn over the dark, which the check takes for a black picture; on `821d28f` the walk did not end there.

**The performance report.** The game's menu has **Share performance report**: the app, the phone, the chip and its memory (`DeviceInfo`), the screen's modes, the settings and which of them were chosen (`Prefs.graphicsSummary`), and from the run the driver, the device line of the log, what the run is held to and whether the display follows it, the play so far (frames a second, the slowest two seconds, the share of the time under the rate, the chip's and the renderer's thread's time a frame), the last minute ten seconds a line, the last changes, the sound's underruns and what its sink holds, and the heat (`nativePerformance`, `adaptive::Report`). It goes as the launcher's log does (`LogShare`): a text file through Android's share list, or its end copied; and it is written into the run's log as well.

### Dynamic Memory Management & Texture Budget
- **Device-Aware Defaults** (`ApplyMemoryDefaults`, `runtime/android/perf.cpp`): on Unified Memory Architecture the CPU and GPU share one pool, and the desktop defaults are sized for a machine with a separate one. Each default is taken from the memory this phone has, and each is set with overwrite off, so the launcher's own setting or a variable already in the environment wins:
  - **Texture budget**: a sixth of the device's memory, floor **128 MB**, capped at 1 GB and 1.5 GB at 12 GB — not the desktop "half of device-local RAM", which on a 6 GB phone is most of the phone. The whole process measured 1.8 to 2.3 GB resident in play on the 8 GB Flip 2.
  - **Upload arena** (`MW2_ARENA_MB`): committed up front, so **384 MB** at 8 GB and up, **256 MB** at 6 GB, **192 MB** below. The arena has a floor — a frame that runs out of its share draws nothing from the point it ran out — so unlike the shadow it is not taken below what a heavy frame needs.
  - **Guest-memory shadow** (`MW2_NO_SHADOW`): 512 MB behind the arena, in the same buffer, and a cache rather than a requirement — without it a draw copies its vertex data again, which is slower and nothing else. On a phone of **6 GB or less** the runtime does without, so nothing asks for a gigabyte before the first frame is drawn.
- **16 MB Memory Slabs (`image_memory.h`)**: Desktop builds allocate texture images in 64 MB blocks (`kBlockBytes`). On Android, block size is reduced to **16 MB** (`16ull << 20`) to eliminate oversized allocations, minimize heap fragmentation, and reduce virtual memory address space pressure.
- **Two-Pass LMK-Safe Eviction Engine**:
  - The cache inspection interval runs every 32 frames (reduced from 64) with an idle threshold `kUnusedFrames = 120` (2 seconds of inactivity).
  - **Pass 1 (Normal Sweep)**: Evicts textures that have been idle and unbound beyond the grace window down to 75% of budget.
  - **Pass 2 (Emergency Sweep)**: If streaming bursts still exceed the target threshold, an emergency pass evicts textures unbound for just 16 frames (outside the active GPU ring buffer depth). This prevents memory spikes during rapid mission transitions and high-density streaming (e.g. S.S.D.D. obstacle course).
- **`onTrimMemory` Responsive Budgeting**: When the OS sends low-memory warnings (`TRIM_MEMORY_RUNNING_LOW` or `TRIM_MEMORY_RUNNING_CRITICAL`), the texture cache automatically quarters its budget and calls `mallopt(M_PURGE, 0)` to return freed memory pages to the kernel.
- **Restoration**: When returning from background, the texture budget is dynamically restored to full capacity.

### Staying Alive in the Background (`GameService.kt`)
A run is the largest thing on the phone: the guest's 512 MB bank, the upload arena and the texture cache. Stepping out to a message stops the activity, and a stopped activity's process drops to Android's cached bucket, where it can be frozen and then killed — and the whole load starts again. `GameService` is a foreground service declared in the `:game` process with type `specialUse`, so it holds the run's process above the low-memory killer for as long as the game is up, and its notification says why it is there. (Created on Android 8+ only; Android 14 takes a foreground service only for a type the manifest names, hence `specialUse` with its subtype property.)

It does not keep the game *running* while it is away. `onPause` closes the pause gate (`nativeSetPaused`, `runtime/away.h`): the title's frame loop is held in `VdSwap`, the mixer before its next frame, the ring consumer once it has nothing to do, the blank timer once the title's last swap has had the blanks that flip it (`runtime/gpu/blank_hold.h`), and every thread of the title's that runs out a wait's time, sleeps or yields (`kernel::HoldWhileAway`); the AAudio stream is paused, not closed, and what it held from before is dropped when it starts again. `onResume` opens the gate and everything goes on from where it stood. Until 1 December 2026 the gate was a flag that only stopped the presenting, and the titles went on rendering frames nobody saw. On an AYN Thor, 60 s behind the home screen (a core is 100%), Modern Warfare 3's multiplayer in a match with bots on Dome took 240% before (125% in play, where the display paces it), 1.2% held, and 4.0% with the screen locked. Nor does the service license holding memory the system wants back — `onTrimMemory` still quarters the texture cache under pressure and `onResume` still restores it, service or no service.
World at War in Nazi Zombies, the same way: 281% before, 1.2% held.

The blank timer runs on after the pause until the last swap is flipped because D3D retires a flip only at a blank, and a render thread may wait for that in guest code alone. Black Ops III's `2_Backend` polls the device's pending-swap count before each frame (`sub_82478270`, through the wait loop `sub_826B44F0` with `sub_82478210` as its test): with the blanks stopped at once, the swap it had just made was never retired and the thread held a whole core for as long as the game was away (the Retroid Pocket Flip 2, v0.1.4: 100%). Now it gets its flip, makes one more frame and is held at `VdSwap`, and the timer stops four blanks after that swap. A desktop diagnostics build goes away and back on a schedule (`MW2_PAUSE_AT`, [switches.md](switches.md)): on Windows, at Black Ops III's main menu, `2_Backend` 99% and the process 107% of a core held before, under 0.2% and 12% after (the window's presenter, which a phone's stops).

What counts as away is what is seen, not only the lifecycle (`Visibility.kt`): the game is shown while the activity is resumed, the display is on and the phone is interactive, and `GameActivity.syncAway` closes the gate when any of the three stops being so (`onPause`, the display listener, `ACTION_SCREEN_OFF` and `ACTION_SCREEN_ON`). A screen that goes off or dozes behind an activity that was never told pauses the game too. The app tells the runtime whether the screen was lost or the controls' editor paused the game under the player's eyes (`nativeSetPaused(paused, hidden)`), and what the runtime does is one table, `runtime/away_policy.h`, held by `away-policy` in ctest:

- **Nobody else in the game** (single player, a menu, a match of bots, a host whose players have gone quiet): held, as above, however long.
- **Other players in it** (a host with players, a player in somebody's match: another copy's datagram in the last five seconds, [multiplayer.md](multiplayer.md#a-phone-that-goes-to-the-background)): not held, so their match goes on, for `MW2_AWAY_KEEP` seconds (600) from when the screen was lost and no longer. Its frames come ten a second and are **not drawn** (the renderer lets a frame through the command stream, a frame at a time, with its fences and occlusion counts answered and its draws, resolves and swap left out: `gpu/command_processor.cpp`), nothing is heard (the stream is paused and the mixer's frames dropped, but the mixer goes on: a title's sound engine gives a sound's state back by being mixed, and Black Ops ran out of voice states 13 s into a kept match with it held, [multiplayer.md](multiplayer.md#a-phone-that-goes-to-the-background)), and the app holds a `PARTIAL_WAKE_LOCK` for the time left and 30 s (`AwayKeep.kt`; a game that is only held lets the phone sleep). The notification says so ("Your match goes on for the other players while you are away. It ends in 8 min.") with an **End match** button. At the end the game leaves the match once (`disconnect` through the title's console, `runtime/away.cpp`; a System Link host of Modern Warfare 2's match sends the pause menu's End Game instead, [multiplayer.md](multiplayer.md#a-phone-that-goes-to-the-background)), five seconds later it is held (up to 30 s after an End Game, and at once when nobody is heard any more), and the notification says the match was ended; back in front it goes on from the title's menu. A client is kept the same way and leaves the same way, and its host sees an ordinary leave. The controls' editor, which a player is looking at, is kept with no end.
- **The on-device game build** (`GameBuildService`) is the launcher's own service with its own wake lock and is not touched.

The relay's connection is the runtime's own thread and is kept alive either way.

### Mobile GPU Compatibility & Decompression
- **Zero-Copy BC1–BC5 CPU Software Decoder**: Mobile GPUs such as ARM Mali lack hardware BC/DXT block compression support. The runtime includes an optimized CPU decompressor (`runtime/gpu/vulkan/bc_decoder.cpp`) utilizing direct 32-bit and 64-bit aligned word writes, eliminating per-block `std::memcpy` call overhead. It decompresses BC1/BC2/BC3/BC5 into uncompressed RGBA8/RG8 buffers while calculating dirty checksums on original guest bytes to avoid infinite re-staging loops.
- **Silhouette & Normal Map Lighting Fix**: Unbound fallback samplers are seeded with neutral opaque white texels (`(255, 255, 255, 255)`) rather than transparent black (`(0, 0, 0, 0)`), preventing dark silhouette artifacts on character models, gear, weapons, and foreground geometry when ambient or lighting tables are streaming in. DXN / BC5 two-channel normal maps are appropriately swizzled to match mobile fragment pipelines.

---

## 4. Persistent Vulkan Pipeline & Shader Caching

Compiling SPIR-V shaders and graphics pipelines on mobile drivers causes noticeable in-game frame micro-stutters. The Android port implements a multi-tier caching and non-blocking warmup architecture:

- **Location**: Shader microcode recipes and driver binary pipeline caches are persisted in app-specific external files storage:
  `/sdcard/Android/data/com.mw2.recomp.sp/files/shader_cache.bin`
- **Instant Launcher-to-Title Boot**:
  On startup, `PrewarmFromCache()` operates under a 15-pipeline budget (or 250 ms max deadline). The initial 15 critical title-screen pipelines compile in ~200 ms, presenting the "PRESS START BUTTON" screen at locked 60 FPS within 2 seconds.
- **Background Warmup Scheduler (`warmup::Worker`)**:
  All remaining gameplay pipelines are queued into `warmup::g_warmupQueue` and compiled asynchronously on a dedicated background thread (`tid 25205`) during menus and cutscenes without dropping frame rate.
- **Auto-Flush on Pause / Lifecycle Changes**:
  Whenever the activity pauses, the surface is destroyed or memory is trimmed, `vk::renderer::SaveCaches()` writes the recorded pipelines and the driver's pipeline cache; a thread of its own also writes them every 10 s while something is new, so a game swiped away or killed keeps what it compiled.
- **A first visit** (`MW2_ASYNC_PIPELINES`, on in the app): a pipeline never built is compiled by up to six threads on the performance and the efficiency cores ([below](#a-first-visits-pipelines)) while its draws are skipped; the renderer's own thread compiles only those of draws that write no colour (shadow casters, the depth pass: 9 in a first Rust match, 32 to 40 ms in all), which are never skipped, and waits up to 32 ms for a pipeline or two alone so that nothing already on screen blinks ([rendering.md](rendering.md#pipelines)). On the AYN Thor with empty caches the surfaces of a first spawn are all there within about three seconds and no frame is held (the longest 68 to 83 ms in Seatown, Bakaara, Afghan and Survival); a second visit compiles nothing it drew before ([rendering.md](rendering.md)).
- **Signal Safety & Crash Guarding (`runtime/crash.cpp`)**:
  Bionic libc lacks `pthread_kill` validation for arbitrary guest thread IDs. Long-running compilation stages are protected with Android-specific signal guards (`#ifndef MW2_ANDROID`), preventing spurious `SIGABRT` crashes.

---

## 5. Controls & Virtual Gamepad

### Virtual Touch Overlay (`TouchOverlayView.kt`)
The virtual gamepad converts multi-touch gestures into normalized synthetic XInput controller packets:
- **Movement (Left Stick)**: Analog thumbstick with customizable deadzone.
- **Looking**: the right half of the screen, outside the buttons, turns the view by the finger's own movement ([Looking by touch](#looking-by-touch) below). A right stick is in the layout, hidden, for whoever wants one.
- **Sticky ADS**: The Aim Down Sights button can be configured to toggle or hold.
- **A tap shorter than a frame** (`runtime/tap_latch.h`, `runtime/android/input.cpp`): the title reads the pad once a frame, and the overlay sends its state as it changes, so a press that began and ended between two reads used to be lost. A button, a D-pad direction or a trigger (past the title's button dead zone, 33 of 255) that went down and came up since the last read is now handed to the title as down at that read, and up at the next; one that is down at a read is handed as it is, and is up at the first read after it was let go (nothing is held longer). Two taps between two reads are one press, since the title is handed a state and not a count; the sticks are not latched. A physical pad goes through the same rule. The title asking twice for one frame gets the same answer both times (reads within 2 ms). `tests/android_input_test.cpp` drives the real `input.cpp` on a host.
- **A pad's axes arrive batched** (`MotionSamples.kt`, `GamepadInput.onMotion`): Android hands over what a controller reported between two frames of the app as one motion event, with the newest report as the event's own values and the older ones as its history. A trigger pulled and let go inside one frame, or a D-pad that is a hat (`AXIS_HAT_X`, `AXIS_HAT_Y`), was only in the history, which `onMotion` did not read, and never reached the runtime and its tap latch (the Retroid Flip 2's right trigger by its axis: a pull of 0 ms seen 1 time in 10, one of 6 ms 5 in 10). Every report of the event is now read, oldest first. The triggers and the hat are told to the runtime as they were, in one call for each report that changes one of them and one for the newest report whatever it changes, so a stick on the move or a held trigger is one call as before; the sticks are the newest report's. Keys are not batched, so a pad whose triggers are keys (`PadTriggers.kt`) needs none of this. `MotionSamplesTest` (real batched events, built with Robolectric) and `PadReplayTest` (the rule) run with `gradlew :app:testWawTu0DebugUnitTest`.
- **HUD Layout Editor**: Open the game's menu and choose **Edit controls** to move, resize, adjust opacity, or hide any button. Layouts are saved in `filesDir/controls.json`.
- **Off**: Settings → Controls and the game's menu both have **On-screen controls**. Off stays off across starts and updates (below); the Menu button at the top right stays, and a controller opens the menu with Select and Start.
- **Menu button: shown / hidden**: Settings → Controls (a switch) and the game's menu (a row) hide the Menu button at the top right (`MenuButtonSetting.kt`; shown is the default). While it is hidden the menu opens with **◀◀ and ▶ together** on the screen, **Select and Start together** on a controller, or the back key or gesture. The first time it is hidden a notice says so, once. While it is hidden the first of ◀◀ / ▶ to come down is held back for 250 ms (`MenuChord.kt`, `TouchOverlayView`): if the other comes down inside that window the two are a chord and neither is sent to the game (so it ends neither paused nor on the scoreboard); a lone press reaches the game when the window is up (a tap shorter than that at once on release, for two frames). The pad's own Select + Start still passes the first of the two to the game, as before. Edit controls hides the button while editing and brings it back only if it is set to shown.

### Graphics settings: the presets, the Advanced page and the counter (`GraphicsPresets.kt`, `Prefs.kt`)
**Settings → Graphics** starts with five presets, each with one line saying what it does, and an **Advanced…** button. The same in all four games.

A preset is a value for each setting of the Advanced page and nothing else (`GraphicsPresets.values`), so the page always shows what the preset is, and there is no second mechanism beside the runtime's switches ([switches.md](switches.md)):

| Preset | Resolution scale | Frame-rate limit | Sun shadows | Render multiplier | Dynamic resolution |
|---|---|---|---|---|---|
| **Automatic** (a fresh install) | 70% | Auto: the screen's rate, held lower where the device does not keep it (`MW2_FPS_AUTO`) | Auto: measured (`MW2_SHADOWS` unset) | 1x | On (`MW2_SCENE_DYNAMIC`, the runtime's default) |
| **Battery saver** | 70% | 30 (`MW2_FPS_LIMIT=30`) | Off (`MW2_SHADOWS=0`) | 1x | Always smaller: 70% of the scene's width, half its pixels (`MW2_SCENE_SHARE=70`) |
| **Balanced** | 70% | 60 | Auto | 1x | On |
| **Best looking** | 100% | Auto | On (`MW2_SHADOWS=1`) | 1x, or 2x once measured (below) | Off: always whole, and the console's 1024x600 on an Adreno 6xx too (`MW2_SCENE_DYNAMIC=0`, `MW2_SCENE=console`) |
| **Custom** | what the Advanced page holds | | | | |

**Lowest** (Black Ops only) is Battery saver without its limit of 30 (Auto), and with **Depth of field** Off (`MW2_DOF=0`), which every other preset leaves on: 70%, Auto, sun shadows Off, 1x, Always smaller. It is what was measured to spare the graphics chip in Black Ops on a Retroid Pocket Flip 2 and nothing else ([BO1-BRINGUP.md](BO1-BRINGUP.md)): the menu room went from 36 frames a second (23.6 ms of the chip a frame, the console's picture) to 57 (13.8 ms). It is preset 5, after Custom, so the numbers an older install saved keep their meaning; Settings shows it above Custom. The Advanced page and the game's menu have a **Depth of field** row (On, Off; live, `live::SetDepthOfField`) in the title that has the preset (`Title.hasDepthOfFieldSwitch`), and what Custom keeps is then six settings.

- **The player's choice always wins**, as before: a limit of 30 or 60 from a preset is a limit the player chose, which the runtime holds and does not step (`adaptive::PlayerSetLimit`), and shadows On or Off are not measured. Only Auto leaves a thing to `runtime/adaptive.h`.
- **Custom.** Changing a setting of the Advanced page by itself, there or in the game's menu, makes the preset Custom (`Prefs.custom`). Choosing a preset writes all five settings in one edit; what the player had set by hand is kept and comes back when Custom is chosen again (`Prefs.choosePreset`). An install older than the presets is the preset its settings are: Automatic where nobody changed them, else Custom (`GraphicsPresets.matching`).
- **Best looking at twice the size.** Twice the width and height costs the graphics chip about 2.25 times the time (Advanced Warfare on the Thor: 3.6 to 7.6 ms a frame in a match, 4.8 to 10.8 in the lobby). So the preset starts at 1x, and a run under it of a minute of play or more leaves the chip's time a frame behind (`GameActivity.measureBestLooking`, from `adaptive::Current`). The next start of that title draws at 2x only where 2.25 times that time is within 85% of a frame at the screen's fastest rate (`GraphicsPresets.twiceHolds`; 85% is where the runtime calls the chip late). A run at 2x of which more than a tenth came late, or which the runtime held to a slower rate, puts the title back to 1x for good (`twiceFailed`). The campaign and the multiplayer are measured apart. The log says each: `graphics: best looking measured the graphics chip at … ms a frame`, `graphics: best looking at 2x did not hold`.
- **The Advanced page** (`SettingsActivity.bindGraphics`, in the Graphics page's place): resolution scale (35 to 100%), frame-rate limit (Auto, then 30, 60, 90 and 120 as far as the screen has a mode that fast: `Prefs.fpsLimits`; a limit of 45 saved by an older version stays and is shown), sun shadows (Auto, On, Off), render multiplier (1x to 3x), dynamic resolution (On, Off, Always smaller) and the graphics driver (the Turnip the app carries or the phone's own; **Other drivers…** opens the import screen). Each has one line under it, which says where a restart of the game is needed: the render multiplier, dynamic resolution and the driver. **Reset to automatic** puts all six back as a fresh install has them (`Prefs.resetGraphics`): the Automatic preset, the driver the app would choose by itself, and what Best looking measured forgotten.
- **The log** of a run starts with the preset and the settings in force (`graphics: preset balanced`, `graphics: resolution 70%, internal multiplier 1x, 3D scene follows the load, …`, `graphics: FPS limit 60 (chosen), sun shadows auto (measured), …`), before the `android: MW2_…=` line of each switch.
- **The counter** (Settings → Graphics → **Show the performance counter**, and **Performance counter** in the game's menu; on until turned off): one small line in the top left corner, `118 FPS · 8.5 ms · held by the graphics chip`. The frames a second are the frames presented, the time is one frame's, and the last word is what the frames of the last two seconds of play waited for, as the runtime measured them (`adaptive::Governor::WhatWasLate`, the rule the governor itself steps the rate by): **held by the limit** where they came at nine tenths of the rate the run is held to or more, **held by the graphics chip** where they did not and the chip took 85% or more of a frame's period by its own clock, **held by the processor** where it took less. It says nothing in a menu, a film or a loading screen, which are no measure of the device, nor on a chip that keeps no time. While shaders are still being compiled it says how far that is, and in a multiplayer how many other players were heard on the network (`LAN: 2`). A tap opens the card with the rest (temperatures, memory, the driver, the scene's size). The log's line a minute says the same of the minute: `performance: … the frames waited for the graphics chip 12% of the time and for the processor 0%`.
- **The shaders count** (`shader 99%` at the end of the line while the pipeline warm-up is under way, and `Shaders: 712 / 712 (100%)` in the card a tap opens; `ShaderProgress.kt`, `runtime/gpu/vulkan/warmup_progress.h`). It read `Shaders: 712 / 703 (101%)` in an Advanced Warfare player's screenshot (aw-recomp#4; `301 / 301 (100%)` in Modern Warfare 2), the same player had it stuck at 99% after installing over an old version (a clean reinstall cleared it), and the one-line counter shows `shader 99%` at 60 frames a second in C0137's screenshot (a Modern Warfare scene) and in aw-recomp#9, in current builds (Discord C0137). The two numbers did not count the same things. The total was what had been put on the warm-up's queues; the done count was what a worker had compiled, and, stored over it when the recorded list had been walked, what was built before the first frame, which was never in the total: nine built before the first frame and 703 queued read 712 of 703. And an item a worker took off the queue was counted only if it compiled the pipeline itself: one a draw's twin had built already (a pipeline on the recorded list that a draw asked for before the scheduler reached it is queued twice and compiled once), one another thread was building, one whose shaders the older version's list named and this build does not have, one the driver refused, was queued and never counted, and the counter stopped one short for as long as the run lasted. Now both count items, one at a time: an item is expected when it is put on a queue (or built before the first frame) and finished when the warm-up has dealt with it however it came out, on every way out of the worker's turn (`Settling`), so an emptied queue has finished everything it was given and the done count reaches the total. The app holds the sum to what can be read whatever the runtime hands over: done never above the total, 100% only when done has reached it (703 of 703 is 100%, 702 is 99%), no total shows nothing, and a total that grows in a run (a level not been in before asks for its pipelines on entering) takes the percentage down with it. The log's line (`warmup: N recorded pipelines ready ...`) and the stall message (`N asked for, N built`) are still the runtime's own counts of what was asked for and compiled. `tests/warmup_progress_test.cpp` (ctest's `warmup-progress`: the 712 of 703 case, a list from an older version whose items cannot all be built, a total that moves, four threads) and `ShaderProgressTest` check it. That the 99% was these uncounted items is read from the code, not seen: no log of those runs has the counts, and it was not tried on a phone, where the aw#4 install-over-an-old-version case is what would show it.
- **Tried on both phones** (27 Nov 2026, each preset chosen by touch in Settings, then the campaign scenario of tools/visualqa for two minutes, the mean frames a second of 40 to 48 s of play): on the AYN Thor (120 Hz) Battery saver 30.8 to 30.9, Balanced 60.5 to 60.9, Best looking 117.6 to 119.9 and Automatic 119.5 to 119.6 in all four games; on the Retroid Pocket Flip 2 (60 Hz) Battery saver 30.6, Balanced 60.5 to 60.7, Automatic 60.6 to 60.7, and Best looking 57.8 (Modern Warfare 2), 58.9 (Modern Warfare 3), 59.1 (Call of Duty 4) and 55.9 (Advanced Warfare, whose Seoul street fell to 33 to 45 for ten seconds at the full scene with shadows). Best looking stayed at 1x on both: the chip took 6 to 7 ms a frame at 1x on the Thor and 12 to 20 on the Flip. The counter's line matched the log's seconds, Reset to automatic put every setting back, and the game's menu changed the preset in play (Automatic to Battery saver: the log's limit went to 30 within the second, and back).

### Resolution scale on a Mali: it sizes the 3D scene

**What it does now** (C0243, C0321, C0331, C0332, bo3-recomp #16; `ResolutionScale.kt`, `ResolutionScaleTest.kt`, `runtime/scene_share.h`, `tests/scene_share_test.cpp`). A Mali's swapchain is the title's own frame whatever the window's size (`presenter.cpp`, `MW2_WINDOW_FRAME`), so the slider's old meaning, the share of the screen's pixels the picture is made at, reached the window and nothing the game draws. On a Mali (the app reads the OpenGL ES renderer's name, `Mali-` or `Immortalis-`, as the runtime's vendor test 0x13B5 does) the Resolution scale is the size of the 3D scene instead, through the scene's own switches and no second scaling path: the dynamic scene (`MW2_SCENE_DYNAMIC`), its floor (`MW2_SCENE_FLOOR`), the fixed share (`MW2_SCENE_SHARE`) and one new bound, `MW2_SCENE_CEILING`, the most the scene is drawn at and the step it starts from. The row says so (Settings: "Resolution scale (3D scene)" and a hint that the menus and the HUD stay sharp, the Advanced page's line, the game menu's row; 13 languages), and the game menu's row is marked `*`, since the scene is sized where the game starts. Off a Mali nothing changed.

| Resolution scale | Dynamic resolution On (the default) | Off (whole) | Always smaller |
|---|---|---|---|
| 100% | starts whole and steps down under GPU load. The default floor is 50% in Call of Duty 4's campaign on a one- or two-core Mali with the 960x540 Vulkan dynamic-rendering frame, 58% on other small frames, and 42% on Mali at the console frame | whole, the console's scene | 70% fixed |
| under 100%, above the floor | starts at the value's step and is never drawn larger; steps down from it to the floor and up again to it (`MW2_SCENE_CEILING`) | held at the value (`MW2_SCENE=console`, `MW2_SCENE_SHARE`) | the smaller of 70% and the value, fixed |
| at or under the floor, down to 35% | held at the value: the floor goes down to it (`scene_share::Plan`), so the dynamic scene does not move below what was chosen; a K56 at 42% is a fixed 322x182 scene | held | held |

On the K56, 58% is 446x250 and 50% is 384x216 of the 768x432 scene. In Call of Duty 4's campaign a 58% ceiling starts there and can step down to 50%; to keep 58% regardless of load, set `MW2_SCENE_SHARE=58`. The smallest step is 35%, or 268x152 (358x210 of the console's 1024x600 scene). The runtime takes the smallest supported step at or above the slider value: 45% selects 50%, 36% selects 42%, and 99% selects the whole scene. The menu and HUD stay at the frame's own resolution.

**When the slider is not set by the player.** The app's default 70% counts as 100% on a Mali: there is no ceiling, so the scene starts whole and can step down to its device/title floor. `Prefs.sceneResolution` and `ResolutionScale.effective` use `resolutionScaleSet` to distinguish an explicit slider choice. A preset or Reset to automatic clears that mark; Custom keeps it. For older preferences without the mark, a stored 70% is treated as the default and other values are treated as explicit. Best looking still uses the whole scene and Battery saver a fixed 70%. An explicit value below 100% logs `MW2_SCENE_CEILING=N` when dynamic resolution is on.

**Not covered.** A title whose scene is as wide as its frame (`renderer: the scene keeps its size: its surfaces are as wide as the frame's`) or a run under `MW2_SCALE` above 1 takes no scene share, so the slider still does nothing there; which of the eight titles that is has not been checked here (Modern Warfare 3 has a scene on the K56). No phone has run this change: the K56 test below is what has to show it.

A player (Discord C0243, CoD4 0.1.14, Mali-G610 MC6, r32p1, faux123's PanVK) set the resolution scale to 35% and wrote that "low resolution is not working": the picture was not coarse (his Modern Warfare 3 screenshot at 35%, in the game's menu, is sharp) and the frame rate did not move. The code agreed with him. The next five paragraphs are that reading of the code, as it was before the change above (the line numbers are of `62f3045c`); a K56 run then confirmed it (`D:\recomp\K56Players`, 5 December 2026: 35% and 100% gave the same 960x540 swapchain, 28.0 and 28.4 frames a second, 35.2 and 34.5 ms, and the scene at 58% in 98% of the world's frames either way).

**The path.** The setting is `Prefs.resolutionScale` (`Prefs.kt:82`, 35 to 100%, 70% by default; `surfaceScale` at `Prefs.kt:124` is 1 under sharpening). Its one reader is `GameActivity.surfaceSize()` (`GameActivity.kt:1220`), which gives the *window*, the `SurfaceView`'s buffer, that share of the view's pixels: `surfaceChanged` (`GameActivity.kt:1021-1030`) and the menu row (`GameActivity.kt:1694`, `resizeSurface`, `GameActivity.kt:1235-1237`) call `holder.setFixedSize` with it, and the runtime is told the size (`android: surface WxH`). Nothing else reads it: it is no `MW2_*` switch, and the title's frame (`render::Frame()`, `runtime/render_size.cpp:230`: 1280x720, or 960x540 under a small chip) and its 3D scene (`render::SceneAsked()`, `render_size.cpp:300`: 1024x600, 768x432 under a small chip) are the console's whatever the window is.

**Where the window's size goes.** `CreateSwapchain` (`runtime/gpu/vulkan/presenter.cpp:627`) takes the window's size for the swapchain's images, and on a Mali (`presenter.cpp:662-692`, `MW2_WINDOW_FRAME`, on by default for vendor 0x13B5) replaces it with the title's frame's size times `MW2_SCALE` at the window's *shape*: `swapchain 1280x720` at 35% (window 672x378), 45% (864x486) and 55% (1056x594) in C0243's log, every time, and `1600x720` under a 2400x1080 window in C0251's. The compositor scales that to the screen. So on a Mali the resolution scale changes the window's buffer and nothing the game draws, and the cost of a frame does not follow it: the chip's time, the frame, the scene and the swapchain are the same at 35% and at 100%. (On other chips the swapchain does follow the window, so the setting changes the final copy's size, `Letterbox` at `presenter.cpp:827`, and the picture is coarse only below the frame's 720 lines; the title's frame and scene stay the console's there too. That is read, not measured; the Adreno has been left as it was.)

**The dynamic scene scale does not override it and does not hide it.** `Dynamic resolution` (`MW2_SCENE_DYNAMIC`, `renderer_scene.cpp:96`) draws the 3D scene in a part of its surfaces while the chip is late, down to 42% of its width on a Mali (`renderer_scene.cpp:135`; 58% elsewhere), and it is off with `MW2_SCALE` above 1 (`renderer_scene.cpp:113`) and with "3D scene whole" (`GameActivity.kt:1399`). It reads the chip's time, not the resolution scale. C0243's log says `3D scene whole (chosen)` and `the scene at 100% of its width`: it was not at work in his run. On a Mali that has it on, the scene's size is the only thing in a run that changes by itself, which is why the picture can soften without any link to the slider.

**What a player on a Mali sees** (every title, the game's frame at its size; the chip's cost unchanged by the setting): at 100%, 70% and 50% the same picture, the same frame rate and the same `swapchain` line, 1280x720 at the window's shape (960x540 in Small graphics chip mode); only the window's `surface` line differs. What does change a Mali's picture and cost is Small graphics chip mode (the 960x540 frame, a 768x432 scene), Dynamic resolution, Always smaller (`MW2_SCENE_SHARE`) and the render multiplier. cjskks's "80% gave a clean 30 FPS on a G615" (ghosts-recomp #2) is not explained by this setting by the code; what else changed in that run (a preset's limit of 30, the scene's share, Small graphics chip mode) is not known.

**A bug or wording?** Both. The setting was applied (the window was resized) and had no effect on a Mali, since the change of 30 November (`e8d8cbd7`) that made a Mali's swapchain the frame's size to save the K56 3 ms a frame; and its words promised one ("The share of the screen's pixels the picture is made at; the screen enlarges it", `resolution_hint`). The plan (b) of that reading, the scene's share, is what the change above does; (a), the title's frame (`MW2_RENDER`), was left: only six of the eight titles take one, and a smaller frame turns the dynamic scene off (a K56 at `MW2_RENDER=640x360`: 17.7 frames a second against 28.4, the scene bigger than the 446x250 it normally steps to).

**The K56 test that gates it** (Mali-G57, r41p0, one shader core; Modern Warfare 3 `mw3-campaign` or Call of Duty 4 `cod4-campaign`, 64 s of play from second 100 to 165 as `D:\recomp\K56Players` took them, the "report sending" dialog answered NO, nobody else on the phone; the resolution set in Settings → Graphics → Advanced, or `resolutionScale` in the app's `mw2` preferences, 100, 58, 42 and 35%, each from a fresh start with Dynamic resolution → On). Read in `game.log` for each: `graphics: resolution N% sizes the 3D scene on this chip (a Mali): MW2_SCENE_CEILING=N` (at 100: `whole, as before`), `android: MW2_SCENE_CEILING=N`, `renderer: the 768x432 scene is drawn smaller while the graphics chip is late, down to WxH`, `renderer: the scene starts at N% of its width, WxH, and is drawn at most at that (MW2_SCENE_CEILING)`, the `app:   at N s: …, the scene at N%` lines, the end-of-run `renderer: the 768x432 scene was drawn at N% of its width in P% of the world's frames`, and `performance: … the graphics chip X ms a frame`. What the code says it must show: 100%: no ceiling line, the scene starting whole and found at 58% (446x250) in about 98% of the world's frames, 28.4 frames a second and 34.5 ms (the K56's own run); 58%: the scene at 446x250 from the first frame, the same 28.4 within noise; 42%: 322x182 from the first frame and held, about 30.0 frames a second and 31.4 ms (`MW2_SCENE_SHARE=42`'s measurement); 35%: 268x152 held, and the frame rate at or above the 42% run's (not measured before: 35% is new). At every value the `vulkan: swapchain` line stays 960x540 and the menu's frame is as sharp (the HUD and the menus are the frame's); `dumpsys SurfaceFlinger`'s buffer stays 960x540.

### Looking by touch
A player without a controller (Call of Duty 4, a Snapdragon 685 phone) wrote that "the screen sensitivity is bad" and that he did not like "relying on a joystick touch control". This is what was wrong and what it is now, in all four games.

**How it works.** The half of the screen the look area is in (the right, unless it is dragged across the middle in **Edit controls**) turns the view wherever a finger lands beside the buttons. A movement of the finger is an angle: the setting is degrees for a centimetre of glass (13 to begin with; 3 to 40), which `TouchLook.kt` makes degrees a pixel from the density the phone draws at, with a share of it for up and down, a share while the left trigger (Aim) is held, and an inversion of up and down. `runtime/android/input.cpp` hands the degrees to the hook `runtime/mouse_look.cpp` has on the title's `AimAssist_UpdateGamePadInput`, the function `CL_GamepadMove` gives the view's two angles to once a frame: they are added to the yaw and the pitch that function returns, times the zoom factor the title keeps for its own stick's turn rates (1 from the hip, smaller down a sight), which is how the PC games scale a mouse. The stick, its dead zone, its response curve, its acceleration and its turn rate are not in the way, and nothing is smoothed: what the finger did before a frame is in that frame. The hook is the one the mouse has on Windows; its addresses were found for Call of Duty 4 and Advanced Warfare (`runtime/title.h`), so every executable of the four games on a phone has it: nine, with Advanced Warfare's title-update multiplayer. A hook is not part of what a game library is built against ([game-library.md](game-library.md)), so no game code is built again. Where the title is not working a view out, the degrees become a stick as the mouse's do on Windows.

**Firing while looking.** A finger that went down on a button or a trigger on the look area's side (Fire, the face buttons, RB, Melee) and is dragged more than 8 dp turns the view as it goes, the button still held: the thumb on Fire goes on aiming. **Tap the look area to fire** (off to begin with) makes a touch of under a fifth of a second that did not move a shot. The right stick that stood in the middle of the look area is hidden in a new layout and in one saved before this (`controls.json` version 2), and comes back in **Edit controls**; the face buttons, Fire, RB and Melee were moved a little so that none lies over another or runs off a 16:9 screen 360 dp high (`ControlLayoutTest`: 640 by 360, 800 by 360 and 731 by 411 dp; at least 70% of the look area is free of buttons on each).

**The gyroscope** (off to begin with; always, or only while Aim is held). `GyroInput.kt` reads the game rotation vector (gyroscope and accelerometer, no compass) 200 times a second on a thread of its own, and `GyroLook` turns two attitudes into a turn, each half in a frame of its own. **Sideways** is the turn in the world's frame about the world's vertical: the z of `now * inverse(before)`, the rotation vector taking the phone's axes to the world's, whose Z is up (`SensorManager.getRotationMatrixFromVector`); anticlockwise seen from above is left, so right is minus twice that z. No axis of the phone and not the display's rotation is in it: a phone flat on a table or face down, upright, on its side, leaned back by 30 to 60 degrees, with its sensor mounted upside down or turned in the case, or in a clamshell's base (a fixed rotation of the sensor's frame drops out of `now * inverse(before)` whole), turns the view the same way for the same turn of the hand. **Up and down** is the turn in the phone's frame about the screen's left-to-right axis, which is the phone's own X with the display at ROTATION_0, its -X at ROTATION_180, its -Y at ROTATION_90 (the phone turned a quarter anticlockwise: its natural top edge at the screen's left) and its +Y at ROTATION_270; a phone's landscapes, and the AYN Thor's (a 1080 x 1920 panel), are the last two, and they were once the other way round, so up and down was reversed against a swipe (aw-recomp#11). `LookDirectionTest` holds a phone as it is in each of the four, and in each of those poses and mountings, tips it up and turns it right, and checks the result against a swipe through every setting of the two Invert switches. Under a degree a second it is scaled towards nothing, so a phone lying still does not creep. It is added to the same hook, with a sensitivity of its own (degrees of view for a degree of phone), and works with a controller too. `TouchLookTest` has the arithmetic.

**Sideways on a Retroid Pocket Flip 2 (aw-recomp#27 and the first hand test of the gyroscope, 5 December 2026).** On a Flip 2 (Advanced Warfare, the published build) up and down was right and left and right reversed: a turn of the console to the right turned the view left. A Poco phone (aw-recomp#27) had left and right right; it is an upright-natural phone played in a landscape, as the Flip is (panel 1080 x 1920, the game at ROTATION_90: `wm size`, `dumpsys window displays`), so the arithmetic above is the same on both, and none of the cases it could get wrong does it: `LookDirectionTest` gives a right turn for a turn of the hand to the right in every pose and mounting listed above, and a clamshell's base or a leaned screen changes neither half in a landscape.

What the Flip's sensors say at rest (one unit lying on a desk, Android 13 build `eng.RPFlip.20250501.115911`, read by `tools/sensor_probe.c` run from the shell, nothing installed): a TDK ICM-4x6xx accelerometer and gyroscope and a QST QMC6308 magnetometer behind Qualcomm's sensor engine, which makes the game rotation vector itself (`Game Rotation Vector Non-wakeup`, handle 0x97). The accelerometer read (0.93, -0.33, 10.05) m/s2, Z up, the sign Android defines for a device lying screen up. The gravity the three rotation vectors imply (the third row of the matrix their quaternion makes) was 0.5, 0.5 and 0.0 degrees from the accelerometer's, where the other reading of a quaternion (the world's frame to the phone's) is 11.6, 9.8 and 9.4 degrees off and a world whose Z points down 180: the quaternion means what Android says. The game rotation vector's yaw drifted at 1.07 degrees a second over 20 s while the gyroscope's own reading about the accelerometer's up came to 1.06, the same sign and size: the fusion turns by the gyroscope as it reports, in the frame it reports gravity in. So a turn about the vertical comes out right wherever the sensor's frame lies. What is left is a gyroscope that turns about other axes than the accelerometer feels gravity along, which a console lying still cannot show (one gravity, no turn) and no arithmetic here can know; that is an inference, not a measurement. A hand can measure it: `tools/sensor_probe.c` with `csv` records the gyroscope and the accelerometer while the console is turned to the right about the vertical; on a gyroscope in the accelerometer's frame the gyroscope's vector points against the accelerometer's (about 180 degrees between them), on a reversed one along it.

So the arithmetic is left as it is and the gyroscope has a switch of its own, **Gyroscope: invert looking left and right** (Settings → Controls, under the gyroscope's sliders, and Menu → Touch look and gyroscope in a game; `Prefs.invertGyroHorizontal`, `LookInvert.forGyroscope`; off to begin with, so no phone changes unless it is turned on). It turns only the gyroscope's sideways round, on top of Invert looking left and right, which turns a finger and the gyroscope together: a finger never reads it and up and down is untouched (`LookDirectionTest`, `LookInvertTest`). Whether it puts the Flip right is for a hand to say: turn right, the view goes right; tip the top edge towards you, it looks up. Also read at rest: the gyroscope reads (-0.66, -0.53, +1.11) degrees a second, calibrated and uncalibrated alike, and `GyroLook` takes anything under 1 for a phone lying still, so with these numbers the view would creep left by about a degree a second on a table (derived, not seen in the game, and not changed here).

**Where the settings are.** Settings → Controls, and in a game **Menu → Touch look and gyroscope**, where each is taken as it is changed (`nativeLookSettings`). The help over the game's first run says how to look and fire. A physical controller is untouched: its sticks go the way they did, and the on-screen controls are hidden by the same switch as before.

**What it was (the audit, 27 November 2026).** The look area was already a swipe area, not a stick on the glass, but what it sent was a stick: the finger's speed over 2200 pixels a second as the right stick's deflection, held to full tilt, 65% of each new value and 35% of the last (a smoothing), pushed past a dead zone of 14%. The title then did to it what it does to a stick: its response curve, 1200 degrees a second squared of acceleration, 260 degrees a second at most. Measured with `tools/touch_look.py` in Call of Duty 4's The Bog at 60 frames a second, swipes of 2 cm (26 degrees at today's default) turned the view 3.2 and 1.8 degrees over two seconds, 2.7 and 3.4 in 0.3 s and 0.5 and 0.4 as a flick on the AYN Thor: 0.2 to 1.7 degrees a centimetre by how fast the finger went. On the Retroid Pocket Flip 2 the slow swipe turned it by nothing at all and the others by 0.04 to 0.7 degrees. A millimetre a second did nothing on either, and ten swipes there and back left the view 1.8 and 3.2 degrees aside.

**What it is.** The same swipes with this build, the setting at 13 degrees a centimetre (a centimetre is 145 pixels on the Thor and 142 on the Flip, whose densities are 369 and 360; the Flip's panel is 401 pixels an inch, so its true figure is 14.5 degrees for a centimetre of its glass):

| 2 cm (asked 26.0°) | Thor, 60 FPS | Thor, 30 FPS | Flip, 60 FPS | Flip, 30 FPS |
|---|---|---|---|---|
| over 2 s, right and left | 26.04, 25.99 | 26.04, 26.08 | 25.96, 25.94 | 25.87, 25.91 |
| over 0.3 s | 26.04, 26.65 | 25.22, 26.04 | 25.70, 26.13 | 25.44, 25.27 |
| 1 mm over 1 s (asked 1.3°) | 1.33, 1.34 | 1.34, 1.34 | 1.27, 1.28 | 1.28, 1.27 |
| 1 cm down and up (asked 13.0°) | 13.19, 12.56 | 12.76, 13.04 | 13.11, 13.11 | 12.76, 12.76 |
| aiming at 50%, zoom 0.5713 (asked 7.4°) | 7.22, 7.19 | 7.29, 7.24 | 7.39, 7.27 | 7.22, 7.59 |
| Fire held and dragged 2 cm left, 1 cm down | 24.4 left, 12.1 down | 24.4, 12.1 | 24.3, 12.2 | 24.2, 12.1 |

The view's angles follow what the finger's movements asked for to the hundredth of a degree (the log has both), at either frame rate; ten seconds untouched it does not move. The same swipes in Call of Duty 4's multiplayer, Modern Warfare 3's and 2's campaigns and Advanced Warfare's multiplayer gave the same figures on both phones (the sight's zoom factor is 0.5713 in Modern Warfare 3's Black Tuesday, 0.6155 in Advanced Warfare, 0.732 in Call of Duty 4's multiplayer and 1 in S.S.D.D., where aiming at 50% turned 12.9 and 12.8 degrees for 13.0 asked). The Fire drag is 2 cm less the 8 dp that a pressed thumb may wobble.

**What a level steers by the stick: Hunter Killer's underwater vehicle (mw3-recomp#31).** Modern Warfare 3's second mission (`sp_ny_harbor`) begins in an underwater vehicle, and a player wrote that the whole right side of the screen did nothing there. The level's script (read with `MW2_SCRIPT_DUMP`, [mods.md](mods.md)) says why. It sets `vehSubmarineControls 2` and holds the camera to the vehicle's nose (`vehCam_yawClamp` and `vehCam_pitchClamp` 0.1): the left stick forward is the throttle, and the vehicle is turned by the right stick's rate and by nothing else (the usercmd's pitch and yaw bytes, which `CL_GamepadMove` fills from the stick before it asks the aim assist for the view; `runtime/title.h`, `T_AIM_TURN_OWED`). An angle added to the view is taken back the frame after. So with a finger's turn an angle only (the published build) a swipe did nothing, and with the finger's speed on the stick as well (`T_AimAssist_TurnByStick`) the vehicle turned for as long as the finger moved, whatever the distance. The same script puts the weapons away in the level's first seconds and gives them back when the submarine is boarded, and turns jumping, crouching and sprinting off: Fire, Aim, the grenades, melee and the weapon switch do nothing in the vehicle on a controller either. The one button the ride asks for is Use (X), held beside the submarine to plant the mine. The buttons do reach the title (`trigger:` and `buttons:` lines of `MW2_TRACE_LOOK`, each on-screen button pressed in turn).

What the scene takes back is now owed to the stick (`mouse_look::OwedStick`, Modern Warfare 3's campaign): the frame after the hook added a turn it sees how much of it the title's angles lost, and the stick is held that way until the vehicle has turned by as much itself: a full stick while more than 10 degrees are owed, less what the vehicle turns on by once the stick is let go (0.7 s of its own rate; it has a second's inertia), and what nothing has paid off for a second is dropped (the vehicle against its limit). A swipe the other way takes from what is owed. A scene that takes nothing back owes nothing, so free look is what it was (`tools/touch_look.py`, Black Tuesday and Modern Warfare 2's S.S.D.D.). On the Flip 2 at 60 frames a second, the setting at 13 degrees a centimetre, swipes of real touches (400 pixels are 36.7 degrees), the vehicle at rest but for the last row:

| Swipe on the look area | Asked | `911af569` (speed on the stick) | Owed to the stick |
|---|---|---|---|
| 400 px left in 0.1 s | 36.7° | 4.6° | 36.6° |
| 400 px left over 2 s | 36.7° | 83.9° | 36.7° |
| 800 px right in 0.3 s | 73.3° | 13.6° | 73.2° |
| 200 px up in 0.3 s | 18.3° | 4.1° | 18.1° (the vehicle then levels itself) |
| 91 px left in 0.2 s | 8.3° | 6.9° | 9.7° |
| 400 px right in 0.3 s, the left stick held forward | 36.7° | 1.6° | 38.1° |

The vehicle turns at its own rate, 33 degrees a second at most: the flick of 36.7 degrees is nine tenths done 2.1 s after it. The published build (`39501d61`, a finger's turn an angle only) turned it 0.0 degrees in each of these swipes, the view twitching by up to six degrees and coming back. A controller's right stick steers it as before: the Flip's own, 76% to the right for a second with the vehicle at rest, turned it 30.9 degrees with this build and with `911af569`, and its triggers and buttons did nothing there either, as the script says. On Windows the mouse's angle is owed the same way, with `MW2_TOUCH_LOOK=1` or without: 40.0 degrees asked turned 40.0 in 0.1 s, 0.7 s, 2 s and 4 s, 80.1 turned 80.0, 10.0 turned 12.3 to 12.4 and 3.0 turned 3.7 to 3.8 (a small turn overshoots: the vehicle answers the stick a sixth of a second late). To reach the scene: `MW2_CONSOLE="24:set ui_autoContinue 1;25:devmap sp_ny_harbor"` with `MW2_INPUT_SCRIPT=8:start,11:start,14:start,17:start,20:start,50:a,55:a,60:a`; the grate is cut open without the player (a scripted minute) and the vehicle is the player's from about two minutes into the run (`devmap ny_harbor`, without the `sp_`, loads a dark level that never begins). Not tried: the gyroscope in the vehicle, which comes by the same path as a finger.

**The mine at the ride's end (2 December 2026).** The ride ends beside a passing submarine with "Press and hold X to plant the explosives", and tries by touch with blind swipes never saw that hint (the objective's marker no nearer than 22 m). Nothing was wrong with X. The level's script (`monitor_submine_plant` in `ny_harbor_code_sdv.gsc`) has no trigger there but a box: twenty times a second it takes the vehicle's left light (`tag_light_l`) in the frame of `level.mine_sub_target`, a point it links to the submarine 12 units from the mine's model (the objective's marker and its metres are on that point), and the hint is up while the light is no more than 360 units behind the point and 120 ahead of it along the submarine's heading, 0 to 360 to its right, and within 72 above or below (inches: 9.1 m, 3.0 m, 9.1 m, 1.8 m), with the vehicle's nose within 45 degrees of the submarine's heading and within 30 of level. Use (`usebuttonpressed`, X) is read only inside the box, and the first 0.05 s frame that has it down starts the plant: nothing need be held, whatever the hint says. There is no timer either: the level is failed ("You failed to disable the submarine.", `monitor_mineplant_fail`) when the submarine comes to the end of its path, 39.8 s after the chase begins (`sdvs_chase_sub`, Sandman's "Okay, go!"), and the checkpoint made at that moment comes back by itself. The chase begins with the vehicle 29 m behind the point, 11 m to its right and 5.3 m below it; the submarine goes 141 units a second and the vehicle may go 285, which the script brings down to the submarine's own as the vehicle comes alongside (`monitor_player_and_russian_sub`).

On the Flip 2 (`394b9ff1`; `MW2_CONSOLE="22:set start plant_mine_on_sub;23:set ui_autoContinue 1;25:devmap sp_ny_harbor"`, the level's start point that puts the vehicle where the squad waits for the submarine), every touch a real one on the panel: a test mod (a `scripts/sp` script, [mods.md](mods.md)) drew the script's own figures on the screen, Modern Warfare 3 having no `Com_Printf` for `viewpos` to answer through, and a script on the PC steered by them, the on-screen left stick held forward and some twenty swipes on the look area. Three runs of three were in the box some 19 s into the chase; the game's hint came up in the very frame the mod's copy of the test turned true (the light 358 and 360 units behind the point, and 366 and 367 the frame before, with no hint), and the on-screen X planted the mine, held 0.7 s twice and 83 ms once. The same touches played back with no mod in the game, X pressed when the hint was seen on the screen, planted it in both of two runs. The game then plays the submarine's surfacing by itself, the player stands on its deck some 53 s after the plant, and the on-screen Fire emptied a magazine there (30 rounds, the reserve from 360 to 330). Left to itself the chase failed at 39.8 s and began again. Not shown: the ride between the tunnel and the submarine (the contact mines) by touch, and a person's thumbs doing by eye what the script did by numbers.

**The system's guess, and the lift.** In that measurement a flick (2 cm in 0.06 s) turned the view 21.7 to 28.6 degrees for 26.0, and ten swipes there and back left it 0.1 to 4.1 degrees aside. The view had turned by exactly what the app was told (the log's movements and the view's angles agree); what the app was told was not the swipe: the last movement Android reports need not be where the finger stopped (it resamples a touch between frames, and a quick swipe ends between two of them). The position the finger came up at is now counted too (`TouchOverlayView.release`), so a swipe turns the view from where it went down to where it came up. Measured again with this build (27 November 2026, 60 frames a second): in Call of Duty 4's The Bog the flicks turned 26.04 and 26.04 degrees for 26.04 asked on the Thor and 25.96 and 25.96 for 25.96 on the Flip, the swipes over 0.3 s as much, and ten there and back left the view 0.000 aside on both; every other step of the run turned what it asked to the hundredth. The same on the Flip in Call of Duty 4's Crash, Modern Warfare 3's Dome and Modern Warfare 2's Rust (flicks 25.96, nothing left over; aiming at 50% turned 9.50, 9.09 and 9.50 for 12.98 asked, the sights' zoom 0.732, 0.7004 and 0.732), and in Advanced Warfare's campaign on the Thor (2 cm slow, brisk and as a flick 26.04 each; the Fire drag 24.5 left and 12.2 down). That campaign was measured on Bio Lab (`devmap lab`): the opening of Induction, the visual QA scenario's level, is the drop pod, whose view the player does not turn, and the log shows the view's angles not changing there at all. The wait from the screen's report to the view was 18 to 31 ms in all of these.

**Latency.** From the moment the screen reported a movement to the frame's view having it (`waited` in the log), averaged over each swipe: 18 to 32 ms at 60 frames a second and 30 to 48 at 30, which is the wait for the title's next frame and little more; that frame was on the Flip's screen 32 ms after it was finished (the run's own report). Before, a movement reached the view over several frames, through the smoothing and the title's acceleration; how many was not measured.

The measure is repeatable: `python tools/touch_look.py --device <serial> --apks <folder> --out <folder> cod4-campaign [--fps 30]` plays a visual QA scenario to where the level is in play with `MW2_TRACE_LOOK=1`, swipes with `adb shell input` and prints what the view did.

**Inverting (`LookInvert.kt`).** Settings → Controls and the game's menu have **Invert looking left and right** and **Invert looking up and down**; each flips that axis for a finger on the look area and for the gyroscope. The app signs the degrees before the runtime takes them (to the right and downwards are positive; `nativeLookSettings` has no invert), so the angles written into the view (`mouse_look.cpp`) are the player's. The titles' own Invert option (`input_invertPitch`, `profile_toggleInvertedPitch`; Modern Warfare 2 and 3, Call of Duty 4, Advanced Warfare, Black Ops III have it for up and down and none for left and right) acts on a controller's stick only, never on these angles; so a third switch, **Controller: invert the right stick left and right** (`GamepadInput.invertRightX`), is the app's, off to begin with, and up and down on a controller is left to the game's option (the setting's hint says so, so it is not inverted twice). The one switch of older versions (`lookInvert`) is read as Invert up and down until the new one is set. `python tools/invert_look.py --device <serial> --apks <folder> --out <folder> cod4-campaign` plays each setting on a phone and checks the `look:` lines turn the way the switches say.

The gyroscope has a switch of its own besides, **Gyroscope: invert looking left and right** (`Prefs.invertGyroHorizontal`, saved as `gyroInvertX`; `LookInvert.forGyroscope`, `forGyroscopeIn`): the gyroscope turns by the two switches above and then by this one, left and right only, and a finger turns by the two above alone (`overlay.lookInvert = prefs.lookInvert`, `gyro.invert = prefs.gyroInvert`, in `GameActivity.applyLook`). With Invert looking left and right on as well the two cancel for the gyroscope and a finger is inverted. It is for a console whose gyroscope turns the view the wrong way sideways with up and down right, which a Retroid Pocket Flip 2 did in its owner's hands (the entry above on the gyroscope has what its sensors said at rest). An older version's settings never have it on.

### Aim when firing (touch)
Asked for by a player who plays with touch only and has two thumbs for four jobs: **Settings → Controls** (and **Menu → Touch look and gyroscope** in a game) has **Aim when firing (touch)**, off to begin with. It is the on-screen Fire button only (`TouchOverlayView`, rules in `AimWhenFiring.kt`, `AimWhenFiringTest`); a physical controller, the tap on the look area and the Aim button itself are as they were.

- **Fire down**: the left trigger (Aim) is held at once, and the right trigger (Fire) **Aim before the shot** later: 200 ms to begin with, 0 to 500 in steps of 50. The Aim button lights while Fire holds it.
- **Fire up**: both let go together. A tap shorter than the delay still shoots: the right trigger comes at the delay and is held for at least 70 ms (two frames of a title at 30 a second, so the title's own poll sees it), and then both go up. Fire pressed again while that is still held keeps the sights and fires at once.
- **Aim already held or toggled on** when Fire goes down (Aim is a toggle in the default layout): nothing is added. Fire is the right trigger at once, as without the setting, and the sights stay the player's: pulling Aim off while Fire is down ends the aim and not the shot, and the Aim toggle, if it was on, is still on when Fire comes up.
- **Looking while firing** is as it was: the finger on Fire that is dragged more than 8 dp turns the view (and the sight's slower turn rate follows the left trigger, which is now held). Fire as a toggle (a layout from the editor) holds from one tap to the next in the same way.
- **Hip fire** is gone while the setting is on: Fire always aims. At close range turn it off in the menu (one row) or set the delay to 0, which fires as the sights start up. **Sniper rifles** are the reason for the delay setting: their scope takes longer than a rifle's sights, and the default shot leaves while it is still coming up; give them 300 to 400 ms, or hold Aim yourself, which Fire then leaves alone. Nothing here knows the weapon.

**How long the sights take, measured.** In Call of Duty 4's campaign (The Bog, the M4 with the holographic sight, the Retroid Pocket Flip 2, 30 frames a second): the game's poll sees the left trigger 10 to 25 ms after the finger and the sight's zoom factor starts to fall some 100 ms after that, reaching its value (0.5713) at about 240 ms after the trigger (1.0, 0.99, 0.84, 0.70, 0.58, 0.57 at 91, 118, 156, 185, 223 and 256 ms after the finger). So a shot 150 ms after the trigger leaves with the zoom about half the way and one at 200 ms with it 96% of the way. The other titles were not measured: they get the same setting and the same default, and the zoom factor in `MW2_TRACE_LOOK=1`'s `look:` lines is how to measure them.

**First shot, measured** (`tools/aim_fire.py`, the same phone and scene, the default 200 ms, 27 November 2026): with Fire held the game's poll saw the left trigger 14 and 24 ms after the finger and the right trigger 214 and 223 ms after it (201 and 199 ms after the left one; a frame is 33 ms), and let go of both together 3 and 20 ms after the finger came up. A tap of 40 ms: left trigger at 24 ms, right at 224, both let go at 291 (the shot held 67 ms). With Aim already toggled on: the right trigger at 8 ms, the left one never changed and was still held when Fire came up. With the setting off: the right trigger alone at 18 to 24 ms. A picture with Fire held shows the holographic sight up, the muzzle flash and both the Aim and the Fire button lit (`hold-on.png` in the run's folder).

`python tools/aim_fire.py --device <serial> --apks <folder> --out <folder> cod4-campaign [--fps 30]` plays the scenario to where the level is in play and puts a finger on Fire with `adb shell input`: held, tapped (30 ms), with Aim toggled on first, and dragged, then the same with the setting off. It sets three records on the phone's uptime clock side by side: the debug build's `TouchTrigger` line in logcat (when the finger came down and up), the game's `trigger: lt … rt … at … ms` line in `game.log` (what its poll saw, runtime/android/input.cpp, with `MW2_TRACE_LOOK=1`) and the `look:` lines' zoom factor and time. Exit 1 when an order or a time is wrong.

### The movement stick: floating, and auto-sprint (`MoveStick.kt`)
Asked for by the same player and by issue 1 of the aw-recomp repository: two switches, both off to begin with, in **Settings → Controls** and in a game **Menu → Touch look and gyroscope** (`Prefs.floatingStick`, `Prefs.autoSprint`). The right half of the screen is already a swipe-to-look area, so the "dynamic stick" of Call of Duty: Mobile that they mean is the movement stick on the left, and it is that one that floats.

- **Floating movement stick.** A finger that comes down on the movement stick's side of the screen (the half its resting place is in) where no button is takes the stick, and the stick is put down under it: the base is drawn there, the knob follows the thumb, and the push is measured from where the thumb came down (`MoveStick.deflection`), out to the stick's own radius (75 dp in the default layout) and no further, as a fixed stick's is. The base stays where it was put and is not drawn while no finger is on it; the stick's own place is not a place any more while the switch is on, so a thumb anywhere on the left finds it. A button under the thumb is still the button (the D-pad, Run, Aim, LB, and in **Edit controls** the stick is drawn and moved as ever); a second finger on that side while the first has the stick does nothing. Lifting the thumb puts everything back to the centre.
- **Auto-sprint.** While the movement stick is pushed to 90% of its radius or more, a third of a second later the game's sprint, the left stick's click, is pressed for the player; pulled back below 70% (or the thumb lifted) it is let go. A thumb that wobbles between 70 and 100% neither starts nor stops it, and a flick across the pad shorter than the delay does nothing (`AutoSprint`, `MoveStickTest`). The Run button (L3) still works by hand, and lights while the stick is holding it. It is held, not tapped: the titles end a sprint themselves when the player stops, fires or aims, and the click held down is what a thumb on the real stick does; whether a title would rather have a tap (a toggle in a title's own options) was not tried in each.

`python tools/move_stick.py --device <serial> --apks <folder> --out <folder> cod4-campaign` puts a finger on the glass with `adb shell input motionevent` (down, move, up, so that it can stay still and come back) and sets the debug build's `TouchStick` line in logcat (where the stick was put down), the game's `stick: lx … ly … l3 … at … ms` lines (the left stick's push as the game's poll saw it and the click of the stick, `MW2_TRACE_LOOK=1`) and pictures side by side; and the same touches with both switches off.

**Measured** (`tools/move_stick.py`, the Retroid Pocket Flip 2, Call of Duty 4's campaign, 30 frames a second, 27 November 2026): a thumb put down at pixel (384, 594) and another at (633, 486) made two bases there, to the pixel, and the pad's stick stayed at the centre while still; pushed half a radius to the right it read 0.50. Pushed past the edge and held, the stick read 1.0 at 454 ms and sprint was pressed 299 ms later (300 asked); pulled back to 0.40 it was let go, and the thumb coming up put the stick back to 0. The edge held for 100 ms pressed nothing. With both switches off the same touches put down no stick, moved nothing and pressed nothing (outside the buttons the left half of the screen is not a control). A picture with a thumb down shows the base under it with the knob pushed to one side.


### The menu over the game (`GameMenu.kt`)
One panel of the app's own in every title (Modern Warfare 2, Modern Warfare 3, Call of Duty 4, Advanced Warfare, campaign and multiplayer), at the left of the picture with the game running beside it, so a setting is seen as it changes. It is not the title's pause menu: those are four menu systems in the games' fastfiles.

- **Opening it**: the **Menu** button at the top right, the back key or gesture, or **Select and Start together** on a controller (either order; the second of the two is not passed to the game). The D-pad or left stick chooses a row, left and right change its value, A takes it, B goes back, Start closes it. By touch: a row, or the arrows beside its value. While it is up the game sees no pad input.
- **Graphics**, each written to the same `Prefs` the launcher's Settings show, the preset first:

  | Row | How the running game takes it | |
  |---|---|---|
  | Preset | the preset's frame-rate limit, sun shadows and resolution scale at once, as the rows below; its render multiplier and dynamic resolution at the next start (and, on a Mali, its resolution scale, which is the scene's size there). The page is shown again with the preset's values, and the preset's line under it | live, but for the two marked rows |
  | Sharpening, Fill the screen | Sharpening is `vk::sharpen::Set`; the surface is given another size (`SurfaceHolder.setFixedSize`), the presenter makes its swapchain again; the title's own frame is untouched | live |
  | Resolution scale | off a Mali, as the row above (the surface's size). On a Mali the row sizes the 3D scene (`ResolutionScale.sceneOptions`, [Resolution scale on a Mali](#resolution-scale-on-a-mali-it-sizes-the-3d-scene)), which the runtime takes where the game starts | live off a Mali; marked `*`, the next start, on a Mali |
  | Frame-rate limit | Auto (`adaptive::PlayerSetLimit(0)`: from the screen's rate, and under it what the device keeps, [above](#what-a-device-is-given-and-what-it-is-measured-for)) or a number, which stays. `frame_rate::SetLimit`: the pacing follows at the next present (`d3d_hooks.cpp`, `Pace`), the surface votes again for the display's rate and the window asks for the mode; back on the console's 60 the title's `com_maxfps` and `r_vsync` are reset to its own | live |
  | Sun shadows | `sm_enable` at the next present (`live::SetSunShadows`); Auto is what the frames are measured to have room for (`adaptive.h`), asked again at every present | live |
  | Depth of field | where the title has the row (`Title.hasDepthOfFieldSwitch`: Advanced Warfare): `r_dof_enable` at the next present (`live::SetDepthOfField`) | live |
  | Field of view | Modern Warfare 3's multiplayer and Advanced Warfare: `MW2_FOV`'s scale (`live::SetFieldOfView`), which a spawn does not undo; the others: the title's `cg_fov` | live |
  | Detail at distance | Modern Warfare 2's disc version only (`live::SetDetailBias`) | live |
  | Texture memory | the texture cache's budget (`android::perf::SetTextureBudgetMB`) | live |
  | Performance counter | the overlay's view | live |
  | Render multiplier, Dynamic resolution, Smooth edges | `MW2_SCALE`, `MW2_SCENE_DYNAMIC` with `MW2_SCENE` or `MW2_SCENE_SHARE`, and `MW2_NO_MSAA` size the renderer's targets and the title's scene when they start | marked `*`: the next start |
  | Graphics driver | the phone's own or the app's (and an imported one while it is the one in use); a process opens its driver once. Only where the build carries a driver for the chip | marked `*`: the next start |

- **The rest**: On-screen controls and Physical controllers (on or off), Edit controls, the multiplayer's invitations, bots (`bots <n>`) and Modern Warfare 2's stat cheats, and Quit, which asks on a page of its own.
- **One settings file for two processes** (`Prefs.kt`): the launcher and the game are separate processes and both write the `mw2` preferences. A process reads a preference file once and afterwards writes its own copy whole, so a choice made in the game (the on-screen controls hidden) was undone by the launcher's next write, and came back at the next start. The file is now opened with `MODE_MULTI_PROCESS` at every use, which reads it again when the other process has written it, and the game waits for its writes to reach the file before its process is killed (`Prefs.flush`).
- **`nativeApplyOption(key, value)`** (`runtime/android/jni.cpp`, `runtime/live_options.h`) is the one call behind the live rows; it returns false for a switch that is read once at the start of a run. The environment is never written under a running title.

### The Console box (`ConsoleBox.kt`, `GameActivity.showConsoleDialog`)
The performance card's **[⚡ CMD]** opens a box with one line to type a console command in, **Run**, and a row of entries that fill the line. It used to give every title the same eight; Black Ops III and Advanced Warfare ignored two of them, and eight players asked why "the cmd commands don't work" (Discord C0301, Simón, Black Void, Juzzy1FLH, Utzimo_00, King Ragnar, C0305, Lusbel and others). `ConsoleBox.chips(game, multiplayer)` now offers only the entries a Windows run saw take effect (below), and the example line under the box (`console_hint`, in the 13 languages) names `god` and `give all` only where those are entries (`console_hint_no_cheats` otherwise); neither line names `cg_drawFPS 1` any more, since World at War, Modern Warfare 3, Advanced Warfare and Ghosts draw no counter. Nothing else changes: an entry that stays is the same entry, and any command can still be typed.

**How it was measured.** One Windows run per title and mode (a small throwaway harness, not in the repo: the game's own executable, `MW2_INPUT_LIVE` sending each entry as `!command`, a screenshot after each, `MW2_ENGINE_LOG`), each in a level started the way a player starts it: `map <name>` or the title's own menus, never `devmap` (campaigns: `map bog_b`, `af_caves`, `sp_ny_manhattan`, `mak`/`pel1a`, `cuba`, `seoul`, Ghosts through its menus; multiplayer: System Link, Create Game, Start, team and class; Zombies: the title's own Zombies start). "Took effect" is what the picture, the on-screen message (`godmode ON`, `ufomode ON`) or the log showed; the entries were sent in the box's order.

| Title, mode | `cg_fov 85`/`65` | `cg_drawFPS 1` | `cg_drawGun 0` | `r_fullbright 1` | `god` | `give all` | `ufo` | The box shows | Seen on a phone (AYN Thor, 4 Dec 2026) |
|---|---|---|---|---|---|---|---|---|---|
| Modern Warfare 2, campaign (`map af_caves`) | took effect (view widens) | counter drawn | gun gone | flat bright | `godmode ON` in the log | no error; no HUD change seen | `ufomode ON` | all eight | all eight offered; fov, FPS, god (log `godmode ON`), ufo (log `ufomode ON`), full bright and hide gun took effect; give all: no error, no change seen |
| Modern Warfare 2, multiplayer (`mp_rust`, System Link) | took effect | counter drawn | gun gone | flat bright | on-screen **"Unknown cmd god"** | **"Unknown cmd give"** | no text, no movement | no god, give, ufo | offered fov, FPS, full bright, hide gun; all four took effect; no god/give/ufo, as designed |
| Modern Warfare 3, campaign (`sp_ny_manhattan`) | took effect | **nothing drawn** | gun gone | flat bright | no message; health fell | nothing | no message | no counter, no cheats | offered fov, full bright, hide gun; all took effect (no FPS entry) |
| Modern Warfare 3, multiplayer (System Link) | took effect | **nothing drawn** | gun gone | flat bright | no message | nothing | nothing | no counter, no cheats | offered fov, full bright, hide gun; all took effect |
| Call of Duty 4, campaign (`map bog_b`) | took effect | counter drawn | gun gone | flat bright | `godmode ON` | HUD weapon icons | `ufomode ON` | all eight | all eight took effect (god: log `godmode ON` only, no on-screen print) |
| Call of Duty 4, multiplayer (`mp_crash`, System Link) | took effect | counter drawn | gun gone | flat bright | on-screen `godmode ON` | ammo 2700 | on-screen `ufomode ON` | all eight | all eight took effect (`godmode ON`, `ufomode ON` on screen, ammo 2700) |
| Advanced Warfare, campaign (`seoul`) | opening drop only: a scripted scene, nothing judged | | | | | | | as the multiplayer | not reached |
| Advanced Warfare, multiplayer (System Link; needs the link up: `MW2_NET_LINK=1`) | took effect | **nothing drawn** | gun gone | **no change** | nothing | nothing | nothing | no counter, no full bright, no cheats | offered fov and hide gun, both took effect; typed `god` and `r_fullbright 1` did nothing |
| Ghosts, campaign (the title's menus, first level) | took effect | **nothing drawn** | no weapon in hand to hide | **no change** | nothing | nothing | nothing, with or without `sv_cheats 1` | field of view only | offered fov only, took effect; typed `r_fullbright 1` and `cg_drawFPS 1` did nothing |
| Black Ops III, Zombies (Shadows of Evil, started from Play, the opening film skipped with A) | **no change** (the picture did not move) | "60fps" drawn over the picture | **fatal: "dvar cheat protected" ends the game** | not reached (the run ended at `cg_drawGun`) | no message, points and weapon unchanged | nothing | the player walked, no flight | counter only | offered Show FPS only, no example line (English and Arabic); counter drawn; typed `r_fullbright 1`: fatal "dvar cheat protected", back to the menu |
| World at War, campaign (`mak`, `pel1a`) | took effect | **nothing drawn** | gun gone | flat bright | `godmode ON` (`mak`) | | `ufomode ON` | all but the counter | all seven took effect |
| World at War, Zombies (`map nazi_zombie_prototype`, `devmap`) | took effect | **nothing drawn** | not clear | flat bright | `godmode ON` | | `ufomode ON` | all but the counter | all seven took effect (God mode and Fly toggle: a second tap says OFF) |
| World at War, multiplayer (`mp_dome`) | took effect | **nothing drawn** | gun gone | flat bright | no text seen | ammo on the HUD | `ufomode ON` | all but the counter | all seven took effect |
| Black Ops, campaign (`map cuba`) | took effect | counter drawn ("60") | gun gone | scene goes black | `godmode ON` | ammo 30/1023 | `ufomode ON` | all but full bright | all eight took effect when offered; full bright turns the scene black (now hidden) |
| Black Ops, Zombies (`devmap zombie_theater`) | took effect | counter drawn | gun gone | scene goes black | `godmode ON` | ammo 8/80 | `ufomode ON` | all but full bright | all eight took effect when offered; full bright turns the scene black (now hidden) |
| Black Ops, multiplayer (System Link, Array) | took effect | counter drawn | **fatal: "cg_drawGun is cheat protected" ends the game** | **fatal: "r_fullbright is cheat protected" ends the game** | **"Cheats are not enabled on this server."** | the same | the same | field of view and counter only | offered fov and FPS only; both took effect; hide gun and full bright not offered |

- **Seen on a phone (AYN Thor, Adreno 740, 4 December 2026, android `94e602ae`, level started by typing `map ...` into the box or through the title's own menus, `MW2_ENGINE_LOG=1` for the log lines):** the last column. Modern Warfare 2 and 3, Call of Duty 4, World at War, Black Ops, Advanced Warfare's multiplayer, Ghosts' campaign and Black Ops III's Zombies were run; each box was also opened in Arabic (right to left; the example line, "cg_fov 85" in the middle of the Arabic text, fits and reads right to left, and Black Ops III's empty one leaves the field empty). Every entry the box offers took effect on the phone as on Windows, but two things a player may take for "does nothing": God mode and Fly are toggles (the second tap prints `godmode OFF`/`ufomode OFF`), and Call of Duty 4's and Modern Warfare 2's campaign print `godmode ON` to the log only (no on-screen text; Modern Warfare 2's `give all` changed nothing visible, as on Windows). Black Ops' full bright turns the scene black there too, so it is no longer offered. Black Ops III's `r_fullbright 1`, typed into its Zombies, is fatal ("dvar cheat protected", the game ends), so it stays hidden. Not reached on a phone: Advanced Warfare's campaign past its opening drop, Ghosts' and Black Ops III's multiplayer matches (the boxes of both executables were opened).
- **The table corrects the first version of this section**, which read the executables' strings and assumed a level started with `map` has cheats off. Measured: Modern Warfare 2's campaign, Call of Duty 4, World at War and Black Ops' campaign and Zombies take `god`, `give all` and `ufo` without `sv_cheats 1`. Black Ops' multiplayer is the only title that answered with the cheat guard.
- **Cheats are not turned on from the box.** Where a cheat entry works it works as the title leaves things; where a title refuses it, it is Black Ops' multiplayer (a System Link match: no cheat belongs in a match another player can join, and `r_fullbright`/`cg_drawGun` there are cheat protected as fatal errors, not as refusals), so its entries are hidden. Nothing was found to make turning cheats on worthwhile or safe elsewhere: `sv_cheats 1` in Ghosts did not make `ufo` fly (below), and whether the cheat flag costs a campaign its achievements or saves was not examined.
- **Ghosts' `ufo` after `sv_cheats 1`** (docs/GHOSTS-BRINGUP.md says `sv_cheats 1` then `ufo` flies): run in the first level, started through the menus. `ufo` alone, then looking down and walking 2.5 s: the view did not move. `sv_cheats 1`, `ufo`, the same walk: the player walked a few steps along the ground; the camera did not leave it, and no `ufomode ON` or any other text came up. `god`, `give all` and `noclip` after `sv_cheats 1` showed nothing either. So the sentence in GHOSTS-BRINGUP.md is not borne out by a run; not seen on a phone.
- **The field of view entries last until the next spawn** in Modern Warfare 3's and Advanced Warfare's multiplayers, in Ghosts' and in Black Ops (`GameActivity.fovIsRuntimes`: their scripts put `cg_fov` back); the **Field of view** row of the game's menu is the lasting setting there.
- **Not checked:** Black Ops III's `r_fullbright` and its multiplayer, Advanced Warfare's campaign past its opening drop, Ghosts' multiplayer, World at War's `give all` in the campaign and `god` in its multiplayer (no text), that `give all` gives every weapon (only that the HUD showed ammo or icons), Modern Warfare 2 title update 6's executables, anything on a phone. Black Ops III's box has no example line (`ConsoleBox.hint` is 0 there: it takes neither `god`/`give all` nor `cg_fov`).

### Achievements (`Achievements.kt`, `AchievementToast.kt`, `AchievementChime.kt`, `AchievementsActivity.kt`)
The runtime records what the title earns in the game folder's `achievements/` (`<TitleID>.toml`, `names.toml`, `<id>.png`: the rexglue/PortZone files, runtime/achievements.h); the app reads and shows them.

- **The popup**: the runtime calls `GameActivity.onAchievement(id, name, gamerscore)` (`android::Achievement`), the app draws the box (icon, "Achievement unlocked", the gamerscore, the name) with Android's own text layout on a single worker thread (`AchievementToast.compose`; in a right-to-left language the whole box is turned over) and hands the pixels back through `NativeBridge.nativeShowToast`; the presenter lays it over the top of the game's picture for four seconds, scaled to a twelfth of its height (`runtime/toast.h`). The name and icon are read from `names.toml` in the app's language, else the runtime's. The texts of every language the app has come from `strings_achievements.xml`; the console had no Arabic, Indonesian or Turkish achievement texts, so there the names are English under an Arabic, Indonesian or Turkish header.
- **The chime** (`AchievementChime.samples`): two soft sine notes with a little of their second partial, 0.6 s, made by the app and played through `AudioTrack`. It is no recording.
- **Settings, Graphics tab**: *Achievement popups* and *Achievement sound*, each on by default. Turning the popups off hides only the box: the unlock is recorded either way. The sound plays with the popup off, too.
- **The Achievements screen** (the launcher's entry beside Settings and Log; the game menu's page of the same name): the header says "N of M · X of Y G"; each row has the icon, the name, what it asks, its gamerscore and when it was earned; earned ones come first, the newest first, then the rest in the game's order, dimmed. A secret one (no `SHOW_UNACHIEVED` flag in `names.toml`) is "Secret achievement" with no icon until it is earned. Before `names.toml` exists (it is written when the game starts) the screen says to start the game once. The reader takes both forms of the unlock file PortZone reads (`[unlocked.<id>]` with a `filetime`, and the older `unlocked = [ids]`).
- **Testing**: a debug build's `options.txt` may say `MW2_ACH_TEST=<id>@<seconds>,...`, which gives those ids at those seconds of a run (`runtime/android/jni.cpp`), for trying the popup, the chime and the screen without a title that unlocks. `AchievementsTest` (the TOML reader, ordering, secrets, languages) and `AchievementToastTest` (Robolectric's native graphics: long names, Arabic, a mirrored box, the chime) run with `gradlew :app:testMw2Tu0DebugUnitTest`.

### Physical Gamepads
- Bluetooth and USB gamepads (Xbox, DualShock/DualSense, Razer Kishi, Backbone) are supported.
- Enable or disable hardware gamepads in **Settings** to avoid phantom inputs from misreported phone sensor devices.
- A button pressed and let go on a pad between two of the title's reads is handed to it for one read, as a touch's is (A tap shorter than a frame, above).

---

## 6. Custom Vulkan Drivers (Turnip & libadrenotools)

For devices with Qualcomm Adreno GPUs, Mesa **Turnip** drivers offer substantial performance and correctness advantages over outdated OEM vendor drivers. The runtime unpacks a driver into the app's private storage and loads it using `libadrenotools` in a dedicated linker namespace.

A player does not have to know any of this: the app chooses a driver for the phone's chip, proves it draws, and goes to the next when it does not.

### How the app chooses a driver (`DriverAuto.kt`, `DriverCatalog.kt`)

On the first start, and again whenever the app, the catalog, the system's build or the chip's name changes (and not at every start), the launcher:

1. reads the chip from the OpenGL ES driver's strings (`DeviceInfo.gpu`: "Adreno (TM) 740", "Mali-G715", "Xclipse 940"), which does not open the Vulkan driver that may be the trouble;
2. ranks what the catalog has for that chip and Android version: a driver a report calls good for this chip and game first, then by rank; one a report calls broken for them, and one that has failed on this phone, are left out. The phone's own driver is in the list with the rank the catalog gives it for the chip;
3. makes the best one ready: the copy the app carries (Turnip v27.0.0-R2 and the project's API 29 build), or a download, which on mobile data is asked for first, the next choice serving meanwhile;
4. **proves it** with the self-test below, and selects the first that passes. One that fails is written down (`driver:` lines in the log, and Settings → Graphics driver shows "Failed on this phone: ...") and the next is tried, down to the phone's own. A test that says nothing of the driver (its process was ended from outside, or was gone before it opened the driver: [below](#a-test-that-was-ended-from-outside-is-not-a-verdict)) is not a failure: it is made once more at once, and if that says nothing either the driver stays the choice, untested, the ones ranked after it are not tried in its place, and it is tested again at the next start.

**A player's own choice is kept, and never switched without them.** Whoever picks a driver in Settings → Graphics driver (the phone's own included) keeps it through updates; it is tested once and they are told if it fails. **Going back** is that screen: pick any driver listed, or **The phone's own driver**.

**A player's choice that does not run the game is put to them once** (`DriverRescue.kt`). At the launcher's next start after either of these, a dialog names the driver, says what happened and names the driver recommended for the phone (the catalog's best for the chip and game, the player's left out):

- the catalog calls the chosen driver broken for this chip and game (`DriverCatalog.brokenHere`: Qualcomm's V@0800.71 on an Adreno 8xx in Advanced Warfare, from a player's Snapdragon 8 Elite whose every start crashed in `libllvm-qgl.so`), or
- the last two runs on it in a row crashed inside the driver's files, or ended in a crash before their first frame while start-up was at the driver's steps (`gpu`, `vulkan-library`, `surface`, `vulkan-instance`, `vulkan-surface`, `vulkan-device`, `swapchain`, `pipeline-layout`, `textures`). A run that ended any other way starts the count again.

**Use recommended** writes the player's driver down as failed here, gives the choice back to the app, and the app's pass selects and self-tests the recommended one; the player's driver stays installed and listed. **Keep mine** is remembered for that driver's version (the package's version, or for the phone's own the OpenGL ES line, which names its version): the same version is not asked about again, a new one is. **Log** opens the Log screen over the question. An app-chosen driver is switched without a question at the same two runs, as before, and the player told.

How a run ended is read by the launcher, for every end of the `:game` process Android recorded since it last looked (`ApplicationExitInfo`, Android 11 on), against the driver the run started on and whether it showed a frame (`Prefs.driverRuns`, written by the run): a crash is the driver's when one of the crashing thread's six innermost frames, after the signal handler's own, is in a file named `vulkan.*`, `libvulkan_*`, `libllvm-qgl*`, `libllvm-glnext*`, `libadreno*`, `libgsl.so`, `libGLES_mali*` or `libmali*`, the selected driver's library, or a file under the app's driver folders (`DriverFallback.driverLibraryOf`), in the tombstone (Android 12 on) or else in the runtime's own fault report in that run's part of `game.log`, which also gives the last start-up step. The system's Vulkan loader, `libvulkan.so`, is not a driver. `DriverRescueTest` holds the rules to three players' crashes: the Snapdragon 8 Elite's `libllvm-qgl.so` stack (a driver crash, by the tombstone and by `game.log` alone), a Snapdragon 710's crash at `vulkan-instance` on Android 11 with no tombstone (before the picture), and Advanced Warfare's recompiled code crashing on its Database thread after start-up (not counted). `MW2_DEBUG_CRASH_IN_DRIVER=1` hands the driver a null shader-module description after the device is made, a real crash inside the driver, for checking this on a phone (debug builds: `options.txt`).

On the Retroid Pocket Flip 2 (Adreno 650, Android 13; 28 November 2026, a `.dr` debug build of Modern Warfare 3), with the phone's own driver chosen and `MW2_DEBUG_CRASH_IN_DRIVER=1`: both runs crashed in Qualcomm's `vulkan.adreno.so` (`qglinternal::vkCreateShaderModule`, at `vulkan-device`), the launcher logged "1 of 2" and "2 of 2 in a row", and the second start brought the question with Turnip v27.0.0-R2 recommended. **Log** opened the Log screen over it. **Use recommended** wrote the phone's own driver down as failed, the app's pass self-tested and selected R2 ("passed the test on this phone and is in use"), and the next run, the switch off, was "on Turnip 27.0.0-R2, the app's choice" and its first frames a picture (the intro video). Again from a clean install, **Keep mine** was remembered for that OpenGL ES version, and two more crashes in a row asked nothing.

### The driver catalog (`android/drivers/catalog.json`, `tools/driver_catalog.py`)

One JSON file: for each driver package its name and version, the project that publishes it and the release asset's address, its **SHA-256** and size, the library inside, its licence, the Android API it needs, the chips it is for, a rank, whether the app may choose it by itself (`auto`), and reports: "good" or "broken" for a chip and a game, each with where that is known from (this project's device tests, a player's log). `system` holds the same for phones' own drivers by a piece of their version string. Every app carries the catalog it was built with and asks `https://github.com/yassinsolim/mw3-recomp/releases/download/drivers/driver-catalog.json` for a newer one once a day; a failed fetch keeps what there is. `tools/release/release.py drivers` checks the catalog and prints what would be published; `--upload` publishes that one file (the owner's decision: as of 28 November 2026 the release does not exist and the apps use the catalog they carry).

**Neither the catalog's fetch nor a driver's download waits for a name for long** (`NameLookup.kt`, `DriverFetch.open`). `HttpURLConnection`'s timeouts begin once the name has an address and the system's lookup has none to set: on a Wi-Fi that was joined but carried nothing it ran 40 to 57 seconds (a Retroid Flip 2, 4 December 2026), and the first start after an install, which waits for the choice of a driver (`MainActivity.gateOnDriver`), waited for it, with the catalog's fetch at the head of the pass: the test harness's 40 seconds for the game process ran out before the game was started. The lookup is now made on a thread of its own and given up on after 8 seconds, for the first address and for every hop of a redirect (redirects are followed by hand, at most three, each to HTTPS only: a release asset is served from another host than the one its link is on); the pass asks for the catalog on a thread of its own and waits for it at most 3 seconds (a network that answers does so well inside that, so a start with a network chooses with the newest catalog as before; one that arrives later is used from the next pass, the catalog's version being part of its key); the catalog's file is written whole or not at all; and once a download of a pass has found the network not answering, the downloads after it in that pass are not each made to wait. **What a network that is not there costs the first start:** about 3 s for the catalog and, for the first download the driver ranked first needs, 8 s for the name -- or, where the name is already cached (the system's resolver keeps an answer for a while) and nothing answers behind it, the 20 s connect timeout (`DriverFetch.open`) instead; the downloads after it are skipped for that pass and tried again at the next return to the launcher. The update check, the performance reports and the camouflage packs also look a name up without a bound, on threads of their own that nothing waits for.

`python tools/driver_catalog.py verify` downloads every entry, compares the hash, and looks inside (a `meta.json` naming an AArch64 library with a Vulkan entry point, `minApi` not below what the library's libc symbols need); `inspect <url|zip>` prints what an entry for a new package would say; `check` is the catalog's shape alone. A new driver goes in by a commit with `verify` beside it.

The first entries: for Adreno 6xx and 7xx, Turnip v27.0.0-R2 (StevenMXZ, carried), then the project's own API 29 build (carried), R3, whitebelyash's Stable v2, K11MCH1's v26.0.0 R8 and Weab-chan's CI build; for Adreno 8xx The412Banner's Turnip v27.0.0-20261121 A8xx, carried (`turnip_a8xx.zip`, the same package `DriverStore.bundledAssetFor` unpacks for an 8xx, so the catalog's first choice and the bundled default are one driver; Mesa with the a8xx patches: a player's Snapdragon 8 Elite runs on it and does not draw properly on the project's unpatched build, which is therefore not offered to an 8xx), then R3. By hand only: K11MCH1's a8xx draft, the repackaged Qualcomm 842.6, 805 and 744.19, PanVK for Mali.

**Security rules.** A driver is native code running inside the app, with everything the app may do.

- The app downloads by itself only a package whose SHA-256 is in the catalog, and only from an HTTPS address that is a GitHub release asset (`DriverCatalog.allowedUrl`); a download whose hash is not the catalog's is deleted and that entry never tried again. Redirects are followed only to HTTPS, and nothing over 96 MB is kept.
- A catalog entry that is not whole (no hash, an address from elsewhere, a proprietary driver marked `auto`) is dropped when the catalog is read.
- Qualcomm's own drivers, repackaged by others, are linked to and never carried, rehosted or chosen by the app; they are fetched from their publisher when the player asks for one by name.
- A package the catalog does not know (a file, a link, something shared) is unpacked only after a warning that shows its name, size and SHA-256 and says that nothing vouches for it; then it is self-tested like any other.
- The self-test runs in a process of its own, so a driver that crashes or hangs takes that process and not the app.
- The self-test ends by making a swapchain, as the presenter does, on a window of an `ImageReader` the test's process opens (`MakeSwapchain` in selftest.cpp: the surface, its formats, three images, one taken from it). The report says `drawing=pass` before it, `stage=swapchain` as it starts and `swapchain=pass` or `swapchain=fail:<why>` after it. A driver that draws the test frame and cannot do this shows nothing in a run: PanVK 26.3.1 on the K56 (Mali-G57 r41p0) passed the frame and then failed `vkCreateSwapchainKHR` with -1000072003 (`VK_ERROR_INVALID_EXTERNAL_HANDLE`), as it did for players on a G52, G68, G76 and G77, so the test now fails it with that line and the game is not started on it. The catalog marks it `broken` for Mali-G52 to G77 as well.
- **The swapchain stage never fails the phone's own driver (`DriverSelfTest.settle`).** The test's window is an `ImageReader`'s, not the game's `SurfaceView`, so on some phone it may refuse where the real surface works, and the self-test decides whether a player can start the game at all: a false failure is worse than the bug it looks for. For a custom or catalog driver a swapchain failure (the Vulkan result, or a crash or hang in that stage) fails the driver, as any stage does, and the app falls back or does not offer it. For the phone's own driver that drew the frame right (`drawing=pass`), the same failure is written to the log (`self-test of the phone's own driver [system]: passed; the swapchain stage failed (…), not held against the phone's own driver: the game starts`) and the report (`swapchain=fail:…` and `result=fail:…` stay in `driver-selftest.txt`) and the verdict of the drawing stages stands; the game starts. A driver whose frame itself came out wrong is failed whoever's it is.
- **faux123's PanVK v1.1.9, a candidate to evaluate (not in the catalog).** [faux123/panvk-faux123-driver-rg556](https://github.com/faux123/panvk-faux123-driver-rg556/releases/tag/v1.1.9) (26 November 2026; the same package is in his rp4pro, ace and pixel7 repos): Mesa 26.3.0-devel (`5a07217f`) with the zenithblue panvk-kbase series and 192 of his own patches, MIT. Valhall only: Mali-G57, G77, G610 and G710; not the Bifrost G52 or G76. On the project's K56 (Mali-G57 MC1, r41p0), imported into a test app by hand, it passed the self-test (swapchain stage included) and drew Modern Warfare 3's Black Tuesday (140 s, the graphics chip 61.5 ms a frame at 58% of the scene's width; the phone's own driver was not measured on the same scene). Two Mali-G77 r32p1 players (C0104, C0220) had it pass the self-test and draw. His README says it is verified only on his own devices and that it is not conformant. Not run: any other game, a long run, the phone's own driver on the same scene.
- **PanVK 27.0.0 r10 (JimVulkan, git `58f2c55854`) is `broken` in the catalog for a Mali-G57 and a Mali-G77, and for no other chip.** It passes the self-test (swapchain made) and then draws the game as flat grey with black marks: on the G57 the K56 and Discord C0130 (a grey screen with black dots; C0095 a grid of grey blocks), on the G77 Discord C0251 and waw-recomp #4 (grey streaks on black), with a third player's same report on #4. The build string (`panvk Mesa 27.0.0-devel (git-58f2c55854)`, Vulkan 1.4.363) is the same in every one of those logs, whatever the phone's own driver (r32p1 on the players' phones, r41p0 on the K56); the G77 phones are Dimensity 1200 and 8050 class. A broken driver is left out of the app's own choice and out of the player's list. Not marked: the G610 (Discord C0276: PanVK 27 failed its self-test at `vkCreateDevice`, which the self-test already refuses; a different failure, one log), the G52 and G76 (the self-test fails on descriptor indexing, the same), the G68 (the A35 passed the self-test; nobody has seen it draw) and the G720 (self-tests passed in C0106 and C0123; no picture seen). Black lines with faux123's PanVK (bo3-recomp #2) are another driver and not part of this. Catalogue version 2026120401. Not run on a phone: a G77 player's next log, with the app on this catalogue, should show PanVK 27 gone from the list.

### Importing a driver from anywhere (`DriverActivity.kt`)

Settings → Graphics driver lists the drivers on the phone, each with what is known of it here, and under them the catalog's others for this chip with **Download**. Besides:

- **Import a driver (.zip)**: the system's file picker (Downloads, a card, a cloud folder).
- **Import from a link**: any `https://` address of a driver's zip, for instance a GitHub release asset.
- **From another app**: share a zip or a link to the app ("Import as graphics driver" in the share list of a browser, a file manager or a chat), or open a zip with it.

Whatever way it came, a package whose SHA-256 the catalog knows is taken as that entry; any other gets the warning above. It is then unpacked, self-tested, and selected when it passes (**Use anyway** is there when it does not).

### Mesa variables and diagnostic switches from the game folder's `.env` (`settings::LoadDriverVariables`, `settings::LoadDiagnosticSwitches`, `runtime/main.cpp`)

Turnip reads Mesa's variables (`FD_DEV_FEATURES`, `TU_DEBUG`, `IR3_SHADER_DEBUG`, `MESA_*`; a community PanVK reads `PANVK_*`, `PAN_*` and `BIFROST_*`) from the process's environment, once, as the instance and the device table are made, and an app's process is started by the system, so a player had no way to give it one (since 17 November `MW2_DRIVER_ENV` did it for a run started with `options.txt`, which only a debug build reads). The game's folder can now carry them: a file named `.env` in the game folder (`/sdcard/Android/data/<the app's package>/files/game/.env`, the folder the **Game folder** line of [Game Files](#8-game-files--installation-workflow) names), a line each of `NAME=value`:

```
FD_DEV_FEATURES=enable_tp_ubwc_flag_hint=1
```

- Two kinds of line are taken from this file, and nothing else (every other line is ignored, as is a blank value or a `#` line; a `.env` copied in from a PC build must not change what the player chose in Settings):
  - **The driver's variables**: names that start `FD_`, `TU_`, `IR3_`, `MESA_`, `PANVK_`, `PAN_` or `BIFROST_` (capitals, digits, `_`; the list is `settings::kDriverVariablePrefixes`).
  - **Diagnostic and experiment switches**: the `MW2_` names that start `MW2_TRACE_`, `MW2_PIXEL_`, `MW2_DEBUG_`, `MW2_DUMP_`, `MW2_TIME_` or `MW2_COUNT_`, and exactly `MW2_DUMP`, `MW2_STUTTERS`, `MW2_REPORT`, `MW2_REPORT_SECONDS`, `MW2_ENGINE_LOG`, `MW2_LOG_TIME`, `MW2_LOG_ALL`, `MW2_WATCHDOG`, `MW2_FRAME_LOG`, `MW2_FRAME_LOG_SHADERS`, `MW2_SHADER_STATS`, `MW2_SHADER_IR`, `MW2_VERTEX_TEXELS`, `MW2_KEEP_VERTICES`, `MW2_HOST_ORDER`, `MW2_FINITE_POSITION`, `MW2_ADRENO_BC`, `MW2_FORCE_BC_HW`, `MW2_FORCE_BC_DECOMPRESS`, `MW2_ADRENO6_UBWC`, `MW2_NO_PIPELINE_LIBRARIES`, `MW2_FORCE_PIPELINE_LIBRARIES`, `MW2_FORCE_LEGACY_RENDERING`, `MW2_NO_SHADOW`, `MW2_NO_CULL`, `MW2_NO_DEPTH_TEST`, `MW2_NO_STENCIL_TEST`, `MW2_NO_MERGE`, `MW2_JOIN_SEGMENTS`, `MW2_TIGHT_PASSES`, `MW2_DEPTH_ONLY_STAYS`, `MW2_UNTESTED_PROGRAMS`, `MW2_FRAME_DRAWN`, `MW2_FRAGMENT_READS`, `MW2_STATE_AFTER_BIND`, `MW2_STATE_AT_DRAWS`, `MW2_RELAXED_PIXELS`, `MW2_TEXTURE_PARTS`, `MW2_TEXTURES_AT_BIND`, `MW2_TEXTURES_AHEAD`, `MW2_ONE_PIPELINE_CREATION`, `MW2_PARALLEL_PIPELINES` (`=0` turns a Mali's side-by-side pipeline builds off, [below](#a-first-visit-on-a-mali)), `MW2_POLL_YIELD`, `MW2_SHARE_PROCESSOR`, `MW2_RECORD_THREAD`, `MW2_ONLY_SHADER`, `MW2_SKIP_SHADER` and `MW2_AWAY_KEEP` (the seconds a game with other players in it is kept dark after the screen is lost, shortened for a test of its end: [staying alive in the background](#staying-alive-in-the-background-gameservicekt)) (`settings::IsDiagnosticSwitch`; `MW2_PIXEL_RECORDS` and `MW2_PIXEL_UNIFORMS` of mw3-recomp#38 are in it). **No setting of the app is**: not `MW2_SHADOWS`, `MW2_FPS_LIMIT`, `MW2_SCALE`, `MW2_FOV`, `MW2_NO_MSAA`, `MW2_NO_AUDIO` and the rest of what Settings and the in-game menu give. Those are the app's, set from its preferences before the run starts.
  - A variable or switch the process already has keeps its value, so a switch the app sets itself (`MW2_STUTTERS=1` is one, always) is the app's, whatever the file says. Quotes round a value are taken off.
- They are set before the driver is opened and say so in the log: `settings: the game folder's .env gave the graphics driver FD_DEV_FEATURES=...` and `settings: the game folder's .env gave the run MW2_TRACE_LOOK=1 ...` as the run starts, and (for the driver) `driver: the environment Turnip is opened in holds FD_DEV_FEATURES=...` just before the driver is loaded (every variable of those prefixes the process has, `TU_DEBUG=noubwc` on an Adreno 6xx included). The performance report a player shares has them too, as `driver variables: ...` and `switches from .env: ...` under `this run`. A shared log without that line had none; a switch asked for and missing from it was not taken (it is not on the list, or the app sets it).
- **They reach the imported Mesa driver only** (Turnip; PanVK for the last three prefixes). The phone's own driver (the system's Qualcomm one) does not read them; nor does a self-test, which runs in a process that never reads the file.
- **A name Turnip does not know stops the game.** Mesa logs `Invalid feature "<name>" in FD_DEV_FEATURES` and the process aborts as it picks the GPU (seen on the AYN Thor with `FD_DEV_FEATURES=bogus_feature_ubh=1:enable_tp_ubwc_flag_hint=1`); remove the line to start again. Several features are joined with `:`.
- Changes are read at the start of a run; the game is started again after one.
- The same loader runs on the game folder of every title this app carries. `.env` in the process's current directory is read as well, by `Load`, with every `MW2_` switch (docs/switches.md): on Android that directory is the folder the game folder is in (`Title.home`: the app's `files/` folder, `files/mp/` for Modern Warfare 3's multiplayer). [INFERENCE] from `nativeStart`'s `chdir` and `mw2::Run`; not run on a device. A tip that names a switch outside the list above has to name that file, not the game folder's.
- Writing the file: on Android 11 and later the system's file manager often cannot open another app's `Android/data` folder; `adb shell "echo FD_DEV_FEATURES=enable_tp_ubwc_flag_hint=1 > /sdcard/Android/data/com.mw3.recomp/files/game/.env"` does (the folder is the one **Game folder** names, where the app's `default.xex` is; a game folder chosen elsewhere in Settings has its `.env` in that folder), as does a file manager that has been given that access.

**`FD_DEV_FEATURES=enable_tp_ubwc_flag_hint=1`** (Poco F6 Pro, Snapdragon 8 Gen 2, Adreno 740, HyperOS 3 / Android 16, mw3-recomp#32: a garbled picture in play on the app's Turnip and on the phone's own driver, and the variable fixes it in emulators). The player's log names the same chip as the Thor (Turnip device 0x43050A01, system Qualcomm driver `V@0676.76.1` of November 2025; the Thor's is `V@0676.53` of December 2023). The texture unit's UBWC flag hint is one register that every driver on the GPU writes, and Mesa's table sets it off for this chip id with the comment "Most devices with a740 have blob v6xx which doesn't have this hint set. Match them for better compatibility by default." A phone whose system driver sets it (a newer blob) and Turnip then disagree about the register, which other projects saw as black or flickering frames whenever Android composites on the GPU (BananaNative#164, an Odin 2 Portal). [INFERENCE] That it is what garbles this player's picture is not shown: the Thor has no garble with it off, and the player's picture is garbled on the system's driver as well, which the variable cannot change.

Measured on the Thor, the bundled Turnip 27.0.0-R2, Modern Warfare 3's Black Tuesday (`visualqa` scenario `mw3-campaign`, 170 s, the limit at the display's 120, the street fight from 95 s), a test build with the `.env` line against none:

| 137 s of play, two runs each (first, second) | without | with `enable_tp_ubwc_flag_hint=1` |
|---|---|---|
| frames a second, mean | 118.7, 119.1 | 119.1, 119.3 |
| the 5th percentile of the seconds | 114, 114 | 114, 115 |
| slowest second | 92, 101 | 96, 104 |
| `STUTTER` lines | 149, 66 | 67, 62 |
| longest frame | 95, 150 ms | 136, 67 ms |

The runs of one setting differ from each other by more than the two settings do (149 and 66 stutters without it), so there is no cost to read in these numbers, and no gain either.

Screenshots every 15 s of play in all four runs, looked at as contact sheets, show the same level at the same moments with no block, streak or speckle in either setting (the dark frames are the level's own, in both), and every run's first frames were judged "a picture". That the variable reaches the driver is shown by Mesa itself: with an invented feature name beside the real one, `adb logcat` has `E/MESA: Invalid feature "bogus_feature_ubh" in FD_DEV_FEATURES` from the game's process; with the real name alone there is no such line. The game's own log shows the other end: `settings: the game folder's .env gave the graphics driver FD_DEV_FEATURES=enable_tp_ubwc_flag_hint=1` and `driver: the environment Turnip is opened in holds FD_DEV_FEATURES=enable_tp_ubwc_flag_hint=1`, in both runs with the file and in neither without it. What the register then does on the chip is not read back by anything here.

Not on by default. It costs nothing measurable on the one device that can be measured, but that device cannot show what it is for, and a hint is meant to match the system driver's: [INFERENCE] on a phone whose system driver leaves it off it would be the mismatch, not the cure. It becomes a default (Adreno 740 under Turnip, gated on the system driver's build, which `libGLESv2_adreno.so` names as `V@...`, or on Android 16) when a player whose picture is garbled says it clears it.

### A game that loses the graphics chip (`DeviceLost.kt`, `DriverAuto.afterLostDevice`, `NoteDeviceLost`)

A driver can pass the self-test, draw the menu and lose the Vulkan device at the first 3D frame (a Redmi 12, Mali-G52 MC2, on soulexit's PanVK 1.0.004). The runtime ends the run itself (`EndRunOnLostDevice` in `renderer.cpp`), the process exits with code 0, and Android records no crash, so nothing else could tell the launcher.

- **The run leaves `device-lost.txt`** in the app's files folder just before it ends (`android::driver::NoteDeviceLost`, written durably with `kernel::WriteFileAtomically`): `pid=`, `time=`, `device=`, `driver=`, `opened=` and `fellback=1` where the selected driver had not loaded and the phone's own was in use.
- **The launcher tells the player once**, in the Graphics driver dialog it already shows after a run (`DriverAuto.afterLostDevice`, with Share log on it). For a driver that is not the phone's own (`device_lost_message`) the first paragraph says which driver lost the graphics chip and what to do (pick another driver, or the phone's own, in "Help and settings › Graphics driver": the launcher's menu heading and entry, in that language's own words), so both show before the dialog scrolls on a landscape phone; the reason and that another driver may behave differently follow. For the phone's own driver (`device_lost_message_own`) it says the game closed because the graphics driver lost the graphics chip and that the phone's own was in use. `DeviceLostTest` holds every language to its own `group_help › graphics_driver` labels and to a first paragraph short enough to be seen. Told for each run once (`Prefs.deviceLostTold`).
- **The driver's record changes, its verdict does not.** `Prefs.driverLostDevices` counts the losses by driver, beside `driverVerdicts` and forgotten with them; the log's `driver: this run is on ...` line, the `driver result ...` lines of a report and the driver screen say `good; lost the graphics chip in a game on this phone once` (`DeviceLost.record`). `DriverGate` reads the verdict alone, so the driver still starts and is never switched away for this: a lost device can be a one-off or this app's renderer on a sound driver.
- **The driver's own error file.** soulexit's PanVK writes the GPU jobs that failed to `panvk_errors.txt`, in `/sdcard/Download/` or, where the app cannot write there, in the app's external files folder (`Android/data/<package>/files/`). When the file is in the latter, the shared log has a section with its last 32 KB (`LogSummary.driverErrors`); the section is absent when the file is. A file only in Download is not readable by the app: ask the player for it.
- **Seeing it without a driver that loses the device.** `MW2_DEBUG_LOSE_DEVICE=<seconds>` in the game folder's `.env` loses the device on purpose that many seconds after the renderer is ready (`switches.md`): the Vulkan result the renderer checks is `VK_ERROR_DEVICE_LOST` from then on, in place of the driver's, so the marker, the exit, the message and the count are the real ones, on whichever driver the run is on.

### The self-test (`DriverSelfTest.kt`, `runtime/gpu/vulkan/selftest.cpp`)

In the `:drivertest` process the driver is opened and the device made exactly as a run makes it (`vk::pipeline::CreateDevice`, so a driver refused for want of descriptor indexing is refused here, with the same words), and one 64x64 frame is drawn off screen with shaders built as the renderer's are -- the draw's record found through a draw table at the base vertex and its offset passed on to the pixel stage, a set of 65,536 sampled images, a BC1 texture, alpha test, depth test, blending, a compute pass -- and read back; each pixel checked has to be what it must be. Every step is written to a file as it begins, so a process that died or hung has said where ("the driver crashed at compiling the pipelines"). The shaders ask nothing of a driver that the renderer's do not: until 28 November the test's vertex shader passed `gl_BaseVertex` itself on to the pixel stage and also loaded by it, which no translated shader does, and K11MCH1's Turnip v26.0.0 R7 and R8 crashed compiling exactly that (`ir3_ra`, `_handle_copies`) while running the games; `tests/selftest_shaders_test.cpp` (ctest's `selftest-shaders`) holds the vertex shader to the renderer's form.

**The commands the renderer asks the device for are asked for here too (Discord C0322, 5 December 2026).** The frame is drawn with render passes, so by itself it never calls `vkCmdBeginRendering` or the extended dynamic state commands the renderer draws with when the device has them, and a driver whose `vkGetDeviceProcAddr` does not give them passed the test and was refused by the run ("the device did not give dynamic rendering or dynamic state commands"). After the device is made the test now asks the same nine names the renderer asks, by the same function (`vk::device_commands::Refusal`, `device_commands.h`), and a device that is not on render passes and is not given them fails with `the driver gave no <the commands>, which the renderer needs (the instance asked for Vulkan 1.1 and the device reports 1.3, so it works at 1.1; VK_KHR_dynamic_rendering not enabled, ...)` and a `commands=` line in the report. The cause on the phone was Mesa's rule for those names (`vk_device_get_proc_addr`): a core name (`vkCmdBeginRendering`, from 1.3) only for an instance made for 1.3, an extension's name (`vkCmdBeginRenderingKHR`) only for an extension the device enabled. Android 10's loader answers `vkEnumerateInstanceVersion` with 1.1 for every driver (`frameworks/native/vulkan/libvulkan/api.cpp`, android10-release), the instance was made for what it said, and Mesa built for Android (`android-strict`, its default) lists no `VK_KHR_` extension that Android's CTS allowed after the platform the build is for, `VK_KHR_dynamic_rendering` from Android 13 and the build here for API 29, though every `VK_EXT_` one. A Turnip that reports Vulkan 1.3 was given neither name of `vkCmdBeginRendering` and `vkCmdEndRendering` (the log: "dynamic rendering yes (extension no)"); the seven state commands came by the names of `VK_EXT_extended_dynamic_state`, which is listed ("extended dynamic state yes (extension yes)"). The instance is now made for 1.3 whenever the loader has `vkEnumerateInstanceVersion` at all (what a device may use is the lower of that and its own version, which the specification says outright; a `VK_ERROR_INCOMPATIBLE_DRIVER` is asked again for the loader's own answer), the device's version for everything that depends on it (the core feature structures, the descriptor indexing extension, depth resolve) is that lower one, and a device that was not made with an extension is not asked for its names.

When a textured draw of that frame comes out wrong, the frame is drawn five more ways, one change each, and each one's result is a line of the report and of the launcher's log (`self-test of the phone's own driver [system]: FAILED: ...; the frame drawn other ways: pre-bind ok, rebind ok, uniform-index ok, large-texture ok, plain-sampler FAILED (...)`): the images' descriptors written before the set is bound (`pre-bind`), the set bound again after they are written (`rebind`), the images and samplers indexed without `nonuniformEXT` (`uniform-index`), textures of 64x64 and 64x16 texels in place of 4x4 and 2x1 (`large-texture`), and two plain `sampler2D`s outside the 65,536-image set (`plain-sampler`, `shaders/selftest_plain.frag`). Which of them come out right names what a driver gets wrong. They are drawn only after a textured draw failed, so a test that passes is as long as it was, and `setprop debug.mw2.selftest_variants 1` draws them whatever the frame did. A variant that crashes the process leaves its name as the last stage ("the driver crashed at variant-rebind") after the frame's own reason.

On Arm's own driver, where the renderer leaves the depth tests dynamic (not under Mesa's PanVK, and not under a Vulkan 1.1 driver, which gets static pipeline state), the frame holds five more draws that fail nothing: a draw that leaves only its depth, a cutout's pipeline bound after it with the tests left as they were, the two again with the tests set again after each bind (the renderer's rule on a Mali, `bind_state.h`), and cyan behind both cutouts. The report's `bind=` line and the launcher's log say for each whether the cutout's discard was kept (cyan behind its discarded half, red under the other) or lost (red under both: its depth was written where it discards), with the two pixels read: `left as they were: lost (#FF0000, #FF0000); set again: kept (#00FFFF, #FF0000)` on the K56's r41p0 and on Unisoc's r40p0, `kept` twice on Unisoc's r49p1 (2 December 2026). `lost` on the first is Arm's erratum 3809538 (drivers r38p0 to r44p0); `lost` on the second would be a driver the rule does not cure. `tests/selftest_shaders_test.cpp` holds the two pixel shaders to what the question needs: one drops no pixel, the other does, neither samples a texture.

The same frame asks about a second draw of the cutout's pipeline, in fourteen draws more that fail nothing either: four rows of a draw that leaves only its depth and two cutouts side by side, and cyan behind them. The second cutout of a row is drawn with nothing sent since the first, with the sets bound again, with the culling set again, and with the tests set again, and the `bind=` line goes on with each: `a second draw straight after it: lost (#FF0000, #FF0000); a second after the sets bound again: lost (#FF0000, #FF0000); a second after the culling set again: kept (#00FFFF, #FF0000); a second after the tests set again: kept (#00FFFF, #FF0000)` on the K56's r41p0 (6 December 2026). A row's first cutout is drawn as the second row's is and is said only where it is not kept (`a first draw: ...`). `lost` on the first of the four is what `MW2_STATE_AT_DRAWS` is for (`bind_state.h`, "Every hardware draw": the renderer sends the tests again before every hardware draw on a Mali); `lost` on the last would be a driver that rule does not cure.

#### A test that was ended from outside is not a verdict

The test's process can end for reasons that have nothing to do with the driver, and until 3 December 2026 every such end was written down against the driver: `the test's process ended before it began` where no step had been written, `the driver crashed at <step>` where one had. On the AYN Thor a first start straight after 7.7 GB of game files had been copied to the phone met Android's low-memory killer in a storm (`lowmemorykiller: Kill '...' ... reason: critical pressure and device is low on memory`, every process from adj 50 up, 85 kills in 14 seconds in one start and 269 in 34 seconds in another, with 13 GB of memory "available": the page cache was full of the copy). The test's process runs as a started service at adj 500, so three to six tests in a row were killed, each at whatever step it had reached, and the app wrote down

```
driver result turnip-27.0.0-r2: fail: the test's process ended before it began
driver result turnip-26.0.0-r8-k11mch1: fail: the driver crashed at making the device
driver result system: fail: the driver crashed at vkCreateInstance
```

against three drivers that pass the test on that phone, selected the first one that happened to live (the project's API 29 build, Turnip v27.0.0-R3, or the Weab-chan CI build, ranks 90, 80 and 50) and kept it for good: the verdicts are forgotten only when the app, the catalog or the system changes. The system's own record of each of those ends (`ApplicationExitInfo`, Android 11 on) said `LOW_MEMORY`; none left a tombstone or a `data_app_native_crash` entry in the dropbox, which a fault inside a driver does.

So the launcher asks the system how the process ended before it reads the report as a crash (`DriverSelfTest.run`, `exitOf`; the record is waited for up to 1.5 s), and `DriverSelfTest.parse` reads the two together:

| the report | how the process ended | what it comes to |
|---|---|---|
| a `result=` line | any way | the verdict that line gives, as before (a frame that came out wrong on a Mali r32p1 still fails the driver, and the launcher's gate still asks) |
| `base=fail:` (the frame was wrong, the process ended drawing it other ways) | any way | the frame's failure, as before |
| no step written | any way | **no verdict**: `the test's process ended before it began` (the driver was never opened); likewise `the test did not start` after the whole wait |
| a step written | the system says from outside: `LOW_MEMORY`, `SIGNALED` with signal 9, `USER_REQUESTED` (force-stopped, swiped away), `USER_STOPPED`, `DEPENDENCY_DIED`, `PERMISSION_CHANGE`, `PACKAGE_UPDATED`, `PACKAGE_STATE_CHANGE`, `EXCESSIVE_RESOURCE_USAGE`, `FREEZER`, `ANR`, `INITIALIZATION_FAILURE`, `OTHER` | **no verdict**: `the test's process was ended from outside at <step> (the system's record: killed for memory)` |
| a step written | the system says from inside: `CRASH_NATIVE`, `CRASH`, `EXIT_SELF`, `SIGNALED` with any other signal | `the driver crashed at <step>`: the driver fails, as before |
| a step written | the system says nothing (before Android 11, or no record within 1.5 s) | `the driver crashed at <step>`, held against the driver only when the test made straight after it dies at the same step (`DriverSelfTest.confirm`): a crash comes back, a kill does not land on the same step twice. At another step, or before it began: no verdict |
| a step written, the process alive and silent for 25 s | - | `the driver hung at <step>`: the driver fails, as before |

A test without a verdict is made **once more at once** (`DriverAuto.test`), and the second test's answer is the answer. If that is no verdict either, nothing is written to `Prefs.driverVerdicts`; the log and the report's `driver self-test` lines say `NO VERDICT: ...` where they said `FAILED: ...`; the driver being tested is selected and stays in use, untested (`selected turnip-27.0.0-r2, untested`, `... stays in use untested: its test gave no verdict (1 of 3 starts in a row); it is tested again at the next start`), and the pass ends there, so a killed test never hands the game to a driver ranked below it. The run starts: the launcher's gate waits only for a pass that is still running, and a run on a driver without a verdict is watched by the first-frames watch as any first run is. The next start of the launcher makes the pass again, up to three starts in a row (`DriverSelfTest.UNSETTLED_STARTS`, `Prefs.driverUnsettled`), after which the driver stays in use until the app, the catalog or the system changes; a verdict at any of them ends the count. A player's own choice is treated the same: no "failed the app's test" message for a test that was interrupted, and Settings → Graphics driver says "The test of this driver did not finish on this phone, which says nothing about the driver" where it said "failed". `DriverSelfTestVerdictTest` holds the table, the Thor's three reports among its cases.

**On the Thor (3 December 2026; Ghosts' Extinction, a fresh install each time, then a second start).** Before, with the head apps (`.hsf`, 394b9ff1), 16 installs: started straight after the files were copied 1 and on a quiet phone 3 (one met the killer's storm: four tests killed, Turnip v27.0.0-R3 selected and kept), an `adb push` of 6 GB during the first start 3 (one storm: three tests killed, the API 29 Turnip selected and kept), the first test's process killed by its PID 4 (two kills landed: Turnip v26.0.0 R8 selected and kept after one; a storm followed the other, six more tests killed, the Weab-chan build selected and kept), the app force-stopped as the test ran or just after it and started again 3 and its task removed 1 (the launcher dies with its test, nothing is written, the next start tests again: Turnip v27.0.0-R2 each time), and one run forced onto the API 29 Turnip by leaving the three ahead of it out (it draws Ghosts' menu). After, with a `.std` build of this change, 8 installs, every first start on Turnip v27.0.0-R2 with a picture: every test's process killed by PID for eight seconds (`NO VERDICT` twice, `selected turnip-27.0.0-r2, untested`, the run "on this phone so far: untested", its first frames a picture; the second start's test passed), one kill (`NO VERDICT: the test's process ended before it began (the system's record: killed by a signal, signal 9)`, the test made again passed, 2.2 s to the game), one kill and then the killer's storm (224 kills: the test made again read `NO VERDICT: the test's process was ended from outside at making the device (the system's record: killed for memory)`; untested, a picture, passed at the second start), the push twice (one storm of 164 kills, both tests killed for memory: untested, a picture, passed at the second start), the force-stop, the task removed, and a quiet phone. Not shown on a phone: Android before 11 (the twice-at-the-same-step rule) and a driver that really crashes in the test (the system's `CRASH_NATIVE`): `DriverSelfTestVerdictTest` holds both; and a task removed while the test was still running (both tries landed after it had ended).

What those runs also showed, and this does not cure: in 6 of 16 first runs of the game before the change (the run that started this and five of these; and one second run) the screen stayed one colour for a minute on whatever driver the run was on, Turnip v27.0.0-R2 with a passed test among them, and the first-frames watch asked "Is the picture wrong?" of a driver that was not at fault: the API 29 Turnip the original run was blamed on draws Ghosts' menu in a quiet run forced onto it. Those runs are a hang inside the title, not a driver's doing; its cause and its cure are [the next section's](#a-start-that-stops-inside-the-title-runtimeprocessor_shareh-runtimetitle_pulseh). None of the 8 first runs after this change did it, which was chance, not a cure.

### A start that stops inside the title (`runtime/processor_share.h`, `runtime/title_pulse.h`)

The black minute above is the title's own. On the Thor, with the head apps (`.hsf`, 394b9ff1; Ghosts' Extinction; 3 December 2026), 6 of 18 first starts after a fresh install and 6 of 45 later starts stopped about a second in: `game.log` ends the start at `perf: an audio thread (...) runs at priority -16` and never says `xam: message fc/00058020 answered with success`, which every other start says about a quarter of a second after it. On the Retroid Pocket Flip 2 (Adreno 650) one of five first starts after a fresh install ended the same way (the same last line at 1.1 s, 120 looks of one colour on a driver whose test had passed; no thread dump was taken there). The presenter is not stuck: `dumpsys SurfaceFlinger --latency` of the game's SurfaceView layer, sampled three times five seconds apart in such a run, shows a new frame every 8.3 ms throughout (60 frames in 495 ms), and `Surface::dequeueBuffer` under `vkAcquireNextImageKHR`, where a thread dump finds the `vulkan presenter` thread, is where a presenter waits for the display between two frames. What it presents is what the title's renderer thread goes on drawing while its main thread stands still: black, with 49 to 99 draws in it.

Three of the title's threads wait for each other (the thread dump of `kill -USR2` and its `sync: guest thread ... waiting on handle` lines in one such run; the collection job is on a worker's stack in each of the five stopped runs that have a dump):

| thread | is in | and waits for |
|---|---|---|
| the main thread | the menus' Lua (`sub_8278E9A0`), inside the menus' critical section (number 0x2A), in `DB_FindXAssetHeader` (`sub_82342978`), which sleeps and looks again | the database thread, to load a material |
| guest thread 11, the database thread, on the console's processor 1 | its yield, `sub_82437600`: `SetEvent(the workers' wake); Sleep(0); if (KeGetCurrentProcessorNumber() == 1) WaitForSingleObject(the event at 0x835343A4, INFINITE)` | that event (handle 00010014), which job worker 2 resets while it has work |
| guest thread 8, job worker 2, on the console's processor 1 | its loop (`sub_8262AEF8`), in the Lua menus' garbage collection (`sub_821E8DF8`, worker command 0x22), at `sub_821AA700`: enter critical section 0x2A | the main thread, to leave the critical section |

The event is how the title shares the console's hardware thread 1 between its third job worker and the database thread: the worker resets it when it wakes for work and sets it when it has none left, and a thread on that hardware thread stops at its yields in between. Only the processor number makes a thread wait there, and a reset does not stop a thread that is between two yields, so the hold guards no data. A phone gives every guest thread a core of its own, the three workers wake together, and when the one on processor 1 is the one that takes the collection after the main thread has entered the critical section, the start is over. Modern Warfare 3, Ghosts and Advanced Warfare have the hold (campaign and multiplayer; `T_DATA_Processor1Free` in `runtime/title.h` is where each keeps the event's handle); Ghosts' two executables and Advanced Warfare's campaign have that collection job (`T_LUI_WorkerJob`), it was not found in Advanced Warfare's multiplayer, and Modern Warfare 3 has no Lua menus. Modern Warfare 2, Call of Duty 4, World at War and both Black Ops have no such event.

**The cure** (`kernel/sync_objects.cpp`, `NtClearEvent`): the reset of that one event is left out, so it stays set and no thread ever waits on it; the log says once a run `sync: the job worker on the console's hardware thread 1 does not hold the threads that share it (event 00010014 stays set; MW2_SHARE_PROCESSOR=1 has it hold them)`. `MW2_SHARE_PROCESSOR=1` (a release build takes it from the game folder's `.env`) takes the hold as the console does.

**On demand**, in a debug build: `MW2_DEBUG_LUI_JOB_HOLD=250` (`runtime/processor_share.cpp`) makes the threads that wait for work on other processors a millisecond late for the first eight collections, so worker 2 takes the first, and has the worker that took one wait 250 ms before it asks for the critical section, so the main thread is in it. With `MW2_SHARE_PROCESSOR=1` beside it that is the start above in Ghosts' multiplayer executable, every time (a thread dump of one such start has the table's three waits: the main thread in `sub_82342978` under `sub_8278E9A0`, guest thread 11 waiting in `sub_82437600`, guest thread 8 entering the critical section in `sub_821AA700` under `sub_821E8DF8`); without, the title goes on. Ghosts' campaign and Advanced Warfare's campaign, which have the same job and the same hold, went on under the same two switches in one start each: their menus asked the database for nothing while the collection waited. `MW2_DEBUG_LUI_JOB_YIELD_US=<us>` also slows the database thread's yields until the first collection is taken; the Thor did not need it.

**What the player is told** (`FrameWatch.Verdict.STOPPED`, `GameActivity.showTitleStopped`): the runtime keeps how long ago the title last gave a sign of life (`title_pulse.h`; the eighth number of `nativePictureProbe`), counted from the title's start and with the time behind another app left out. A sign is its main thread asking for the controllers (once a frame, whatever it shows), a read of a fastfile (a level being loaded, whatever the main thread waits for) or a draw that asks the renderer for a pipeline it has not made (a first frame that waits on a slow driver's compiles). Not any read: a stopped start read from some file all through its black minute, and with every read counted the app still asked about the driver. A minute of one colour from a title without a sign for 30 seconds or more is no longer the question about the driver: the log says `title: the game's own code stopped while starting: for <n> s it has asked for no controller, read nothing of a fastfile and drawn nothing new, ... not held against the driver [<driver>]`, nothing is written against the driver, and the message is "The game has stopped", with **Start again** (the run starts again on the same driver), **Keep waiting** and **Share log**. It can only take the driver question's place and never adds a message to a run that had none: it wants the same 120 looks of one colour with draws in them, and the longest stretch of one colour in the 102 recordings of healthy runs is 8 seconds. Whenever the main thread comes round after five seconds or more the log says so (`title: its main thread came round after 12 s; within that, 3 s at the most without a fastfile read or a new pipeline`), which is what the half minute is checked against in real runs.

**On the Thor (3 December 2026).** Debug builds of this branch under their own package names (`.pst`; an app's native libraries are built with the same settings in debug and release), the bundled Turnip v27.0.0-R2, Ghosts' Extinction through the same harness as the head's numbers above. A fresh install is the app removed, installed again and its 7.7 GB of game files copied again, then a quiet phone.

| | the head (`.hsf`, 394b9ff1) | this change |
|---|---|---|
| first starts after a fresh install | 6 stopped of 18 | **0 of 31**: the first-frames watch saw a picture in each, the lobby's message came 1.23 to 1.66 s in |
| later starts | 6 stopped of 45 | **0 of 79** (and the one first start after an install over a used game folder) |
| the hold taken and the trigger (`MW2_SHARE_PROCESSOR=1`, `MW2_DEBUG_LUI_JOB_HOLD=250`) | - | **9 stopped of 9**: the first collection on worker 2, and nothing of the title's after it |
| the trigger alone | - | **0 stopped of 10**: seven or eight collections delayed in each, three to five of them on worker 2, the lobby's message at 1.15 to 1.30 s |

Each of the 111 starts without a switch said `sync: the job worker on the console's hardware thread 1 does not hold the threads that share it (event 00010014 stays set; ...)` once. By Fisher's exact test 0 of 111 against 12 of 63 has p = 0.000002, the first starts alone (0 of 31 against 6 of 18) p = 0.0013, and the trigger (9 of 9 with the hold, 0 of 10 without) p = 0.00001.

Four of the forced stops were first starts after a fresh install, which the app watches. With every file read counted as a sign of life the app still asked about the driver (the first of the four: the stopped title went on reading from some file). With a fastfile's reads alone, and then with a new pipeline counted too (the other three), the message at 61 s was "The game has stopped" and the log's line `title: the game's own code stopped while starting: for 60 s it has asked for no controller, read nothing of a fastfile and drawn nothing new, and what its renderer presents was one colour for 60 s (120 looks judged: 120 one colour, 0 speckle; 49 draws); not held against the driver [turnip-27.0.0-r2]`. The driver's verdict stayed `ok`, its test's, through the stop; the next start, without the switches, showed a picture on the same driver and wrote `good`; and **Start again** ended the stopped process and started the run again (`driver: the run starts again on the same driver: the title had stopped while starting, which is not the driver's doing`).

**The other executables, and a second title.** The hold's line is in the log of every executable that was run, which is what says its `T_DATA_Processor1Free` names the right word: Ghosts' multiplayer (event 00010014) and campaign (0001000C), Modern Warfare 3's campaign (0001000C) and multiplayer (00010014), Advanced Warfare's campaign (00010010) and its disc's multiplayer (00010018). Advanced Warfare's multiplayer at title update 17 was not run: its address is the disassembly's. Five first starts of Modern Warfare 3's campaign after a fresh install showed a picture, each within six seconds.

**In play**, since the database thread now loads while worker 2 works: each scenario of the visual checks once at 120 Hz (a level loaded by `devmap` or through the menus, then scripted play), against the head's apps in the same half hour where there was time and against the head's runs of the evening before (the 120 Hz sweep's) for all five. The load is from the title naming the level to the first frame of play.

| scenario | build | frames a second | on time | slowest hundredth | slowest two seconds | longest frame | the level's load |
|---|---|---|---|---|---|---|---|
| Ghosts, Ghost Stories | head, the evening before | 118.8 | 95.1% | 78.6 | 106.6 | 201 ms | 7.2 s |
| | this change | 118.8 | 95.3% | 76.9 | 104.6 | 213 ms | 7.2 s |
| Modern Warfare 3, Black Tuesday | head, the evening before | 117.7 | 93.3% | 49.4 | 106.3 | 65 ms | 4.9 s |
| | head, the same half hour | 118.1 | 93.5% | 51.3 | 109.9 | 103 ms | 4.9 s |
| | this change | 118.1 | 93.6% | 52.3 | 109.0 | 55 ms | 5.0 s |
| Modern Warfare 3, Dome with bots | head, the evening before | 118.6 | 93.9% | 66.9 | 103.7 | 77 ms | 3.9 s |
| | this change | 118.6 | 94.3% | 58.8 | 106.4 | 70 ms | 3.9 s |
| Advanced Warfare, Induction | head, the evening before | 118.9 | 93.9% | 80.5 | 114.6 | 42 ms | 7.7 s |
| | head, the same half hour | 118.8 | 93.6% | 73.8 | 100.9 | 201 ms | 7.7 s |
| | this change | 118.8 | 93.7% | 75.7 | 106.5 | 195 ms | 7.7 s |
| Advanced Warfare, Riot | head, the evening before | 118.1 | 93.4% | 55.9 | 91.2 | 172 ms | 5.1 s |
| | this change | 118.0 | 93.3% | 52.0 | 94.8 | 239 ms | 5.2 s |

One run a row, so the slowest hundredth and the longest frame say little (the head's two runs of Induction have 42 and 201 ms); the rate, the share of frames on time and the loads are the same.

**The half minute.** In those starts of Ghosts' multiplayer (to its lobby), through Modern Warfare 3's two scenarios and through Advanced Warfare's match, their level loads included, the main thread was never five seconds away. Through a campaign level's load in the other two it was: 6 s in Ghosts (2 s of them at the most without a fastfile read or a new pipeline) and 7 s in Advanced Warfare (4 s), which is why a fastfile's reads count: on a phone that loads five times slower the main thread alone would be half a minute away. Modern Warfare 2, Call of Duty 4, World at War and both Black Ops were not run with this; the message cannot come to a run of theirs that would not have had the driver question.

**Not shown.** The change on any other phone: before it the stop was seen on the Flip 2 as well, and the three waits are the title's own, no part of them the Thor's or a driver's, so by construction the same start can stop on any phone, how often depending on which worker wakes first there; but nothing with the change has run on an Adreno 6xx or a Mali. A release build on a phone (it compiles, minified; a debug build is what ran). The stop in any executable but Ghosts' multiplayer: every stopped start on record is that executable's (the Thor's 12 of 63, two more in the 120 Hz sweep's runs, the Flip's one), and the two campaigns with the same job did not stop on demand.

### The watch over a run's first frames (`FrameWatch.kt`, `runtime/gpu/vulkan/picture_probe.h`)

A driver can pass all that and still show nothing in the game: a black screen at sixty frames a second, or coloured speckle (a player's Snapdragon 8 Gen 2 in Advanced Warfare, November 2026; the cause is not known, and five drivers on the Thor's same chip are clean). So until a driver has shown a picture of this game on this phone, the presenter copies 64 by 36 samples of a frame twice a second and the app judges the looks; once six in a row were a picture (three seconds of a logo or a menu), and no more than half of the looks judged were one colour, the driver is written down as good (unless its self-test failed: below) and neither that run nor any later one on it is looked at.

The app **never switches for this by itself**: it asks ("Is the picture wrong?", with **Use _the next driver_**, **The picture is fine** and **Share log**), and "fine" is final for that driver. Only a failure the renderer itself reports (no device, a feature missing, [below](#a-run-that-shows-nothing)) or two runs in a row that crashed inside the driver or before their first frame change an app-chosen driver without a question, and say so afterwards; on a player's choice they bring the question above.

The rules were measured (`python tools/frame_watch_calibrate.py`, 28 November 2026) on 19,006 looks at 102 screen recordings of the five games on the two test phones -- the visual checks' 45 labelled recordings (29 clean, 16 with faults, [visualqa.md](visualqa.md)), three release suites, Black Ops III's menus, matches and zombies, first starts with their logos, videos and loading screens -- and on the player's screenshot:

| | the player's screenshot | real runs | the rule |
|---|---|---|---|
| samples unlike all four neighbours, per thousand | 158 | up to 250 in recordings, 303 in a still of play (foliage, gravel, a fence) | no rule by itself: play is busier than the fault |
| "speckle": 80 or more of those, on a ground of one colour over a third of the frame or more (the screenshot: 587 per thousand), of which at most a quarter are where and what they were half a second before | yes, if it moves | 12 looks of 19,006; at most 6 in a row; the worst twenty seconds anywhere hold 15% | **noise**: 40 looks judged, four in five of them speckle and no six pictures in a row. A recording's worst is 6 of 40 where 32 are wanted |
| one colour (every sample within 6 of the first, or 990 per thousand of the frame the one colour: a black screen with a cursor in it) | - | the longest stretch in any recording 8.0 s | **one colour**: 120 looks in a row (a minute), each of a frame with a draw in it (black that nothing was drawn on is not the driver's and is not judged). The draw count tells no more than that: Modern Warfare 3 draws 51 to 99 times a frame under its logos and the black between them |
| the watch begun at every look of every recording, as if the run had started there | | 18,467 times a picture within seconds, 539 times the recording ended first, never an accusation | |

What this does not catch, by design: speckle that stands still (it is not told from a starfield or a page of small print), a fault over part of a picture, and anything after the first picture. `FrameWatchTest` runs the numbers of those 19,006 looks (`android/app/src/test/resources/frame_looks.tsv`: statistics, no picture) through the rules and holds the margins; `tests/picture_probe_test.cpp` (ctest's `picture-probe`) checks the measuring. In a build with diagnostics `MW2_TEST_PICTURE=flat` or `noise` reports every frame as that, `MW2_PICTURE_PROBE_LOG=1` writes every look to the log, and `MW2_PICTURE_PROBE=0` turns the looking off.

**A black screen with a few lit samples is one colour, and a failed self-test is not undone by a picture (Discord C0138, 3 December 2026).** A Black Ops III log from a Mali-G57 MC2 on PanVK 27.0.0 r10 said "the run's first frames are a picture (28 looks judged: 21 one colour, 0 speckle)" and wrote the driver down as good, over a black screen; and the same log's `driver result system: good` stood beside `driver self-test system: FAILED: the green texture came out #000000`. Two causes. The runtime called a look one colour only when every sample was within 6 of the first, and six looks in a row of 998 samples in a thousand black (a handful lit, none alone, brightness 0, 54 draws; the first look the same at 994) are not that: they counted as a picture, and six in a row settles the verdict. A look is now one colour from `FrameWatch.ONE_COLOUR` (990 per thousand of it the one colour) up, which `picture_probe.h` (`kOneColour`) names in the log the same way; a line of loading text (987 per thousand in `tests/picture_probe_test.cpp`) is still a picture. The Thor's starts in five games and the Flip 2's in Modern Warfare 3 (`frame_looks_phones.tsv`) are called a picture after 7 to 9 looks judged through the new rule, and the 102 recordings (one colour at 930 there, for the app's overlay in them) are unchanged. And six pictures in a row no longer settle a run in which more than half of the looks judged were one colour: that waits until the pictures are half of them (after a first load of 16 looks of black, the longest in any recording, 16 pictures instead of 6, ten looks or five seconds later). The second cause: a run's good verdict was written over whatever stood against the driver, so the first frames' judgement undid the self-test's, and the launcher's gate (`DriverGate.decide`: "This phone's graphics driver can't run the game yet") read "good" and let every start through. A failure now stays (`DriverGate.afterFirstFrames`, `Prefs.noteDriverPicture`): the run is still settled and not looked at again in its own process, the log says "the driver stays failed, its test said: ...", and the gate asks until the driver passes a test again or the player says "The picture is fine" (their word is theirs); `Try anyway` is remembered for that very failure as before. A run on a driver whose test failed is watched again at its next start, as one that has never shown a picture is. Checked by `FrameWatchTest` (the log's 28 looks, the guard alone, the boundary) and `DriverGateTest` (a failed test stays through any number of pictures and still asks, and `Try anyway` still starts), and `picture-probe` for the lit-samples frame; not on a phone.

### On the phones (27 November 2026, `.da` debug builds)

**AYN Thor (Adreno 740, Android 13).**

- *A fresh install* chose Turnip v27.0.0-R2 (ranked first, known good on the 740), the self-test passed ("Turnip Adreno (TM) 740 (vendor 0x5143 device 0x43050A01), Mesa 27.0.0-devel (git-2648b2059f), Vulkan 1.4.367"), and Settings → Graphics driver showed it in use with "Passed the test on this phone". The launcher started three more times made the choice once.
- *A real start, as the runtime sees it* (`MW2_PICTURE_PROBE_LOG`, Survival on Dome, 200 looks): two black looks, then logos; a picture after 8 looks judged (4 seconds); 4 looks of one colour in the whole run, never two in a row; at most 224 samples in a thousand unlike their neighbours, in play; no look that was speckle.
- *A driver that draws one colour* (`MW2_TEST_PICTURE=flat` on R2): "Is the picture wrong?" 60 seconds after the first frame, over the game's Brightness screen, offering the phone's own driver (the one other driver on the phone). Taken: R2 was written down as failed, the run started again on the phone's own driver and showed a picture, and the launcher's next pass chose the project's API 29 Turnip in place of the phone's own, R2 left out.
- *A driver that draws speckle* (`MW2_TEST_PICTURE=noise`): the same question after 20 seconds (39 of 40 looks speckle). **The picture is fine** closed it and wrote the driver down as good.
- *The renderer refusing the device on the app's choice* (`MW2_TEST_REFUSE_DEVICE=1`): no question; the run started again on the phone's own driver with the note "Turnip 27.0.0-R2 could not show the game on this phone (...). The app now uses The phone's own driver."
- *Frames a second* in Survival's 64 seconds of play, the looking off (`MW2_PICTURE_PROBE=0`) and on, two runs each on the same driver: 119.22 and 119.75 off, 119.78 and 119.72 on. A run that is looked at pays for the looks until the first picture -- 8 here -- and none in play.
- *A link shared to the app* (`am start -a android.intent.action.SEND -t text/plain` with the address; the dialogs' buttons tapped): StevenMXZ's Turnip v27.0.0-R1, which the catalog does not hold, brought "A driver this app does not know" with its name, size and SHA-256; **Test and use** ran the self-test, it passed, the screen said "In use: Turnip v27.0.0-R1", and the next run's log read "this run is on Turnip v27.0.0-R1 [dir:Turnip_v27_0_0-R1], the player's choice" and "the run's first frames are a picture".
- *Two drivers the self-test refused that run the games*: K11MCH1's Turnip v26.0.0 R7 (unknown, by link) and R8 (the catalog's, by link) both crashed in the test's process at compiling its pipelines (SIGSEGV in the driver's `ir3_ra`, `_handle_copies`); the launcher lived, each got "This driver failed the test on this phone and was not selected" with **Use anyway**, and the driver in use stayed R2. The crash was the test's own vertex shader (above), not anything the games build: compiled alone on the Thor, every pipeline with that vertex shader crashed R7, R8 and K11MCH1's a8xx draft, and every one with the renderer's form of it compiled on all three. With the test fixed (28 November, `.stf` build), R7, R8 and the a8xx draft passed on the Thor, frame and all, and each ran Modern Warfare 3's Survival at 117.9 to 118.8 frames a second in play with a picture, and R2 still passes. The a8xx draft's refusal on the Flip 2 earlier the same day (`flip-02-wrong-driver-caught.png`) failed at the same step on the same Mesa base, so is most likely the same crash; it was not tried on the Flip again.
- *A zip shared to the app* (`am start -a android.intent.action.SEND -t application/zip` with a `content://media/...` address of Turnip v27.0.0-R3 pushed to Download): known by its SHA-256 as the catalog's `turnip-27.0.0-r3`, so no warning; tested, passed, in use.
- *The player's choice kept*: the launcher started twice more, the app installed over itself (`adb install -r`), and the app made to choose again (`driverAutoKey` changed) all left the imported driver selected; the last wrote "choosing for adreno 740 ...; the player's choice stays" and tested that driver only.
- *The other four games' starts* (`MW2_PICTURE_PROBE_LOG`, a fresh install each, R2 chosen and tested each time): Modern Warfare 2's S.S.D.D. (299 looks), Call of Duty 4's The Bog (299), Advanced Warfare's Induction (360) and Black Ops 3's Shadows of Evil (321) were each called a picture after 6 to 8 looks judged, and none was asked about. Their looks are in `frame_looks_phones.tsv`, which `FrameWatchTest` starts the watch at every look of.

**Retroid Pocket Flip 2 (Adreno 650, Android 13).**

- *A fresh install* chose Turnip v27.0.0-R2 (ranked first, known good on the 650), the self-test passed ("Turnip Adreno (TM) 650 (vendor 0x5143 device 0x06050002), Mesa 27.0.0-devel (git-2648b2059f), Vulkan 1.3.367"), and Settings → Graphics driver showed it in use with "Passed the test on this phone"; two more starts of the launcher made no second choice.
- *A real start* (Survival on Dome, 199 looks): a picture after 8 looks judged, 4 looks of one colour in the run, at most 88 samples in a thousand unlike their neighbours, no speckle.
- *One colour* (`MW2_TEST_PICTURE=flat`): the question after 60 seconds, offering the phone's own driver; taken, the run started again on it and showed a picture, R2 written down as failed. *Speckle* (`noise`): the question after 20 seconds (39 of 40 looks).
- *The renderer refusing the device*: no question; the run started again on the phone's own driver and showed a picture, and the launcher's next pass chose the project's API 29 Turnip in its place (self-test passed).
- *Frames a second* in Survival's 61 seconds of play on that Turnip, the screen's 60 Hz the limit: 60.23 and 60.57 with the looking off, 60.52 and 60.56 with it on.

Not run on a phone: the imports on the Flip 2, a driver fetched from the catalog's own list by its **Download** row, the catalog's public copy (it is not published yet: every start here logged "the catalog could not be fetched: the server answered 404" and went on with the carried one), and any Adreno 8xx or non-Adreno phone.

Found on the way and mended: the app's older rule that gives a Snapdragon the Turnip it carries selected that driver again at every start, over a driver the app had chosen in its place (so a run started straight after a fallback was back on the driver that had failed); it now stands down once the app has made its own choice (`DriverStore.installBundled`, `Prefs.driverPicked`). And what failed on a phone was forgotten when a run asked the launcher to choose again; it is now forgotten only when the app, the catalog or the system changes (`Prefs.driverVerdictsKey`).

### Older Snapdragons (Adreno 610-619, Android 10 and 11)

No phone of this class has run the game; what follows was checked on the PC and on the two Android 13 phones ([older-hardware.md](drafts/older-hardware.md) has the research).

- **Every imported driver crashed at `vkCreateInstance` on Android 11** (a Realme 5 Pro's log, 0.1.12): libadrenotools' linker-namespace code keeps function pointers in globals named `android_get_exported_namespace`, `android_link_namespaces` and `android_link_namespaces_all_libs`, and has a wrapper named `android_create_namespace`, the names of the linker's own functions in `libdl_android`. Linked into `lib<title>.so` with default visibility, and with `-z global` putting that library ahead of the others, they were exported, and a system library that asks the linker for `android_get_exported_namespace` got our 8-byte variable and jumped into `.bss`: the faulting address was exactly that symbol. `cmake/android.cmake` now links `libadrenotools.a` and `liblinkernsbypass.a` with `--exclude-libs` into every title's library, and `liblinkernsbypass.a` the same way into `libhook_impl.so`, so none of those names is exported any more (`readelf --dyn-syms`). `libmain_hook.so` still exports `android_dlopen_ext`: it is the hook, loaded only in the driver's namespace, and the driver's calls are meant to reach it.
- **The bundled Turnip was only given to Android 12 and later**: the app knew a Snapdragon by `Build.SOC_MANUFACTURER`, which Android 12 added. Below it `QualcommSoc` reads `Build.HARDWARE` (`qcom` from Qualcomm's board support package), `Build.BOARD` (a Qualcomm platform: `sdm710`, `sm6150`, `msmnile`, `atoll`...) and the OpenGL ES renderer the app already logs (an Adreno, or the vendor Qualcomm), none of which a MediaTek, Exynos, Tensor, Unisoc or Kirin phone says (`QualcommSocTest`, with the values of a Realme 5 Pro, a Pixel 4a, a Poco M3 Pro 5G and a Galaxy A51). A player who had already chosen a driver gets the bundled one unpacked but not selected, and the black screen's message offers it in place of an imported driver that failed.
- **No community Turnip loads on Android 10.** They are compiled for API 30 or later and ask for bionic's `LIBC_R` (C11 threads), whatever their `meta.json` says. Android 10 is given the project's own build instead: Mesa `483aff363be`, unpatched, compiled for API 29 by `android/build_turnip.sh` (run by `android/fetch_deps.sh`), whose newest libc version is `LIBC_P`; two builds in different folders gave the same zip byte for byte. Android 11 and later keep Turnip v27.0.0-R2, the one the Thor and the Flip 2 were measured with. Selected by hand on the two Android 13 phones (27 November 2026, visualqa), the API 29 build passed Modern Warfare 3's Survival on both (117 fps on the Thor, 60 on the Flip 2) and Advanced Warfare's Induction on the Flip 2 (60 fps), as v27 did in the same runs.

### Snapdragon 8 Elite (Adreno 830) and other Adreno 8xx

A player's log (Xiaomi 24129PN74G, SM8750, Android 16, Qualcomm's driver V@0800.71 of 6 February 2026, Advanced Warfare 0.1.5): two runs on the phone's own driver ended the same way, with SIGSEGV inside `/vendor/lib64/libllvm-qgl.so`, the driver's LLVM shader compiler, called from `vkCreateGraphicsPipelines` on the thread that builds the pipelines draws wait for. Both times the last pipeline begun and never finished was `970E4A690F9729E6/D776FBA0455F46F8`, with the sun's shadows off (the Windows game draws that pair in Seoul). The registers held part of the compiler intrinsic it was handling, `…qgpu.load.uav…v4i32`: a vector load from a storage buffer.

What it is not, as far as the PC can tell: both shaders, recovered with `MW2_DUMP_SHADERS` from the Windows game and translated as the runtime does for that device (the arena as a storage buffer in the guest's byte order, pixel constants as a uniform block, one record a subgroup), pass `spirv-val`. The vertex shader has the same fetch code as `C770794A752D3FC1` (16-bit and 10:10:10 signed fields), the pixel shader uses no instruction `06FCBAEF5B6D1096` lacks, and those two pipelines compiled on that phone in 80-95 ms just before. No construct of ours stands out to rewrite, and a rewrite could only be tried on such a phone, so there is no shader-side workaround. The player's repackaged Qualcomm 512.842.6 runs the game, which also points at that driver version's compiler.

AW 0.1.6, MW3 and MW2 0.1.13 and CoD4 0.1.8 gave an Adreno 8xx the project's own Turnip (Mesa `483aff363be`, unpatched). On 28 November the second player, who cannot run the stock driver, said it "doesn't work properly" on his 8 Elite and that the community build he uses, The412Banner's [Turnip v27.0.0-20261121 A8xx](https://github.com/The412Banner/Banners-Turnip/releases/tag/v27.0.0-20261121), works; how ours fails is not known yet (his screenshot was not kept). What the two builds differ in, from their sources:

- **Window buffers.** The 8 Elite generation allocates them with SnapAlloc, whose handles Mesa main's fallback gralloc cannot read, so the imported swapchain image keeps `DRM_FORMAT_MOD_INVALID` and Turnip lays it out tiled and compressed while the buffer is linear: a corrupted picture ([MR 44464](https://gitlab.freedesktop.org/mesa/mesa/-/merge_requests/44464) and [MR 43659](https://gitlab.freedesktop.org/mesa/mesa/-/merge_requests/43659), both open, both seen on an Adreno 840). Our build, made with the NDK's stub libraries, has no IMapper backend to fall back on. The A8xx build carries whitebelyash's u_gralloc change that reads the UBWC flag without the old magic.
- **Bindless descriptors.** A8xx has no bindless bits in `SP_UPDATE_CNTL`, and Mesa main at `483aff363be` still invalidates the descriptor sets it binds only through those bits (`tu_cmd_buffer.cc`), so a rebound set can be read stale. The A8xx build carries WinNative's patch that uses `SP_GFX/CS_BINDLESS_INVALIDATE` there, with two more a8xx hang fixes (cube directions, command-stream BOs freed through a VBO alias).
- **Other a8xx changes** in the A8xx build: whitebelyash's `turnip/gen8` stack (concurrent binning off, the 830's cache fractions, `disable_gmem`, the `deck_emu` spoof), 64 KiB compute shared memory, mesh shaders and wave32 emulation. Mesa base `29673701c43` of 21 November: after the VPC cache rework and its typo fix ([MR 46551](https://gitlab.freedesktop.org/mesa/mesa/-/merge_requests/46551)), before `791d6d0fafe` (QCTDD10982019, [#16956](https://gitlab.freedesktop.org/mesa/mesa/-/work_items/16956)). Release build for KGSL like ours, but for API 30 (`LIBC_R`), which no 8xx phone is below.

Still open upstream on the 830: [#16686](https://gitlab.freedesktop.org/mesa/mesa/-/work_items/16686) (GPU hang in RPCS3) and, on the X2-85, [#16482](https://gitlab.freedesktop.org/mesa/mesa/-/work_items/16482) (draws lost in GMEM mode); Mesa main has no freedreno change after `483aff363be` touching a8xx (28 November). So an Adreno 8xx now gets that A8xx build (`turnip_a8xx.zip`, downloaded and hash-checked by `android/fetch_deps.sh`, `DriverStore.bundledAssetFor`, `DriverStoreTest`), the one an 8 Elite player plays with; the project's build stays for Android 10, and the 6xx and 7xx keep v27.0.0-R2. It is GPL-3.0 as a whole (THIRD_PARTY.md names its Corresponding Source). As for every Snapdragon, it is only selected for a player who has not picked a driver, or who was on the bundled one; one who has picked another finds it in the driver list. Not run on any Adreno 8xx by us: the selection is unit-tested, and the evidence is one player's word.

### Adreno 6xx (Snapdragon 865 class)

Measured on the Retroid Pocket Flip 2 (Adreno 650, kernel 4.19, 60 Hz), in Modern Warfare 3's Survival (Resistance). The runtime reads the chip's name from `/sys/class/kgsl/kgsl-3d0/gpu_model` before Vulkan starts (`android::perf::Adreno6xx`) and does these things on that class, and draws the scene smaller still while the chip is late with a frame (`MW2_SCENE_DYNAMIC`, [the campaigns' slow places](#the-campaigns-slow-places-24-november-2026)):

- **No UBWC.** Turnip is started with `TU_DEBUG=noubwc` (added to whatever `MW2_DRIVER_ENV` gives). With Turnip's image compression on, the whole device hard-reset within a second of a level's world first being drawn: no kgsl fault in the kernel log, the power controller reporting a shutdown the SoC asked for (`kernel.panic_on_oops` is 1 and there is no pstore, so the kernel's last words are lost). It happened at every one of a dozen level starts, with Mesa 25.1.0 and 27.0.0 alike, with `sysmem`, with draw merging off and with multi-draw off, and at none of the eighteen since with `noubwc`. Which image class trips it was not narrowed down; frame time with and without it is the same. `MW2_ADRENO6_UBWC=1` leaves the compression on, to study the reset.
- **The cap starts at the screen's rate.** Before the texel forms this chip drew Modern Warfare 3 at 25 frames a second with the cap at 60 (38 ms of GPU a frame at the console's sizes), so the cap used to start at 30 here. With them Survival runs at 58 and Black Tuesday at 56 under a cap of 60 (the table below), so both titles now start at the display's fastest rate like any other phone, 60 on the Flip 2 (`Prefs.fpsLimit`); FPS LIMIT 30 in the launcher still gives the console's pacing at half rate ([switches.md](switches.md), `MW2_FPS_LIMIT`).
- **No sun shadows** (`MW2_SHADOWS`, unset): about 6 ms of GPU a frame less, which is what lets 60 be approached. The app's **Sun shadows** setting (Settings, Graphics, Advanced; it sets `MW2_SHADOWS`) keeps them, best with FPS LIMIT 30; `MW2_SHADOWS=1` in a `.env` is the desktop game's way, and the game folder's `.env` on Android does not take it (it is one of the app's own settings, [above](#mesa-variables-and-diagnostic-switches-from-the-game-folders-env)). (Since 26 November 2026 unset is measured on every chip and not chosen by this one's name: here the frames seldom have the room, and the answer is the same, [above](#what-a-device-is-given-and-what-it-is-measured-for).)
- **An 832x480 scene** in both titles (`MW2_SCENE`, unset), under the 1280x720 frame the HUD and the menus keep. Modern Warfare 2 had it first (below); Modern Warfare 3 takes the scene through the same function since it was found in its executables, and with the cap at 60 it is what holds it. Five minutes each on the Flip 2, `.dev` builds, caches full (the second run of each), the console's scene against this one:

  | Modern Warfare 3, cap 60 | frames a second | frames on time | stutters (frames half as long again as due) |
  |---|---|---|---|
  | Survival (Resistance), 1024x600 | 55.8 | 36.7% | 251 |
  | Survival, 832x480 | 59.9 | 76.8% | 42 |
  | Black Tuesday, 1024x600 | 58.9 | 79.2% | 152 |
  | Black Tuesday, 832x480 | 59.6 | 79.7% | 95 |

  Survival's five minutes are a first minute of play and, once the player has fallen, the same map behind the result; the Thor's below are the same. In that first minute 896x528 gave 59.4 with 51 stutters and 768x448 59.6 with 47 against 832x480's 59.7 with 35 and the console's 57.5 with 74. `MW2_SCENE=1024x600` keeps the console's.

Measured with the old 30 cap, 246 s of play: 29.6 frames a second, 7,246 frames shown, 152 of them (2.1%) a blank late, none early. That was before the texel forms; with them a cap of 60 is nearly held (the table below).

Those numbers are from before a pixel shader's float constants became a uniform block on this class (below). With them the opening of Modern Warfare 3's Black Tuesday, cap at 60 and no shadows, went from 44.0 frames a second to 48.3 (22.0 ms of GPU a frame to 19.9); Survival was not measured again, and its defaults are unchanged.

#### The campaigns' slow places (24 November 2026)

The four campaigns on the Flip 2, `.f45` development builds, the app's defaults, `MW2_REPORT=1` with `MW2_REPORT_SECONDS=1` (a line a second: frames, frames on time, the chip's and the renderer's thread's time a frame), levels from the console (`devmap`), the player unhurt, one input script or a level's own ride. Logs and pictures: `perf-f45\` beside the repository. Three things made a level run at 40 to 50 frames a second there for seconds at a time:

- **The chip, in a level's heaviest views.** Modern Warfare 2's flight to the Gulag draws 5,400 to 5,700 draws a frame for half a minute: 17 to 22 ms of GPU where the display gives 16.7 (the 832x480 scene 9.1 ms, the frame's own three passes 3.0, copies and clears between passes 1.5). A 640x368 scene took 3 ms off the worst of it. Modern Warfare 3's Iron Lady waits 14 to 20 ms a frame for the chip for two to three seconds after each shell lands. Now the scene is drawn smaller for as long as the chip is late (`MW2_SCENE_DYNAMIC`, on for this class; [rendering.md](rendering.md#the-scene-drawn-smaller-under-load)).
- **A first visit's pipelines** (below): 41 to 45 frames a second for three to five seconds wherever a level cuts to a view it has not drawn before.
- **The renderer's thread**, in Call of Duty 4's Charlie Don't Surf where the helicopters land: 13 to 18 ms a frame of it, 51 to 57 frames a second for a second at a time. Not changed.

Not the heat: ten minutes of the Gulag held 60.0 frames a second with 95.8% of frames on time, the chip at 55 to 60 °C, the fastest core at 62 to 68 °C, and neither's clock was capped (670 MHz and 2.84 GHz throughout).

| Flip 2, cap 60: frames a second / frames on time / stutters | before | now |
|---|---|---|
| Modern Warfare 2, the flight to the Gulag (36 s of it) | 57.7 / 67%, its worst seconds 46 | 60.1 / 87%, its worst seconds 54 |
| the same level's first two minutes | 58.9 / 83.8% / 3 | 59.7 / 92.4% / 5 |
| Team Player's recorded flight | 59.8 / 89.0% / 21 | 59.8 / 90.4% / 23 |
| Modern Warfare 3, Iron Lady (two minutes, a shell every 12 s) | 58.3 / 83.6% / 116, 40 to 50 after each shell | 60.0 / 89.6% / 2 |
| Mind the Gap, a first visit | 59.2 / 93.0% / 72, five seconds at 41 to 45 | 59.9 / 93.1% / 20, its worst second 56 |
| Call of Duty 4, Crew Expendable | 59.9 / 93.5% / 18 (a first visit) | 60.0 / 95.3% / 8 |
| Charlie Don't Surf | 59.4 / 92.8% / 56 | 57.6 and 56.9 / 91% / 59 and 21, each with one or two reloads of a checkpoint (a shot friend) of 1 to 3 s |
| Advanced Warfare, Traffic, a first visit | 57.9 / 97.4% / 32, its first three seconds 31, 23 and 49 | 59.7 / 98.6% / 21, 56, 51 and 50 |
| Seoul's drop pod, Fusion's flight in | 59.9 / 95.1%, 60.1 / 94.1% (their first 40 s) | 60.0 / 96.9% / 13, 59.9 / 97.3% / 5 (170 s each) |

"Before" is the published build (`ec98da5`) but for the Gulag's, Team Player's and Iron Lady's rows, which are this build with `MW2_SCENE_DYNAMIC=0` (the published build's Gulag: 57.1 / 61% over the same 36 s, worst seconds 46). Eighteen more levels' openings were only walked through by the script, each once and as a first visit (Takedown, The Hornet's Nest, Of Their Own Accord, Wolverines, The Enemy of My Enemy, Whiskey Hotel, Loose Ends, Contingency, The Only Easy Day, No Russian, Second Sun; Hunter Killer, Bag and Drag, Scorched Earth, Goalpost, Persona Non Grata; War Pig, Shock and Awe): 58.8 to 59.9 frames a second, the seconds under 57 all at a cut to a new view (Second Sun, Goalpost and Persona Non Grata three to five of them at 35 to 48). What is further into those levels was not reached, and Cliffhanger's climb not at all. The scene was drawn smaller in 54% of the Gulag's frames (at 70% of its width in 37%), 36% of Iron Lady's, 11% of the ten minutes', and 3 to 13% of the others'; Traffic sat at 92% of its width throughout.

On the AYN Thor (120 Hz, where the scene keeps its size) nothing moved: S.S.D.D. 118.5 frames a second and 86.6% on time before, 118.4 and 86.6% now; Modern Warfare 3's Mind the Gap 119.0 and 89.5%, 119.0 and 89.6%; Call of Duty 4's F.N.G. 119.0 and 89.1%, 119.0 and 88.7%.

**The chip's time was read wrong.** The report's "graphics chip at work" counts each submission's time past the end of the one before, and once the chip's clock had been put back (once or twice a run on the Flip 2) it counted nothing until the clock had caught up with the old end: a minute at a stretch read 0.0 ms, and a run's average came out low (`gpu_time.cpp`; the report now says how often the clock stepped back). The scene's steps follow that time, so it had to be right.

#### A first visit's pipelines

A pipeline never built is compiled on threads of its own while its draws are skipped (`MW2_ASYNC_PIPELINES`). They were held to the performance cores, as the title's own threads are, and a Snapdragon 865 has three: two of them compiling left the title a core short. They now run on the performance and the efficiency cores alike, six of them (`MW2_COMPILE_THREADS`). Modern Warfare 3's Mind the Gap, caches emptied, where it cuts to the docks (about 300 pipelines):

| Flip 2 | frames a second there | frames late for the title | the longest a surface was in coming |
|---|---|---|---|
| two threads, performance cores (before) | 41 to 45 for five seconds | 66 | 180 frames |
| one thread, performance cores | 58 to 60 | 8 | 389 |
| two threads, every core | 55 for three seconds | 22 | 297 |
| four threads, every core | 58 to 60 | 6 | 261 |
| six threads, every core (now) | 56 to 60 | 9 to 14 | 212 to 218 |

On the AYN Thor the same first visit: 118.8 frames a second and 379 frames with three threads on the performance cores, 118.7 and 256 with six on every core; S.S.D.D.'s 579 frames and 349, at 118.6 and 118.2.

**Left.** The Gulag's worst three seconds are still 54 to 55: at 70% of the scene's width the chip takes 18 ms there, most of it vertices. The frame's own passes (3.0 to 4.3 ms of 1280x720 a frame in every title) and the copies between passes (1.2 ms) were measured and not changed. One first visit of Mind the Gap read 13.2 ms of GPU a frame at the chip's fastest clock in a view that takes 8.9 (and kept the scene at 76% of its width for it); it did not happen again in five more.

#### A first visit on a Mali

A Mali's driver was given one pipeline creation at a time (`MW2_ONE_PIPELINE_CREATION`, on unless the driver is Turnip; since 4 December not on a Mali under driver r41 with threads to spare either, nor where `MW2_PARALLEL_PIPELINES=1` asks, [below](#the-interim-a-mali-at-driver-r41-builds-a-first-visits-pipelines-side-by-side)), so the one thread that compiles for the draws built a first visit's pipelines in a row, about 140 ms each on the K56's Mali-G57 (204 in The Bog, 297 in S.S.D.D., 438 in Black Tuesday). Their draws are skipped meanwhile, the frame keeps the colour target the title drew before (Call of Duty 4 does not clear it), and the player sees a grey or stale picture with the HUD's text piled up as noise (The Bog's first visit at 60 s: noise where the subtitle should be) for 7 to 38 seconds.

A Mali now skips at most a tenth of a frame's colour draws for a pipeline still compiling (`MW2_MISS_SHARE_PCT`, `runtime/gpu/vulkan/miss_budget.h`; 0 elsewhere, where nothing changes): past that the renderer's thread stands still for the next draw's pipeline, which the worker builds before the others (`WaitForMissedPipeline`), and a draw that is not of the scene (the HUD's, a screen pass) is never skipped (`MW2_MISS_UI_WAIT`). While those waits go on the app shows "Preparing graphics for this level (first visit only)..." over the held picture (`android::Notice`, taken down when they stop), so that the hold reads as a load. A frame in play that misses a few draws still skips them.

Measured on the K56 (Unisoc T620, Mali-G57 MC1, driver r41p0), each game's `tools/visualqa` campaign scenario, the player walking from the level's first world frame (`MW2_INPUT_LIVE`), `MW2_FRAME_LOG` on, caches emptied (the shader cache and the driver's) for the cold runs, two runs of each kind side by side. "Wrong" is the seconds in which a tenth or more of a frame's draws were skipped; "held" the seconds spent in frames over 250 ms in the first 60 s from the level's start, with the longest frames:

| first visit, caches emptied | async (before): wrong s, held s, frames over 100 / 250 ms | sync (`MW2_ASYNC_PIPELINES=0`): held s (longest frames), frames over 100 / 250 ms | now: held s (longest frames), frames over 100 / 250 ms, most skipped |
|---|---|---|---|
| CoD4, The Bog | 20 and 22, 1.4 and 1.0, 8 and 6 / 2 and 2 | 18.2 and 18.1 (14.5 and 15.0), 17 and 15 / 6 and 4 | 16.8 and 17.2 (14.9 and 15.1), 9 and 9 / 4 and 3, 6% |
| MW2, S.S.D.D. | 7 and 9, 0.6 and 0.8, 9 and 10 / 2 and 2 | 22.2 and 22.1 (9.3, 9.2, 3.7), 18 and 13 / 3 and 4 | 11.5 and 12.0 (8.9 and 9.5, 2.0 and 0.8), 14 and 13 / 4 and 5, 5% |
| MW3, Black Tuesday | 17 and 18, 0.3 and 0, 15 and 15 / 1 and 0 | 5.4 and 6.2 (0.9), 69 and 76 / 13 and 15 | 1.0 and 1.1 (0.46 and 0.41), 18 and 16 / 3 and 3, 2% |
| AW, Induction | 37 and 38, 0.5 and 0.4, 8 and 3 / 1 and 1 | 24.0 and 24.0 (19.4, 2.4), 15 and 15 / 5 and 5 | 23.3 and 23.9 (18.9 and 19.2, 2.2), 9 and 14 / 6 and 6, 5% |

Wrong picture is 0 s in both sync and now; the shots of The Bog's first visit show the held intro map and the notice, clean, up to the level (`vq/cod4-hy10n-cold1`). Whether the hold is short depends on the level's first frame: where it needs few pipelines (Black Tuesday) now holds 1 s and has the frames over 100 ms of async (16 to 18 against 15, sync 69 to 76); where it needs most of a hundred (The Bog, Induction) it holds for what they take, as sync does, however the share is set (10%: 15 s in The Bog; 25%: 6.4 s but the HUD's text still noise for 10 s; 25% with the HUD never skipped: 6.5 s, noise and a dark red view; 40%: 3.7 s with black blocks and noise). With the caches warm the three are the same game (frames a second async, sync, now: The Bog 28.6, 29.1, 28.0; S.S.D.D. 24.7, 24.6, 26.1; Black Tuesday 24.8, 24.1, 24.8; Induction 22.6, 22.7, 22.4; frames over 250 ms 2 in each).

More compile threads (`MW2_ONE_PIPELINE_CREATION=0 MW2_COMPILE_THREADS=n`) shorten it less than they add: on the K56, driver r41p0, The Bog's first visit async with 1, 2 and 3 threads was wrong for 20 to 22, 17 and 13 seconds, Black Tuesday's for 17 to 18 and 14 with 2; with the share on, 2 threads made The Bog's longest held frame 13.8 s against 15.3 (the waits go one pipeline at a time). No crash in four runs. A second thread crashed the compiler of a Mali-G52 and a G57 at driver r49p1 (`pipeline.cpp`), so from r49 on it stays one.

**The hold in play (2 December).** On the K56 at `911af569` a cold Black Ops III bots match had world-frame gaps of 7.3, 9.6 and 3.6 s in its first 25 s of play, each the pipeline waits of one frame (45, 39 and 11 pipelines; 152 waited for in 29.5 s over the run, about 130 ms of compile and 190 ms of wait each, and 399 more built in the background), World at War's campaign one frame of 8.5 s (42 pipelines), and `MW2_MISS_SHARE_PCT=100` a longest frame of 1.7 s with the black models back (`D:\recomp\K56Forearm\evidence\bo3-stall`). From the code, those pipelines are built in a row twice over: the consumer learns of each only at its draw (`PipelineWhenReady`, then `WaitForMissedPipeline` for that one), and a Mali is given one creation at a time, so `CompileThreads` is 1 and nothing else compiles while it waits.

`MW2_MISS_LOOKAHEAD=1` takes away the first: at a draw whose pipeline is not built the command stream is read on, not run (`gpu::detail::LookAhead` in `runtime/gpu/command_processor.cpp`: the registers below the constant windows, the shader loads and the bin masks, through indirect buffers, to the ring's write pointer, and again every quarter millisecond of a wait as the title writes more), each draw further on is named as the renderer names its own (`vk::renderer::Foresee`, `NameOf` and `SurfaceOfClear` in `renderer_draw.cpp`: the formats and the sample count from the surface registers), and a pipeline never built goes to the compile threads at once, behind the ones asked for before it and ahead of those nothing waits for. A pipeline it names is put on the next run's recorded list only when a draw uses it. Where the driver is given several creations at once (`MW2_ONE_PIPELINE_CREATION=0`) the consumer builds too while it stands still (`MW2_MISS_HELP`, on with the two): the pipeline it waits for where no thread has begun it, and the queue's next within an eighth of a compile's time of the wait's start, since a build cannot be left once begun. The hang monitor no longer calls these holds a hang (`runtime/gpu/batch_watch.h`).

What it names, checked on Windows (RTX 5080, whole pipelines with `MW2_NO_PIPELINE_LIBRARIES=1`, `MW2_ASYNC_PIPELINES=1 MW2_MISS_SHARE_PCT=10 MW2_TRACE_LOOKAHEAD=1`; the last report line of each log): the Black Ops III bots match named 196 pipelines and drew with 196, World at War's Semper Fi 114 and 114 (113 and 112 before a clearing rectangle was named with the surface it is drawn into and not the one its registers say), and no draw missed a pipeline in a stretch a reading had passed; with a Mali's pass paths forced on (`MW2_NO_MSAA`, `MW2_TIGHT_PASSES`, `MW2_DEPTH_ONLY_STAYS`, `MW2_FRAGMENT_READS`, `MW2_FRAME_DRAWN`, `MW2_STATE_AFTER_BIND`, `MW2_FINITE_POSITION`) 200 of 200 and 114 of 114. The 24 to 70 draws a run that still miss one not named are each the first of a burst: nothing is read before a draw misses, and the title has written only so far. With the compile slowed (below) one draw a match was read and not named: by its shaders (D3D's own clearing pair) the level's first clearing rectangle, drawn at two samples where its registers say four, so most likely into a surface made after the reading; that cannot happen on a phone with multisampling off, where every count is one sample, and is not put right.

What it is worth, tried on the same machine with a Mali's compile time put on (`MW2_PIPELINE_DELAY_MS=130`: every compile sleeps that long inside the creations' lock; the PC's own compile is a millisecond, its frames come faster and the sleeps scale perfectly, so this is the mechanism's ceiling and not a phone's figure), the Black Ops III bots match, share 10% (`D:\recomp\MaliFirstVisit\ev\pc-sim`):

| compile threads, look-ahead | the longest world frame | frames over 1 s | stood still for pipelines |
|---|---|---|---|
| one creation at a time (a Mali's default) | 16.9 s (93 waits in it) | 2 | 150 times, 25.2 s |
| one creation at a time, look-ahead | 14.1 s | 4 | 139 times, 33.1 s |
| six threads | 9.3 s | 3 | 136 times, 24.0 s |
| two threads, look-ahead (the consumer builds too) | 4.9 s | 3 | 80 times, 13.3 s |
| six threads, look-ahead, the consumer waiting (`MW2_MISS_HELP=0`) | 2.5 s | 2 | 78 times, 7.8 s |
| six threads, look-ahead (the consumer builds too) | 1.65 s | 2 | 44 times, 5.5 s |

Alone, either half does little: with one creation at a time the look-ahead keeps the single compiler at pipelines nobody is waiting for yet, and six threads without it are given the frame's pipelines one wait at a time. Together the frame's pipelines are built side by side.

**On the K56** (2 December; Mali-G57, driver r41p0, two fast cores and six slow ones; the caches emptied before each run and the same script each time, `tools/visualqa`'s `bo3-bots` and `waw-campaign`; the branch's build, whose switches are off unless a row names them; world frames only, over the whole run, and "stood still" is every wait of the consumer for a pipeline; `D:\recomp\MaliFirstVisit\ev\k56\<run>`: the harness's report, the frame log, what `mfvstats.py` makes of the two with the log's report lines, a sheet of the recording):

| Black Ops III, bots on Combine | the longest world frame | world frames over 1 s | stood still for pipelines |
|---|---|---|---|
| as shipped: one creation at a time (`b-base`) | 15.3 s (90 waits in it) | 2, 18.0 s | 165 times, 20.6 s |
| look-ahead alone (`b-la`) | 9.5 s | 5, 22.6 s | 153 times, 23.7 s |
| look-ahead, two threads (`b-t2`) | 5.9 s | 3, 12.2 s | 129 times, 17.5 s |
| look-ahead, four threads (`b-t4`) | 9.4 s | 2, 11.0 s | 96 times, 13.1 s |
| look-ahead, six threads (`b-t6`, `b-t6b`) | 8.6 s and 9.8 s | 1, 8.6 s and 4, 15.3 s | 90 times, 13.3 s and 105 times, 18.5 s |
| the same, the driver asked not to optimise (`b-noopt`) | 5.5 s | 3, 13.0 s | 101 times, 15.6 s |
| the level's list known beforehand (`b-list`, below) | 0.6 s (no wait in it) | none | 20 times, 1.1 s |

| World at War, Semper Fi | the longest world frame | world frames over 1 s | stood still for pipelines |
|---|---|---|---|
| as shipped (`w-base`) | 9.4 s (41 waits in it) | 3, 12.2 s | 85 times, 11.2 s |
| look-ahead, six threads (`w-t6`) | 5.0 s (10 waits in it) | 1, 5.0 s | 40 times, 4.5 s |
| the level's list known beforehand (`w-list`) | 1.2 s (no wait in it) | 1, 1.2 s | 2 times, 0.1 s |

The harness's own longest gap between world frames was 16.9 s as shipped, 10.9 s with six threads and 2.5 s with the list (Black Ops III). The same match at `911af569` in another agent's run had 9.6 s for its longest frame and stood still 152 times, 29.5 s: one run differs from the next by that much in how the waits fall into frames, so the sum is the figure to lay side by side, not the longest frame.

The look-ahead names on the phone what it named on Windows: 295 and 330 pipelines in the two six-thread matches and 115 in Semper Fi, every one of them drawn with, and no draw missed a pipeline where a reading had passed; 80, 85 and 43 draws missed one not yet named, each the first of a burst. The picture is what it was: no skipped draw was of an object that writes no colour, the skipped draws of objects on screen were 8 as shipped and 7 to 28 with the switches (none in World at War), the harness failed the runs for the holds alone (pacing, stall, a picture that stood 2.2 s) and the sheets show no black model. No crash and no lost device in eight runs with two to six threads at r41p0. The hang monitor wrote no `HANG DETECTED` in the twelve runs; the holds are in the logs as `Pipelines being built: this ring batch has run 5002 ms, 4583 ms of it stood still for 25 pipelines`.

The hold is halved at best, because six threads do not build six times as fast: the chip has two fast cores, and the title's threads want them too. On the title screen the same recorded list of 463 pipelines was ready in 88.5 s one at a time and in 43.5 s on six threads (5.1 and 10.1 a second; `k56/listbench.py`, `lb-b1` and `lb-b6`), a creation taking 621 ms of its thread against 197 ms of the clock; in play a creation took 181 ms alone, 332 ms with two threads, 371 with four and 644 to 667 with six (two and four threads were not tried on the title screen). Asking the driver not to optimise took nothing off (660 ms). The time is all `vkCreateGraphicsPipelines`: 543 shaders were translated in 0.6 s and their modules made by the driver in 41 ms, where the list's 393 pipelines took 86.9 s (`b-list`). And the driver has no fast link: `cmd gpu vkjson` names `VK_EXT_pipeline_creation_cache_control` and `VK_EXT_pipeline_creation_feedback` and no `VK_EXT_graphics_pipeline_library` (`ev\k56\vkjson.json`; r38p1 was not looked at, no phone here has it). So the look-ahead and the threads stay off: half of a ten second hold is still a hold, on the one driver tried, and a second thread crashed r49p1 (above).

**What takes the hold away is the level's own list, built before the level is drawn.** `b-list` and `w-list` are the same runs with the list the runs before had recorded kept (`shader_cache.bin`) and the driver's cache emptied, so that every pipeline is compiled anew, one at a time, while the menus and the load are on screen (378 of 393 in 86.9 s; World at War 158 of 160 in 17.1 s): the longest world frame was 0.6 s and nothing waited in the visit, and World at War's one frame over a second had no wait in it. That is a second visit as it is today; a first visit has no list. It has to be the level's own (the third way): of the 171 pipelines a Windows run of Little Resistance built, 98 were ones a run of Semper Fi builds too and 73 were not, 68 of those with a shader Semper Fi's run never loaded (the two logs' `building pipeline` lines laid side by side), and the states seen with a shader pair in earlier levels say nothing of a shader not seen. Black Ops III's maps were not compared: the bots match started on Combine whatever map the console named.

So the step that is left, and not built: lists per level recorded by us on a Mali's paths and shipped with the app or fetched by the launcher (the keys alone, the two shaders' hashes and the state; the shaders' code is the title's and has to come from the player's own fastfiles, which the launcher reads already), queued when the title opens the level's fastfile and built on every thread the driver takes while the loading screen is shown. On the K56 that is 43 s (six threads) to 88 s (one) more of Combine's first load and 17 s of Semper Fi's, once: a later visit has them in the driver's cache (436 recorded pipelines ready in 0.5 s, `b-warm`). Not shown yet: that a list recorded on one device names another's pipelines (the formats and sample counts in a key follow the device's paths).

**Since then (7 December 2026): lists shipped with the app, used on the Adrenos too.** The step above is what `MW2_KNOWN_PIPELINES` became (`runtime/gpu/vulkan/known_pipelines.h`, [switches.md](switches.md)): a title's list of keys, written by `tools/known_pipelines.py` from first visits on fresh installs and built as the title's loader hands over each program. What was not shown is shown now, from the logs of first visits of the same scripted scenes on three devices (`building pipeline` lines laid side by side): **a key names the same pipeline on a Mali-G57 under Arm's r41, an Adreno 650 and an Adreno 740 under Turnip** -- The Bog: 208 (the Flip 2) and 216 (the Thor) of the K56's 224; Black Tuesday: 450 of the K56's 456 on the Thor; Shadows of Evil: 357 of the K56's 434 and of the Thor's 388, the rest where the scripted player went -- and what one device adds is what its settings draw: the sun's shadows, which the adaptive rule turned on mid-level on the Adrenos and never on the K56, brought 61 pipelines of their own in The Bog (the Flip 2, at 87 s) and 91 in Black Tuesday (the Thor, at 137 s). Those are marked in the list and built only where the shadows may come on. Black Ops III draws many of its programs with the generated parameter (294 of the 836 records of a Thor's Shadows of Evil cache had been superseded by such programs), so a list names those programs too. The other cache that hid a first run's cost: deleting `pipeline<_mp>.cache*` (the driver's) leaves `shader_cache<_mp>.bin` (the recorded list, with the programs' microcode, in the app's external files), whose pipelines the warm-up rebuilds behind the title screen (the Thor's Shadows of Evil: 502 in 8.4 s, 486 of them compiled by the driver, before the menus were through) -- so only a fresh install, which removes both, is a first run.

##### The interim: a Mali at driver r41 builds a first visit's pipelines side by side

From 4 December 2026 a first visit's pipelines are built side by side by default, where the evidence supports it, as the interim until the level's own list is built during loading (the step above, not built). It is three things that only work together (the look-ahead alone, with one creation at a time, kept the single compiler at pipelines nobody was waiting for yet, and six threads without it were given a frame's pipelines one wait at a time), set by one rule (`runtime/gpu/vulkan/parallel_pipelines.h`, ctest `parallel-pipelines`):

- the driver is given several creations at once (`MW2_ONE_PIPELINE_CREATION` defaults to 0 there) on the compile threads, all but one of the performance and efficiency cores, six at most (`MW2_COMPILE_THREADS`; 6 on the K56, `warmup: 6 threads for the pipelines draws wait for`);
- at a draw that misses its pipeline the renderer's (ring consumer's) thread reads the command stream on without running it, and the pipelines the draws after it will ask for go to those threads at once, in the frame's order (`MW2_MISS_LOOKAHEAD`; nothing is read in a frame that misses nothing);
- the same thread builds one of them itself while it stands still for another (`MW2_MISS_HELP`).

**Where it is on.** Only where it was measured: an Arm GPU (vendor 0x13B5) under driver release **r41** (the K56's r41p0) with at least two compile threads (and `MW2_ASYNC_PIPELINES` on, which the app sets). Not on any other chip (a Turnip is given several creations already, an Adreno's own driver is not touched; nothing changes there) and not on any other Mali release: a second creation thread crashed the compiler of a Mali-G52 and a G57 at r49p1 and hung a Mali-G68 MC4's in October 2026 (no release was kept), and the phones players report from run releases it was not measured on (a Galaxy A35's Mali-G68 is at r38p1; [mw2-recomp #2](https://github.com/yassinsolim/mw2-recomp/issues/2)): a hang at a level's first visit costs more than a halved freeze gains. A phone with fewer than two compile threads (`DefaultThreads`: the spare cores minus one, so two or fewer spare cores, or a processor of fewer than eight threads where threads are not held to cores, gives one) keeps the one thread and one creation it had, with the look-ahead off. **To try it on another Mali, one line in the game folder's `.env`: `MW2_PARALLEL_PIPELINES=1`** (release builds take that line, [above](#mesa-variables-and-diagnostic-switches-from-the-game-folders-env); `=0` turns it off where it is on), and the team wants the log either way: it says `vulkan: a Mali's first-visit pipelines are built side by side (a Mali, driver r41; driver release r41, 6 compile threads)`, or `built one at a time (a Mali driver other than r41: MW2_PARALLEL_PIPELINES=1 tries it; driver release r54, 6 compile threads)`, or `built side by side (MW2_PARALLEL_PIPELINES=1; ...)` where it was asked for, so a shared log tells what ran. The range is two constants (`kFirstRelease`, `kFirstRefusedRelease`); widening it is one line, after a phone of the release has run it. **Tested on one phone, the K56 (Mali-G57, r41p0).**

**Measured on the K56** (4 December 2026, Unisoc T620, Mali-G57, driver r41p0, six compile threads; `tools/visualqa` scenarios, a fresh install of the debug app before every run (empty shader cache and driver cache), the head `457e4850` against this branch, one run each unless said; frame log on; frames from the level's start (its console command, or the start of the run in a bots match) to 60 s into play; the phone began each run at 69 to 72 °C and throttled in every run alike):

| | longest world frame | frames over 1 s | seconds in frames over 100 ms | pipelines waited for (times, seconds) |
|---|---|---|---|---|
| Black Ops, Operation 40: head | 8.0 s | 4 | 48.8 | 69, 14.2 |
| Black Ops, Operation 40: branch | 3.3 s | 2 | 36.9 | 21, 5.4 |
| Black Ops, Nuketown bots: head | 19.4 s (the multiplayer menu's first frames, at 19 s) | 3 | 48.1 | 105, 20.9 |
| Black Ops, Nuketown bots: branch | 5.4 s (the same) | 3 | 44.9 | 51, 8.9 |
| Call of Duty 4, The Bog: head | 17.5 s | 1 | 22.1 | 87, 17.1 |
| Call of Duty 4, The Bog: branch (two runs) | 8.6 s and 7.4 s | 2 and 1 | 13.5 and 12.2 | 37 and 36, 7.2 and 6.1 |
| Call of Duty 4, Crash bots: head | 9.9 s | 1 | 13.7 | 56, 9.0 |
| Call of Duty 4, Crash bots: branch | 5.4 s | 1 | 11.2 | 22, 4.0 |

The wait is about halved (14.2 to 5.4 s, 20.9 to 8.9, 17.1 to 7.2 and 6.1, 9.0 to 4.0) and the longest frame with it (8.0 to 3.3 s, 19.4 to 5.4, 17.5 to 8.6 and 7.4, 9.9 to 5.4); it is not gone: every first visit still has a frame of 3 to 9 s, as the earlier measurements said it would (Black Ops III bots: 15.3 s as shipped, 8.6 and 9.8 s with six threads; World at War's Semper Fi 9.4 s against 5.0 s, [above](#a-first-visit-on-a-mali)). In the first 60 s after the log's "in play" the longest world frame was 0.16 to 0.59 s in all nine runs: the freeze falls in the load and at its end, before that mark. The frame rate after the 60 s is not told apart by one run each: 12.1 (head) and 9.8 (branch) in Operation 40, 11.3 and 12.8 in Nuketown, 24.8 and 26.0 (23.3 in the second run) in The Bog, 26.3 and 27.8 in Crash; the K56's GPU clock cap fell as low as 384 MHz (of 850) in every run, head and branch alike (mean cap 675 to 780 MHz in the head's runs, 661 to 744 in the branch's).

**The picture.** The harness failed the head's Operation 40 run for a black picture for 7.4 s and a frozen one for 3.8 and 6.4 s, and its Nuketown run for one frame 43 levels darker; the branch's runs failed for pacing only (the K56 is slow: every run of both fails that), with one note, a patch of light on a wall in a fight (`local-flicker`, not judged in a fight; the one picture kept was looked at). The recordings were not looked at frame by frame. No `HANG DETECTED`, no crash and no lost device in the nine runs.

**Cost.** Heat: the SoC's thermal zone 0 began at 69 to 72 °C and peaked at 86 to 88 °C on the branch's runs (87, 88, 86, 86, 86) and at 85 to 88 on the three head runs that sampled it (88, 85, 85), where the chip throttles itself in both: no difference larger than the runs' spread was seen, and none was measured for a whole session. Memory: the game's own "at most in memory" was 3.6 to 3.8 GB in Operation 40, 3.2 to 3.5 in Nuketown, 2.7 to 2.8 and 2.9 in The Bog and 2.6 to 2.6 in Crash (head to branch), so up to 0.3 GB more while the driver compiles on several threads at once, and the memory free in play, at least, 0.4 to 0.4, 0.8 to 0.6, 1.2 to 1.2 and 1.4 to 1.4 GB (Operation 40 has 0.4 GB left either way). One creation takes 644 to 667 ms of its thread with six threads against 181 ms alone (above): six threads build twice as many pipelines a second, not six times. A second visit is as before (the driver's cache answers every creation).

**Why it is on only at r41, and what is left.** The risk named when the look-ahead was merged off (3 December) is the one above: a second creation thread has crashed a Mali's compiler (r49p1) and hung one (a G68 MC4, October, no release kept), and the phones players report from run other releases (a Galaxy A35's Mali-G68 at r38p1), so it is on by default only on the release it was measured on, one phone, with no crash in eight runs of 3 December with two to six threads and none in nine of 4 December. Not tried: any other Mali phone or release, Modern Warfare 2, Modern Warfare 3, Advanced Warfare and Ghosts with it on (the earlier runs of Black Ops III and World at War named the switches by hand). A player on another Mali tries it with the one `.env` line above and shares the log. The full fix, per-level pipeline lists built during the loading screen, is the step above and starts after the release.

#### Modern Warfare 2 there: 60 frames a second

Modern Warfare 2 is lighter, and on this class it starts with the cap at 60 (`Prefs.fpsLimit`), without the sun's shadows, and with an 832x480 scene under its 1280x720 frame (`MW2_SCENE`, unset; the HUD and the menus keep the frame's size). Measured on the Flip 2 in its performance mode (the GPU's clock tops out at 670 MHz in either mode, and the GPU is what a frame waits for), Turnip v27.0.0-R2, over S.S.D.D.'s recorded flight with the player unhurt (`god`) unless said:

| | frames a second | frames on time (within 1.05 blanks) | GPU a frame |
|---|---|---|---|
| before: constants from the arena, 1024x600, no shadows | 43.1 | 31% | 21.2 ms |
| the same with the sun's shadows | 31.6 | 6% | 29.7 ms |
| pixel constants as a uniform block (below) | 54.4 | 55% | 15.4 ms |
| and the texture pages fix (`vk::textures`, the model lighting volume) | 54.9 | 57% | 15.3 ms |
| and an 832x480 scene: the defaults | 57.8 | 75% | 13.8 ms |
| a 768x448 scene instead | 57.3 | 70% | 12.7 ms |
| the defaults with the sun's shadows (`MW2_SHADOWS=1`) | 44.9 | 27% | 19.3 ms |
| the defaults, five minutes of that flight | 57.7 | 75% | 14.8 ms |
| the defaults, Terminal (a recorded walk, five minutes) | 59.3 | 92% | 13.7 ms |
| the defaults, Rust (three minutes) | 59.3 | 94% | 13.2 ms |
| the defaults, Team Player's flight, a third of its draws missing (below) | 53.9 | 45% | 11.7 ms |
| with vertex data kept from frame to frame (below): S.S.D.D., five minutes | 58.1 | 70% | 14.6 ms |
| Team Player's flight, all of it drawn | 48.9 | 42% | 12.9 ms |
| Terminal, five minutes | 59.7 | 95% | 13.8 ms |
| Rust, three minutes | 59.2 | 95% | 13.5 ms |
| after a vertex's loads were made fewer (below), 2026-11-20: S.S.D.D., five minutes | 59.9 | 91.5% | 13.7 ms |
| Team Player's flight | 52.5 | 57% | 16.3 ms |
| Terminal, 170 seconds | 59.3 | 95.5% | 13.4 ms |
| Rust, three minutes | 59.3 | 95.7% | 13.2 ms |
| with vertex data copied in host byte order (`MW2_HOST_ORDER`, below): S.S.D.D., five minutes | 59.8 | 92.0% | 13.7 ms |
| Team Player's flight | 52.6 | 56% | 16.3 ms |
| Terminal, 170 seconds | 59.5 | 94.8% | 13.3 ms |
| Rust, three minutes | 59.4 | 95.6% | 13.0 ms |
| with the pixel shaders' record as texels (`MW2_PIXEL_TEXELS`, below), 2026-11-21: S.S.D.D., five minutes | 59.9 | 93.4% | 10.1 ms |
| Team Player's flight | 59.5 | 87.9% | 11.4 ms |
| Terminal, five minutes | 60.0 | 97.5% | 9.4 ms |
| Rust, three minutes | 59.9 | 95.6% | 8.5 ms |

- **Where the time went.** A device without subgroup ballot in the fragment stage reads a draw's record a pixel at a time ([shaders.md](shaders.md#the-module-interface)), and every float constant a pixel shader read was a fetch from the arena's storage buffer: 46 to 59 buffer and texture fetches in a lit surface's pixel shader by the driver's own count (`MW2_SHADER_STATS`), of which the textures are six or eight. Read as constants of no value the frame took 16.1 ms instead of 22.4. They are a uniform block now (`MW2_PIXEL_UNIFORMS`), which the driver hands the shader without a fetch.
- **Merging is worth more than it was thought to cost.** `MW2_NO_MERGE=1` took S.S.D.D. from 40.5 frames a second to 28.4: about 210 hardware draws a frame against 2,900. Ending a run where the pixel constants change adds some hundred.
- **The scene's size.** With the constants out of the way the scene's pixels are 2.5 ms of its 9: 832x480 for 1024x600 gives back 1.5 ms, 768x448 another 1.1. The rest is its vertices, 60 to 70 fetches each, and they are what the flight's opening and Team Player wait for. A scene that changed its size with the load (it would be the renderer's to do: the title makes its targets once) would sit at its smallest exactly there, so none was built; nor an upscaling filter, whose twelve taps a pixel of the 1920x1080 screen are more fetches than the smaller scene saves [estimated, not measured].
- **Vertex data.** Turnip's storage buffers reach 128 MB, so there is no shadow of guest memory and every draw copied its vertex windows: by `simpleperf`, 48% of the ring consumer's time in Team Player was that `memcpy` (`WriteIndices` 7%, the textures' handles 13%). Worse, the copies of a Team Player frame did not fit a slot's share of the arena, and the draws after it was full were skipped: the far city and the sky, which is the black sky [MW2-ANDROID.md](MW2-ANDROID.md) had put down to the flight leaving the level. A slot now keeps the vertex data it copies while the title leaves it unwritten ([rendering.md](rendering.md#vertex-data-kept-without-the-shadow)): 4 MB a frame copied for 31, the consumer at 46% of its core for 76%, nothing skipped. With everything drawn Team Player's first half waits for the GPU, 27 ms a frame, at 35 to 44 frames a second.
- **Vertices are what is left.** A vertex shader of the world is 400 to 600 of the driver's instructions with 57 to 74 fetches (`MW2_SHADER_STATS`): 24 to 30 float constants, their blocks' places, ten dwords of vertex data, the record. The constants cannot go the pixel constants' way: 57% of the draws that join a run in Team Player and 78% in S.S.D.D. come with another vertex constant table, which as a state change would be 1,500 to 2,000 more hardware draws a frame, at 4 us each more than the fetches cost.
- **Fewer loads a vertex.** The table's places are now one load for each block of constants and the rest of a vertex's loads fewer ([shaders.md](shaders.md#the-module-interface)): 27 loads a vertex for 66. With that the table's last four rows: S.S.D.D. holds 60 for five minutes, and Team Player's flight went from 48.9 to 52.5 frames a second.
- **What Team Player still waits for.** At three fixed views of its opening the frame is 8,500 draws in some 1,000 hardware draws, 2.65 million indices, and 16.5 to 18 ms of GPU for the scene alone, at 41 to 44 frames a second. The scene at 512x300, 38% of the pixels, is 13.5 ms and 52.5 frames a second, so the pixels are 5 to 6 ms of it and the vertices 11 to 12, which no size of scene gives back; a 1024x600 scene costs 2 to 3 ms. Models at an eighth of their distances (`MW2_LOD_BIAS=8`, 22% fewer indices) give back under 1 ms, so detail at distance stays the console's here too. None of what follows moved those views by more than one run differs from the next (41 to 47 frames a second, the scene 15.4 to 18.0 ms):
  - Turnip's choice of where a pass is drawn: `TU_AUTOTUNE_ALGO=prefer_sysmem` 43.9, `profiled` 41.6, `TU_AUTOTUNE_FLAGS=tune_small` 44.5, `TU_DEBUG=sysmem` 42.9, `nobin` 41.9; `gmem` 32.7. The passes are in system memory already, where a vertex is shaded once.
  - `IR3_SHADER_DEBUG=noearlypreamble`: 42.4.
  - The low-resolution depth test (LRZ). `TU_DEBUG=perf` says Turnip gives it up at "Depth write + ALWAYS/NOT_EQUAL", twice a frame: the pair of clear rectangles the title opens the scene with, which this renderer draws. Answered with a clear of the depth image and the rectangles drawn for their colour alone, the message goes and nothing else changes (the scene 15.4 and 16.6 ms against 16.2 in Team Player, 10.45 against 10.5 in S.S.D.D.'s opening), as `TU_DEBUG=nolrz` changes nothing either: the title's own stencil tests and blended depth writes end LRZ's writes early in the pass ("Stencil may kill fragments", "Depth write + blending"). The rectangles are drawn as before.
  - Vertex buffers instead of loads from the arena (the `vertex-input` branch's builds): the scene 17.3 to 19.4 ms and the ring consumer at 65 to 80% of a core for 44.
  - Barriers: counted, 32 a frame (122,318 in 3,814 frames), every one a change of an image's layout between an attachment and a copy's source or destination, outside any pass. None is empty, so there is none to skip.
- **Vertex data in host byte order** ([rendering.md](rendering.md#vertex-data-in-host-byte-order)) is the one thing that moved Team Player's views: 42.9 and 42.5 frames a second to 44.9 and 46.2, the scene 17.0 ms to 15.8. It is the default wherever there is no shadow of guest memory, so there is nothing for this class to set. The flight as a whole is as it was, and 60 is not held there: its first half runs at 37 to 50. Modern Warfare 3 with it, at its limit of 30: Survival on Resistance from the menus 30.0 frames a second in play, Black Tuesday from Mission Select 29.7.
- **What a vertex shader costs there, and the arena as texels.** Turnip will say what it compiled a shader to (`MW2_SHADER_IR`, [switches.md](switches.md)). Two vertex shaders run three vertices in five of Team Player: the depth pass's, 207 instructions with 45 fetches in 21 registers, and the lit world's, 348 with 61 in 32. The depth pass's is its own binning variant, a position and nothing else, and the lit world's binning variant is 229 instructions with 48 fetches: the position alone is most of the work, and the outputs a pixel shader does not read are dropped by the driver already. The cost is how the arena is read: ir3 loads a storage buffer one dword a fetch on a 6xx, three instructions each, a vec4 four of them, and the loads waited on each other four deep. With the scene's every primitive put outside the clip volume (a test build), at 587 MHz, the scene's 9 passes are 3.9 ms with vertex shaders that compute nothing and 10.3 ms with the real ones reading only their vec4 as texels: some 6.4 ms of vertex shading, 4 of primitives, and the rest of the scene's 15 to 16 its pixels. So on this class under Turnip the vertex shaders read the arena as texels ([shaders.md](shaders.md#the-module-interface), `MW2_VERTEX_TEXELS`): the depth pass's shader is 99 instructions with 11 fetches in 10 registers, the lit world's 204 with 16 in 16, and the same culled scene is 7.5 ms, 3.5 of it vertex shading. Measured against `MW2_VERTEX_TEXELS=0` in the same build, the cache warm for each:

  | | without | with |
  |---|---|---|
  | Team Player's three heavy views, frames a second | 43.8, 44.2, 45.9 | 50.0, 51.5, 52.6, 53.5 |
  | their scene, GPU ms a frame | 15.7, 16.5, 16.8 | 12.5, 12.9, 13.2, 14.1 |
  | Team Player's flight: frames a second | 53.0, 52.9 | 56.6, 56.2 |
  | frames on time | 54.5%, 55.8% | 69.3%, 69.4% |
  | its first half | 45.5, 45.2 | 51.7, 50.1 |
  | its worst ten seconds | 41.1, 39.0 | 48.8, 46.8 |
  | GPU ms a frame | 16.1, 16.1 | 14.6, 14.8 |
  | S.S.D.D., four fixed views (cap 60): GPU ms a frame | 12.3, 12.5 | 11.0, 11.0 |

  With it, S.S.D.D. flown for five minutes is 59.9 frames a second with 93.7% of the frames on time (59.8 and 92.0% the day before), Terminal 59.8 and 96.0% (59.5 and 94.8%), Rust 59.5 and 95.8% (59.4 and 95.6%). The picture is the same: at four fixed views of S.S.D.D. 64.3 to 99.7% of the pixels are identical to the bit with and without, 65.3 to 99.7% between two runs without, and what differs is what moves. Team Player is still not a locked 60: its first half is 50, and what is left of its scene is some 3 ms of vertex shading, 3.5 of primitives and 6 of pixels.

  Modern Warfare 3 with and without, in the same build with the cache warm for each (`.dev`, levels started from the menus, Mission Select opened with `mis_cheat 1`). At its limit of 30 the limit is what shows; with the limit at 60 the chip is:

  | | without | with |
  |---|---|---|
  | Survival on Resistance, limit 30: frames a second | 30.0 | 30.0 |
  | frames within two display periods | 90.9% | 89.9% |
  | GPU ms a frame | 25.3 | 23.8 |
  | the same at its first spawn, limit 60: frames a second | 42.3 | 46.4 |
  | GPU ms a frame (the scene) | 23.5 (16.6) | 21.6 (15.3) |
  | Black Tuesday's opening, limit 30: frames a second | 29.6 | 29.8 |
  | frames within two display periods | 89.8% | 91.1% |
  | GPU ms a frame | 25.1 | 23.1 |
  | the same, limit 60: frames a second | 42.1 | 45.3 |
  | GPU ms a frame (the scene) | 22.4 (17.7) | 20.7 (16.1) |
  | Seatown with six bots, limit 30: frames a second | 30.0 | 30.0 |
  | frames within two display periods | 89.5% | 88.3% |
  | GPU ms a frame, from the same spawn | 20.0 | 18.3 |

  No run logged a renderer error, and the draws skipped are of the same kinds either way. The picture is the same: in the menus 53 to 100% of the pixels are identical to the bit with and without (99 to 100% in the campaign's at 30), 56 to 86% between two runs of one way, whose background drifts; at the first spawn of each level the mean difference of a pixel's channels is 1.2 to 5.1 of 255 with and without at 30, and 3.3 or more between two runs of one way: fire, smoke, the weapon's sway and the bots.
- **What a pixel shader costs there, and its record as texels** (2026-11-21, `MW2_PIXEL_TEXELS`, [shaders.md](shaders.md#the-module-interface)). The same reading of Turnip's assembly for the other stage: a lit surface's pixel shader in Team Player was 470 to 850 instructions with 26 to 44 fetches of single dwords of the storage buffer for its 7 to 13 textures -- the alpha test's four words, and for each texture its word of the record and two dwords of its fetch constant -- plus a `getsize`, two reciprocals and an `exp2` a texture. A test build that read the fetch constants and the sizes as nothing held 59 frames a second at the heavy views where there were 50. The record now has a texel for each texture with all of that in it, and a pixel fetches that and the alpha test's texel. In one build, each way with its pipelines cached:

  | | without | with |
  |---|---|---|
  | Team Player's two steady heavy views, frames a second | 48.6, 51.4; 51.2, 47.8 | 59.5, 59.1; 59.8, 59.5 |
  | GPU ms a frame there (the scene) | 18.3 (13.0), 19.1 (13.9) | 15.2 (11.2), 15.4 (11.3) |
  | the 1280x720 passes after the scene, GPU ms | 2.94 | 1.73 |
  | Team Player's flight: frames a second, on time (without: the build before) | 56.6, 69.3% | 59.5, 87.9% |
  | its first half | 51.2, 49.6 | 59.0 |
  | its worst ten seconds | 48.8, 46.8 | 57.3 |

  The table above has S.S.D.D., Terminal and Rust with it. The picture: four fixed views of S.S.D.D. against that morning's captures without, 66.9 to 92.6% of the pixels the same to the bit, 65.6 to 94.6% between two runs without, the differences in the same places (what moves). Without the switch the modules are the bytes they were: the build found all 1,133 pipelines of the cache made before the change. Counted on the way (`MW2_COUNT_PRIMITIVES`): a frame there is 8,200 draws and 860,000 triangles, 43% of them drawn for depth alone, 91% with back faces culled and 9% with none, as the title sets it; 537 draws are of one or two triangles and hold 927 triangles, so small draws are not where the triangles are. 525 of the 7,100 draws that join a run come with other textures or another alpha test, which is what handing the record to the pixel shader as a uniform block would cost in hardware draws; it was not built. The vertex shader without the window transform (a test build that left it out of every shader that reads a constant): the scene 11.2 ms against 11.3, inside what one run differs from the next, so there is no second form of the vertex shaders.

  Modern Warfare 3 with and without (`MW2_PIXEL_TEXELS=0`), one `.dev` build, the cache warm for each, the levels started from the menus as above:

  | | without | with |
  |---|---|---|
  | Survival on Resistance, limit 30: frames a second | 30.0 | 30.0 |
  | frames within two display periods | 91.8% | 91.5% |
  | GPU ms a frame (the scene) | 24.2 (16.9) | 18.2 (12.1) |
  | the same, limit 60: frames a second | 46.1 | 58.2 |
  | GPU ms a frame (the scene) | 21.6 (15.2) | 16.6 (11.2) |
  | Black Tuesday's opening, limit 30: frames a second | 29.8 | 30.0 |
  | frames within two display periods | 90.4% | 91.2% |
  | GPU ms a frame (the scene) | 22.9 (17.8) | 15.9 (11.6) |
  | the same, limit 60: frames a second | 46.3 | 55.8 |
  | GPU ms a frame (the scene) | 20.1 (15.5) | 15.0 (11.2) |

  No renderer error either way, the draws skipped of the same kinds. The picture: the menus' mean difference of a pixel's channels is 0.03 to 0.2 of 255 with and without, 0.05 to 0.6 between two runs of one way; in play (the weapon sways, the fires burn) 5.4 to 15 in Black Tuesday with and without against 4.0 to 17 and 4.8 to 22 between two runs of one way, and Survival's first spawn likewise.
- **Threads.** On the 865 the ring consumer has the prime core (cpu 7) to itself, and the title's threads, the recorder, the workers and the audio the three other Cortex-A77 (4 to 6). The one thread on the Cortex-A55 was the warm-up worker, at 44% of one: it wrote the driver's whole pipeline cache, 10 MB and more, to its file after every five pipelines it found there already, 147 times in a hundred seconds. It is written now when it has grown.
- **Joined segments** (`MW2_JOIN_SEGMENTS`, from the Thor's work) measure the same here, 13.8 against 13.6 ms: Turnip draws these passes in system memory, where a pass boundary costs little.
- **The sun's shadows** are 6 ms a frame after all of the above (21.5 ms with them at the console's scene, 15.3 without): 1.7 ms drawing the two cascades' 790 draws, 2.7 ms clearing and copying the 1024x2048 map between its passes, the rest resolves and the scene's own sampling. They stay off at 60; `MW2_SHADOWS=1` with the cap at 30 holds 30.
- **Drivers.** Turnip v27.0.0 of 2026-11-17 measured the same as the bundled R2 (22.1 against 22.4 ms before the changes); faux123 1.2.10 the same until the device was lost mid-level; mainline v32 and PurpleVK T30 slower (33 and 35 frames a second against 40, T30's own GPU clock under-reporting). Qualcomm's driver (Vulkan 1.1.128) does run the renderer, through the render-pass fallback: 39.6 frames a second, with the faults [MW2-ANDROID.md](MW2-ANDROID.md) lists. `TU_DEBUG=sysmem` is what Turnip already chooses for nearly every pass (17.6 against 18.3 ms); `gmem` costs 5 ms. At Team Player's three views later: TurnipZ 0.4.0, a fork for this chip, the same as R2 (44.4 frames a second, the scene 16.6 ms); K11MCH1's Turnip 24.1.0 R18 for a6xx 32.1, the scene 25 ms. The bundled R2 stays.
- **Image compression stays off, and is not what is missing.** The reset is put down to compressed images that are also copied from (`VK_IMAGE_USAGE_TRANSFER_SRC_BIT`, nckstwrt/NetherSX2-Turnip issue 70). The bundled Turnip takes `VK_EXT_image_compression_control`, so a test build left the compression on (`MW2_ADRENO6_UBWC=1`) and asked for it off image by image, all but one class at a time. At Team Player's three views, against 45.9 frames a second and a scene of 16.0 ms without compression in the same sitting: the textures alone compressed 41.6 and 17.7 ms, the colour targets 44.0 and 16.6, the depth targets 45.1 and 16.4, the images resolves are copied into 44.2 and 16.7, all four 45.3 and 16.3, and every image (the switch alone) 42.8 and 17.7. Nothing gained, which is the vertices again; and no reset in those six starts of a Modern Warfare 2 level, where Modern Warfare 3's Survival had one at every start. `noubwc` stays for both games, and the test build's switch was not kept.
- **The modes and the clocks.** In the device's standard mode the baseline ran at 42.3 frames a second and 23.1 ms of GPU a frame, in its performance mode at 40.5 and 22.4 (the same flight, before the changes and before the player was kept unhurt): the GPU, at the same 670 MHz in both, was the limit, not the processor. `/sys/class/kgsl/kgsl-3d0/gpuclk` read every four seconds of play is 670 MHz, the device's `max_gpuclk`, in seven readings of eight where the frame is late (Team Player) and four of five where the cap is held (S.S.D.D.), 587 in the rest, with the chip 83 to 89% busy; the fast cores reach their 2,419 and 2,842 MHz. There is nothing above that for a performance hint to ask for. In the five-minute runs the GPU's zone reached 63 C, the processor's 72, the skin's 52.

### Adreno 7xx (Snapdragon 8 Gen 2 class)

Measured on the AYN Thor (Adreno 740, 120 Hz, the bundled Turnip v27.0.0-R2), 2026-11-21, `.dev` builds with the limit at 120.

- **The arena as texels is the default there too** (`MW2_VERTEX_TEXELS`, `MW2_PIXEL_TEXELS`, [shaders.md](shaders.md#the-module-interface)): on every Adreno under Turnip, where it was the 6xx alone. Turnip's compiler has a load of several dwords from the 7xx on, and the texels are faster all the same. GPU time a frame and frames a second, two runs each way after one to fill the pipeline cache, switched in one build:

  | | neither | vertex | pixel | both |
  |---|---|---|---|---|
  | S.S.D.D.'s opening | 9.08 ms, 99.8 | 7.88 ms, 104.3 | 8.69 ms, 101.6 | 7.43 ms, 106.1 |
  | S.S.D.D., four fixed views | 6.49 ms, 117.3 | 5.89 ms, 117.6 | | 5.63 ms, 118.1 |
  | Team Player's three heavy views | 13.16 ms, 70.2 | 11.19 ms, 73.2 | 12.22 ms, 73.5 | 10.35 ms, 73.5 |
  | Rust (at the limit) | 6.48 ms, 119.0 | 5.99 ms, 118.8 | 6.36 ms, 119.0 | 5.54 ms, 119.0 |
  | Modern Warfare 3, Survival on Resistance | 10.87 ms, 86.7 | 9.17 ms, 102.6 | 10.23 ms, 91.0 | 8.52 ms, 107.8 |

  Both together are 13 to 22% less GPU time everywhere. Team Player's views gain little in frames a second because the ring consumer is their limit there (87 to 95% of its core). The picture is the same: at S.S.D.D.'s four views 68.2 to 99.1% of the pixels are identical to the bit with both and with neither, 68.3 to 99.1% between two runs with neither; Modern Warfare 3's menus 96.9 to 100%; in play what differs is what moves. No run logged a renderer error.
- **No draw is skipped for want of arena** ([rendering.md](rendering.md#a-frame-larger-than-its-slots-share)). Team Player's flight skipped 34,197 draws as `frame arena full` on this device, and 8,486 on the Retroid Pocket Flip 2: frames with the far buildings and the sky missing, at the level's start, after each checkpoint loaded again and whenever a slot's kept vertex data had filled its share. With a draw made in the next slot when its own is full, and the vertex data kept by block, the same flight skips none on either device (1 or 2 draws made in the next slot, no slot letting its copies go, 61 to 72 MB kept at most), nor do five minutes of S.S.D.D. or Modern Warfare 3's Survival.
- **No sun shadows above 60, in every title** (`MW2_SHADOWS`, unset; the app's Sun shadows setting gives them back). This was the rule until 26 November 2026; unset is now what the frames are measured to have room for ([above](#what-a-device-is-given-and-what-it-is-measured-for)), which at 120 is the same answer but for a level's lightest views, for the reasons measured here. Modern Warfare 3 first: Under the limit of 120 the ring consumer is what a frame waits for (98% of its core at work, 2% of that waiting for the chip), and the shadow maps' passes are three in ten of the draws it parses. Five minutes each, caches full:

  | Modern Warfare 3, limit 120 | frames a second | frames on time | stutters |
  |---|---|---|---|
  | Survival (Resistance), with shadows | 106.0 | 36.6% | 1,291 |
  | Survival, without | 118.2 | 86.7% | 122 |
  | Black Tuesday, with | 114.9 | 78.1% | 490 |
  | Black Tuesday, without | 118.4 | 89.5% | 183 |

  A smaller scene does nothing for it with the shadows on (832x480: 106.2 frames a second in Survival's first minute against 107.1) and little without them (116.2 against 114.5), so the scene stays the console's there. Call of Duty 4 and Advanced Warfare are built as that title's kind and have had the same default since they ran here.

  Modern Warfare 2 kept its shadows at first, S.S.D.D.'s flight being 115.9 with them, and has the same default since 26 November 2026: the scenes that held it furthest from 120 are the ones the shadows cost most, in the ring consumer's draws and in the chip's time alike. The same build with `MW2_SHADOWS=1` and without, 100 to 160 s of play each, caches full (both with `MW2_PRESENT_AT_BLANK=1`, below; the table at the end of this section is without it):

  | Modern Warfare 2, limit 120 | frames a second | frames on time | seconds under 115 | stutters | GPU a frame |
  |---|---|---|---|---|---|
  | Team Player's three heavy views, with shadows | 93.0, 84.1, 81.2 | 0.9, 0 and 0% | all | | 9.6 to 10.4 ms |
  | the same, without | 105.8, 98.4, 93.9 | 33.4, 2.0 and 0.5% | all | | 7.1 to 8.0 ms |
  | S.S.D.D., with | 115.2 | 76.4% | 51 of 160 | 127 | 5.7 ms |
  | S.S.D.D., without | 118.6 | 88.3% | 6 of 160 | 39 | 4.5 ms |
  | The Gulag, with | 110.7 | 69.2% | 62 of 160 | 752 | 6.7 ms |
  | The Gulag, without | 112.6 | 83.0% | 23 of 160 | 150 | 5.3 ms |

  The picture is the title's own with `sm_enable 0`, looked at in each of those scenes: nothing is missing but the sun's shadows (S.S.D.D.'s camouflage nets cast none on the ground; the soldiers and the vehicles keep the shading the title gives them).
- **A screen the system holds at 60.** The Thor's display setting (`peak_refresh_rate` and `min_refresh_rate`, which its dual-screen assistant writes, and wrote 60 into after a restart) outranks an app's request for a mode, so the limit of 120 it starts with ran on a 60 Hz screen: 125 frames drawn a second by the title's limiter to show 60 of them. A limit above the display's rate is paced by the display now, one frame a blank ([switches.md](switches.md), `MW2_FPS_LIMIT`), and the app says once at the start of a run that the screen is set to 60 Hz and where to change it.
- **What is still under 120** (24 and 25 November 2026, `c9b669d`, the bundled Turnip, caches full, 100 to 120 s of play in each: campaign levels from the console with the scripted walk, multiplayer hosted with six bots; `MW2_REPORT_SECONDS=1`). Frames on time are those within 1.05 blanks of the one before, where 88 to 90% is what a run at the limit measures; the threads are in % of one core, and in brackets the share of the time a thread stood ready with no core to run on.

  | | frames a second | on time | GPU a frame | ring consumer | recorder | main thread | what holds it |
  |---|---|---|---|---|---|---|---|
  | MW2, S.S.D.D. | 118.0 | 84.4% | 5.6 ms | 58 | 19 (21) | 35 | at the limit but for seconds at 105 to 114 |
  | MW2, Team Player's three heavy views | 79.0 to 81.6 | 2.7% | 10.0 to 10.3 ms | 96 to 97 | 27 (35 to 38) | 44 (14 to 16) | the ring consumer, 11.8 to 12.6 ms a frame; then the GPU |
  | MW2, The Gulag | 113.1 | 74.2% | 6.6 ms | 70 | 26 (28) | 41 (12) | 20 s of 120 at 76 to 86: the consumer 11.2 to 12.8 ms and the GPU 9.8 to 10.9 ms a frame there |
  | MW2, Just Like Old Times (`af_caves`) | 119.0 | 89.2% | 6.0 ms | 29 | 15 (8) | 33 (3) | nothing |
  | MW2, Rust with bots | 119.0 | 89.4% | 6.2 ms | 49 | 22 (15) | 34 (8) | nothing |
  | MW3, Black Tuesday (27 s) | 118.4 | 89.9% | 5.9 ms | 39 | 23 (20) | 35 (6) | nothing |
  | MW3, Scorched Earth (`sp_berlin`) | 119.1 | 89.3% | 4.7 ms | 20 | 14 (9) | 24 (4) | nothing |
  | MW3, Mind the Gap | 119.1 | 89.0% | 2.9 ms | under 5 | 5 | 19 (1) | nothing |
  | MW3, Seatown with bots | 118.9 | 89.4% | 4.7 ms | 40 | 20 (20) | 41 | nothing |
  | CoD4, Crew Expendable | 119.1 | 89.6% | 3.4 ms | 19 | 11 (3) | 32 (1) | nothing |
  | CoD4, Charlie Don't Surf | 116.7 | 83.0% | 4.5 ms | 38 | 15 (15) | 40 (5) | 10 s at 89 to 110 with the GPU at 4 to 5 ms: the title (one of its threads at 45) |
  | CoD4, The Bog (`bog_b`) | 118.7 | 89.4% | 4.2 ms | 29 | 14 (9) | 43 (3) | nothing |
  | CoD4, Crash with bots | 119.0 | 88.9% | 2.9 ms | 18 | 10 (2) | 31 (1) | nothing |
  | AW, Induction (`seoul`) | 119.1 | 89.1% | 3.6 ms | 16 | 11 (2) | 28 (2) | nothing |
  | AW, Traffic (`lagos`) | 119.0 | 89.1% | 6.6 ms | 48 | 26 (22) | 50 (7) | nothing; five of the title's threads at 39 to 42 each |
  | AW, a match with bots | 119.0 | 89.6% | 3.8 ms | 27 | under 18 (4) | 39 (3) | nothing |

  Advanced Warfare's Fusion, measured apart over seven minutes, is 116.1 with 80.7% on time, held by the title's own threads ([AW-BRINGUP.md](AW-BRINGUP.md)). No scene waits for the recorder thread, and none for the GPU alone: the ring consumer waited 0% of its time for either in every run. In Team Player's views and the Gulag's heavy seconds the GPU's 10 ms would hold the frame at about 100 if the consumer were out of the way; of those 10 ms the scene's pixels are about 1.5 (a 512x300 scene: 9.2 ms), the sun's shadows 2.3 (without them 7.96 ms and 97.4 frames a second), copies, resolves and clears 1.2, and the rest is the scene's 2.6 million indices a frame. The clocks were never held back: the prime core at 3187 MHz and the three performance cores at 2707 to 2803 in every sample (their cap went from 2803 to 2707 once the board passed 60 C and stayed), the GPU between 615 and 680 MHz under a cap of 680. Over ten minutes at Team Player's first view the hottest processor zone stayed at 88 to 91 C, the GPU at 73 to 78 C and the board at 60 to 65 C, and the frame rate went from 80.1 in the second minute to 77.0 in the last four (the GPU's time a frame 10.3 to 10.6 ms); ten minutes of a Seatown match held 119.9 to 120.0 each minute at 88 to 92 C, and ten of Charlie Don't Surf 120.0 after its first minute.
- **Drivers at 120** (Team Player's three views, 50 s, frames a second and GPU a frame; two or three runs each after one that compiled the pipelines). None is faster than the bundled one, so it stays.

  | driver | frames a second | GPU a frame | recorder thread |
  |---|---|---|---|
  | Turnip v27.0.0-R2 (Mesa 27.0.0-devel `2648b2059f`), bundled | 77.8 to 80.2 | 10.1 to 10.3 ms | 27 to 28 |
  | Mesa 26.3.1 (`fec8830e9c`), the latest release, built here | 77.7 to 77.9 | 10.4 ms | 27 |
  | Mesa main (`6c1030248a`, 24 November 2026), built here | 79.1 to 80.2 | 10.0 to 10.2 ms | 27 |
  | the same with `enable_tp_ubwc_flag_hint` for the 740 | 78.8 to 79.1 | 10.2 to 10.4 ms | 27 to 28 |
  | Qualcomm's own (v676, Vulkan 1.3), through render passes | 37.4 | 26.9 ms | 19 to 20 |

  Mesa main against the bundled one elsewhere: Advanced Warfare's Traffic 119.1 and 118.1 against 119.1 and 119.1 (6.6 to 6.7 ms of GPU both), Modern Warfare 3's Scorched Earth 119.1 both (4.5 to 4.6 ms). The builds were made with the NDK's clang for `armv8.2-a` (a build for `cortex-a715` stopped on an instruction this kernel does not allow), the KGSL backend, release. Turnip's own switches on the bundled driver, against 78.0 and 10.3 ms: `TU_DEBUG=noubwc` 72.7 and 11.6 ms (image compression is on for the 740 and is worth 1.3 ms; it never reset this device), `gmem` 67.8 and 14.7 ms, `nolrz` 77.7, `hiprio` 78.3, `TU_AUTOTUNE_ALGO=prefer_sysmem` 77.2, `profiled` 78.6. BC textures are sampled by the chip under Turnip already ([textures.md](textures.md)).
- **The renderer's other ways, measured there and left as they are** (the same views, against 78.0 frames a second and 10.3 ms): graphics pipeline libraries on the bundled Turnip (`MW2_FORCE_PIPELINE_LIBRARIES=1`) 77.8 and 10.4 ms once the cache is full, 15 s of shader translation at a draw on the first visit; render passes in place of dynamic rendering (`MW2_FORCE_LEGACY_RENDERING=1`) 76.8 and 11.0 ms, the recorder thread at 36% of a core for 27; a rendering instance for every segment (`MW2_JOIN_SEGMENTS=0`) 77.0 and 10.9 ms, the recorder at 36; the console's multisampling (`MW2_NO_MSAA=0`) 76.3 and 10.6 ms. Descriptor buffers and push descriptors were not built: every texture is in one set that stays bound and a draw's record is in the frame arena, so a draw writes no descriptor (none shows in the ring consumer's or the recorder's profile). Nor were pixel shaders of lower precision: the pixels are 1.5 ms of the 10.
- **The ring consumer's copies on a second thread, built and not kept** (25 November 2026, `61ca59d` with the game code of `999bd0b`, the same three views; on that build they run at 92 to 95, 84 to 85 and 82 to 84 frames a second, three runs). By `simpleperf` the consumer's 12 ms a frame there are the draws' indices encoded into the index stream (15%: 13 to 15 MB of them a frame), vertex windows copied into the arena (14%: 14 to 16 MB a frame in these views that no slot keeps, 82% of it in pages the title goes on writing -- its soldiers' skinned vertices -- and the rest written since it was kept), the textures' lookups at each of the frame's 55 to 60 segments (9%), and the parse and the draws' own state. The two copies have nothing to decide, so a thread of the performance cores was given them, the consumer making what was still queued itself before each submission and each point where the title is told draws are done (74 a frame), with a table of each index buffer's lowest and highest index under the write watch so the consumer read no index. The views fell to 88 to 91, 82 and 77 to 79 (three runs): the consumer was at work 89 to 92% of the time for 96, but the copier stood ready with no core 43 to 48% of the time and the title's own threads a few points longer than before; the four performance cores are full (the title's main thread and five more of its own, and the recorder), and the three efficiency cores are a quarter as fast. A draw's vertex window shared with the draws after it up to the next such point saved 1 MB of the 9.3 copied a frame over the run and nothing that could be told from the spread between runs (81.3 and 79.8 against 79.8 and 78.8 frames a second over the run), so the copies stay each draw's own.
- **One frame handed over at each blank, measured and left for whoever asks** (`MW2_PRESENT_AT_BLANK=1`). Where the display paces the title the presenter gives the swapchain every frame as it comes and waits where its queue is full; a full queue is a frame of delay, and a frame of room. With the switch it hands over one frame for each blank the system's Choreographer announces (`runtime/android/blank.cpp`), so the queue stays empty while every frame comes inside its blank. By `dumpsys SurfaceFlinger --latency` over 125 frames at a time, three times in each run of 100 to 160 s, a frame was on the screen so many milliseconds after the chip had finished it:

  | scene, limit 120 | as they come: frames a second, seconds under 115, to the screen | one a blank: frames a second, seconds under 115, to the screen |
  |---|---|---|
  | MW2, Just Like Old Times | 119.0, 1, 33.0 to 33.2 ms | 119.0, 0, 23.5 ms |
  | MW3, Black Tuesday | 118.4, 5, 26.2 to 33.3 ms | 118.5, 2, 17.1 to 23.6 ms |
  | MW3, Mind the Gap | 119.0, 0, 32.9 to 33.4 ms | 118.7, 0, 23.5 to 23.6 ms |
  | CoD4, Crew Expendable | 119.1, 0, 33.2 ms | 119.0, 0, 23.5 then 33.0 and 33.1 ms |
  | CoD4, The Bog | | 118.8, 0, 31.9 ms |
  | AW, a match with bots | 119.1, 0, 32.8 ms | 119.1, 0, 23.5 ms |
  | AW, Traffic, three runs of each in turn | 119.1, 119.1 and 119.0; 0, 0 and 0; 32.6 to 33.3 ms | 117.5, 118.1 and 118.9; 12, 8 and 1; 23.5 then 31.8 to 32.0 ms in two of the three |

  Ten milliseconds sooner where the scene is light, a frame at every blank either way. Where some frames take longer than a blank -- Traffic, the renderer's thread at 7.5 of the 8.3 ms -- the full queue is what shows a frame at the blank such a frame misses, and without it each is a blank with no new frame: 21 to 32 stutters in Traffic as they come, 33 to 96 one a blank. A frame handed over late also stays in the queue behind the next, so the delay is the old one again until another frame is late (Crew Expendable, The Bog, Traffic); a blank skipped on purpose to empty it was built and cost more stutters than it saved (48 for 8 in Traffic). What is to be held here is the frame rate, so the switch is off unless asked for, on every chip. The MAILBOX present mode (`MW2_PRESENT_MODE=mailbox`) measures 23.5 to 25 ms as well, but leaves the title drawing 122.4 frames a second for the 120 the screen shows.
- **Before and after, on the merged build** (26 November 2026, the bundled Turnip, caches full, 100 to 160 s of play each; before is the same build with `MW2_SHADOWS=1`). Frames a second, frames on time, seconds under 115 of those played, stutters:

  | scene, limit 120 | before | after |
  |---|---|---|
  | MW2, Team Player's three heavy views (frames a second in each, GPU a frame) | 90.3, 82.4, 80.4 (9.6 ms) | 111.5, 102.1, 101.8 (7.7 ms) |
  | MW2, S.S.D.D. | 116.0, 81.1%, 39 of 162, 106 | 119.0, 93.7%, 0 of 161, 12 |
  | MW2, The Gulag | 110.6, 71.1%, 63 of 160, 732 | 116.9, 86.5%, 17 of 160, 105 |
  | MW2, Just Like Old Times | 119.0, 94.5%, 1 of 160, 4 | 119.1, 94.6%, 0 of 160, 3 |
  | MW2, Rust with bots | 119.1, 94.3%, 0 of 163, 3 | 119.1, 94.1%, 0 of 162, 5 |
  | MW3, Black Tuesday | 118.4, 91.6%, 5 of 100, 37 | the same code |
  | MW3, Scorched Earth | 115.5, 84.0%, 20 of 103, 143 | the same code |
  | MW3, Mind the Gap | 119.0, 93.3%, 0 of 99, 0 | the same code |
  | MW3, Seatown with bots | 118.9, 94.8%, 2 of 165, 53 | the same code |
  | CoD4, Crew Expendable | 119.1, 93.7%, 0 of 127, 3 | the same code |
  | CoD4, Charlie Don't Surf | 115.2, 88.3%, 13 of 121, 68 | the same code |
  | AW, Traffic | 119.0, 95.1%, 0 of 97, 21 | the same code |
  | AW, a match with bots | 119.1, 94.4%, 0 of 216, 22 | the same code |

  Long runs on the branch's builds, the clocks and temperatures read every three seconds: Modern Warfare 2 at Team Player's three views for 26 minutes ran at 92.5 frames a second in the first five and 87.6 in the last (77.8 and 72.0 with the shadows, the day before), Modern Warfare 3's Scorched Earth for 24 minutes of play, started again every 400 s, at 117.9 (118.2 to 119.8 by five minutes), Advanced Warfare's Traffic for 30 minutes at 117.0 (119.6 in the first five, 116.6 to 117.1 after). In all three the prime core's limit stayed 3187 MHz, the performance cores' 2707 and the GPU's 680 (its clock 615 to 666), the hottest core read 90 to 93 C, the GPU 75 to 81 C and the board 63 to 67 C; the device did not restart, the kernel logged no GPU fault and no run lost its Vulkan device. The first and the last of the three ran with `MW2_PRESENT_AT_BLANK=1`. Call of Duty 4 was not run that long.

---

## 7. Building from Source

### Prerequisites
- **JDK 17**.
- **Android SDK** with **NDK 28.2.13676358** (`platforms;android-35`).
- CMake 3.22.1+.
- Python 3.10+.

### Local Build Steps

```sh
# 1. Recompile Xbox 360 executables to C++ on your desktop
TITLE=sp ./build.sh
TITLE=mp ./build.sh

# 2. Fetch third-party dependencies (libadrenotools)
./android/fetch_deps.sh

# 3. Compile the Campaign APK (TU0)
cd android
./gradlew assembleCampaignTu0Release

# Or compile the Multiplayer APK:
./gradlew assembleMultiplayerTu0Release

# TU6 variants append Tu6 (needs TU6 recompiled trees; CI does this):
./gradlew assembleCampaignTu6Release assembleMultiplayerTu6Release
```

The compiled APK will be located at:
- `android/app/build/outputs/apk/campaignTu0/release/*.apk`
- `android/app/build/outputs/apk/multiplayerTu0/release/*.apk`

### GitHub Actions CI
The workflow in [.github/workflows/android.yml](../.github/workflows/android.yml) automates APK builds:
1. Navigate to **Actions** → **android** → **Run workflow**.
2. Supply a direct URL to your game disc archive or executables.
3. The runner builds with `ccache` and publishes the signed APK as a build artifact.

---

## 8. Game Files & Installation Workflow

The app does not bundle game files. The player provides an Xbox 360 disc image (`.iso`) of their own disc.

### The guided setup (`Setup.kt`, `SetupActivity.kt`)

A new player is taken from the first start to a game by one button. Until the
game can be played the launcher's large button is **SET UP THE GAME** (then
**CONTINUE SETUP**, or **BUILDING THE GAME · 43%** while a build runs), and the
setup opens by itself once for each start of the launcher until it has been
through. It is numbered screens, each one sentence and one large button:

1. **Pick your disc image.** An image of this game on the device or a memory
   card is offered by name (`DiscImage.search`, where the app may list
   folders); **CHOOSE THE .ISO FILE** is the system's picker, which needs no
   permission, and **Look in a folder** the app's browser. The image is told
   by what is in it before anything else is done (`DiscImage.inspect`, the
   title number in its executable): "This is Advanced Warfare. This app is
   for Modern Warfare 3.", an image with the multiplayer cut out, a version
   the app has no tables for, a document that is no file on the device. The
   game is then set up to play from the image where it lies, which copies
   the two executables and takes a second (the runtime's installer).
   Advanced Warfare's second disc is taken from beside the first, or asked
   for in the same step.
2. **Build the game.** `GameBuildService` builds both titles' game code
   ([ondevice-build.md](ondevice-build.md)); the screen shows one bar
   (`Setup.percent`: the download, the preparing, the compiling, the
   linking), the minutes left, and what Android asks about the toolchain
   package in the order it asks it. Leaving the app leaves the notification
   with the same line, and a tap on it comes back to where the player was. A
   failure is one sentence (no room, no network, the build tools refused, or
   "The build stopped"), **RETRY** and **Share log** under it.

   **When Android's install question never comes or is never answered**
   (`ToolsHelp.kt`, `ToolchainInstall.kt`). Some phones never put up the
   question about the build tools (a Poco X8 Pro on HyperOS, aw#16, which also
   ends the app when the install permission changes: `SetupResume`; a TECNO KM7
   on Android 15, bo3#3, "Android did not answer the install" after 444 s;
   aw#17), or put it where nobody can answer it. Players who installed
   `recomp-toolchain.apk` by hand (the release `toolchain-v3` of
   `yassinsolim/mw3-recomp`, `setup/toolchain.json`) got through. The screen
   (the guided setup's build step, and Repair / rebuild's dialog) tells
   `ToolsHelp.stateOf` from facts that outlive the process:

   | state | when | the screen |
   |---|---|---|
   | stuck, failed | `ToolchainInstall.refused` is set: the installer refused, or nothing answered in 3 minutes (a download that did not come is not this: it keeps its own sentence about the connection) | "Android did not install the build tools (<Android's words>). On some phones its install question never appears, or it can't be answered. Nothing is wrong with your disc or your files." |
   | stuck, unanswered | Android's question has waited 90 s (`ToolsHelp.PATIENCE_MS`) for the player | the same, from "Android's question about installing the build tools has waited a while for your answer" |
   | carry on | the package is installed and a refusal or a question is left over | none: the leftovers are dropped (`ToolchainInstall.reset`) and the build starts again |

   In the two stuck states three buttons stand under it, with two lines of steps
   ("1. Tap Install by hand: your browser downloads recomp-toolchain.apk. 2.
   Open the downloaded file and tap Install, then come back here: the build
   carries on by itself."): **TRY AGAIN** (shows Android's question again; where
   that was already done once, a new session and so a new question, or after a
   refusal the build again), **Open install settings** (this app's own "install
   unknown apps" switch, `ACTION_MANAGE_UNKNOWN_APP_SOURCES`) and **Install by
   hand** (the release's file in the browser). Whenever a screen of the app comes
   to the front, and twice a second on the setup's, `ToolsHelp.carryOnIfInstalled`
   looks for the package and carries on. The HyperOS resume (`SetupResume`) is
   unchanged. `ToolsHelpTest` has the states and the buttons.
3. **Optional: add your DLC**, once, with **CONTINUE WITHOUT DLC**.

Then **PLAY**. Nothing of this is kept apart from the facts on the device
(the executables in the game folder, the images readable, the game code this
version runs: `Setup.step`), so a setup left half-way, ended by the system or
failed is at the same step the next time, and an app updated over an older
one with the game set up opens on the launcher as before. Measured from a
fresh install on the Retroid Pocket Flip 2 (26 November 2026, an image in
Download, the toolchain package not installed): Modern Warfare 2 from the
first screen to Play in about 8 minutes, 5 min 14 s of it the build, with
three questions of Android's on the way (notifications, "install unknown
apps", "install this app"); Call of Duty 4's build 3 min 49 s.

The launcher after setup is **PLAY**, a line of status ("Ready - campaign
and multiplayer installed") and three groups: *Play options* (Multiplayer,
Bots, and Exo Zombies or the map packs' Special Ops where there are any),
*Extras* (Add DLC, Mods) and *Help and settings* (Graphics driver, Settings,
Log, Report a problem, Check for updates, Repair / rebuild, Quit). **Repair /
rebuild** leads to the two screens the setup runs for the player
(`InstallActivity.kt`: another image, the files copied into the app, a folder
of extracted files; `BuildActivity.kt`: the build with its steps, pausing).
The apps of one title (the older `campaign`, `multiplayer` and `mw3mp`
flavours) keep the install screen on the large button.

The first run of a game shows one screen over it (`GameHelp.kt`): Menu at
the top right or Select and Start together, where the settings are, how to
quit; **OK** or A closes it, **Don't show again** or Y for good.

- **Game folder**: `/sdcard/Android/data/com.mw2.recomp.sp/files/game/` holds the executables and the picture (11 MB) of a game played from its image, or every file of one that was copied in; mods, camouflage packs and an update's files are there either way.
- **Saves Location**: Campaign and profile saves are stored in:
  `/sdcard/Android/data/com.mw2.recomp.sp/files/saves/`
- **Start-screen artwork** (`DiscArt.kt`): every disc has `nxeart` at its root, the package the console's dashboard takes the game's backdrop from. The installer copies it with the game files; the launcher takes `nxebg.jpg` (1920x1080) out of it once, keeps it in the app's private folder (`files/art/`), and draws it behind the menu under a scrim (`BackdropView.kt`), cropped about its middle on a screen that is not 16:9. It is never in the APK or the repository: without the game files, or with a package it cannot read, the launcher keeps its own haze.
- **Home-screen icon and name**: always the project's own emblem, never the game's art: a reticle ring with ticks on gunmetal, one for each game. Each game's adaptive icon (background, foreground and the themed icons' monochrome layer, `src/<flavour>/res/drawable`; `main`'s is Modern Warfare 2's) has the game's colour on its ring and background, the mark the emblem always had for it, small above (three, two or one stencil bars for the Modern Warfare games, a chevron for Advanced Warfare, a diamond for Black Ops III), and the game's short name on a plate across the ring, in Oxanium ExtraBold (SIL OFL 1.1, `third_party/fonts`). `tools/app_icons.py` writes all of them, and `--preview <png>` draws them side by side as a home screen and at 48 dp, beside the emblem as it was. The name under the icon is the short one, `app_name` (`MW3 Port`, `CoD4 Port`, `AW Port`); a build under another package says its suffix there instead (`MW3 (.vq)`). The full title (`game_title`, `CoD: Modern Warfare 3`) is what the app shows itself: the running game's notification, the update's download and the reports.

### The game files

Two ways, chosen on the install screen (`InstallActivity.kt`) and changed later from **Settings → Files → Change where the game is read from**:

- **Play from the disc image** (the default). The runtime lays the image under the game folder and reads the game's files out of it where it lies ([runtime.md](runtime.md#files)); the installer checks the executables and copies only them and `nxeart`. The image has to stay where it is. The app keeps it as a path, or, for one chosen with the Files app, as the document's address with the picker's permission kept (`DiscImage.kt`): the game's process opens the document and hands the runtime the descriptor, so an image on a memory card needs no all-files access. When the image is gone (deleted, moved, the card out), the launcher says so and offers the install screen, and a run started anyway ends with the same sentence.
- **Copy the game files into the app**, about 7 GB, from an image or a folder of a disc's files; the source is not needed afterwards. Going from copied to the image, the app offers to delete the copies (the files of the image's names and sizes; anything else in the folder stays).

Writable data is the app's in both: saves, settings, the shader and pipeline caches, `camos/`, `mods/`, `dlc/` ([dlc.md](dlc.md)).

Measured on a Retroid Pocket Flip 2 (Snapdragon 865, UFS; the memory card exFAT at 59 MB/s sequential), from the level's console command to the first frame of play, with the file cache pushed out before each run by reading 16 GB of other files (8 GB of memory); two or three runs each:

| | image, device storage | image, memory card | copied files |
|---|---|---|---|
| Modern Warfare 2, S.S.D.D. (51 MB fastfile) | 3.6 s | 3.8 to 3.9 s | 3.7 to 3.8 s |
| Modern Warfare 2, The Gulag (87 MB) | 6.2 s | 6.8 to 7.0 s | 6.2 to 6.3 s |
| Modern Warfare 2 multiplayer, Terminal | 5.9 to 6.5 s | | |
| Modern Warfare 3, Survival on Resistance | 13.2 to 13.5 s | | |
| Call of Duty 4, F.N.G. (high mips from the image's `highmip`) | 5.1 s | | |

Late frames in the half minute after the load: none from the device's storage or from copied files, none or one from the card. The card's image chosen with the Files app (read through the descriptor) loads as the one named by its path does (3.9 and 6.9 s). Copying Modern Warfare 2's files took about half a minute; setting up from the image takes under a second. On the AYN Thor, one uncontrolled run of S.S.D.D. from the image loaded in 4.0 s; the comparison was not repeated there.

---

## 9. Diagnostics & Troubleshooting

| Symptom | Cause | Solution |
| :--- | :--- | :--- |
| **"Nothing can be shown"** or **"No picture yet"** over a black screen | The renderer did not come up on this chip and driver, or no frame of the game's reached the screen in 30 seconds ([a run that shows nothing](#a-run-that-shows-nothing)). | The message names the chip and the driver and offers the other driver (the bundled Turnip, or the phone's own) with one tap, which starts the run again; **Share log** sends the log. |
| **"The runtime library would not load"** | Incompatible ABI or 32-bit device. | Ensure device supports 64-bit ARM (`arm64-v8a`). |
| **Installation fails partway** | Insufficient storage space. | Ensure at least 8 GB of free storage is available on internal storage. |
| **"The game is not built yet"**, or "The game could not start: the game code is not on this device" in an older app | The app is published without the game's code, which is built from the player's disc ([game-library.md](game-library.md)). | The launcher's large button builds it on the device; `setup\setup.cmd` on a PC with the device connected over USB is the other way. The log says `app: the run was not started: ...` and `game code: ... is not installed`. |
| **Log inspection** | Debugging game launch or crashes. | The in-app Log viewer's **Share**, or `/sdcard/Android/data/com.mw2.recomp.sp/files/game.log` via ADB. |
| **The game quits a few seconds in and the launcher says "The game could not read your disc image"** | The title could not read part of its disc and reported a dirty disc ([a disc read error](#a-disc-read-error-dirty-disc)). | Make the .iso file again from your own disc and pick it in Repair / rebuild. |

### A disc read error ("dirty disc")

A title that cannot read a file it needs from its disc calls
`XamShowDirtyDiscErrorUI` and quits; the runtime logs `[E] the title reported
a dirty disc and asked for the error UI` (`runtime/kernel/xam.cpp`) and the
run's process ends by itself with exit code 0. The app used to close without
a word, and players whose images were damaged, cut short or repacked by a
download site (C0033, C0035, C0050, on four different chips) took it for the
graphics driver.

Call of Duty 4's engine fails differently: a file it is refused is a
`Com_Error` ("Could not find zone"), whose message it leaves as launch data
before it starts its own executable again, and the app started that as a new
run (the newest in the log, with nothing about the disc). The runtime knows,
from the image's directories, which files a cut-short copy names but has not
the data of; when the title was refused one of those and then starts an
executable having left an error message, the run logs `[E] the title reported
a dirty disc: it ended on an error after asking for <file>, ...` and ends
(`runtime/kernel/dirty_disc.h`) instead of starting again.

**On the launcher** (`DirtyDisc.kt`). Each time the launcher comes back it
reads the newest run in `game.log`; a run that logged the line is told of
once (by its process id, `Prefs.dirtyDiscSeen`): the game could not read part
of the .iso file, the image is damaged, incomplete or not a copy of the
supported disc, it is not the driver or the phone, and what to do (make the
image again from your own disc), with the supported disc's size and the size
of each image the game is played from. **View log** opens the log; **Choose
another file** opens the setup or the install screen. When the setup found
every image identical to the supported disc by its SHA-256, the message says
so instead (the image is not the cause) and asks for the log. In 14
languages, for all seven games: the line is the shared runtime's.

**In the setup** (`DiscCheck.kt`). A picked image of a supported version is
held to the supported disc before it is set up (`SetupActivity`, and the
install screen's Begin):

| Game | Whole image (bytes) | Game partition starts at | Game partition alone (bytes) |
|---|---|---|---|
| Modern Warfare 2 | 7,838,695,424 | `0xFD90000` | 7,572,815,872 |
| Modern Warfare 3 | 8,738,846,720 | `0x2080000` | 8,704,768,000 |
| Call of Duty 4 | 7,835,492,352 | `0xFD90000` | 7,569,612,800 |
| Advanced Warfare (each disc) | 8,738,846,720 | `0x2080000` | 8,704,768,000 |
| Call of Duty: Ghosts (each disc) | 8,738,846,720 | `0x2080000` | 8,704,768,000 |
| Black Ops III | 8,738,846,720 | `0x2080000` | 8,704,768,000 |


Checked: the image's size against both layouts, at the partition's offset;
and that every file and folder of the disc lies inside the image
(`DiscImage.farthest`, which reads only the folders: 3 to 287 of them). An image
of neither size, or one cut short (the warning says by how many bytes), is
warned about with what was checked; **Use it anyway** takes it, since an
image rebuilt or trimmed by a tool can hold the same files, and the
executables are checked by their own hashes regardless (`DiscRefusal`). What
was found goes to the setup's report either way.

Then, for an image of the whole disc's size, `DiscHash` compares its SHA-256
with the image these apps were made with (one per disc, `DiscCheck.disc`) in
the background, with its progress and its verdict on the setup's screen; a
run started meanwhile stops it, and it starts again from the setup. The
verdict is kept per image and size (`Prefs.discHashes`). A mismatch is not a
refusal: another pressing of the disc can differ. An image of the game
partition alone cannot be compared this way, and its line is not shown.

The same line (progress, then the verdict) is on **Repair / rebuild**, under
"Repair the game files" and "Build the game code on this device" as in the
setup (`DiscHash.line`), and those screens start the comparison for an image
that has none yet: a player who set the game up before the comparison
existed, or whose comparison was stopped by a run, sees it there.

When a setup then fails -- an executable that is not the disc's own, a
version the app does not support, a title update that does not apply to the
disc's `default.xex`, the install screen's error -- the message leads with
what the comparison found (`WrongDisc`): when the image's SHA-256 is known
and is not the supported disc's, "This isn't the supported disc (USA/Europe).
Use your copy of that release.", with the failure's own technical reason
below it; when the comparison is still running, a sentence that says so
rather than a guess. An image the setup refuses for what is in it is
compared too (`DiscHash.start(context, rejected)`), so that the refusal
can say it once the comparison ends; the setup's screen says it again
every half second. An image found identical to the supported disc, or of
a layout that is never compared, is not blamed: the failure is told as it
is. The release is `disc_release` (USA/Europe, every game's).

### A run that shows nothing

A player on a device nobody here has reported "only a black screen", and the
app had nothing to say about it: when the window or the device could not be
made the presenter logged a line, kept a status nobody read (the dialog that
was to show it waited for a status the runtime never sent) and the game ran
on without a picture. Now (`GameActivity.watchForBlackScreen`, asked twice a
second from the start of a run until the title's first frame is on screen):

- **The runtime knows why** (`android::RendererFailed`, kept for
  `nativeRendererFailure`): no Vulkan driver opened, `vkCreateInstance`
  failed, no surface, no device that presents, a device refused for
  something the renderer needs -- named: "This graphics chip or its driver
  lacks descriptor indexing, which the game's renderer needs", from the same
  test that writes the log's `device: ...; refused: it lacks ...` line
  ([what the renderer asks of a device](#what-the-renderer-asks-of-a-device))
  -- no swapchain, or the renderer itself not starting on a window that did.
  The message is **Nothing can be shown**, with Quit.
- **Nothing says anything** and no frame of the title's is presented within
  30 seconds (ten minutes with *Precompile all shaders* on, which is minutes
  of black by request). The window's own first present is its background
  colour, so the title's first frame is the second present counted. The
  message is **No picture yet**, with Keep waiting.

Either message names the graphics chip (the launcher's OpenGL ES strings,
`DeviceInfo.gpu`, which do not need the Vulkan driver that may be the
trouble) and the driver in use, says what to try, and has two more buttons:
**Use _the next driver_** -- the best ranked one for the chip that has not
failed here and is on the phone already (`DriverAuto.nextReady`), the
phone's own last; the one that failed is written down, and the run starts
again through `HandOffActivity`, since a process opens its driver once --
and **Share log**, which sends what the launcher's Log screen shares, as a
file (`LogShare`), and leaves the message up. Where the runtime said why
and the driver was the app's choice and not the player's, there is no
message: the next driver is selected, the run starts again, and a note says
what happened ([how the app chooses a driver](#how-the-app-chooses-a-driver-driverautokt-drivercatalogkt)).

Pressed on the Retroid Pocket Flip 2, 26 November 2026 (Modern Warfare 2, a
`.dev` build with the two switches below). **Share log** on either message
and the menu's **Share performance report** each opened the system's share
list with `mw2-log-0.1.7-<date>.txt` written for it (34 KB, 65 KB and 3 KB),
and the message was still up behind it. **Use the phone's driver** saved
the choice (`driverDirectory` empty, `driverChoiceMade` true), the run
started again in another process on `the system's libvulkan.so`, and so did
the next start with nothing forced.

Seen on the AYN Thor with the two switches that stand in for such a device
in a build with diagnostics: `MW2_TEST_REFUSE_DEVICE=1` (the device refused
as one without descriptor indexing: the message was up 20 seconds into the
run, the first time looked) and `MW2_TEST_NO_FRAMES=1` (every frame of the
title's withheld from the window: the message at 30 seconds). On the Flip 2
the message over no picture came 32 seconds after the start; its **Use
Turnip** is the one button not pressed on a device (the tap meant for it
landed on Keep waiting).

### What the log share holds

**Share** on the Log screen offers the log as a file,
`<game>-log-<version>-<date>.txt`, through the system's share list
(`LogShare.kt`: a FileProvider over the app's cache), or the end of it on the
clipboard for a chat. The file is what a bug report's form takes as an
attachment; as text it was more than an issue holds (65,536 characters).
**Report a problem** opens that form with the game, the app's version and the
device filled in. The text is enough for a bug report (`LogSummary.kt`,
`DeviceInfo.kt`), 200,000 characters at most:

- `===== report =====`: the app and its version, the phone, its chip, its
  memory, the GPU with its driver's version (asked of OpenGL ES in the
  launcher, so a run that dies opening the Vulkan driver has still said it),
  and whether the game code package is installed. The same lines open
  `game.log` and `launcher.log`.
- How the last six of the app's processes ended, as Android recorded it
  (`ApplicationExitInfo`, Android 11 on): killed for memory, crashed, stopped
  by the user, exited by itself, with the memory each held. A process the
  system killed writes nothing itself, so this is the only account of it. For
  a native crash (Android 12 on) the signal and the crashing thread's
  backtrace are read out of the system's tombstone.
  The app's own ends are not memory kills: `:game` and `:drivertest` are ended with `Process.killProcess`, which Android records as "killed by a
  signal, signal 9", and three players' logs (C0127, C0130, C0132) were read as the system killing the game. The app writes a line before each such
  end (`SelfEnds.kt`, `files/self-ends.txt`), and the record then reads "ended by the app itself (the player quit the game)".
- `game.log` and `launcher.log` (their ends), the last crash files, and what
  each process was in the middle of (`boot-trail-*.txt`).

`game.log` has a `step:` line before each part of start-up that can end the
process without a word: `game-code`, `start`, `image`, `online`,
`guest-memory`, `kernel`, `gpu`, `vulkan-library`, `surface`,
`vulkan-instance`, `vulkan-surface`, `vulkan-device`, `swapchain`,
`pipeline-layout`, `textures`, `arena`, `guest`. Each line is written to the
file as it is logged, so the last one names what the process was doing when
it died. A fault's report quotes it (`last step:`), covers `abort()` and a
refused system call as well as a bad access, and is in the file before the
process ends; the process then dies of the signal itself, so Android records
a native crash with a tombstone. `MW2_DEBUG_CRASH_AT=<step>`
([switches.md](switches.md)) faults at a step on purpose, to check all of
this on a device.
