#pragma once
// The renderer's state and the functions its parts share. Internal to the
// renderer_*.cpp files; everyone else goes through renderer.h.
//
//   renderer.cpp              the state, start-up and shutdown
//   renderer_draw.cpp         a draw: targets, state, bindings, the command
//   renderer_targets.cpp      EDRAM surfaces as images, passes, framebuffers, clears
//   renderer_resolve.cpp      resolves: to a texture, or the frame to the window
//   renderer_scene.cpp        the scene drawn smaller while the graphics chip is late
//   renderer_frame.cpp        command buffers, submission, frame slots, queries
//   renderer_arena.cpp        what a draw reads copied into the frame arena
//   renderer_pipelines.cpp    shaders, pipelines and the shader cache
//   renderer_libraries.cpp    shaders compiled at load as pipeline libraries, and linking
//   renderer_diagnostics.cpp  the switches that look at a frame, and the report
#include "renderer.h"
#include "../../diagnostics.h"
#include "bindings.h"
#include "texture_cache.h"
#include "pipeline.h"
#include "recorder.h"
#include "shader_build.h"
#include "shader_translator.h"
#include "util.h"
#include "../registers.h"
#include "../texture.h"
#include "../../scene_share.h"
#include "../../adaptive.h"
#include "../../env.h"
#include "../../stutters.h"
#include "../../words_hash.h"
#include "../../shadow_resolution.h"

#include <atomic>
#include <chrono>
#include <iterator>
#include <map>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <vulkan/vulkan.h>

namespace vk::renderer::detail
{
    // Per frame, reset at the resolve. A frame that runs out goes black from
    // the point it ran out, which reads as a shading bug.
    constexpr uint32_t kArenaWanted = 512u << 20;
    constexpr uint32_t kArenaLeast  = 32u << 20;

    // Split, because the total only says a frame ran out of room, not on what.
    enum ArenaKind { kArenaConstants, kArenaVertices, kArenaIndices, kArenaTables, kArenaKinds };
    constexpr const char* kArenaNames[kArenaKinds] = { "constants", "vertex data", "indices",
                                                       "draw tables" };
    // The chunks of a slot's share the index and draw table streams are handed
    // out from (State::Stream): 262,144 indices and 8,192 table entries. A
    // run of merged draws ends where a chunk does, so a chunk is many runs.
    constexpr uint32_t kIndexChunk = 1u << 20;
    constexpr uint32_t kTableChunk = 64u << 10;
    // MW2_DEBUG_INDEX_CHUNK=<KB>, in a build with diagnostics: the index
    // stream's chunk, 16 to 1,024 KB, in place of kIndexChunk. A smaller one
    // cuts the runs of merged draws in two that many times more often: for
    // telling what a driver makes of a draw sent nothing since the draw
    // before it (bind_state.h, "Every hardware draw").
    uint32_t IndexChunk();
    // MW2_DEBUG_CUT_RUNS=<n>, in a build with diagnostics: every nth draw
    // that would go into the hardware draw before it begins one of its own
    // instead, sent nothing, as the draw after a chunk's end does -- with no
    // chunk ended. 0 for none.
    uint32_t CutRuns();
    // The most entries one draw table has: an index names its entry above
    // its low kTableIndexBits (bindings.h), and stays below 2^31 with this
    // many.
    constexpr uint32_t kMostTableEntries = 1u << (31 - bindings::kTableIndexBits);
    // Four rather than two: the window shows every frame, a blank each, and
    // each image is kept intact until the window has copied it out. Four let
    // the renderer run up to three frames ahead of the screen before it waits.
    constexpr uint32_t kPresentImages = 4;
    // How many submissions the GPU may be holding while the CPU records the
    // next; a frame is about six. Each needs its own share of the arena, and a
    // heavy MP submission copies 87 MB into it: at six slots the shares
    // overflowed and draws were dropped, at three they never do.
    constexpr uint32_t kFrameSlots = 3;
    // Command buffers made for a slot at the start, and again each time a
    // submission needs more segments than it has: a frame has about twenty.
    constexpr uint32_t kSegmentBuffers = 32;
    static_assert(kFrameSlots <= vk::textures::kUploadSlots, "a slot's uploads need a slot too");
    // The title's own occlusion queries. One of the title's brackets takes as
    // many of these as it covers render passes, because a Vulkan query has to
    // begin and end inside one of those, and their counts are summed. The pool
    // is a ring, so brackets whose counts are not in yet keep theirs.
    constexpr uint32_t kMaxGuestQueries = 64;
    constexpr uint32_t kGuestQueryRing = 4 * kMaxGuestQueries;

    // A tile of EDRAM is one surface however the title declares it, so the key
    // holds the host format: 8_8_8_8 and its gamma twin are one image, which is
    // what a title relies on when it resolves a pass it drew under the other name.
    //
    // And the scale the image is drawn at (PassScale): a shadow map's pass
    // draws its colour surface at the shadow maps' scale, and another pass
    // with a colour surface at the same tile and pitch -- the half-size
    // particles share the spots' -- at the frame's, each into its own image.
    // Nothing reads one pass's colour through the other's.
    struct TargetKey
    {
        uint32_t baseTile = 0, pitch = 0, format = 0, samples = 0;
        bool depth = false;
        uint32_t scale = 0;
        auto operator<=>(const TargetKey&) const = default;
    };

    // Everything about a pipeline: the two shaders, the formats of the targets
    // they draw into (dynamic rendering: there is no render pass object), and
    // the fixed-function register bits they are drawn with.
    struct PipelineKey
    {
        uint64_t vertexShader = 0, pixelShader = 0;
        uint32_t colourFormat = 0, depthFormat = 0;
        uint32_t topology = 0;
        uint32_t blendControl = 0;
        uint32_t colourMask = 0;
        uint32_t samples = 1;   // the render pass's, so the rasteriser matches it
        uint32_t depthControl = 0; // for legacy mode where depth/stencil is static
        uint32_t modeCntl = 0;     // for legacy mode where cull/frontface is static
        auto operator<=>(const PipelineKey&) const = default;
    };

    // A rendering instance's beginning, as the recorder makes it: the two
    // attachments' views, the area, and where there is no dynamic rendering
    // the render pass and framebuffer. Kept by value, so the instance can be
    // begun again after a segment boundary closed it (ResumeRendering).
    struct PassBegin
    {
        VkImageView colour = VK_NULL_HANDLE, depth = VK_NULL_HANDLE;
        VkExtent2D area{};
        VkRenderPass legacyPass = VK_NULL_HANDLE;
        VkFramebuffer legacyFramebuffer = VK_NULL_HANDLE;
        void operator()(VkCommandBuffer command) const;
    };

    struct Target
    {
        VkImage image = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        VkFormat format = VK_FORMAT_UNDEFINED;
        uint32_t guestFormat = 0;   // for the report
        uint32_t width = 0, height = 0;
        bool depth = false;
        uint32_t scale = 1;         // how many times the title's size the image is, each way
        // The console's 2x and 4x surfaces are drawn with that many samples
        // here. A multisampled image can be neither blitted, copied nor
        // sampled, so every read of one is a resolve: straight into the copy
        // the title asked for, or -- for a dump, or a depth copy landing lower
        // in its surface than the rectangle sits -- into a single-sampled twin
        // the same size, made on first use.
        VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT;
        VkImage singleImage = VK_NULL_HANDLE;
        VkDeviceMemory singleMemory = VK_NULL_HANDLE;
        VkImageView singleView = VK_NULL_HANDLE;
        // A surface nothing presents looks exactly like a surface nothing draws into.
        uint64_t draws = 0, presented = 0;
        // Colour draws this frame; a multisampled target with any is the world pass.
        uint64_t colourDrawsThisFrame = 0;
        // How many presented frames drew colour into this target at all. A
        // surface the title fills every frame and one it fills every third
        // are the same total and a different picture.
        uint64_t framesWithColour = 0;
        // A depth target holding what the EDRAM clear leaves, zero, in every
        // sample: no instance has been opened on it since it was cleared.
        bool depthEmpty = false;
        // The lowest row a resolve has asked of it, which may be below what
        // it has: a draw whose scissor names no height grows it that far.
        uint32_t rowsRead = 0;
        // The frame that clear happened in, for the pass trace.
        uint64_t depthClearedIn = UINT64_MAX;
        // A surface of the scene's (renderer_scene.cpp): the part of it, from
        // its first pixel, its contents were last drawn in, which is what a
        // resolve stretches over the title's rectangle. 0 for any other.
        uint32_t drawnWidth = 0, drawnHeight = 0;
        // Whether the device stretches an image of this format into another
        // (a blit, filtered for colour), which a resolve out of a scene's
        // surface drawn smaller is.
        bool stretches = false;
        // Tight passes (State::tightPasses), a colour target's, in the
        // image's pixels from its first: how far across and down the draws
        // of this frame have reached (`usedFrame`), how far those of the
        // last frame with any did, and the furthest any draw but a clearing
        // rectangle ever has. A rendering instance loads and stores that
        // part of its attachments rather than all of them.
        uint32_t usedWidth = 0, usedHeight = 0, usedLastWidth = 0, usedLastHeight = 0;
        uint64_t usedFrame = UINT64_MAX;
        uint32_t liveHeight = 0;
        bool tightSaid = false;     // the log has said so of this target once
    };

    struct Shader
    {
        shader::Translation translation;
        VkShaderModule module = VK_NULL_HANDLE;
        // The shader compiled on its own, as a pipeline library for its stage
        // (renderer_libraries.cpp); null on a device without them.
        VkPipeline library = VK_NULL_HANDLE;
        shader::Type type = shader::Type::Vertex;
        std::vector<uint32_t> code;     // kept so the shader cache can be written
        // Of a pixel program as the title loads it: the slots a draw was
        // seen to bind a copy in that is read back through the console's
        // gamma curve (State::readBackSlots). Its draws are made with the same
        // microcode built to undo the curve in them
        // (bindings::ReadBackProgram). The consumer's thread only.
        uint32_t readBack = 0;
        // A pixel program built with the generated parameter ahead of any
        // draw with it (ShaderAhead, for a pipeline of the level's list):
        // the temporary, until the first draw that asks for it has the
        // program without it superseded as a draw's own build of it does
        // (ShaderFor, Supersede); shader::kNoParamGen otherwise. Under
        // the shaders' lock.
        uint32_t paramGenAhead = shader::kNoParamGen;
    };

    // What a pipeline's output stage is built from: the blend, the write mask,
    // and the targets' formats and sample count.
    struct OutputKey
    {
        uint32_t blendControl = 0, colourMask = 0;
        uint32_t colourFormat = 0, depthFormat = 0, samples = 1;
        auto operator<=>(const OutputKey&) const = default;
    };

