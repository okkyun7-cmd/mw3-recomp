#pragma once
// The guest addresses the runtime names, for each of the disc's two executables.
//
// The runtime hooks the title's own functions by their address -- D3D9's
// present, the fastfile loader's reads, the job system's waits -- and reads a
// few of its globals. Those addresses belong to one executable: default.xex
// (the campaign, the default) and default_mp.xex (the multiplayer) are the same
// engine built twice, and every function sits somewhere else in each. This
// table is the only place the runtime says which.
//
// A function entry is the bare hex address, without 0x, so the macros below can
// paste it onto sub_ / __imp__sub_ / 0x. A data entry is an ordinary constant,
// zero when the multiplayer's is not known: the code that reads it checks.
// A function the multiplayer has not been located in has no entry, and the
// hook that names it is compiled out under #ifdef.
//
// The multiplayer addresses were found with tools/find_in_title.py. Comments
// elsewhere in the runtime cite the disc's single-player addresses, which the
// update moved by eight bytes at most.
//
// The build selects the title: -DMW2_TITLE=mp defines MW2_TITLE_MP.
//
// It also selects the version. The executables are the ones title update 6
// makes of the disc's; -DMW2_VERSION=tu0 defines MW2_VERSION_TU0 for the
// disc's own, whose blocks come last and carry no comments: each entry is the
// same function or datum as the update's, found by its instructions (the
// functions) or by what the same instructions of the same function form (the
// data). The multiplayer's client state is 0x200 smaller on the disc; the
// fields read here have the same offsets.

// Modern Warfare 3's campaign (iw5sp_ship.exe), the disc's executable, for the
// recompilation in ppc_mw3/ (-DMW3_TITLE=1; docs/MW3-BRINGUP.md). Every entry here
// was found in that executable and checked against it: none is an MW2 address.
// MW2_VERSION does not apply to it.
//
// An entry that is not here has not been located, or has been and is not safe
// to use yet; the code that names it is compiled out under #ifdef, as the
// multiplayer's is. The ones located and left out are listed below, with what
// stops them: a hook is the same function in both games, but its body reads
// the title's structures at MW2's offsets, and those moved.
//
// Its multiplayer (iw5mp_ship.exe, ppc_mw3_mp/, -DMW3_TITLE=1 -DMW3_TITLE_MP=1;
// docs/MW3-MP-BRINGUP.md) comes first. The campaign block's entries were each
// found in the multiplayer executable by the masked instructions of the
// campaign's function, matched once, and compared over the whole function.
// The network hardening entries after them (docs/security.md) were found in
// this executable by what each function does: MW2's multiplayer executable is
// not the source of any address here.
//
// Call of Duty 4: Modern Warfare (CoD3.exe and CoD3MP.exe, the IW3 engine;
// ppc_cod4/ and ppc_cod4_mp/; docs/COD4-BRINGUP.md) comes before both. Its
// build defines COD4_TITLE (and COD4_TITLE_MP for the multiplayer) beside
// MW3_TITLE, which the runtime's sources read as "not Modern Warfare 2: a hook
// without an entry here is compiled out". Every entry was found in CoD4's own
// executable, by laying the function beside the one MW2's disc block names.
//
// Call of Duty: Advanced Warfare (default.pe and default_mp.pe, the S1 engine
// as High Moon built it for this console; ppc_aw/ and ppc_aw_mp/;
// docs/AW-BRINGUP.md) comes first of all, on the same terms: AW_TITLE (and
// AW_TITLE_MP) beside MW3_TITLE. Its D3D9 is a later build of Modern Warfare
// 3's, and every entry was found in its own executables by laying the
// function beside the one MW3's campaign block names (the sequence of
// instructions' kinds compared over the whole function), then read.
//
// Call of Duty: World at War (CoD.exe and CoDMP.exe, Treyarch's branch of the
// IW3 engine; ppc_waw/ and ppc_waw_mp/; docs/WAW-BRINGUP.md) stands before
// Call of Duty 4's blocks, on the same terms: WAW_TITLE (and WAW_TITLE_MP)
// beside MW3_TITLE. Its D3D9 is XDK 7645, half a year older than Modern
// Warfare 2's: the device's fields are where MW2's are. Every entry was found
// in its own executables, by what the function does or by laying it beside
// MW2's disc function (ppc_tu0/).
#if defined(AW_TITLE) && defined(AW_TITLE_MP) && defined(AW_TITLE_TU17)

// The multiplayer as title update 17 makes it (version 0.0.17.x, built in
// August 2015; ppc_aw_mp_tu17/, config/AWMP.tu17.toml; docs/AW-BRINGUP.md,
// "Title update 17"). The downloadable content is for this executable: the
// disc's knows neither the Compatibility Packs nor Exo Zombies. Each entry is
// the disc's (the block below, where what each is for is written), found
// again in this image; the engine was compiled anew, so only the libraries'
// functions kept their bytes.
#define MW2_TITLE_NAME  "AW multiplayer (title update 17)"
#define T_ENTRY_POINT   0x82145960u          // the XEX header's ENTRY_POINT

// Where the title keeps the handle of the event its job worker on the
// console's hardware thread 1 holds the database thread with
// (processor_share.h): what sub_82440708 waits on after its Sleep(0) when
// the processor it is on is 1. The reset is not a thunk here but inline, in
// the worker's loop (sub_8227ED18, `if (worker == 2)`) and in sub_82294830.
#define T_DATA_Processor1Free  0x83B2E6D0u

#define T_Com_Error            82450EF8   // the first eight instructions of the disc's; of the functions that leave by longjmp (821ED5F0) the one with 592 callers
#define T_Cbuf_AddText         82472B80   // the disc's first twelve instructions, and the same "p<digit> " prefix parse (112, 80, 48, 50, 32)
#define T_D3D_Present          82119608   // the disc's, instruction for instruction (2096 bytes)
#define T_D3D_ArenaWait        8210D670   // the same (180 bytes)
#define T_DEV_PresentInterval  14000u     // the flip packet writer, sub_821188C8, is the disc's sub_8210D9A0 word for word
#define T_DEV_ProgressBlock    11024u
// The one function that builds the memory export's words 4B00.... and
// 4B021A01 (`oris rN,rN,0x4b02; ori rN,rN,0x1a01`), with the disc's
// arguments in the disc's registers and one caller, as there.
#define T_Image_FlushMove      822AA300
// The disc's first twelve instructions and its size (356 bytes): the same
// loads of what it is handed, into the vidConfig at 8465E564.
#define T_R_SetVidConfigOfSizes 822A7D78

// the kernel's data imports: the import records 0x000100AD, 0x00010059 and
// 0x00010193, each present once
#define T_DATA_TimeStampBundlePtr 0x820008A0u
#define T_DATA_DebugMonitorPtr    0x82000994u
#define T_DATA_ModuleHandlePtr    0x8200090Cu

// The variadic function with the most callers in the interpreter's library
// (1324): it formats, then throws -100 through sub_826FABD8, which leaves by
// longjmp.
#define T_Lua_Error            826FD9D0

// The leaf that stores the five bytes at +0x20..+0x24 of a block from the two
// dvars bot_AutoConnectDefault (82095E68) and bot_DifficultyDefault
// (sub_8241BD10 registers both and keeps their pointers at 83EAF130 and
// 83EAF12C), the disc's instruction for instruction but for one store. Its
// one caller, sub_8224D8A0,
// is the match rules' function, whose blocks are at the address below.
#define T_MatchRules_BotDefaults  8224D648
#define T_DATA_MatchRules           0x849B5100u
#define T_MATCHRULES_BOT_CONNECT    0x20u
#define T_MATCHRULES_BOT_DIFFICULTY 0x21u
#define T_MATCHRULES_BOT_LIMIT      0x23u

// Seven of the users of "mp/unlocktable.csv" call the second (controller,
// table, row), which fetches the controller's stats and calls the first
// (controller, stats, table, row, needed), as on the disc.
#define T_Unlock_RowLocked              82466B70
#define T_Unlock_RowLockedForController 82467480
// What a supply drop gave (aw_unlock_all.cpp), as on the disc: the task that
// fetched the player's inventory ends in sub_82106F80, which hands the items
// to the first (controller, count, items); each goes through sub_8272CAA8 to
// the second (controller, item, new, data, data size), the one user of the
// limit of 0x9C3 items. T_STR_StatsTable is "mp/statstable.csv" and
// T_StringTable_Find (type, name, 1) what every user of it calls with
// type 0x2D, a string table.
#define T_Inventory_Received    8272CB20
#define T_Inventory_AddItem     8272C970
#define T_StringTable_Find      82544098
// (controller, item number, less those in use) -> how many the player has,
// behind the menus' Inventory_GetItemQuantity; and the two menu functions
// that list the inventory.
#define T_Inventory_Quantity        8272BED0
#define T_Lua_Inventory_ArmoryItems 826B29E8
#define T_Lua_Inventory_AllItems    826B2C90
// The byte of each item (0x68 bytes; 0x40188 for a controller) whose bit 2
// says the player has seen it: the update's menus count the others as NEW
// ITEMS (sub_827284C0; sub_827279A0 sets it and tells the service).
#define T_DATA_InventorySeen        0x84A14FB8u
#define T_INVENTORY_ITEM            0x68u
#define T_INVENTORY_CONTROLLER      0x40188u
#define T_STR_StatsTable        0x82078E88u
// The menus' GetPlayerData and GetPlayerDataEx (the table of Lua functions),
// and lua_tolstring (L, index), which sub_826A17C0 calls for a string
// argument.
#define T_Lua_GetPlayerData     826A7A58
#define T_Lua_GetPlayerDataEx   826A7700
#define T_Lua_ToString          820F0AF8
// The menus' TableLookup (file, column to search, value, column to return).
#define T_Lua_TableLookup       826A3A28
// The stats the menus read: T_Stats_Group (controller) is which of the
// title's sets of stats is in use (0 under Xbox LIVE, the file "mpdata") and
// T_Stats_Buffer (controller, group) their 37,884 bytes, 0 until they have
// been fetched; GetPlayerDataEx calls both.
#define T_Stats_Group           8245BDB8
#define T_Stats_Buffer          8245A060

// The one user of the names sv_timeout (820967E0) and sv_connectTimeout
// (820967EC), with the same defaults (10 and 40); the pointers the two
// registrations return are stored at the addresses below.
#define T_SV_RegisterDvars          823E3D28
#define T_DATA_SvTimeoutDvar        0x83EEF7C0u
#define T_DATA_SvConnectTimeoutDvar 0x83EEF7BCu
#define T_DVAR_INTEGER              12u

// The fastfile database (aw_update_language.cpp), read from this image:
//   T_DB_LoadZone(name, flags): the one user of "%s.ff" (8208BDF0). It
//     opens the zone's file, raises DLC_DLCREMOVED for one that is nowhere,
//     and takes one of the 297 zone records; its caller sub_82549940 goes
//     through a list of names with it.
//   T_DB_LinkAsset(type, header*): one of the two users of "Attempting to
//     override asset '%s' from zone '%s' with zone '%s'" (82543E40 the
//     other, which it calls). It looks the asset's name up and adds the
//     asset or keeps the one there is, and returns the record, whose word
//     at +4 is the header then in use. Its one caller, sub_825479A8, is
//     what each kind's loader (55 of them) hands a new asset to: it enters
//     the database's count of readers first, which the loader leaves, so
//     the hook is on the inner function.
//   T_DB_FindAsset(type, name, make a default): 615 callers; the Lua
//     loader calls it with type 0x35 and a path, the entitlements' reader
//     with 0x2D and "mp/ingamestore/s1_mdlcEntitlements.csv".
// The types are indices into the table of their names at 82834BA0
// ("physpreset", "phys_collmap", ...): 9 "sound", 32 "localize".
#define T_DB_LoadZone          82549618
#define T_DB_LinkAsset         825475D8
#define T_ASSET_RECORD_HEADER   4u
#define T_DB_FindAsset         82544098
#define T_ASSET_LOCALIZE       32u
// The 24 lists 82684B98 asks for by this type before a match ("Missing
// NetConstStrings asset '%s' for current map", 82079B60).
#define T_ASSET_NETCONSTSTRINGS 0x33u

// ---- the script loader (mods.cpp, for aw_zombie_bots.cpp) ----
// The types are the table's above: 43 "rawfile", 44 "scriptfile", with the
// layouts Modern Warfare 3's have ({ name, compressedLen, len, buffer } and
// { name, compressedLen, len, bytecodeLen, buffer, bytecode }): sub_824297D8,
// the script parser, asks T_DB_FindAsset for type 0x2C, then
// T_DB_IsXAssetDefault (type, name), and inflates +0x10 into +8 bytes and
// reads +0xC bytes of code at +0x14.
#define T_ASSET_RAWFILE         0x2Bu
#define T_ASSET_SCRIPTFILE      0x2Cu
#define T_DB_IsXAssetDefault   82540A78
// What T_DB_IsXAssetDefault walks under the database's lock: the bucket of
// (name, type) by sub_8253DE18, a halfword index at 8354D580 + bucket * 2 of
// the first of 16-byte entries at 82D48C98 { type, the header, the zone
// (halfword, 0 for a stand-in), , the next (halfword at +0xC) }.
#define T_DB_HashAssetName     8253DE18   // (name, type) -> bucket; reads nothing but a fixed table
#define T_DATA_DbHashHeads        0x8354D580u
#define T_DATA_DbEntries          0x82D48C98u
// G_LoadScripts (sub_824A5798) opens the loader (Scr_BeginLoadScripts,
// sub_82433328), calls GScr_LoadGameTypeScript (the one user of
// "maps/mp/gametypes/%s", which loads it and its main, label 0x26F, through
// sub_824A4F68 = Scr_LoadScript then Scr_GetFunctionHandle, and the
// callbacks of "maps/mp/gametypes/_callbacksetup") and the map's
// ("maps/mp/%s"), and closes the loader (sub_82433480).
#define T_G_LoadScripts         824A5798
#define T_GScr_LoadGameTypeScript 824A5230
#define T_Scr_LoadScript        82433968   // (name) -> nonzero when it is loaded
#define T_Scr_GetFunctionHandle 82433548   // (file, the function name's number) -> handle, 0 when none
// The game type it loads maps/mp/gametypes/<type> for: "vlobby" (8208E774)
// while either byte at 849DAE6E is set (the virtual lobby behind the
// multiplayer's menus, loaded on the way into Local Play's lobby), else
// g_gametype's string: the dvar's pointer at 837B0120
// (stored after its registration at 824D5F18), its string at +0xC.
#define T_DATA_VirtualLobby       0x849DAE6Eu
#define T_DATA_GGametypeDvar      0x837B0120u
#define T_DVAR_STRING             12u
// The two that run the game type's main (+0x34 of g_scr_data, 839AE870) and
// its start-up callback (+0x38): each calls Scr_ExecThread(handle, the level's
// object, 0) and frees the thread it returns.
#define T_Scr_LoadGameType      824A0500
#define T_Scr_StartupGameType   824A02D8
#define T_Scr_ExecThread        824294E8   // (handle, object, parameter count) -> thread
#define T_DATA_ScrLevelObject     0x83E8599Cu
#define T_Scr_FreeThread        8242C100   // (thread)
// The script pool: Scr_BeginLoadScripts takes its program buffer from
// sub_8235EE50, which answers [842D9700] and 2 MB, and a function handle is
// an offset from it (Scr_GetFunctionHandle answers 0 past the size). The pool
// is PMem's of source 5 { buffer, low { name, count, pos, ... } (0x14C bytes),
// high { ... } }. PMem_Alloc (size, alignment, protection, source) is
// sub_8235FF40; protection 4 takes from the low end. PMem_EndAlloc(side) is
// sub_8235F960, which closes the bracket of that side in both of PMem's pools:
// Com_Init (sub_824522A8) opens "$init" at the low ends and closes it with
// (0) before any fastfile is loaded.
#define T_DATA_ScriptPool         0x842D9700u
#define T_SCRIPT_POOL_LOW_NAME    4u
#define T_PMem_Alloc            8235FF40
#define T_PMEM_SCRIPT_SOURCE      5u
#define T_PMem_EndAllocSide     8235F960
// SV_GameSendServerCommand(client number, reliable, text): -1 is every client,
// and either way it hands "%s" and the text to sub_823DE558. The script's
// player print, method 0x80C9 (sub_824E6D50), formats "%c" with 'g', builds
// the message (sub_824A6470) and sends va("%s \"%s\"") through it, so the
// Exo Zombies bots' script reports through a print to the bot itself, which
// no one sees (aw_zombie_bots.cpp).
#define T_SV_GameSendServerCommand 823E5BF8

// ---- field of view (field_of_view.cpp) ----
// The disc's four, found again from cg_fovScale's pointer (829AAEB0, stored
// by sub_827BE608): cg is [82AD0298] + client * 0xBF780.
#define T_CG_ViewFov           825DD8B8
#define T_CG_CullZoom          825DB658
#define T_CG_SetViewFov        825DBDD8
#define T_DATA_CgArray            0x82AD0298u
#define T_CG_STRIDE               0xBF780u
#define T_CG_ZOOM_SENSITIVITY     0x43114u
#define T_AimAssist_FovScale   827734F0
#define T_AIM_STATE_REGISTER      r4
#define T_AIM_TURN_RATE_SCALE     260u
// As the disc's below: the function that plays an effect on an entity's tag
// (sub_8261C9C0 hands it the view's effects) and cg_fov's pointer.
#define T_FX_PlayOnTag         8261C648
#define T_DATA_CgFovDvar          0x829AAEB4u
#define T_DVAR_REAL               12u

// Not derived for this title: the code that reads each of these checks for zero.
#define T_DATA_DeviceTable        0u
#define T_DATA_ClientStates       0u
#define T_CLIENT_STRIDE           0u
#define T_CLIENT_VALID            0u
#define T_CLIENT_ORIGIN           0u
#define T_CLIENT_ANGLES           0u

// The view turned by an angle (mouse_look.cpp), as the disc's multiplayer
// below has it: AimAssist_UpdateGamePadInput is sub_82774568, and the zoom
// factor its turn rates are scaled by is the one T_AimAssist_FovScale keeps.
#define T_AimAssist_UpdateInput 82774568   // (input, output)
#define T_DATA_AimAssistState     0x82928BA0u
#define T_AIMASSIST_FOV_SCALE     T_AIM_TURN_RATE_SCALE

// Call of Duty: Black Ops III (cod_xenon_mp_Final.pe and cod_xenon_zm_Final.pe,
// Treyarch's engine as built for this console, which has the multiplayer and
// the zombies and no campaign; ppc_bo3/ and ppc_bo3_zm/; docs/BO3-BRINGUP.md)
// comes before Advanced Warfare, on the same terms: BO3_TITLE (and
// BO3_TITLE_ZM for the zombies) beside MW3_TITLE. The executables are the
// ones title update 5 makes of the disc's (version 0.0.8.5): the disc's own
// read none of the fastfiles the game was completed with. Its D3D9 is
// Advanced Warfare's XDK (21256) linked as a library of separate functions,
// and the D3D9 entries were found by laying each function beside Advanced
// Warfare's.
#elif defined(BO3_TITLE) && defined(BO3_TITLE_ZM)

#define MW2_TITLE_NAME  "BO3 zombies"
#define T_ENTRY_POINT   0x826E19B0u          // the XEX header's ENTRY_POINT

// The multiplayer's entries below, each found in this executable the way the
// multiplayer's was.
#define T_Com_Error            8263FF40
#define T_COM_ERROR_TREYARCH   1
#define T_DATA_AssetPools      0x83324DC8u
#define T_DB_ASSET_TYPES       110u
#define T_DB_POOL_EXHAUSTED_LINE 1407u
#define T_Lua_Error            8250F840
#define T_Lua_Require          82501420
// The multiplayer's T_DATA_LiveError below, as that executable has it
// (sub_8253E780).
#define T_DATA_LiveErrorText    0x83A0E430u
#define T_DATA_LiveErrorPending 0x8358FC97u
#define T_LIVE_ERROR_ROOM       0x400u
#define T_Live_VerifySignedFile 8256A100  // the multiplayer's below
#define T_D3D_Present          826EAD10   // the one caller of VdSwap
#define T_D3D_ArenaWait        826F0530
// The routines every shader the title loads goes through (shader_preload.cpp),
// in title update 5's executable (the one this block is of): sub_826EF850 is
// Modern Warfare 3's sub_820984F0 word for word (the leaf of fourteen that
// clears the 40-byte resource header and stores the program at +24), and
// sub_826FC948 its sub_820A4468 (393 instructions, equal but for what the
// linker fills, with the four large immediates 22413312, 3145728,
// -1077542912 and -1077936128), each the only match in the image and called
// from three places. Handed over for the app's list of the pipelines a level
// is known to be drawn with (T_SHADERS_KNOWN, gpu/vulkan/known_pipelines.h);
// where no list is in use nothing is done with them, as before.
#define T_D3D_InitPixelShader  826EF850
#define T_D3D_PatchVertexFetches 826FC948
#define T_SHADERS_KNOWN        1
#define T_DEV_PresentInterval  14000u     // the flip packet writer, sub_826EA850
#define T_DEV_ProgressBlock    11024u
// The streamed images' move, as the multiplayer's: the same function with
// the registers in another order (the one place `oris r8,r8,0x4b02` stands).
#define T_Image_FlushMove      824871A8
// The vsync dvar's pointer, read by the swap callback (sub_824A18E0) as the
// multiplayer's.
#define T_DATA_VsyncDvar       0x83858360u
// The console's queue and the view turned by an angle, as the
// multiplayer's below: the same functions instruction for instruction.
#define T_Cbuf_AddText         82631630
#define T_AimAssist_UpdateInput 82163388   // (input, output)
#define T_AIM_INPUT_LOCAL_CLIENT_BYTE 52u
#define T_DATA_AimAssistState     0x8445B750u
#define T_AIMASSIST_FOV_SCALE     168u

// the kernel's data imports, found as the multiplayer's
#define T_DATA_TimeStampBundlePtr 0x820008E0u   // the KeTimeStampBundle import record
#define T_DATA_DebugMonitorPtr    0x82000A20u   // the KeDebugMonitorData import record
#define T_DATA_ModuleHandlePtr    0x820008A8u   // the XexExecutableModuleHandle import record

// Unlocks (bo3_unlock_all.cpp): the multiplayer's below, each matched once
// with its size (108, 248 and 376 bytes).
#define T_Unlock_AllItemsUnlocked 821C9168
#define T_Emblem_BackgroundLocked 8218D918
#define T_Lua_IsAttachmentSlotLocked 825DEA70

// Not derived for this title: the code that reads each of these checks for zero.
#define T_DATA_DeviceTable        0u
#define T_DATA_ClientStates       0u
#define T_CLIENT_STRIDE           0u
#define T_CLIENT_VALID            0u
#define T_CLIENT_ORIGIN           0u
#define T_CLIENT_ANGLES           0u

#elif defined(BO3_TITLE)

#define MW2_TITLE_NAME  "BO3 multiplayer"
#define T_ENTRY_POINT   0x826EF040u          // the XEX header's ENTRY_POINT

// the engine
// The function with the most callers (384) of those that leave by longjmp; it
// formats into 4096 bytes of its stack. Treyarch's takes the source file and
// the line before the code and the format, (file, line, code, format, ...):
// its callers load a name such as "src\bgame\bg_animation.cpp", a line, 2
// and a message, and it keeps r7 to r10 as the first of the variable
// arguments (T_COM_ERROR_TREYARCH, engine_log.cpp).
#define T_Com_Error            82649010
#define T_COM_ERROR_TREYARCH   1
// The asset pools, one record of 24 bytes for each asset type (sub_822FE478
// fills one: entries, entry size, limit, a flag byte, the count in use and
// the head of the list of free entries), and the line of db_registry.cpp
// that gives up when a pool's list is empty (sub_82326EE0).
#define T_DATA_AssetPools      0x832AB188u
#define T_DB_ASSET_TYPES       110u
#define T_DB_POOL_EXHAUSTED_LINE 1407u
// The Lua library's error function, (state, format, ...): the variadic
// function the interpreter calls with "table index is NaN" and "loop in
// gettable" (84 callers).
#define T_Lua_Error            825105D0
// The Lua library's `require`, with Treyarch's lowering of the name: the one
// user of the format `unable to load module "%s":%s` (820D7068); (state).
#define T_Lua_Require          82502288
// The first run's safe-area screen (first_run_safe_area.cpp): Lua
// (ui/uieditor/actions/safeareamenu.lua), stepping the profile variables
// safeAreaTweakable_horizontal and _vertical. The profile is the save
// user_settings, made for a new player when Start is pressed; `setprofile`
// reaches it from then on, and 1 opens the screen with its arrows at the
// screen's edges.
#define T_SAFE_AREA_PROFILE_SAVE  "user_settings"
#define T_SAFE_AREA_FRESH_PROFILE "setprofile safeAreaTweakable_horizontal 1;setprofile safeAreaTweakable_vertical 1"
// An error raised on the next frame: 0x400 bytes of text and a byte that says
// it is waiting, which the frame's Live step (8254D940) clears as it raises
// the text with Com_Error (live.cpp:1330). sub_8253F638 writes both where the
// frame cannot be left at once, which is how "Could not download required
// information from title storage" is said.
#define T_DATA_LiveErrorText    0x839CB878u
#define T_DATA_LiveErrorPending 0x8355EAAEu
#define T_LIVE_ERROR_ROOM       0x400u
// The publisher's signed files (live_storage_pub.cpp): (type, text, size),
// the one user of "Failed to verify file type %i". The playlists, the message
// of the day and the featured cards each come as a line -- six characters,
// then an ECDSA signature in base64 -- and the text after it; the signature
// is over the text's Tiger hash, checked against a 192-bit key in the
// executable (82AF924C). It answers where the text starts, or 0.
#define T_Live_VerifySignedFile 8256B550
// Cbuf_AddText(local client, text): the "p<digit> " prefix parse (112, 80,
// 48, 32) the other titles' have, then the text appended to the client's
// buffer; "exec %s\n" and the button configurations are queued through it.
// MW2_CONSOLE and the app's console entry feed it (console.cpp). The dvars
// go by hashes: a command such as `map mp_spire` reaches the title, a dvar's
// name only where the title registered it by name.
#define T_Cbuf_AddText         8263A6A0
// The view turned by an angle (mouse_look.cpp): AimAssist_UpdateGamePadInput
// is sub_821634E8, which copies the input's pitch at +8 and yaw at +20 to the
// output's +0 and +4 before anything else, as Modern Warfare 3's does. The
// local client is a byte at +52 of the input; the first client's aim assist
// state is at 84498390 (20016 bytes a client). The turn rates
// (sub_821614E0) are multiplied by state + 168, which sub_821606E8 keeps as
// tan(half the view's height) over 0.75 * tan(32.5 degrees): 1 from the hip
// at the console's 65 degrees, less down a sight.
#define T_AimAssist_UpdateInput 821634E8   // (input, output)
#define T_AIM_INPUT_LOCAL_CLIENT_BYTE 52u
#define T_DATA_AimAssistState     0x84498390u
#define T_AIMASSIST_FOV_SCALE     168u

// A move of a streamed image's memory, done by the GPU with a memory export
// (image_move.cpp): (destination, source, size, flags). One of the four
// functions that load the export's 0x4B000000, and the only one outside the
// D3D9 library; it makes the stream constant of its first argument as the
// earlier titles' do (0x40000000 | the physical address in dwords). The
// streamer loads a texture into a block of its own and has this move it to
// where the texture lies: without it every texture streamed in after the
// first is whatever the memory held before, a video's frames among them.
#define T_Image_FlushMove      824880D0

// the D3D9 library (XDK 21256)
// The one caller of VdSwap.
#define T_D3D_Present          826F83A0
// Advanced Warfare's sub_820DD7F8 but for the wait's record, which this build
// makes by a call (sub_826FBAB0): the first load is [device+11024], and the
// same tests of the position against the block's second word follow.
#define T_D3D_ArenaWait        826FDBC0
// The device structure, from the flip packet writer (sub_826F7EE0), which
// reads 11028, the present interval, 12284, 11028 and 11069 as Advanced
// Warfare's sub_820D82E8 does, at its offsets.
#define T_DEV_PresentInterval  14000u
#define T_DEV_ProgressBlock    11024u
// The pointer to the title's vsync dvar (a bool): the swap callback it gives
// D3D (sub_824A2848, the one function sub_826F7E78 is called with) holds a
// frame to the blank after the last one's while it is on, and Com_Frame
// (sub_8264DFD0) reads com_maxfps only then (d3d_hooks.cpp, TitleVsync).
#define T_DATA_VsyncDvar       0x83820150u

// the kernel's data imports: the image's own import records, found by their
// (library, ordinal) words 0x000100AD, 0x00010059 and 0x00010193, each present once
#define T_DATA_TimeStampBundlePtr 0x820008ECu   // the KeTimeStampBundle import record
#define T_DATA_DebugMonitorPtr    0x82000A2Cu   // the KeDebugMonitorData import record
#define T_DATA_ModuleHandlePtr    0x820008B4u   // the XexExecutableModuleHandle import record

// Unlocks (bo3_unlock_all.cpp, MW2_UNLOCK_ALL). sub_821C90C0 is the title's
// "is everything unlocked" (the Lua AreAllItemsUnlocked and AreAllItemsFree,
// sub_825DA188 in the table at 82B2E594, are it): it answers whether the
// four bits at 0x3C000 of the session's word at 83E6EE14 are 3, and no when
// the dvar at 83E6E6B8 is set and the one at 83E6E648 is not. Its thirty
// callers are the checks of an item (sub_821C9A20: IsItemLocked,
// sub_821C9AF8; IsItemPurchased, sub_821CBB38), of an attachment
// (sub_821CCC88), of a weapon option, which a camouflage and a reticle are
// (sub_821CDF68), the script's isItemLocked (sub_823C93A8), an item's cost
// and the "new" marks.
#define T_Unlock_AllItemsUnlocked 821C90C0
// A calling card (an emblem background) has a check of its own, which asks
// nothing of the above: T_Emblem_BackgroundLocked (controller, background)
// answers yes for one whose prestige, challenge (sub_821CED80) or rank the
// player has not reached. The Lua EmblemBackgroundIsLocked (sub_825CAF60) is
// it; EmblemIconIsLocked (sub_825CA9C0) calls no check and answers no.
#define T_Emblem_BackgroundLocked 8218DA20
// An optic or attachment slot of a weapon has one too: the Lua
// IsAttachmentSlotLocked (state, controller, item, slot) compares the
// weapon's level (sub_821CC560) with the level the slot's table byte asks
// for and pushes the boolean. The zombies' Weapon Kits draw their padlocks
// from it.
#define T_Lua_IsAttachmentSlotLocked 825E0600

// Not derived for this title: the code that reads each of these checks for zero.
#define T_DATA_DeviceTable        0u
#define T_DATA_ClientStates       0u
#define T_CLIENT_STRIDE           0u
#define T_CLIENT_VALID            0u
#define T_CLIENT_ORIGIN           0u
#define T_CLIENT_ANGLES           0u

// Call of Duty: Ghosts (the IW6 engine's Xbox 360 build, XDK 21250;
// docs/GHOSTS-BRINGUP.md), the game disc's executables. Advanced Warfare's
// Xbox 360 build is a later build of the same code, so a Ghosts build defines
// AW_TITLE (and AW_TITLE_MP) too and GHOSTS_TITLE (GHOSTS_TITLE_MP) beside it;
// these blocks come before Advanced Warfare's. Each entry was found from
// Advanced Warfare's campaign block: for the function there, the function of
// this executable whose instructions' kinds, in order, are nearest (1.00 is
// instruction for instruction), and the multiplayer's from the campaign's.
#elif defined(GHOSTS_TITLE) && defined(GHOSTS_TITLE_MP)

