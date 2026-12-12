// The command processor: executes the PM4 stream the title's own D3D9 builds,
// the way the Xenos front end does -- registers, constants, shader loads,
// memory writes, waits, events and draws, in stream order.
#include <ppc_recomp_shared.h>
#include "internal.h"
#include "../pacing_trace.h"
#include "gpu.h"
#include "memory_watch.h"
#include "registers.h"
#include "../away.h"
#include "../counter.h"
#include "../diagnostics.h"
#include "../guest.h"
#include "../image_move.h"
#include "../log.h"
#include "../platform.h"
#include "../kernel/kernel.h"
#include "vulkan/renderer.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace
{
    using namespace gpu::detail;

    // Same command processor family as Adreno A2xx.
    enum : uint32_t
    {
        PM4_NOP                 = 0x10,
        PM4_INDIRECT_BUFFER     = 0x3F,
        PM4_INDIRECT_BUFFER_PFD = 0x37,
        PM4_WAIT_FOR_IDLE       = 0x26,
        PM4_WAIT_REG_MEM        = 0x3C,
        PM4_REG_RMW             = 0x21,
        PM4_REG_TO_MEM          = 0x3E,
        PM4_MEM_WRITE           = 0x3D,
        PM4_COND_WRITE          = 0x45,
        PM4_EVENT_WRITE         = 0x46,
        PM4_EVENT_WRITE_SHD     = 0x58,
        PM4_EVENT_WRITE_CFL     = 0x59,
        PM4_EVENT_WRITE_ZPD     = 0x5B,
        PM4_DRAW_INDX           = 0x22,
        PM4_DRAW_INDX_2         = 0x36,
        PM4_SET_CONSTANT        = 0x2D,
        PM4_SET_CONSTANT2       = 0x55,
        PM4_SET_SHADER_CONSTANTS = 0x56,
        PM4_IM_LOAD             = 0x27,
        PM4_IM_LOAD_IMMEDIATE   = 0x2B,
        PM4_INVALIDATE_STATE    = 0x3B,
        PM4_SET_BIN_MASK        = 0x50,
        PM4_SET_BIN_SELECT      = 0x51,
        PM4_CONTEXT_UPDATE      = 0x5E,
        PM4_INTERRUPT           = 0x54,
        PM4_ME_INIT             = 0x48,
        PM4_VIZ_QUERY           = 0x23,
        PM4_LOAD_ALU_CONSTANT   = 0x2F,
        PM4_EVENT_WRITE_EXT     = 0x5A,
        PM4_SET_BIN_MASK_LO     = 0x60,
        PM4_SET_BIN_MASK_HI     = 0x61,
        PM4_SET_BIN_SELECT_LO   = 0x62,
        PM4_SET_BIN_SELECT_HI   = 0x63,
        PM4_XE_SWAP             = 0x64,
    };

    constexpr const char* OpcodeName(uint32_t op)
    {
        switch (op)
        {
        case PM4_NOP:                 return "NOP";
        case PM4_INDIRECT_BUFFER:     return "INDIRECT_BUFFER";
        case PM4_INDIRECT_BUFFER_PFD: return "INDIRECT_BUFFER_PFD";
        case PM4_WAIT_FOR_IDLE:       return "WAIT_FOR_IDLE";
        case PM4_WAIT_REG_MEM:        return "WAIT_REG_MEM";
        case PM4_REG_RMW:             return "REG_RMW";
        case PM4_REG_TO_MEM:          return "REG_TO_MEM";
        case PM4_MEM_WRITE:           return "MEM_WRITE";
        case PM4_COND_WRITE:          return "COND_WRITE";
        case PM4_EVENT_WRITE:         return "EVENT_WRITE";
        case PM4_EVENT_WRITE_SHD:     return "EVENT_WRITE_SHD";
        case PM4_EVENT_WRITE_CFL:     return "EVENT_WRITE_CFL";
        case PM4_EVENT_WRITE_ZPD:     return "EVENT_WRITE_ZPD";
        case PM4_DRAW_INDX:           return "DRAW_INDX";
        case PM4_DRAW_INDX_2:         return "DRAW_INDX_2";
        case PM4_SET_CONSTANT:        return "SET_CONSTANT";
        case PM4_SET_CONSTANT2:       return "SET_CONSTANT2";
        case PM4_SET_SHADER_CONSTANTS: return "SET_SHADER_CONSTANTS";
        case PM4_IM_LOAD:             return "IM_LOAD";
        case PM4_IM_LOAD_IMMEDIATE:   return "IM_LOAD_IMMEDIATE";
        case PM4_INVALIDATE_STATE:    return "INVALIDATE_STATE";
        case PM4_SET_BIN_MASK:        return "SET_BIN_MASK";
        case PM4_SET_BIN_SELECT:      return "SET_BIN_SELECT";
        case PM4_CONTEXT_UPDATE:      return "CONTEXT_UPDATE";
        case PM4_INTERRUPT:           return "INTERRUPT";
        case PM4_ME_INIT:             return "ME_INIT";
        case PM4_VIZ_QUERY:           return "VIZ_QUERY";
        case PM4_LOAD_ALU_CONSTANT:   return "LOAD_ALU_CONSTANT";
        case PM4_EVENT_WRITE_EXT:     return "EVENT_WRITE_EXT";
        case PM4_SET_BIN_MASK_LO:     return "SET_BIN_MASK_LO";
        case PM4_SET_BIN_MASK_HI:     return "SET_BIN_MASK_HI";
        case PM4_SET_BIN_SELECT_LO:   return "SET_BIN_SELECT_LO";
        case PM4_SET_BIN_SELECT_HI:   return "SET_BIN_SELECT_HI";
        case PM4_XE_SWAP:             return "XE_SWAP";
        default:                      return nullptr;
        }
    }

    // Which opcodes OpcodeName knows, looked up once a packet rather than
    // through the switch.
    constexpr auto kKnownOpcodes = [] {
        std::array<bool, 128> known{};
        for (uint32_t op = 0; op < 128; op++) known[op] = OpcodeName(op) != nullptr;
        return known;
    }();
    // And their names, for the same reason: the name of the packet being
    // executed is kept for the stall report, at every packet.
    constexpr auto kOpcodeNames = [] {
        std::array<const char*, 128> names{};
        for (uint32_t op = 0; op < 128; op++) names[op] = OpcodeName(op);
        return names;
    }();

    // The five constant windows SET_CONSTANT and LOAD_ALU_CONSTANT name by type.
    constexpr uint32_t kConstantWindows[5] = {
        gpu::kConstantBaseAlu,  gpu::kConstantBaseFetch, gpu::kConstantBaseBool,
        gpu::kConstantBaseLoop, gpu::kConstantBaseRegisters,
    };

    struct Source;

    // Everything here is the GPU thread's; the statistics are read by the report.
    struct State
    {
        gpu::RegisterFile registers;

        // Predication: a type-3 packet with bit 0 set runs only when the bin
        // select and the bin mask share a bit.
        uint64_t binSelect = 0xFFFFFFFFull, binMask = 0xFFFFFFFFull;

        // The shaders the last IM_LOADs set: a draw uses whichever is loaded,
        // as it uses whatever registers are set. The microcode is an entry of
        // `loads` (`loadedNow`, null otherwise), or for IM_LOAD_IMMEDIATE,
        // `immediate`.
        struct Loaded;
        const std::vector<uint32_t>* shader[2]{};
        uint64_t shaderHash[2]{};
        const Loaded* loadedNow[2]{};
        std::vector<uint32_t> immediate[2];
        // An IM_LOAD's microcode and its hash, by stage, address and length,
        // for as long as the memory watch says nothing has written its pages:
        // a frame loads thousands, a few hundred distinct ones, each of which
        // was read, byte-swapped and hashed at every load. `noted` is the
        // hash `shadersSeen` was last given for it (LoadShader).
        struct Loaded { uint64_t stamp = 0, hash = 0, noted = 0; std::vector<uint32_t> code; };
        std::unordered_map<uint64_t, Loaded> loads;
        // The entries of `loads` asked for lately, by their key: a frame's
        // thousands of loads go round a few hundred, an entry stays where
        // it is, and finding it in the map each time was a walk through
        // memory for every one. A key is never 0: a load has a length.
        // 2,048 places: Modern Warfare 3's Survival goes round 670 shaders,
        // and with 256 places a load in three found another's entry there.
        struct { uint64_t key; Loaded* loaded; } recentLoads[2048]{};
        std::unordered_set<uint64_t> shadersSeen;
        // The hash `shadersSeen` was last given by an IM_LOAD_IMMEDIATE of
        // each kind.
        uint64_t immediateNoted[2]{};
        // MW2_TRACE_CC or MW2_TRACE_REGS was asked for (ExecuteRing): every
        // packet asked the two traces otherwise, each through two guards.
        bool tracing = false;

        uint64_t swapsParsed = 0;         // PM4_XE_SWAP packets met
        uint64_t drawPackets = 0;         // draw packets executed
        // The frame in hand is not drawn, because the game is away and nobody
        // sees it (away::Dark); settled at each swap (NoteDarkness), so that
        // a frame is drawn whole or skipped whole. And how many were skipped
        // in this spell.
        bool darkFrame = false;
        uint64_t darkFrames = 0;
        // A recorded stream is being replayed (gpu::detail::SetReplaying).
        bool replaying = false;
        uint32_t frameDraws = 0;          // draw packets since the last swap (MW2_TRACE_CC)
        // A frame's cost as the consumer sees it, swap to swap: its own CPU
        // time, and the wall clock. A frame over a vertical blank's worth
        // waits for the next one, so the spread says more than the average.
        static constexpr uint32_t kFrameBins = 7;
        uint64_t frameCpu[kFrameBins]{}, frameWall[kFrameBins]{};
        int64_t lastSwapCpu = 0, lastSwapWall = 0;
        // A WAIT_FOR_IDLE with no draw after it: the GPU has finished every draw
        // so far, so whatever the command processor writes or raises now tells
        // the title they are done (vk::renderer::BeforeCompletion).
        bool idleSinceDraw = false;
        uint64_t batchWork = 0;
        // Where the consumer is in the stream, for the look-ahead (LookAhead):
        // the buffers it is executing, the ring's batch first, with what is
        // left of each after the packet it is in; the ring and the batch;
        // and how many dwords the batches before this one were, which with
        // the batch's own makes a place in the ring that does not wrap.
        struct Level { const Source* source = nullptr; uint32_t packetEnd = 0; };
        Level levels[6];
        uint32_t levelCount = 0;
        uint32_t ringBase = 0, ringMask = 0, batchFirst = 0, batchDwords = 0;
        uint64_t ringBefore = 0;

        uint32_t unknownOpcodes = 0;
        diag::Stat packets, typeCount[4], opcodeCount[128], padding;
        diag::Stat buffers, buffersLostStep, implausibleBuffers, batchesAbandoned;
        // The longest indirect buffer run and the longest refused, in dwords.
        uint32_t longestBuffer = 0, longestRefused = 0;
        diag::Stat shaderLoadsRefused, predicatedRun, predicatedSkipped, registerWritesOutOfRange;
        // WAIT_REG_MEM: seen, found not yet satisfied, time spent waiting, given up on.
        diag::Stat regMemWaits, regMemStalls, regMemWaitMicros, regMemTimeouts;

        // The display's colour table: 256 entries of ten bits per channel, blue
        // in the low bits. The title rewrites the whole ramp as one sweep of
        // entry 0 to entry 255, so the sweep in progress is kept apart from the
        // last one that finished: a present that lands mid-sweep must not see
        // half of each.
        uint32_t displayLutPending[256]{};
        uint32_t displayLut[256]{};
        std::mutex displayLutLock;
        std::atomic<bool> displayLutReady{ false };
    };
    State g;

    // Where the ring consumer is, for the hang monitor (runtime/crash.cpp) to
    // say when a batch stops making progress. Written here, read from there.
    std::atomic<uint32_t> g_currentOpcode{ 0 };
    std::atomic<const char*> g_currentOpcodeName{ nullptr };
    std::atomic<uint32_t> g_currentDepth{ 0 };
    std::atomic<uint64_t> g_lastVertexHash{ 0 };
    std::atomic<uint64_t> g_lastPixelHash{ 0 };
    std::atomic<const char*> g_currentDrawStage{ "idle" };

    // Bins in milliseconds: under 8, 12, 16.7, 20, 33.3, 50, and above.
    uint32_t FrameBin(double ms)
    {
        static constexpr double kEdges[] = { 8.0, 12.0, 16.7, 20.0, 33.3, 50.0 };
        uint32_t bin = 0;
        while (bin < 6 && ms >= kEdges[bin]) bin++;
        return bin;
    }

    void NoteFrameCost()
    {
        if constexpr (!diag::kOn) return;
        timespec cpu{};
        clock_gettime(CLOCK_THREAD_CPUTIME_ID, &cpu);
        const int64_t cpuNow = int64_t(cpu.tv_sec) * 1000000000 + cpu.tv_nsec;
        const int64_t wallNow = std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
        if (g.lastSwapWall)
        {
            g.frameCpu[FrameBin(double(cpuNow - g.lastSwapCpu) / 1e6)]++;
            g.frameWall[FrameBin(double(wallNow - g.lastSwapWall) / 1e6)]++;
        }
        g.lastSwapCpu = cpuNow;
        g.lastSwapWall = wallNow;
    }

    // One pass over the ring must finish. A pair of dwords misread as an indirect
    // buffer sends the parse into unrelated memory where everything it finds can
    // be another indirect buffer, so a batch's work is bounded, far above a real
    // frame (~50k dwords).
    constexpr uint64_t kBatchWorkLimit = 8ull << 20;

    struct Source
    {
        uint32_t base = 0;
        uint32_t index = 0;
        uint32_t wrapMask = 0;      // 0 for a linear indirect buffer
        uint32_t remaining = 0;
        // Set when the buffer produced a packet that cannot be one: the rest of
        // it is not read, as Xenia's command processor ends a buffer there.
        bool lostStep = false;
        // Where `base` is, and what an index is masked with: all ones for a
        // linear buffer. A dword is read for every one the title wrote, so
        // reading one is a mask and a load, with no branch.
        const uint32_t* words = nullptr;
        uint32_t indexMask = ~0u;

        Source(uint32_t base, uint32_t index, uint32_t wrapMask, uint32_t remaining)
            : base(base), index(index), wrapMask(wrapMask), remaining(remaining),
              words(GuestPtr<uint32_t>(base)), indexMask(wrapMask ? wrapMask : ~0u) {}

        uint32_t Next()
        {
            const uint32_t word = words[index++ & indexMask];
            remaining -= remaining != 0;
            return __builtin_bswap32(word);
        }
        void Skip(uint32_t n)
        {
            n = std::min(n, remaining);
            index += n;
            remaining -= n;
        }
        // The next `n` dwords as the guest holds them, big-endian, and past
        // them: where they lie in one piece, in place; where they wrap round
        // the ring, gathered into `room`.
        const uint32_t* Take(uint32_t* room, uint32_t n)
        {
            const uint32_t* taken = words + (index & indexMask);
            if (wrapMask && (index & wrapMask) + n > wrapMask + 1)
            {
                for (uint32_t i = 0; i < n; i++) room[i] = words[(index + i) & wrapMask];
                taken = room;
            }
            index += n;
            remaining -= std::min(remaining, n);
            return taken;
        }
        uint32_t AddressOf(uint32_t at) const
        {
            return base + (wrapMask ? (at & wrapMask) : at) * 4;
        }
    };

    void Execute(Source& s, int depth);

    // MW2_WATCH=<hex>[:bytes]: the command processor's own writes into the
    // watched range are reported here; the CPU's go through watchpoint.cpp.
    struct Watch { uint32_t lo = 0, hi = 0; };
    const Watch& Watched()
    {
        static const Watch w = [] {
            Watch v;
            const char* e = diag::Text("MW2_WATCH");
            if (!e) return v;
            char* end = nullptr;
            v.lo = uint32_t(std::strtoul(e, &end, 16));
            const uint32_t bytes = (end && *end == ':') ? uint32_t(std::strtoul(end + 1, nullptr, 0)) : 4;
            v.hi = v.lo + (bytes ? bytes : 4);
            return v;
        }();
        return w;
    }

    void WriteRegister(uint32_t index, uint32_t value)
    {
        if (!g.registers.InRange(index)) { g.registerWritesOutOfRange++; return; }
        g.registers.Write(index, value);

        // A scratch register whose bit is set in SCRATCH_UMSK is written back to
        // memory at SCRATCH_ADDR + 4n, as Xenia's command processor does. The
        // title writes one and then WAIT_REG_MEMs on that memory to know the GPU
        // has got this far.
        if (index >= kScratchReg0 && index <= kScratchReg0 + 7)
        {
            const uint32_t n = index - kScratchReg0;
            const uint32_t umsk = RegisterOrAperture(kScratchUmsk);
            if (umsk & (1u << n)) WritePhysical(RegisterOrAperture(kScratchAddr) + n * 4, value);
            return;
        }

        // The display's own colour lookup table, which the scanout hardware
        // applies to the front buffer. The title fills it by pointing
        // DC_LUT_RW_INDEX at an entry and writing DC_LUT_30_COLOR, which then
        // steps the index on by itself.
        if (index == gpu::DC_LUT_30_COLOR)
        {
            const uint32_t entry = g.registers[gpu::DC_LUT_RW_INDEX] & 0xFF;
            const uint32_t mask  = g.registers[gpu::DC_LUT_WRITE_EN_MASK] & 7;
            uint32_t& held = g.displayLutPending[entry];
            if (mask & 1) held = (held & ~0x000003FFu) | (value & 0x3FF);
            if (mask & 2) held = (held & ~0x000FFC00u) | (value & 0xFFC00);
            if (mask & 4) held = (held & ~0x3FF00000u) | (value & 0x3FF00000);
            g.registers.Write(gpu::DC_LUT_RW_INDEX, (entry + 1) & 0xFF);
            // Entry 255 ends the sweep: the ramp the title means is complete.
            if (entry == 0xFF)
            {
                std::lock_guard<std::mutex> guard(g.displayLutLock);
                std::memcpy(g.displayLut, g.displayLutPending, sizeof g.displayLut);
                g.displayLutReady.store(true, std::memory_order_release);
            }
        }
    }

    // A run of `count` registers from `first`, read from `s`. Above the
    // ordinary registers' start nothing has a side effect -- every constant
    // window is there -- so a run there goes into the file a block at a time.
    void WriteRegisters(uint32_t first, uint32_t count, Source& s)
    {
        if (first < gpu::kConstantBaseRegisters || first + count > gpu::kRegisterCount)
        {
            for (uint32_t i = 0; i < count; i++) WriteRegister(first + i, s.Next());
            return;
        }
        uint32_t room[256];
        while (count)
        {
            const uint32_t n = std::min<uint32_t>(count, 256);
            g.registers.WriteRun(first, s.Take(room, n), n);
            first += n;
            count -= n;
        }
    }

    // The occlusion query. The command processor leaves eight counters in a
    // 32-byte record -- { total, z-fail, z-pass, stencil-fail } x two lanes the
    // title sums -- and they are little-endian, because D3D byte-swaps them when
    // it reads them back (`lwbrx`). A query owns a 64-byte slot: the end record
    // at its base and the begin record 32 bytes above, and the answer the title
    // computes is the end's z-pass count less the begin's.
    //
    // D3D marks the record it is waiting for by writing FFFFFEED into both
    // z-pass lanes, and D3DQuery::GetData reports "not finished yet" until they
    // change. The two events bracket the draws being counted, so they open and
    // close a real Vulkan occlusion query; the begin record is written as zero
    // at once, and the end record carries the whole count, written when the
    // GPU has finished counting -- as the console's GPU writes it.
    void WriteSampleCounts(uint32_t address, uint32_t count)
    {
        constexpr uint32_t kRecordBytes = 0x20;
        const uint32_t record = address & ~(kRecordBytes - 1);
        const uint32_t va = record ? kernel::FromPhysical(record) : 0;
        if (!va) return;
        // Little-endian, so the host's own word order is what the title wants.
        auto* w = GuestPtr<uint32_t>(va);
        w[0] = count; w[1] = 0;     // total, lanes A and B
        w[2] = 0;     w[3] = 0;     // z-fail
        w[4] = count; w[5] = 0;     // z-pass, which is the one the title reads
        w[6] = 0;     w[7] = 0;     // stencil-fail
    }

    // The title reads the count as a signed difference; saturate rather than
    // hand it a number that comes back negative.
    void WriteEndRecord(uint32_t address, uint64_t samples)
    {
        WriteSampleCounts(address, uint32_t(std::min<uint64_t>(samples, 0x7FFFFFFFu)));
    }

    // Whether the frame that begins is drawn. While the app has the game away
    // (away::Dark) nothing it asks the chip to draw is seen, so the frame is
    // let through the stream with its fences, its events and its counts
    // answered and its draws, resolves and swap left out: a game kept running
    // for the others then costs the chip nothing. Settled here, at the end of
    // a frame, so that the renderer is never left with half of one.
    void NoteDarkness()
    {
        // The frame that ended was one that was not drawn.
        if (g.darkFrame) g.darkFrames++;
        const bool dark = away::Dark();
        if (dark == g.darkFrame) return;
        g.darkFrame = dark;
        if (dark)
            LOGI("gpu: the game is away: its frames are not drawn until it is back");
        else
        {
            LOGI("gpu: the game is back: drawn again after %llu frames that were not", (unsigned long long)g.darkFrames);
            g.darkFrames = 0;
        }
    }

    void SampleCountEvent(uint32_t address)
    {
        // Where nothing is drawn nothing is counted: the title is told so, and
        // the renderer, which would open a frame to reset a query in, is not asked.
        if (!Rendering())
        {
            // The begin record is the one with bit 5 of its address set.
            if (address & 0x20) WriteSampleCounts(address, 0);
            else WriteEndRecord(address, 0);
            return;
        }
        // The begin record is the one with bit 5 of its address set.
        if (address & 0x20)
        {
            vk::renderer::BeginOcclusionQuery();
            WriteSampleCounts(address, 0);
            return;
        }
        uint64_t samples = 0;
        if (vk::renderer::EndOcclusionQuery(address, samples)) WriteEndRecord(address, samples);
    }

    // MW2_DUMP_SHADERS=<dir>: every distinct shader's microcode, big-endian as
    // the title holds it, for tools/xenos_shader.py and translate-shader.
    const char* ShaderDumpDirectory()
    {
        static const char* dir = diag::Text("MW2_DUMP_SHADERS");
        return dir;
    }

    // MW2_TRACE_SHADER_LOADS: each distinct shader the stream loads, once --
    // from memory (at its address) or from the packet itself (at 0).
    void TraceShaderLoad(uint32_t type, const std::vector<uint32_t>& code, uint32_t va)
    {
        static const bool traced = diag::Flag("MW2_TRACE_SHADER_LOADS");
        if (!traced || code.empty()) return;
        static std::unordered_set<uint64_t> told;
        const uint64_t hash = vk::renderer::ShaderHash(code.data(), code.size());
        if (told.size() < 20000 && told.insert(hash ^ type).second)
            LOGI("shader load: %s %zu dwords at %08X, %016llX", type ? "pixel" : "vertex", code.size(), va,
                 (unsigned long long)hash);
    }

    // An IM_LOAD or IM_LOAD_IMMEDIATE: `type` 0 is the vertex shader, 1 the
    // pixel. `code` stays where it is until the next load of that kind;
    // `loaded` is the entry of `loads` it is the microcode of, for an IM_LOAD.
    // `noted` is the caller's record of the hash it last brought here: a
    // frame's thousands of loads go round a few hundred shaders, each with
    // a record of its own (State::Loaded), and asking `shadersSeen` at every
    // load was a walk through memory for each (2% of the consumer on an AYN
    // Thor).
    void LoadShader(uint32_t type, const std::vector<uint32_t>& code, uint64_t hash, uint64_t& noted,
                    const State::Loaded* loaded = nullptr)
    {
        if (code.empty()) return;
        type &= 1;
        g.shaderHash[type] = hash;
        g.shader[type] = &code;
        g.loadedNow[type] = loaded;
        if constexpr (!diag::kOn) return;
        if (noted == hash) return;
        noted = hash;
        if (g.shadersSeen.insert(hash).second && ShaderDumpDirectory())
        {
            char path[512];
            std::snprintf(path, sizeof path, "%s/%s_%016llx.ucode", ShaderDumpDirectory(),
                          type ? "pixel" : "vertex", (unsigned long long)hash);
            if (std::FILE* f = std::fopen(path, "wb"))
            {
                for (uint32_t v : code)
                {
                    const uint32_t be = __builtin_bswap32(v);
                    std::fwrite(&be, 4, 1, f);
                }
                std::fclose(f);
            }
        }
    }

    // MW2_TRACE_DRAWS=<n> describes n draw packets in full, after
    // MW2_TRACE_DRAWS_AFTER=<presents>: the opening burst is not representative.
    void TraceDraw(const gpu::DrawInitiator& draw, bool indexed, uint32_t dmaBase,
                   uint32_t dmaSize)
    {
        static const uint64_t limit = diag::Number("MW2_TRACE_DRAWS");
        static const uint64_t after = diag::Number("MW2_TRACE_DRAWS_AFTER");
        static uint64_t traced = 0;
        if (traced >= limit || gpu::FrameCount() < after) return;
        traced++;
        const char* name = gpu::PrimitiveName(draw.PrimitiveType());
        LOGK("draw: %-22s %5u indices, %s, surface %08X colour %08X depth %08X,"
             " program %08X, mode %08X, depthcontrol %08X, mask %08X, shaders %016llX/%016llX",
             name ? name : "unknown primitive", draw.IndexCount(), indexed ? "indexed" : "auto",
             g.registers[gpu::RB_SURFACE_INFO], g.registers[gpu::RB_COLOR_INFO],
             g.registers[gpu::RB_DEPTH_INFO], g.registers[gpu::SQ_PROGRAM_CNTL],
             g.registers[gpu::RB_MODECONTROL], g.registers[gpu::RB_DEPTHCONTROL],
             g.registers[gpu::RB_COLOR_MASK],
             (unsigned long long)g.shaderHash[0], (unsigned long long)g.shaderHash[1]);
        if (indexed)
        {
            const uint32_t count = dmaSize & 0x3FFFFF;   // indices, not bytes
            LOGK("      indices from %08X, %u of them, %u-bit (%u bytes)",
                 dmaBase, count, draw.Index32() ? 32 : 16, count * (draw.Index32() ? 4 : 2));
        }
        LOGK("      vertex index offset %d, held between %08X and %08X",
             gpu::IndexOffset(g.registers), g.registers[gpu::VGT_MIN_VTX_INDX],
             g.registers[gpu::VGT_MAX_VTX_INDX]);
    }

    void ExecuteDraw(Source& s, uint32_t count)
    {
        if (count < 1) return;
        g.idleSinceDraw = false;
        g.drawPackets++;
        const gpu::DrawInitiator draw{ s.Next() };
        WriteRegister(gpu::VGT_DRAW_INITIATOR, draw.value);

        // An auto-indexed draw has the shader compute its own indices.
        uint32_t dmaBase = 0, dmaSize = 0;
        const bool indexed = draw.SourceSelect() == 0;
        if (indexed && count >= 3)
        {
            dmaBase = s.Next();
            dmaSize = s.Next();
        }

        const uint32_t primitive = draw.PrimitiveType();
        const gpu::EdramMode mode = gpu::EdramMode(g.registers[gpu::RB_MODECONTROL] & 0x7);
        CensusDraw(g.registers, primitive, draw.IndexCount(), indexed, mode, g.shaderHash[0], g.shaderHash[1]);
        if (imagepool::CopiesWaiting())
            imagepool::AtDraw(g.registers[gpu::kConstantBaseAlu], g.shaderHash[0]);
        if (DumpingTextures()) DumpBoundTextures(g.registers);

        if (Rendering())
        {
            if (mode == gpu::EdramMode::Copy)
                vk::renderer::Resolve(g.registers);
            else
            {
                vk::renderer::DrawCall call;
                call.primitive = primitive;
                call.indexCount = draw.IndexCount();
                call.indexed = indexed;
                call.index32 = draw.Index32();
                // Physical, as every address the GPU is handed is.
                call.indexAddress = indexed ? kernel::FromPhysical(dmaBase) : 0;
                // The indices are the first memory a draw reads that nothing
                // here has touched since the title wrote it, and waiting for
                // them was most of what copying them cost (5.4% of the
                // consumer on an AYN Thor, of 9.2% in the copy): asked for
                // here, their first lines are on the way while the draw's
                // shaders and targets are found.
                if (call.indexAddress)
                {
                    static const uint32_t most = uint32_t(env::Number("MW2_INDEX_PREFETCH", 512));
                    const uint8_t* indices = guest::Base() + call.indexAddress;
                    const uint32_t bytes = std::min<uint32_t>(call.indexCount * (call.index32 ? 4 : 2), most);
                    for (uint32_t at = 0; at < bytes; at += 64) __builtin_prefetch(indices + at);
                }
                call.vertexCode = g.shader[0] ? g.shader[0]->data() : nullptr;
                call.vertexWords = g.shader[0] ? g.shader[0]->size() : 0;
                call.vertexHash = g.shaderHash[0];
                call.pixelCode = g.shader[1] ? g.shader[1]->data() : nullptr;
                call.pixelWords = g.shader[1] ? g.shader[1]->size() : 0;
                call.pixelHash = g.shaderHash[1];
                g_lastVertexHash.store(call.vertexHash, std::memory_order_relaxed);
                g_lastPixelHash.store(call.pixelHash, std::memory_order_relaxed);
                vk::renderer::Draw(g.registers, call);
            }
        }
        TraceDraw(draw, indexed, dmaBase, dmaSize);
    }

    // Where an indirect buffer is, or nought for a pair of dwords that is not
    // one the title issued. A pair that only reads like an address and a
    // length almost never passes, and running one sends the parse into
    // unrelated memory: every buffer D3D issues is 32-byte aligned and lies
    // in one window of the title's memory from its first dword to its last.
    //
    // Its length says nothing. The packet's field is 20 bits (what the call
    // sites keep of it), and a buffer is as long as the title's D3D made it:
    // 8,176 dwords at most in a run of Modern Warfare 3 and 7,943 in one of
    // Advanced Warfare, under the 16,384 that was the bound here, and 37,759
    // and 65,013 in two titles on older XDKs, where each buffer refused was
    // a frame's world not drawn or an occlusion query never answered. The
    // end of a run says the longest run and the longest refused.
    uint32_t BufferAt(uint32_t physicalAddress, uint32_t sizeDwords)
    {
        if ((physicalAddress & 0x1F) || !sizeDwords) return 0;
        const uint32_t va = kernel::FromPhysical(physicalAddress);
        if (!va) return 0;
        const uint32_t reach = (sizeDwords - 1) * 4;
        return kernel::FromPhysical(physicalAddress + reach) == va + reach ? va : 0;
    }

    void ExecuteIndirect(uint32_t physicalAddress, uint32_t sizeDwords, int depth)
    {
        if (depth > 4 || !sizeDwords) return;
        const uint32_t va = BufferAt(physicalAddress, sizeDwords);
        if (!va)
        {
            g.implausibleBuffers++;
            g.longestRefused = std::max(g.longestRefused, sizeDwords);
            return;
        }
        g.longestBuffer = std::max(g.longestBuffer, sizeDwords);

        Source ib{ va, 0, 0, sizeDwords };
        Execute(ib, depth + 1);
        g.buffers++;
        if (ib.lostStep) g.buffersLostStep++;
    }

    // WAIT_REG_MEM: the command processor stalls until a register or a dword of
    // memory matches. D3D's flip handshake is built on it -- wait for the
    // scratch write-back of the handler it names, raise the interrupt, wait for
    // the handler to clear the request. Waited for as Xenia waits, but not for
    // ever.
    void WaitRegMem(uint32_t info, uint32_t address, uint32_t reference, uint32_t mask)
    {
        constexpr uint32_t kCoherStatusHost = 0x0A31;
        const bool memory = (info & 0x10) != 0;
        const volatile uint32_t* word = nullptr;
        if (memory)
        {
            const uint32_t va = kernel::FromPhysical(address & ~3u);
            if (!va) return;
            word = reinterpret_cast<const volatile uint32_t*>(GuestPtr<uint8_t>(va));
        }
        else if (!g.registers.InRange(address)) return;
        const auto current = [&]() -> uint32_t {
            if (!memory)
            {
                // A coherency request is complete as soon as it is made: nothing
                // caches guest memory ahead of the GPU.
                if (address == kCoherStatusHost)
                    g.registers.Write(address, g.registers[address] & ~0x80000000u);
                return g.registers[address];
            }
            // The guest's bytes as a host dword, then the swap the address' low
            // two bits ask for, as Xenia's GpuSwap does.
            const uint32_t raw = *word;
            switch (address & 3)
            {
            case 1:  return ((raw & 0x00FF00FFu) << 8) | ((raw >> 8) & 0x00FF00FFu);
            case 2:  return __builtin_bswap32(raw);
            case 3:  return (raw << 16) | (raw >> 16);
            default: return raw;
            }
        };
        const auto matches = [&](uint32_t value) {
            value &= mask;
            switch (info & 7)
            {
            case 1:  return value <  reference;
            case 2:  return value <= reference;
            case 3:  return value == reference;
            case 4:  return value != reference;
            case 5:  return value >= reference;
            case 6:  return value >  reference;
            case 7:  return true;
            default: return false;
            }
        };
        g.regMemWaits++;
        if (matches(current())) return;
        // Nobody is there to make it match (SetReplaying).
        if (g.replaying) return;
        g.regMemStalls++;

        const auto began = std::chrono::steady_clock::now();
        const auto waited = [&] { return std::chrono::steady_clock::now() - began; };
        bool matched = false;
        while (Running())
        {
            DeliverOcclusionQueries();
            vk::renderer::Idle();
            std::this_thread::sleep_for(std::chrono::microseconds(50));
            if (matches(current())) { matched = true; break; }
            if (waited() > std::chrono::milliseconds(500)) break;
        }
        const auto micros = std::chrono::duration_cast<std::chrono::microseconds>(waited()).count();
        g.regMemWaitMicros += uint64_t(micros);
        if (matched) return;
        g.regMemTimeouts++;
        static uint32_t told = 0;
        if (told++ < 8)
            LOGW("gpu: gave up after 500 ms waiting for %s %08X & %08X to compare"
                 " (function %u) with %08X; it holds %08X",
                 memory ? "memory" : "register", address, mask, info & 7, reference, current());
    }

    // MW2_TRACE_CC=1: every packet that changes RB_COLORCONTROL in the two frames from
    // MW2_TRACE_CC_AFTER, with the number of draws before it in the frame.
    void TracedColourControl(const char* what, uint32_t before, uint32_t header, int depth)
    {
        if constexpr (diag::kOn)
        {
            static const bool trace = diag::Flag("MW2_TRACE_CC");
            static const uint64_t after = diag::Number("MW2_TRACE_CC_AFTER", 3000);
            if (!trace || !what || g.swapsParsed < after || g.swapsParsed >= after + 2) return;
            const uint32_t now = g.registers[gpu::RB_COLORCONTROL];
            if (now != before)
            {
                std::fprintf(stderr, "cc: frame %llu, %u draws in: %s depth %d header %08X: %08X -> %08X\n",
                             (unsigned long long)g.swapsParsed, g.frameDraws, what, depth, header, before, now);
                std::fflush(stderr);
            }
        }
    }

    // MW2_TRACE_REGS=<from>:<to>: every write to a register below the constant windows made
    // between those draws of the frame MW2_TRACE_CC_AFTER names, as the registers hold it after.
    void TracedRegisters(const char* what, uint32_t first, uint32_t count, int depth)
    {
        if constexpr (diag::kOn)
        {
            static const char* window = diag::Text("MW2_TRACE_REGS");
            static const uint64_t after = diag::Number("MW2_TRACE_CC_AFTER", 3000);
            if (!window || g.swapsParsed != after) return;
            static const uint32_t from = uint32_t(std::strtoul(window, nullptr, 10));
            static const uint32_t to = [&] {
                const char* colon = std::strchr(window, ':');
                return colon ? uint32_t(std::strtoul(colon + 1, nullptr, 10)) : 0u;
            }();
            if (g.frameDraws < from || g.frameDraws >= to) return;
            for (uint32_t i = 0; i < count && first + i < 0x4000; i++)
                std::fprintf(stderr, "reg: draw %u %s depth %d %04X = %08X\n", g.frameDraws, what, depth,
                             first + i, g.registers[first + i]);
            std::fflush(stderr);
        }
    }

    // One test a packet while neither trace is asked for (State::tracing).
    [[gnu::always_inline]] inline void TraceColourControl(const char* what, uint32_t before, uint32_t header, int depth)
    {
        if constexpr (diag::kOn)
            if (g.tracing) TracedColourControl(what, before, header, depth);
    }
    [[gnu::always_inline]] inline void TraceRegisters(const char* what, uint32_t first, uint32_t count, int depth)
    {
        if constexpr (diag::kOn)
            if (g.tracing) TracedRegisters(what, first, count, depth);
    }

    // A type-3 packet. `count` is its payload in dwords.
    void ExecuteType3(Source& s, uint32_t header, uint32_t count, int depth)
    {
        const uint32_t opcode = (header >> 8) & 0x7F;
        g.opcodeCount[opcode]++;
        g_currentOpcode.store(opcode, std::memory_order_relaxed);
        g_currentOpcodeName.store(kOpcodeNames[opcode], std::memory_order_relaxed);
        g_currentDepth.store(uint32_t(depth), std::memory_order_relaxed);

        if (!kKnownOpcodes[opcode])
        {
            if (g.unknownOpcodes++ < 32)
                LOGW("pm4: unknown type-3 opcode 0x%02X, %u dwords (header %08X) at %08X (depth %d)",
                     opcode, count, header, s.AddressOf(s.index - 1), depth);
            s.Skip(count);
            return;
        }

        // A predicated packet (bit 0) runs only when the bin select and the bin
        // mask share a bit, and a predicated swap never does -- as Xenia has it.
        if (header & 1)
        {
            if (!(g.binSelect & g.binMask) || opcode == PM4_XE_SWAP)
            {
                g.predicatedSkipped++;
                s.Skip(count);
                return;
            }
            g.predicatedRun++;
        }

        // What a handler consumed is measured rather than declared: one that read
        // past its own packet would shift everything after it.
        const uint32_t before = s.remaining;
        // Where this packet ends in its buffer, for a look-ahead begun from
        // inside it (a draw's, LookAhead).
        g.levels[depth].packetEnd = before - count;
        g.levelCount = uint32_t(depth) + 1;
        const uint32_t colourControlBefore = g.registers[gpu::RB_COLORCONTROL];
        switch (opcode)
        {
        case PM4_INDIRECT_BUFFER:
        case PM4_INDIRECT_BUFFER_PFD:
        {
            if (count < 2) break;
            const uint32_t address = s.Next();
            const uint32_t size    = s.Next() & 0xFFFFF;
            ExecuteIndirect(address, size, depth);
            break;
        }

        case PM4_MEM_WRITE:
        {
            // { address, value... } -- the address' low bits are flags.
            const uint32_t address = s.Next();
            for (uint32_t i = 1; i < count; i++)
                WritePhysical(address + (i - 1) * 4, s.Next());
            break;
        }

        case PM4_EVENT_WRITE_SHD:
        {
            // { initiator, address, value }. Bit 31 of the initiator asks for the
            // GPU's clock instead of the value, which is the timebase's, as
            // Xenia writes it; MW2 has not been seen to ask.
            if (count < 3) break;
            const uint32_t initiator = s.Next();
            const uint32_t address   = s.Next();
            const uint32_t value     = s.Next();
            // An end-of-pipe event: its write lands once the draws before it
            // have run -- which is how D3D's fence, the arena's progress
            // report, tells the title they are done.
            vk::renderer::BeforeCompletion();
            if (ArenaProgress(address, value)) break;
            WritePhysical(address, (initiator >> 31) ? uint32_t(PPC_QueryTimebase()) : value);
            break;
        }

        case PM4_EVENT_WRITE_CFL:
        {
            // { initiator, address, value }, end of pipe as EVENT_WRITE_SHD.
            if (count < 3) break;
            vk::renderer::BeforeCompletion();
            s.Next();
            const uint32_t address = s.Next();
            WritePhysical(address, s.Next());
            break;
        }

        case PM4_EVENT_WRITE_ZPD:
            // Unlike the other event writes this one carries only the event
            // initiator: the record's address is a register.
            if (count < 1) break;
            s.Next();
            SampleCountEvent(g.registers[gpu::RB_SAMPLE_COUNT_ADDR]);
            break;

        case PM4_XE_SWAP:
            // The swap packet VdSwap writes into the present segment: the end of
            // a frame as the command processor meets it.
            // Its dwords: a signature, the front buffer, its width and height.
            if (count >= 2)
            {
                s.Next();
                const uint32_t frontBuffer = s.Next();
                if (Rendering()) vk::renderer::Swap(frontBuffer, WriteEndRecord);
            }
            NoteDarkness();
            g.swapsParsed++;
            // Start-up is long over by the 1200th frame: the title's main
            // thread to its own cores from here (platform::PlaceMainThread).
            if (g.swapsParsed == 1200) platform::PlaceMainThread();
            pacing::Note(pacing::kSwap);
            NoteFrameCost();
            CensusSwap();
            if (imagepool::CopiesWaiting()) imagepool::AtFrameEnd(g.swapsParsed);
            break;

        case PM4_SET_BIN_MASK_LO:
        case PM4_SET_BIN_MASK_HI:
        case PM4_SET_BIN_SELECT_LO:
        case PM4_SET_BIN_SELECT_HI:
        {
            // Half of the 64-bit bin mask or select that predicated packets are
            // tested against.
            if (count < 1) break;
            const uint64_t value = s.Next();
            uint64_t& target = (opcode == PM4_SET_BIN_MASK_LO || opcode == PM4_SET_BIN_MASK_HI)
                             ? g.binMask : g.binSelect;
            if (opcode == PM4_SET_BIN_MASK_LO || opcode == PM4_SET_BIN_SELECT_LO)
                target = (target & 0xFFFFFFFF00000000ull) | value;
            else
                target = (target & 0xFFFFFFFFull) | (value << 32);
            break;
        }

        case PM4_SET_BIN_MASK:
        case PM4_SET_BIN_SELECT:
        {
            // { high, low }
            if (count < 2) break;
            const uint64_t high = s.Next();
            const uint64_t low  = s.Next();
            (opcode == PM4_SET_BIN_MASK ? g.binMask : g.binSelect) = (high << 32) | low;
            break;
        }

        case PM4_IM_LOAD_IMMEDIATE:
        {
            // { type, start<<16 | size, microcode... }
            if (count < 2) break;
            const uint32_t type      = s.Next();
            const uint32_t startSize = s.Next();
            std::vector<uint32_t> code;
            code.reserve(count - 2);
            for (uint32_t i = 2; i < count; i++) code.push_back(s.Next());
            // The packet states its length twice, and a real one agrees with itself.
            if ((startSize & 0xFFFF) != count - 2) { g.shaderLoadsRefused++; break; }
            TraceShaderLoad(type & 1, code, 0);
            std::vector<uint32_t>& kept = g.immediate[type & 1];
            kept = std::move(code);
            LoadShader(type, kept, vk::renderer::ShaderHash(kept.data(), kept.size()), g.immediateNoted[type & 1]);
            break;
        }

        case PM4_IM_LOAD:
        {
            // { address|type, start<<16 | size }: the microcode is in memory; the
            // address' low two bits select vertex or pixel.
            if (count < 2) break;
            const uint32_t addressType = s.Next();
            const uint32_t startSize   = s.Next();
            const uint32_t va = kernel::FromPhysical(addressType & ~3u);
            const uint32_t sizeDwords = startSize & 0xFFFF;
            if (!va || !sizeDwords || sizeDwords > (64u << 10)) break;
            const uint32_t physical = addressType & ~3u;
            const uint64_t key = uint64_t(physical) << 17 | uint64_t(sizeDwords) << 1 | (addressType & 1);
            auto& recent = g.recentLoads[(key * 0x9E3779B97F4A7C15ull) >> 53];
            if (recent.key != key) recent = { key, &g.loads[key] };
            State::Loaded& loaded = *recent.loaded;
            const bool watched = va == guest::kPhysicalBase + physical && gpu::watch::Enabled();
            if (!(loaded.stamp && gpu::watch::Unwritten(physical, sizeDwords * 4, loaded.stamp)))
            {
                // Watched from before it is read, so a write while it is read counts.
                loaded.stamp = watched ? gpu::watch::Track(physical, sizeDwords * 4,
                                                           vk::renderer::CompletedSubmission, g.swapsParsed)
                                       : 0;
                loaded.code.resize(sizeDwords);
                for (uint32_t i = 0; i < sizeDwords; i++) loaded.code[i] = *GuestPtr<be32>(va + i * 4);
                loaded.hash = vk::renderer::ShaderHash(loaded.code.data(), sizeDwords);
                TraceShaderLoad(addressType & 3u, loaded.code, va);
            }
            LoadShader(addressType & 3u, loaded.code, loaded.hash, loaded.noted, &loaded);
            break;
        }

        case PM4_WAIT_FOR_IDLE:
            // The command processor stops until the GPU has finished everything
            // before. Nothing here runs ahead of the parse to wait for.
            g.idleSinceDraw = true;
            break;

        case PM4_INTERRUPT:
            // { cpu mask }: a command-processor interrupt, once per processor named.
            if (count < 1) break;
            if (g.idleSinceDraw) vk::renderer::BeforeCompletion();
            {
                const uint32_t processors = s.Next();
                if (!g.replaying) RaiseCommandProcessorInterrupt(processors);
            }
            break;

        case PM4_SET_CONSTANT:
        {
            // { offset and type, values... }. The type names a constant window; the
            // offset is an index within it.
            if (count < 1) break;
            const uint32_t offsetType = s.Next();
            const uint32_t index = offsetType & 0x7FF;
            const uint32_t kind  = (offsetType >> 16) & 0xFF;
            if (kind >= 5) break;
            WriteRegisters(kConstantWindows[kind] + index, count - 1, s);
            TraceRegisters("SET_CONSTANT", kConstantWindows[kind] + index, count - 1, depth);
            break;
        }

        case PM4_LOAD_ALU_CONSTANT:
        {
            // { physical address, offset and type, size in dwords }: the same five
            // windows SET_CONSTANT names, filled from memory rather than from the
            // stream, as big-endian dwords.
            if (count < 3) break;
            const uint32_t address    = s.Next() & 0x3FFFFFFF;
            const uint32_t offsetType = s.Next();
            const uint32_t sizeDwords = s.Next() & 0xFFF;
            const uint32_t index = offsetType & 0x7FF;
            const uint32_t kind  = (offsetType >> 16) & 0xFF;
            const uint32_t va = kernel::FromPhysical(address);
            if (kind >= 5 || !va || !sizeDwords) break;
            const uint32_t first = kConstantWindows[kind] + index;
            if (first + sizeDwords > gpu::kRegisterCount)
            {
                for (uint32_t i = 0; i < sizeDwords; i++)
                    WriteRegister(first + i, *GuestPtr<be32>(va + i * 4));
                break;
            }
            g.registers.WriteRun(first, GuestPtr<uint32_t>(va), sizeDwords);
            break;
        }

        // SET_SHADER_CONSTANTS is the same packet under a later number: the
        // D3D9 of Advanced Warfare's XDK writes a draw's constants with it
        // (seventeen dwords, an offset and a matrix), where the earlier
        // titles' never did. Taken as Xenia takes it.
        case PM4_SET_SHADER_CONSTANTS:
        case PM4_SET_CONSTANT2:
        {
            // The offset is already an absolute register.
            if (count < 1) break;
            const uint32_t index = s.Next() & 0xFFFF;
            WriteRegisters(index, count - 1, s);
            break;
        }

        case PM4_DRAW_INDX:
            // { viz query token, draw initiator, [dma base, dma size] }
            if (count < 2) break;
            s.Next();
            ExecuteDraw(s, count - 1);
            break;

        case PM4_DRAW_INDX_2:
            // The same without the viz query token: where MW2's draws come from.
            ExecuteDraw(s, count);
            break;

        case PM4_REG_TO_MEM:
        {
            // { register, address }: copy one register to memory.
            if (count < 2) break;
            const uint32_t reg = s.Next() & 0xFFFF;
            WritePhysical(s.Next(), g.registers[reg]);
            break;
        }

        case PM4_WAIT_REG_MEM:
        {
            // { info, address, reference, mask, poll interval }
            if (count < 5) break;
            const uint32_t info      = s.Next();
            const uint32_t address   = s.Next();
            const uint32_t reference = s.Next();
            const uint32_t mask      = s.Next();
            s.Next();
            WaitRegMem(info, address, reference, mask);
            break;
        }

        case PM4_COND_WRITE:
        {
            // { mode, poll address, reference, mask, write address, value }.
            // Nothing here can fail a poll, so the write is taken.
            if (count < 6) break;
            const uint32_t mode = s.Next();
            s.Skip(3);
            const uint32_t writeAddress = s.Next();
            const uint32_t value        = s.Next();
            if (!(mode & 0x100))    // memory, not register
                WritePhysical(writeAddress, value);
            break;
        }

        default:
            break;
        }
        TraceColourControl(opcode == PM4_INDIRECT_BUFFER || opcode == PM4_INDIRECT_BUFFER_PFD ? nullptr : kOpcodeNames[opcode],
                           colourControlBefore, header, depth);
        if (opcode == PM4_DRAW_INDX || opcode == PM4_DRAW_INDX_2) g.frameDraws++;
        if (opcode == PM4_XE_SWAP) g.frameDraws = 0;
        const uint32_t used = before - s.remaining;
        if (used < count) s.Skip(count - used);
    }

    void Execute(Source& s, int depth)
    {
        g.levels[depth].source = &s;
        while (s.remaining)
        {
            if (++g.batchWork > kBatchWorkLimit)
            {
                if (depth == 0) g.batchesAbandoned++;
                return;
            }
            const uint32_t header = s.Next();
            // A zero dword is filler, not a type-0 packet: reading it as one
            // swallows the dword after it.
            if (header == 0) { g.padding++; continue; }

            const uint32_t type = header >> 30;
            const uint32_t payload = (type == 1) ? 2
                                   : (type == 2) ? 0
                                   : ((header >> 16) & 0x3FFF) + 1;
            if (payload > s.remaining)
            {
                s.lostStep = true;
                static uint32_t shown = 0;
                if (shown++ < 8)
                    LOGW("pm4: a packet at %08X (header %08X) runs past the end of its buffer;"
                         " the rest of the buffer is not read", s.AddressOf(s.index - 1), header);
                return;
            }
            g.typeCount[type]++;
            g.packets++;

            switch (type)
            {
            case 0:
            {
                // A run of registers from a base index, or the same register
                // `count` times when ONE_REG_WRITE is set -- how a FIFO register
                // is fed.
                const uint32_t base = header & 0x7FFF;
                const bool one = (header & 0x8000) != 0;
                const uint32_t colourControlBefore = g.registers[gpu::RB_COLORCONTROL];
                if (!one) WriteRegisters(base, payload, s);
                else
                    for (uint32_t i = 0; i < payload; i++) WriteRegister(base, s.Next());
                TraceColourControl("type 0 run", colourControlBefore, header, depth);
                if (!one) TraceRegisters("type 0 run", base, payload, depth);
                break;
            }
            case 1:
            {
                // Two register indices packed into the header.
                const uint32_t first  = header & 0x7FF;
                const uint32_t second = (header >> 11) & 0x7FF;
                const uint32_t colourControlBefore = g.registers[gpu::RB_COLORCONTROL];
                WriteRegister(first, s.Next());
                WriteRegister(second, s.Next());
                TraceColourControl("type 1 pair", colourControlBefore, header, depth);
                TraceRegisters("type 1", first, 1, depth);
                TraceRegisters("type 1", second, 1, depth);
                break;
            }
            case 2:
                break;
            case 3:
                ExecuteType3(s, header, payload, depth);
                break;
            }
        }
    }

    // ---- the look-ahead (gpu::detail::LookAhead) ------------------------------
    // The stream further on than the consumer is, read and not run: what the
    // title has written up to the ring's write pointer -- the rest of the
    // buffers the consumer is in, then the ring after its batch. Only what
    // names a draw's pipeline is kept of it: the registers below the constant
    // windows, the shaders loaded, the bin mask and select. Each draw it holds
    // is told to the renderer (vk::renderer::Foresee), which has the pipeline
    // of one it has never built compiled now, on every thread it has for
    // that, instead of when the consumer reaches the draw and stands still
    // for it (renderer_pipelines.cpp): a frame that needs forty new pipelines
    // then waits for them side by side, not one after the other.
    //
    // Nothing the stream does is done: no memory is written, no event raised,
    // no wait made. What is read is a guess at what the consumer will ask
    // for; a wrong one costs a pipeline nobody draws with, or leaves a draw
    // to wait as it did before. What is drawn is the consumer's alone.
    struct Ahead
    {
        // Below the constant windows only: the constants are passed over.
        gpu::RegisterFile registers;
        uint64_t binSelect = 0, binMask = 0;
        // A shader as a load further on leaves it: the consumer's entry of
        // `loads` where that holds the microcode (and while it holds the same:
        // the consumer reads an entry again when its pages are written), or
        // microcode read here.
        struct Program
        {
            uint64_t hash = 0;
            const State::Loaded* loaded = nullptr;
            const std::vector<uint32_t>* own = nullptr;
        };
        Program shader[2];
        // The microcode read here, until the consumer's place is read from
        // again: of the loads the consumer has not made (or whose pages have
        // been written since), by their key with their hash, and of the
        // immediate ones.
        std::unordered_map<uint64_t, std::pair<uint64_t, std::vector<uint32_t>>> loads;
        std::deque<std::vector<uint32_t>> immediates;
        // How far along the ring it has read: the index, and the place that
        // does not wrap (State::ringBefore). `valid` once something was read.
        uint32_t ringIndex = 0;
        uint64_t ringAt = 0;
        bool valid = false;
        // The packets read in one call, bounded as a batch's are.
        uint64_t work = 0;
        gpu::detail::LookAheadCounts counts;
    };
    Ahead a;
    constexpr uint64_t kAheadWorkLimit = 1ull << 20;

    void WriteAhead(uint32_t index, uint32_t value)
    {
        if (index < gpu::kConstantBaseAlu) a.registers.Write(index, value);
    }

    void WriteRunAhead(uint32_t first, uint32_t count, Source& s)
    {
        if (first >= gpu::kConstantBaseAlu) { s.Skip(count); return; }
        for (uint32_t i = 0; i < count; i++) WriteAhead(first + i, s.Next());
    }

    // The program an IM_LOAD further on leaves loaded: the consumer's own
    // reading of that microcode where nothing has written its pages since, and
    // otherwise read here, once for each load named.
    Ahead::Program ProgramAhead(uint64_t key, uint32_t va, uint32_t physical, uint32_t sizeDwords)
    {
        if (const auto known = g.loads.find(key); known != g.loads.end())
        {
            const State::Loaded& loaded = known->second;
            if (loaded.stamp && gpu::watch::Unwritten(physical, sizeDwords * 4, loaded.stamp))
                return { loaded.hash, &loaded, nullptr };
        }
        const auto [read, first] = a.loads.try_emplace(key);
        std::vector<uint32_t>& code = read->second.second;
        if (first)
        {
            code.resize(sizeDwords);
            for (uint32_t i = 0; i < sizeDwords; i++) code[i] = *GuestPtr<be32>(va + i * 4);
            read->second.first = vk::renderer::ShaderHash(code.data(), sizeDwords);
        }
        return { read->second.first, nullptr, &code };
    }

    // A draw further on: told to the renderer with the registers as the stream
    // has left them by then, as ExecuteDraw tells it one it makes.
    void DrawAhead(Source& s, uint32_t count)
    {
        if (count < 1) return;
        const gpu::DrawInitiator draw{ s.Next() };
        WriteAhead(gpu::VGT_DRAW_INITIATOR, draw.value);
        const bool indexed = draw.SourceSelect() == 0;
        if (indexed && count >= 3) s.Skip(2);
        a.counts.draws++;
        // A resolve asks for no pipeline of the title's.
        if (gpu::EdramMode(a.registers[gpu::RB_MODECONTROL] & 0x7) == gpu::EdramMode::Copy) return;
        const auto code = [](const Ahead::Program& program) -> const std::vector<uint32_t>* {
            if (program.own) return program.own;
            return program.loaded && program.loaded->hash == program.hash ? &program.loaded->code : nullptr;
        };
        const std::vector<uint32_t>* const vertex = code(a.shader[0]);
        const std::vector<uint32_t>* const pixel = code(a.shader[1]);
        if (!vertex || !pixel || vertex->empty() || pixel->empty()) return;
        vk::renderer::DrawCall call;
        call.primitive = draw.PrimitiveType();
        call.indexCount = draw.IndexCount();
        call.indexed = indexed;
        call.index32 = draw.Index32();
        call.vertexCode = vertex->data();
        call.vertexWords = vertex->size();
        call.vertexHash = a.shader[0].hash;
        call.pixelCode = pixel->data();
        call.pixelWords = pixel->size();
        call.pixelHash = a.shader[1].hash;
        vk::renderer::Foresee(a.registers, call);
    }

    void ReadAhead(Source& s, int depth);

    // A type-3 packet further on, as ExecuteType3 takes one, for what it
    // leaves in the registers, the shaders and the bins.
    void ReadType3Ahead(Source& s, uint32_t header, uint32_t count, int depth)
    {
        const uint32_t opcode = (header >> 8) & 0x7F;
        if (!kKnownOpcodes[opcode] ||
            ((header & 1) && (!(a.binSelect & a.binMask) || opcode == PM4_XE_SWAP)))
        {
            s.Skip(count);
            return;
        }
        const uint32_t before = s.remaining;
        switch (opcode)
        {
        case PM4_INDIRECT_BUFFER:
        case PM4_INDIRECT_BUFFER_PFD:
        {
            if (count < 2) break;
            const uint32_t address = s.Next();
            const uint32_t size    = s.Next() & 0xFFFFF;
            // The buffers ExecuteIndirect runs.
            if (depth > 4 || !size) break;
            const uint32_t va = BufferAt(address, size);
            if (!va) break;
            Source buffer{ va, 0, 0, size };
            ReadAhead(buffer, depth + 1);
            break;
        }

        case PM4_XE_SWAP:
            a.counts.swaps++;
            break;

        case PM4_SET_BIN_MASK_LO:
        case PM4_SET_BIN_MASK_HI:
        case PM4_SET_BIN_SELECT_LO:
        case PM4_SET_BIN_SELECT_HI:
        {
            if (count < 1) break;
            const uint64_t value = s.Next();
            uint64_t& target = (opcode == PM4_SET_BIN_MASK_LO || opcode == PM4_SET_BIN_MASK_HI)
                             ? a.binMask : a.binSelect;
            if (opcode == PM4_SET_BIN_MASK_LO || opcode == PM4_SET_BIN_SELECT_LO)
                target = (target & 0xFFFFFFFF00000000ull) | value;
            else
                target = (target & 0xFFFFFFFFull) | (value << 32);
            break;
        }

        case PM4_SET_BIN_MASK:
        case PM4_SET_BIN_SELECT:
        {
            if (count < 2) break;
            const uint64_t high = s.Next();
            const uint64_t low  = s.Next();
            (opcode == PM4_SET_BIN_MASK ? a.binMask : a.binSelect) = (high << 32) | low;
            break;
        }

        case PM4_IM_LOAD_IMMEDIATE:
        {
            // Refused where its two lengths differ, and no load at all with
            // no microcode, as the consumer has it.
            if (count <= 2) break;
            const uint32_t type      = s.Next() & 1;
            const uint32_t startSize = s.Next();
            if ((startSize & 0xFFFF) != count - 2) break;
            std::vector<uint32_t>& code = a.immediates.emplace_back();
            code.reserve(count - 2);
            for (uint32_t i = 2; i < count; i++) code.push_back(s.Next());
            a.shader[type] = { vk::renderer::ShaderHash(code.data(), code.size()), nullptr, &code };
            break;
        }

        case PM4_IM_LOAD:
        {
            if (count < 2) break;
            const uint32_t addressType = s.Next();
            const uint32_t startSize   = s.Next();
            const uint32_t physical = addressType & ~3u;
            const uint32_t va = kernel::FromPhysical(physical);
            const uint32_t sizeDwords = startSize & 0xFFFF;
            if (!va || !sizeDwords || sizeDwords > (64u << 10)) break;
            const uint64_t key = uint64_t(physical) << 17 | uint64_t(sizeDwords) << 1 | (addressType & 1);
            a.shader[addressType & 1] = ProgramAhead(key, va, physical, sizeDwords);
            break;
        }

        case PM4_SET_CONSTANT:
        {
            if (count < 1) break;
            const uint32_t offsetType = s.Next();
            const uint32_t kind = (offsetType >> 16) & 0xFF;
            if (kind >= 5) break;
            WriteRunAhead(kConstantWindows[kind] + (offsetType & 0x7FF), count - 1, s);
            break;
        }

        case PM4_LOAD_ALU_CONSTANT:
        {
            if (count < 3) break;
            const uint32_t address    = s.Next() & 0x3FFFFFFF;
            const uint32_t offsetType = s.Next();
            const uint32_t sizeDwords = s.Next() & 0xFFF;
            const uint32_t kind = (offsetType >> 16) & 0xFF;
            const uint32_t va = kernel::FromPhysical(address);
            if (kind >= 5 || !va || !sizeDwords) break;
            const uint32_t first = kConstantWindows[kind] + (offsetType & 0x7FF);
            for (uint32_t i = 0; i < sizeDwords && first + i < gpu::kConstantBaseAlu; i++)
                WriteAhead(first + i, *GuestPtr<be32>(va + i * 4));
            break;
        }

        case PM4_SET_SHADER_CONSTANTS:
        case PM4_SET_CONSTANT2:
            if (count < 1) break;
            WriteRunAhead(s.Next() & 0xFFFF, count - 1, s);
            break;

        case PM4_DRAW_INDX:
            if (count < 2) break;
            s.Next();
            DrawAhead(s, count - 1);
            break;

        case PM4_DRAW_INDX_2:
            DrawAhead(s, count);
            break;

        default:
            // A write to memory, an event, a wait, an interrupt: none of
            // them is made, and none changes what a draw's pipeline is.
            break;
        }
        const uint32_t used = before - s.remaining;
        if (used < count) s.Skip(count - used);
    }

    // A buffer further on, packet by packet, as Execute runs one.
    void ReadAhead(Source& s, int depth)
    {
        while (s.remaining)
        {
            if (++a.work > kAheadWorkLimit) return;
            const uint32_t header = s.Next();
            if (header == 0) continue;
            const uint32_t type = header >> 30;
            const uint32_t payload = (type == 1) ? 2
                                   : (type == 2) ? 0
                                   : ((header >> 16) & 0x3FFF) + 1;
            // The consumer reads no more of a buffer whose packet runs past it.
            if (payload > s.remaining) return;
            a.counts.packets++;
            switch (type)
            {
            case 0:
            {
                const uint32_t base = header & 0x7FFF;
                if (!(header & 0x8000)) WriteRunAhead(base, payload, s);
                else
                    for (uint32_t i = 0; i < payload; i++) WriteAhead(base, s.Next());
                break;
            }
            case 1:
                WriteAhead(header & 0x7FF, s.Next());
                WriteAhead((header >> 11) & 0x7FF, s.Next());
                break;
            case 2:
                break;
            case 3:
                ReadType3Ahead(s, header, payload, depth);
                break;
            }
        }
    }

    // From the consumer's own place: its registers, shaders and bins as they
    // are, then the rest of every buffer it is in, the innermost first, each
    // from the end of the packet the consumer is in there.
    void ReadAheadFromHere()
    {
        std::memcpy(a.registers.values, g.registers.values, gpu::kConstantBaseAlu * sizeof(uint32_t));
        a.binSelect = g.binSelect;
        a.binMask = g.binMask;
        a.loads.clear();
        a.immediates.clear();
        for (uint32_t type = 0; type < 2; type++)
        {
            Ahead::Program& program = a.shader[type];
            program = { g.shaderHash[type], g.loadedNow[type], nullptr };
            // An immediate load's microcode is the consumer's until its next
            // one: kept here, since this reading may be carried on after it.
            if (!program.loaded && g.shader[type]) program.own = &a.immediates.emplace_back(*g.shader[type]);
        }
        for (uint32_t level = g.levelCount; level-- > 0;)
        {
            Source rest = *g.levels[level].source;
            if (rest.remaining > g.levels[level].packetEnd) rest.Skip(rest.remaining - g.levels[level].packetEnd);
            ReadAhead(rest, int(level));
        }
        a.ringIndex = (g.batchFirst + g.batchDwords) & g.ringMask;
        a.ringAt = g.ringBefore + g.batchDwords;
        a.valid = true;
    }
}