    struct RenderPassKey
    {
        VkFormat colourFormat = VK_FORMAT_UNDEFINED;
        VkFormat depthFormat = VK_FORMAT_UNDEFINED;
        VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT;
        auto operator<=>(const RenderPassKey&) const = default;
    };

    struct FramebufferKey
    {
        VkRenderPass pass = VK_NULL_HANDLE;
        VkImageView colourView = VK_NULL_HANDLE;
        VkImageView depthView = VK_NULL_HANDLE;
        uint32_t width = 0;
        uint32_t height = 0;
        auto operator<=>(const FramebufferKey&) const = default;
    };

    // A pipeline a previous run needed, with the formats its render pass was
    // built from, so it can be rebuilt before the title asks for it.
    struct Recorded
    {
        uint64_t vertexShader = 0, pixelShader = 0;
        uint32_t colourFormat = 0, depthFormat = 0;
        uint32_t topology = 0, depthControl = 0, blendControl = 0;
        uint32_t colourMask = 0, modeCntl = 0;
        uint32_t samples = 1;
    };

    // A resolve that is not the frame is the title handing itself a texture:
    // the pixels never go through guest memory here, the destination address
    // names one of these images and a fetch of that address binds it.
    struct Resolved
    {
        VkImage image = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        // The same image seen as sRGB, for a fetch constant that asks the
        // sampler to linearise. A title that keeps a surface gamma-encoded
        // -- MW2 draws the world into 8_8_8_8_GAMMA -- reads it back through
        // a fetch whose component signs say `gamma`, and the hardware undoes
        // the encode on the way into the shader. Without this the post chain
        // encodes once per hop and the quarter-resolution buffers come out
        // gamma-encoded twice, which is a white band along the bottom of the
        // screen wherever the near depth of field blends them in.
        VkImageView gammaView = VK_NULL_HANDLE;
        VkFormat format = VK_FORMAT_UNDEFINED;
        uint32_t width = 0, height = 0;
        uint32_t scale = 1;         // the surface's it was copied out of
        // A depth resolve is sampled through a depth-only view; the title reads
        // the scene's depth as an ordinary texture.
        bool depth = false;
        // For a depth copy out of a multisampled surface, which is resolved
        // into it by a rendering instance: the image is an attachment too,
        // through this view of both aspects.
        VkImageView attachmentView = VK_NULL_HANDLE;
        // The surface the last colour resolve copied out of.
        TargetKey from{};
        // The frame the last resolve landed in this image. The first resolve
        // of a frame may discard what was there; a later one -- the second
        // shadow cascade -- must keep it.
        uint64_t writtenFrame = UINT64_MAX;
        // The same texels as a volume, for a title that fetches the copy as
        // one (MakeResolveVolume): made once a fetch has said so.
        VkImage volume = VK_NULL_HANDLE;
        VkDeviceMemory volumeMemory = VK_NULL_HANDLE;
        VkImageView volumeView = VK_NULL_HANDLE;
        uint32_t volumeDepth = 0;
    };

    // The size a fetch gave a resolve's copy it reads as a volume.
    struct VolumeShape
    {
        uint32_t width = 0, height = 0, depth = 0;
        auto operator<=>(const VolumeShape&) const = default;
    };

    // One image per guest address was a race as soon as the frames were let
    // to overlap: the composite of frame N samples the image while frame
    // N+1's resolve is already blitting into it, which showed as blue
    // speckle along every high-contrast edge. A copy per frame slot, chosen
    // once a frame -- not once a resolve, because the title resolves each
    // shadow cascade separately into the same destination and the second
    // must not land in a different image from the first.
    struct ResolveRing
    {
        Resolved copies[kFrameSlots];
        uint32_t newest = 0;        // the copy the last resolve wrote
        uint64_t frame = UINT64_MAX;  // and the frame it wrote it in
    };

    // A depth copy and a colour copy at one address are two images, each with
    // its ring. Black Ops III copies its shadow maps out to the memory it
    // copies its colour table and its bloom to later in the frame; one ring
    // for the address made the image again twice a frame, each time waiting
    // for the GPU to finish everything (RetireBeforeDestroy). An address is
    // of a page, so its lowest bit is free to say which.
    inline uint32_t ResolveKey(uint32_t address, bool depth) { return address | (depth ? 1u : 0u); }

    // The surface each resolve destination is the start of, as
    // RB_COPY_DEST_PITCH describes it. A resolve whose address falls inside
    // one of these is writing part of that surface, not a surface of its own.
    struct ResolveSurface { uint32_t bytes = 0, rowBytes = 0; uint64_t frame = 0; };

    struct State
    {
        bool ready = false;
        VkDevice device = VK_NULL_HANDLE;
        VkPhysicalDevice physical = VK_NULL_HANDLE;
        VkQueue queue = VK_NULL_HANDLE;
        VkPhysicalDeviceMemoryProperties memory{};
        uint32_t uniformAlignment = 256;
        VkFormat depthFormat = VK_FORMAT_UNDEFINED;
        // Whether the console's multisampled surfaces are drawn multisampled
        // (MW2_NO_MSAA=1 turns it off), and the counts the device offers for
        // colour, depth and stencil alike.
        bool msaa = false;
        VkSampleCountFlags sampleCounts = VK_SAMPLE_COUNT_1_BIT;
        // Whether a depth resolve may leave the stencil beside it unresolved
        // (independentResolveNone): it stays attached, kept, and costs nothing.
        bool stencilUnresolved = false;
        // A rendering instance covers the part of its targets the draws
        // reach instead of all of them (renderer_targets.cpp, BeginRendering):
        // a tile-based GPU loads and stores every tile of the area, drawn
        // into or not. A Mali's default; MW2_TIGHT_PASSES=1 or 0 says.
        bool tightPasses = false;
        bool smallMaliFrame = false;  // the 960x540 CoD4 campaign configuration
        // CoD4's 960-wide frame passes need no depth/stencil attachment for
        // draws that neither use nor update it. Zero keeps the old path.
        uint32_t maliFramePitch = 0;
        // A pixel program drawn with the alpha test off is the one built
        // without it (bindings::UntestedProgram): no discard, so the depth
        // is tested and written before the program runs and hidden pixels
        // are not shaded. Off unless MW2_UNTESTED_PROGRAMS=1, a Mali
        // included (renderer.cpp).
        bool untestedPrograms = false;
        // The pipelines the title's levels are known to be drawn with
        // (known_pipelines.h) are compiled as its loader hands over their
        // programs. On by default on the classes of device the lists were
        // measured on (renderer.cpp); MW2_KNOWN_PIPELINES=0|1 says.
        bool knownPipelines = false;
        // And of them the ones the lists' runs drew only with the sun's
        // shadows on, where the shadows may come on in this run
        // (vk::known::ShadowEntries).
        bool knownShadows = false;
        // A pixel program drawn where the title asks for the generated
        // parameter and reads its temporary is the one built with it
        // (bindings::ParamGenProgram). On unless MW2_NO_PARAM_GEN=1.
        bool paramGen = true;
        // A draw that writes no colour stays in the open instance where its
        // depth surface is that instance's (renderer_draw.cpp), by the key
        // of the colour surface open. A Mali's default;
        // MW2_DEPTH_ONLY_STAYS=1 or 0 says.
        bool depthOnlyStays = false;
        // The frame reaches the image the window is shown through the
        // display's colour table in one rendering instance
        // (vk::display::Draw), not a copy and a compute pass over it: the
        // default on a Mali and an Adreno, MW2_FRAME_DRAWN=0|1 for any chip.
        bool frameDrawn = false;
        // A draw's vertex index offset is added to its vertices (DrawIndexOffset):
        // the title's T_INDEX_OFFSET (title.h), MW2_INDEX_OFFSET=0|1 for any
        // title (renderer.cpp).
        bool indexOffset = false;
        // A draw that binds another pipeline sets the depth and stencil
        // tests, the stencil reference and masks, culling and the depth bias
        // again (bind_state.h): a Mali-G57's driver did not keep them across
        // a bind. A Mali's alone; MW2_STATE_AFTER_BIND=0 turns it off there.
        bool stateAfterBind = false;
        // The stages a barrier names for what shaders sample (ReadStages):
        // the vertex and the fragment stages, or on a Mali
        // (MW2_FRAGMENT_READS=0|1 for any chip) the fragment stage alone
        // until a vertex program that samples a texture is drawn with. A
        // tiler shades a pass's vertices ahead of the fragments of the pass
        // before, and a barrier that names the vertex stage makes it wait.
        VkPipelineStageFlags readStages =
            VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
        TargetKey currentColourKey;
        // MW2_SCALE: how many times wider and taller than the title's every
        // EDRAM surface and resolve copy is. The title is not told: a Target's
        // and a Resolved's sizes, and every rectangle worked out from the
        // registers, stay the title's, and are multiplied where they are
        // handed to Vulkan (Scaled).
        uint32_t scale = 1;
        // MW2_SHADOW_SCALE: the same for the surfaces the title draws its
        // shadow maps in and their copies, at least `scale` (PassScale).
        uint32_t shadowScale = 1;