#define MW2_TITLE_NAME  "Ghosts multiplayer"
#define T_ENTRY_POINT   0x826CF8A8u          // the XEX header's ENTRY_POINT

// Where the title keeps the handle of the event its job worker on the
// console's hardware thread 1 holds the database thread with
// (processor_share.h): what the database thread's yield, sub_82437600, waits
// on after its Sleep(0) when the processor it is on is 1. sub_82437718 resets
// it and sub_82437728 sets it, from the worker's loop (sub_8262AEF8, `if
// (worker == 2)`), sub_8260F4D8 and sub_826121B8.
#define T_DATA_Processor1Free  0x835343A4u
// The Lua menus' garbage collection on a worker (worker command 0x22, which
// sub_821BADA8 queues from the main thread when it can take the menus'
// critical section, number 0x2A, without waiting): it enters that critical
// section and waits for it (sub_821AA700). Where a thread waits for work to
// be queued: the worker's loop between its release of the hold and its
// taking it, and any thread that waits for a job of its own. And the yield
// above, where a thread on hardware thread 1 stops while the hold is taken.
// All three for MW2_DEBUG_LUI_JOB_HOLD (processor_share.cpp).
#define T_LUI_WorkerJob        821E8DF8
#define T_Job_WakeWait         824375A8
#define T_DB_Yield             82437600

#define T_Com_Error            82427FB0   // 0.996 of the campaign's
#define T_Cbuf_AddText         82414A80   // the campaign's, 1.00
#define T_Lua_Error            82172168   // the campaign's, 1.00; 855 callers (its twin sub_821720B0 has 147)
#define T_D3D_Present          820FFBA0   // AW multiplayer's sub_8210E6E0, 1.00
#define T_D3D_ArenaWait        820FBA08   // AW multiplayer's sub_82102508, 1.00
#define T_DEV_PresentInterval  14000u     // the flip packet writer, sub_820FEE58, is the campaign's
#define T_DEV_ProgressBlock    11024u
#define T_Image_FlushMove      825F5270   // 0.944 of the campaign's
#define T_R_SetVidConfigOfSizes 825F7D10  // the campaign's, 1.00
#define T_Bink_Open               82799F08
#define T_Bink_DoFrameAsync       8279B518
#define T_Bink_DoFrameAsyncWait   8279B370
#define T_Bink_NextFrame          8279A8F0

// the kernel's data imports: the import records 000100AD, 00010059 and
// 00010193, each present once
#define T_DATA_TimeStampBundlePtr 0x820007ACu
#define T_DATA_DebugMonitorPtr    0x820008F4u
#define T_DATA_ModuleHandlePtr    0x82000808u

// Not derived for this title: the code that reads each of these checks for zero.
#define T_DATA_DeviceTable        0u
#define T_DATA_ClientStates       0u
#define T_CLIENT_STRIDE           0u
#define T_CLIENT_VALID            0u
#define T_CLIENT_ORIGIN           0u
#define T_CLIENT_ANGLES           0u

// Bots (aw_bots.cpp, MW2_BOTS). As Advanced Warfare's, the lobby's match
// rules hold what Game Setup says of them, in blocks of 0x28 bytes: +0x20 the
// connect type (1 "fill_open"), +0x21 and +0x22 the two sides' difficulty,
// +0x23 and +0x24 how many a side. T_MatchRules_Get (which, reset) returns
// the block (which 0 is the one this copy's menus write) and writes the
// defaults itself where Advanced Warfare calls a leaf for them: from the
// dvars bot_AutoConnectDefault (its pointer at 8388BC7C) and
// bot_DifficultyDefault (8388BC78), which sub_8245EFC8, the one user of
// either name, registers; 6 and 6 bots when the first is fill_open, and the
// byte at +0x25 cleared.
#define T_MatchRules_Get            82675E50
#define T_DATA_MatchRules           0x843D69A8u
#define T_MATCHRULES_SIZE           0x28u
#define T_MATCHRULES_BOT_CONNECT    0x20u
#define T_MATCHRULES_BOT_DIFFICULTY 0x21u
#define T_MATCHRULES_BOT_LIMIT      0x23u
#define T_MATCHRULES_DEFAULTED      0x25u

// The field of view (field_of_view.cpp, MW2_FOV), as Advanced Warfare's
// multiplayer has it. cg_fovScale's pointer is at 82A3A0D8, cg_fov's at
// 82A3A0DC and cg_fovMin's at 82A3A0D4; a client's cg is [82A42CE4] +
// client * 0xC8000.
//   T_CG_ViewFov     (local client): the view's angle times cg_fovScale,
//                    held between cg_fovMin and 170 (0.60 of Advanced
//                    Warfare's sub_82630250; the one function that reads
//                    cg_fov twice and cg_fovScale).
//   T_CG_CullZoom    (local client): the leaf that divides the tangent of
//                    half the view's height, cg + 0x6D250, by cg_fovScale.
//   T_CG_SetViewFov  (local client, angle): has sub_824FFE40 write the two
//                    tangents at cg + 0x6D24C and + 0x6D250 and keeps
//                    tan(angle / 2) over tan(32.5 degrees) at cg + 0x77E3C.
//   T_AimAssist_FovScale (state, tan(half the view's height)): the state is
//                    its first argument here; it writes state + 260.
#define T_CG_ViewFov           82281E88
#define T_CG_CullZoom          8227EA70
#define T_CG_SetViewFov        8227E900
#define T_DATA_CgArray            0x82A42CE4u
#define T_CG_STRIDE               0xC8000u
#define T_CG_ZOOM_SENSITIVITY     0x77E3Cu
#define T_AimAssist_FovScale   82126FC0
#define T_AIM_STATE_REGISTER      r3
#define T_AIM_TURN_RATE_SCALE     260u

// The view turned by an angle (mouse_look.cpp): AimAssist_UpdateGamePadInput
// (0.60 of Advanced Warfare's sub_827D1B80: the input's pitch at +8 and yaw
// at +20 copied to the output's +0 and +4 before anything else, the local
// client at +44) and the first client's aim assist state (4800 bytes a
// client).
#define T_AimAssist_UpdateInput 82128FE8   // (input, output)
#define T_DATA_AimAssistState     0x828B6CB0u
#define T_AIMASSIST_FOV_SCALE     T_AIM_TURN_RATE_SCALE

// Unlocks (aw_unlock_all.cpp, MW2_UNLOCK_ALL). The menus' item checks, the
// users of "mp/unlocktable.csv" (8200CCA8), find a row and call
// T_Unlock_RowUnlockedForController (controller, table, row), which fetches
// the controller's stats (0 without any) and calls T_Unlock_RowUnlocked
// (stats, table, row). The answer is the other way round from Advanced
// Warfare's: 1 for an item that can be used, 0 for one whose rank (column 2
// against the player's), challenge or prestige is missing.
#define T_Unlock_RowUnlocked              82422210
#define T_Unlock_RowUnlockedForController 82422778
// What a squad member has bought with squad points is not in that table: the
// menus read it from the player's data with the Lua GetPlayerData and
// GetPlayerDataEx (the table at 82010DB0; both end in sub_821D4360, which
// pushes the value).
#define T_Squad_Lua_GetPlayerData         821D4BB0
#define T_Squad_Lua_GetPlayerDataEx       821D4E88

// The server's patience and the player's (aw_server.cpp). sv_timeout
// (8203F5F0) and sv_connectTimeout (8203F588) are registered in sub_8248EF00
// with 10 and 40 (0 to 1800), cl_timeout (82025C90) and cl_connectTimeout
// (82025C44) in sub_822AD4E0 as floats, 10 and 40; the pointers the
// registrations return are stored at the addresses below. sub_822AC138, the
// other user of cl_timeout's, calls sub_822AC048, which raises
// EXE_ERR_SERVER_TIMEOUT.
#define T_SV_RegisterDvars          8248EF00
#define T_DATA_SvTimeoutDvar        0x838CC788u
#define T_DATA_SvConnectTimeoutDvar 0x838CC784u
#define T_CL_RegisterDvars          822AD4E0
#define T_DATA_ClTimeoutDvar        0x82A817F0u
#define T_DATA_ClConnectTimeoutDvar 0x82A817ECu
#define T_DVAR_INTEGER              12u

#elif defined(GHOSTS_TITLE)

#define MW2_TITLE_NAME  "Ghosts campaign"
#define T_ENTRY_POINT   0x825B6D48u          // the XEX header's ENTRY_POINT

// As the multiplayer's: the handle sub_823CE778 waits on, reset by
// sub_823CE890 from the worker's loop (sub_8255B810, `if (worker == 2)`),
// sub_82540598 and sub_82543240; the Lua menus' garbage collection, the
// multiplayer's sub_821E8DF8 instruction for instruction; the wait for
// work, called at the same place of the worker's loop; and the yield.
#define T_DATA_Processor1Free  0x839422F8u
#define T_LUI_WorkerJob        821B12E0
#define T_Job_WakeWait         823CE720
#define T_DB_Yield             823CE778

// the engine
#define T_Com_Error            823C7F80   // AW's sub_82417C20, 1.00
#define T_Cbuf_AddText         823BC588   // AW's sub_82408B70, 1.00
// luaL_error: AW's sub_8214C1F0, 1.00, as is its twin sub_8214B4E8; this one
// has 626 callers and the twin 147.
#define T_Lua_Error            8214B5A0
// The streamed images' pool's move (image_move.cpp). Modern Warfare 2's
// function by tools/port_hooks.py, with its size: one draw for a move,
// whatever the two blocks are (0.85 of AW's, which draws an overlapping move
// in pieces).
#define T_Image_FlushMove      82526858
// SaveMemory's commit and what finishes a queued save request
// (checkpoint_save.cpp): AW's sub_823C1E40 and sub_82374DA8, both 1.00.
#define T_SaveMemory_Commit    82378AC0
#define T_G_FinishSaveRequest  82339748
#define T_SAVE_REQUEST_FLAGS   392u
#define T_SAVE_REQUEST_WRITE   4u

// the D3D9 library (XDK 21250)
#define T_D3D_Present          820EFB60   // AW's sub_820D9030, 1.00; the one caller of VdSwap
#define T_D3D_ArenaWait        820EB9C8   // AW's sub_820DD7F8, 1.00, and MW2's by tools/port_hooks.py
// The flip packet writer (sub_820EEE18, AW's sub_820D82E8 with the same
// offsets but for two addresses of data).
#define T_DEV_PresentInterval  14000u
#define T_DEV_ProgressBlock    11024u

// the scene (render_size.cpp): 0.91 of AW's sub_825AB870
#define T_R_SetVidConfigOfSizes 82529220
// Bink 2, linked in: AW's four, each 1.00
#define T_Bink_Open               8267AF08
#define T_Bink_DoFrameAsync       8267C518
#define T_Bink_DoFrameAsyncWait   8267C370
#define T_Bink_NextFrame          8267B8F0

// the kernel's data imports: the import records 000100AD, 00010059 and
// 00010193, each present once
#define T_DATA_TimeStampBundlePtr 0x820007DCu
#define T_DATA_DebugMonitorPtr    0x820008D0u
#define T_DATA_ModuleHandlePtr    0x820007B4u

// A first run's profile, as Advanced Warfare's campaign: the same three
// commands are this executable's.
#define T_SAFE_AREA_FRESH_PROFILE "set profileMenuOption_safeAreaHorz 1;set profileMenuOption_safeAreaVert 1;profile_menuDvarsFinish;profile_SetHasEverPlayed_MainMenu"

// The field of view (field_of_view.cpp, MW2_FOV), as Advanced Warfare's
// campaign: CG_SetViewFov (0.79 of its sub_82216E88) writes the angle back
// into cg_fov, so the two tangents it has sub_82432CD8 keep are scaled. The
// cg is not a fixed structure here: its address is at 828DDD00, the width's
// tangent at cg + 0x2179C and the height's at cg + 0x217A0. T_CG_CullZoom is
// the leaf beside it that divides the height's tangent by cg_fovScale (its
// pointer at 8280A628). T_AimAssist_FovScale is Advanced Warfare's
// sub_82106710 instruction for instruction: (.., state, tangent), state + 276.
#define T_CG_CullZoom          821F9558
#define T_CG_SetViewFov        821F91F0
#define T_DATA_CgPtr              0x828DDD00u
#define T_CG_VIEW_HALF_WIDTH      0x2179Cu
#define T_CG_VIEW_HALF_HEIGHT     0x217A0u
#define T_AimAssist_FovScale   82116550
#define T_AIM_STATE_REGISTER      r4
#define T_AIM_TURN_RATE_SCALE     276u

// The view turned by an angle (mouse_look.cpp): AimAssist_UpdateGamePadInput
// (0.89 of Advanced Warfare's sub_82108970). The aim assist's states are not
// at a fixed address either: the first client's is where 82794428 points
// (4864 bytes a client).
#define T_AimAssist_UpdateInput 82118E40   // (input, output)
#define T_DATA_AimAssistStatePtr  0x82794428u
#define T_AIMASSIST_FOV_SCALE     T_AIM_TURN_RATE_SCALE
// The part of it that turns the view by the right stick, as Advanced
// Warfare's (the third thing it calls; (input, output), the stick the pitch
// axis at +12 of the input and the yaw axis at +24, the angles in the output
// at +0 and +4, the rate it works up left in the aim assist state at +288 and
// +292). The opening of Loki asks the player for the right stick in a
// scripted struggle ("Use RS to aim and RT to fire"), which a finger's angle
// does not answer (C0131). The multiplayer's executable was not looked at.
#define T_AimAssist_TurnByStick 82117E78   // (input, output)
#define T_AIM_INPUT_PITCH_AXIS    12u
#define T_AIM_INPUT_YAW_AXIS      24u

// Not derived for this title: the code that reads each of these checks for zero.
#define T_DATA_DeviceTable        0u
#define T_DATA_ClientStates       0u
#define T_CLIENT_STRIDE           0u
#define T_CLIENT_VALID            0u
#define T_CLIENT_ORIGIN           0u
#define T_CLIENT_ANGLES           0u

#elif defined(AW_TITLE) && defined(AW_TITLE_MP)

#define MW2_TITLE_NAME  "AW multiplayer"
#define T_ENTRY_POINT   0x8213A6D0u          // the XEX header's ENTRY_POINT

// Where the title keeps the handle of the event its job worker on the
// console's hardware thread 1 holds the database thread with
// (processor_share.h): what sub_82471920 waits on after its Sleep(0) when
// the processor it is on is 1. The reset is inline, in the worker's loop
// (sub_8227E230, `if (worker == 2)`) and in sub_82295DB0.
#define T_DATA_Processor1Free  0x839DB034u

// The campaign's entries below, each found in this executable from the
// campaign's function: the D3D9 ones match instruction for instruction.
#define T_Com_Error            82485478   // 0.79 of the campaign's; one of the functions that leave by longjmp
#define T_Cbuf_AddText         824A2308   // the same "p<digit> " prefix parse (112, 80, 48, 50, 32)
#define T_D3D_Present          8210E6E0   // the one caller of VdSwap
#define T_D3D_ArenaWait        82102508
#define T_DEV_PresentInterval  14000u     // the flip packet writer, sub_8210D9A0, is the campaign's word for word
#define T_DEV_ProgressBlock    11024u
// The streamed-image pool's move, done by the GPU with a memory export
// (image_move.cpp): (destination, source, size), the campaign's sub_825A91F0
// laid beside this executable, with the same export stream constant
// (`lis r4,19200`). Without it a moved image is drawn as noise.
#define T_Image_FlushMove      822AEAA8
// The scene (render_size.cpp, MW2_SCENE): the function that makes the
// vidConfig of the sizes it is handed, the campaign's sub_825AB870 with the
// registers in another order: the same loads of what it is handed (+8, +12,
// +16, +20 and the bytes at +0 and +1), the same halfwords 512 and 1024
// stored at +16 and +18 of the vidConfig (844463EC). Its one caller is the
// renderer's start-up, sub_822AC740, which has sub_822AB420 write the
// console's sizes and hands it a copy of them.
#define T_R_SetVidConfigOfSizes 822AC2B0

// the kernel's data imports: the image's own import records, found by their
// (library, ordinal) words 0x000100AD, 0x00010059 and 0x00010193, each present once
#define T_DATA_TimeStampBundlePtr 0x820008A4u   // the KeTimeStampBundle import record
#define T_DATA_DebugMonitorPtr    0x82000998u   // the KeDebugMonitorData import record
#define T_DATA_ModuleHandlePtr    0x82000910u   // the XexExecutableModuleHandle import record

// The Lua library's error function, as the campaign's T_Lua_Error: the
// variadic function with the most callers in the interpreter's library (1160,
// all between 826E9AA0 and 8280A400). Every menu function of the engine's
// calls it with its usage text when its arguments are wrong (sub_82717800,
// "SetBotsTeamLimit" in the Lobby table at 820601C0, is one).
#define T_Lua_Error            827636B8

// Bots (aw_bots.cpp, MW2_BOTS). This executable has all of them: SV_AddBot
// (sub_824120C0) and SV_AddTestClient (sub_824123F0) are the two users of the
// format `connect bot%d "%s\name\%s\qport\%d\ctz\%s"` (8208F0B0), and the
// scripts of common_bots_mp.ff add and drop bots by what the lobby's Game
// Setup holds. That is part of the match rules ("mp/recipes.def"), which
// sub_82247CE0(which, reset) returns: two blocks of 0x28 bytes at 84779560,
// the first the one this copy's menus write (the Lobby table's functions
// call it with (0, 0)); +0 says the block holds anything. Read from the menu
// functions and from the engine's setters behind them:
//   +0x20  the connect type (sub_826D2E98 stores it): 0 "off", 1 "fill_open",
//          the values of the dvar bot_AutoConnectDefault (8208E994, its
//          value list at 8288FB08)
//   +0x21  the difficulty of the friendly bots and +0x22 of the enemy's
//          (sub_826D2C80(team, value)): recruit, regular, hardened, veteran,
//          and 4 for "default", a mix (the list at 8288FB14)
//   +0x23  how many friendly bots and +0x24 how many enemy bots
//          (sub_826D2BC8(team, count); "SetBotsTeamLimit")
// T_MatchRules_BotDefaults (rules) is the leaf sub_82247CE0 calls when it
// starts a block afresh: it fills the five bytes from the two dvars (6 and 6
// bots when bot_AutoConnectDefault is fill_open, none otherwise).
#define T_MatchRules_BotDefaults  82247A98
#define T_DATA_MatchRules           0x84779560u
#define T_MATCHRULES_BOT_CONNECT    0x20u
#define T_MATCHRULES_BOT_DIFFICULTY 0x21u
#define T_MATCHRULES_BOT_LIMIT      0x23u

// Unlocks (aw_unlock_all.cpp, MW2_UNLOCK_ALL). The four users of
// "mp/unlocktable.csv" at 823C9D30..823CA2B8 are the menu's item checks (the
// Lua IsItemUnlocked, sub_82719128, in the table at 82060238, calls the last
// with a controller and an item's name); each finds the row and calls
// T_Unlock_RowLockedForController(controller, table, row), which fetches the
// controller's stats and calls T_Unlock_RowLocked(controller, stats, table,
// row, int* needed). Both answer 0 for an item that can be used.
#define T_Unlock_RowLocked              82495080
#define T_Unlock_RowLockedForController 82496258
// What a supply drop gave (aw_unlock_all.cpp). The inventory is 2,500 items
// of 0x68 bytes for each controller (at 847E07E8 + controller * 0x40188 +
// 0x828; sub_82790420 finds one by its number). The task that fetched it
// from the service ends in sub_820FAD68, which hands the items to
// T_Inventory_Received (controller, count, items); each goes through
// sub_82794118 to T_Inventory_AddItem (controller, item, new), which takes
// the item's place or the first free one below 0x9C3. An item is 0x20 bytes:
// its number, how many, when it expires (-1: never), for how long (the
// largest int64: for ever), a word, and its kind as sub_82490598 reads it
// from column 0x34 of T_STR_StatsTable, "mp/statstable.csv", whose column
// 0x31 is the number ("0x%x"). T_StringTable_Find (type, name, 1) is what
// every user of a string table calls with type 0x2D.
#define T_Inventory_Received    827941A8
#define T_Inventory_AddItem     82794028
#define T_StringTable_Find      82587C90
// (controller, item number) -> how many the player has, behind the menus'
// Inventory_GetItemQuantity; and the two menu functions that list the
// inventory (through sub_82795CF8, which lists nothing until the fetch has
// ended).
#define T_Inventory_Quantity        82793118
#define T_Lua_Inventory_ArmoryItems 8270E880
#define T_Lua_Inventory_AllItems    8270EC48
#define T_STR_StatsTable        0x8206693Cu
// The menus' GetPlayerData and GetPlayerDataEx (the table of Lua functions at
// 82060180..): both end in sub_82700418, which pushes the value. T_Lua_ToString
// is lua_tolstring (L, index), which sub_826FFCF0 calls for a string argument.
#define T_Lua_GetPlayerData     82702F68
#define T_Lua_GetPlayerDataEx   82702BA8
#define T_Lua_ToString          820E3848
// The menus' TableLookup (file, column to search, value, column to return).
#define T_Lua_TableLookup       82701920
// The stats the menus read, as in the update: T_Stats_Buffer (controller)
// asks T_Stats_Group (controller) itself.
#define T_Stats_Group           8248E0C8
#define T_Stats_Buffer          8248EE00

// The server's patience (aw_server.cpp). sv_timeout (8208F288) and
// sv_connectTimeout (8208F294) are registered in sub_8240A938, the one user
// of either name, with 10 and 40 for defaults (0 to 1800), and the two
// pointers the registrations return are stored at the addresses below.
// sub_82405470, the only other user of the two, is SV_CheckTimeouts: it
// reads each dvar's number at +12, multiplies by 1000 and drops a client
// whose last packet is older (the player's states 2 and 5 against
// sv_timeout, the others above 1 against sv_connectTimeout).
#define T_SV_RegisterDvars          8240A938
#define T_DATA_SvTimeoutDvar        0x83D48738u
#define T_DATA_SvConnectTimeoutDvar 0x83D48734u
#define T_DVAR_INTEGER              12u

// The aim down the sight (weapon_timing.cpp, MW2_TRACE_AIM). Found in the
// running game and not in the image: the floats of its memory that are 0 from
// the hip and 1 at the sight, twice over, and of those the one that climbs by
// a frame's milliseconds over the weapon's aim time; the words beside it by
// what a sprint, a slide and a weapon switch change.
//
// The first local client's predicted player state: +0 the command time, +8
// the movement flags (0x4000 sprinting, 0x10 aiming), +0x2EC the weapon state
// (the low bits its kind: 32 a sprint's start, 35 sprinting, 36 its end, 70,
// 71 and 73 the same of a slide; bit 0x800 flips at each change), +0x2F0 the
// milliseconds that state has left, +0x2FC its animation (27, 28, 29 the
// sprint's three), +0x510 the weapon held (the low word its index, above it
// the attachments), +0x518 the aim, 0 to 1.
#define T_DATA_PredictedPlayerState 0x8362E3CCu
#define T_PS_COMMAND_TIME           0x0u
#define T_PS_WEAPON_STATE           0x2ECu
#define T_PS_WEAPON_STATE_KIND      0x7FFu
#define T_PS_WEAPON_TIME            0x2F0u
#define T_PS_HELD_WEAPON            0x510u
#define T_PS_HELD_WEAPON_INDEX      0xFFFFu
#define T_PS_AIM_FRACTION           0x518u
// The weapons by index, 486 pointers into the array of 0xAE8-byte weapon
// definitions at 82E530EC (index 0 is "none"). A definition: +0 its name,
// and in milliseconds +0x45C the sprint's start, +0x464 its end, +0x6E4 the
// aim in, +0x6E8 the aim in begun during a sprint's end, +0x6EC the aim out.
// Checked against play: the ASM1's 150, 200, 200, 300 and 200 are the weapon
// state's times and the aim's rates frame by frame, the combat knife's 300
// and 300 its sprint's.
#define T_DATA_WeaponTable          0x82A81D80u
#define T_WEAPON_NAME               0x0u
#define T_WEAPON_SPRINT_IN          0x45Cu
#define T_WEAPON_SPRINT_OUT         0x464u
#define T_WEAPON_AIM_IN             0x6E4u
#define T_WEAPON_AIM_IN_FROM_SPRINT 0x6E8u
#define T_WEAPON_AIM_OUT            0x6ECu

// ---- field of view (field_of_view.cpp) ----
// Found from the two settings' pointers, which sub_8281B4D0 stores: cg_fov's
// at 829FF390 and cg_fovScale's at 829FF38C. The scripts put cg_fov back to
// 65 at every spawn, as Modern Warfare 3's do.
//   T_CG_ViewFov     (local client): cg_fov, or the weapon's, a turret's or a
//                    kill camera's, times cg_fovScale and the scripts'
//                    "fov_scale" of the client (sub_8262DE80), held between
//                    cg_fovMin and 170.
//   T_CG_CullZoom    the zoom the distance culls take, divided by both scales.
//   T_CG_SetViewFov  (local client, angle): what sub_826306F8 hands the angle
//                    to. It keeps tan(angle / 2) / tan(32.5 degrees) at cg +
//                    0x44914, the input's sensitivity scale; cg is [82ACFE38] +
//                    client * 0xC0B00.
//   T_AimAssist_FovScale (local client, state, tan(half the view's height)):
//                    state + 260 is that tangent over tan(65 * both scales /
//                    2) * 0.75, the pad's turn rate scale.
#define T_CG_ViewFov           82630250
#define T_CG_CullZoom          8262DEF8
#define T_CG_SetViewFov        8262E608
#define T_DATA_CgArray            0x82ACFE38u
#define T_CG_STRIDE               0xC0B00u
#define T_CG_ZOOM_SENSITIVITY     0x44914u
#define T_AimAssist_FovScale   827D0A18
#define T_AIM_STATE_REGISTER      r4
#define T_AIM_TURN_RATE_SCALE     260u
// The effects a slide and the other exo moves play on the view
// (vfx/code/slide_view and the like, chosen by sub_82677120) have a sprite
// that blurs the picture's edges, of a material named "radialblur_sprite_...":
// ten units ahead of the eye and 9.6 by 5.4 either way, which covers a view
// of 65 degrees and is a blurred rectangle in the middle of a wider one.
// T_FX_PlayOnTag (local client, effect, entity, tag) plays an effect on an
// entity's tag. An effect has its three element counts at +0x10 and the
// elements at +0x30, 0x120 bytes each: +0xB4 its kind (0 to 2 are sprites),
// +0xB6 how many visuals, +0xB8 how many
// intervals the samples span, +0xC0 the samples and +0xC4 the one visual, a
// material, whose name is its first word. A sample is 0x70 bytes, a base and
// an amplitude of 0x38 each with the sprite's two half sizes at +0x24. A
// setting's value is at +12.
#define T_FX_PlayOnTag         82676CF0
#define T_DATA_CgFovDvar          0x829FF390u
#define T_DVAR_REAL               12u

// Not derived for this title: the code that reads each of these checks for zero.
#define T_DATA_DeviceTable        0u
#define T_DATA_ClientStates       0u
#define T_CLIENT_STRIDE           0u
#define T_CLIENT_VALID            0u
#define T_CLIENT_ORIGIN           0u
#define T_CLIENT_ANGLES           0u

// ---- the view turned by an angle (mouse_look.cpp) ----
// As Modern Warfare 3's block has it. AimAssist_UpdateGamePadInput
// (sub_827D1B80, the one function that copies the input's pitch at +8 and
// yaw at +20 to the output's +0 and +4 before anything else) has the local
// client at +44 of its input; the first client's aim assist state is at
// 82986EA0 (4816 bytes a client), and the zoom factor its turn rates are
// scaled by is the one T_AimAssist_FovScale keeps there.
#define T_AimAssist_UpdateInput 827D1B80   // (input, output)
#define T_DATA_AimAssistState     0x82986EA0u
#define T_AIMASSIST_FOV_SCALE     T_AIM_TURN_RATE_SCALE

#elif defined(AW_TITLE)

#define MW2_TITLE_NAME  "AW campaign"
#define T_ENTRY_POINT   0x8263ED28u          // the XEX header's ENTRY_POINT

// Where the title keeps the handle of the event its job worker on the
// console's hardware thread 1 holds the database thread with
// (processor_share.h): what sub_8241FF70 waits on after its Sleep(0) when
// the processor it is on is 1; sub_82420088 resets it, from the worker's
// loop (sub_825E1870, `if (worker == 2)`), sub_825C2790 and sub_825C2940.
// And the Lua menus' garbage collection on a worker, which enters the menus'
// critical section and waits for it (Ghosts' sub_821E8DF8 with one more
// check), the wait for work, called at the same place of the worker's
// loop, and the yield.
#define T_DATA_Processor1Free  0x83EF9364u
#define T_LUI_WorkerJob        821C8D78
#define T_Job_WakeWait         8241FF18
#define T_DB_Yield             8241FF70

// the engine
// MW3's sub_8229D688 (0.99 of its instructions' kinds in order): (code,
// format, ...), a format buffer and longjmp.
#define T_Com_Error            82417C20
// MW3's sub_8228CA48 instruction for instruction: (localClientNum, text) with
// the "p<digit> " client prefix parse.
#define T_Cbuf_AddText         82408B70
// The Lua library's error function, luaL_error: the variadic function with the
// most callers in the executable (874, all in the interpreter's library); it
// formats into the state, adds where the script was, and raises.
#define T_Lua_Error            8214C1F0
// The first run's safe-area screen (first_run_safe_area.cpp): Lua
// (ui/lui/bootscreenmargins.lua, `boot_screen_margins`), opened by Brightness'
// A. Its A is held back until a direction has been pressed once (the menu's
// ContinueMessageVisible), whatever the margins are, so no preset brings it
// up. The lockout menu's Start opens Brightness only for a profile without
// hasEverPlayed_MainMenu (main_menu sets it on every visit, with
// profile_SetHasEverPlayed_MainMenu, and writes the profile): set here with
// the margins at the whole screen (profileMenuOption_safeAreaHorz and _Vert,
// kept by profile_menuDvarsFinish), Start goes to the main menu.
#define T_SAFE_AREA_FRESH_PROFILE "set profileMenuOption_safeAreaHorz 1;set profileMenuOption_safeAreaVert 1;profile_menuDvarsFinish;profile_SetHasEverPlayed_MainMenu"
// The streamed images' pool moves a block by having the GPU copy it (a vertex
// shader's memory export, which the renderer drops), so the copy is made
// here, at its draw (image_move.cpp). (destination, source, size, last):
// MW3's sub_823D4398 by 0.85 of its instructions' kinds, and read: the copy
// draw's stream constant is 0x40000000 | the destination's physical address
// in dwords, as MW3's, and a move down onto its own source is drawn in
// pieces no longer than the distance, which one memmove at the first of
// them covers. Without it every texture the pool had moved was whatever lay
// at its new place: buildings, faces and the drop pod drawn as coloured
// noise from Seoul's first minute.
#define T_Image_FlushMove      825A91F0
// SaveMemory's commit, (save handle): a handle whose state (+2372) is 2,
// waiting, becomes the committed one (3), its name goes to the profile and
// EXE_CHECKPOINT_REACHED is printed; it answers 1, or 0 for any other state.
// Reached from the script's CommitSave (sub_8239FA28 through sub_82374E38)
// and from a request with flag 2 (sub_823C1FB8). Found from
// XamContentCreateEx's callers upwards: sub_824E06F8 opens the package,
// sub_823BFF60 writes the file, sub_823C1F50 is the committed save's write
// and `savegame_lastcommit` (sub_825232C8) its command (checkpoint_save.cpp).
#define T_SaveMemory_Commit    823C1E40
// What finishes a queued save request, (request, save handle): flag 2 of the
// request's word at +392 commits it (sub_823C1FB8) and flag 4 writes it to
// the device (sub_823C1F50). The script's SaveGame gives 2, and 4 with it
// when its fifth argument is set; a level's start gives 6 ("Start Level
// Save", sub_8252A6F8); SaveGameNoCommit gives 1.
#define T_G_FinishSaveRequest  82374DA8
#define T_SAVE_REQUEST_FLAGS   392u
#define T_SAVE_REQUEST_WRITE   4u