void gpu::detail::DeliverOcclusionQueries()
{
    vk::renderer::CollectOcclusionQueries(WriteEndRecord);
}

void gpu::detail::ExecuteRing(uint32_t base, uint32_t readIndex, uint32_t mask, uint32_t dwords)
{
    g.batchWork = 0;
    if constexpr (diag::kOn)
    {
        static const bool tracing = diag::Flag("MW2_TRACE_CC") || diag::Text("MW2_TRACE_REGS") != nullptr;
        g.tracing = tracing;
    }
    // Another ring: what the look-ahead read of the last one says nothing of it.
    if (base != g.ringBase || mask != g.ringMask) a.valid = false;
    g.ringBase = base;
    g.ringMask = mask;
    g.batchFirst = readIndex;
    g.batchDwords = dwords;
    Source s{ base, readIndex, mask, dwords };
    Execute(s, 0);
    g.ringBefore += dwords;
    g.levelCount = 0;
}

void gpu::detail::LookAhead(bool fresh)
{
    // Only from inside a packet of the batch, and only where the stream is drawn.
    if (!g.levelCount || !Rendering()) return;
    a.work = 0;
    // The consumer's place along the ring: past the packet of the batch it is in.
    const uint64_t here = g.ringBefore + g.batchDwords - g.levels[0].packetEnd;
    // Asked for at a place a reading had passed: it read this draw and did
    // not name the pipeline the draw then asked for.
    if (fresh && a.valid && here <= a.ringAt) a.counts.passed++;
    const bool begun = fresh || !a.valid || here > a.ringAt;
    if (begun)
    {
        a.counts.readings++;
        ReadAheadFromHere();
    }
    // The ring from where the reading ended to where the title has written since.
    const uint32_t written = uint32_t(*GuestPtr<be32>(kCpRbWptr)) & g.ringMask;
    if (written != a.ringIndex)
    {
        const uint32_t dwords = (written - a.ringIndex) & g.ringMask;
        Source more{ g.ringBase, a.ringIndex, g.ringMask, dwords };
        ReadAhead(more, 0);
        a.ringIndex = written;
        a.ringAt += dwords;
        // Carried on: what a reading begun at an earlier call left unread.
        if (!begun) a.counts.carriedOn++;
    }
    if (a.work > kAheadWorkLimit) a.counts.cutShort++;
}