        // The console's command processor runs while the title builds the next
        // frame. A slot owns the command buffer it records into, the fence that
        // says when the GPU has finished with it, and its own window of the
        // arena -- so nothing a submitted slot is still reading gets
        // overwritten underneath it.
        struct Slot
        {
            VkCommandPool commands = VK_NULL_HANDLE;
            // One a segment of the submission (vk::textures::EndSegment),
            // made as submissions need more; the first is the frame's start.
            std::vector<VkCommandBuffer> buffers;
            VkFence fence = VK_NULL_HANDLE;
            uint32_t arenaBase = 0;
            // Set 2 for this slot: the arena from arenaBase on, so a draw's
            // arena offsets are relative to its slot and each slot alone has to
            // be within one storage buffer's reach, not all of them together.
            VkDescriptorSet memorySet = VK_NULL_HANDLE;
            // The slot's share as texels of four floats and of four dwords,
            // for the vertex shaders (bindings::kArenaTexels,
            // kArenaTexelWords); null where they read the storage buffer alone.
            VkBufferView arenaTexels = VK_NULL_HANDLE, arenaTexelWords = VK_NULL_HANDLE;
            bool inFlight = false;
            uint64_t serial = 0;   // which submission it holds
            // The recorder's queue just past that submission: until the
            // recorder gets there the fence has not been handed to the queue,
            // and still says what it said about the one before.
            uint64_t queuedAt = 0;
            // Vertex data kept in this slot's share from one of its frames
            // to the next, where there is no shadow of guest memory
            // (renderer_arena.cpp, KeptWindow): ranges of guest physical
            // memory by where they start, each with where it ends, where
            // its copy is, the watch's stamp for its pages, the last frame
            // to draw from it, and the endianness its bytes were exchanged
            // for as they were copied (CopyVertices). `met`: the ranges met
            // once and not copied yet, with the stamp and frame of the
            // meeting. The copies are handed out from the share's end
            // downwards, `keptBytes` of it, the frame's own from its start
            // up. A range another took the place of leaves its own, with
            // its size, in `keptFreed` until the frame is done, and then in
            // `keptSpare`, by place, for the ranges that come. `keptLet`:
            // what the slot lets go of when it next begins a frame.
            //
            // Every vertex fetch of every draw looks its window up here, so
            // the ranges are two rows in the order of their starts, the
            // starts by themselves: a few kilobytes that stay in the
            // processor's nearest cache and are searched there. As trees
            // (std::map) each look-up walked a dozen nodes scattered over
            // the heap, and a window that is not kept walked three of them:
            // 6% of the ring consumer in Team Player on the AYN Thor. `met`
            // is a table with one range in a place: a range another pushes
            // out is met again, a frame later than it would have been.
            struct Kept { uint32_t end, at; uint64_t stamp, frame; uint32_t endian; };
            struct Met { uint32_t from, end; uint64_t stamp, frame; };
            enum class Let : uint8_t { None, Stale, All };
            static constexpr uint32_t kMetRanges = 4096;
            std::vector<uint32_t> keptStarts;
            std::vector<Kept> kept;
            Met met[kMetRanges]{};
            std::map<uint32_t, uint32_t> keptSpare;
            std::vector<std::pair<uint32_t, uint32_t>> keptFreed;
            uint32_t keptBytes = 0;
            Let keptLet = Let::None;
            // Which range the last window from each megabyte was found in
            // or after (KeptWindow), tried before the ranges are searched.
            uint32_t keptHints[16]{};
        };
        Slot slots[kFrameSlots];
        uint32_t slot = kFrameSlots - 1;   // BeginFrame moves on before it records
        // How many times BeginFrame has moved on to a slot: what a slot's
        // arena held is there until it is begun again, kFrameSlots later
        // (State::Drawn).
        uint64_t slotBegins = 0;
        // The current segment's command buffer. Commands go into it through
        // Record, never directly: the recorder thread owns it (recorder.h).
        VkCommandBuffer command = VK_NULL_HANDLE;
        // The submission so far, in the order the queue runs it: each ended
        // segment's uploads (when it had any) and then its draws.
        std::vector<VkCommandBuffer> ended;
        uint32_t segment = 0;          // the current one's index into its slot's buffers
        bool segmentDraws = false;     // a draw has been recorded into it
        uint64_t segments = 0, completions = 0;
        // A segment boundary whose settling is left to the segment's end
        // (CloseSegment): the decision the recorder waits for there, null
        // when none is pending; the buffer the segment's draws go into if it
        // is a split; how many of the slot's decisions the frame has used,
        // and how many boundaries were settled as joins.
        std::atomic<uint32_t>* gate = nullptr;
        VkCommandBuffer gateNext = VK_NULL_HANDLE;
        uint32_t gatesUsed = 0;
        uint64_t segmentsJoined = 0;
        // Separate from the frame's, for work that cannot go inside one: the first
        // transition of a render target out of UNDEFINED, and the dumps.
        VkCommandPool setupCommands = VK_NULL_HANDLE;
        VkCommandBuffer setup = VK_NULL_HANDLE;
        VkFence setupFence = VK_NULL_HANDLE;

        // One host-visible buffer holding everything a draw reads that is not
        // a texture: constant snapshots, vertex data, index buffers.
        VkBuffer arena = VK_NULL_HANDLE;
        VkDeviceMemory arenaMemory = VK_NULL_HANDLE;
        uint8_t* arenaMapped = nullptr;
        uint32_t arenaBytes = 0;       // what the device actually gave us
        // Where the shadow of guest physical memory starts in the same buffer,
        // just past the arena; 0 when there is none.
        uint32_t shadowBase = 0;
        uint64_t completedSerial = 0;   // see NoteCompleted
        uint64_t streamWriteSegments = 0;   // see BeforeStreamWrite
        struct DrawRecord* drawRecord = nullptr;   // the draw being recorded, in a flash hunt
        // The frame rate in play: world frames from the start of play to the
        // last, which leaves the loading screen and the menus out of it. Play
        // starts with the first run of kPlayStreak world frames in a row: a
        // lone world frame on the loading screen started it four seconds of
        // team menu early, and read 54 a second for a game drawing 59.
        static constexpr uint64_t kPlayStreak = 30;
        uint64_t worldFrames = 0, worldStreak = 0;
        std::chrono::steady_clock::time_point firstWorldAt, lastWorldAt, streakFrom;
        uint32_t arenaSlotBytes = 0;   // one slot's share of it
        uint32_t arenaBase = 0;        // where the current slot's share starts
        uint32_t arenaUsed = 0;        // and how much of that share is spent

        // The two streams a merged draw reads (bindings.h): encoded indices,
        // and draw table entries. Each is handed out in order from a chunk
        // of the slot's share, so what consecutive draws put in one lies in
        // a row -- which the arena's own allocations, with every draw's
        // constants and vertex data between them, do not. Bytes, relative to
        // the slot; dropped at the reset.
        struct Stream { uint32_t at = 0, end = 0; };
        Stream indexStream, tableStream;
        // The draw table being filled: where it starts, in dwords, and how
        // many entries draws have taken. Draws go on taking entries of one
        // table whatever state changes between them, until it is full or
        // its chunk is (PlaceInTable).
        uint32_t drawTable = 0, drawTableEntries = 0;
        bool drawTableOpen = false;
        // kMostTableEntries, or fewer where the device's largest index value
        // (maxDrawIndexedIndexValue) is smaller than 2^31.
        uint32_t mostTableEntries = kMostTableEntries;

        // What is already in the arena this frame, so a draw that reads the same
        // thing as the last one does not copy it again. Dropped at the reset.
        struct Cached
        {
            uint64_t stamp = 0, base = 0; uint32_t at = 0; bool valid = false;
            // For a constant window: how many of the 256 the copy actually
            // holds, so a draw needing more than the cached copy covers is not
            // handed it.
            uint32_t count = 0;
        };
        Cached pixelWindow;               // the pixel program's constants
        // The vertex program's constants (bindings.h): where in this slot's
        // arena each block of 16 was copied, at which register stamp, and the
        // table that points at them.
        struct ConstantBlock { uint64_t stamp = 0; uint32_t at = 0; bool valid = false; };
        ConstantBlock constantBlocks[bindings::kConstantFileBlocks];
        Cached constantTable;
        // The table as the next copy of it would be, kept up as blocks are
        // copied: the vec4 index of each of the window's blocks, 0 for none
        // yet.
        uint32_t constantTableWords[bindings::kConstantTableWords]{};
        Cached fetchBlock, booleans, loops;
        uint32_t fetchSubs[3]{};          // what fetchBlock was assembled for
        uint32_t fetchPairs[3]{};         // and which of its pairs it holds
        uint32_t fetchTexels[3]{};        // and which of those it points at a multiple of four dwords
        // The first dword of each fetch pair as the last block written has
        // it, for a draw table entry to hold (bindings::kHeaderWords): the
        // arena is not memory to read it back from.
        uint32_t fetchFirst[bindings::kFetchSlots]{};

        // The title's own occlusion queries. A bracket can outlive a command
        // buffer, so its queries are reset when the title opens it.
        VkQueryPool guestQueries = VK_NULL_HANDLE;
        uint32_t guestQueryFirst = 0;   // the bracket in progress's first query
        uint32_t guestQueryCount = 0;   // and how many of them it has used
        uint32_t guestQueryNext = 0;    // where the next bracket starts in the ring
        // Queries a finished submission left without a count (Read).
        uint64_t guestQueriesUnanswered = 0;
        // The scale of the pass each query in the ring counted in.
        uint8_t guestQueryScale[kGuestQueryRing]{};
        // And the share of the title's pixels that pass drew (the scene drawn
        // smaller): a count is of that many of the title's.
        float guestQueryShare[kGuestQueryRing]{};
        // Brackets submitted whose counts the GPU has not produced yet.
        struct PendingQuery
        {
            uint32_t first = 0, count = 0, tag = 0;
            uint32_t slot = 0;
            uint64_t serial = 0;
            bool read = false;          // counted already, waiting to be handed over
            uint64_t samples = 0;
        };
        std::vector<PendingQuery> pendingQueries;
        uint64_t submissionSerial = 0;
        bool guestCounting = false;     // between the title's two events
        bool guestQueryOpen = false;    // one is open in the current render pass

        VkDescriptorPool descriptors = VK_NULL_HANDLE;