// the D3D9 library (XDK 21256)
// The one caller of VdSwap; 0.92 of MW3's sub_820A16E8.
#define T_D3D_Present          820D9030
// MW3's sub_8209B5E8 instruction for instruction (and MW2's, by
// tools/port_hooks.py): the first load is [device+11024].
#define T_D3D_ArenaWait        820DD7F8
// The routines every shader the title loads goes through (shader_preload.cpp):
// sub_820DB2B8 is MW3's sub_820984F0 word for word (the leaf of fourteen),
// called from two places, and sub_820E54C0 its sub_820A4468 (393
// instructions, equal but for what the linker fills, with its four large
// immediates), called from three, each the only match in the image. For the
// app's list of a level's pipelines (T_SHADERS_KNOWN,
// gpu/vulkan/known_pipelines.h); where no list is in use nothing is done with
// the programs, as before the title had the hooks.
#define T_D3D_InitPixelShader  820DB2B8
#define T_D3D_PatchVertexFetches 820E54C0
#define T_SHADERS_KNOWN        1
// The device structure, from the flip packet writer (sub_820D82E8, MW3's
// sub_820A11B8), which reads 11028, the present interval, 12284 (MW3: 12156),
// 11028 and 11069 in MW3's order.
#define T_DEV_PresentInterval  14000u   // D3DRS_PRESENTINTERVAL (MW3: 13872)
#define T_DEV_ProgressBlock    11024u   // the arena progress block, where MW3 has it

// the scene (render_size.cpp, MW2_SCENE)
// R_VideoSizes is here (sub_825AC6D8: hi-def and widescreen bytes, the
// refresh rate, a 1024x600 scene, a 1280x720 frame and 2 samples) and
// nothing calls it: the renderer's start-up, sub_825AC798, writes the same
// seven words itself (li 1024, li 600, li 1280, li 720 into 84990770),
// copies them to its stack and hands the copy to this, its one caller. It
// is R_SetVidConfig taking the sizes as an argument: it stores the scene at
// +0 and +4 of the vidConfig (849907F4), the frame at +8 and +12, the aspect
// at +32 by the widescreen byte, and the two pixel aspects worked out of the
// sizes. What the start-up calls next (sub_825ABD18) is handed the same copy.
#define T_R_SetVidConfigOfSizes 825AB870
// Bink 2, linked in (the BINK section), named by what the cinematic's update
// (sub_8258CB98) does with each: it sleeps while BinkWait says so, starts a
// frame's decode on Bink's two threads and polls for its end, then steps to
// the next frame, comparing FrameNum (+12) with Frames (+8) around them
// (movie_trace.cpp, MW2_TRACE_MOVIES).
#define T_Bink_Open               82713108   // (name or memory, flags)
#define T_Bink_DoFrameAsync       82714718   // (bink, first thread, second thread)
#define T_Bink_DoFrameAsyncWait   82714570   // (bink, microseconds): nonzero once decoded
#define T_Bink_NextFrame          82713AF0

// the kernel's data imports, as the multiplayer's
#define T_DATA_TimeStampBundlePtr 0x82000874u   // the KeTimeStampBundle import record
#define T_DATA_DebugMonitorPtr    0x82000970u   // the KeDebugMonitorData import record
#define T_DATA_ModuleHandlePtr    0x8200089Cu   // the XexExecutableModuleHandle import record

// ---- field of view (field_of_view.cpp) ----
// As the multiplayer's above, found from cg_fovScale's pointer (828FD154,
// stored by sub_82364310), with one difference: CG_ViewFov (822199C8) is not
// hooked. CG_SetViewFov, which is handed its answer, writes that angle back:
// into cg_fov (through sub_824A0818, divided by the scales) and into cg +
// 0x423A8, the view a script's change over a time starts from. So the angle
// is left the title's, and the tangents of half the view that CG_SetViewFov
// keeps (sub_8248A278 writes the width's at cg + 0x27010 and the height's,
// tan(angle / 2) * 0.75, at cg + 0x27014) are scaled instead. The campaign
// has one client: its cg is the structure at 82A67680 itself. The aim
// assist's state has the turn rate's scale at + 276.
#define T_CG_CullZoom          822174B8
#define T_CG_SetViewFov        82216E88
#define T_DATA_Cg                 0x82A67680u
#define T_CG_VIEW_HALF_WIDTH      0x27010u
#define T_CG_VIEW_HALF_HEIGHT     0x27014u
#define T_AimAssist_FovScale   82106710
#define T_AIM_STATE_REGISTER      r4
#define T_AIM_TURN_RATE_SCALE     276u
// As the multiplayer's: here the function is the effects' own (sub_822F4A80,
// which sub_821E19E8 hands the view's effects), with the effect in r4 too;
// cg_fov's pointer is at 828FD160.
#define T_FX_PlayOnTag         822F4A80
#define T_DATA_CgFovDvar          0x828FD160u
#define T_DVAR_REAL               12u

// Not derived for this title: the code that reads each of these checks for zero.
#define T_DATA_DeviceTable        0u
#define T_DATA_ClientStates       0u
#define T_CLIENT_STRIDE           0u
#define T_CLIENT_VALID            0u
#define T_CLIENT_ORIGIN           0u
#define T_CLIENT_ANGLES           0u

// The view turned by an angle (mouse_look.cpp), as the multiplayer's block
// above has it: AimAssist_UpdateGamePadInput is sub_82108970 and the first
// client's aim assist state is at 828372B0 (4880 bytes a client).
#define T_AimAssist_UpdateInput 82108970   // (input, output)
#define T_DATA_AimAssistState     0x828372B0u
#define T_AIMASSIST_FOV_SCALE     T_AIM_TURN_RATE_SCALE
// The part of AimAssist_UpdateGamePadInput that turns the view by the right
// stick, (input, output) as its caller: the angles in the output are turned
// at a rate it works up from the stick and leaves at +296 and +300 of the
// client's aim assist state, which sub_82106260 hands to whoever asks how
// the camera is being moved -- the script of the rail guns at the end of
// Armada (sanfran_b), which turns them by that rate and not by the view
// (C0020). The stick is the pitch axis at +12 of the input and the yaw axis
// at +24, between the angles and their limits (CL_GamepadMove, sub_8223E968,
// fills them in). A finger's turn is on the stick as well as in the angles
// here (mouse_look.cpp). The multiplayer's two executables were not looked
// at for it.
#define T_AimAssist_TurnByStick 82107FC8   // (input, output)
#define T_AIM_INPUT_PITCH_AXIS    12u
#define T_AIM_INPUT_YAW_AXIS      24u

#elif defined(WAW_TITLE) && defined(WAW_TITLE_MP)

#define MW2_TITLE_NAME  "WaW multiplayer"
#define T_ENTRY_POINT   0x8238F5B0u          // the XEX header's ENTRY_POINT
// Its Xbox LIVE lobbies are Call of Duty 4's (kernel/xam.cpp): a Find Match
// search asked again, and the skill the host reads before it makes the teams
// ("Making balanced teams" for good without an answer; seen with two copies).
#define T_IW3_LIVE 1

// The campaign's entries below. Cbuf_AddText, Com_Printf and R_VideoSizes
// are the campaign's functions instruction for instruction, each matched
// once; Com_Error is again the function with the most callers (290) that
// leaves by longjmp.
#define T_Com_Error            8226E5A8
#define T_Cbuf_AddText         8226C540
#define T_Com_Printf           8226E120
#define T_R_VideoSizes         823E7FC0
// This executable's D3D9 is the link-time-optimised build (D3D9LTCG), as
// MW2's is: the arena wait has the timer's start inlined, as MW2's
// sub_820B9800, and the flip packet writer (sub_820DE988) reads 10900, the
// present interval, 11852 (MW2: 11860), 10900, 10941.
#define T_D3D_Present          820DEEF8   // the one caller of VdSwap
#define T_D3D_ArenaWait        820D4EF0
#define T_Bink_Open               82457DB0   // 4120 bytes, as MW2's
#define T_Bink_DoFrame            824597A0   // 1432 bytes
#define T_Bink_NextFrame          82459D38   // 476 bytes

#define T_DEV_PresentInterval  13596u
#define T_DEV_ProgressBlock    10896u

// the kernel's data imports, found as the campaign's below
#define T_DATA_TimeStampBundlePtr 0x820007D0u
#define T_DATA_DebugMonitorPtr    0x82000940u
#define T_DATA_ModuleHandlePtr    0x820007ACu

// Not derived for this executable: the code that reads each checks for zero.
#define T_DATA_DeviceTable        0u
#define T_DATA_ClientStates       0u
#define T_CLIENT_STRIDE           0u
#define T_CLIENT_VALID            0u
#define T_CLIENT_ORIGIN           0u
#define T_CLIENT_ANGLES           0u

// Bots (bots.cpp, MW2_BOTS), as Call of Duty 4's block has them and found by
// reading this executable beside that one. IW's test clients are whole here
// too: SV_AddTestClient is sub_82281F08, the one user of the format
// `connect "\cg_predictItems\1...\name\Larry%d\xuid\%s\xnaddr\%s\natType\2
// \protocol\%d"` (82040A30), which the script's addtestclient (sub_822395C8,
// from the function table at 82476498) calls. It tokenises the line into the
// server's argv, calls SV_DirectConnect with {type 0, IP 0, the port from a
// counter at 82F4B9D0}, finds the client by that address, sets its
// test-client flag (client+0xB561C), and calls SV_SendClientGameState and
// SV_ClientEnterWorld with an empty usercmd of 0x2C bytes. SV_BotUserMove
// (sub_82286D68, which reads the dvar sv_botsRandomInput at 84F33BD8) is the
// stock think for one client and SV_BotUserMoves the loop over those of
// address type 0, called first thing every server frame (sub_82287400).
#define T_SV_BotUserMoves       82286F48
#define T_SV_BotFrameBegin      822826E0   // what SV_BotUserMoves calls first
// (the address by value in r3:r4), `connect "<userinfo>"` in the server's
// argv ("Going from CS_FREE to CS_CONNECTED"). The userinfo's protocol must
// be 92 (cmpwi at 82281634, and the literal SV_AddTestClient formats).
#define T_SV_DirectConnect      822815B0
#define T_SV_PROTOCOL             92u
#define T_SV_SendClientGameState 82280080  // (client): state 3; EXE_NEEDSTATS without the flag
#define T_SV_ClientThink        82280F38   // (client, usercmd*)
#define T_SV_ClientEnterWorld   82280598   // (client, usercmd*): state 4 and ClientBegin
#define T_SV_DropClient         8227FDE0   // (client, reason, tell); "Going to CS_ZOMBIE from %i for %s"
// (client, text, clientOK): the one caller of ClientCommand (sub_82211180).
#define T_SV_ExecuteClientCommand 82280C60
// This executable has the two the later games have: (text) into the server's
// argv, and the line taken off again.
#define T_SV_Cmd_TokenizeString 8226CE38
#define T_SV_Cmd_EndTokenizedString 8226CE58
// Cmd_MenuResponse_f (sub_82211070, ClientCommand's "mr") reads a menu's name
// with it: configstring 2180 + the index, 32 of them. It compares the server
// id with the dvar sv_serverid, registered at 82283EA4 into 84F33BC8.
#define T_SV_GetConfigstring    82283558   // (index, buffer, size)
#define T_CS_MENUS                0x884u
#define T_DATA_ServerIdDvar       0x84F33BC8u
// What the script's sightTracePassed (sub_822332A8, the function table at
// 82475EBC) reaches through sub_8221E168: (int* hit, start, end, pass0,
// pass1, mask, 0, 0), with no bounds; 0x3FF is no entity, and the mask is
// the script's when characters do not block (00801803).
#define T_SV_SightTrace         8228D980
#define T_SV_SIGHT_TRACE_NO_BOUNDS 1
#define T_ENTITYNUM_NONE          0x3FFu
// svs (82FF7C80, SV_AddTestClient's lis/addi): +0xB8004 time, +0xB8010 the
// clients. The count is the dvar sv_maxclients (the pointer at 82FF7C08).
#define T_DATA_Svs                0x82FF7C80u
#define T_SVS_TIME                0xB8004u
#define T_SVS_CLIENTS             0xB8010u
#define T_DATA_MaxClientsDvar     0x82FF7C08u
// A server client (0xB762C bytes): +0 state (0 free, 1 zombie, 2 connected,
// 3 primed, 4 active), +8 the delta message, +0x10 the netchan (its outgoing
// sequence first), +0x20 the address (type, IP, port at +8), +0x21324 the
// gentity, +0x21328 the name, +0xB561C the test-client flag.
#define T_SVCLIENT_SIZE           0xB762Cu
#define T_SVCLIENT_ACTIVE         4u
// The script's team setter (sub_82207230) refuses a client number above 24.
#define T_SV_MAX_CLIENTS          24
#define T_SVCLIENT_DELTA_MESSAGE  0x8u
#define T_SVCLIENT_NETCHAN        0x10u
#define T_SVCLIENT_ADDRESS        0x20u
#define T_SVCLIENT_GENTITY        0x21324u
#define T_SVCLIENT_TEST_CLIENT    0xB561Cu
// The first slot SV_DirectConnect offers a player who is not in the party and
// not invited (82281BE0; a dvar pointer, the integer at +12).
#define T_DATA_FirstPublicSlotDvar 0x82FF7C04u
#define T_DVAR_CURRENT            12u
// A gentity (0x330 bytes, the array at 82B9C230): +0x184 the gclient, +0x1D4
// health (the script's entity field table, 820349F0). A gclient (0x3C6C
// bytes): the player state first, then what the script's client fields read
// (the table at 82025B90, six words an entry, and its setters): +0x39AC the
// session state (0 playing), +0x39BC the killcam's archive time, +0x39C0
// score, +0x39C4 deaths, +0x39C8 kills, +0x3A80 the team, +0x3AB8 the name.
// The player state: +0x20 the origin (the script's setorigin, sub_8220A140),
// +0x7C the delta angles and +0x124 the view angles (SetClientViewAngle,
// sub_82207C38), +0x104 the weapon SV_BotUserMove copies into its usercmd;
// the view height follows the view angles as in Call of Duty 4.
#define T_GENTITY_CLIENT          0x184u
#define T_GENTITY_HEALTH          0x1D4u
#define T_GCLIENT_SESSION_STATE   0x39ACu
#define T_GCLIENT_ARCHIVE_TIME    0x39BCu
#define T_GCLIENT_TEAM            0x3A80u
#define T_GCLIENT_NAME            0x3AB8u
#define T_PS_ORIGIN               0x20u
#define T_PS_DELTA_ANGLES         0x7Cu
#define T_PS_VIEW_ANGLES          0x124u
#define T_PS_VIEW_HEIGHT          0x134u
#define T_PS_WEAPON               0x104u
// What the script's giveMaxAmmo (sub_82209DA8, from the player method table
// at 82026628) does, as Call of Duty 4's: the player state's ammunition is a
// word for each ammunition type from +0x178, the type the word at +0x3F4 of
// the weapon's definition (the table at 824B6338); the weapon's model is a
// byte for each weapon from +0x11E4.
#define T_BG_AmmoMax            82144900   // (player state, weapon, 0)
#define T_G_AddAmmo             822185E0   // (gentity, weapon, model, rounds, fill the clip)
#define T_DATA_WeaponDefs         0x824B6338u
#define T_WEAPONDEF_AMMO_TYPE     0x3F4u
#define T_PS_AMMO                 0x178u
#define T_PS_WEAPON_MODELS        0x11E4u
// The usercmd SV_BotUserMove fills (0x2C bytes): +0 the server time, +4 the
// buttons (it presses 1 and 0x28), +8 the angles as 16-bit values in a word
// each, +0x14 the weapon as a byte, +0x16 forward and +0x17 right as signed
// bytes.
#define T_USERCMD_SIZE            0x2Cu
#define T_USERCMD_BUTTONS         0x4u
#define T_USERCMD_ANGLES          0x8u
#define T_USERCMD_WEAPON          0x14u
#define T_USERCMD_WEAPON_SHIFT    24u
#define T_USERCMD_MOVE            0x16u

// The view turned by an angle (mouse_look.cpp), as the campaign's block
// below has it: AimAssist_UpdateGamePadInput is sub_821252A8, called by
// CL_GamepadMove (sub_821ADF78), the first client's aim assist state is at
// 8249E190 and its turn rates (sub_821245A0) read the Sensitivity option out
// of the settings of the controller the local client is on.
#define T_AimAssist_UpdateInput 821252A8   // (input, output)
#define T_AIM_INPUT_LOCAL_CLIENT  40u
#define T_DATA_AimAssistState     0x8249E190u
#define T_AIMASSIST_FOV_SCALE     96u
#define T_CL_ControllerOf       821B2848   // (local client) -> its controller, -1 for none
#define T_Gamepad_Settings      822D4EC0   // (controller) -> its settings, the Sensitivity option at +4

// Unlocks (iw3_unlock_all.cpp, MW2_UNLOCK_ALL), as Call of Duty 4's
// multiplayer has them: the one caller of the three operators, the stat read
// of `stat` (inlined in that caller here) and `statRangeAnyBitsSet`
// (sub_822900F8), and the users of "dvarint( %s ) = %i" and its two
// neighbours.
#define T_UI_RunOperator          82291A28   // 9912 bytes
#define T_UI_StatRead             822E5278   // (controller, index) -> value
#define T_UI_StatWrite            822E53D8   // (controller, index, value)
#define T_Stats_Init              822E6428   // (controller)
#define T_CG_ServerCommand        8218BA00
#define T_UI_OpDvarInt            8228F800   // (operand, result)
#define T_UI_OpDvarBool           8228F718

// The class slots a prestige opens (Custom 6 to 10). The menus' statements
// are run by sub_822941B8 (controller, statement {count, entries}, result),
// an entry {0, operator} or {1, type, value}. The match's script asks too:
// maps/mp/gametypes/_class.gsc's `self getstat( 2326 )`, the method the
// table at 0x82487F08 names "getstat", which reads the client's stat through
// sub_8227F8A8(client, index). The script's position is the first word of
// the frame the VM's state points at (+12), right behind the call: the
// method's two bytes, the call's opcode, `self` (0x0F) and before that the
// number as the script wrote it, opcode 0x06 and sixteen bits.
#define T_UI_RunStatement         822941B8   // (controller, statement, result)
#define T_Scr_GetStat             8223A470   // (the player's entity reference)
#define T_SV_GetClientStat        8227F8A8   // (client, index) -> value
#define T_DATA_ScrVmFrame         0x85BB3FA4u
#define T_SCR_OP_UnsignedShort    0x06u
// The effects' budget (effect_limit.cpp), the campaign's below. D3D's
// D3DDevice_GetCounter (device, counter) -> f1, the jump to sub_820DC400 the
// title calls: counter 1 is D3DCOUNTER_FRAMESPERSECOND, the timebase's 50 MHz
// over the ticks between the last two swaps (device+21588 over +21576, set by
// sub_820DD058). The back end (sub_823F4810) asks it once a frame, and a
// 3600-frame average (sub_821BD5E8) is the only other caller.
#define T_D3D_GetCounter          820DD338
// (share in f1): the share of the effects' elements to leave out, 0 to 1,
// mixed a tenth into the share kept at T_DATA_EffectLimitShare; the elements'
// draw (sub_821FCBF0) leaves out those whose number is under it.
#define T_R_SetEffectLimit        821FEF60
#define T_DATA_EffectLimitShare   0x82B57084u
// What the last frame's query around the effects' draw list counted.
#define T_DATA_EffectLimitPixels  0x85DBB9D4u
// The job system (waw_job_wait.cpp), the campaign's below. The multiplayer's
// worker thread (sub_82413120) calls T_Job_WorkerLap for ever, as the
// campaign's (sub_8242CEA0) does, and its 27 queues are the same: the two
// functions below are the campaign's sub_8242CBD8 and sub_8242CF40, each the
// only function of the multiplayer's with the same instructions, and the
// queues' base is where the lap and T_Job_Add both put it (0x85FF0000 less
// 17152; the campaign's is 0x84E72880).
#define T_Job_WorkerLap        82412E58
#define T_Job_Add              824131C0
// T_Job_Help is the campaign's sub_8242CCA8 (the wait for jobs, below): sub_82412F28 here, the only function with the same
// instructions and the same 288 bytes (tools/find_in_title.py's signature, over the two images).
#define T_Job_Help             82412F28
#define T_JOB_QUEUES           0x85FEBD00u
#define T_JOB_QUEUE_COUNT      27u
#define T_JOB_QUEUE_BYTES      128u
#define T_JOB_QUEUE_READY      16u

#elif defined(WAW_TITLE)

#define MW2_TITLE_NAME  "WaW campaign"
#define T_ENTRY_POINT   0x82384158u          // the XEX header's ENTRY_POINT
// Cooperative and Nazi Zombies are this executable's, with Xbox LIVE and
// System Link menus of their own: it has a network link when an online
// service started (kernel/net.cpp), and its lobbies are the multiplayer's.
#define T_COOP_ONLINE 1
#define T_IW3_LIVE 1

// the engine
// The function with the most callers (341) that leaves by longjmp; (code,
// format, ...) as Call of Duty 4's: r5 to r10 are the variadic arguments it
// stores first.
#define T_Com_Error            8223AB88
// (localClientNum, text), with the "p<digit> " client prefix parse (the byte
// compares against 112, 80, 48 and 32); found from the start-up function
// (sub_8223CC68) that queues "exec default.cfg" through it.
#define T_Cbuf_AddText         82238978
// (channel, format, ...): MW2's sub_82280900 instruction for instruction
// (tools/port_hooks.py: one match, 124 bytes).
#define T_Com_Printf           8223A6B8
// The one caller of XGetVideoMode, MW2's sub_8238E5D0 with the wide-screen
// test moved: the hi-def flag at +1, a 1024x600 scene at +8 and a 1280x720
// frame at +16 of the structure in r3 (render_size.cpp).
#define T_R_VideoSizes         823F9088

// the D3D9 library (XDK 7645), not the link-time-optimised build in this
// executable. The one caller of VdSwap.
#define T_D3D_Present          8235E6D8
// (device, position, sequence): the first load is [device+10896] and the
// compares are MW2's sub_820B9800's; the timer it starts and stops around
// the wait is a call here (sub_82362FE0, sub_82363010).
#define T_D3D_ArenaWait        82354460
// (query): D3DQuery::GetData (sub_823644D0) with D3DGETDATA_FLUSH and four
// bytes, again and again with a Sleep(0) between until it stops answering
// "not yet". The back end waits here for a view's occlusion count in the
// middle of a frame; found in a two-player split screen of Nazi Zombies,
// which stood here for good as the level began (a single view never came).
#define T_D3D_QueryWait        82405778
// The effects' budget (effect_limit.cpp), as in the multiplayer: the
// back end is sub_82406C70, the average's function sub_82145560, the
// elements' share is read in the same way.
#define T_D3D_GetCounter       8235AFD0
#define T_R_SetEffectLimit     82170908
#define T_DATA_EffectLimitShare   0x828D5854u
#define T_DATA_EffectLimitPixels  0x84C37754u
// The job system (waw_job_wait.cpp). A worker thread (sub_8242CEA0) calls
// T_Job_WorkerLap for ever: it clears the workers' event (sub_822410A8,
// NtClearEvent) and takes what the 27 queues hold (sub_8242C870) until a
// pass over them finds nothing, and never waits. T_Job_Add (queue, entry)
// is the one function that puts an entry in a queue: it counts it in at the
// queue's +16, which is what a lap reads. The queues are 128 bytes each.
#define T_Job_WorkerLap        8242CBD8
#define T_Job_Add              8242CF40
// T_Job_Help (predicate): the wait a thread makes for jobs it needs done. sub_8242CDC8 (the multiplayer's sub_82413048)
// calls it for ever, between two looks at the predicate it was given; it clears the workers' event (sub_822410A8), takes
// what the queues hold the way a lap does and answers whether the predicate is met. No call of that loop waits, sleeps or
// yields, so the thread is in it for as long as the jobs it waits for are not done.
#define T_Job_Help             8242CCA8
#define T_JOB_QUEUES           0x84E72880u
#define T_JOB_QUEUE_COUNT      27u
#define T_JOB_QUEUE_BYTES      128u
#define T_JOB_QUEUE_READY      16u
// Bink 1, linked in (the BINK section): MW2's three functions, each matched
// once with MW2's size (tools/port_hooks.py).
#define T_Bink_Open               824719B0   // 4120 bytes
#define T_Bink_DoFrame            824733A0   // 1432 bytes
#define T_Bink_NextFrame          82473938   // 476 bytes
// The device structure, from the flip packet writer (sub_8235E1E8, MW2's
// sub_820C2E60), which reads 10900, the present interval, 11852 (MW2:
// 11860), 10900, 10941.
#define T_DEV_PresentInterval  13596u   // D3DRS_PRESENTINTERVAL, where MW2 has it
#define T_DEV_ProgressBlock    10896u   // the arena progress block, where MW2 has it
// SaveMemory's commit, (save handle), as Advanced Warfare's: a handle whose
// state (+0x100A0) is 4, waiting, becomes the committed one (5) and
// EXE_CHECKPOINT_REACHED is printed; it answers 1, or 0 for any other state.
// Reached from the script's CommitSave (sub_821DE090 through sub_821CBC18)
// and from a request with flag 2 (sub_82213280, which falls into it).
// `savegame_lastcommit` (sub_822472B0, registered in sub_822472F8) writes the
// committed save: sub_82213168, then sub_82212438 the package and the file
// (checkpoint_save.cpp).
#define T_SaveMemory_Commit    82213020
// What finishes a queued save request, (request, save handle): flag 2 of the
// request's word at +392 commits it and flag 4 writes it to the device
// (sub_821CBA60). The script's SaveGame and SaveGameNoCommit give 2 and 1; a
// level's start gives 6 ("Start Level Save", sub_822BFCB8), the one write
// the title makes itself outside Save and Quit.
#define T_G_FinishSaveRequest  821CE648
#define T_SAVE_REQUEST_FLAGS   392u
#define T_SAVE_REQUEST_WRITE   4u
// Nazi Zombies commits a save too as a match begins
// ("autosave\nazi_zombie_prototype-zombie_start", AUTOSAVE_LEVELSTART).
// Written as it was committed, it took the place of the campaign's
// checkpoint, the one file on the device, which Resume Game loads; unhooked,
// a match wrote nothing. A request whose name begins so stays in memory.
#define T_SAVE_NAME_KEPT_IN_MEMORY "autosave\\nazi_zombie"
// A save is made in two halves, and the file holds both. The server's (the
// game's state: entities, scripts) is put in the save's first buffer by the
// request itself (sub_821CE550). The client's (the effects, the HUD and the
// rest it keeps) is put in the second buffer by the client's own frame
// (sub_8212C8A8 calls sub_822C5950 when the server's command to save has
// reached it, a frame or more after the request): it plays the client's
// state into the buffer at +0x8050 of the newest save (sub_82212518 while
// sv_running), puts that length in the save's header and sets the byte at
// +0x10500, which stays set until the next save in the object begins
// (sub_822127A0 clears it). A request that writes (flag 4) waits for the
// byte (sub_821CBAD0 writes a pending save once it is set); the write of
// `savegame_lastcommit` (sub_822472B0, sub_82213168) does not look. A script's
// SaveGame commits in the call that finishes the request, before the client's
// half is made, and on the console the command comes much later (Save and
// Quit); written the moment the commit was told, the file had a second
// buffer of 4 bytes and a header that gave its length as 0, which the title
// cannot read back: it asks for the 0 bytes and takes the answer "nothing
// read" for a failed device (sub_822AD2A0, GAME_SAVE_UNABLE_TO_READ_FROM_DEVICE
// from sub_82212180, called by the loader sub_82212C88).
#define T_CL_SaveClientPart    822C5950
#define T_SAVE_CLIENT_PART_DONE 0x10500u
// The file the loader (sub_82212C88) takes: a header of 1112 bytes (its first
// word the version, 294) then the two buffers, each read whole, in the
// lengths the header gives at +1104 and +1108 (at most 0x140000 and
// 0x100000 bytes; a length of 0 is a read of 0 bytes, which fails). Its
// package is `savegame.svg`, and so is the file in it.
#define T_SAVE_FILE_NAME       "savegame.svg"
#define T_SAVE_FILE_VERSION    294u
#define T_SAVE_FILE_HEADER     1112u
#define T_SAVE_FILE_LENGTH_A   1104u
#define T_SAVE_FILE_LENGTH_B   1108u
#define T_SAVE_FILE_MAX_A      0x140000u
#define T_SAVE_FILE_MAX_B      0x100000u

// the kernel's data imports: the image's own import records, found by their
// (library, ordinal) words 0x000100AD, 0x00010059 and 0x00010193, each present once
#define T_DATA_TimeStampBundlePtr 0x820007D8u   // the KeTimeStampBundle import record
#define T_DATA_DebugMonitorPtr    0x82000948u   // the KeDebugMonitorData import record
#define T_DATA_ModuleHandlePtr    0x820007B4u   // the XexExecutableModuleHandle import record

// Not derived for this title: the code that reads each of these checks for zero.
#define T_DATA_DeviceTable        0u
#define T_DATA_ClientStates       0u
#define T_CLIENT_STRIDE           0u
#define T_CLIENT_VALID            0u
#define T_CLIENT_ORIGIN           0u
#define T_CLIENT_ANGLES           0u

// ---- the view turned by an angle (mouse_look.cpp) ----
// As Call of Duty 4's block has it, in the next branch of the same engine:
// AimAssist_UpdateGamePadInput (sub_820D24D0, called by CL_GamepadMove,
// sub_822C8CF0) has the same input (the pitch at +4, the yaw at +16 and the
// local client at +40) and output (the pitch at +0, the yaw at +4). Found by
// its shape, as no run of Call of Duty 4's instructions matches it: the two
// floats copied from the input to the output, the local client times 3644
// (Call of Duty 4: 3636) into the aim assist states at 824BDA10, and five
// functions called after it with (input, output). The first of them
// (sub_820D17A8) is the turn rates: it blends the hip's and the sight's by
// how far the sight is up (+104), multiplies the result by the zoom factor
// at +96 and by the Sensitivity option, which it reads out of the settings
// of the controller the local client is on (the two functions below).
#define T_AimAssist_UpdateInput 820D24D0   // (input, output)
#define T_AIM_INPUT_LOCAL_CLIENT  40u
#define T_DATA_AimAssistState     0x824BDA10u
#define T_AIMASSIST_FOV_SCALE     96u
#define T_CL_ControllerOf       822CB610   // (local client) -> its controller, -1 for none
#define T_Gamepad_Settings      82294C68   // (controller) -> its settings, the Sensitivity option at +4

// Unlocks (iw3_unlock_all.cpp, MW2_UNLOCK_ALL): the menus' operators as the
// multiplayer's block has them, found the same way; the co-op lobbies read
// the stats. T_Dvar_GetIntByName is what the menus' own code asks
// "mis_01" and "mis_01_unlock" through (nine places: an entry is locked while
// the first is under the second), and T_DATA_MissionUnlockName is the second
// name's one copy in the image, which those nine pass.
#define T_UI_RunOperator          8224D848   // 8916 bytes
#define T_UI_StatRead             822A41F0   // (controller, index) -> value
#define T_UI_StatWrite            822A4350   // (controller, index, value)
#define T_Stats_Init              822A52D8   // (controller)
#define T_CG_ServerCommand        82124AE0
#define T_UI_OpDvarInt            8224BA30   // (operand, result)
#define T_UI_OpDvarBool           8224B948
#define T_Dvar_GetIntByName       82275618   // (name) -> value
#define T_DATA_MissionUnlockName  0x82032CD8u

