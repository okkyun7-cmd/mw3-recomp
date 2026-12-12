#pragma once
// Shared between the files that make up the command processor, and nothing else:
//
//   command_processor.cpp  executes the PM4 stream: registers, packets, draws
//   gpu.cpp                its threads, the interrupts it raises, the public API
//   arena.cpp              D3D9's command-buffer arena and its progress reports
//   census.cpp             what the stream holds, counted, and the dumps
//   d3d_hooks.cpp          the hooks on the title's D3D9
#include <cstddef>
#include <cstdint>
#include <vector>
#include "registers.h"
#include "../diagnostics.h"

namespace gpu::detail
{
    // Registers are plain memory in this address space; the CPU writes some
    // straight through the aperture rather than through the command stream.
    constexpr uint32_t kRegisterAperture = 0x7FC80000u;
    constexpr uint32_t kCpRbWptr         = kRegisterAperture + 0x714u;
    constexpr uint32_t kScratchUmsk      = 0x01DC;
    constexpr uint32_t kScratchAddr      = 0x01DD;
    constexpr uint32_t kScratchReg0      = 0x0578;

    // ---- command_processor.cpp
    // Executes `dwords` of the ring starting at `readIndex`.
    void ExecuteRing(uint32_t base, uint32_t readIndex, uint32_t mask, uint32_t dwords);
    // The look-ahead, from inside a draw on the ring consumer's thread: the
    // stream from the consumer's place to the ring's write pointer is read
    // without being run, and each draw it holds is told to the renderer with
    // the registers as the stream will have left them (vk::renderer::Foresee),
    // so that a pipeline never built is compiled before the consumer reaches
    // its draw. With `fresh` false, a reading the consumer has not yet passed
    // the end of is carried on from there: only what the title has written
    // since is read. `fresh` reads from the consumer's place again, for a draw
    // the last reading did not foresee.
    void LookAhead(bool fresh);
    // What it has read so far, for the report: readings begun at the
    // consumer's place and those carried on along the ring, the packets, draws
    // and swaps in them, the calls that reached the bound on one call's work,
    // and the fresh readings asked for at a place an earlier one had read past
    // (a draw it read whose pipeline it did not name).
    struct LookAheadCounts
    {
        uint64_t readings = 0, carriedOn = 0, packets = 0, draws = 0, swaps = 0, cutShort = 0, passed = 0;
    };
    LookAheadCounts LookAheadSoFar();
    // Whether the consumer is at a place of the stream the look-ahead has
    // read: a draw there that misses a pipeline was read and not named.
    bool LookAheadReadHere();
    // A register the command stream may never have written: then the value the
    // CPU put in the aperture.
    uint32_t RegisterOrAperture(uint32_t index);
    // False under MW2_RENDER=0 and, a frame at a time, while the app has the
    // game away (away::Dark): the stream is executed and counted, nothing drawn.
    bool Rendering();
    void WritePhysical(uint32_t physicalAddress, uint32_t value);
    void ReportCommandProcessor();
    // Writes the records of the occlusion queries the GPU has finished counting.
    void DeliverOcclusionQueries();
    // For a recorded command stream (stream.h). What the command processor
    // carries from one packet to the next -- the register file, the shaders
    // loaded, the bin select and mask, the display's colour table -- as a
    // recording keeps it for a replay to start from.
    void SaveProcessor(std::vector<uint8_t>& out);
    bool RestoreProcessor(const uint8_t* bytes, size_t size);
    // A replay has no title to answer a WAIT_REG_MEM or to take an interrupt:
    // the one is not waited for and the other not raised.
    void SetReplaying(bool on);
    // Swap and draw packets executed so far.
    uint64_t SwapsParsed();
    uint64_t DrawPackets();

    // ---- gpu.cpp
    bool Running();
    // PM4_INTERRUPT: runs the title's graphics interrupt callback for the
    // processors in `cpuMask`, which is how D3D's flip handshake reaches it.
    void RaiseCommandProcessorInterrupt(uint32_t cpuMask);
    // Seconds since the GPU started, for the per-second tables and traces.
    double Seconds();
    // The ring's read and write indices, and what the read-pointer write-back holds.
    void RingPosition(uint32_t& read, uint32_t& written, uint32_t& writeBack);

    struct BatchStatus
    {
        bool inBatch;
        uint32_t available;
        uint32_t readIndex;
        uint32_t wptr;
        uint64_t elapsedMs;
        // Of that, how long the consumer stood still for pipelines, the one
        // it stands for now included, and for how many
        // (vk::renderer::StoodForPipelines).
        uint64_t pipelineMs;
        uint64_t pipelines;
    };
    BatchStatus CurrentBatchStatus();

    struct OpcodeStatus
    {
        uint32_t opcode;
        const char* name;
        uint32_t depth;
        uint64_t batchWork;
        uint64_t lastVertexHash;
        uint64_t lastPixelHash;
    };
    OpcodeStatus CurrentOpcodeStatus();

    const char* CurrentDrawStage();
    void SetCurrentDrawStage(const char* stage);

    // ---- arena.cpp
    // An EVENT_WRITE_SHD aimed at the arena's progress block: true when it was
    // one, applied or not.
    bool ArenaProgress(uint32_t address, uint32_t value);

    // ---- census.cpp (diagnostics only)
#if MW2_DIAGNOSTICS
    void CensusDraw(const RegisterFile& r, uint32_t primitive, uint32_t indexCount,
                    bool indexed, EdramMode mode, uint64_t vertexHash, uint64_t pixelHash);
    // At each swap packet the parse meets.
    void CensusSwap();
    // At each present the title makes.
    void CensusPresent();
    // MW2_DUMP_TEXTURES: every distinct texture shape bound, once.
    bool DumpingTextures();
    void DumpBoundTextures(const RegisterFile& r);
    void ReportCensus();
#else
    inline void CensusDraw(const RegisterFile&, uint32_t, uint32_t, bool, EdramMode, uint64_t, uint64_t) {}
    inline void CensusSwap() {}
    inline void CensusPresent() {}
    inline bool DumpingTextures() { return false; }
    inline void DumpBoundTextures(const RegisterFile&) {}
    inline void ReportCensus() {}
#endif

    // ---- d3d_hooks.cpp
    // Recordings D3D9 could not have walked to the end of.
    void ReportD3DHooks();
}