        std::map<TargetKey, Target> targets;
        // The last target EnsureTarget answered for colour and for depth: a
        // draw asks for both, and the same two as the draw before it, nearly
        // always. Forgotten whenever the map loses an entry.
        struct LastTarget { TargetKey key; Target* target = nullptr; };
        LastTarget lastTargets[2];
        std::unordered_map<PipelineKey, VkPipeline, WordsHash> pipelines;
        // The last pipeline EnsurePipeline answered, while no optimised one
        // has replaced an entry since (pipelinesOptimised): draws come in runs
        // with one pipeline, and the key's hash was a few percent of a draw.
        PipelineKey lastPipelineKey{};
        VkPipeline lastPipeline = VK_NULL_HANDLE;
        uint64_t lastPipelineSwaps = 0;
        // The pipelines found lately, by their key, for the draw whose key
        // is not the last one's: good while no pipeline has been replaced
        // by its optimised form since (pipelinesOptimised).
        struct RecentPipeline { PipelineKey key{}; VkPipeline pipeline = VK_NULL_HANDLE; uint64_t swaps = 0; };
        // 1,024 places: with 128 and the five hundred pipelines of Modern
        // Warfare 3's Survival, one change of pipeline in three took the
        // lock and looked the map up.
        static constexpr uint32_t kRecentPipelines = 1024;
        RecentPipeline recentPipelines[kRecentPipelines];
        // MW2_ASYNC_PIPELINES: the pipelines draws are being skipped for
        // while the workers build them (PipelineWhenReady). The consumer's
        // alone.
        struct Awaited
        {
            // Each one, and the frame its first draw was skipped in.
            std::unordered_map<PipelineKey, uint64_t, WordsHash> since;
            // How many pipelines had been published when `since` was last
            // checked against them.
            uint64_t settledAt = 0;
            // The last key answered "not yet" and how many pipelines had
            // been published then: the draws after it with the same key ask
            // nothing more until that number moves.
            PipelineKey lastKey{};
            uint64_t lastPublished = 0;
            bool lastValid = false;
            // The keys of `recorded` below, so that one waited for is not
            // put there twice.
            std::unordered_set<PipelineKey, WordsHash> recorded;
            bool recordedSeeded = false;
            // Those an object on screen was found waiting for, said in the
            // log once each (State::drawn).
            std::unordered_set<PipelineKey, WordsHash> onScreen;
        };
        Awaited awaited;
        // What is left of the time the consumer may stand still for those
        // pipelines (WaitForPipeline), in microseconds, and the frame it
        // was last added to in; full at the first wait.
        struct PipelineWait { uint64_t left = 0, frame = 0; bool begun = false; };
        PipelineWait pipelineWait;
        // MW2_ASYNC_PIPELINES: what each object of the scene was drawn with
        // in this frame and in the one before, by a hash of its indices and
        // output state (renderer_draw.cpp). An object drawn the frame
        // before whose shaders change is drawn with the ones it had until
        // its new pipeline is built, rather than skipped: skipped, it was
        // gone from the screen for those frames.
        //
        // With the shaders go the pixel constants, booleans and loop counts
        // the object was drawn with: where they lie in the arena (from its
        // start, not a slot's), and the frame slot begun then
        // (`slotBegins`), so a stand-in reads them while that slot is not
        // yet written again; and the texture fetch constants of the slots
        // its shaders sampled (`textureMask`, lowest first, six words each
        // from `fetches` in the frame's `fetches`). The title sets a new
        // pair's constants and textures, laid out for it: read by the old
        // pair, the held weapon came out black, and with the old constants
        // but the slots as they are now, a shining cyan.
        //
        // Every such draw is written, and read only by a draw whose
        // pipeline is compiling, a few in a level: so a frame's draws are
        // written one after the other and nothing is looked up as they
        // are. `index` finds a draw of the frame before by its object, the
        // last of them, and is made at the first draw that asks (open
        // addressing; a place holds the draw's number plus one). Kept by
        // object in one table instead, each of the 5,500 draws of a frame
        // of Modern Warfare 2's campaign read and wrote a place of its own
        // in 7.6 MB, on a thread that is busy all the time: 115.1 frames a
        // second on the AYN Thor without the table against 113.5 with it.
        struct Drawn
        {
            uint64_t id = 0;
            const Shader* vertex = nullptr;
            const Shader* pixel = nullptr;
            VkPipeline pipeline = VK_NULL_HANDLE;
            uint64_t slotBegin = 0;
            uint32_t pixelFloats = 0, booleans = 0, loops = 0;
            uint32_t textureMask = 0, fetches = 0;
        };
        struct DrawnFrame
        {
            std::vector<Drawn> draws;
            // The draws' fetch constants: `fetchWords` of them in use. The
            // vector only grows, so a draw writes its words and no others.
            std::vector<uint32_t> fetches;
            uint32_t fetchWords = 0;
            std::vector<uint32_t> index;   // empty until asked for
        };
        DrawnFrame drawn[2];
        uint32_t drawnNow = 0;             // which of the two this frame's draws are written to
        std::unordered_map<uint64_t, Shader> shaders;
        // The pixel programs whose draws were seen to bind a copy that is
        // read back through the console's gamma curve, by their microcode's
        // hash, and in which slots (NoteReadBack; Shader::readBack is this
        // for a shader that is loaded). Under the shaders' lock.
        std::unordered_map<uint64_t, uint32_t> readBackSlots;
        // The usable shaders of each type ShaderFor answered with lately, by
        // their hash: draws come in runs with the same pair, a pass goes
        // round a few dozen pairs, and an entry stays where it is until the
        // map is cleared. With the last one alone remembered, every change
        // of shader took the lock and walked the map; with 64 places and
        // the 670 shaders of Modern Warfare 3's Survival, so did most
        // draws' (3% of the consumer on an AYN Thor).
        static constexpr uint32_t kRecentShaders = 1024;
        struct { uint64_t hash; const Shader* shader; } lastShader[2][kRecentShaders]{};
        // The state-only libraries: the input assembly for each topology, and
        // the output stage for each OutputKey.
        std::map<uint32_t, VkPipeline> inputLibraries;
        std::map<OutputKey, VkPipeline> outputLibraries;
        // Fast-linked pipelines an optimised one has replaced; the GPU may
        // still be drawing with them, so they go at shutdown.
        std::vector<VkPipeline> replacedPipelines;
        uint64_t shadersBuiltAtDraw = 0, pipelinesLinked = 0, pipelinesOptimised = 0;
        std::vector<Recorded> recorded;   // for the shader cache

        // What the command buffer was last told, so a draw that asks for the same
        // thing does not say it again. All of this survives a render pass boundary -- only
        // an incompatible pipeline layout would invalidate the sets, and there
        // is one layout -- so it is reset per command buffer, in BeginFrame.
        struct Bound
        {
            VkPipeline pipeline = VK_NULL_HANDLE;
            // The last draw's record, and where it is: the next draw names the
            // same one when nothing in it differs.
            uint32_t record[bindings::kRecordMostWords]{};
            uint32_t recordWords = 0, recordAt = 0;
            bool recordValid = false;
            VkViewport viewport{};
            VkRect2D scissor{};
            bool viewportValid = false, scissorValid = false;
            float depthBias[2]{};   // constant, slope
            bool depthBiasValid = false;
            uint32_t stencil[2]{};  // RB_STENCILREFMASK for front and back faces
            bool stencilValid = false;
            uint32_t modeCntl = 0;       // PA_SU_SC_MODE_CNTL: culling and winding
            bool facesValid = false;
            uint32_t depthControl = 0;   // RB_DEPTHCONTROL: the depth and stencil tests
            bool depthTestsValid = false;
            VkBuffer indexBuffer = VK_NULL_HANDLE;
            // Where the last draw's indices end in the index buffer, and the
            // draw table they are for: the next draw joins it in one
            // hardware draw when its own start there, for the same table,
            // and it changes no state. UINT32_MAX after a draw nothing may
            // join: one without indices, or whose primitives run on into
            // the next draw's indices (a strip, a fan, a list cut short).
            uint32_t runEnd = UINT32_MAX, runTable = 0;
            // Where the pixel constants set 2 is bound at are in the slot's
            // share, on a device that takes them as a uniform block
            // (bindings::kPixelConstants); UINT32_MAX before a draw has said.
            uint32_t pixelConstants = UINT32_MAX;
        };
        Bound bound;

        bool recording = false;
        // The rendering instance open in the command buffer, by its two
        // attachments; null when none is.
        VkImageView currentColour = VK_NULL_HANDLE, currentDepth = VK_NULL_HANDLE;
        // How that instance was begun, and that the recorder may have closed
        // it at a segment boundary since (CloseSegment): the next draw into
        // it asks for it again (ResumeRendering).
        PassBegin pass;
        bool passUnsure = false;
        // The open pass's size and sample count. Values, not the target: a
        // target that grows is replaced, and a pointer to it would dangle.
        uint32_t currentWidth = 0, currentHeight = 0, currentSamples = 1;
        uint32_t currentScale = 1;
        float currentShare = 1.0f;

        // MW2_SCENE_DYNAMIC (renderer_scene.cpp): the scene drawn in a part
        // of its surfaces while the graphics chip is late with a frame.
        struct Scene
        {
            // The shares of the scene's width and height it is drawn at
            // (runtime/scene_share.h).
            static constexpr uint32_t kLevels = scene_share::kLevels;
            // How many of the shares this run steps through, and which is
            // the first, where the scene starts and the most it is drawn at:
            // the usual ones, and on a Mali the three below (MW2_SCENE_FLOOR
            // and MW2_SCENE_CEILING say; scene_share::Plan).
            uint32_t levels = scene_share::kUsualLevels, top = 0;
            uint32_t usualLevels = scene_share::kUsualLevels;
            bool on = false;
            // MW2_SCENE_SHARE: no stepping, one step, or it and the whole
            // scene in turn every so many frames.
            bool stepping = true;
            uint32_t fixed = 0, turn = 0;
            uint32_t pitch = 0;             // of the scene's surfaces in EDRAM
            uint32_t width = 0, height = 0; // the title's scene
            // What this frame's scene is drawn as, and the step it is of.
            uint32_t drawnWidth = 0, drawnHeight = 0, level = 0;
            // The window being measured: the chip's busy time and the clock
            // at its start, its frames so far, the frames still to pass
            // before one starts, and how many windows in a row had room for
            // the step above.
            uint64_t busyAt = 0;
            std::chrono::steady_clock::time_point startedAt{};
            uint32_t frames = 0, settle = 0, calm = 0;
            uint64_t framesAt[kLevels]{};
        } scene;

        // So a frame is not overwritten while it is on screen.
        VkImage present[kPresentImages]{};
        // The finished frame copied out for the dumps and the flash recorder.
        VkBuffer readBack = VK_NULL_HANDLE;
        VkDeviceMemory readBackMemory = VK_NULL_HANDLE;
        const uint8_t* readBackMapped = nullptr;
        // The scene's luminance copied out for the title to read (Advanced
        // Warfare, renderer_resolve.cpp); how many reached guest memory and
        // how many frames after their resolves, in all.
        VkBuffer luminanceBack = VK_NULL_HANDLE;
        VkDeviceMemory luminanceBackMemory = VK_NULL_HANDLE;
        const uint8_t* luminanceBackMapped = nullptr;
        uint64_t luminanceWrites = 0, luminanceFramesLate = 0;
        VkDeviceMemory presentMemory[kPresentImages]{};
        uint32_t presentIndex = 0;
        // The frame each image last held, which the window must have taken
        // before the image is drawn over.
        uint64_t presentSerial[kPresentImages]{};
        // The present images' size: the title's frame times the scale (Initialise).
        uint32_t presentWidth = 0, presentHeight = 0;

        std::unordered_map<uint32_t, ResolveRing> resolvedTo;
        // The width a fetch gives the texture at a resolve destination, where
        // it is narrower than the surface's pitch: the pitch is the width
        // rounded up to 32 texels, and a fetch normalises its coordinates
        // over its own width. A copy made as wide as the pitch stretches what
        // it holds -- a 960-wide scene's quarter-size buffers are 240 wide in
        // 256-wide surfaces. A copy is made this wide from the resolve after
        // the first fetch.
        std::unordered_map<uint32_t, uint32_t> fetchedWidth;
        // The resolve destinations a draw has fetched as a tiled volume, with
        // the volume's size: the next resolve there fills one as well.
        std::unordered_map<uint32_t, VolumeShape> fetchedVolume;
        uint64_t resolveEpoch = 0;     // moves on at every resolve: resolvedTo may have changed
        // Moves on when a resolve goes to an address none has gone to
        // before (ResolveCopyFor): until it does, a fetch that found no
        // copy at its address finds none.
        uint64_t resolveDestinations = 0;
        // A bit for each 4 KB of the bank a resolve has gone to: a fetch
        // from a page without one has no copy to be looked for.
        uint64_t resolvedPages[(1u << 17) / 64]{};