gpu::detail::LookAheadCounts gpu::detail::LookAheadSoFar() { return a.counts; }

bool gpu::detail::LookAheadReadHere()
{
    return a.valid && g.levelCount && g.ringBefore + g.batchDwords - g.levels[0].packetEnd <= a.ringAt;
}

namespace
{
    constexpr uint32_t kProcessorMagic = 0x54535043;   // "CPST"

    void Put(std::vector<uint8_t>& out, const void* bytes, size_t size)
    {
        const uint8_t* from = static_cast<const uint8_t*>(bytes);
        out.insert(out.end(), from, from + size);
    }
    template <typename T> void Put(std::vector<uint8_t>& out, T value) { Put(out, &value, sizeof value); }

    struct Taking
    {
        const uint8_t* at;
        size_t left;
        bool Take(void* into, size_t size)
        {
            if (size > left) return false;
            std::memcpy(into, at, size);
            at += size;
            left -= size;
            return true;
        }
        template <typename T> bool Take(T& value) { return Take(&value, sizeof value); }
    };
}

void gpu::detail::SaveProcessor(std::vector<uint8_t>& out)
{
    Put(out, kProcessorMagic);
    Put(out, uint32_t(gpu::kRegisterCount));
    Put(out, g.registers.values, sizeof g.registers.values);
    Put(out, g.binSelect);
    Put(out, g.binMask);
    Put(out, uint32_t(g.idleSinceDraw));
    for (uint32_t type = 0; type < 2; type++)
    {
        const std::vector<uint32_t>* code = g.shader[type];
        Put(out, g.shaderHash[type]);
        Put(out, uint32_t(code ? code->size() : 0));
        if (code && !code->empty()) Put(out, code->data(), code->size() * 4);
    }
    std::lock_guard<std::mutex> guard(g.displayLutLock);
    Put(out, uint32_t(g.displayLutReady.load(std::memory_order_relaxed)));
    Put(out, g.displayLut, sizeof g.displayLut);
    Put(out, g.displayLutPending, sizeof g.displayLutPending);
}