#elif defined(BO1_TITLE) && defined(BO1_TITLE_MP)

#define MW2_TITLE_NAME  "BO1 multiplayer"
#define T_ENTRY_POINT   0x82536390u          // the XEX header's ENTRY_POINT
// Signed in to Live it logs on to the publisher's lobby before its
// Xbox LIVE menu, and fetches one archive there, named by mode and language,
// with the playlists in it (its menu says the server is not available
// without either): online/demonware.cpp answers both, and makes the archive
// of the two files below, which the title looks for in it.
#define T_DW_LOBBY 1
#define T_DW_WAD 1
#define T_DW_WAD_PLAYLISTS "playlists_mp.info"
#define T_DW_WAD_CONTRACTS "contracts.info"
// Its Find Match search passes eight numbers (0x800B, 0x800A, the playlist
// as 6, 0xC, 0x10000014 and three more properties) where the title has set
// two of them by the time it lists a lobby, 0xC and 0x10000014: Live's
// query compared what its servers were told to, and here a listing without
// a number that is asked for is refused, so two copies in one playlist
// never found each other. Only those two are compared, and a listing
// carries both (kernel/xam.cpp); the playlist is not among them, so a
// search finds a lobby of any playlist and plays what its host chose.
#define T_SEARCH_COMPARES 0x0000000Cu, 0x10000014u
// Before it joins a lobby it found it probes the host and reads what the
// host offers its probes (XNetQosListen; 824ED548 parses it, and without it
// takes the lobby for unreachable and hosts one of its own): the probe goes
// to the host itself (kernel/net.cpp).
#define T_QOS_DATA 1

// the engine
// The function with the most callers (394) that leaves by longjmp; (code,
// format, ...): r5 to r10 are the variadic arguments it stores first.
#define T_Com_Error            8234B680
// (localClientNum, text): Modern Warfare 3's and Advanced Warfare's, matched
// once with their size (tools/port_hooks.py, 276 bytes).
#define T_Cbuf_AddText         823481C0

// The job system (jq_wait.cpp), as the campaign's below: its T_JQ_Run
// (sub_82545308) and T_JQ_PopBatch (sub_825450A8) here, the same 195 and 152
// instructions but for the addresses of their globals and the targets of
// their branches, and the worker's loop that calls the first with `once` 0
// (the campaign's sub_82545888 is sub_8259ED58). Without them a match's two
// workers went round their batches at 92% of a core each on a K56.
#define T_JQ_Run               8259E7D8
#define T_JQ_PopBatch          8259E578
#define T_JQ_BATCH_MODULE      0x0Cu
#define T_JQ_BATCH_COUNTER     0x14u
#define T_JQ_BATCH_VALUE       0x18u

// The sound engine's pool of voice states (sub_824A9A38 takes one, a 180-byte
// entry of 222, or says "ran out of voice states" through T_Com_Error): the
// guest address of the count in use.
#define T_VOICE_STATES_IN_USE  0x827A6230u
#define T_VOICE_STATES         222

// the D3D9 library (XDK 11626, the link-time-optimised build). The one caller
// of VdSwap.
#define T_D3D_Present          82145CC8
// MW2's sub_820B9800, matched once with its size (180 bytes).
#define T_D3D_ArenaWait        82135BA8
// The two routines every shader the title loads goes through
// (shader_preload.cpp), which Modern Warfare 3's campaign has the same:
// sub_82132B28 is its sub_820984F0 instruction for instruction (a leaf of
// fourteen: the 40-byte resource header cleared, the program stored at +24),
// and sub_82141E68 its sub_820A4468 (393 instructions, the same but for what
// the linker fills). Handed over for the pipelines the app has a list of
// (T_SHADERS_KNOWN, gpu/vulkan/known_pipelines.h), not compiled one and all:
// where no list is in use nothing is done with them, as before this title
// had the hooks.
#define T_D3D_InitPixelShader  82132B28
#define T_D3D_PatchVertexFetches 82141E68
#define T_SHADERS_KNOWN        1
// The device structure, from the flip packet writer (sub_82145790), which
// reads 10900, the present interval, 12028, 10900 and 10941.
#define T_DEV_PresentInterval  13808u
#define T_DEV_ProgressBlock    10896u
// The streamed images' moves, done by the GPU with a memory export
// (image_move.cpp): the one function with the export's 0x4B021A01
// (`lis r9,19202; ori r20,r9,6657`), which draws every move of a queue
// (sub_82615CD0 calls it); the queue is its r27.
#define T_Image_FlushMoveQueue 826342C0
#define T_DATA_ImageMoveQueue  0x8453CFA8u

// the kernel's data imports: the image's own import records, found by their
// (library, ordinal) words 0x000100AD, 0x00010059 and 0x00010193, each present once
#define T_DATA_TimeStampBundlePtr 0x820007D4u   // the KeTimeStampBundle import record
#define T_DATA_DebugMonitorPtr    0x820009A0u   // the KeDebugMonitorData import record
#define T_DATA_ModuleHandlePtr    0x820007B8u   // the XexExecutableModuleHandle import record

// Unlocks (bo1_unlock_all.cpp, MW2_UNLOCK_ALL). The title has four dvars
// that make everything usable, each a bool with the cheat flag (0x80), off:
// sub_82196008 registers allItemsUnlocked ("Allows all items to be purchased
// in the Black Market" is the next one's text) and allItemsPurchased, and
// sub_82175F18 allEmblemsUnlocked and allEmblemsPurchased ("Allows all
// emblem icons and layers to be purchased"); the pointers they return are
// kept at the addresses below. The item checks read them beside systemlink
// (82966750), the dvar at 829829EC and ui_items_no_cost (83634A44), any of
// which answers the same: sub_8218F608 "is everything unlocked",
// sub_8218EE00 "is everything bought", sub_8218E4D0 (rank, prestige, item)
// and sub_8218E590 (controller, item). A dvar's type is at +0x10 (0 a bool)
// and its value, latched value and reset value at +0x18, +0x28 and +0x38
// (sub_823E1D20 reads the first).
#define T_Unlock_RegisterItemDvars       82196008
#define T_Unlock_RegisterEmblemDvars     82175F18
#define T_DATA_AllItemsUnlockedDvar      0x82819060u
#define T_DATA_AllItemsPurchasedDvar     0x82819054u
#define T_DATA_AllEmblemsUnlockedDvar    0x827E0DC4u
#define T_DATA_AllEmblemsPurchasedDvar   0x827E2E48u
#define T_DVAR_TYPE                      0x10u
#define T_DVAR_TYPE_BOOL                 0u
#define T_DVAR_VALUE                     0x18u
#define T_DVAR_LATCHED                   0x28u
#define T_DVAR_RESET                     0x38u

// ---- field of view (field_of_view.cpp) ----
// As the campaign's below, found the same way: cg_fov's pointer is at
// 82911970, cg_fovScale's at 829116B0 (sub_821D9E70 stores both); cg is
// [8290E4B8] + client * 0x6AE00, the aim assist's states are at 827CF260.
#define T_CG_ViewFov           821AD760
#define T_CG_SetViewFov        821ADB00
#define T_DATA_CgArray            0x8290E4B8u
#define T_CG_STRIDE               0x6AE00u
#define T_CG_ZOOM_SENSITIVITY     0x5CF2Cu
#define T_AimAssist_FovScale   82166400
#define T_DATA_AimStates          0x827CF260u
#define T_AIM_STATE_STRIDE        3760u
#define T_AIM_STATE_ACTIVE        76u
#define T_AIM_TURN_RATE_SCALE     172u

// The view turned by an angle (mouse_look.cpp), as the campaign's block below
// has it. AimAssist_UpdateGamePadInput is sub_82167BD8, called by
// CL_GamepadMove (sub_8224A648), the one path to the view's angles here; the
// aim assist's states and the turn rate scale are the field of view's above.
// The Sensitivity option is a dvar in this engine, not the +4 of the
// controller's settings, so T_Gamepad_Settings is not defined and the Windows
// mouse is an angle only under MW2_TOUCH_LOOK=1.
#define T_AimAssist_UpdateInput 82167BD8   // (input, output)
#define T_DATA_AimAssistState     T_DATA_AimStates
#define T_AIMASSIST_FOV_SCALE     T_AIM_TURN_RATE_SCALE
// The effects' budget (effect_limit.cpp), World at War's a title later: the
// back end is sub_825F51E8 (its query one of two, a frame apart), the
// average's function sub_8225E0F8, and D3D's own function sub_8213D5A0.
#define T_D3D_GetCounter          8213E4D8
#define T_R_SetEffectLimit        822B6EF0
#define T_DATA_EffectLimitShare   0x82E43C50u
#define T_DATA_EffectLimitPixels  0x84264A6Cu

// Not derived for this title: the code that reads each of these checks for zero.
#define T_DATA_DeviceTable        0u
#define T_DATA_ClientStates       0u
#define T_CLIENT_STRIDE           0u
#define T_CLIENT_VALID            0u
#define T_CLIENT_ORIGIN           0u
#define T_CLIENT_ANGLES           0u

#elif defined(BO1_TITLE)

#define MW2_TITLE_NAME  "BO1 campaign"
#define T_ENTRY_POINT   0x824DBDB8u          // the XEX header's ENTRY_POINT
// Zombies is this executable's, with an Xbox LIVE menu of its own, and it
// has a network link when an online service started (kernel/net.cpp). It
// goes online as the multiplayer does (above): the lobby logon, then one
// archive of its own, of which it reads the playlists below and a message
// of the day, and has no contracts.
#define T_COOP_ONLINE 1
#define T_DW_LOBBY 1
#define T_DW_WAD 1
#define T_DW_WAD_PLAYLISTS "playlists_sp.info"
// Its Find Match search passes seven numbers of which it has set one by the
// time it lists a lobby, 0x10000014 (1138 here, 1038 in the multiplayer, so
// neither finds the other's lobbies), and it probes a host as the
// multiplayer does (above).
#define T_SEARCH_COMPARES 0x10000014u
#define T_QOS_DATA 1

// the engine
// The function with the most callers (373) that leaves by longjmp; (code,
// format, ...): r5 to r10 are the variadic arguments it stores first.
#define T_Com_Error            82332180
// (localClientNum, text): Modern Warfare 3's and Advanced Warfare's, matched
// once with their size (tools/port_hooks.py, 276 bytes).
#define T_Cbuf_AddText         8232EA30
// The script compiler's link of a function's calls to its definition,
// LinkThread (inst, its calls' list, the definition, far calls allowed): the
// one user of "unknown function" with CompileError2 (sub_8243E950), which
// the title's own Com_Error then raises without the function's name (its
// console prints are compiled out). Its two callers, LinkFile (sub_82435E10)
// and the compile of one script's includes (sub_8243B858), hold in r29 the
// variable named after the function: entry (inst 1 ? 0x4002 : 0x6000) + r29
// of the 16-byte entries at [83A13780 + inst * 128], its name in bits 8 to
// 23 of the word at +8. A name is a canonical string, its text 4 bytes into
// the 16-byte entry it numbers at [837B2E00 + inst * 4] (SL_ConvertToString,
// sub_82441810).
#define T_Scr_LinkThread       82435CC8
#define T_DATA_ScrVariables    0x83A13780u
#define T_DATA_ScrStrings      0x837B2E00u

// The job system (jq_wait.cpp). T_JQ_Run (worker, a wait's group, once,
// a counter to end at) pops batches with T_JQ_PopBatch (worker, group, the
// batch out, a flag) and runs each by its module's function (the batch's
// +0x0C the module: its name, a word, the function); a worker thread
// (sub_82545888) calls it with `once` 0 and goes round for ever, waiting on
// an event for a millisecond at a time only while no batch is queued at all
// (sub_825444B8). A batch whose function answers other than 0 is put back
// in its queue, and so is one that waits for a counter to reach a value
// (the batch's +0x14 the counter, +0x18 the value), which the loop looks at
// at most once in 50,000 ticks of the time base, a millisecond: either is
// popped again at once, with no system call between. A queue is first in,
// first out (sub_82546628 takes a batch's 0x7C bytes from its head,
// sub_82546470 puts them at its tail), eight of them a worker, looked
// through in their order: a batch put back is behind every batch queued
// before it, and one queued while a worker goes round is behind the ones
// the worker goes round.
#define T_JQ_Run               82545308
#define T_JQ_PopBatch          825450A8
#define T_JQ_BATCH_MODULE      0x0Cu
#define T_JQ_BATCH_COUNTER     0x14u
#define T_JQ_BATCH_VALUE       0x18u

// The sound engine's pool of voice states (sub_82464810 here): the guest
// address of the count in use.
#define T_VOICE_STATES_IN_USE  0x82733930u
#define T_VOICE_STATES         222

// the D3D9 library (XDK 11626), not the link-time-optimised build in this
// executable. The one caller of VdSwap.
#define T_D3D_Present          824B4F60
// (device, position, sequence): Black Ops III's, matched once with its size
// (152 bytes); the first load is [device+10896].
#define T_D3D_ArenaWait        824A5938
// The two routines every shader the title loads goes through
// (shader_preload.cpp), as the multiplayer's above: Modern Warfare 3's
// campaign's sub_820984F0 (a leaf of fourteen instructions, the same) and
// sub_820A4468 (393, the same but for what the linker fills). The title's
// loader jumps to the first from its own sub_82594EA8 (a record's object and
// program) and D3D's CreatePixelShader calls it; the second is called by
// Bind (sub_824B3C20, which the title's sub_825950A0 calls for each of a
// pass's seventeen vertex shaders as it loads the pass) and by D3D's two
// binds at a draw.
#define T_D3D_InitPixelShader  824A2BC0
#define T_D3D_PatchVertexFetches 824B25D8
#define T_SHADERS_KNOWN        1
// The device structure, from the flip packet writer (sub_824B4B30), which
// reads 10900, the present interval, 12028, 10900 and 10941.
#define T_DEV_PresentInterval  13808u
#define T_DEV_ProgressBlock    10896u
// The streamed images' moves, done by the GPU with a memory export
// (image_move.cpp): the one function with the export's 0x4B021A01
// (`lis r9,19202; ori r20,r9,6657`), which draws every move of a queue
// (sub_825B1518 calls it); the queue is its r27.
#define T_Image_FlushMoveQueue 825D0700
#define T_DATA_ImageMoveQueue  0x83FCEF08u

// the kernel's data imports: the image's own import records, found by their
// (library, ordinal) words 0x000100AD, 0x00010059 and 0x00010193, each present once
#define T_DATA_TimeStampBundlePtr 0x820007C4u   // the KeTimeStampBundle import record
#define T_DATA_DebugMonitorPtr    0x8200099Cu   // the KeDebugMonitorData import record
#define T_DATA_ModuleHandlePtr    0x820007A8u   // the XexExecutableModuleHandle import record

// The first run's safe-area screen (first_run_safe_area.cpp): Script_Open
// (sub_8236F1F8, in the table at 82050928) opens by name with sub_8236DF18,
// which finds the menu (sub_82360D50: the context's menus at +564, as many
// as +1588 says, a menu's name its first word) and opens it. The screen's
// arrows step safeAreaTweakable_* by 0.005 within 0.85 to 1 (the dvars'
// domain), and its A opens the graphic content screen (or, for loc_language
// 13, the Russian warning).
#define T_Menus_Open            8236DDA0   // (local client, context, menu)
#define T_MENUS_OPEN_CONTEXT    r4
#define T_MENUS_OPEN_MENU       r5
#define T_UI_MENUS              564u
#define T_UI_MENU_COUNT         1588u
#define T_MENU_NAME             0u
#define T_SAFE_AREA_MENU        "first_time_safe_area_adjust"
#define T_SAFE_AREA_NEXT        "first_time_mature_content_disable_warning"
// That language is the dvar loc_language, which sub_82358EE8 registers
// (Dvar_RegisterInt, sub_823A26B8) and keeps at 83281E7C; an int dvar's
// value is at +0x18 (+0x10 its type, 5). In Russian the screen is left.
#define T_DATA_SafeAreaLanguageDvar 0x83281E7Cu
#define T_DVAR_INT_VALUE        0x18u
#define T_SAFE_AREA_LANGUAGE_KEPT 13u
#define T_SAFE_AREA_WHOLE_SCREEN "set safeAreaTweakable_horizontal 1;set safeAreaTweakable_vertical 1;setupviewport"

// Unlocks (bo1_unlock_all.cpp, MW2_UNLOCK_ALL). The menus list a mission
// while mis_01 reaches it (an int, 0 to 50, which sub_8234C538 registers),
// "Five" while zombiefive_discovered is set and Dead Ops Arcade while
// zombietron_discovered is (bools that sub_82332E20 registers); the menu
// terminal's `3ARC UNLOCK` (sub_82180FA8) sets them to 30, 1 and 1 and has
// the profile written. Seen with the three set from the console: fifteen
// missions and the two maps listed.
//   T_Dvar_FindByHash (hash): the dvar of a name's hash (sub_82375AC8:
//     5381, times 33 plus each lower-case character), which every by-name
//     accessor calls; a dvar's hash is at +8, its type at +0x10 (0 a bool,
//     5 an int) and its value at +0x18.
//   T_Dvar_SetVariant (dvar, value in r4 and r5, source): what every typed
//     and by-name setter ends in (sixteen callers).
//   T_GamerProfile_UpdateDvarsFromProfile and _UpdateProfileFromDvars: the
//     users of the strings of those names; the second reads the dvars by
//     name (sub_823C06A0) and is what `updategamerprofile` runs.
//   T_Scr_GetDvar, _GetDvarInt, _GetDvarFloat: the server script's
//     builtins of those names (the table at 82639D98).
#define T_Dvar_FindByHash                     823937F8
#define T_Dvar_SetVariant                     82393448
#define T_GamerProfile_UpdateDvarsFromProfile 823C12F8
#define T_GamerProfile_UpdateProfileFromDvars 823C1808
#define T_Scr_GetDvar                         822A05D0
#define T_Scr_GetDvarInt                      822A0788
#define T_Scr_GetDvarFloat                    822A07E0
#define T_DVAR_TYPE                           0x10u
#define T_DVAR_TYPE_BOOL                      0u
#define T_DVAR_TYPE_INT                       5u
#define T_DVAR_VALUE                          0x18u

// ---- field of view (field_of_view.cpp) ----
// Found from the settings' pointers, which sub_82410938 stores: cg_fov's at
// 836E1748, cg_fovScale's at 836E154C, cg_fovMin's at 836523C4. cg_fov is
// the scripts' (the campaign's cinematics walk it) and the disc's build has
// no menu entry that writes cg_fov_default.
//   T_CG_ViewFov     (local client): cg_fov, or the weapon's while aiming,
//                    a turret's or a vehicle's; times cg_fovScale, never
//                    under cg_fovMin. The one reader of cg_fovScale.
//   T_CG_SetViewFov  (local client, angle): the one caller of T_CG_ViewFov,
//                    which it asks when the angle is not above 0. It keeps
//                    the view's two tangents and, at cg + 0xA9584,
//                    tan(angle / 2) / tan(cg_fov / 2), the input's
//                    sensitivity scale; cg is [836E01E8] + client * 0xCE520.
//   T_AimAssist_FovScale (local client, origin, angles, tan(half the
//                    width), tan(half the height)): the aim assist's update
//                    of a client's targets, which begins by keeping
//                    tan(half the height) * 2.0929 (one over tan(32.5
//                    degrees) * 0.75) at state + 172, the pad's turn rate
//                    scale, when the state's byte at + 76 says it is in use.
//                    The states are at 8275C260, 3760 bytes a client.
// The level of detail takes tan(half the height) * 2.1187 from the view as
// drawn (sub_8258B030), so a wider view changes meshes nearer, as a sight's
// zoom changes them farther: there is no cull zoom to hook.
#define T_CG_ViewFov           82170B38
#define T_CG_SetViewFov        82170F78
#define T_DATA_CgArray            0x836E01E8u
#define T_CG_STRIDE               0xCE520u
#define T_CG_ZOOM_SENSITIVITY     0xA9584u
#define T_AimAssist_FovScale   82137608
#define T_DATA_AimStates          0x8275C260u
#define T_AIM_STATE_STRIDE        3760u
#define T_AIM_STATE_ACTIVE        76u
#define T_AIM_TURN_RATE_SCALE     172u

// ---- the view turned by an angle (mouse_look.cpp) ----
// AimAssist_UpdateGamePadInput is sub_82139268, called by CL_GamepadMove
// (sub_823EBC58): the input has the angles at +4 and +16, the stick's two
// axes at +8 (pitch) and +20 (yaw), each with its limit after it (+12, +24),
// and the local client at +44 (mouse_look.cpp's default); the output is the
// pitch at +0 and the yaw at +4. When a dvar is set and the word at +40 of the
// client is not 2, CL_GamepadMove calls sub_82138A00 instead, with the same
// input and output, which turns the view by the stick alone (sub_82138770).
// Dead Ops Arcade's script reads the right stick (getnormalizedcameramovement,
// sub_8226FF20) as the usercmd's two signed bytes, so a finger's turn is on
// the stick as well (T_AimAssist_TurnByStick): the first call of the aim
// assist, sub_82137E68, is the turn rates, which turn the output by the stick.
#define T_AimAssist_UpdateInput 82139268   // (input, output)
#define T_AimAssist_UpdateInputAlt 82138A00   // (input, output)
#define T_DATA_AimAssistState     T_DATA_AimStates
#define T_AIMASSIST_FOV_SCALE     T_AIM_TURN_RATE_SCALE
#define T_AimAssist_TurnByStick 82137E68   // (input, output)
#define T_AIM_INPUT_PITCH_AXIS    8u
#define T_AIM_INPUT_YAW_AXIS      20u

// The effects' budget (effect_limit.cpp), as in the multiplayer: the back
// end is sub_82593498, the average's function sub_821F33B0, D3D's own
// sub_824ABEE8.
#define T_D3D_GetCounter          824AC808
#define T_R_SetEffectLimit        8222E020
#define T_DATA_EffectLimitShare   0x82BF2710u
#define T_DATA_EffectLimitPixels  0x83CF6CF0u

// Not derived for this title: the code that reads each of these checks for zero.
#define T_DATA_DeviceTable        0u
#define T_DATA_ClientStates       0u
#define T_CLIENT_STRIDE           0u
#define T_CLIENT_VALID            0u
#define T_CLIENT_ORIGIN           0u
#define T_CLIENT_ANGLES           0u

#elif defined(COD4_TITLE) && defined(COD4_TITLE_MP)

#define MW2_TITLE_NAME  "CoD4 multiplayer"
#define T_ENTRY_POINT   0x82103AC8u          // the XEX header's ENTRY_POINT
// Its Xbox LIVE lobbies need a Find Match search asked again and the skill
// read answered (kernel/xam.cpp).
#define T_IW3_LIVE 1

// The campaign's entries below, each found in this executable by the
// campaign function's own instructions: the same sequence of opcodes, matched
// once. Com_Error is again the one function that leaves by longjmp past a
// 4096-byte buffer (303 callers), and the flip packet writer (sub_820B03A0)
// reads the device at the campaign's offsets.
#define T_Com_Error            82234308
#define T_Cbuf_AddText         82237C50
// The campaign's with one more test before the print (172 bytes for 144).
#define T_Com_Printf           82234CB8
#define T_R_VideoSizes         8216CCD0
#define T_D3D_Present          820B08D0   // the one caller of VdSwap
#define T_D3D_ArenaWait        820A99C0
// The routines every shader the title loads goes through (shader_preload.cpp).
// An earlier D3D than the later titles': sub_820B1BD8 is their
// T_D3D_PatchVertexFetches by its four large immediates (22413312, 3145728,
// -1077542912, -1077936128: the only function of the executable with them),
// 388 instructions for 393, with the same arguments (the shader in r3, where
// its microcode is in r4) and the same header at +872 of the shader. A pixel
// shader's object is made where the title's loader reads one out of a zone:
// sub_822A8130 has D3D's lines in it (the leaf sub_8216DB58 with the same
// lines is called from nowhere in this executable), on the record its
// loader keeps at 82475134 -- the object at +4, its program at +8, and none
// made where the half word at +14, the program's size, is nought.
#define T_D3D_PatchVertexFetches 820B1BD8
#define T_DB_LoadPixelShader   822A8130
#define T_DB_PixelShaderRecord 0x82475134u
#define T_SHADERS_KNOWN        1

#define T_DEV_PresentInterval  13580u
#define T_DEV_ProgressBlock    10896u

// the kernel's data imports, found as the campaign's below
#define T_DATA_TimeStampBundlePtr 0x82000764u
#define T_DATA_DebugMonitorPtr    0x82000820u
#define T_DATA_ModuleHandlePtr    0x82000798u

// Not derived for this executable yet: the code that reads each checks for zero.
#define T_DATA_DeviceTable        0u
#define T_DATA_ClientStates       0u
#define T_CLIENT_STRIDE           0u
#define T_CLIENT_VALID            0u
#define T_CLIENT_ORIGIN           0u
#define T_CLIENT_ANGLES           0u

// Bots (bots.cpp, MW2_BOTS), as the two later games' blocks have them. The
// whole of IW's test clients is here: SV_AddTestClient is sub_82205A08, the
// one user of the format `connect "\cg_predictItems\1...\name\bot%d\xuid\%s
// \xnaddr\%s\natType\2\protocol\%d"` (8206F058), and the script's
// addtestclient (sub_82263110, from the function table at 823A3264) calls it.
// It tokenises that line into the server's argv, calls SV_DirectConnect with
// {type 0, IP 0, the port from a counter at 852EA810}, finds the client by
// that address, sets its test-client flag, and calls SV_SendClientGameState
// and SV_ClientEnterWorld with an empty usercmd. The flag (client+0xA0BF8) is
// what the server spares a test client by: the timeout check (sub_821FDE38)
// skips it and SV_SendClientGameState gives it the stats it would be dropped
// for not sending (EXE_NEEDSTATS). SV_BotUserMove (sub_821FE3F8, the one
// caller of SV_ClientThink besides SV_UserMove) is the stock think for one
// client, and SV_BotUserMoves the loop over those of address type 0, called
// first thing every server frame (sub_821FE7D0).
#define T_SV_BotUserMoves       821FE6D8
#define T_SV_BotFrameBegin      82201B90   // what SV_BotUserMoves calls first
// (the address by value in r3:r4), `connect "<userinfo>"` in the server's
// argv. The userinfo's protocol must be 84 (cmpwi at 8220474C, and the
// literal SV_AddTestClient formats); no checksum and no stats version here.
#define T_SV_DirectConnect      822046C0
#define T_SV_PROTOCOL             84u
#define T_SV_SendClientGameState 822052B0  // (client): state 3
#define T_SV_ClientThink        82206078   // (client, usercmd*)
#define T_SV_ClientEnterWorld   822042E0   // (client, usercmd*): state 4 and ClientBegin
#define T_SV_DropClient         822044A0   // (client, reason, tell); "EXE_DISCONNECTED" at 822045A4
// (client, text, clientOK): the one caller of ClientCommand (sub_8227C2A0,
// which compares argv[0] with "mr", "give", "take", ...).
#define T_SV_ExecuteClientCommand 82205CB8
// This engine has no SV_Cmd_TokenizeString of its own: SV_AddTestClient and
// SV_ExecuteClientCommand call Cmd_TokenizeStringKernel(text, 512 less the
// argv pool in use, the server's arguments, their pool) and take the line
// off again by hand: nesting (args+0) down by one, and the pool's two totals
// (+0x2820, +0x2824) less what that nesting used (args+0x44 and pool+0x2800,
// a word for each nesting).
#define T_Cmd_TokenizeStringKernel 822380C8
#define T_DATA_SvCmdArgs          0x82A7B710u
#define T_DATA_SvCmdPool          0x82A28EE0u
// Cmd_MenuResponse_f (sub_8227AE30, ClientCommand's "mr") reads a menu's name
// with it: configstring 1983 + the index, 32 of them. It compares the server
// id with the dvar sv_serverid, registered at 822015F4 into 849AF4FC.
#define T_SV_GetConfigstring    821FF938   // (index, buffer, size)
#define T_CS_MENUS                0x7BFu
#define T_DATA_ServerIdDvar       0x849AF4FCu
// What the script's sightTracePassed (sub_82259F88, the function table at
// 823A2D30) calls: (int* hit, start, mins, maxs, end, pass0, pass1, mask). It
// traces the world with zero bounds whatever r5 and r6 hold, then the
// entities but for the two to pass; 0x3FF is no entity, and the mask is the
// script's when characters do not block (00801803, as in the later games).
#define T_SV_SightTrace         8234CB98
#define T_SV_SIGHT_TRACE_END_AFTER_BOUNDS 1
#define T_DATA_ZeroBounds         0x82031810u   // what the script passes for both bounds
#define T_ENTITYNUM_NONE          0x3FFu
// svs (82EE1D80, SV_AddTestClient's lis/addi): +0xA1004 time (the timeout
// check subtracts the dvars' seconds from it), +0xA100C the clients. The
// count is the dvar sv_maxclients (the pointer at 82EE1D78), which every loop
// over the clients reads.
#define T_DATA_Svs                0x82EE1D80u
#define T_SVS_TIME                0xA1004u
#define T_SVS_CLIENTS             0xA100Cu
#define T_DATA_MaxClientsDvar     0x82EE1D78u
// A server client (0xA2C08 bytes): +0 state (0 free, 1 zombie, 2 connected,
// 3 primed, 4 active: the names are in the server's own prints, "Going from
// CS_FREE to CS_CONNECTED"), +8 the delta message, +0x10 the netchan (its
// outgoing sequence first), +0x20 the address (type, IP, port at +8),
// +0x21280 the gentity, +0xA0BF8 the test-client flag.
#define T_SVCLIENT_SIZE           0xA2C08u
#define T_SVCLIENT_ACTIVE         4u
// The most clients a server has: a System Link game this copy hosts has 24
// slots (the session is created with 23 public and one private), and the
// script's team setter (sub_8235E170) refuses a client number above 24.
#define T_SV_MAX_CLIENTS          24
#define T_SVCLIENT_DELTA_MESSAGE  0x8u
#define T_SVCLIENT_NETCHAN        0x10u
#define T_SVCLIENT_ADDRESS        0x20u
#define T_SVCLIENT_GENTITY        0x21280u
#define T_SVCLIENT_TEST_CLIENT    0xA0BF8u
// The first slot SV_DirectConnect offers a player who is not in the party and
// not invited (82204D4C; a dvar pointer, the integer at +12).
#define T_DATA_FirstPublicSlotDvar 0x82EE1D74u
#define T_DVAR_CURRENT            12u
// What a bot meets in an online game (the dvar onlinegame is 1: an Xbox LIVE
// party's match, private or not; a System Link game has it 0). The end of
// Callback_PlayerConnect, in the script maps/mp/gametypes/_globallogic.gsc,
// leaves a client with pers["isBot"] set alone (the script that adds the
// title's own test clients sets it, right after addtestclient returns) and
// kicks any other whose getstat of 205, 215, 225, 235 or 245 is 0: the first
// perk of each of the five classes a new profile is given (mp/stats_init.cfg),
// so a profile with none is blank or tampered with (the file calls the check
// a stand-in for a checksum the code does not have). A test client's
// stats are 8 KB of zeros: SV_SendClientGameState (822052B0) clears them at
// client+0xA0C04 and marks them received, for a client with the flag above.
// The kick is the script's `kick` (the function table's entry at 823A3384),
// which queues "tempBanClient %i\n" (82067A94) for the client number in its
// first parameter, and does nothing when it has none. Scr_GetInt reads that
// parameter, as the script's getstat (82257DD8) does its own.
#define T_GScr_Kick               82255130
#define T_Scr_GetInt              8220D970   // (index) -> the integer
#define T_DATA_ScrParamCount      0x82E399C4u   // the word the script's kick tests first (the script machine's, 82E399A8 + 28)
// A gentity (0x274 bytes, the array at 8287C660): +0x15C the gclient, +0x1A0
// health (the script's entity field table, 82046D88). A gclient (0x31B0
// bytes): the player state first, then what the script's client fields read
// (the table at 82047920 and its getters): +0x2F64 the session state (0
// playing), +0x2F74 the killcam's archive time, +0x2F78 score, +0x2F7C
// deaths, +0x2F80 kills, +0x3020 the team (0 free, 1 axis, 2 allies, 3
// spectator), +0x3058 the name. The player state's offsets are the ones the
// code reads: +0xE8 the weapon SV_BotUserMove copies into its usercmd, +0xB0
// the flags the session state's setter toggles; origin, delta angles, view
// angles and view height lie around them as in the engine's later versions,
// and a traced bot's position, heading and aim confirmed them.
#define T_GENTITY_CLIENT          0x15Cu
#define T_GENTITY_HEALTH          0x1A0u
#define T_GCLIENT_SESSION_STATE   0x2F64u
#define T_GCLIENT_ARCHIVE_TIME    0x2F74u
#define T_GCLIENT_TEAM            0x3020u
#define T_GCLIENT_NAME            0x3058u
#define T_PS_ORIGIN               0x1Cu
#define T_PS_DELTA_ANGLES         0x64u
#define T_PS_VIEW_ANGLES          0x108u
#define T_PS_VIEW_HEIGHT          0x118u
#define T_PS_WEAPON               0xE8u
// What the script's giveMaxAmmo (sub_82282548, from the player method table
// at 8204757C) does, in its order: the most rounds a player carries for a
// weapon; the rounds he has outside the clip, which it reads itself (the
// player state's ammunition, a word for each ammunition type from +0x15C,
// the type being the word at +0x328 of the weapon's definition, whose
// pointers are the table at 823B9CD8); the weapon's model, a byte for each
// weapon from +0x81C; and Add_Ammo.
#define T_BG_AmmoMax            82325428   // (player state, weapon, 0)
#define T_G_AddAmmo             822726E0   // (gentity, weapon, model, rounds, fill the clip)
#define T_DATA_WeaponDefs         0x823B9CD8u
#define T_WEAPONDEF_AMMO_TYPE     0x328u
#define T_PS_AMMO                 0x15Cu
#define T_PS_WEAPON_MODELS        0x81Cu
// The usercmd SV_BotUserMove fills (0x20 bytes, the eight words
// SV_ClientEnterWorld copies): +0 the server time, +4 the buttons (it presses
// 1 and 0x28), +8 the pitch and +0xC the yaw as 16-bit angles in a word each,
// +0x14 the weapon as a byte (so the top of that word), +0x16 forward and
// +0x17 right as signed bytes.
#define T_USERCMD_SIZE            0x20u
#define T_USERCMD_BUTTONS         0x4u
#define T_USERCMD_ANGLES          0x8u
#define T_USERCMD_WEAPON          0x14u
#define T_USERCMD_WEAPON_SHIFT    24u
#define T_USERCMD_MOVE            0x16u