        // The binding each texture slot got from the last draw that bound it,
        // kept while neither epoch has moved (TexturesFor).
        struct TextureSlot
        {
            uint32_t fetch[6];
            uint64_t id, epoch, resolveEpoch;
            // For a fetch that found no resolve's copy at its address and
            // was answered by the texture cache (`plain`): what
            // vk::textures::NameOf said of the id, and resolveDestinations,
            // then. While both stand the id is still the fetch's when an
            // epoch has moved, and binding it again is vk::textures::Rebind.
            uint64_t destinations;
            uint32_t named;
            uint32_t copyScale;   // the scale of the resolve's copy bound, 0 for none
            bool valid, plain;
            // The fetch is of a copy read back through the console's gamma
            // curve (bindings::PiecewiseReadBack), and what was bound for
            // it: the copy as stored, for a program that undoes the curve
            // in the slot (`piecewise`), or else its sRGB view.
            bool readBack, piecewise;
        };
        TextureSlot textureSlots[vk::textures::kSlots]{};
        // The last answers for any slot, by a hash of the fetch. 1,024
        // places: Modern Warfare 3's Survival draws with a few hundred
        // textures at a time, and with 64 places most answers had been
        // pushed out by another's before they were asked for again -- nine
        // in ten of the lookups a frame made were for that.
        TextureSlot recentTextures[1024]{};
        uint64_t textureSlotsKept = 0, textureSlotsBoundAgain = 0, textureSlotsLookedUp = 0;
        std::map<uint32_t, ResolveSurface> resolveSurfaces;
        std::map<RenderPassKey, VkRenderPass> legacyRenderPasses;
        std::map<FramebufferKey, VkFramebuffer> legacyFramebuffers;

        uint64_t frames = 0, draws = 0, drawsRecorded = 0;
        // Hardware draws of a cutout that writes its depth and sent no tests
        // of its own (bind_state.h, "Every hardware draw"), and the frames
        // that had one.
        uint64_t cutoutsOwed = 0, cutoutsOwedFrames = 0, cutoutsOwedFrame = UINT64_MAX;

        // ---- counted for the report only; kept through Shutdown ----
        uint64_t resolves = 0, submits = 0;
        // What a first run pays that a later one does not.
        // The pipelines' share is added to by the threads that build them.
        uint64_t translateMicroseconds = 0;
        std::atomic<uint64_t> compileMicroseconds{ 0 };
        uint64_t prewarmMicroseconds = 0;
        uint32_t prewarmed = 0, prewarmWanted = 0;
        // MW2_ASYNC_PIPELINES: draws skipped for a pipeline still compiling,
        // how many of them wrote no colour (a shadow caster, the depth
        // prepass: what a frame checker sees go missing), and the longest
        // any pipeline was waited for, in frames.
        uint64_t drawsAwaitingPipelines = 0, depthDrawsAwaitingPipelines = 0, longestPipelineWait = 0;
        // MW2_FRAME_LOG_SHADERS: the pixel shaders the frame log counts the
        // draws of, asked for and recorded, with four pixel constants of the
        // last one asked for: MW2_FRAME_LOG_CONSTANTS's, c0 to c3 unless
        // said (renderer_frame.cpp).
        struct WatchedShader
        {
            uint64_t hash = 0, asked = 0, recorded = 0;
            float constants[16]{};
        };
        static constexpr uint32_t kWatchedShaders = 4;
        WatchedShader watchedShaders[kWatchedShaders];
        uint32_t watchedShaderCount = 0;
        uint32_t watchedConstants[4]{ 0, 1, 2, 3 };
        // Draws made with the shaders their object had the frame before,
        // while the pipeline of their own was built (State::drawn), and
        // draws of such an object skipped all the same: no stand-in fit
        // (NoStandIn), or MW2_STAND_IN=0. Those are what blinks.
        uint64_t drawsAsBefore = 0, onScreenDrawsSkipped = 0;
        // The pipelines the consumer built itself, and how long it stood
        // still for them.
        uint64_t pipelinesAtDraw = 0, pipelineAtDrawMicroseconds = 0;
        // How often it stood still for one a worker was building, how
        // often the pipeline came in that time, and the time.
        uint64_t pipelineWaits = 0, pipelineWaitsMet = 0, pipelineWaitMicroseconds = 0;
        // MW2_MISS_SHARE_PCT (miss_budget.h): the share of a frame's colour
        // draws that may be skipped for a pipeline still compiling before the
        // next waits for its pipeline. 0, where the renderer is not a
        // Mali's (renderer.cpp), is the rule that was: skip them all.
        uint32_t missShare = 0;
        // Whether a draw that is not of the scene is never skipped for a pipeline
        // still compiling while missShare is on (MW2_MISS_UI_WAIT, miss_budget.h).
        bool missUiWaits = true;
        // The colour draws of this frame (`frame`, in g.frames) that asked for
        // a pipeline, and the ones of them skipped for it.
        struct MissBudget { uint64_t frame = ~uint64_t(0), seen = 0, missed = 0; };
        MissBudget missBudget;
        // Pipelines waited for past the share, those that came in time, the
        // time stood still for them, and the draws skipped within the share
        // (a Mali's only: all are 0 elsewhere).
        uint64_t missWaits = 0, missWaitsMet = 0, missWaitMicroseconds = 0, missSkipped = 0;
        // Pipelines not built in miss_budget::kWaitMilliseconds of waiting: skipped from then on.
        std::unordered_set<PipelineKey, WordsHash> missGivenUp;
        // The waits of the run of them going on (those within a second and a
        // half of the last), the end of the last, and whether the player has
        // been told (NoteMissWait).
        uint64_t missRunMicroseconds = 0;
        int64_t missLastWaitUs = 0, missNoticeUs = 0;
        bool missNoticeShown = false;
        // The title's clearing rectangles (renderer_draw.cpp). The colour+depth one last
        // drawn, as the title named it and where it went: the wide half of a pair goes
        // where the half before it did.
        struct ClearHalf
        {
            uint64_t draw = 0;
            uint32_t colourTile = 0, depthTile = 0, format = 0;
            uint32_t pitch = 0, samples = 0;        // as named
            uint32_t usedPitch = 0, usedSamples = 0;
        } clearHalf;
        // The look-ahead (MW2_MISS_LOOKAHEAD=1; off unless asked):
        // a draw that finds its pipeline not built has the command stream
        // read on from there (gpu::detail::LookAhead), and the pipelines the
        // draws it holds will ask for are given to the workers at once
        // (vk::renderer::Foresee), so that a frame which needs forty of them
        // has them built side by side while it stands still for the first.
        // The consumer's alone.
        bool lookAhead = false;
        // With it, where the driver is given several creations at once
        // (vk::pipeline::OneCreation off): the consumer builds the next
        // pipeline of the frame itself while it stands still for one a worker
        // is building (HelpWorkers; MW2_MISS_HELP=0 leaves it standing).
        bool missHelp = false;
        struct Ahead
        {
            // The pipelines it has named or a draw has missed: one of them
            // missed again says nothing new of the stream.
            std::unordered_set<PipelineKey, WordsHash> seen;
            // Those it asked the workers for that no draw has asked for
            // yet: such a one goes into the next run's list at its first draw
            // (PipelineWhenReady), and one never drawn with into none.
            std::unordered_set<PipelineKey, WordsHash> unrecorded;
            // The shaders and registers the last draw foreseen was named
            // from: the draws after it with the same name the same pipeline.
            // (The clip control's bit is in it: a rectangle list drawn with
            // clipping off is named with another vertex program.)
            uint64_t lastVertex = 0, lastPixel = 0;
            uint32_t lastState[12]{};
            bool lastValid = false;
            // The clearing rectangle last foreseen and where it would go, and
            // the draws the reading has passed, drawn or not: the look-ahead's
            // own State::clearHalf and State::draws. The wide half of a pair
            // is named with the surface of the half foreseen before it, as it
            // is drawn into the one the half drawn before it went to; a
            // reading that begins at a draw is given that draw's half
            // (DrawInSlot), so that one begun between the two halves names
            // the second as it is drawn.
            ClearHalf clearHalf;
            uint64_t passed = 0;
            // Draws foreseen, the pipelines never built they named (asked of
            // the workers), those of them a draw then used, the draws that
            // missed a pipeline the look-ahead had not named (each of those
            // has the stream read again from its place), and the pipelines
            // the consumer built itself while it stood still (missHelp).
            uint64_t draws = 0, asked = 0, used = 0, unforeseen = 0, helped = 0;
        };
        Ahead ahead;
        // Draws that found their slot's share of the arena full and were
        // made in the next slot's instead (vk::renderer::Draw).
        uint64_t arenaSpills = 0;
        // Copies of a vertex window whose biased byte base wrapped below the
        // share's start (vertex_window::Dword): the vertex program adds the
        // vertex's byte displacement before shifting to dwords, so these read
        // right on every driver; counted for the report.
        // Draws whose vertex indices the chip clamps to its bounds or wraps
        // through its 24 bits, so the mapping is not the offset added to each
        // index (vertex_window::Index): they are mapped per index and, for a
        // draw without indices, given an index buffer of their own.
        uint64_t windowsWrappedBase = 0, drawsPastIndexBounds = 0;
        uint64_t arenaWritten[kArenaKinds]{}, arenaReused[kArenaKinds]{};
        // The most of a share its kept vertex data took, and how often a
        // slot let the ranges it had not drawn from lately go, or all of
        // them (Slot::kept).
        uint32_t keptPeak = 0;
        uint64_t keptStale = 0, keptEmptied = 0;
        uint32_t arenaPeak = 0;
        uint64_t vertsTraced = 0, vertsMatched = 0;
        // Wide halves drawn where the half before them was, and those of them the lowest
        // sample count's surface of the row would have had; colour images a depth-only
        // rectangle over their tiles cleared whole and in part; rectangle lists in window
        // coordinates drawn with the title's clipping off, and those with a corner's depth
        // outside 0..1; draws of a pixel program with a vector kill or predicate push
        // that names no register (shader::Translation::unwrittenActs).
        uint64_t clearsPaired = 0, clearsPairedElsewhere = 0, coloursClearedWhole = 0, coloursClearedInPart = 0;
        uint64_t unclippedRectangles = 0, unclippedOutside = 0, unwrittenActDraws = 0;
        // Of those cleared whole, the ones the rule before this one left: it wanted the
        // rectangle across the surface's whole pitch and over every row of tiles of the image.
        uint64_t coloursClearedAnew = 0;
        uint64_t passFrames = 0;
        std::vector<std::string> targetSummary;   // the report outlives the images
        uint64_t depthResolves = 0, resolveImagesMade = 0;
        // Where a frame's wall clock goes, in nanoseconds. MW2_TIME_RENDER=1.
        uint64_t drawNanoseconds = 0, submitNanoseconds = 0, fenceNanoseconds = 0,
                 resolveNanoseconds = 0, textureNanoseconds = 0;
        // Draw broken down, because "in Draw" does not say which part of it.
        uint64_t constantsNanoseconds = 0, pipelineNanoseconds = 0,
                 recordNanoseconds = 0, setupNanoseconds = 0, indexNanoseconds = 0,
                 stateNanoseconds = 0;
        size_t pipelineCount = 0, shaderCount = 0;
        // By reason. Every reason is a string literal, so its address is its key.
        std::unordered_map<const char*, uint64_t> skipped;
    };
    extern State g;