bool gpu::detail::RestoreProcessor(const uint8_t* bytes, size_t size)
{
    Taking in{ bytes, size };
    uint32_t magic = 0, count = 0, idle = 0;
    if (!in.Take(magic) || !in.Take(count) || magic != kProcessorMagic || count != gpu::kRegisterCount) return false;
    if (!in.Take(g.registers.values, sizeof g.registers.values)) return false;
    // Every block stamped afresh: nothing kept by a stamp is the file's now.
    const uint64_t stamp = ++g.registers.writes;
    for (uint64_t& block : g.registers.stamps) block = stamp;
    if (!in.Take(g.binSelect) || !in.Take(g.binMask) || !in.Take(idle)) return false;
    g.idleSinceDraw = idle != 0;
    for (uint32_t type = 0; type < 2; type++)
    {
        uint32_t words = 0;
        if (!in.Take(g.shaderHash[type]) || !in.Take(words) || words > (64u << 10)) return false;
        std::vector<uint32_t>& kept = g.immediate[type];
        kept.resize(words);
        if (words && !in.Take(kept.data(), size_t(words) * 4)) return false;
        g.shader[type] = words ? &kept : nullptr;
        // The file's microcode is no entry of `loads` (the look-ahead's).
        g.loadedNow[type] = nullptr;
    }
    uint32_t ready = 0;
    std::lock_guard<std::mutex> guard(g.displayLutLock);
    if (!in.Take(ready) || !in.Take(g.displayLut, sizeof g.displayLut) ||
        !in.Take(g.displayLutPending, sizeof g.displayLutPending))
        return false;
    g.displayLutReady.store(ready != 0, std::memory_order_release);
    return true;
}