// The view turned by an angle (mouse_look.cpp), as the campaign's block
// below has it: AimAssist_UpdateGamePadInput is sub_82341778, the first
// client's aim assist state is at 823A7188 and the turn rates are
// sub_82341480.
#define T_AimAssist_UpdateInput 82341778   // (input, output)
#define T_AIM_INPUT_LOCAL_CLIENT  40u
#define T_DATA_AimAssistState     0x823A7188u
#define T_AIMASSIST_FOV_SCALE     96u

// Unlocks (iw3_unlock_all.cpp, MW2_UNLOCK_ALL). A menu's expression is run an
// operator at a time by sub_821F61D8, the one caller of `stat` (sub_821F4968)
// and `statRangeAnyBitsSet` (sub_821F4830); both read a stat through
// sub_821A1CC8(controller, index): a byte under 2000, 32 bits from there to
// 3497. The dvar operators are the users of "dvarint( %s ) = %i" and
// "dvarbool( %s ) = %i": (operand, result), the operand {type, value} with a
// name's address under type 2, the result {0, the number}.
#define T_UI_RunOperator          821F61D8   // 5980 bytes
#define T_UI_StatRead             821A1CC8   // (controller, index) -> value
// Every write of a stat on this machine. Three kinds of caller: the stats'
// first values (T_Stats_Init runs "exec mp/stats_init.cfg" at once), what
// the server sends its client, the rank script's setStat among it
// (T_CG_ServerCommand, the user of "announcement message"), and the menus'
// and the console's commands.
#define T_UI_StatWrite            821A2140   // (controller, index, value)
#define T_Stats_Init              821A24F8   // (controller)
#define T_CG_ServerCommand        822F2C40
#define T_UI_OpDvarInt            821F52A0   // (operand, result)
#define T_UI_OpDvarBool           821F53A8

#elif defined(COD4_TITLE)

#define MW2_TITLE_NAME  "CoD4 campaign"
#define T_ENTRY_POINT   0x820E4600u          // the XEX header's ENTRY_POINT

// the engine
// The one function with a 4096-byte format buffer that leaves by longjmp, with
// 277 callers; (code, format, ...) as MW2's sub_822830E8.
#define T_Com_Error            821DB7F0
// (localClientNum, text): MW2's sub_8227CF18, with the same "p<digit> " client
// prefix parse (the byte compares against 112, 80, 48 and 32); found from the
// start-up function that queues "exec default.cfg" through it.
#define T_Cbuf_AddText         821DE9D8
// (channel, format, ...): the general print, as MW2's sub_82280900. Every
// "Out of memory: filename '%s', line %d" is said through it (channel 16)
// before Sys_Error (sub_82167250) restarts the title, and nowhere else
// (MW2_ENGINE_LOG).
#define T_Com_Printf           821DC0A0
// MW2's sub_8238E5D0 statement for statement: the one caller of XGetVideoMode,
// which stores the hi-def flag at +1, a 1024x600 scene at +8 and a 1280x720
// frame at +16 of the structure in r3 (render_size.cpp, MW2_SCENE).
#define T_R_VideoSizes         82135318

// the D3D9 library: an older build of MW2's (XDK 6132), not inlined either.
// The one caller of VdSwap, with MW2's sub_820C3390's chain of calls and
// imports around it.
#define T_D3D_Present          820A0FF0
// MW2's sub_820B9800: (device, position, sequence), the first load is
// [device+10896] and the wait is between the same two calls
// (sub_8209FD60/sub_8209FCA0 here, sub_820BDC78/sub_820BDBB0 there).
#define T_D3D_ArenaWait        8209A0E0
// Bink 1, linked in (the BINK section), named by what the cinematic's update
// (sub_82137310) does with each: when BinkWait says the frame is due it
// decodes it on its own thread and steps to the next, comparing FrameNum
// (+12) with Frames (+8) (movie_trace.cpp, MW2_TRACE_MOVIES).
#define T_Bink_Open               823359B0   // (name, flags); 4120 bytes
#define T_Bink_DoFrame            823373A0   // 1432 bytes
#define T_Bink_NextFrame          82337938   // 476 bytes
// The device structure, from the flip packet writer (sub_820A0AC0, MW2's
// sub_820C2E60), which reads the same fields in the same order: 10900, the
// present interval, 11844 (MW2: 11860), 10900, 10941.
#define T_DEV_PresentInterval  13580u   // D3DRS_PRESENTINTERVAL (MW2: 13596)
#define T_DEV_ProgressBlock    10896u   // the arena progress block, where MW2 has it
// The routines every shader the title loads goes through (shader_preload.cpp),
// as the multiplayer's block has them: sub_820A22F8 is its sub_820B1BD8
// instruction for instruction (388 of them, but for what the linker fills
// in), and sub_822B9BF0 its sub_822A8130 (46), the zone loader's routine
// that makes a pixel shader's object, on the record its loader keeps at
// 82587464 (the multiplayer's 82475134: the same load in the same place).
#define T_D3D_PatchVertexFetches 820A22F8
#define T_DB_LoadPixelShader   822B9BF0
#define T_DB_PixelShaderRecord 0x82587464u
#define T_SHADERS_KNOWN        1

// the kernel's data imports: the image's own import records, found by their
// (library, ordinal) words 0x000100AD, 0x00010059 and 0x00010193, each present once
#define T_DATA_TimeStampBundlePtr 0x82000518u   // the KeTimeStampBundle import record
#define T_DATA_DebugMonitorPtr    0x820005CCu   // the KeDebugMonitorData import record
#define T_DATA_ModuleHandlePtr    0x82000550u   // the XexExecutableModuleHandle import record

// Not derived for this title: the code that reads each of these checks for zero.
#define T_DATA_DeviceTable        0u
#define T_DATA_ClientStates       0u
#define T_CLIENT_STRIDE           0u
#define T_CLIENT_VALID            0u
#define T_CLIENT_ORIGIN           0u
#define T_CLIENT_ANGLES           0u

// ---- the view turned by an angle (mouse_look.cpp) ----
// As Modern Warfare 3's block has it, in the engine two games earlier.
// AimAssist_UpdateGamePadInput (sub_8230AEB8, called by CL_GamepadMove,
// sub_822CDA50) has an input a word shorter: the pitch at +4, the yaw at +16
// and the local client at +40; the output is the same, the pitch at +0 and
// the yaw at +4. The first client's aim assist state is at 82373408 (3636
// bytes a client). Its turn rates (sub_8230ABD8) blend the hip's and the
// sight's by how far the sight is up (+104) and multiply the result by the
// zoom factor at +96.
#define T_AimAssist_UpdateInput 8230AEB8   // (input, output)
#define T_AIM_INPUT_LOCAL_CLIENT  40u
#define T_DATA_AimAssistState     0x82373408u
#define T_AIMASSIST_FOV_SCALE     96u

// Unlocks (iw3_unlock_all.cpp, MW2_UNLOCK_ALL): the menus' dvar operators,
// the users of "dvarint( %s ) = %i" and "dvarbool( %s ) = %i" as in the
// multiplayer's block. The campaign's menus read no stats.
#define T_UI_OpDvarInt            821AA670   // (operand, result)
#define T_UI_OpDvarBool           821AA778

#elif defined(MW3_TITLE) && defined(MW3_TITLE_MP)

#define MW2_TITLE_NAME  "MW3 multiplayer"
#define T_ENTRY_POINT   0x824DBAE0u          // the XEX header's ENTRY_POINT

// Where the title keeps the handle of the event its job worker on the
// console's hardware thread 1 holds the database thread with
// (processor_share.h): what sub_822A8DB8 waits on after its Sleep(0) when
// the processor it is on is 1; sub_822A8ED0 resets it, from the worker's
// loop (sub_82425890, `if (worker == 2)`), sub_8240BE38 and sub_8240BFE8.
#define T_DATA_Processor1Free  0x830B0ED8u

// the engine
// The campaign's sub_8229D688: the first 136 instructions are equal, and the
// multiplayer's makes one call fewer before it leaves (560 bytes against 564).
#define T_Com_Error            8229BAE0

// D3D9 is the same library build in both executables (D3D9LTCG 2.0.20500.64):
// the flip packet writer (sub_820B15C8 here) reads the device at the campaign's
// offsets (11028, 13872, 12156, 11069), and the arena wait's first load is
// [r3+11024].
#define T_DEV_PresentInterval  13872u   // D3DRS_PRESENTINTERVAL
#define T_DEV_ProgressBlock    11024u   // the arena progress block

// The scene the title draws (render_size.cpp, MW2_SCENE): the campaign's
// sub_823D7320 statement for statement, and MW2's R_VideoSizes with it -- the
// video mode read, 1024x600 and 1280x720 stored at +8 to +20 of the structure
// in r3. The frame's own entries (R_SetVidConfig and the rest of MW2_RENDER)
// have not been located.
#define T_R_VideoSizes         823FA9B8

// the D3D9 library's hooks: each equal to the campaign's function, instruction
// for instruction, but for linker-filled immediates and branch targets
#define T_D3D_Present          820B1B00   // 1972 bytes in both
#define T_D3D_ArenaWait        820AB948   // 180 bytes in both
#define T_D3D_InitPixelShader  820A8578
#define T_D3D_PatchVertexFetches 820B4898 // 1572 bytes in both
// A match's pipelines are built from the app's list as these two hand over
// their programs (T_SHADERS_KNOWN, gpu/vulkan/known_pipelines.h), as Black
// Ops' are, where the list is in use. Where it is not -- any device but the
// class the list was made on, MW2_KNOWN_PIPELINES=0 -- every program goes
// to the workers, as it did before this title had a list
// (T_SHADERS_ELSE_PREPARED, shader_preload.cpp).
#define T_SHADERS_KNOWN        1
#define T_SHADERS_ELSE_PREPARED 1
#define T_Image_FlushMove      823F7A30   // 592 bytes in both; the hook only wraps it
#define T_Cbuf_AddText         82282908   // 276 bytes in both

// Located, not enabled, for the campaign's reason (MW2 structure offsets):
//   T_Memcard_InitializeSystem   82355E60
// Not located: everything the campaign block lists as not located, but for the
// field of view's functions, which are at the end of this block.

// the kernel's data imports, by their (library, ordinal) words as the campaign's
#define T_DATA_TimeStampBundlePtr 0x820007B8u   // the KeTimeStampBundle import record
#define T_DATA_DebugMonitorPtr    0x82000960u   // the KeDebugMonitorData import record
// XexExecutableModuleHandle's import record (ordinal 0x193, present once): the
// three functions that load it are the campaign's three, with this offset.
#define T_DATA_ModuleHandlePtr    0x8200089Cu

// Not derived for this title: the code that reads each of these checks for zero.
#define T_DATA_DeviceTable        0u
#define T_DATA_ClientStates       0u
#define T_CLIENT_STRIDE           0u
#define T_CLIENT_VALID            0u
#define T_CLIENT_ORIGIN           0u
#define T_CLIENT_ANGLES           0u

// ---- network hardening (docs/security.md, "Modern Warfare 3 multiplayer") ----
// Each entry is the IW5 function with MW2's bug in it, read in this executable.

// msg_t as the readers below use it: +0 overflowed, +8 data, +20 cursize,
// +28 readcount, +32 bit, +40 the local client a packet is for (4: none); 44
// bytes. MSG_ReadBit / ReadBits(msg, n) / ReadLong; MSG_Discard marks the
// message overflowed.
#define T_MSG_ReadBit           82120D00
#define T_MSG_ReadBits          82120DC8
#define T_MSG_ReadLong          8229F728
#define T_MSG_Discard           8229EDD8
#define T_MSG_SIZE              44u

// The Huffman decompressor: (from, to, size), one byte a symbol until the input
// bits are used up, no output bound (cmpw bitpos,total; blt). Its two callers:
// SV_ParseClientMessage into 0x800 bytes of its own frame, CL_ParseServerMessage
// into a 0x10000-byte LargeLocal ("Compressed msg overflow in
// CL_ParseServerMessage" bounds the input only). huffman_overflow.cpp.
#define T_MSG_ReadBitsCompress  8229F0B0
#define T_Huffman_DecodeSymbol  8229E558   // (tree, out, from, bitpos); the tree at T_DATA_HuffmanTree+8
#define T_SV_ParseClientMessage 822C1F18
#define T_CL_ParseServerMessage 8217A9F0
#define T_DATA_HuffmanTree      0x83084468u

// CL_PacketEvent (first word -1: the out-of-band wrapper sub_82176610; else
// Netchan_Process sub_822A31C8 at state >= 5, which takes the channel and the
// message only) and the out-of-band dispatcher, whose challengeResponse (3),
// connectResponse (4), statResponse (6) and mruleResponse (7) test the state
// alone, and whose migration table (sub_82178610: mstart, mhead, mdata, mstate)
// never looks at the sender. NET_CompareAdr is the one the "disconnect" handler
// (sub_82171870) calls. A netadr_t is 16 bytes here: type, IP, port, and a
// local network id at +12. client_packet_sender.cpp.
#define T_CL_PacketEvent        821766C8
#define T_CL_ConnectionlessPacket 821759F0
#define T_NET_CompareAdr        822A3508
#define T_NETADR_SIZE           16u
#define T_MSG_LOCAL_CLIENT      40u
#define T_DATA_CmdArgs            0x82FD0050u   // +0 nesting, +68 argc[], +100 argv[]
#define T_DATA_ClientConnState    0x826E032Cu
#define T_CONN_STATE_STRIDE       484u
#define T_DATA_ClientConnections  0x82643A10u
#define T_CONNECTION_STRIDE       0x00062670u
#define T_CONNECTION_SERVER_ADR   16u
#define T_CONNECTION_NETCHAN_ADR  0x00051248u

// ---- the mouse in the menus (menu_pointer.cpp, kernel/input.cpp) ----
// Key_SetCatcher (sub_8216F0D8) keeps the first local client's key catchers
// eight bytes before its connection state; bit 0x10 is set while a menu has
// the controller. The console's menus have no pointer: the context's cursor
// (+16, +20) is put in the middle when a menu opens (sub_822E9528) and never
// read. What they do have is what the d-pad uses. The open menus are a stack
// in the context (its count at +2680, the menus from +2616); a menu's window
// is at +4 and an item's at +0, each with its rectangle at +4 (x, y, width,
// height, then the two alignment bytes) and its flags at +72 (4 visible, 2
// focused); a menu's items are counted at +180 and listed at +184.
// ScrPlace_ApplyRect (sub_821A1268, through the wrapper every caller uses)
// turns such a rectangle into the frame's pixels.
#define T_DATA_KeyCatchers        0x826E0324u
#define T_DATA_UiContext          0x836897A8u   // the first local client's
#define T_UI_OPEN_MENUS           2680u
#define T_UI_MENU_STACK           2616u
#define T_UI_ItemSetFocus       82303368   // (context, item) -> whether it took the focus
#define T_UI_ItemCanFocus       82309818   // (local client, item) -> nonzero when the d-pad could reach it
#define T_ScrPlace_ApplyRect    821A1628   // (placement, x*, y*, width*, height*, horizontal, vertical)
#define T_ScrPlace_Active       821A1BE8   // (local client) -> the placement the menus draw with

// ---- the mouse turning the view (mouse_look.cpp) ----
// CL_GamepadMove (sub_8216B938) hands the view's angles and the stick to
// AimAssist_UpdateGamePadInput and stores the angles it gets back. The input
// has the pitch at +8, the yaw at +20 and the local client at +44; the output
// the pitch at +0 and the yaw at +4. The stick's turn rates (sub_820D4088,
// the one user of the constant 260) are scaled by the zoom factor in the
// first local client's aim assist state (T_AimAssist_FovScale keeps it) and
// by the Sensitivity option, a float at +4 of the controller's settings,
// which the two functions below find from a local client.
#define T_AimAssist_UpdateInput 820D4930   // (input, output)
#define T_DATA_AimAssistState     0x82599480u
#define T_AIMASSIST_FOV_SCALE     280u
#define T_CL_ControllerOf       821A1DD0   // (local client) -> its controller
#define T_Gamepad_Settings      821804D0   // (controller) -> its settings

// The "relay" handler (argv[1] flag, argv[2] target member, no sender check)
// and the router its forwarder (sub_8217EE68) asks for the next hop:
// (session, self, target, allow relay) -> self for a direct send, else an
// intermediary. relay_reflection.cpp.
#define T_CL_HandleRelayPacket  82171930
#define T_CL_RouteToClientVia   8217EC58

// SV_PacketEvent (sub_822C76B8) stores the acknowledge at client+0x20E68 off
// the wire, with the signed seq - ack >= 128 test alone; these two loops run
// from ack + 1 to the sequence (client+0x20E64). The third of MW2's, the one
// that prints, is an empty loop inside sub_822C6568 here, reached only at a
// difference of 129. sv_reliable_freeze.cpp.
#define T_SV_UpdateServerCommandsToClient 822CE780
#define T_SV_ResendReliableCommands       822CE858
#define T_SVCLIENT_RELIABLE_SEQUENCE      0x20E64u
#define T_SVCLIENT_RELIABLE_ACKNOWLEDGE   0x20E68u

// The three functions that store a session's slot counts (session+0x60 and
// +0x64), whose sum (sub_823AFF40) bounds walks over the party's 18 member
// records (party+0x58, 0x148 bytes each; sub_8218BD78, sub_82191050 and more):
// the join (counts in r8/r9, from the host's partystate), the modify (r6/r7)
// and the host's own create (r6/r7). party_slot_count.cpp.
#define T_Session_Create        823B07A0
#define T_Session_Modify        823B08C8
#define T_Session_CreateHost    823B40C0

// CL_RunActiveAction hands activeAction (registered with flags 0 in
// sub_82172DB0) to Cbuf_AddText and clears it with Dvar_SetString; a dvar's
// current value is at +8 here. active_action_exec.cpp.
#define T_CL_RunActiveAction    82165210
#define T_Dvar_SetString        82325FF8
#define T_DVAR_CURRENT          8u
#define T_DATA_ActiveActionDvar   0x82643A40u
#define T_DATA_EmptyString        0x8206EA30u
// The client's set-dvar server command: cg_objectiveText, hud_drawHud and
// g_scriptMainMenu apart, every name goes to Dvar_SetFromStringByName with
// source 0 (sub_823266D0). The dvars run as commands are com_errorResolveCommand
// and, new here, com_completionResolveCommand (sub_822FAC08, sub_822FAC80).
// command_dvars_from_host.cpp.
#define T_CG_SetClientDvarFromServer 82141250

// (localClient, reason): an unknown reason is localised into
// EXE_SERVERDISCONNECTREASON and raised as Com_Error's format (821717B0..D8).
// disconnect_reason_format.cpp.
#define T_CL_DisconnectReason   82171640

// The playlist rows (0x178 bytes; +0x170 the row's first entry, +0x172 how many)
// and the functions that take an entry index of the current row from the party
// host: the "go" message and the partystate's history. An entry is 4 bytes
// {map, rules, ?, play count} in one table for all rows. playlist_map_index.cpp.
#define T_Playlist_SetMapEntry  822F3B88   // (localClient, index)
#define T_Playlist_SetVoteEntry 822F3AC0   // (localClient, index, which)
#define T_Playlist_UnplayHistory 822F3A18  // (localClient, history, count)
#define T_Playlist_EntryText    822F3D90   // (localClient, index) -> the entry's rules, a text at +0x20
#define T_Playlist_EntryText2   822F3E08   // the same, the text at +0x60
#define T_Playlist_RowOf        822F3610   // (localClient, playlist number) -> row
#define T_DATA_PlaylistDvar       0x82643A44u
#define T_DATA_PlaylistRows       0x836FEFD0u
#define T_PLAYLIST_ROW_STRIDE     0x178u
#define T_PLAYLIST_ROW_ENTRIES    0x172u    // a u16

// The partystate arrives in up to 6 fragments, stored by a 3-bit index into a
// staging area with room for 6 (party+0x1E9C: count, 6 ids, 6 messages, 6 x
// 0x4F0 bytes, ending where the play history begins).
// partystate_fragment_index.cpp.
#define T_PartyClient_StoreStateFragment 82188020   // (staging, msg)

// The delta readers' field tables: a pointer to {fields, count} pairs. +0x10 the
// player state's (224), +0x18 an objective's (5), +0x20 a hud element's (42),
// +0x28 the entities' (62, the length of all 19 entity type tables).
#define T_DATA_DeltaTables        0x82585D74u
// MSG_ReadDeltaHudElems: 6-bit last changed field and gaps, neither compared
// with the table (hud_elem_field_index.cpp); MSG_ReadDeltaField decodes one
// field: (msg, time, from, to, field, from zero).
#define T_MSG_ReadDeltaHudElems 822A2770
#define T_MSG_ReadDeltaField    822A1940
// The other three readers and what they share: the gap reader (msg, width) and
// the entity type's {fields, count}. Each accepts a last changed field one past
// its table; MSG_ReadDeltaFields loops until an index equals it,
// MSG_ReadDeltaPlayerState decodes the first index not below it, and
// MSG_ReadDeltaEntity its first index unchecked. snapshot_delta_field_index.cpp.
#define T_MSG_ReadDeltaEntity   822A2370
#define T_MSG_ReadDeltaPlayerState 822A2928
#define T_MSG_ReadDeltaFields   822A2118
#define T_MSG_ReadFieldGap      822A2058
#define T_MSG_EntityTypeFields  822A54B8
#define T_PLAYER_STATE_SIZE     0x3300u
// CL_DeltaEntity decodes a baseline snapshot's entities (snapFlags & 8, frame
// +0x3304) into a 1024-entry array at the count before it, uncapped; the server
// stops at 0x400 (sub_822CB6F8, sub_822CB840). snapshot_entity_count.cpp.
#define T_CL_DeltaEntity        82179010
#define T_CL_ParsePacketEntities 82179310
#define T_DATA_BaselineEntityCount 0x8269BE80u
#define T_SNAPSHOT_FLAGS        0x3304u
#define T_SNAPSHOT_ENTITIES     0x331Cu
// The snapshot's glass state: 1024 4-byte pieces at 0x825F8AA0, by an 11-bit
// index (only 0x400 ends the list) or an 11-bit run length, neither compared
// with the table. glass_piece_count.cpp.
#define T_GlassState_ParseSnapshot 821214A0   // (msg)
#define T_GlassState_ReadPiece  821213B0      // (msg, piece), for a piece of state 2
#define T_DATA_GlassPieces        0x825F8AA0u

// Host migration: the save header mhead fills (0x480 bytes; the file's length at
// +0x45C) and the 0x180000-byte buffer mdata fills (sub_8229EC00). The load
// opens the buffer with the header's length unchecked, and the segment opener
// adds up size words unchecked. migration_state_size.cpp.
#define T_G_LoadMigratedGame    8224BF90
#define T_MemFile_BeginSegment  82328790   // (file, segment); reading only
#define T_DATA_MigrationHeader  0x82FC7D00u
#define T_STR_CorruptedFile     0x82035230u   // "Trying to read corrupted file"
// The script restore (sub_822AD700 and below): the object count read at
// 822AD74C fills a 0x12000-byte table of u16 (0x833E2C60) unchecked;
// sub_822ACD88 reads a signed object number at 822ACDD8 and indexes the table
// with it; sub_822AD328 and sub_822AD388 look up a number their callers read;
// code positions (822AD134, 822ACF74) are added to the program buffer's start,
// whose size is the word 82329568 sets (0x200000). The entity restore
// (sub_8224AA28) reads the count of a 256-record list at 8224AB40
// (sub_822679E8 adds none at 0x100). script_save_ids.cpp. The type name table
// MW2's object type check protects is not in this executable.
#define T_MemFile_Read          823283B8   // (file, bytes, destination)
#define T_Scr_SavedObject       822AD328
#define T_Scr_ResolveObjectRef  822AD388
#define T_RET_Scr_ReadObjectRef   0x822ACDDCu
#define T_RET_Scr_ReadObjectCount 0x822AD750u
#define T_RET_Scr_ReadCodePos     0x822AD138u
#define T_RET_Scr_ReadResumePos   0x822ACF78u
#define T_RET_G_ReadEntityPairCount 0x8224AB44u
#define T_DATA_ScrProgramStart    0x833D0C5Cu
#define T_DATA_ScrProgramSize     0x830B15FCu

// UI_ReplaceDirective: the directive name goes into 0x100 bytes of its frame
// with no bound (stb r10,0(r29) at 8230426C). ui_directive_overflow.cpp.
#define T_UI_ReplaceDirective   82304170
#define T_UI_LookupDirective    82304080
#define T_I_strncpyz            8232BC08

// The unlock checks (mw3_unlock_all.cpp, MW2_UNLOCK_ALL). The first decides a
// row of mp/unlocktable.csv by its type: it is the only function that compares
// the strings "weaponAttachment", "weaponCamo", "weaponBuff" and
// "weaponReticle", and has 15 callers. The second fetches a controller's stats
// for it. The last three are leaves that load "iconUnlocked", "titleUnlocked"
// and "unlock" and jump to the profile's bit reader, sub_82182610.
#define T_Unlock_RowUnlocked    8228FA68   // (stats, table, row) -> bool
#define T_Unlock_RowUnlockedForController 8228FE60   // (controller, table, row) -> bool
#define T_Profile_IconUnlocked  821829A0   // (localClient, index) -> bool
#define T_Profile_TitleUnlocked 821829B0
#define T_Profile_ItemUnlocked  82182AA8
// The title's books of the same answers (unlock_rows.cpp gives these walks
// the title's own): the rows unlocked when the stats arrive (sub_82149AE8,
// which also raises "mp/unlocktable.csv contains %i entries"), the titles,
// emblems and profile items a rank or a challenge gave (sub_82149C20), what
// to mark as new (sub_82149EA8), the two copies into the profile
// (sub_82182748 sets titleNew and iconNew, sub_821829C0 walks
// mp/profileUnlockTable.csv), and the two that grant one title or emblem
// after asking its bit (sub_823C61D8, sub_823C6290).
#define T_Unlock_InitRows       82149AE8
#define T_Unlock_GrantCards     82149C20
#define T_Unlock_MarkNew        82149EA8
#define T_Unlock_ProfileCards   82182748
#define T_Unlock_ProfileItems   821829C0
#define T_Unlock_GrantTitle     823C61D8
#define T_Unlock_GrantIcon      823C6290
// The menu's getPlayerData, which is how the create-a-class menus read a
// weapon's level; the string table lookup (DB_FindXAssetHeader(0x26, name));
// and the table's name, which sub_8228AC18 loads.
#define T_UI_GetPlayerData      822D6120   // (controller, operands, first, result)
#define T_StringTable_GetAsset  82315A68   // (name, StringTable**)
#define T_STR_WeaponRankTable   0x82022610u   // "mp/weaponRankTable.csv"
// The script's getPlayerData (the method; the client's stats on the server,
// sub_822BFAE8) and the script calls it reads its path with and answers
// through (sub_8224C3B8 and sub_8224C550 use them): an integer or a bool,
// two functions with the same body.
#define T_Scr_GetPlayerData     8225A710
#define T_Scr_GetNumParam       822B9768   // () -> count
#define T_Scr_GetType           822B95C8   // (index) -> type, 2 a string
#define T_Scr_GetString         822B8E00   // (index) -> text
#define T_Scr_AddInt            822B97B0   // (value)
#define T_Scr_AddBool           822B9778   // (value)

// Custom camouflages in Create a Class (mw3_custom_camos.cpp). The menus are
// the context's (sub_822E7DA0 gives 0x836897A8 + 5796 per local client):
// UI_AddMenuList (sub_82306280, called there with ui_mp/menus.txt's list)
// stores each menu at context + 52 and counts them at context + 2612. The
// menu commands are a table of {name, function} at 0x820316F8;
// "setPlayerData" is sub_82303008, which calls the first below, and
// "scriptmenuresponse" the second. A command's arguments are the rest of the
// script's text, through the pointer in r5. The menu's local variables are
// at context + 2684, 12 bytes each: {type, name, value}, type 0 an integer,
// 1 a float, anything else a string (sub_822E2AF0 and sub_822E2BD0 read them).
// StringTable_Lookup is what the menu's tableLookup calls (at 822D942C).
#define T_UI_AddMenuList        82306280   // (context, menu list, open)
#define T_UI_SetPlayerData      82302E80   // (local client, context, arguments)
#define T_UI_ScriptMenuResponse 822FB340   // (context, item, arguments)
#define T_UI_FindLocalVar       822E2978   // (context + 2684, name) -> variable, or 0
#define T_StringTable_Lookup    823158B8   // (table, column, value, column to return) -> text