    // ---- the flash hunt's draw list (renderer_diagnostics.cpp) ----
    // Every draw of the last frames a flash hunt keeps, so a mark says which
    // draw differed in the frame that flashed: missing, another texture or
    // another version of one, other constants, other vertex data.
    struct DrawRecord
    {
        uint64_t vertexShader = 0, pixelShader = 0;
        uint32_t colourTile = 0, depthTile = 0, pitch = 0, samples = 0;
        uint32_t primitive = 0, count = 0;
        // Which mesh: its first vertex buffer and its index buffer, physical.
        uint32_t vertexAddress = 0, indexAddress = 0;
        uint32_t depthControl = 0, blend = 0, colourMask = 0, modeCntl = 0, colourControl = 0;
        uint32_t colourInfo = 0, alphaRef = 0, edramMode = 0;
        // Fingerprints: the float windows and fetch constants as the register
        // file holds them, a sample of the vertex windows and indices read.
        uint64_t vertexConstants = 0, pixelConstants = 0, fetchConstants = 0;
        uint64_t vertexData = 0, indices = 0;
        uint32_t textureFirst = 0, textureCount = 0;   // into the frame's textures
        const char* skipped = nullptr;                 // why it was not drawn
    };
    struct DrawTexture
    {
        uint32_t slot = 0, address = 0, format = 0, width = 0, height = 0;
        uint64_t id = 0;
        uint32_t version = 0;      // times its image was staged; 0 for a resolve's
        bool resolved = false;     // a resolve's copy rather than guest memory
        uint32_t words[6]{};       // the fetch constant as the title set it
    };
    // Null when no flash hunt is keeping frames.
    DrawRecord* BeginDrawRecord(const gpu::RegisterFile& r, uint64_t vertexShader,
                                uint64_t pixelShader, uint32_t primitive, uint32_t count,
                                uint32_t indexAddress);
    void NoteVertexBuffer(uint32_t physical);
    void NoteDrawTexture(uint32_t slot, const gpu::TextureFetch& fetch, uint64_t id, bool resolved);
    void NoteVertexWindow(const uint8_t* bytes, size_t size);
    void NoteConstantWindows(const gpu::RegisterFile& r, uint32_t vertexNeeded, uint32_t pixelNeeded);
    void NoteIndices(const uint8_t* bytes, size_t size);
    // The frame whose picture carries this renderer frame number is done.
    void EndFrameDraws(uint64_t frame, bool worldDrawn);

    inline void Skip(const char* why)
    {
        g.skipped[why]++;
        if (g.drawRecord && !g.drawRecord->skipped) g.drawRecord->skipped = why;
    }
    // A reason more than one file skips for. A reason's address is its key
    // (State::skipped), and a literal's is its own file's.
    inline constexpr char kArenaFull[] = "frame arena full";
    // A draw whose indices and vertex index offset together leave the
    // chip's 24 bits (vertex_window::Reach).
    inline constexpr char kIndexOutOfReach[] = "vertex index offset takes its indices out of the chip's 24 bits";

    // Where draws read and write an attachment: colour at the output stage,
    // depth and stencil at both tests -- the late one for a shader that can
    // discard. A barrier into or out of an attachment layout names all of it.
    constexpr VkPipelineStageFlags kColourStages = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    constexpr VkAccessFlags kColourAccess =
        VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    constexpr VkPipelineStageFlags kDepthStages =
        VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    constexpr VkAccessFlags kDepthAccess =
        VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    // A depth format here carries stencil too, and the two change layout together.
    constexpr VkImageAspectFlags kDepthAspects = VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT;
    // A resolve is sampled by vertex programs as well as pixel ones.
    constexpr VkPipelineStageFlags kShaderStages =
        VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    // Those, or the fragment stage alone (State::readStages).
    inline VkPipelineStageFlags ReadStages() { return g.readStages; }

    // The title's pixels as an image's drawn at `scale` (State::scale).
    inline VkOffset2D Scaled(VkOffset2D at, uint32_t scale)
    {
        return { at.x * int32_t(scale), at.y * int32_t(scale) };
    }
    inline VkExtent2D Scaled(VkExtent2D size, uint32_t scale)
    {
        return { size.width * scale, size.height * scale };
    }
    inline VkOffset3D Scaled(int32_t x, int32_t y, int32_t z, uint32_t scale)
    {
        return { x * int32_t(scale), y * int32_t(scale), z };
    }

    // The scale a pass is drawn at, and its surfaces and their copies made at:
    // the shadow maps' for a pass whose depth registers name the surface the
    // title made for them (shadow_resolution.h), the frame's for any other.
    // Asked with the depth registers and the sample count the pass's targets
    // are keyed with.
    inline uint32_t PassScale(uint32_t depthInfo, uint32_t samples)
    {
        if (g.shadowScale == g.scale) return g.scale;
        static bool known = false;
        if (!known && !(known = shadows::SurfacesKnown())) return g.scale;
        static uint32_t lastInfo = UINT32_MAX, lastSamples = UINT32_MAX, lastScale = 1;
        if (depthInfo != lastInfo || samples != lastSamples)
        {
            lastInfo = depthInfo;
            lastSamples = samples;
            lastScale = shadows::IsShadowMapDepth(depthInfo, samples) ? g.shadowScale : g.scale;
        }
        return lastScale;
    }

    inline uint32_t FindMemory(uint32_t allowed, VkMemoryPropertyFlags want)
    {
        return vk::util::FindMemory(g.memory, allowed, want);
    }
    using vk::util::Barrier;

    // Device commands that come from extensions, looked up once when the
    // renderer starts and only read after that -- the recorder thread calls them.
    struct Dispatch
    {
        PFN_vkCmdBeginRenderingKHR beginRendering = nullptr;
        PFN_vkCmdEndRenderingKHR endRendering = nullptr;
        PFN_vkCmdSetCullModeEXT setCullMode = nullptr;
        PFN_vkCmdSetFrontFaceEXT setFrontFace = nullptr;
        PFN_vkCmdSetDepthTestEnableEXT setDepthTestEnable = nullptr;
        PFN_vkCmdSetDepthWriteEnableEXT setDepthWriteEnable = nullptr;
        PFN_vkCmdSetDepthCompareOpEXT setDepthCompareOp = nullptr;
        PFN_vkCmdSetStencilTestEnableEXT setStencilTestEnable = nullptr;
        PFN_vkCmdSetStencilOpEXT setStencilOp = nullptr;
        PFN_vkCmdDrawMultiEXT drawMulti = nullptr;   // null without VK_EXT_multi_draw
        uint32_t multiDraw = 0;                      // the most one call may make
        // No hardware draw is made without the depth and stencil tests sent
        // since the draw before it (bind_state.h, AtDraws): 0 off, 1 on a
        // Mali, 2 and 3 with more sent (MW2_STATE_AT_DRAWS).
        uint32_t stateAtDraws = 0;
    };
    inline Dispatch dispatch;

    // A command for the frame's command buffer, made by the recorder thread
    // after the ones before it (recorder.h). `call` takes the command buffer
    // and copies everything else it uses: no pointer to a local, and no `g.`,
    // which is the consumer's and will have moved on by the time it runs.
    template <class Call> inline void Record(Call&& call)
    {
        vk::record::Command(std::forward<Call>(call));
    }

    inline void RecordBarrier(VkImage image, VkImageAspectFlags aspect, VkImageLayout from,
                              VkImageLayout to, VkAccessFlags sourceAccess,
                              VkAccessFlags destinationAccess, VkPipelineStageFlags sourceStage,
                              VkPipelineStageFlags destinationStage)
    {
        Record([=](VkCommandBuffer command) {
            Barrier(command, image, aspect, from, to, sourceAccess, destinationAccess,
                    sourceStage, destinationStage);
        });
    }

    inline bool Timing()
    {
        if constexpr (!diag::kOn) return false;
        static const bool on = diag::Flag("MW2_TIME_RENDER");
        return on;
    }

    // MW2_NO_MERGE=1 makes every draw a hardware draw of its own, with a draw
    // table of its own: what merging saves, measured on the device. Read
    // through env::, because the device it is measured on runs a release build.
    inline bool MergingDraws()
    {
        static const bool on = !env::Flag("MW2_NO_MERGE");
        return on;
    }

    // MW2_COUNT_PRIMITIVES=1: what the draws of the frames in play are made
    // of -- triangles a frame, by the culling they are drawn with, by pass
    // (depth alone or with colour) and by the size of their draw, and how
    // many draws join a run with other textures or another alpha test than
    // the draw before -- reported at the end of the run. Through env::, as
    // MW2_NO_MERGE is.
    inline bool CountingPrimitives()
    {
        static const bool on = env::Flag("MW2_COUNT_PRIMITIVES");
        return on;
    }

    // MW2_ASYNC_PIPELINES=1: a pipeline never built before is compiled by a
    // worker and its draws are skipped until it is there, instead of the
    // consumer stopping for it. The Android app turns it on by default (its
    // setting); unset, as on the desktop, pipelines are compiled at the draw.
    inline bool AsyncPipelines()
    {
        static const bool on = env::Number("MW2_ASYNC_PIPELINES") != 0;
        return on;
    }

    // The vertex index offset (gpu::IndexOffset) as the renderer applies it:
    // the register where the title draws by it (State::indexOffset), else
    // nought, which is a draw's path as the published build made it
    // (vertex_window.h: an offset of nought is no offset at all).
    inline int32_t DrawIndexOffset(const gpu::RegisterFile& r)
    {
        return g.indexOffset ? gpu::IndexOffset(r) : 0;
    }

    // The name of the pixel shader of a draw that leaves no colour behind
    // (shader_build.h).
    inline uint64_t NoPixelHash()
    {
        static const uint64_t hash = vk::renderer::ShaderHash(vk::shaders::kNoPixelCode,
                                                              std::size(vk::shaders::kNoPixelCode));
        return hash;
    }
    // The blend that is not one (gpu::BlendControl::IsPassThrough), which
    // such a draw's pipeline is made with.
    inline constexpr uint32_t kPassThroughBlend = 0x00010001;

    // MW2_DEPTH_ONLY_PIPELINES=0: a draw that writes no colour is drawn with
    // whatever pixel shader, blend and mask the title left loaded, as it was
    // before November 2026, for telling the two apart on a device.
    inline bool DepthOnlyPipelines()
    {
        static const bool on = env::Number("MW2_DEPTH_ONLY_PIPELINES", 1) != 0;
        return on;
    }