void gpu::detail::SetReplaying(bool on) { g.replaying = on; }
uint64_t gpu::detail::SwapsParsed() { return g.swapsParsed; }
uint64_t gpu::detail::DrawPackets() { return g.drawPackets; }

uint32_t gpu::detail::RegisterOrAperture(uint32_t index)
{
    if (const uint32_t v = g.registers[index]) return v;
    return *GuestPtr<be32>(kRegisterAperture + index * 4);
}

gpu::detail::OpcodeStatus gpu::detail::CurrentOpcodeStatus()
{
    OpcodeStatus status{};
    status.opcode = g_currentOpcode.load(std::memory_order_relaxed);
    status.name = g_currentOpcodeName.load(std::memory_order_relaxed);
    status.depth = g_currentDepth.load(std::memory_order_relaxed);
    status.batchWork = g.batchWork;
    status.lastVertexHash = g_lastVertexHash.load(std::memory_order_relaxed);
    status.lastPixelHash = g_lastPixelHash.load(std::memory_order_relaxed);
    return status;
}

const char* gpu::detail::CurrentDrawStage()
{
    return g_currentDrawStage.load(std::memory_order_relaxed);
}

void gpu::detail::SetCurrentDrawStage(const char* stage)
{
    g_currentDrawStage.store(stage, std::memory_order_relaxed);
}