// ---- the network (docs/MW3-MP-BRINGUP.md, "The network") ----
// The protocol number every version check compares: (sub_82286A88() << 16) +
// 0x56, the high half being the online update's version (a halfword at
// 0x83015C70), or -1 or -2 when the title has none. Its callers are the
// client's connect (sub_821746F0 at 821748B8), SV_DirectConnect (sub_822C2520
// at 822C2604, which answers "error\nEXE_SERVER_IS_DIFFERENT_VER\x15%s\n" with
// "1.0" through NET_OutOfBandPrint), the party's pa_joinrequest (sub_821978C0
// at 82197960) and the server's infoResponse (sub_822C7040 at 822C7138).
// NET_OutOfBandPrint is (socket, the address by value in r4 and r5, text in
// r6), as MW2's. network_version.cpp.
#define T_ProtocolVersion       82320FD0
#define T_NET_OutOfBandPrint    822A3D40
#define T_PROTOCOL_LOW          0x56u

// Not here, with the evidence in docs/security.md: the joinParty count (IW5's
// pa_joinrequest, sub_821978C0, bounds it to 18), the map name command (no
// "map %s" line is built: sub_822EC8A0 queues a call), the command time print
// (sub_822C18A8 drops the command without one).

// Voice chat (kernel/voice.cpp). XHV is linked into the title and talks to the
// headset in 4-bit ADPCM, 16 kHz from its microphone and 8 kHz to its
// earpiece; sub_8251B358(mode, source, target, samples,
// state) is its coder (mode 0 encodes, 1 decodes; the headset pump
// sub_82519EF8 calls it at 8251A088 just before XamVoiceSubmitPacket), and
// the 54 bytes at 8205B060 are the coder state the title starts each headset
// with (copied by sub_8251A338 at 8251A3B4).
#define T_XHV_AdpcmCoder        0x8251B358u
#define T_XHV_AdpcmState        0x8205B060u
#define T_XHV_AdpcmStateSize    54u

// Bots (bots.cpp, MW2_BOTS). The executable kept the server half of IW's test
// clients: SV_BotUserMoves (called every server frame from sub_822C8A50 and
// sub_822C8B88) builds a usercmd for every client whose address type is 0 and
// hands it to SV_ClientThink, and SV_DirectConnect (address by value in r3:r4,
// `connect <id> "<userinfo>"` in the server's argv) still exempts that type
// from the challenge and the registration check. What was compiled out is
// SV_AddTestClient, which bots.cpp rebuilds from these.
#define T_SV_BotUserMoves       822C87B0
#define T_SV_BotFrameBegin      822C34A0   // what SV_BotUserMoves calls first: restarts a per-frame arena
#define T_SV_DirectConnect      822C2520
#define T_SV_ClientThink        822C18A8   // (client, usercmd*)
#define T_SV_ClientEnterWorld   822C0C18   // (client, usercmd*): state 5 and ClientBegin
#define T_SV_DropClient         822C0390   // (client, reason, tell)
#define T_SV_ExecuteClientCommand 822C1570 // (client, text, clientOK, 0)
#define T_SV_Cmd_TokenizeString 82283328   // (text)
#define T_SV_Cmd_EndTokenizedString 82283348
#define T_SV_GetConfigstring    822C3E88   // (index, buffer, size)
// SV_SightTrace, which the script's sightTracePassed reaches through a thunk
// (sub_822404D8) that passes one zero vector as the bounds.
#define T_SV_SightTrace         822D0ED8   // (int* hit, start, end, bounds, pass0, pass1, mask)
#define T_DATA_ZeroBounds         0x820333BCu
#define T_ENTITYNUM_NONE          0x7FFu      // no entity to pass
#define T_FF_Checksum           820E0258   // the userinfo's "checksum"
#define T_Stats_Version         82289AC8   // "statver", the "%i"
#define T_Stats_FormatChecksum  82289AF8   // "statver", the "%u"
// svs: +0x205E80 time, +0x205E8C the client count, +0x205E90 the clients.
#define T_DATA_Svs                0x83463F80u
#define T_SVS_TIME                0x205E80u
#define T_SVS_CLIENT_COUNT        0x205E8Cu
#define T_SVS_CLIENTS             0x205E90u
// A server client: +0 state (0 free, 1 zombie, 3 connected, 4 primed, 5
// active), +8 the delta message, +0x18 the netchan (its outgoing sequence
// first), +0x28 the address (type, IP, port at +8), +0x20E74 the gamestate
// message number, +0x21418 the gentity, +0x2148C the time of the last packet
// (the timeout check, sub_822C7EE8, exempts address type 2 only), +0x214AC what
// SV_SendClientGameState zeroes beside the message number.
#define T_SVCLIENT_SIZE           0x9C300u
#define T_SVCLIENT_ACTIVE         5u
#define T_SV_MAX_CLIENTS          18
#define T_SVCLIENT_DELTA_MESSAGE  0x8u
#define T_SVCLIENT_NETCHAN        0x18u
#define T_SVCLIENT_ADDRESS        0x28u
#define T_SVCLIENT_GAMESTATE_MSG  0x20E74u
#define T_SVCLIENT_GENTITY        0x21418u
#define T_SVCLIENT_LAST_PACKET    0x2148Cu
#define T_SVCLIENT_GAMESTATE_ACK  0x214ACu
// The first slot SV_DirectConnect offers a player the party does not know (a
// dvar pointer; the integer at +8), and the server id `mr` must name.
#define T_DATA_FirstPublicSlotDvar 0x83463F44u
#define T_DATA_ServerId           0x8344626Cu
#define T_CS_MENUS                0xBB4u      // 32 configstrings: the menus' names, by the index `mr` takes
// A gentity: +0 its number, +0x158 the gclient, +0x19C health. A gclient: the
// player state first (offsets from the delta table at 8202A3C0), +0x3300 the
// session state (0 playing), +0x3314 the killcam's archive time, +0x33D0 the
// client state (team at +4: 0 free, 1 axis, 2 allies, 3 spectator; name at +0x44).
#define T_GENTITY_CLIENT          0x158u
#define T_GENTITY_HEALTH          0x19Cu
#define T_GCLIENT_SESSION_STATE   0x3300u
#define T_GCLIENT_ARCHIVE_TIME    0x3314u
#define T_GCLIENT_TEAM            0x33D4u
#define T_GCLIENT_NAME            0x3414u
#define T_PS_PM_TYPE              0x4u
#define T_PS_ORIGIN               0x1Cu
#define T_PS_DELTA_ANGLES         0x60u
#define T_PS_VIEW_ANGLES          0x158u
#define T_PS_VIEW_HEIGHT          0x168u
#define T_PS_WEAPON               0x370u
// pm_flags: 0x800 while the controls are frozen (seen in a bot's player state
// through the countdown before a match, clear once it starts; 0x2000 in a jump).
#define T_PS_PM_FLAGS             0xCu
#define T_PMF_FROZEN              0x800u
// The usercmd the stock think fills (0x2C bytes): +8 the pitch and +0xC the yaw
// as 16-bit angles in a word each, +0x14 the weapon as a word, +0x1C forward and
// +0x1D right as signed bytes.
#define T_USERCMD_ANGLES          0x8u
#define T_USERCMD_WEAPON          0x14u
#define T_USERCMD_WEAPON_SHIFT    0u
#define T_USERCMD_MOVE            0x1Cu

// ---- match options (match_options.cpp) ----
// ClientEndFrame(gentity): stores 800 in the player state's gravity (li r10,800
// at 82229ADC, stw at 82229AFC) and copies the script's speed scale (gclient
// +0x33C0, what setMoveSpeedScale writes) to moveSpeedScaleMultiplier. Both
// player state fields are in the delta table (gravity and speed 16 bits,
// the multiplier a float), so a client predicts with what the server stored.
#define T_ClientEndFrame        82229AC8
#define T_PS_GRAVITY              0x58u
#define T_PS_SPEED_SCALE          0x228u
#define T_PS_GROUND_ENTITY        0x6Cu     // 0x7FF in the air
#define T_PS_VELOCITY             0x28u
#define T_PS_PERKS                0x4ECu
#define T_GCLIENT_SPEED_SCALE     0x33C0u
// perks[0] bit 14 is specialty_marathon (the perk names at 82005520 are the
// table backwards; bit 4, specialty_longersprint, is the one BG_GetMaxSprintTime
// sub_820E01A8 tests): the sprint time left, sub_820E1C98, answers the whole
// time while it is set.
#define T_PERK_MARATHON           0x4000u
// G_Damage(target, inflictor, attacker, direction, point, damage, flags, means
// of death, ...): the landing event's call (82227BC8) passes 11, MOD_FALLING.
#define T_G_Damage              82235940
#define T_MOD_FALLING             11u
// The jump height, 39: one float the five functions of the jump code load
// (sub_820DA7B0 returns it; 820DA7EC, 820DA844, 820DAA04, 820DB1A4), and
// nothing else in the executable.
#define T_DATA_JumpHeight         0x82001C10u
// SV_GameSendServerCommand(client number, reliable, text); the script's
// setClientDvar sends `q <name> "<value>"` through it (8222F434..50), which
// the client hands to T_CG_SetClientDvarFromServer.
#define T_SV_GameSendServerCommand 822C2D90
// The private match menus the disc hides: Game Setup's Alternate Modes and its
// six modes, and Options' two class menus, each shown by an integer dvar
// registered at 0 (sub_823CCEB8, 823CD944..823CDAA4; "Disable menu Option
// Private Match/Game Setup/..."). The last of them to be registered is kept here.
#define T_DATA_LastGameSetupDvar  0x83BCEFBCu
// Dvar_SetStringByName(name, value), and where the menu's StartServer returns
// to after setting g_gametype from ui_gametype with it (822EC92C..3C).
#define T_Dvar_SetStringByName  82326500
#define T_RET_StartServerGametype 0x822EC940u

// ---- field of view (field_of_view.cpp) ----
// CG_ViewFov (the campaign's shape: cg_fov, or the weapon's, a turret's or a
// kill camera's, times cg_fovScale at 8214C6FC, held between cg_fovMin and
// 170); the zoom the distance culls take, a leaf that divides by cg_fovScale;
// and what stores the view's angle: (local client, angle), which also keeps
// tan(angle / 2) / tan(32.5 degrees) at cg + 0x76580, the sensitivity scale
// sub_82115498 hands the client's input every frame (sub_821641D8). cg is
// [8260C160] + client * 0x105900.
#define T_CG_ViewFov           8214C5A0
#define T_CG_CullZoom          8214C8B0
#define T_CG_SetViewFov        8214C7B0
#define T_DATA_CgArray            0x8260C160u
#define T_CG_STRIDE               0x105900u
#define T_CG_ZOOM_SENSITIVITY     0x76580u
// The aim assist's (state, tan(half the view's height)): the pad's turn rate
// is multiplied by state + 280, that tangent over tan(65 * cg_fovScale / 2) *
// 0.75 (820D31D0..820D321C), which is 1 from the hip and less down a sight.
#define T_AimAssist_FovScale   820D31A0
#define T_AIM_STATE_REGISTER      r3
#define T_AIM_TURN_RATE_SCALE     280u

// The end-of-match vote (map_vote.cpp, MW2_MAP_VOTE and MW2_MAP_ROTATION). The
// script's exitLevel (builtin 0xED) marks the level finished, calls SV_MatchEnd
// (sub_822C97D8), which has the next server frame shut the server down with
// EXE_MATCHENDED and so sends everyone back to the lobby, and ExitLevel
// (sub_82240A60). iPrintLnBold is the server command 'g', sent with
// T_SV_GameSendServerCommand (client or -1, 0, text).
#define T_Scr_ExitLevel         8225DFB8
// The menu's StartServer queues a function, not a console line: it reads
// ui_mapname and calls SV_Map (sub_822BEB18), which ends in SV_SpawnServer
// (map, preloaded, migrating). With a server running that sends every client
// "loadingnewmap\n<map>\n<game type>" and goes on to keep them -- but loading
// the map's fastfile (sub_821EED80) frees the old one's memory, the server's
// with it (g_serverHunkUser, sub_822C4210), and only a server that is not
// running allocates its clients again: SV_Startup, called from the one place.
// SV_ClearServer comes after the old level's scripts are shut down and before
// the fastfile is loaded. A client holds two pointers into itself, the buffers
// its netchan (+0x18) was set up with.
#define T_Cbuf_AddCall          82282A20   // (localClient, function): called with the local client on the next Cbuf_Execute
#define T_UI_StartServerCall      0x822E59B8u
#define T_SV_SpawnServer        822C5548
#define T_SV_ClearServer        822C4290
#define T_SV_Startup            822C5270
#define T_Dvar_SetBool          82325F68   // (dvar, value)
#define T_DATA_SvRunningDvar      0x83077DB4u
#define T_SVCLIENT_USERINFO       0x664u      // what follows the netchan
#define T_SVCLIENT_UNSENT_BUFFER  0x214B4u
#define T_SVCLIENT_FRAGMENT_BUFFER 0x314B4u
// level: +0xF40 whether the players' script data outlives the level, which
// map_restart(true) sets between rounds and exitLevel clears.
#define T_DATA_Level              0x82FA8180u
#define T_LEVEL_SAVE_PERSIST       0xF40u
// The match rules of a private match: {?, in use, the 0xC00 bytes of rules}.
// A game type's own are the rawfile mp/recipes/<game type>.recipe; applying
// them sets ui_gametype and g_gametype and tells the party.
#define T_MatchRules_Get        824813A8   // () -> the three words
#define T_MatchRules_LoadDefaults 82483D98 // (rules, game type) -> bool
#define T_MatchRules_Apply      82484AB0   // (rules)
#define T_MATCHRULES_IN_USE       4u
#define T_MATCHRULES_DATA         8u
#define T_DATA_SystemLinkDvar     0x82643A48u
#define T_DATA_PrivateMatchDvar   0x83902F9Cu
#define T_DATA_UiMapNameDvar      0x836896E0u
#define T_DATA_UiGameTypeDvar     0x83689780u
#define T_DATA_GameTypeDvar       0x83463F74u
#define T_Dvar_GetInt           82324448   // (name) -> its value, a text's as a number; 0 for none
// What the menus know (sub_822E23A0 fills the maps from the .arena files,
// sub_822E77B8 the game types from maps/mp/gametypes/_gametypes.txt). A map:
// its name's string reference (32 bytes), the map (16), then the arena's
// other keys. A game type: the script's name (12 bytes), then its name's
// string reference (32).
#define T_DATA_UiInfo             0x8368F260u
#define T_UI_MAP_COUNT             0x35B4u
#define T_UI_MAPS                  0x35B8u
#define T_UI_MAP_SIZE              0xA78u
#define T_UI_MAP_NAME               0x20u
#define T_UI_GAMETYPE_COUNT        0x524u
#define T_UI_GAMETYPES             0x528u
#define T_UI_GAMETYPE_SIZE         0x6Cu
#define T_UI_GAMETYPE_LABEL         0xCu
// UI_LoadArenas reads mp/basemaps.arena into a LargeLocal buffer and parses it
// with UI_ParseInfos(text, room, infos) into 64 info strings, counted 256
// bytes after the first, which sub_822E23A0 above makes the maps of. The
// maps of a player's own packages are parsed after it (mw3_dlc_maps.cpp).
#define T_UI_LoadArenas        822E21A8
#define T_UI_ParseInfos        822E1F90
#define T_LargeLocal_Begin     82312B80   // (handle, size)
#define T_LargeLocal_GetBuf    82312C68   // (handle) -> the buffer
#define T_LargeLocal_End       82312C50   // (handle)
#define T_DATA_UI_ArenaInfos   0x836815C8u
// The map list's row of a map's name (the row the menu's cursor is put on,
// each frame, when the map under it is not ui_mapname's), and the reverse,
// the table's index of a row. The list is the disc's maps or, while the
// dvar below is set (settings_bonus_map), the packs' (mw3_dlc_maps.cpp).
#define T_UI_MapRowOfName      82301160   // (name) -> row
#define T_UI_MapOfRow          82300F40   // (row) -> index in T_UI_MAPS
#define T_UI_BonusMapCount     82300EB8   // () -> rows of the packs' list
#define T_DATA_UI_BonusMapsDvar 0x8368976Cu  // -> the dvar; its value is the byte at +8
// The level's name is the dvar "mapname", which the script loader gets as
// sub_8225C2E8 does: by registering it, with the title's own strings. A
// string dvar's text is the pointer at +8.
#define T_Dvar_RegisterString  82325828   // (name, default, flags, description) -> the dvar
#define T_DATA_MapNameDvarName 0x820070C8u   // "mapname"
#define T_DATA_MapNameDvarText 0x8201FE1Cu   // "The current map name"
#define T_MAPNAME_DVAR_FLAGS   0x2400u
// Scr_AnimTreeParse reads an animation tree's text (animtrees/<name>.atr, a
// raw file) into the script variable `parent`; `names` is the script
// variable whose children are the animations the level's scripts use of
// that tree, each named by a string. Scr_LoadAnimTreeAtIndex (822AAAB0)
// calls it, and ends the level's load with "animation '%s' not defined in
// anim tree '%s'" (822AA740) for any of them the text does not have
// (mw3_pack_anims.cpp). The script variables as 822AA740 walks them: a
// parent's first child is a halfword in one table, and a child's entry of
// sixteen bytes in another has the next child and the name's string.
#define T_Scr_AnimTreeParse     822AA2A0   // (text, parent, names)
#define T_DATA_ScrFirstChild    0x831FCC00u   // + parent * 4: the first child
#define T_DATA_ScrChildren      0x83240C00u   // + (instance + child) * 16; +0xC the next child, +0xA and +7 the name
#define T_SCR_INSTANCE          0xC800u       // a variable's instance: this, times its lowest bit
#define T_DATA_ScrStrings       0x83174A80u   // -> the strings, the text from +4
#define T_SCR_STRING_SIZE       12u
// The streamed files: imagefile<n>.pak holds textures' larger levels and
// packfile<n>.pak sounds. A fastfile's header lists the files it streams
// from as records of twelve bytes {the file's number, from, to}, which the
// loader keeps in an array and hands out one after another (821A7880, four
// to a streamed image, which the byte at image + 0x47 says it is). An image
// file's handle is kept by its number in a table of 21 and a second table
// of 21 entries of 0x4C bytes has what was opened {handle, ..., name at
// 0xC}; a sound file's handle is in a table of 10. A number past a table
// is written past it (mw3_pack_files.cpp).
#define T_DB_SetImageStreams    821F2748   // (image)
#define T_SND_OpenStream        823305F0   // (out {handle, from, to}, record)
#define T_Stream_OpenFile       82330410   // (folder, name) -> handle, -1 when it is nowhere
#define T_DATA_StreamRecords    0x827A8760u
#define T_DATA_StreamRecordNext 0x827DAB60u   // how many were handed out
#define T_DATA_ImageFileHandles 0x82CA1988u
#define T_DATA_ImageFiles       0x82D41618u
#define T_DATA_SoundFileHandles 0x8389AA18u
#define T_DATA_EmptyString      0x8206EA30u
// The usercmds a client has sent (SV_UserMove, sub_822C1AF0): the newest one
// run, which SV_ClientThink stores, and a ring of eight waiting to be. A
// usercmd is 0x2C bytes: its server time, then its buttons.
#define T_SVCLIENT_LAST_USERCMD   0x20E88u
#define T_SVCLIENT_QUEUED_USERCMDS 0x20EB4u
#define T_SVCLIENT_QUEUED_USERCMD_COUNT 8u
#define T_USERCMD_SIZE            0x2Cu
#define T_USERCMD_BUTTONS         0x4u

// Mods (mods.cpp, docs/mods.md). The script loader, sub_822BA050, asks the
// asset database for a `scriptfile` (type 0x25: { name, compressedLen, len,
// bytecodeLen, buffer, bytecode }) by the name it was given, a stock script's
// being its number in decimal, and skips it when DB_IsXAssetDefault says the
// database has only its stand-in; a raw file (type 0x24: { name,
// compressedLen, len, buffer }) is read through sub_821EEB70, which always
// inflates. GScr_LoadScripts (the title's G_LoadScripts) loads
// codescripts/delete and struct, then the game type's script
// ("maps/mp/gametypes/%s", main is name 0x2B2) and the map's ("maps/mp/%s");
// G_InitGame (sub_822405A8) then runs the game type's main (Scr_LoadGameType),
// the map's (Scr_LoadLevel) and CodeCallback_StartGameType
// (Scr_StartupGameType), each through Scr_ExecThread and Scr_FreeThread.
#define T_DB_FindXAssetHeader   821E9BC8   // (type, name, allowCreateDefault) -> the asset
#define T_DB_IsXAssetDefault    821E9EB0   // (type, name) -> bool
#define T_DB_FindXAssetEntry    821E98F0   // (type, name) -> the database's entry, 0 when it has none; takes no lock
#define T_G_LoadScripts         8225C360
#define T_GScr_LoadGameTypeScript 8225BF40
#define T_Scr_LoadScript        822ABBB8   // (name) -> nonzero when it is loaded
#define T_Scr_GetFunctionHandle 822AB630   // (file, the function name's number) -> handle, 0 when none
#define T_Scr_LoadGameType      822610A8
#define T_Scr_LoadLevel         8224C0A0
#define T_Scr_StartupGameType   822610E0
#define T_Scr_ExecThread        822BDE40   // (handle, parameter count) -> thread
#define T_Scr_FreeThread        822B8628   // (thread)
// The script pool: 2 MB that every script's code lies in (PMem_GetBuffer,
// sub_82329568, hands Scr_BeginLoadScripts its start and that size, and a
// function handle is an offset from the start). +0 the buffer; +0xC and
// +0x118 the positions its allocator, PMem_Alloc with source 3, has reached
// from the low and the high end. The room between the two is the streamed
// textures' until PMem_Alloc takes it from them (sub_823F92A8), at the low
// end for protection 4, the high end for any other.
#define T_DATA_ScriptPool         0x83827BB8u
#define T_PMem_Alloc            82329350   // (size, alignment, protection, source)
// PMem_EndAlloc(name, end) closes what PMem_BeginAlloc (sub_82329020) opened:
// Com_Init (sub_8229BE80) brackets "$hunk", then "$init" (end 0) and "$init2"
// (end 1), which are never freed.
#define T_PMem_EndAlloc         82329128

#elif defined(MW3_TITLE)

#define MW2_TITLE_NAME  "MW3 campaign"
#define T_ENTRY_POINT   0x82459E58u          // the XEX header's ENTRY_POINT

// As the multiplayer's: the handle sub_822A35E0 waits on, reset by
// sub_822A36F8 from the worker's loop (sub_824023F0, `if (worker == 2)`),
// sub_823E8878 and sub_823E8A28.
#define T_DATA_Processor1Free  0x83803980u

// the engine
#define T_Com_Error            8229D688   // logs the error and who raised it; takes (code, format, ...) as MW2's does

// D3D9's device structure moved between the games; the two offsets the runtime
// reads (gpu/d3d_hooks.cpp) were found by laying sub_820A11B8 (the flip packet
// writer, MW2's sub_820C2E60) beside its MW2 counterpart: the same code, every
// large offset shifted (10900 -> 11028, 13596 -> 13872, 11860 -> 12156,
// 10941 -> 11069), and by the arena wait's own first load.
#define T_DEV_PresentInterval  13872u   // D3DRS_PRESENTINTERVAL (MW2: 13596)
#define T_DEV_ProgressBlock    11024u   // the arena progress block (MW2: 10896)

// The scene the title draws (render_size.cpp, MW2_SCENE): MW2's R_VideoSizes
// statement for statement -- the video mode read, 1024x600 and 1280x720
// stored at +8 to +20 of the structure in r3. The frame's own entries
// (R_SetVidConfig and the rest of MW2_RENDER) have not been located.
#define T_R_VideoSizes         823D7320

// the D3D9 library's hooks, found by call structure (docs/MW3-BRINGUP.md)
#define T_D3D_Present          820A16E8   // takes the device in r3 and writes its flip
#define T_D3D_ArenaWait        8209B5E8   // first instruction loads [r3+11024]
// Bink 1, as Call of Duty 4's: the same five calls from the cinematic's
// update (sub_823BD1E0), each function the same size as there.
#define T_Bink_Open               824E71B0
#define T_Bink_DoFrame            824E8CF8
#define T_Bink_NextFrame          824E9290
// Identical to MW2's sub_820B8B58 statement for statement: it clears the 40-byte
// resource header and stores the program at +24, and the hook reads the shader
// header after it (shader_preload.cpp), checking its magic before it trusts it.
#define T_D3D_InitPixelShader  820984F0
// MW2's sub_820B6B10: the only function in either executable with its four
// large immediates (22413312, 3145728, -1077542912, -1077936128), 1572 bytes in
// both, with the same sequence of structure accesses.
#define T_D3D_PatchVertexFetches 820A4468
// A level's pipelines are built from the app's list as these two hand over
// their programs, as the multiplayer's are (T_SHADERS_KNOWN,
// gpu/vulkan/known_pipelines.h); where the list is not in use every program
// goes to the workers, as it did before the campaign had a list
// (T_SHADERS_ELSE_PREPARED, shader_preload.cpp).
#define T_SHADERS_KNOWN        1
#define T_SHADERS_ELSE_PREPARED 1
// MW2's sub_823A52F8 (destination, source, size, r6): the same 20 calls in the
// same order (the callees map one to one, e.g. 820B9230 -> 82098BC8), the same
// bit-field extracts on destination and size, and one device offset that moved
// (13320 -> 14472). The hook only wraps it, so no structure offset is read here.
#define T_Image_FlushMove      823D4398
// MW2's sub_8227CF18 (localClientNum in r3, line in r4): the same "p<digit> "
// client prefix parse (the byte compares against 112, 80, 48, 50 and 32), the
// same buffer record ({data, size, used} at +0/+4/+8) and the same enter/leave
// around it; only the critical-section index differs (28 -> 26).
#define T_Cbuf_AddText         8228CA48

// The first run's safe-area screens (first_run_safe_area.cpp), as Modern
// Warfare 2's: Script_Open (sub_822E1B60, in the table at 82024BB0) finds the
// menu (Menus_FindByName, sub_822D3B38: the context's menus at +52, as many
// as +732 says, a menu's name in its second word) and opens it.
#define T_Menus_Open            822DF500   // (context, menu)
#define T_MENUS_OPEN_CONTEXT    r3
#define T_MENUS_OPEN_MENU       r4
#define T_UI_MENUS              52u
#define T_UI_MENU_COUNT         732u
#define T_MENU_NAME             4u
#define T_SAFE_AREA_MENU        "margin_horizontal"
#define T_SAFE_AREA_NEXT        "offensive_warning"
#define T_SAFE_AREA_WHOLE_SCREEN "set profileMenuOption_safeAreaHorz 1;set profileMenuOption_safeAreaVert 1;profile_menuDvarsFinish;resetViewport"

// Located, not enabled: each reads fields of the title's own structures at MW2
// offsets, which have not been re-derived (MW2's +21628 is +21908 on the device).
//   T_Memcard_InitializeSystem   8232EC08
//   T_CG_CullZoom                821067A8
// Not located: T_D3D_ReplayRecording, T_Job_WaitPredicate, T_CG_ViewFov, T_Dvar_RegisterInt, T_DB_MissingAsset,
// T_Com_Printf (MW3 has no such function).

// the kernel's data imports: the image's own import records, found by their
// (library, ordinal) words, 0x000100AD and 0x00010059, each present once
#define T_DATA_TimeStampBundlePtr 0x820007B0u   // the KeTimeStampBundle import record
#define T_DATA_DebugMonitorPtr    0x8200093Cu   // the KeDebugMonitorData import record
// XexExecutableModuleHandle's import record (ordinal 0x193, present once), which
// the CRT start-up (sub_82462E50) and two more functions load.
#define T_DATA_ModuleHandlePtr    0x8200087Cu

// Not derived for this title: the code that reads each of these checks for zero.
// The MW2 gameplay code (player.cpp's route trace) is the only reader of the
// client's fields, and the engine's own globals are not mapped for MW3 yet.
#define T_DATA_DeviceTable        0u
#define T_DATA_ClientStates       0u
#define T_CLIENT_STRIDE           0u
#define T_CLIENT_VALID            0u
#define T_CLIENT_ORIGIN           0u
#define T_CLIENT_ANGLES           0u

// Mods (mods.cpp, docs/mods.md): the campaign's twins of the multiplayer's
// entries, each found by the same code around it. G_LoadScripts (map name,
// the list its script handles go in) opens the loader, loads
// codescripts/delete (file 0x204) and struct (0x205), "maps/%s", then calls
// T_G_LoadLevelScripts with the list and closes the loader; a mod's own
// scripts are loaded after that call, while the loader is still open.
// Scr_LoadLevel runs the map's main() ([83171E38]).
#define T_DB_FindXAssetHeader   8217D6D8   // (type, name, allowCreateDefault) -> the asset
#define T_DB_IsXAssetDefault    8217D9C0   // (type, name) -> bool
#define T_DB_FindXAssetEntry    8217D400   // (type, name) -> the database's entry, 0 when it has none
#define T_G_LoadScripts         8221B260
#define T_G_LoadLevelScripts    8221B008
#define T_Scr_LoadScript        822ABDE8   // (name) -> nonzero when it is loaded
#define T_Scr_GetFunctionHandle 822AB878   // (file, the function name's number) -> handle, 0 when none
#define T_Scr_LoadLevel         8221B360
#define T_Scr_ExecThread        822BE0E8   // (handle, parameter count) -> thread
#define T_Scr_FreeThread        822B8900   // (thread)
// The script pool and its allocator, as the multiplayer's (sub_82303A90 is
// its PMem_GetBuffer).
#define T_DATA_ScriptPool         0x83C7E3C0u
#define T_PMem_Alloc            82303878   // (size, alignment, protection, source)
#define T_PMem_EndAlloc         82303650   // (name, end); Com_Init (sub_8229DA48) closes "$init" with it
// The mouse in the menus, as the multiplayer's: Key_SetCatcher is
// sub_82121CD0, the menu stack's top is read by sub_822DB560.
#define T_DATA_KeyCatchers        0x82743924u
#define T_DATA_UiContext          0x83BB68A8u
#define T_UI_OPEN_MENUS           800u
#define T_UI_MENU_STACK           736u
#define T_UI_ItemSetFocus       822DEAD0
#define T_UI_ItemCanFocus       822E4BF8
#define T_ScrPlace_ApplyRect    821352D0
#define T_ScrPlace_Active       82135880
// The mouse turning the view, as the multiplayer's: CL_GamepadMove is
// sub_8211E858 and the turn rates sub_820C4088.
#define T_AimAssist_UpdateInput 820C4CF8
#define T_DATA_AimAssistState     0x82515F90u
#define T_AIMASSIST_FOV_SCALE     288u
// The part of it that turns the view by the right stick, as Advanced
// Warfare's: sub_820C4088, the same shape (the stick the pitch axis at +12
// of the input and the yaw axis at +24, the angles in the output at +0 and
// +4, the rate it works up left in the aim assist state at +300 and +304).
// Hunter Killer's vehicle is turned by the stick, which a finger's angle
// does not turn (mw3#31).
#define T_AimAssist_TurnByStick 820C4088   // (input, output)
#define T_AIM_INPUT_PITCH_AXIS    12u
#define T_AIM_INPUT_YAW_AXIS      24u
// Hunter Killer's underwater vehicle holds the view to its own nose
// (vehCam_yawClamp and vehCam_pitchClamp 0.1) and turns by the stick alone:
// with vehSubmarineControls 2 its controls (sub_82387E78) are the usercmd's
// pitch and yaw bytes at +0x20 and +0x21, which CL_GamepadMove fills from
// the right stick before it asks the aim assist for the view. An angle
// added to the view there is taken back the frame after, so what a scene
// takes back of a turn is owed to the stick until the scene has turned by
// it (mouse_look.h, OwedStick; mw3#31).
#define T_AIM_TURN_OWED           1
#define T_CL_ControllerOf       82135AA0
#define T_Gamepad_Settings      8212E3C8
// A map pack's animation trees and streamed files, as the multiplayer's
// (mw3_pack_anims.cpp, mw3_pack_files.cpp): the same functions and tables of
// the same sizes, at this executable's addresses. Scr_LoadAnimTreeAtIndex's
// check is 822AA9C8, and the stream records are handed out by 8213B368.
#define T_Scr_AnimTreeParse     822AA528   // (text, parent, names)
#define T_DATA_ScrFirstChild    0x839A3F80u
#define T_DATA_ScrChildren      0x839E7F80u
#define T_SCR_INSTANCE          0xC800u
#define T_DATA_ScrStrings       0x8391BE00u
#define T_SCR_STRING_SIZE       16u
#define T_DB_SetImageStreams    82185E68   // (image)
#define T_SND_OpenStream        8230A9E0   // (out {handle, from, to}, record)
#define T_Stream_OpenFile       8230A800   // (folder, name) -> handle, -1 when it is nowhere
#define T_DATA_StreamRecords    0x8281BCE0u
#define T_DATA_StreamRecordNext 0x8284E0E4u
#define T_DATA_ImageFileHandles 0x82CF5708u
#define T_DATA_ImageFiles       0x82D95218u
#define T_DATA_SoundFileHandles 0x83CCB0E8u
#define T_DATA_EmptyString      0x8205C9E0u
// A mission's text in a map pack (mw3_pack_text.cpp). DB_LoadXAssets(zones,
// count, sync) loads fastfiles, each an XZoneInfo { name, allocFlags,
// freeFlags } of twelve bytes; the list is used up before it returns (the
// level's loader, sub_82181CA0, hands it lists on its stack).
#define T_DB_LoadXAssets        82181968