    // MW2_STAND_IN=0: under MW2_ASYNC_PIPELINES an object on screen whose
    // shaders change is skipped until its new pipeline is built, as before,
    // rather than drawn with the ones it had (State::drawn), for telling
    // the two apart on a device.
    inline bool StandIns()
    {
        static const bool on = env::Number("MW2_STAND_IN", 1) != 0;
        return on;
    }

    // Accumulates into one of the counters above for as long as it is alive.
    struct Stopwatch
    {
        uint64_t* into;
        std::chrono::steady_clock::time_point began;
        explicit Stopwatch(uint64_t& target)
            : into(Timing() ? &target : nullptr)
        {
            if (into) began = std::chrono::steady_clock::now();
        }
        ~Stopwatch()
        {
            if (!into) return;
            // Nanoseconds: a phase of one draw is a few hundred of them.
            *into += uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                  std::chrono::steady_clock::now() - began).count());
        }
    };

    // ---- renderer_targets.cpp ----
    bool MakeImage(Target& target, VkImageUsageFlags usage, VkImageAspectFlags aspect);
    VkFormat ColourFormatFor(uint32_t format);
    TargetKey DepthKey(uint32_t baseTile, uint32_t format, uint32_t samples, uint32_t scale);
    VkSampleCountFlagBits HostSamples(uint32_t guestSamples);
    Target* FindTarget(const TargetKey& key);
    Target* EnsureTarget(const TargetKey& key, uint32_t width, uint32_t height,
                         uint32_t guestFormat);
    void DestroyTarget(Target& target);
    // A new target leaves UNDEFINED and is cleared before a pass loads it.
    void ClearNewTarget(Target& target);
    // Opens a rendering instance over colour and (when used) depth/stencil,
    // closing the previous instance.
    void BeginRendering(Target& colour, const Target* depth, uint32_t width, uint32_t height);
    // After a segment boundary left to the recorder: opens the instance the
    // consumer has open again, if the boundary closed it.
    void ResumeRendering();
    // What a copy out of a target reads, in TRANSFER_SRC; a multisampled
    // target is resolved into its single-sampled twin first. Outside any pass.
    VkImage BeginReadingColour(Target& target, VkOffset2D at, uint32_t width, uint32_t height);
    void EndReadingColour(Target& target);
    VkImage BeginReadingDepth(Target& target, VkOffset2D at, uint32_t width, uint32_t height);
    void EndReadingDepth(Target& target);
    // A multisampled target's rectangle resolved straight into a destination
    // at the same place (renderer_targets.cpp).
    void ResolveColourInto(Target& target, VkOffset2D at, uint32_t width, uint32_t height, VkImage into);
    void ResolveDepthInto(Target& target, VkOffset2D at, uint32_t width, uint32_t height,
                          VkImage into, VkImageView intoView, VkImageLayout before, VkPipelineStageFlags usedBy,
                          VkImageLayout after, VkAccessFlags readAs, VkPipelineStageFlags readBy);
    void ClearAliasedDepth(uint32_t fromTile);
    // How many colour images a depth-only rectangle cleared, whole and in part; `anew`, those
    // of the whole ones the rule before this one left (State::coloursClearedAnew).
    struct AliasedClears { uint32_t whole = 0, part = 0, anew = 0; };
    AliasedClears ClearAliasedColour(uint32_t baseTile, uint32_t tilesPerRow, uint32_t across, uint32_t down,
                                     bool wholeRow, uint32_t packed);
    void ClearAfterResolve(const gpu::RegisterFile& r, const gpu::CopyControl& control);

    // The scene drawn smaller (renderer_scene.cpp). Whether the device and
    // the switches have it, decided once at start-up; a frame finished, which
    // steps the share; a viewport and scissor of the title's taken to the
    // part drawn; whether a target's contents are in a part of it; and the
    // blit that stretches the title's rectangle out of that part.
    bool StartScene();
    bool Stretches(VkFormat format, bool depth);
    void SceneFrame(bool world);
    // The share the scene is drawn at this frame, for what follows the
    // device's frames beside it (adaptive.h).
    adaptive::Scene SceneNow();
    void SceneReport();
    void ToDrawnScene(VkViewport& viewport, VkRect2D& scissor);
    inline bool DrawnSmaller(const Target& target)
    {
        return target.drawnWidth && (target.drawnWidth != g.scene.width || target.drawnHeight != g.scene.height);
    }
    VkImageBlit SceneBlit(const Target& from, VkImageAspectFlags aspect, VkOffset2D at, VkOffset2D into,
                          uint32_t width, uint32_t height);

    // Traditional render pass and framebuffer fallback for Vulkan 1.1 / Mali
    VkRenderPass GetRenderPass(VkFormat colourFormat, VkFormat depthFormat, VkSampleCountFlagBits samples);
    VkFramebuffer GetFramebuffer(VkRenderPass pass, VkImageView colourView, VkImageView depthView,
                                 uint32_t width, uint32_t height);
    void InvalidateFramebuffers();
    void ClearRenderPassCache();

    // ---- renderer_frame.cpp ----
    bool BeginFrame();
    void OpenGuestQuery();
    void EndPass();
    // Tight passes: a draw of the open instance reaches `right` across and
    // `bottom` down `colour`, in its image's pixels. The instance is begun
    // again over a larger area when that is outside the one it has.
    void NotePassArea(Target& colour, uint32_t right, uint32_t bottom);
    // See renderer_frame.cpp: the start of each segment's command buffer, and
    // the end of a segment at a point the command processor reports work done.
    void BeginSegmentBuffer();
    void CloseSegment();
    bool Submit(bool wait = false);
    // Whether the recorder has a rendering instance open in its command
    // buffer. The recorder's alone (the consumer's when it records its own
    // commands): a segment boundary settled as a split closes the instance
    // there, and the consumer learns of it only afterwards (CloseSegment).
    bool& RecorderInPass();
    // Before the consumer waits for the recorder: a boundary still unsettled
    // is settled as a split, which the recorder is waiting to hear.
    void ReleaseGate();
    // The last submission the GPU has finished, as of the last time it was
    // asked (NoteCompleted, at the start of every submission's recording).
    uint64_t CompletedSerial();
    void NoteCompleted();
    // Whether the GPU has finished the submission of that serial, which went
    // out in that frame slot: the slot has moved on to a later one (BeginFrame
    // waited for it first), or its fence says so.
    bool SubmissionFinished(uint32_t slot, uint64_t serial);
    // Destroying an image the GPU may still use.
    void RetireBeforeDestroy();
    // Until the GPU has finished the submission a slot holds, if it holds one.
    bool WaitForSlot(State::Slot& slot, const char* what);
    void FinishFrame(VkImage present);

    // ---- renderer_arena.cpp ----
    // Every one of the five uniform blocks is a straight copy of a window of the
    // register file: the register file *is* the constant buffer.
    struct ConstantOffsets
    {
        uint32_t vertexFloats, fetch, booleans, loops, pixelFloats;
        bool ok;
    };
    // Offsets are relative to the current slot's share: they are what the
    // shaders index set 2 with. ArenaAt is where the CPU writes one.
    uint32_t Allocate(uint32_t bytes, ArenaKind kind);
    // The slot beginning a frame: its kept vertex windows are let go when
    // they had filled their part of the share (renderer_arena.cpp).
    void BeginKeptVertices();
    inline uint8_t* ArenaAt(uint32_t at) { return g.arenaMapped + g.arenaBase + at; }
    // On the recorder: makes the draws DrawOp held back (vk::record::Joining).
    void MakeGatheredDraws();
    void SettleGatheredDraws();
    // Written by the recorder alone, read by the report.
    struct GatheredCounts
    {
        std::atomic<uint64_t> draws{ 0 }, alone{ 0 }, runs{ 0 }, inRuns{ 0 };
        // Hardware draws sent the tests again because they were owed them (bind_state.h, Since),
        // and those begun by a draw that sent nothing of its own: a run cut in two.
        std::atomic<uint64_t> testsAgain{ 0 }, bare{ 0 };
        static void Add(std::atomic<uint64_t>& counter, uint64_t n = 1)
        {
            counter.store(counter.load(std::memory_order_relaxed) + n, std::memory_order_relaxed);
        }
    };
    const GatheredCounts& Gathered();
    ConstantOffsets WriteConstants(const gpu::RegisterFile& r,
                                   const shader::Translation& program,
                                   const shader::Translation& pixelProgram,
                                   uint32_t lowestVertex, uint32_t highestVertex,
                                   uint32_t rectangles);
    // Where a draw is in the index and draw table streams (bindings.h).
    struct DrawPlace
    {
        uint32_t indices = 0;   // its first index, in bytes from the slot's base
        uint32_t table = 0;     // the dword its draw table starts at
        uint32_t slot = 0;      // its first entry there
        uint32_t entries = 0;   // how many it has: one for every 65,536 vertices it spans
        uint32_t base = 0;      // the guest index its first entry starts from
        const char* refused = nullptr;   // why it has no place, for Skip
        bool indexed = false;  // the place has an index buffer: the draw is made indexed
        bool nonlinear = false; // the chip clamps or wraps some of the draw's indices
    };
    // `entries` of the draw table for a draw whose index values, less `base`,
    // go up to `span`.
    DrawPlace PlaceInTable(uint32_t span, uint32_t base);
    // The place's entries, once the draw's record is in the arena and its
    // constants are (WriteConstants): with texel entries they hold what
    // `program` reads from them (bindings::kHeaderWords).
    void WriteDrawTable(const DrawPlace& place, uint32_t record, const shader::Translation& program);
    // The dwords of a draw table entry on this device.
    uint32_t TableWords();
    // The chip adds an offset to each index, keeps 24 bits, then clamps to its
    // bounds (vertex_window::Index). `lowest` and `highest` come back as the
    // vertices the draw reaches after that mapping.
    DrawPlace WriteIndices(const gpu::RegisterFile& r, uint32_t address, uint32_t count, bool wide,
                           uint32_t& lowest, uint32_t& highest);
    // The same for a draw without indices, whose vertices the chip counts from
    // the offset: an index buffer of the mapped vertices when they do not map
    // consecutively (vertex_window::Reach).
    DrawPlace WriteCountedIndices(const gpu::RegisterFile& r, uint32_t count,
                                  uint32_t& lowest, uint32_t& highest);
    DrawPlace WriteRectangleIndices(uint32_t rectangles);

    // ---- renderer_pipelines.cpp ----
    const Shader* ShaderFor(shader::Type type, uint64_t hash, const uint32_t* code, size_t words);
    // A draw with `pixel` bound, in `slots`, a copy that is read back
    // through the console's gamma curve and that the program does not undo
    // it in: the title's program of that microcode is drawn from now on
    // with one that does (Shader::readBack).
    void NoteReadBack(const Shader& pixel, uint32_t slots);
    VkPrimitiveTopology TopologyFor(uint32_t primitive);
    // Every piece of a pipeline's state, filled in for one key. A whole
    // pipeline takes all of it; each library takes the part that is its own.
    // Not copyable: its members point at each other.
    struct PipelineState
    {
        VkPipelineVertexInputStateCreateInfo input{ VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO };
        VkPipelineInputAssemblyStateCreateInfo assembly{ VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO };
        VkPipelineViewportStateCreateInfo viewport{ VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO };
        VkPipelineRasterizationStateCreateInfo raster{ VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO };
        VkPipelineMultisampleStateCreateInfo multisample{ VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO };
        VkPipelineDepthStencilStateCreateInfo depth{ VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO };
        VkPipelineColorBlendAttachmentState attachment{};
        VkPipelineColorBlendStateCreateInfo blending{ VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO };
        VkPipelineDynamicStateCreateInfo dynamic{ VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO };
        VkFormat colourFormat = VK_FORMAT_UNDEFINED;
        VkPipelineRenderingCreateInfoKHR rendering{ VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO_KHR };
        explicit PipelineState(const PipelineKey& key);
        PipelineState(const PipelineState&) = delete;
        PipelineState& operator=(const PipelineState&) = delete;
    };

    // ---- renderer_libraries.cpp ----
    // Translates a shader and compiles it: module and, where the device has
    // them, its stage's pipeline library. `readBack`: the slots a pixel
    // program undoes the console's gamma curve in; `untested`: without the
    // alpha test; `unclipped`: a vertex program with its depth clamped into
    // the clip volume; `paramGen`: the temporary a pixel program's generated
    // parameter is in. Any thread.
    Shader BuildShader(shader::Type type, const uint32_t* code, size_t words, uint32_t readBack = 0,
                       bool untested = false, bool unclipped = false, uint32_t paramGen = shader::kNoParamGen);
    // A shader compiled since the title loaded it, moved into `out`; waits for
    // one still compiling. False if it was never handed over.
    bool TakePrepared(uint64_t hash, Shader& out);
    // A pipeline linked from the two shaders' libraries and the state-only
    // ones, with an optimised link asked for in the background.
    VkPipeline LinkPipeline(const PipelineKey& key, const Shader& vertex, const Shader& pixel);
    // Puts the optimised links that have finished in place of the fast ones.
    void TakeOptimisedPipelines();
    // Every finished frame, so the compiling waits while the world is drawn.
    void NoteFrame(bool world);
    extern std::mutex g_pipelinesMutex;
    void StartPreparing();
    void StopPreparing();
    void ReportPreparing();
    // MW2_SHADER_STATS=1: what each vertex shader was drawn for, to read beside
    // the driver's statistics for it. Noted on the ring consumer by every draw
    // that reaches the recorder; reported at the end of the run.
    void NoteVertexWeight(uint64_t vertexHash, const shader::Translation& program, uint32_t vertices);
    void ReportVertexWeight();
    // MW2_COUNT_PRIMITIVES=1: one draw that reached the recorder. `corners`
    // is its index count; `pixelStateChanged`, that its record's alpha test
    // or pixel texture handles are not those of the draw before.
    void NotePrimitives(VkPrimitiveTopology topology, uint32_t corners, uint32_t modeCntl, bool depthOnly,
                        bool joins, bool pixelStateChanged);
    void ReportPrimitives();

    // The pipeline of a draw the workers are compiling for, if it comes
    // within what the consumer may wait (renderer_pipelines.cpp).
    bool WaitForPipeline(const PipelineKey& key, VkPipeline& built);
    // The depth and stencil tests RB_DEPTHCONTROL asks for, as dynamic state.
    struct DepthTests
    {
        VkBool32 depthTest = VK_FALSE, depthWrite = VK_FALSE, stencilTest = VK_FALSE;
        VkCompareOp depthCompare = VK_COMPARE_OP_ALWAYS;
        VkStencilOpState front{}, back{};
    };
    DepthTests DepthTestsFor(uint32_t depthControl);
    // The culling and winding PA_SU_SC_MODE_CNTL asks for.
    void FacesFor(uint32_t modeCntl, VkCullModeFlags& cull, VkFrontFace& front);
    VkPipeline EnsurePipeline(const PipelineKey& key, const Shader& vertex, const Shader& pixel,
                              bool* made = nullptr);
    // The pipeline of a draw that can wait for it (renderer_pipelines.cpp);
    // `mayWait` false, for a draw that has something else to be drawn with,
    // never stands still for it.
    VkPipeline PipelineWhenReady(const PipelineKey& key, uint32_t depthControl, uint32_t modeCntl,
                                 bool mayWait, bool& compiling);
    // A draw that would be skipped for a pipeline still compiling, past what
    // State::missShare allows its frame (miss_budget.h): stands still until
    // the workers have built it, asked for before the others, or for
    // miss_budget::kWaitMilliseconds at most. True where it was built (`built`, null
    // for one the driver refused). The consumer's to call.
    bool WaitForMissedPipeline(const PipelineKey& key, uint32_t depthControl, uint32_t modeCntl,
                               VkPipeline& built);
    // A pipeline the look-ahead names (vk::renderer::Foresee) and nothing has
    // built or asked for: given to the workers behind the ones asked for
    // before it and ahead of those nothing waits for. The consumer's to call.
    void AskAhead(const PipelineKey& key, uint32_t depthControl, uint32_t modeCntl);
    // MW2_TRACE_LOOKAHEAD=1: a draw has missed a pipeline the look-ahead had
    // not named. Logged with those it named for the same vertex shader that no
    // draw has asked for yet: where its naming differs from the draw's.
    // `variant`: the draw's pixel program is not the one the title loaded
    // (the one made for the copies it reads back, Shader::readBack).
    void TraceUnforeseen(const PipelineKey& key, bool variant);
    // The player is told while the renderer's thread stands still for a
    // level's pipelines one after another (a Mali's, miss_budget.h): once the
    // waits of a run of them have taken a fifth of a second, until a second
    // and a half has passed without one. `took` is the wait that ended.
    // The consumer's to call.
    void NoteMissWait(uint64_t tookMicroseconds);
    void EndMissNotice();
    void ReportAsyncPipelines();
    const char* ShaderCachePath();
    // A pipeline the run needed, for the next one's start (g.recorded); the
    // consumer's to call.
    void RecordPipeline(const Recorded& recorded);
    // Something the saver thread writes has changed: the recorded
    // pipelines, or what the driver's cache holds. Any thread.
    void NoteUnsaved();
    void WriteShaderCache();
    // The interpolators a pixel program read that a program with the
    // generated parameter has taken the place of, from the cache's note or
    // the module, where the module need not be made again to know it; false
    // for any other program, and for one with a read-back
    // (superseded_records.h). Consumer's thread.
    bool SupersededMask(uint64_t pixel, uint32_t& interpolatorMask);
    // Both written whole, once the threads that add to them have stopped.
    void SaveCachesAtEnd();
    void PrewarmFromCache();

    struct WarmupStats
    {
        uint32_t queued = 0;
        uint32_t completed = 0;
        uint32_t misses = 0;
        uint32_t lastCompileMs = 0;
        bool cutsceneActive = false;
        // The compile before the first frame the player asked for
        // (MW2_SHADER_PREWARM_ALL): how many pipelines it builds, how many it
        // has been through, and whether what it builds is kept for the next
        // run (vk::pipeline::CacheKept). Zero totals where there is none.
        uint32_t bootTotal = 0;
        uint32_t bootDone = 0;
        bool bootKept = false;
    };
    WarmupStats GetWarmupStats();
    void SetCutsceneActive(bool active);
    void StartWarmupScheduler();
    void StopWarmupScheduler();
    // The list of known pipelines (known_pipelines.h): whether this run uses
    // it, once the device is known, and the programs handed over before
    // then; nothing more asked of the warm-up, before its threads stop; and
    // what the run made of the list, for the log.
    void StartKnown();
    void StopKnown();
    void ReportKnown();
    // Called by renderer_frame after each vkQueueSubmit so the warmup worker
    // can throttle pipeline compilation during active rendering.
    void NoteRenderSubmit();

    // ---- renderer_draw.cpp ----
    void ScissorOf(const gpu::RegisterFile& r, VkRect2D& scissor);

    // ---- renderer_diagnostics.cpp ----
    // MW2_ONLY_SHADER=<hex>[,<hex>] keeps only draws whose vertex or pixel shader
    // is named; MW2_SKIP_SHADER drops them. Naming the shader that paints a defect
    // is otherwise a bisection over four hundred of them.
    struct ShaderList
    {
        std::vector<uint64_t> hashes;
        explicit ShaderList(const char* variable);
        bool Names(uint64_t vertexHash, uint64_t pixelHash) const
        {
            for (uint64_t hash : hashes)
                if (hash == vertexHash || hash == pixelHash) return true;
            return false;
        }
    };
    const ShaderList& OnlyShaders();
    const ShaderList& SkipShaders();
    const ShaderList& TracedShaders();
    uint64_t TracePasses();
    bool DiagnoseHere();
    // What reads the finished frame back, decided before it is submitted,
    // because a frame read back has to be waited for.
    struct FrameReadBacks
    {
        // `hash`: MW2_FRAME_HASHES, a line a frame of what its pixels sign as.
        bool dump = false, keep = false, hash = false;
        bool Any() const { return dump || keep || hash; }
    };
    FrameReadBacks PlanReadBacks();
    ResolveRing* ResolvedAt(const gpu::TextureFetch& fetch);
    void DestroyResolveVolume(Resolved& resolved);
    bool DumpingResolves();
    void DumpResolve(const Resolved& into, uint32_t destination, const TargetKey& from);
    // Copies the finished frame out, inside its own command buffer.
    void RecordReadBack(VkImage present);
    // The dumps and the flash recorder, once the frame has been submitted
    // and waited for.
    void ExamineFrame(bool worldDrawn, const FrameReadBacks& plan);
    void SummariseTargets();

    // ---- renderer_passtime.cpp ----
    // MW2_TIME_PASSES=<seconds>: from that far into the run, the GPU's time
    // over each rendering instance, by the target it draws into, and over the
    // work between them, by a timestamp at each end; written at the exit.
    // Off, each is one test of a flag.
    void StartPassTimes();
    void StopPassTimes();
    // At a slot's reuse, once its last submission is done.
    void PassTimesBegin(uint32_t slot);
    void PassTimesOpen(const Target& colour, uint32_t samples);
    void PassTimesClose();
    // Ahead of a pass, and at the end of a submission: what came since the last mark.
    void PassTimesBetween();
    // What came since the last mark, by a name of its own (printf's format).
    void PassTimesMark(const char* format, ...);
    // Why the open instance is about to end, for the count of what ended
    // the one before each instance opened; and a count of anything else.
    void PassTimesEndedBy(const char* why);
    void PassTimesCount(const char* what);
}