bool gpu::detail::Rendering()
{
    static const bool on = !diag::Text("MW2_RENDER") || diag::Flag("MW2_RENDER");
    return on && !g.darkFrame;
}

void gpu::detail::WritePhysical(uint32_t physicalAddress, uint32_t value)
{
    const uint32_t va = kernel::FromPhysical(physicalAddress & ~3u);
    if (!va) return;
    // The title reads this as soon as it lands. Without a wait for idle, the
    // command processor writes as it meets the packet, ahead of the draws
    // before it, and the title can conclude nothing about them from it.
    if (g.idleSinceDraw) vk::renderer::BeforeCompletion();
    if constexpr (diag::kOn)
        if (const Watch& w = Watched(); va >= w.lo && va < w.hi)
            LOGK("watch: command processor writes %08X = %08X (physical %08X, was %08X)",
             va, value, physicalAddress, uint32_t(*GuestPtr<be32>(va)));
    *GuestPtr<be32>(va) = value;
}

bool gpu::DisplayColourTable(uint32_t out[256])
{
    // Only a ramp the title finished writing. Before the first one is complete
    // the frame is presented untouched.
    if (!g.displayLutReady.load(std::memory_order_acquire)) return false;
    std::lock_guard<std::mutex> guard(g.displayLutLock);
    std::memcpy(out, g.displayLut, sizeof g.displayLut);
    return true;
}