// Korean localization runtime hooks (mw3_korean.cpp).
#define T_MW3_KOREAN                        1
#define T_SEH_StringEd_GetString_A          822BE5E0
#define T_SEH_StringEd_GetString_B          822BE630
#define T_SEH_DecodeLetter                  822BF0C0
#define T_R_AddCmdDrawText                  82124960
#define T_R_TextWidth                       823D2610
#define T_StringTable_GetColumnValueForRow  822F11C8

// Everything unlocked (docs/unlocks.md). The level unlock cheat is the
// title's own: sub_822BFA58 registers the dvar mis_cheat ("Set when level
// unlock cheat is performed", a bool, off, no flags, so never saved) and the
// leaf after it sets it. The menus' getProfileData is sub_822C1F90
// (controller, operands, first operand, result), which looks one name up in
// the profile's fields (sub_82130848) and answers {type, value}.
#define T_Mission_RegisterCheat 822BFA58
#define T_Mission_UnlockCheat   822BFA98
#define T_UI_GetProfileData     822C1F90
#define T_UI_PROFILE_FIRST      r5
#define T_UI_PROFILE_RESULT     r6
// Special Ops' items are rows of sp/unlocktable.csv, decided as the
// multiplayer's are (unlock_rows.cpp; the multiplayer's own block has the
// evidence): the row function is the only one that compares
// "weaponAttachment", and the second fetches a controller's stats for it.
// The other five walk the whole table to keep the title's books: what was
// unlocked when the stats arrived (sub_821028B0), what to mark as new since
// then (sub_82102C70), the titles and emblems to hand out (sub_821029E8)
// and the copies in the profile (sub_82130C88, sub_82130F00).
#define T_Unlock_RowUnlocked    82295C40   // (stats, table, row) -> bool
#define T_Unlock_RowUnlockedForController 82295F90   // (controller, table, row) -> bool
#define T_Unlock_InitRows       821028B0
#define T_Unlock_MarkNew        82102C70
#define T_Unlock_GrantCards     821029E8
#define T_Unlock_ProfileCards   82130C88
#define T_Unlock_ProfileItems   82130F00
#define T_UI_GetPlayerData      822C2138   // (controller, operands, first, result)
// The profile's titleUnlocked, iconUnlocked and "unlock" bits, three leaves
// that name the array and jump to its reader (sub_82130B50), as in the
// multiplayer: the Callsign menus ask them (sub_822C2A80, sub_822C2B20,
// sub_822C2F30), and sub_8239AE58 and sub_8239ADA0 before granting one.
#define T_Profile_IconUnlocked  82130EE0   // (localClient, index) -> bool
#define T_Profile_TitleUnlocked 82130EF0
#define T_Profile_ItemUnlocked  82130FE8
#define T_Unlock_GrantTitle     8239ADA0
#define T_Unlock_GrantIcon      8239AE58
// Special Ops' rank: the string table lookup (name, StringTable**) and the
// rank table's name, which sub_82126810 loads.
#define T_StringTable_GetAsset  822F13C8
#define T_STR_RankTable         0x8200CA58u   // "sp/rankTable.csv"
// The script's side of the same (unlock_rows.cpp): the player methods
// getPlayerData and setPlayerData (the only code that names "GetPlayerData"
// and "SetPlayerData" for sub_8221B7F8 and sub_8221B8F0, which read the path
// from the call's arguments and the stats by sp/playerdata.def), the integer
// a read hands back (sub_8221B7F8's case 3), the string of an argument
// (sub_8221B660 reads the path's names with it) and the VM's state, whose
// +0x10 is the first argument's slot and +0x18 the arguments' count
// (sub_822B9898, the type of an argument, and sub_822B9A38, the count).
#define T_Rank_Scr_GetPlayerData 82229F78   // (entity reference)
#define T_Rank_Scr_SetPlayerData 8222A048   // (entity reference)
#define T_Rank_Scr_AddInt        822B9A80   // (value)
#define T_Rank_Scr_GetString     822B90D0   // (index) -> text
#define T_Rank_ScrVm             0x83BA8D80u

#elif defined(MW2_TITLE_MP) && !defined(MW2_VERSION_TU0)

#define MW2_TITLE_NAME  "MW2 multiplayer"
#define T_ENTRY_POINT   0x823A90C8u          // the XEX header's ENTRY_POINT

// D3D9 (statically linked; the same library build in both executables)
#define T_D3D_Present          820DFD10
#define T_D3D_ArenaWait        820E1E70
#define T_D3D_ReplayRecording  820E4848
#define T_D3D_InitPixelShader  820D7268   // a pixel shader object made over a loaded program; see shader_preload.cpp
#define T_D3D_PatchVertexFetches 820D5220 // rewrites a vertex shader's fetches for a declaration (Bind and two more)

// the job system
#define T_Job_WaitPredicate    823F0C80

// the engine
#define T_Com_Error            82281FA0
#define T_Com_Printf           8227F448
#define T_Com_DPrintf          8227F540
#define T_Com_PrintError       8227F5E0
#define T_Com_PrintWarning     8227F708
#define T_Cbuf_AddText         82275C60
#define T_Memcard_InitializeSystem 8233D890
#define T_Image_FlushMove      823DE738
// the view's angle, and the zoom the distance culls take from it (field_of_view.cpp)
#define T_CG_ViewFov           8215B9A8
#define T_CG_CullZoom          8215BC28
// Dvar_RegisterInt(name, default, min, max, flags, description): the anisotropy
// the textures are filtered with at least, r_texFilterAnisoMin (texture_filtering.cpp)
#define T_Dvar_RegisterInt     8230EE48
// the sizes the title draws at, and the picture's shape (render_size.cpp).
// R_VideoSizes(config) fills { bool wide, hiDef; float refresh; scene w, h;
// frame w, h; samples } from the video mode, the sizes its own: 1024x600 and
// 1280x720 in high definition. R_SetVidConfig(config) makes the vidConfig of
// it: scene w, h, frame w, h, ..., +28 the picture's aspect (16/9 when wide,
// else 4/3), +32 and +36 a scene's and a frame's pixel's (h * aspect / w).
// R_DrawStretchPic(x, y, w, h, s0, t0, s1, t1, colour, material) queues a 2D
// picture.
#define T_R_VideoSizes         823C3DD0
#define T_R_SetVidConfig       823C35C8
#define T_R_DrawStretchPic     823C6DB0
#define T_UI_EvaluateStatement 822D72F0   // a menu expression's value (localClientNum, statement)
#define T_DATA_VidConfig          0x83B3A928u
// gfxRenderTargets: 20 bytes a render target { image, colour surface, depth
// surface, width, height }, in the order of the R_RENDERTARGET_ names; 11 and
// 12 are the sun's and the spots' shadow maps (shadow_resolution.cpp).
#define T_DATA_RenderTargets      0x83D8DA80u
// network hardening against the known IW4 vulnerabilities.
// PartyHost_HandleJoinPartyRequest is the "joinParty" OOB handler whose
// subparty count is unbounded -- CVE-2019-20893 (joinparty_overflow.cpp) --
// and atoi is the C library's, which that handler parses the count with.
#define T_PartyHost_HandleJoinPartyRequest 821A6950
#define T_atoi                 8241B1F8
// MSG_ReadBitsCompress is the shared Huffman decompressor; it emits one byte per
// decoded symbol with no bound on the output (CVE-2018-10718 and its client-side
// twin). Huffman_DecodeSymbol decodes one symbol (tree at T_DATA_HuffmanTree+8).
// SV_ParseClientMessage and CL_ParseServerMessage are its only two callers; they
// decompress into a 2048-byte stack buffer and a 64 KB hunk buffer respectively
// (huffman_overflow.cpp).
#define T_MSG_ReadBitsCompress  822897C0
#define T_Huffman_DecodeSymbol  82285F18
#define T_SV_ParseClientMessage 822BCB18
#define T_CL_ParseServerMessage 8218DF10
// UI_ReplaceDirective expands "[{name}]" directives in a HUD/menu string into a
// looked-up value; its directive-name accumulator is a 256-byte stack buffer
// with no bound (ui_directive_overflow.cpp). LookupDirective resolves a name to
// a value, I_strncpyz is the bounded string copy it emits with, and
// Com_PrintMessage is the warning printer it uses for a malformed directive.
#define T_UI_ReplaceDirective   822F0230
#define T_UI_LookupDirective    822F0140
#define T_I_strncpyz            823159B0
#define T_Com_PrintMessage      8227F5E0
// CL_HandleRelayPacket is the "relay" OOB handler that forwards a packet to a
// named client with no sender check -- an unauthenticated reflector that
// relay_reflection.cpp disables. With relay disabled, CL_RouteToClient (the
// party mesh's next-hop lookup, the forwarder's only caller) is hooked so a
// send never picks an intermediary that would now drop it; Session_LocalClientNum
// is the local client number it derives, which the hook reads to spot that case.
// The campaign has no equivalent handler.
#define T_CL_HandleRelayPacket  82184B88
#define T_CL_RouteToClient      82191BC0
#define T_Session_LocalClientNum 8233C4B0
// A client controls its reliableAcknowledge (the last server command it says it
// received); the server stores it off the wire with only a signed range check, so
// INT_MAX slips through and makes the per-client resend loops iterate ~2^31 times
// -> the server freezes (sv_reliable_freeze.cpp). These three are those loops:
// UpdateServerCommandsToClient is the ordinary server-command resend,
// ResendReliableCommands its twin for a message that overflowed, and
// DumpPendingReliableCommands the one that prints every pending command. The
// campaign image has no twin of them.
#define T_SV_UpdateServerCommandsToClient 822C8D68
#define T_SV_ResendReliableCommands       822C8E78
#define T_SV_DumpPendingReliableCommands  822C8F50
// SV_CheckCommandTime refuses a client command whose time is more than 20
// seconds ahead of the server's, and prints the refusal with the client's name
// in the format (sv_command_time_format.cpp). va is the title's formatter into
// a rotating buffer, which that message is built with.
#define T_SV_CheckCommandTime   822BC778
#define T_va                    823160A8
// The client's handler for the reason a server disconnects it with (the server
// command 'w', and the connectionless "disconnect"). A reason it does not know
// is localised, put into EXE_SERVERDISCONNECTREASON and raised with Com_Error
// as the format (disconnect_reason_format.cpp). The rest are what it calls on
// that path: I_stricmp/I_strnicmp, the localiser, the substitution (which ends
// in va("%s")), and the two party calls before it.
#define T_CL_DisconnectReason   82184918
#define T_I_stricmp             82315B70
#define T_I_strnicmp            823159F8
#define T_SEH_LocalizeTextMessage 822CBFC8
#define T_UI_ReplaceReason      822E1598
#define T_Party_StopParty       8219EB00   // "Calling Party_StopParty() for partyId %i"
#define T_Party_OnDisconnect    82198698   // unnamed: (party, the word at party->[0]+1440)
// Sets ui_mapname and ui_gametype from one map entry of the current playlist,
// by the entry's index; the party host's "go" and party-state messages hand it
// an index unbounded (playlist_map_index.cpp).
#define T_Playlist_SetMapEntry  822E6870
// Takes one off the play count of each playlist entry a party's history names;
// a member's history is the host's party state, unbounded (playlist_map_index.cpp)
#define T_Playlist_UnplayHistory 822E67A0
// The only two functions that store a party session's public/private slot
// counts (session+556 / +552), which bound the party's member-index walk; a
// remote peer chooses them, so party_slot_count.cpp clamps them to the 18 slots
// the party has. Create takes them in r8/r9, Modify in r6/r7.
#define T_Session_Create        823918D8
#define T_Session_Modify        82391B18
// CL_RunActiveAction passes the activeAction dvar's value to Cbuf_AddText when
// it is not empty, then sets it back to "" with Dvar_SetString. A host can set
// any client dvar by name with the set-dvar server command, and activeAction is
// registered with flags 0, so the host of a game a player joins could run
// console commands on that player's copy. active_action_exec.cpp clears
// the dvar before the reader looks at it, so it never runs (iw4x parity). The
// campaign has no twin.
#define T_CL_RunActiveAction    82171790
#define T_Dvar_SetString        8230F7D8
// The client's set-dvar server command (the client side of setClientDvar), which
// sets any dvar by name with source 0, past its flags. command_dvars_from_host.cpp
// refuses there the dvars the client runs as commands: com_errorResolveCommand
// (the resolveError menu script; iw4x parity) and nextmap (after a cinematic). The
// campaign's handler accepts one name only.
#define T_CG_SetClientDvarFromServer 82154738
// The party frame and the menu script runner ("StartServer") queue a "map"
// line with ui_mapname pasted in unquoted; partystate and the set-dvar command
// write ui_mapname from the network. map_name_command.cpp cuts the name where
// the command buffer would end the command.
#define T_Party_Frame           8219FBB8
#define T_UI_RunMenuScript      822E2090
// CL_PacketEvent hands a connected client's sequenced packets to the netchan,
// and the out-of-band dispatcher runs the connection handshake and the host
// migration messages, neither checking who sent them; client_packet_sender.cpp
// drops the ones not from the server, with the title's NET_CompareAdr. The
// campaign's packet handler is bound to the sender already.
#define T_CL_PacketEvent        82189A88
#define T_CL_ConnectionlessPacket 82188DD0
#define T_NET_CompareAdr        8228E5B0
// The protocol number every version check compares, and the out-of-band print
// that carries SV_DirectConnect's refusal; network_version.cpp makes the number
// the release's and the refusal name it.
#define T_ProtocolVersion       8230A3D8
#define T_NET_OutOfBandPrint    8228EE28
// A migrated game state's restore takes the file length from the save header
// the server sent, and the segment opener the segment sizes from the file, with
// neither compared with the buffer; migration_state_size.cpp refuses both with
// the reader's own "Trying to read corrupted file".
#define T_G_LoadMigratedGame    8223F360
#define T_MemFile_BeginSegment  82312360
#define T_DATA_MigrationHeader  0x83050600u   // the save header mhead fills, sub_822664A8(0)
#define T_STR_CorruptedFile     0x820562A4u   // "Trying to read corrupted file"
// A saved game's script object count and object numbers index a 36864-entry
// table unchecked; script_save_ids.cpp refuses the ones outside it. The reader,
// the lookups the entity restore uses (sub_822A06E0, and sub_822A0740 for a u16
// object-ref field), and the return addresses of the reads sub_822A0148 (a
// reference), sub_822A0AC8 (the object count) and sub_822A07B0 (an object's
// type) do themselves. Its code positions, read by sub_822A03D8 (a value) and
// sub_822A02E0 (a thread's resume position), must fall inside the script
// program buffer, whose bounds the two words below hold.
#define T_MemFile_Read          82312000
#define T_Scr_SavedObject       822A06E0
#define T_Scr_ResolveObjectRef  822A0740
#define T_RET_Scr_ReadObjectRef   0x822A019Cu
#define T_RET_Scr_ReadObjectCount 0x822A0B18u
#define T_RET_Scr_ReadObjectType  0x822A07E8u
#define T_RET_Scr_ReadCodePos     0x822A04F0u
#define T_RET_Scr_ReadResumePos   0x822A0338u
#define T_DATA_ScrProgramStart    0x835E58E0u
#define T_DATA_ScrProgramEnd      0x835E58E4u
// The entity restore (sub_8223DFF0) reads the count of a 256-entry list of
// entity pairs, then that many 12-byte records, unchecked; the same hook refuses
// a count above the list's 256.
#define T_RET_G_ReadEntityPairCount 0x8223E11Cu
// A baseline snapshot's entities are decoded by CL_DeltaEntity into a
// 1024-entry array indexed by a count nothing caps; snapshot_entity_count.cpp
// refuses the snapshot at the host's own limit, in CL_DeltaEntity and at the end
// of CL_ParsePacketEntities, its only caller.
#define T_CL_DeltaEntity        8218C4A8
#define T_CL_ParsePacketEntities 8218C848
// MSG_ReadDeltaHudElems takes each hud element's changed-field indexes from the
// message without bounding them by the 42-entry field table, and the descriptor
// read past it gives the store's offset; hud_elem_field_index.cpp replaces it.
// MSG_ReadDeltaField decodes one field into place; MSG_ReadBit/Bits read the
// counts and the index gaps.
#define T_MSG_ReadDeltaHudElems 8228CF10
#define T_MSG_ReadDeltaField    8228BFC0
#define T_MSG_ReadBit           82136C80
#define T_MSG_ReadBits          82136D48
// The snapshot's other delta-field readers take their changed-field indexes the
// same way, unbounded by their field tables, and copy and decode by them;
// snapshot_delta_field_index.cpp replaces the three: MSG_ReadDeltaEntity, the
// player state's MSG_ReadDeltaPlayerState and MSG_ReadDeltaFields (the generic
// reader under MSG_ReadDeltaStruct and the objectives). The rest are what they
// call: the gap reader (msg, width), the entity type's {fields, count} lookup,
// MSG_Discard (marks the message overflowed), the byte/short readers, the
// predicted-origin lookup (unnamed; "Unable to find the origin we sent") and the
// entity type's name for the cl_shownet print.
#define T_MSG_ReadDeltaEntity   8228CA90
#define T_MSG_ReadDeltaPlayerState 8228D0D8
#define T_MSG_ReadDeltaFields   8228C7D8
#define T_MSG_ReadFieldGap      8228C718
#define T_MSG_EntityTypeFields  8228F9A8
#define T_MSG_Discard           82289500
#define T_MSG_ReadByte          82289CD8
#define T_MSG_ReadShort         82289D60
#define T_CL_FindSentOrigin     8218C390
#define T_BG_GetEntityTypeName  82100290
// the fastfile loader's signature gate and the stream start it guards (unsigned_fastfiles.cpp)
#define T_DB_StartStream       821B0958
#define T_DB_AuthLoadInit      821AFA10
// UI_LoadArenas reads mp/basemaps.arena into a LargeLocal buffer and parses it
// with UI_ParseInfos(text, room, infos) into T_DATA_UI_ArenaInfos, which
// UI_UpdateArenas (822D8C00) makes the menus' map list of (custom_map_list.cpp)
#define T_UI_LoadArenas        822D89F8
#define T_UI_ParseInfos        822D8798
#define T_LargeLocal_Begin     822FE458   // (handle, size)
#define T_LargeLocal_GetBuf    822FE540   // (handle) -> the buffer
#define T_LargeLocal_End       822FE528   // (handle)
#define T_DATA_UI_ArenaInfos   0x83695D20u   // 64 info strings, +256 how many
#define T_DB_FindXAssetHeader  821E25B0   // (type, name) -> the asset; a menu is type 24
#define T_SEH_StringEd_GetString 822CBF88 // (key) -> its translation, the localize asset's (type 25); 0 when none
// Com_LoadUiFastFile loads the menus' zones (dlc2_ui_mp, dlc1_ui_mp, ui_mp, and common_mp when asked) in one call of
// DB_LoadXAssets(zones, count, sync), XZoneInfo { name, allocFlags, freeFlags } (custom_map_list.cpp)
#define T_Com_LoadUiFastFile   82280C78
#define T_DB_LoadXAssets       821E1C60
#define T_DATA_DB_ZoneCount    0x82710574u   // the zones loaded; the loader stops the game at 32
// not located in the multiplayer: T_DB_MissingAsset

// data
#define T_DATA_DB_Load            0x82678600u   // the loader's state: +0 the file being read (its name at +8), +52 its stream
#define T_DATA_TimeStampBundlePtr 0x820007B4u   // the KeTimeStampBundle import record
#define T_DATA_DebugMonitorPtr    0x820007F4u   // the KeDebugMonitorData import record
#define T_DATA_DeviceTable        0u
// The per-local-client tokenized console/OOB command args (a Cmd_Argv read):
// +0 the local client index, +68 the per-client argc array, +100 the per-client
// argv pointer array (joinparty_overflow.cpp).
#define T_DATA_CmdArgs            0x830587C8u
#define T_DATA_HuffmanTree        0x8327D168u   // the message Huffman struct; tree pointer at +8
// the activeAction dvar pointer, and the "" literal CL_RunActiveAction clears it
// with (active_action_exec.cpp)
#define T_DATA_ActiveActionDvar   0x825089B8u
#define T_DATA_EmptyString        0x8207D720u
// the ui_mapname dvar pointer (map_name_command.cpp)
#define T_DATA_MapNameDvar        0x8369DE38u
// Per local client (client_packet_sender.cpp): its connection state, and a
// pointer to the client connections, each holding the server address the
// handshake talks to and, in the game netchan, the address it was set up with.
#define T_DATA_ClientConnState    0x825A6460u
#define T_CONN_STATE_STRIDE       3216u
#define T_DATA_ClientConnections  0x82508990u
#define T_CONNECTION_STRIDE       0x00051568u
#define T_CONNECTION_SERVER_ADR   16u
#define T_CONNECTION_NETCHAN_ADR  0x00040158u
// the baseline snapshot's entity count, before its 1024-entry array
// (snapshot_entity_count.cpp)
#define T_DATA_BaselineEntityCount 0x82561500u
// the hud element field table ({name, offset, bits, flags}, 16 bytes each) and
// its length, 42 (hud_elem_field_index.cpp)
#define T_DATA_HudElemFields      0x82044320u
#define T_DATA_HudElemFieldCount  0x820449F4u
// The delta readers' field tables, back to back in .rdata, and their lengths
// (snapshot_delta_field_index.cpp): the entities' (62, the length of every
// entity type's table), the player state's (200) and an objective's (6); the
// eType field every entity table starts with; cl_shownet and the dvar behind
// the changed-entity print; the local clients (27904 bytes each) the origin
// lookup takes; and the readers' messages.
#define T_DATA_EntityFieldCount   0x820449C0u
#define T_DATA_PlayerStateFields  0x82043640u
#define T_DATA_PlayerStateFieldCount 0x820449ECu
#define T_DATA_ObjectiveFields    0x820442C0u
#define T_DATA_ObjectiveFieldCount 0x820449F0u
#define T_DATA_ETypeField         0x8203F960u
#define T_DATA_ShownetDvar        0x825A8B84u
#define T_DATA_EntityPrintDvar    0x83281D84u
#define T_DATA_LocalClients       0x825A8B6Cu   // pointer to the local clients
#define T_LOCAL_CLIENT_STRIDE     27904u
#define T_STR_DeltaFieldsLastChanged 0x8203D70Cu  // "Got lastChanged field of %i, but there are only %i fields\n"
#define T_STR_EntityLastChanged   0x8203D778u   // "Last changed field was %i, but there are only %i fields\n"
#define T_STR_EntityRemove        0x8203D748u   // "%3i: #%-3i remove\n"
#define T_STR_EntityNumber        0x8203D7B4u   // "%3i: #%-3i "
#define T_STR_EntityChanged       0x8203D75Cu   // "%3i: changed ent, eType %s\n"
#define T_STR_PlayerState         0x8203D80Cu   // "%3i: playerstate "
#define T_STR_PercentSSpace       0x8203A3CCu   // "%s "
#define T_STR_PS_STATS            0x8203D7C0u   // "PS_STATS"
#define T_STR_OriginNotFound      0x8203D7CCu   // "Unable to find the origin we sent, delta is not going to work\n"
// the two warning format strings UI_ReplaceDirective prints for a malformed
// directive (ui_directive_overflow.cpp)
#define T_STR_DirectiveEmpty      0x820534E8u   // "Directive empty in string '%s'"
#define T_STR_DirectiveNoEnd      0x820534B4u   // "No end token to match begin token in string '%s'"
// the server's time in milliseconds, the refused command's message and a bare
// "%s" to print it through (sv_command_time_format.cpp)
#define T_DATA_ServerTime         0x8367A010u
#define T_STR_InvalidCommandTime  0x8204A2E8u   // "Invalid command time %i from client %s, current server time is %i\n"
#define T_STR_PercentS            0x8201184Cu   // "%s"
// The disconnect reasons CL_DisconnectReason knows, the message key it puts an
// unknown one into, and the party the two party calls on its path take
// (disconnect_reason_format.cpp)
#define T_STR_EXE_MATCHENDED      0x82019508u
#define T_STR_EXE_SERVERQUIT      0x820194F8u
#define T_STR_EXE_MIGRATIONABORTED 0x820194E0u
#define T_STR_EXE_MIGRATION_IN_PROGRESS 0x820194C4u
#define T_STR_hostquit            0x820194B8u
#define T_STR_EXE_PLAYERKICKED    0x820194A4u
#define T_STR_roundsdone          0x8201947Cu
#define T_STR_XBOXLIVE_SIGNINCHANGED 0x8201940Cu
#define T_STR_EXE_SERVERDISCONNECTREASON 0x82019488u
#define T_DATA_PartyForDisconnect 0x825B5C18u
// A playlist row holds at most this many map entries: the parser's limit, and
// the space the row gives them (playlist_map_index.cpp)
#define T_PLAYLIST_MAP_ENTRIES    210
// Where the player stands, as the title's own `viewpos` command reads it
// (sub_82123638). That command indexes an array of client states; with one local
// player the index is zero, so the pointer to the array is the state. `Valid` is
// the field it checks before printing, and the offsets are its own.
#define T_DATA_ClientStates       0x824C5B64u   // pointer to the client states
#define T_CLIENT_STRIDE           0x000FDE00u
#define T_CLIENT_VALID            13260u
#define T_CLIENT_ORIGIN           437312u       // x, y, z
#define T_CLIENT_ANGLES           453512u       // pitch, yaw, roll

#elif !defined(MW2_VERSION_TU0)

#define MW2_TITLE_NAME  "MW2 campaign"
#define T_ENTRY_POINT   0x82370940u          // the XEX header's ENTRY_POINT

// D3D9
#define T_D3D_Present          820C3390
#define T_D3D_ArenaWait        820B9800
#define T_D3D_ReplayRecording  820C6130
#define T_D3D_InitPixelShader  820B8B58   // a pixel shader object made over a loaded program; see shader_preload.cpp
#define T_D3D_PatchVertexFetches 820B6B10 // rewrites a vertex shader's fetches for a declaration (Bind and two more)

// the job system
#define T_Job_WaitPredicate    823B7840

// the engine
#define T_Com_Error            822830F0
#define T_Com_Printf           82280908
#define T_Cbuf_AddText         8227CF20
#define T_DB_MissingAsset      82172340
#define T_Memcard_InitializeSystem 8230DF90
#define T_Image_FlushMove      823A52F8
#define T_CG_ViewFov           8210FCD8
#define T_CG_CullZoom          8210FF80
#define T_Dvar_RegisterInt     822E1620
// the sizes the title draws at, and the picture's shape (render_size.cpp)
#define T_R_VideoSizes         8238E5D0
#define T_R_SetVidConfig       8238DDC8
#define T_R_DrawStretchPic     823915B0
#define T_UI_EvaluateStatement 822BF4B8
#define T_DATA_VidConfig          0x83C911A8u
#define T_DATA_RenderTargets      0x83E49800u
// network hardening -- the campaign (co-op / Spec Ops) is network-exposed too.
// UI_ReplaceDirective is instruction-identical to the multiplayer's and has the
// same unbounded directive-name buffer (ui_directive_overflow.cpp). The
// joinParty and Huffman overflows are absent from this executable, so no
// entries for them here; this one is present in both.
#define T_UI_ReplaceDirective   822CDAA0
#define T_UI_LookupDirective    822CD9B0
#define T_I_strncpyz            822E7EA0
#define T_Com_PrintMessage      82280B10
// coopLaunch and coopAccept index the two co-op client slots with packet bytes
// (coop_slot_index.cpp); campaign only, the multiplayer has neither.
#define T_CoopLaunch            82339048
#define T_CoopAccept            82339220
// The lobby heartbeat the co-op host sends its partner (hb, from the second
// handler table, 0x82010AC8) indexes the lobby's two member records with a packet
// byte, in a loop that ends only on a 2 (coop_slot_index.cpp).
#define T_CoopHeartbeat         8213A570
#define T_MSG_ReadByte          822881B8
#define T_MSG_ReadString        822884A0
#define T_MSG_ReadLong          82288290
// The co-op map load, called at the end of coopLaunch, queues "map %s\n" with
// coop_mapName, which coopLaunch has just set from the packet: map_name_command.cpp
// cuts the name where the command buffer would end the command.
#define T_Coop_LoadMap          82338CB0
#define T_Dvar_SetString        822E1FB0
// A co-op frame's commands that act for the client its last client-select
// chose; before one, that client is null (coop_frame_client.cpp).
#define T_CoopFrame_ReliableCommand 82339FA8
#define T_CoopFrame_UserCmds        8233A190
// The client's receipt of the host's co-op frames copies each frame from the
// packet without comparing its length with what the packet holds
// (coop_frame_size.cpp).
#define T_Coop_ReceiveFrames        8233BAF0
#define T_Coop_ReadFrameHeader      8233A4C0
#define T_MSG_ReadShort             82288218
// The glass state's piece count is not compared with the 1024-piece table
// (glass_piece_count.cpp).
#define T_GlassState_Parse          820F1D50
#define T_MSG_ReadBit               820F1718
#define T_MSG_ReadBits              820F17B8
#define T_STR_BadGlassPieceIndex    0x82003ACCu   // "Bad glass piece index (%i) in glass state"

// data
#define T_DATA_TimeStampBundlePtr 0x82000780u   // the KeTimeStampBundle import record
#define T_DATA_DebugMonitorPtr    0x820007F8u   // the KeDebugMonitorData import record
#define T_DATA_DeviceTable        0x83A53020u   // Memcard's chosen device per controller
#define T_STR_DirectiveEmpty      0x8203D6CCu   // "Directive empty in string '%s'"
#define T_STR_DirectiveNoEnd      0x8203D698u   // "No end token to match begin token in string '%s'"
// The same from the campaign's `viewpos` (sub_820E1D40), where the states are
// the array itself and not a pointer to it.
#define T_DATA_ClientStates       0x8244C2C0u
// the coop_mapName dvar pointer (map_name_command.cpp)
#define T_DATA_MapNameDvar        0x83A884D0u
#define T_CLIENT_STATES_ARE_HERE  1
#define T_CLIENT_STRIDE           0x0002F1E4u
#define T_CLIENT_VALID            32u
#define T_CLIENT_ORIGIN           133188u       // x, y, z
#define T_CLIENT_ANGLES           149388u       // pitch, yaw, roll

#elif defined(MW2_TITLE_MP)

#define MW2_TITLE_NAME  "MW2 multiplayer, disc version"
#define T_ENTRY_POINT   0x823A7FE0u
#define T_D3D_Present          820DFD10
#define T_D3D_ArenaWait        820E1E70
#define T_D3D_ReplayRecording  820E4848
#define T_D3D_InitPixelShader  820D7268
#define T_D3D_PatchVertexFetches 820D5220
#define T_Job_WaitPredicate    823EFBA0
#define T_Com_Error            82281758
#define T_Com_Printf           8227EC30
// The title's other prints, each as far after Com_Printf as the update's
// (engine_log.cpp): the server's refusals of a connect come through the first.
#define T_Com_DPrintf          8227ED28
#define T_Com_PrintError       8227EDC8
#define T_Com_PrintWarning     8227EEF0
#define T_Cbuf_AddText         82275470
// The client's server id, the number every menu response carries to the
// server (`cmd mr <id> <menu> <response>`, formatted by sub_822E9A90 and
// sub_822E8318 from the word at 82504780 + 0x415E0; 16 in every run on Windows).
// away.cpp sends End Game's response with it: a host that is made to leave a
// System Link match ends it as its pause menu's End Game does (away_policy.h).
// Not located in title update 6's executable (its package is not here).
#define T_DATA_ClServerId      0x82545D60u
#define T_Memcard_InitializeSystem 8233CAF0
#define T_Image_FlushMove      823DD658
#define T_CG_ViewFov           8215B9D0
#define T_CG_CullZoom          8215BC50
#define T_Dvar_RegisterInt     8230E2F8
// XModelGetLodForDist(model, distance for the meshes, distance for the cull)
// -> which of the model's meshes, or -1 (model_detail.cpp)
#define T_XModelGetLodForDist  8232D650
// the sizes the title draws at, and the picture's shape (render_size.cpp):
// the update's functions, instruction for instruction, 0x10E0 lower, the
// menus' evaluator 0x900 lower
#define T_R_VideoSizes         823C2CF0
#define T_R_SetVidConfig       823C24E8
#define T_R_DrawStretchPic     823C5CD0
#define T_UI_EvaluateStatement 822D69F0
#define T_DATA_VidConfig          0x83AE0C28u
#define T_DATA_RenderTargets      0x83D33D80u
#define T_PartyHost_HandleJoinPartyRequest 821A65C0
#define T_ProtocolVersion      823098A0
#define T_NET_OutOfBandPrint   8228E5E0
#define T_atoi                 8241A118
#define T_DATA_TimeStampBundlePtr 0x820007B4u
#define T_DATA_DebugMonitorPtr    0x820007F4u
#define T_DATA_DeviceTable        0u
#define T_DATA_CmdArgs            0x83002548u
#define T_DATA_ClientStates       0x824C3C24u
#define T_CLIENT_STRIDE           0x000FDC00u
#define T_CLIENT_VALID            13260u
#define T_CLIENT_ORIGIN           437312u
#define T_CLIENT_ANGLES           453512u

// The first local client's key catchers (Key_SetCatcher, sub_82181B20): bit
// 0x10 while a menu has the controller (kernel/input.cpp).
#define T_DATA_KeyCatchers        0x825A1D48u
// The mouse turning the view (mouse_look.cpp), as Modern Warfare 3's block
// has it: CL_GamepadMove is sub_8217D208 and the turn rates sub_820F54D0.
#define T_AimAssist_UpdateInput 820F61D0   // (input, output)
#define T_DATA_AimAssistState     0x82452790u
#define T_AIMASSIST_FOV_SCALE     288u
#define T_CL_ControllerOf       821AB3C0   // (local client) -> its controller
#define T_Gamepad_Settings      82193688   // (controller) -> its settings, the Sensitivity option at +4

// Bots (bots.cpp, MW2_BOTS), as Modern Warfare 3's block has them, and here
// the whole of IW's test clients survives: SV_AddTestClient is sub_822BD470,
// found by its format `connect bot%d "..."` (8204A640), and the script's
// addTestClient (sub_82250890) calls it. It tokenises that line, calls
// SV_DirectConnect with {type 0, IP 0, the port from a counter at svs+0x14564},
// finds the client by that address, sets its test-client flag, and calls
// SV_SendClientGameState and SV_ClientEnterWorld with an empty usercmd.
// bots.cpp makes the same calls with a name and a slot of its own. The flag
// (client+0x31AFC) is what the server spares a test client by: the timeout
// check (sub_822C23A0) skips it, SV_SendClientGameState gives it the stats it
// would be dropped for not sending (EXE_NEEDSTATS), and SV_SendMessageToClient
// (sub_822C8898) acknowledges its reliable commands. SV_BotUserMove
// (sub_822C29B8, found by the testClients_ dvars it reads) is the stock think
// for one client and SV_BotUserMoves the loop over those of address type 0,
// called every server frame from sub_822C2C48 and sub_822C2D70.
#define T_SV_BotUserMoves       822C2BD8
#define T_SV_BotFrameBegin      822BDDE8   // what SV_BotUserMoves calls first
#define T_SV_DirectConnect      822BC9D0   // (the address by value in r3:r4), `connect <id> "<userinfo>"` in the server's argv
#define T_SV_SendClientGameState 822BB260  // (client): state 4
#define T_SV_ClientThink        822BBF30   // (client, usercmd*)
#define T_SV_ClientEnterWorld   822BB458   // (client, usercmd*): state 5 and ClientBegin
#define T_SV_DropClient         822BACF8   // (client, reason, tell)
#define T_SV_ExecuteClientCommand 822BBBD8 // (client, text, clientOK, 0)
#define T_SV_Cmd_TokenizeString 82275E98   // (text)
#define T_SV_Cmd_EndTokenizedString 82275EB8
#define T_SV_GetConfigstring    822BEC20   // (index, buffer, size); Cmd_MenuResponse_f (sub_82224818) reads a menu's name with it
// SV_SightTrace, which the script's sightTracePassed (sub_822458B0) reaches
// through a thunk (sub_82233220) that passes one zero vector as the bounds and
// no second entity to pass.
#define T_SV_SightTrace         822CAE48   // (int* hit, start, end, bounds, pass0, pass1, mask)
#define T_DATA_ZeroBounds         0x82053540u
#define T_ENTITYNUM_NONE          0x7FFu      // no entity to pass
// What SV_AddTestClient puts in the userinfo and SV_DirectConnect compares.
#define T_FF_Checksum           82102A10   // "checksum"
#define T_Stats_Version         8227B620   // "statver", the "%i"
#define T_Stats_FormatChecksum  8227B650   // "statver", the "%u"
// svs (SV_AddTestClient's lis/addi): +0x3810 time, +0x3818 the client count,
// +0x381C the clients.
#define T_DATA_Svs                0x83620400u
#define T_SVS_TIME                0x3810u
#define T_SVS_CLIENT_COUNT        0x3818u
#define T_SVS_CLIENTS             0x381Cu
// A server client (0x97F80 bytes): +0 state (0 free, 1 zombie, 3 connected, 4
// primed, 5 active), +8 the delta message, +0x18 the netchan (its outgoing
// sequence first), +0x28 the address (type, IP, port at +8), +0x21294 the
// gentity, +0x31AFC the test-client flag.
#define T_SVCLIENT_SIZE           0x97F80u
#define T_SVCLIENT_ACTIVE         5u
#define T_SV_MAX_CLIENTS          18
#define T_SVCLIENT_DELTA_MESSAGE  0x8u
#define T_SVCLIENT_NETCHAN        0x18u
#define T_SVCLIENT_ADDRESS        0x28u
#define T_SVCLIENT_GENTITY        0x21294u
#define T_SVCLIENT_TEST_CLIENT    0x31AFCu
// The first slot SV_DirectConnect offers a player the party does not know and
// who was not invited (822BD1B0; a dvar pointer, the integer at +12), and the
// server id `mr` must name (Cmd_MenuResponse_f, 8222487C).
#define T_DATA_FirstPublicSlotDvar 0x836203D4u
#define T_DVAR_CURRENT            12u
#define T_DATA_ServerId           0x83609474u
#define T_CS_MENUS                0x95Du      // 32 configstrings: the menus' names, by the index `mr` takes (822248BC)
// A gentity (0x280 bytes): +0 its number, +0x158 the gclient, +0x19C health
// (the script's entity field table, 820361F8). A gclient (0x3700 bytes): the
// player state first (offsets from the delta table at 82043388), then what the
// script's client fields read (the table at 82027208 and its getters):
// +0x3180 the session state (0 playing), +0x3194 the killcam's archive time,
// +0x3198 score, +0x319C deaths, +0x31A0 kills, +0x3250 the team (0 free, 1
// axis, 2 allies, 3 spectator), +0x3290 the name.
#define T_GENTITY_CLIENT          0x158u
#define T_GENTITY_HEALTH          0x19Cu
#define T_GCLIENT_SESSION_STATE   0x3180u
#define T_GCLIENT_ARCHIVE_TIME    0x3194u
#define T_GCLIENT_TEAM            0x3250u
#define T_GCLIENT_NAME            0x3290u
#define T_PS_ORIGIN               0x1Cu
#define T_PS_DELTA_ANGLES         0x60u
#define T_PS_VIEW_ANGLES          0x10Cu
#define T_PS_VIEW_HEIGHT          0x11Cu
#define T_PS_WEAPON               0x2B4u
// pm_flags: 0x800 while the controls are frozen (seen in a bot's player state
// through the countdown before a match, clear once it starts).
#define T_PS_PM_FLAGS             0xCu
#define T_PMF_FROZEN              0x800u
// What the script's giveMaxAmmo (sub_8221CFB0, from the player method table at
// 82028010) calls, in its order: the most rounds a player carries for a weapon,
// the rounds he has outside the clip (the player state's fifteen {ammo type,
// count} pairs at +0x2D8), the weapon's model, and Add_Ammo.
#define T_BG_AmmoMax            82113510   // (player state, weapon, 0)
#define T_BG_AmmoReserve        8210D268   // (player state, weapon)
#define T_BG_WeaponModel        82114FE8   // (player state, weapon)
#define T_G_AddAmmo             8222CCE0   // (gentity, weapon, model, rounds, fill the clip)
// The usercmd SV_BotUserMove fills (0x28 bytes): +0 the server time, +4 the
// buttons, +8 the pitch and +0xC the yaw as 16-bit angles in a word each,
// +0x14 the weapon as a half word (so the high half of that word), +0x1A
// forward and +0x1B right as signed bytes.
#define T_USERCMD_SIZE            0x28u
#define T_USERCMD_BUTTONS         0x4u
#define T_USERCMD_ANGLES          0x8u
#define T_USERCMD_WEAPON          0x14u
#define T_USERCMD_WEAPON_SHIFT    16u
#define T_USERCMD_MOVE            0x1Au

// Everything unlocked (unlock_rows.cpp, docs/unlocks.md). sub_82286250
// (stats, table, row) decides a row of mp/unlocktable.csv: a "title" or an
// "icon" by its titleUnlocked / iconUnlocked bit, and anything by the rank
// "experience" amounts to against column 2 and the challenges of column 3
// ("name;name", each asked of challengeState by sub_82286178). Seven callers:
// the script's isItemUnlocked (sub_82253558), sub_82286470 (controller, table,
// row), which fetches the controller's stats for the menu's isItemUnlocked
// (sub_822D0BF0), two that check a list of names (sub_82287F80, sub_82288068),
// and three that walk the whole table to keep the title's books: sub_82286530
// records what is unlocked when the stats arrive, sub_82286F50 marks what has
// been unlocked since then as new in the stats (weaponNew, perkNew,
// attachmentNew, camoNew, featureNew, titleNew, iconNew), and sub_82288110
// sets titleUnlocked / iconUnlocked for the rows a rank or a challenge gave
// and queues them for the menus' "unlocked" lists. The menu's getPlayerData
// is sub_822CFE38 (controller, operands, first operand, result).
#define T_Unlock_RowUnlocked    82286250   // (stats, table, row) -> bool
#define T_Unlock_RowUnlockedForController 82286470   // (controller, table, row) -> bool
#define T_Unlock_InitRows       82286530
#define T_Unlock_MarkNew        82286F50
#define T_Unlock_GrantCards     82288110
#define T_UI_GetPlayerData      822CFE38   // (controller, operands, first, result)

#else

#define MW2_TITLE_NAME  "MW2 campaign, disc version"
#define T_ENTRY_POINT   0x82370938u
#define T_D3D_Present          820C3390
#define T_D3D_ArenaWait        820B9800
// Bink 1, as Call of Duty 4's: the same five calls from the cinematic's
// update (sub_8238C898), each function the same size as there.
#define T_Bink_Open               823F27B0
#define T_Bink_DoFrame            823F41A0
#define T_Bink_NextFrame          823F4738
#define T_D3D_ReplayRecording  820C6130
#define T_D3D_InitPixelShader  820B8B58
#define T_D3D_PatchVertexFetches 820B6B10
#define T_Job_WaitPredicate    823B7840
#define T_Com_Error            822830E8
#define T_Com_Printf           82280900
#define T_Cbuf_AddText         8227CF18
#define T_DB_MissingAsset      82172340
#define T_Memcard_InitializeSystem 8230DF88
#define T_Image_FlushMove      823A52F8
#define T_CG_ViewFov           8210FCD8
#define T_CG_CullZoom          8210FF80
#define T_Dvar_RegisterInt     822E1618
#define T_XModelGetLodForDist  82300B48
// the sizes the title draws at, and the picture's shape (render_size.cpp):
// where the update has them, but for the menus' evaluator, 8 bytes lower
#define T_R_VideoSizes         8238E5D0
#define T_R_SetVidConfig       8238DDC8
#define T_R_DrawStretchPic     823915B0
#define T_UI_EvaluateStatement 822BF4B0
#define T_DATA_VidConfig          0x83C911A8u
#define T_DATA_RenderTargets      0x83E49800u
#define T_DATA_TimeStampBundlePtr 0x82000780u
#define T_DATA_DebugMonitorPtr    0x820007F8u
#define T_DATA_DeviceTable        0x83A53020u
// The update's data, at the update's addresses: the disc's `viewpos`
// (sub_820E1D40, before the one function the update changes) forms the same.
#define T_DATA_ClientStates       0x8244C2C0u
#define T_CLIENT_STATES_ARE_HERE  1
#define T_CLIENT_STRIDE           0x0002F1E4u
#define T_CLIENT_VALID            32u
#define T_CLIENT_ORIGIN           133188u
#define T_CLIENT_ANGLES           149388u

// The key catchers (Key_SetCatcher, sub_8212FA88): bit 0x10 while a menu has
// the controller (kernel/input.cpp).
#define T_DATA_KeyCatchers        0x82648ABCu
// The mouse turning the view (mouse_look.cpp), as Modern Warfare 3's block
// has it: CL_GamepadMove is sub_8212B580 and the turn rates sub_820D6D90.
#define T_AimAssist_UpdateInput 820D7A68   // (input, output)
#define T_DATA_AimAssistState     0x82422490u
#define T_AIMASSIST_FOV_SCALE     288u
#define T_CL_ControllerOf       82141340   // (local client) -> its controller
#define T_Gamepad_Settings      8213AF78   // (controller) -> its settings, the Sensitivity option at +4

// The first run's safe-area screens (first_run_safe_area.cpp). The menus'
// `open` (Script_Open, sub_822CFBF8, in the script commands' table at
// 8203D038) goes through Menus_OpenByName (sub_822CD888) to Menus_Open;
// Menus_FindByName (sub_822C6928) walks the context's menus at +52, as many
// as +564 says, comparing each menu's name, its first word.
#define T_Menus_Open            822CD6A8   // (context, menu)
#define T_MENUS_OPEN_CONTEXT    r3
#define T_MENUS_OPEN_MENU       r4
#define T_UI_MENUS              52u
#define T_UI_MENU_COUNT         564u
#define T_MENU_NAME             0u
#define T_SAFE_AREA_MENU        "margin_horizontal"
#define T_SAFE_AREA_NEXT        "offensive_warning"
#define T_SAFE_AREA_WHOLE_SCREEN "set profileMenuOption_safeAreaHorz 1;set profileMenuOption_safeAreaVert 1;profile_menuDvarsFinish;resetViewport"

// Everything unlocked (campaign_unlock_all.cpp, docs/unlocks.md). The level
// unlock cheat is the title's own: sub_822B7F20 registers the dvar mis_cheat
// ("Set when level unlock cheat is performed", a bool, off, no flags, so
// never saved) and the leaf after it sets it. The menus' getProfileData is
// sub_822BA470 (controller, operands, result), which looks one name up in the
// profile's fields (sub_8213D660) and answers {type, value}.
#define T_Mission_RegisterCheat 822B7F20
#define T_Mission_UnlockCheat   822B7F60
#define T_UI_GetProfileData     822BA470
#define T_UI_PROFILE_FIRST_IS_ZERO 1
#define T_UI_PROFILE_RESULT     r5

#endif

// The device offsets of MW2's D3D9 (docs/d3d9-seam.md); MW3's block above has its own.
#ifndef T_DEV_PresentInterval
#define T_DEV_PresentInterval  13596u
#endif
#ifndef T_DEV_ProgressBlock
#define T_DEV_ProgressBlock    10896u
#endif

// The title id the console's Live knows the disc by (the XEX header's), which
// XNetLogonGetTitleID answers and the Live storage paths carry; the low half
// of the title's protocol number (network_version.cpp), which the online
// service tells copies apart by; and the four letters that mark what this
// build's copies send each other, so another title's copies on the same
// network or relay are not heard.
#if defined(BO3_TITLE)
#define T_TITLE_ID             0x4156091Du
#define T_NET_TAG              "BO3"
#define T_NET_NAME             "bo3recomp"
#elif defined(GHOSTS_TITLE)
#define T_TITLE_ID             0x415608FCu
#define T_NET_TAG              "GH1"
#define T_NET_NAME             "ghostsrecomp"
#elif defined(AW_TITLE)
#define T_TITLE_ID             0x41560914u
#define T_NET_TAG              "AW1"
#define T_NET_NAME             "awrecomp"
#elif defined(WAW_TITLE)
#define T_TITLE_ID             0x4156081Cu
#define T_NET_TAG              "WAW"
#define T_NET_NAME             "wawrecomp"
#elif defined(BO1_TITLE)
#define T_TITLE_ID             0x41560855u
#define T_NET_TAG              "BO1"
#define T_NET_NAME             "bo1recomp"
#elif defined(COD4_TITLE)
#define T_TITLE_ID             0x415607E6u
#define T_NET_TAG              "CD4"
#define T_NET_NAME             "cod4recomp"
#elif defined(MW3_TITLE)
#define T_TITLE_ID             0x415608CBu
#define T_NET_TAG              "MW3"
#define T_NET_NAME             "mw3recomp"
#else
#define T_TITLE_ID             0x41560817u
#define T_NET_TAG              "MW2"
#define T_NET_NAME             "mw2recomp"
#endif
#ifndef T_PROTOCOL_LOW
#ifdef MW2_VERSION_TU0
#define T_PROTOCOL_LOW         128u
#else
#define T_PROTOCOL_LOW         136u
#endif
#endif

// The title's hold on the console's hardware thread 1, where it has one
// (processor_share.h).
#ifndef T_DATA_Processor1Free
#define T_DATA_Processor1Free  0u
#endif

// The console's processors, as XSetThreadProcessor numbers them, whose
// threads are held to the performance cores; a thread the title puts on
// another may also run on the efficiency cores. Every processor, unless the
// title has more threads busy at once than a phone has performance cores.
// Advanced Warfare has six: the main thread on 0, the renderer's backend on 3
// and the server on 5 make a frame in turn, and the job workers on 1, 2 and 4
// take what they are handed. All six on the AYN Thor's four performance
// cores, with the command recorder, left those cores 97% busy and the three
// efficiency cores 26%, each thread ready to run and waiting for a core a
// quarter to a half of the time: 107 frames a second in Fusion's landing,
// 115 with the workers let onto the other three. Black Ops III lays its
// threads out the same way (Main 0, 2_Backend 3, 3_Server 5, JQ Workers 1, 2
// and 4; its streaming, database, sound and network threads on 4).
#if defined(AW_TITLE) || defined(BO3_TITLE)
#define T_FRAME_PROCESSORS     0b101001u
#else
#define T_FRAME_PROCESSORS     0b111111u
#endif

// Whether a wait with no time to wait that finds nothing yields the
// processor (kernel/objects.cpp): 0 not, 1 yields, 2 yields as
// NtYieldExecution does (kernel::Yield, which sleeps where the thread is
// spinning). Black Ops III's main thread, server and job workers wait for
// one another by polling an event between jobs (sub_826B4448's loop over
// sub_826662B8, WaitForSingleObject(h, 0)), so on a phone with four
// performance cores they held cores the threads with work were ready for;
// with the polls sleeping as well, Shadows of Evil on an AYN Thor kept its
// 101 to 104 frames a second and its slowest hundredth of frames came at 60
// to 62 against 53 to 54.
#if defined(BO3_TITLE)
#define T_POLL_YIELD           2
#else
#define T_POLL_YIELD           0
#endif

// How long a guest thread that keeps yielding sleeps in place of each yield
// after the first, in microseconds (kernel::Yield in kernel/objects.cpp);
// 0 yields every time. Black Ops III's job workers spin on SwitchToThread
// while the queued jobs are other workers' to take. On a phone only: a
// sleep on Windows is a millisecond or more, and Black Ops III's multiplayer
// came at 92.5 frames a second there with it against 101.7 without, where
// Shadows of Evil came at 99 to 102 on an AYN Thor with it against 92 to 95
// without.
#if defined(BO3_TITLE) && defined(__ANDROID__)
#define T_YIELD_SLEEP_US       100
#else
#define T_YIELD_SLEEP_US       0
#endif

// The same two, and two more, for the titles whose busy waits were measured
// on one class of device only: a Mali of one or two shader cores, which is
// the K56 (Unisoc T620: two Cortex-A75 and six Cortex-A55, a Mali-G57 of one
// core) the K56 contest of December 2026 ran on (waits::SmallDevice,
// busy_waits.h). A sleep in place of a spin is not the same wait: the
// thread comes back up to the sleep's length, and the kernel's timer slack,
// after what it waited for came, where the spin saw it at once -- a gain
// where the threads outnumber the fast cores and a loss where they do not
// (Black Ops III above, on Windows). So these are on there and nowhere
// else until another device has been measured; MW2_POLL_YIELD,
// MW2_YIELD_SLEEP_US, MW2_SLEEP0_YIELD and MW2_JQ_WAIT_US say otherwise on
// any device (docs/switches.md).
//
// Black Ops: its render back end waits for an occlusion query's count by
// D3DQuery's GetData and Sleep(0) in a loop (the campaign's sub_82591630,
// the multiplayer's sub_825F33B0), its main thread and server by polling
// an event, as Black Ops III's do, and a job worker that pops nothing
// yields (SwitchToThread, sub_824CFF58, at the end of T_JQ_PopBatch and of
// the worker's own wait). On a K56 the three took 77 to 88% of a core each,
// the processor was 95% busy, and Operation 40 came at 16.4 to 17.0 frames
// a second; with the polls and the yields sleeping they took 13 to 35%, the
// processor was 77% busy and the chip's frame went from 58 ms to 54.5: 18.3
// frames a second (the contest's entry c3, its own runs).
#if defined(BO1_TITLE) && defined(__ANDROID__)
#define T_SMALL_POLL_YIELD     2
#else
#define T_SMALL_POLL_YIELD     T_POLL_YIELD
#endif

// Call of Duty 4 as well: at every frame its back end reads the count of
// the occlusion query it issued two frames before and, until that count is
// there, goes round D3DQuery's GetData and Sleep(0) (the multiplayer's
// sub_8213F9C0: the loop at 8213FAAC over sub_820ACA78 and sub_82101E70;
// the campaign's sub_82108830, the same 131 instructions) -- the wait that
// keeps it no more than two frames ahead of the graphics chip, and on a
// K56, whose chip is what the frames wait for, 83% of a core for that one
// thread in a match and 78% in the campaign's The Bog ("guest thread 3"),
// on a phone that slows its fast cores and then its graphics chip as it
// warms.
#if (defined(BO1_TITLE) || defined(COD4_TITLE)) && defined(__ANDROID__)
#define T_SMALL_YIELD_SLEEP_US 100
#else
#define T_SMALL_YIELD_SLEEP_US T_YIELD_SLEEP_US
#endif

// Whether a Sleep(0) is a yield of that kind (KeDelayExecutionThread for
// no time, kernel/misc.cpp): in the titles whose every `Sleep(0)` was read.
// Each is a loop that waits for another thread or the graphics chip, none
// is in a sound, input or network routine. Call of Duty 4 has four, the
// same in both executables (the multiplayer's addresses): the occlusion
// query's above; two in sub_8215B6A0, for a count to reach four and for an
// event; one in sub_821B2F70, while an overlapped call of the system's is
// still pending (997). Black Ops has three: the query's (sub_82591630),
// the pending call's (sub_823C0B00) and the retry of a compare-and-swap in
// its job system (sub_82543920). Where the sleep is 0 a Sleep(0) is the
// plain yield it always was, whatever this says. Black Ops III is not
// among them: its yields sleep on every phone, and what its Sleep(0) loops
// are has not been read.
#if defined(BO1_TITLE) || defined(COD4_TITLE)
#define T_SLEEP0_YIELDS        1
#else
#define T_SLEEP0_YIELDS        0
#endif

// How long a job worker sleeps once a lap round the batches it can do
// nothing for (jq_wait.cpp), in microseconds; 0 never, as on the console,
// where each worker has a hardware thread to itself. On the measured class
// of device only (MW2_JQ_WAIT_US says otherwise).
#define T_JQ_WAIT_US           0
#if defined(T_JQ_PopBatch) && defined(__ANDROID__)
#define T_SMALL_JQ_WAIT_US     200
#else
#define T_SMALL_JQ_WAIT_US     T_JQ_WAIT_US
#endif

// Whether a thread that kicks the XMA decoder is given Android's audio
// priority (apu/xma.cpp), as the mixer's own thread is: 1 or 0. In most
// titles the decoder is kicked from XAudio2's own threads, which the mixer's
// callback waits for and which do little else, and that is what the raise is
// for. A title whose job system kicks it from the threads that make its frame
// has every one of them raised above the ring consumer and the command
// recorder, which run at the game thread's priority and which the frame
// waits for: they were left ready to run and not run for a tenth of a
// second at a time (docs/audio.md has what was measured). MW2_XMA_RAISE says
// otherwise.
#ifndef T_XMA_KICK_RAISES
#define T_XMA_KICK_RAISES      1
#endif

// Whether an event's set lets go the threads that wait for it at the set
// itself, as the console's kernel does, or leaves them to look at the event
// when they next run, which loses the set on them where a reset follows
// before they have (kernel/objects.cpp, Event::Set): 1 or 0, which a title
// says in its own block. Off for the titles that shipped before it: each
// was brought up and tuned without it, and with it on the threads that
// slept through such a set run (a title's worker threads, where its engine
// wakes them with a set and a reset), which wants each title measured.
// MW2_SET_LETS_GO=1 tries it on any of them, and the end of the run says
// how many waits it ended and for which events.
#ifndef T_SET_LETS_GO
#define T_SET_LETS_GO          0
#endif

// Whether a draw's vertex index offset (VGT_INDX_OFFSET, gpu::IndexOffset) is
// added to its vertices, as the chip adds it (vk::vertex_window): 1 or 0,
// which a title says in its own block. On for a title brought up drawing by
// it, whose meshes count their indices from their own first vertex in a
// shared buffer. Off for the titles that shipped before it: the published
// build (android 8b9942e3) never read the register, and each of them was
// brought up, released and judged drawing its few offset draws (D3D's own
// point that rasterises nothing, the image pool's block copies, Black Ops
// III's and Modern Warfare 2's draws without indices at offsets up to 65,534
// and 131,068) from the buffer's first vertices. With it on (next-update
// 5ea60979) an Adreno 650 under Turnip took a GPU hang in Black Ops III's
// Shadows of Evil and a GPU page fault in its multiplayer, the published
// build neither in as many runs (GateNextFlip, 9 December 2026): off until
// each shipped title is measured with it. Off, a draw's path is the
// published build's. MW2_INDEX_OFFSET=1 or 0 says otherwise for any title.
#ifndef T_INDEX_OFFSET
#define T_INDEX_OFFSET         0
#endif

// How long a job worker with nothing to take keeps going round its queues
// before it waits for an entry to be added, in microseconds; 0 never waits,
// as on the console, where each worker has a hardware thread to itself
// (waw_job_wait.cpp; MW2_JOB_IDLE_WAIT_US says otherwise). On a phone only,
// where the title's threads outnumber the fast cores, and in the campaign's
// executable, where it was measured: the multiplayer's workers go round as
// they did (each took 74% of a core in a match in front on an AYN Thor) and
// are stopped only while the game is held (the lap's first line).
#if defined(T_Job_WorkerLap) && defined(__ANDROID__) && !defined(WAW_TITLE_MP)
#define T_JOB_IDLE_WAIT_US     100
#else
#define T_JOB_IDLE_WAIT_US     0
#endif

// The macros that turn a table entry into the symbols the recompiled code uses.
// MW2_CAT expands its arguments before pasting, so GUEST_FUNC(T_D3D_Present)
// is sub_820C3390 in the campaign build and sub_820DFD10 in the multiplayer's.
#define MW2_CAT_(a, b) a##b
#define MW2_CAT(a, b) MW2_CAT_(a, b)
#define MW2_STR_(x) #x
#define MW2_STR(x) MW2_STR_(x)
#define GUEST_ADDR(name) MW2_CAT(0x, name)            // its guest address
#define GUEST_NAME(name) "sub_" MW2_STR(name)         // its name, for a log line
#if MW2_SPLIT_GAME
// The recompiled code is a library of its own, loaded while the process runs
// (runtime/android/game_library.cpp), so the runtime cannot name its symbols:
// its library has to load without them. A function is reached through the
// function table, which holds what the symbol would have been (the hook, for
// a hooked function); an original is a symbol of the game library, looked up
// once when that is loaded.
// As the recompiler's context header has it, for the files that include this
// one without that.
struct PPCContext;
typedef void PPCFunc(PPCContext& __restrict ctx, unsigned char* base);
namespace game
{
    // An __imp__sub_X of the game library. Each is declared where it is used
    // and found by game::Load, which refuses a library without one of them.
    struct Original
    {
        explicit Original(const char* symbol);
        PPCFunc* function = nullptr;
        const char* symbol;
        Original* next;
    };
    PPCFunc* Function(uint32_t address);
}
#define GUEST_FUNC(name) (*game::Function(GUEST_ADDR(name)))
#define GUEST_ORIG(name) (*MW2_CAT(mw2_original_, name).function)
#define GUEST_ORIGINAL(name) static game::Original MW2_CAT(mw2_original_, name){ "__imp__sub_" MW2_STR(name) }
#define GUEST_HOOK(name) GUEST_ORIGINAL(name); PPC_FUNC_IMPL(MW2_CAT(sub_, name))
#else
#define GUEST_FUNC(name) MW2_CAT(sub_, name)          // the recompiled function
#define GUEST_ORIG(name) MW2_CAT(__imp__sub_, name)   // the original, once the function is hooked
// Declares an original that is called without its function being hooked here.
#define GUEST_ORIGINAL(name) PPC_FUNC_IMPL(GUEST_ORIG(name))
// Declares the original and opens the hook's definition: GUEST_HOOK(T_x) { ... }
#define GUEST_HOOK(name) GUEST_ORIGINAL(name); PPC_FUNC(GUEST_FUNC(name))
#endif