void gpu::detail::ReportCommandProcessor()
{
    if constexpr (!diag::kOn) return;
    LOGI("gpu: %llu packets; %llu of %llu indirect buffers lost step, %llu refused as"
         " implausible, %llu ring batches abandoned; %llu padding dwords, %llu unknown opcodes",
         (unsigned long long)g.packets.load(), (unsigned long long)g.buffersLostStep.load(),
         (unsigned long long)g.buffers.load(), (unsigned long long)g.implausibleBuffers.load(),
         (unsigned long long)g.batchesAbandoned.load(), (unsigned long long)g.padding.load(),
         (unsigned long long)g.unknownOpcodes);
    LOGI("gpu: the longest indirect buffer run was %u dwords, the longest refused %u", g.longestBuffer,
         g.longestRefused);
    LOGI("gpu: %zu distinct shaders loaded, %llu loads refused as inconsistent",
         g.shadersSeen.size(), (unsigned long long)g.shaderLoadsRefused.load());
    LOGI("gpu: predicated packets: %llu run, %llu skipped", (unsigned long long)g.predicatedRun.load(),
         (unsigned long long)g.predicatedSkipped.load());
    if (g.registerWritesOutOfRange)
        LOGI("gpu: %llu register writes out of range",
             (unsigned long long)g.registerWritesOutOfRange.load());
    if (g.regMemWaits)
        LOGI("gpu: %llu WAIT_REG_MEM packets, %llu found unsatisfied (%.1f ms waited in all),"
             " %llu given up on after 500 ms",
             (unsigned long long)g.regMemWaits.load(), (unsigned long long)g.regMemStalls.load(),
             double(g.regMemWaitMicros.load()) / 1000.0, (unsigned long long)g.regMemTimeouts.load());
    LOGI("gpu: %llu swap packets", (unsigned long long)g.swapsParsed);
    const auto bins = [](const uint64_t* n) {
        char line[160];
        std::snprintf(line, sizeof line,
                      "<8 ms %llu, 8-12 %llu, 12-16.7 %llu, 16.7-20 %llu, 20-33 %llu, 33-50 %llu,"
                      " 50+ %llu", (unsigned long long)n[0], (unsigned long long)n[1],
                      (unsigned long long)n[2], (unsigned long long)n[3], (unsigned long long)n[4],
                      (unsigned long long)n[5], (unsigned long long)n[6]);
        return std::string(line);
    };
    LOGI("gpu: frames by the consumer's CPU time, swap to swap: %s", bins(g.frameCpu).c_str());
    LOGI("gpu: frames by wall time, swap to swap: %s", bins(g.frameWall).c_str());
    for (uint32_t t = 0; t < 4; t++)
        if (g.typeCount[t]) LOGI("  type %u: %llu", t, (unsigned long long)g.typeCount[t].load());
    for (uint32_t op = 0; op < 128; op++)
        if (const uint64_t n = g.opcodeCount[op].load())
        {
            const char* name = OpcodeName(op);
            LOGI("  0x%02X %-22s %llu", op, name ? name : "(unknown)", (unsigned long long)n);
        }
}
