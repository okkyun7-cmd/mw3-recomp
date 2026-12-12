#include "shader_translator.h"
#include "bindings.h"
#include "pwl_gamma.h"
#include "spirv.h"
#include "xenos_ucode.h"

#include <algorithm>
#include <array>
#include <bitset>
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>

using namespace spirv;
using namespace xenos;
namespace bindings = vk::bindings;
namespace pwl = vk::pwl;

namespace
{
    // MW2_DEBUG_PS=<hash>:<instruction>:<register>:<mode>[:<scale>[:<bias>]]: the pixel program with that hash
    // exports rN (as it stands after the instruction) in place of its colour, alpha kept. Mode: up to three
    // components (xyz, www, x), or `nan` for the flags (isnan, isinf, abs over one) of the whole register.
    struct DebugCapture
    {
        bool on = false;
        uint64_t hash = 0;
        uint32_t instruction = 0, reg = 0;
        bool flags = false;
        uint32_t swizzle[3]{ 0, 1, 2 };
        float scale = 1.0f, bias = 0.0f;
    };

    const DebugCapture& DebugConfig()
    {
        static const DebugCapture config = [] {
            DebugCapture c;
#if defined(MW2_DIAGNOSTICS) && MW2_DIAGNOSTICS == 0
            return c;   // a build without diagnostics takes no such switch from the environment
#endif
            const char* text = std::getenv("MW2_DEBUG_PS");
            if (!text) return c;
            char mode[16]{};
            unsigned long long hash = 0;
            unsigned instruction = 0, reg = 0;
            float scale = 1.0f, bias = 0.0f;
            const int got = std::sscanf(text, "%llx:%u:%u:%15[a-z]:%f:%f", &hash, &instruction, &reg, mode, &scale, &bias);
            if (got < 4) return c;
            c.on = true;
            c.hash = hash;
            c.instruction = instruction;
            c.reg = reg;
            c.scale = got >= 5 ? scale : 1.0f;
            c.bias = got >= 6 ? bias : 0.0f;
            if (!std::strcmp(mode, "nan")) c.flags = true;
            else
            {
                const size_t n = std::strlen(mode);
                for (uint32_t i = 0; i < 3; i++)
                {
                    const char ch = mode[std::min<size_t>(i, n ? n - 1 : 0)];
                    c.swizzle[i] = ch == 'y' ? 1 : ch == 'z' ? 2 : ch == 'w' ? 3 : 0;
                }
            }
            return c;
        }();
        return config;
    }

    uint64_t DebugProgramHash(const uint32_t* words, size_t count)
    {
        uint64_t hash = 1469598103934665603ull;
        for (size_t i = 0; i < count; i++) { hash ^= words[i]; hash *= 1099511628211ull; }
        return hash;
    }
}

namespace
{
    constexpr uint32_t kExecutionModelVertex = 0;
    constexpr uint32_t kExecutionModelFragment = 4;
    constexpr uint32_t kExecutionModeOriginUpperLeft = 7;
    constexpr uint32_t kExecutionModeDepthReplacing = 12;
    constexpr uint32_t kFunctionControlNone = 0;
    constexpr uint32_t kLoopControlNone = 0;
    // The Android port marks the dispatcher's loop as not to be unrolled; the
    // desktop drivers are left to decide, as they always were.
#ifdef MW2_ANDROID
    constexpr uint32_t kDispatchLoopControl = 0x2;   // DontUnroll
#else
    constexpr uint32_t kDispatchLoopControl = kLoopControlNone;
#endif
    constexpr uint32_t kSelectionControlNone = 0;
    constexpr uint32_t kLoopStackDepth = 4;      // what the sequencer provides
    constexpr uint32_t kCapabilitySampledBuffer = 46;
    constexpr uint32_t kCapabilityImageQuery = 50;
    constexpr uint32_t kDimBuffer = 5;
    constexpr uint32_t kCapabilityGroupNonUniform = 61;
    constexpr uint32_t kCapabilityGroupNonUniformBallot = 64;
    constexpr uint32_t kCapabilityDrawParameters = 4427;
    constexpr uint32_t kCapabilityShaderNonUniform = 5301;
    constexpr uint32_t kCapabilitySampledImageArrayNonUniformIndexing = 5307;
    constexpr uint32_t kScopeSubgroup = 3;
    constexpr uint32_t kImageOperandBias = 0x1;
    constexpr uint32_t kImageOperandLod = 0x2;
    constexpr uint32_t kImageOperandGrad = 0x4;

    // Xenos temporaries are vec4, and so is everything the ALU produces, so the
    // translator works almost entirely in one type.
    class Translator
    {
    public:
        Translator(shader::Type type, const uint32_t* words, size_t count, bool scaled,
                   shader::PixelRecord record, shader::PixelConstants constants,
                   shader::VertexOrder order, shader::VertexArena arena, shader::PixelArena pixels,
                   uint32_t readBack, bool finitePosition, bool untested, bool relaxed, uint32_t images,
                   bool unclipped, uint32_t paramGen)
            : m_type(type), m_words(words), m_count(count), m_scaled(scaled),
              m_waterfall(type == shader::Type::Pixel && record == shader::PixelRecord::Subgroup),
              m_uniformConstants(type == shader::Type::Pixel && constants == shader::PixelConstants::Uniform),
              m_exchange(order == shader::VertexOrder::Guest),
              m_texels(type == shader::Type::Vertex && arena == shader::VertexArena::Texels),
              m_pixelTexels(pixels == shader::PixelArena::Texels),
              m_readBack(type == shader::Type::Pixel ? readBack : 0),
              m_finitePosition(type == shader::Type::Vertex && finitePosition),
              m_unclipped(type == shader::Type::Vertex && unclipped),
              m_untested(type == shader::Type::Pixel && untested),
              m_paramGen(type == shader::Type::Pixel && paramGen < kInterpolatorCount ? paramGen : shader::kNoParamGen),
              m_relaxed(type == shader::Type::Pixel && relaxed),
              m_images(images)
        {
            m_debug = type == shader::Type::Pixel && DebugConfig().on && DebugConfig().hash == DebugProgramHash(words, count);
        }

        shader::Translation Run();

    private:
        bool DecodeControlFlow();
        void Analyze();
        void DeclareInterface();
        Id DeclareArrayBlock(Id element, uint32_t count, uint32_t stride, uint32_t set,
                             uint32_t binding, const char* name);
        Id GuestSize(Id size, uint32_t slot, uint32_t components);
        void EmitBody();

        void TranslateAlu(const Alu& op);
        void TranslateFetch(const Fetch& op);
        void TranslateVertexFetch(const Fetch& op);
        void TranslateTextureFetch(const Fetch& op);
        void TranslateGetGradients(const Fetch& op);
        void TranslateSetLod(const Fetch& op);
        void TranslateSetGradients(const Fetch& op, uint32_t which);
        Id TextureFetchWord(uint32_t slot, uint32_t word);
        Id SignedField(Id word, uint32_t offset, uint32_t count);
        Id CubeDirection(Id sc, Id tc, Id face);
        Id ConstantBlock(uint32_t block);
        Id RecordWord(uint32_t index);
        Id RecordFloat(uint32_t index);
        Id RecordTexel(uint32_t texel);
        void EmitParamGen();
        Id FetchConstantWord(uint32_t pair, uint32_t word);
        Id ArenaWord(Id dword);
        Id ArenaFloat4(Id vec4);
        Id ArenaWords4(Id texel);
        Id HeaderWord(uint8_t what);
        Id BoolConstant(uint32_t index);
        Id LoopConstant(Id index);
        Id JumpTaken(const ControlFlow& cf);
        void EmitSequencerState();
        void EmitControlFlow(const ControlFlow& cf, uint32_t self);
        void EmitLoopSpan(uint32_t first, uint32_t end);
        void EmitSequencerLoopSpan(uint32_t first, uint32_t end);
        void UpdateAddressRegister(Id constant, Id iterator);
        void StorePredicate(Id value);
        Id PredicateIs(bool value);
        Id ConditionFor(bool predicated, bool condition);
        void RequestKill(Id condition);
        Id CubeCoordinates(Id a, Id b);
        Id ArrayElement(Id array, Id index);
        void SetArrayElement(Id array, Id index, Id value);
        void SetPcTo(uint32_t index) { if (m_pc) Module::Emit(m_module.Code(), Op::Store, { m_pc, m_module.ConstantU(index) }); }
        void SetPc(Id value)         { if (m_pc) Module::Emit(m_module.Code(), Op::Store, { m_pc, value }); }
        Id ReadGuestDword(Id addressInDwords, uint32_t index);
        Id ReadTexelDword(uint32_t dword);
        bool DecodeVertexFormat(const Fetch& op, Id address, Id out[4], uint32_t& count);
        void WriteFetchResult(const Fetch& op, Id components[4], uint32_t count);
        Id VectorOperation(const Alu& op);
        Id ScalarOperation(const Alu& op);

        Id LoadSource(const Alu& op, uint32_t index);
        Id LoadTemp(uint32_t reg);
        Id TempPointer(Id index);
        Id TempIndex(uint32_t reg, bool relative);
        Id LoadConstant(uint32_t index);
        Id LoadConstantRelative(uint32_t index, bool useA0);
        Id VertexConstant(uint32_t window);
        Id VertexConstantAt(Id window);
        Id PixelConstant(Id window);
        Id Swizzle(Id value, uint32_t swizzle, const Alu& op);
        Id SplatComponent(Id value, uint32_t component);
        void StoreMasked(Id pointer, Id value, uint32_t mask);
        void StoreResult(const Alu& op, Id vectorResult, Id scalarResult);

        Id Emit(Op op, Id type, std::initializer_list<uint32_t> operands);
        Id Glsl450(Glsl instruction, Id type, std::initializer_list<uint32_t> operands);
        Id Splat(float value) { return m_module.ConstantSplatF(value); }
        Id Component(Id vector, uint32_t index)
        {
            return Emit(Op::CompositeExtract, m_float, { vector, index });
        }
        Id BuildVector(Id x, Id y, Id z, Id w)
        {
            return Emit(Op::CompositeConstruct, m_float4, { x, y, z, w });
        }
        void Fail(const char* what, uint32_t value);

        shader::Type m_type;
        const uint32_t* m_words;
        size_t m_count;
        // Whether the render targets may be larger than the title's
        // (bindings::kRecordScaled).
        bool m_scaled;
        // A pixel program run once for each record its subgroup holds
        // (EmitBody), rather than each pixel reading its own.
        bool m_waterfall;
        // A pixel program's float constants are a uniform block, bound at the
        // draw's own (shader::PixelConstants), rather than read from the arena
        // where the record says.
        bool m_uniformConstants;
        // Vertex data is in the guest's byte order, and a vertex program
        // exchanges each dword it loads as the fetch constant's endianness
        // says (shader::VertexOrder); otherwise the renderer has.
        bool m_exchange;
        // A vertex program reads the arena through texel buffer views as
        // well as the storage buffer (shader::VertexArena): a vec4 as one
        // texel, its draw table entry as two, and vertex data four dwords
        // a texel.
        bool m_texels;
        // The pixel programs read their record and what they sample a slot
        // with as texels of four dwords (shader::PixelArena). A vertex
        // program then finds its own slots' words further on in the record
        // (bindings::kRecordTexelVertexTextures).
        bool m_pixelTexels;
        // The slots asked to undo the console's gamma curve
        // (shader::Translation::readBack, which has those of them sampled).
        uint32_t m_readBack;
        // A vertex program's position is made finite before the window
        // transform: any component a NaN, and the vertex is put far outside
        // the clip volume (shader::Translate's finitePosition).
        bool m_finitePosition;
        // A vertex program whose depth is kept inside the clip volume
        // (shader::Translate's unclipped): clamped, where the title has clipping off.
        bool m_unclipped;
        // A pixel program without the alpha test (shader::Translate's
        // untested): no discard but the microcode's own.
        bool m_untested;
        // The temporary a pixel program's generated parameter goes in
        // (shader::Translate's paramGen), or kNoParamGen.
        uint32_t m_paramGen;
        // A pixel program whose colour arithmetic may be done in sixteen
        // bits (shader::Translate's relaxed): what m_precise leaves out.
        bool m_relaxed;
        // The length of set 1's image arrays (shader::Translate's images).
        uint32_t m_images;
        // Which instructions may be worked out in sixteen bits, by their
        // place in the program (FindPrecise), and whether the one being
        // translated is one: its results are decorated then (Relax).
        std::vector<uint8_t> m_relaxAt;
        bool m_relaxThis = false, m_relax = false;
        void FindPrecise();
        void Relax(Id id, Id type);

        Module m_module;
        shader::Translation m_result;

        std::vector<ControlFlow> m_flow;

        Id m_float = 0, m_float4 = 0, m_bool4 = 0, m_uint = 0, m_int = 0, m_void = 0;
        // One array rather than one variable per register: a destination can be
        // addressed relative to aL, which needs a computed index.
        Id m_temps = 0;

        // Where the draw's record is (bindings.h). A vertex shader finds it
        // through the draw table BaseVertex names (m_baseVertex) and passes
        // it on through m_recordOutput, which a pixel shader takes as
        // m_recordInput. m_record is the dword offset itself: loaded in the
        // entry block of a vertex shader and of a pixel shader that reads its
        // own, and with a waterfall the one the subgroup's invocations share
        // in a pass of it (EmitBody), so every block of the program can use
        // it.
        Id m_baseVertex = 0;
        Id m_recordInput = 0;
        Id m_recordOutput = 0;
        Id m_record = 0;
        // Each word of the record the program reads, loaded once
        // (RecordWord, PlaceRecordLoads): its value, and where it is read --
        // the block and the place in the code, in the order emitted. After
        // them, in the same arrays, the words of a vertex program's constant
        // table, loaded once in the same way from where the record says the
        // table is, and the texels of the record a pixel program fetches
        // whole (RecordTexel).
        enum : uint32_t { kTableWord = bindings::kRecordMostWords,
                          kTexelLoad = kTableWord + bindings::kConstantTableWords,
                          kPlacedWords = kTexelLoad + bindings::kRecordMostWords / 4 };
        Id m_recordWords[kPlacedWords]{};
        struct RecordRead { uint32_t block; size_t at; };
        std::vector<RecordRead> m_recordReads[kPlacedWords];
        // The blocks a read can be in. A straight-line program is one block
        // up to its deferred kill; one with the dispatcher has the entry
        // block, the loop header, the block that switches on the counter, a
        // block per case (kInCase + the case) and the block after the loop.
        // Each case is one block too: predication is a select, not a branch.
        // Code that opens a block of its own has to say so here. With a
        // waterfall a pixel program is the body of its pass, and its entry
        // block here is the block that pass opens, where m_record is known.
        enum : uint32_t { kInEntry, kInLoopHeader, kInDispatch, kAfterLoop, kInCase };
        uint32_t m_block = kInEntry;
        // A place in the entry block, the loop header and the dispatch block
        // ahead of where each branches on to the blocks it dominates.
        size_t m_blockEnd[3]{};
        void PlaceRecordLoads();
        Id m_position = 0;
        Id m_vertexIndex = 0;         // the index the sequencer puts in r0.x
        Id m_interpolators[kInterpolatorCount]{};
        Id m_pointSize = 0;
        Id m_colours[4]{};
        // A pixel program that exports its depth (the x of export 61): gl_FragDepth, the
        // pixel's own position, and the depth as the program has it so far, a function
        // variable -- the rasteriser's until an export runs -- written to gl_FragDepth once,
        // at the program's end.
        Id m_fragDepth = 0, m_fragCoord = 0, m_depth = 0;
        Id m_frontFacing = 0;           // gl_FrontFacing, for the generated parameter
        bool m_debug = false;           // MW2_DEBUG_PS names this program
        Id m_debugValue = 0;            // the register it captures, a function variable
        bool m_textures[32]{};          // the slots sampled
        Id m_textureTypes[32]{};        // the sampled image a slot's fetches go through
        Id m_textureImageTypes[32]{};   // and the image behind it
        Id m_imageArrays[bindings::kImageKinds]{};   // set 1's image array, as each kind sampled
        Id m_samplers = 0;
        // A slot is only ever sampled at one dimensionality within one program.
        FetchDimension m_textureDimensions[32]{};
        // Where a pixel program's slot is among the record's texels
        // (bindings::kRecordPixelTexels), counted from the first.
        uint32_t m_slotTexel[32]{};
        Id m_arena = 0;               // the frame arena, as dwords
        Id m_arenaFloats = 0;         // and as vec4
        Id m_arenaTexels = 0;         // or, for a vertex program's vec4, a texel buffer of them
        Id m_arenaWords4 = 0;         // and one of four dwords a texel
        Id m_uint4 = 0;
        // The two texels of the vertex's draw table entry (bindings::kTableTexelWords).
        Id m_entry[2]{};
        Id m_pixelConstants = 0;      // a pixel program's 256 float constants as a uniform block
        bool m_linear = false;        // true if control flow has no loops, jumps or calls
        bool m_forwardJumpsOnly = false; // true if control flow has only forward jumps (acyclic, no loops)
        // True if its only jumps are backward ones, each on a condition and
        // each span inside or clear of every other: loops, lowered to loops.
        // m_loopEnd[i] is then the jump that closes the loop opening at
        // control flow instruction i, or 0.
        bool m_loopsOnly = false;
        std::vector<uint32_t> m_loopEnd;
        // True if its jumps all go forward and some span crosses another's:
        // the title's if/else, a jump over the first arm and one out of it
        // over the second. m_jumpTaken[i] is then a variable for the jump at
        // control flow instruction i: whether it was reached and taken.
        bool m_forwardCrossing = false;
        std::vector<Id> m_jumpTaken;
        void EmitCrossingJumps();
        // True if its only loops are the sequencer's own (loop_start ...
        // loop_end), each closing inside the one around it, none a repeat
        // and none ending the program inside it: each a structured loop.
        // m_loopClose[i] is then the loop_end of the loop_start at control
        // flow instruction i, or 0, and m_loopCounters[i] its iterator.
        bool m_sequencerLoops = false;
        std::vector<uint32_t> m_loopClose;
        std::vector<Id> m_loopCounters;
        bool Structured() const { return m_forwardJumpsOnly || m_loopsOnly || m_forwardCrossing || m_sequencerLoops; }
        // The blocks the forward jumps open when they are lowered to
        // selections, and the loops theirs (block kInCase + its place here):
        // a block that dominates it, how deep it is under the entry block,
        // and for one that branches on, the place ahead of that branch.
        struct JumpBlock { uint32_t parent; uint32_t depth; size_t end; };
        std::vector<JumpBlock> m_jumpBlocks;

        // Sequencer state, in function variables because the dispatch loop reads
        // and writes it across blocks.
        Id m_pc = 0;                  // which control flow instruction is next
        Id m_addressRegister = 0;     // aL, the loop address register
        Id m_a0 = 0;                  // a0, set by the maxa family
        Id m_lod = 0;                 // the level of detail setTexLOD wrote
        // What setGradientH and setGradientV wrote, three floats each. Only a
        // program that has one of the two has the variables.
        Id m_gradients[2] = { 0, 0 };
        bool m_haveGradients = false;
        Id m_killed = 0;              // pointer to a Function bool
        bool m_haveKill = false;
        Id m_loopDepth = 0, m_loopIterators = 0, m_loopIds = 0;
        Id m_callDepth = 0, m_callStack = 0;
        // A mini fetch reuses the address the preceding full fetch computed, and the
        // two need not share a basic block, so it lives in a variable.
        Id m_lastFetchBase = 0;         // pointer to a Function uint
        Id m_lastFetchEndian = 0;       // the fetch constant's endianness, 2 bits
        bool m_haveFetchBase = false;   // whether any full fetch precedes
        // With texels: whether the last full fetch's data is fetched as
        // texels of four dwords, the texel its vertex starts at, and the
        // texels fetched of that vertex, by how far in they are.
        bool m_fetchTexels = false;
        Id m_dataTexel = 0;
        std::map<uint32_t, Id> m_dataTexels;

        // What the previous scalar produced, for the *_prev family. A variable,
        // not an SSA value: producer and reader can be in different blocks.
        Id m_previousScalar = 0;        // pointer to a Function float
        bool m_havePreviousScalar = false;

        // Xenos predication is not branching: the instruction runs and its write
        // is suppressed, so it maps to a select on every store.
        Id m_predicate = 0;                 // pointer to a Function bool
        Id m_condition = 0;                 // bool value, or 0 for unconditional
        Id m_bool = 0;
        std::vector<Id> m_entryInterface;
    };

    void Translator::Fail(const char* what, uint32_t value)
    {
        if (!m_result.error.empty()) return;      // keep the first failure
        char text[128];
        std::snprintf(text, sizeof text, "%s %u is not translated yet", what, value);
        m_result.error = text;
    }

    Id Translator::Emit(Op op, Id type, std::initializer_list<uint32_t> operands)
    {
        Id id = m_module.Allocate();
        std::vector<uint32_t> all{ type, id };
        all.insert(all.end(), operands.begin(), operands.end());
        auto& code = m_module.Code();
        code.push_back(Head(op, uint32_t(all.size()) + 1));
        code.insert(code.end(), all.begin(), all.end());
        // A vertex program's arithmetic is done as written, never fused or
        // reordered: the title draws its world twice -- depth alone with one
        // program, then lit with another under a GEQUAL test -- and the two
        // must arrive at the same depth for the same vertex, as the console's
        // one arithmetic unit does. A driver that contracts a multiply and an
        // add in one of them and not the other puts the lit surface a step
        // behind its own depth, and it is rejected whole.
        if (m_type == shader::Type::Vertex &&
            (op == Op::FAdd || op == Op::FSub || op == Op::FMul || op == Op::FDiv ||
             op == Op::VectorTimesScalar))
            Module::Emit(m_module.Decorations(), Op::Decorate,
                         { id, uint32_t(Decoration::NoContraction) });
        Relax(id, type);
        return id;
    }

    // A result of the instruction's own arithmetic, where it may be worked
    // out in sixteen bits: floats alone.
    void Translator::Relax(Id id, Id type)
    {
        if (!m_relax || (type != m_float && type != m_float4 && type != m_module.Float2() && type != m_module.Float3()))
            return;
        Module::Emit(m_module.Decorations(), Op::Decorate, { id, uint32_t(Decoration::RelaxedPrecision) });
    }

    // Which instructions may be worked out in sixteen bits (m_relaxAt). The
    // program is read backwards from its end, keeping which components of
    // which temporaries are still to reach a texture's coordinates, its
    // gradients or its level of detail, or an export that is not a colour:
    // an instruction that writes one of those keeps its precision, and so
    // does all it reads. Only a program that runs straight through: with a
    // jump or a loop in it, or a temporary addressed by the loop counter,
    // nothing is relaxed.
    void Translator::FindPrecise()
    {
        m_relaxAt.assign(m_count / 3, 0);
        if (!m_relaxed || !m_linear) return;
        struct At { size_t at; bool fetch, always; };
        std::vector<At> order;
        for (const ControlFlow& cf : m_flow)
        {
            if (!cf.IsExec()) continue;
            const bool always = cf.Opcode() == ControlFlowOpcode::Exec || cf.Opcode() == ControlFlowOpcode::ExecEnd;
            for (uint32_t n = 0; n < cf.Count(); n++)
            {
                const size_t at = size_t(cf.Address() + n) * 3;
                if (at + 3 > m_count) return;
                order.push_back({ at, cf.IsFetch(n), always });
            }
        }
        // A bit a component: 4 * register + component.
        std::bitset<4 * kTempRegisterCount> precise;
        const auto any = [&](uint32_t reg, uint32_t mask) {
            for (uint32_t c = 0; c < 4; c++)
                if ((mask & (1u << c)) && precise[4 * reg + c]) return true;
            return false;
        };
        const auto set = [&](uint32_t reg, uint32_t mask, bool to) {
            for (uint32_t c = 0; c < 4; c++)
                if (mask & (1u << c)) precise[4 * reg + c] = to;
        };
        // The scalar unit's result, kept for a later instruction that needs it precise.
        bool scalarPrecise = false;
        std::vector<uint8_t> relax(m_count / 3, 0);
        for (size_t i = order.size(); i-- > 0;)
        {
            const At& now = order[i];
            if (now.fetch)
            {
                const Fetch f{ m_words[now.at], m_words[now.at + 1], m_words[now.at + 2] };
                const uint32_t source = f.SourceRegister() & (kTempRegisterCount - 1);
                switch (f.Opcode())
                {
                case FetchOpcode::TextureFetch:
                case FetchOpcode::GetWeights:
                case FetchOpcode::GetComputedLod:
                case FetchOpcode::GetGradients:
                case FetchOpcode::GetBorderColourFrac:
                {
                    const uint32_t dest = f.DestRegister() & (kTempRegisterCount - 1);
                    uint32_t written = 0;
                    for (uint32_t c = 0; c < 4; c++)
                        if (f.DestComponent(c) < 6) written |= 1u << c;
                    relax[now.at / 3] = f.Opcode() == FetchOpcode::TextureFetch && !any(dest, written);
                    if (now.always && !f.IsPredicated()) set(dest, written, false);
                    set(source, 0xF, true);
                    break;
                }
                case FetchOpcode::SetLod:
                case FetchOpcode::SetGradientsH:
                case FetchOpcode::SetGradientsV:
                    set(source, 0xF, true);
                    break;
                default:
                    return;
                }
                continue;
            }
            const Alu op{ m_words[now.at], m_words[now.at + 1], m_words[now.at + 2] };
            for (uint32_t s = 1; s <= 3; s++)
                if (op.SourceIsTemp(s) && (op.SourceRegister(s) & 0x40)) return;
            bool needed;
            if (op.IsExport()) needed = op.VectorDest() >= 4;
            else
            {
                if (op.VectorDestRelative() || op.ScalarDestRelative()) return;
                const uint32_t vector = op.VectorDest() & (kTempRegisterCount - 1);
                const uint32_t scalar = op.ScalarDest() & (kTempRegisterCount - 1);
                const bool scalarNeeded = any(scalar, op.ScalarWriteMask());
                needed = any(vector, op.VectorWriteMask()) || scalarNeeded;
                if (now.always && !op.IsPredicated())
                {
                    set(vector, op.VectorWriteMask(), false);
                    set(scalar, op.ScalarWriteMask(), false);
                }
                if (op.Scalar() == ScalarOpcode::RetainPrev && scalarNeeded) scalarPrecise = true;
            }
            if (op.Scalar() != ScalarOpcode::RetainPrev && scalarPrecise)
            {
                needed = true;
                scalarPrecise = false;
            }
            // What decides whether there is a pixel, or which way the program goes.
            if (op.VectorActs()) needed = true;
            relax[now.at / 3] = !needed;
            if (needed)
                for (uint32_t s = 1; s <= 3; s++)
                    if (op.SourceIsTemp(s)) set(op.SourceRegister(s) & 0x3F, 0xF, true);
        }
        m_relaxAt = std::move(relax);
    }

    Id Translator::Glsl450(Glsl instruction, Id type, std::initializer_list<uint32_t> operands)
    {
        Id id = m_module.Allocate();
        std::vector<uint32_t> all{ type, id, m_module.GlslSet(), uint32_t(instruction) };
        all.insert(all.end(), operands.begin(), operands.end());
        auto& code = m_module.Code();
        code.push_back(Head(Op::ExtInst, uint32_t(all.size()) + 1));
        code.insert(code.end(), all.begin(), all.end());
        Relax(id, type);
        return id;
    }


    bool Translator::DecodeControlFlow()
    {
        size_t i = 0;
        while (i + 3 <= m_count && m_flow.size() < 512)
        {
            ControlFlow first, second;
            UnpackControlFlow(m_words[i], m_words[i + 1], m_words[i + 2], first, second);
            i += 3;
            for (const ControlFlow& cf : { first, second })
            {
                m_flow.push_back(cf);
                if (cf.IsEnd()) return true;
            }
        }
        m_result.error = "control flow does not terminate";
        return false;
    }


    // What the program uses, read before anything is emitted: the interface is
    // declared up front, and some of it -- whether a mini fetch has an address
    // to reuse -- is a property of the whole program, not of the instruction.
    void Translator::Analyze()
    {
        m_linear = true;
        m_forwardJumpsOnly = true;
        uint32_t jumps = 0;
        bool allForward = true, jumpsAlone = true;
        // Where the last forward jump lands: a jump from inside its span would
        // need a selection that is not nested in the first one's.
        uint32_t jumpEnd = 0;
        for (uint32_t i = 0; i < m_flow.size(); i++)
        {
            const ControlFlow& cf = m_flow[i];
            switch (cf.Opcode())
            {
            case ControlFlowOpcode::Nop:
            case ControlFlowOpcode::Alloc:
            case ControlFlowOpcode::MarkVsFetchDone:
            case ControlFlowOpcode::Exec:
            case ControlFlowOpcode::ExecEnd:
            case ControlFlowOpcode::CondExec:
            case ControlFlowOpcode::CondExecEnd:
            case ControlFlowOpcode::CondExecPred:
            case ControlFlowOpcode::CondExecPredEnd:
            case ControlFlowOpcode::CondExecPredClean:
            case ControlFlowOpcode::CondExecPredCleanEnd:
                break;
            case ControlFlowOpcode::CondJmp:
                m_linear = false;
                jumps++;
                if (cf.Target() <= i) allForward = false;
                if (cf.Target() <= i || i < jumpEnd)
                    m_forwardJumpsOnly = false; // backward jump, self-loop or overlapping jump
                jumpEnd = cf.Target();
                break;
            default:
                m_linear = false;
                m_forwardJumpsOnly = false;
                jumpsAlone = false;
                break;
            }
        }
        if (jumps == 0 && m_linear)
            m_forwardJumpsOnly = false;
        // Forward jumps that cross. Black Ops III's lit surfaces are full of
        // them: 30 of the 295 shaders of a match on Shadows of Evil, in 65
        // draws of the scene a frame, which through the dispatcher were 26 of
        // an Adreno 650's 39 ms a frame (23 frames a second; 58 with those
        // draws left out).
        m_forwardCrossing = jumps != 0 && allForward && jumpsAlone && !m_forwardJumpsOnly;

        // Backward jumps alone. A loop of the title's own (Black Ops III's
        // glow behind the weapon in the zombies' HUD is two, 11 by 11 turns
        // of 26 control flow instructions) went 3,200 times round the
        // dispatcher for each pixel: 32 ms of an Adreno 650's frame for two
        // quads of 40 by 34 pixels, and half an RTX 5080's.
        m_loopsOnly = jumps != 0;
        m_loopEnd.assign(m_flow.size(), 0);
        for (uint32_t i = 0; i < m_flow.size() && m_loopsOnly; i++)
        {
            const ControlFlow& cf = m_flow[i];
            switch (cf.Opcode())
            {
            case ControlFlowOpcode::Nop:
            case ControlFlowOpcode::Alloc:
            case ControlFlowOpcode::MarkVsFetchDone:
            case ControlFlowOpcode::Exec:
            case ControlFlowOpcode::ExecEnd:
            case ControlFlowOpcode::CondExec:
            case ControlFlowOpcode::CondExecEnd:
            case ControlFlowOpcode::CondExecPred:
            case ControlFlowOpcode::CondExecPredEnd:
            case ControlFlowOpcode::CondExecPredClean:
            case ControlFlowOpcode::CondExecPredCleanEnd:
                break;
            case ControlFlowOpcode::CondJmp:
                // One loop to an opening, and a condition to leave it by.
                if (cf.Target() >= i || cf.IsUnconditional() || m_loopEnd[cf.Target()]) m_loopsOnly = false;
                else m_loopEnd[cf.Target()] = i;
                break;
            default:
                m_loopsOnly = false;
                break;
            }
        }
        // A loop that opens inside another closes inside it.
        for (uint32_t outer = 0; outer < m_flow.size() && m_loopsOnly; outer++)
            for (uint32_t inner = outer + 1; inner < m_loopEnd[outer]; inner++)
                if (m_loopEnd[inner] > m_loopEnd[outer]) m_loopsOnly = false;

        // The sequencer's own loops alone. Through the dispatcher a Mali's
        // compiler took 87 to 114 s over a pixel program of three of them
        // (Call of Duty 4's water in The Bog, on a K56's Mali-G57; an
        // Adreno's 0.1 s), and every pipeline after it waited behind that
        // one creation (vk::pipeline::OneCreation), the frame's surfaces
        // undrawn for as long.
        m_sequencerLoops = !m_linear;
        m_loopClose.assign(m_flow.size(), 0);
        std::vector<uint32_t> open;
        for (uint32_t i = 0; i < m_flow.size() && m_sequencerLoops; i++)
        {
            const ControlFlow& cf = m_flow[i];
            switch (cf.Opcode())
            {
            case ControlFlowOpcode::Nop:
            case ControlFlowOpcode::Alloc:
            case ControlFlowOpcode::MarkVsFetchDone:
            case ControlFlowOpcode::Exec:
            case ControlFlowOpcode::ExecEnd:
            case ControlFlowOpcode::CondExec:
            case ControlFlowOpcode::CondExecEnd:
            case ControlFlowOpcode::CondExecPred:
            case ControlFlowOpcode::CondExecPredEnd:
            case ControlFlowOpcode::CondExecPredClean:
            case ControlFlowOpcode::CondExecPredCleanEnd:
                if (cf.IsEnd() && !open.empty()) m_sequencerLoops = false;
                break;
            case ControlFlowOpcode::LoopStart:
                if (cf.IsRepeat() || open.size() == kLoopStackDepth) m_sequencerLoops = false;
                open.push_back(i);
                break;
            case ControlFlowOpcode::LoopEnd:
            {
                if (open.empty()) { m_sequencerLoops = false; break; }
                const uint32_t start = open.back();
                open.pop_back();
                // Skipped, the loop goes on after its end; round again, to
                // the instruction after its start.
                if (m_flow[start].LoopId() != cf.LoopEndId() || m_flow[start].Target() != i + 1 ||
                    cf.Target() != start + 1)
                    m_sequencerLoops = false;
                m_loopClose[start] = i;
                break;
            }
            default:
                m_sequencerLoops = false;
                break;
            }
        }
        if (!open.empty()) m_sequencerLoops = false;

        uint32_t lastSlot = bindings::kFetchSlots;
        uint32_t offTexels[3]{};
        for (const ControlFlow& cf : m_flow)
        {
            if (!cf.IsExec()) continue;
            for (uint32_t n = 0; n < cf.Count(); n++)
            {
                const size_t at = size_t(cf.Address() + n) * 3;
                if (at + 3 > m_count) continue;
                if (cf.IsFetch(n))
                {
                    Fetch f{ m_words[at], m_words[at + 1], m_words[at + 2] };
                    // A fetch reads its coordinates from a temporary, and for
                    // a pixel shader that is an input like any other read
                    // below: often the only read of that interpolator.
                    if (m_type == shader::Type::Pixel && f.SourceRegister() < kInterpolatorCount)
                        m_result.interpolatorMask |= 1u << f.SourceRegister();
                    if (f.Opcode() == FetchOpcode::TextureFetch || f.Opcode() == FetchOpcode::GetWeights
                        || f.Opcode() == FetchOpcode::GetComputedLod)
                    {
                        const uint32_t slot = f.ConstantIndex() & 31;
                        m_result.textureMask |= 1u << slot;
                        // A slot is one image type for the whole program. Where
                        // one fetch reads it as a volume and another along two
                        // axes (Black Ops III asks a volume for its weights so),
                        // it is a volume: the last fetch used to decide, and the
                        // other fetch's code was not valid SPIR-V for the image.
                        if (m_textureDimensions[slot] != FetchDimension::D3)
                            m_textureDimensions[slot] = f.Dimension();
                    }
                    else if (f.Opcode() == FetchOpcode::SetGradientsH || f.Opcode() == FetchOpcode::SetGradientsV)
                        m_haveGradients = true;
                    else if (f.Opcode() == FetchOpcode::VertexFetch)
                    {
                        m_result.vertexFetchMask |= 1u << f.ConstantIndex();
                        // The full fetch that computes the address a mini fetch
                        // reuses sits in an earlier control flow instruction.
                        // Only a full one names a constant, and so a slot.
                        if (!f.IsMiniFetch() && f.MustBeOne())
                        {
                            m_haveFetchBase = true;
                            if (f.ConstantSelect() < 3)
                            {
                                m_result.vertexFetchSubs[f.ConstantSelect()] |= 1u << f.ConstantIndex();
                                const uint32_t pair = f.ConstantIndex() * 3 + f.ConstantSelect();
                                m_result.vertexFetchPairs[pair / 32] |= 1u << (pair % 32);
                                lastSlot = f.VertexFetchSlot();
                            }
                        }
                        // A mini fetch reuses the last full fetch's address, so its
                        // reach belongs to that slot.
                        if (lastSlot < bindings::kFetchSlots)
                        {
                            uint32_t& stride = m_result.vertexFetchStride[lastSlot];
                            uint32_t& tail = m_result.vertexFetchTail[lastSlot];
                            stride = std::max(stride, f.Stride());
                            tail = std::max(tail, uint32_t(std::max(f.Offset(), 0)) + 4);
                            // A vertex that is not a whole number of texels
                            // long, or a dword before its start, is not
                            // fetched as texels.
                            if (f.Offset() < 0 || (!f.IsMiniFetch() && f.Stride() % 4))
                                offTexels[lastSlot / 32] |= 1u << (lastSlot % 32);
                        }
                    }
                    continue;
                }
                Alu a{ m_words[at], m_words[at + 1], m_words[at + 2] };
                // A pixel shader receives the interpolators pre-loaded into the
                // low temporaries, so a temporary it reads is an input. It has to
                // declare every one the vertex shader might write, since the two
                // are translated apart and the pipeline matches them by location.
                if (m_type == shader::Type::Pixel)
                    for (uint32_t s = 1; s <= 3; s++)
                        if (a.SourceIsTemp(s))
                        {
                            const uint32_t reg = a.SourceRegister(s) & 0x3F;
                            if (reg < kInterpolatorCount) m_result.interpolatorMask |= 1u << reg;
                        }
                if (!a.IsExport()) continue;
                const uint32_t dest = a.VectorDest();
                if (m_type == shader::Type::Vertex)
                {
                    if (dest >= kExportMemoryAddress && dest <= kExportMemoryLast)
                        m_result.writesMemory = true;
                }
                else
                {
                    if (dest < 4) m_result.colourMask |= 1u << dest;
                    else if (dest == kExportDepth) m_result.writesDepth = true;
                }
            }
        }
        // The fetch constants whose data the program fetches four dwords a
        // texel: only where the data is the renderer's copy in host byte
        // order, which it can start at a texel, and the program is
        // straight-line (ReadTexelDword).
        if (m_texels && !m_exchange && m_linear)
            for (uint32_t i = 0; i < 3; i++)
                m_result.vertexFetchTexels[i] = m_result.vertexFetchPairs[i] & ~offTexels[i];

        // And a vertex shader has to write every interpolator a pixel shader might
        // read: an input with no output behind it is invalid, and the pixel side
        // counts more than any one vertex shader exports. So every vertex shader
        // exports all sixteen, zeroed until the program writes them -- sixty-four
        // components, inside the device's 128.
        if (m_type == shader::Type::Vertex)
            m_result.interpolatorMask = (1u << kInterpolatorCount) - 1;
    }

    // A block holding one array: `count` elements of `element`, `stride` bytes
    // apart. With `count` 0 the array is unsized and the block a read-only
    // storage buffer, spelt as SPIR-V 1.0 spelt one -- a BufferBlock struct in
    // the Uniform storage class -- which 1.3 still accepts.
    Id Translator::DeclareArrayBlock(Id element, uint32_t count, uint32_t stride, uint32_t set,
                                     uint32_t binding, const char* name)
    {
        const bool storage = count == 0;
        Id array = storage ? m_module.RuntimeArrayOf(element) : m_module.ArrayOf(element, count);
        Module::Emit(m_module.Decorations(), Op::Decorate,
                     { array, uint32_t(Decoration::ArrayStride), stride });
        Id block = m_module.Allocate();
        Module::Emit(m_module.Declarations(), Op::TypeStruct, { block, array });
        Module::Emit(m_module.Decorations(), Op::Decorate,
                     { block, uint32_t(storage ? Decoration::BufferBlock : Decoration::Block) });
        Module::Emit(m_module.Decorations(), Op::MemberDecorate,
                     { block, 0, uint32_t(Decoration::Offset), 0 });
        if (storage)
            Module::Emit(m_module.Decorations(), Op::MemberDecorate,
                         { block, 0, uint32_t(Decoration::NonWritable) });
        Id pointer = m_module.Pointer(StorageClass::Uniform, block);
        Id variable = m_module.Allocate();
        Module::Emit(m_module.Declarations(), Op::Variable,
                     { pointer, variable, uint32_t(StorageClass::Uniform) });
        Module::Emit(m_module.Decorations(), Op::Decorate,
                     { variable, uint32_t(Decoration::DescriptorSet), set });
        Module::Emit(m_module.Decorations(), Op::Decorate,
                     { variable, uint32_t(Decoration::Binding), binding });
        Module::EmitString(m_module.Debug(), Op::Name, { variable }, name);
        return variable;
    }

    // The size the title gave a texture, from the size of the image bound for
    // it. They differ for a resolve's copy when the render targets are larger
    // than the title's: the copy is the frame's scale or the shadow maps'
    // times the surface each way, and the title's half texels and
    // unnormalised coordinates are still the surface's.
    Id Translator::GuestSize(Id size, uint32_t slot, uint32_t components)
    {
        if (!m_scaled) return size;
        auto member = [&](uint32_t i, Id type) {
            return type == m_float ? RecordFloat(bindings::kRecordScaled + i)
                                   : RecordWord(bindings::kRecordScaled + i);
        };
        auto bound = [&](Id mask) {
            return Emit(Op::INotEqual, m_bool,
                        { Emit(Op::BitwiseAnd, m_uint, { mask, m_module.ConstantU(1u << slot) }),
                          m_module.ConstantU(0) });
        };
        Id frame = Emit(Op::Select, m_float,
                        { bound(member(0, m_uint)), member(2, m_float), m_module.ConstantF(1.0f) });
        Id factor = Emit(Op::Select, m_float, { bound(member(1, m_uint)), member(3, m_float), frame });
        return Emit(Op::VectorTimesScalar,
                    components == 3 ? m_module.Float3() : m_module.Float2(), { size, factor });
    }

    void Translator::DeclareInterface()
    {
        m_void = m_module.Void();
        m_float = m_module.Float();
        m_float4 = m_module.Float4();
        m_bool = m_module.Bool();
        m_bool4 = m_module.Vector(m_bool, 4);
        m_uint = m_module.Int(false);
        m_int = m_module.Int(true);

        const Id pointerInputFloat4 = m_module.Pointer(StorageClass::Input, m_float4);
        const Id pointerOutputFloat4 = m_module.Pointer(StorageClass::Output, m_float4);

        // Every constant is read from the frame arena, at the offset the draw's
        // record holds for its block (bindings.h).
        m_arena = DeclareArrayBlock(m_uint, 0, 4, bindings::kArenaSet, bindings::kArenaBinding,
                                    "arena");
        // The same memory as texels of a buffer view: four floats, and four
        // dwords (bindings::kArenaTexels, kArenaTexelWords).
        const auto view = [this](Id sampled, uint32_t binding, const char* name) {
            m_module.RequireCapability(kCapabilitySampledBuffer);
            const Id variable = m_module.Allocate();
            Module::Emit(m_module.Declarations(), Op::Variable,
                         { m_module.Pointer(StorageClass::UniformConstant, m_module.Image(sampled, kDimBuffer)),
                           variable, uint32_t(StorageClass::UniformConstant) });
            Module::Emit(m_module.Decorations(), Op::Decorate,
                         { variable, uint32_t(Decoration::DescriptorSet), bindings::kArenaSet });
            Module::Emit(m_module.Decorations(), Op::Decorate,
                         { variable, uint32_t(Decoration::Binding), binding });
            Module::EmitString(m_module.Debug(), Op::Name, { variable }, name);
            return variable;
        };
        if (m_texels)
        {
            m_arenaTexels = view(m_float, bindings::kArenaTexels, "arena_texels");
            m_arenaWords4 = view(m_uint, bindings::kArenaTexelWords, "arena_words4");
            m_uint4 = m_module.Vector(m_uint, 4);
        }
        else
            m_arenaFloats = DeclareArrayBlock(m_float4, 0, 16, bindings::kArenaSet,
                                              bindings::kArenaFloats, "arena_floats");
        if (m_pixelTexels && m_type == shader::Type::Pixel)
        {
            m_arenaWords4 = view(m_uint, bindings::kArenaTexelWords, "arena_words4");
            m_uint4 = m_module.Vector(m_uint, 4);
        }
        if (m_uniformConstants)
            m_pixelConstants = DeclareArrayBlock(m_float4, bindings::kFloatConstants, 16, bindings::kArenaSet,
                                                 bindings::kPixelConstants, "pixel_constants");

        // Xenos can be told to skip the viewport transform, and then a vertex
        // program emits window coordinates itself -- D3D9's XYZRHW, a
        // pre-transformed vertex. Vulkan has no such mode: whatever a program
        // writes is clipped against w before any viewport is applied, so a
        // vertex at window x = 960 with w = 1 is outside the clip volume and the
        // primitive it belongs to is thrown away entirely. MW2 clears colour and
        // depth with exactly that, which is why the clears were measured
        // colouring nought and two samples of the 1228800 a frame holds.
        //
        // So the conversion happens here, as Xenia does it: the position is
        // multiplied and offset on the way out by a transform in the draw's
        // record. With the viewport transform on it is the identity and costs a
        // multiply-add; with it off it is `ndc = 2 * window / size - 1`, scaled
        // by w so it survives the perspective divide.
        //
        // The alpha test is fixed-function on the console and does not exist in
        // Vulkan at all, so the comparison has to be in the shader. Its function
        // and reference are register state, not shader state -- the same program
        // is drawn with the test on and off -- so they are in the record too,
        // rather than making a pipeline of their own for every reference value.
        // Then two to the power of RB_COLOR_INFO's exponent bias, and non-zero
        // when the colour target is 8_8_8_8_GAMMA.
        //
        // The record is found through the draw table the hardware draw's
        // base vertex names, and the vertex stage passes it on flat
        // (bindings.h).
        {
            const Id pointerUint = m_module.Pointer(
                m_type == shader::Type::Vertex ? StorageClass::Output : StorageClass::Input, m_uint);
            auto flat = [&](Id variable, bool input) {
                Module::Emit(m_module.Declarations(), Op::Variable,
                             { pointerUint, variable,
                               uint32_t(input ? StorageClass::Input : StorageClass::Output) });
                Module::Emit(m_module.Decorations(), Op::Decorate,
                             { variable, uint32_t(Decoration::Location), bindings::kRecordLocation });
                Module::Emit(m_module.Decorations(), Op::Decorate,
                             { variable, uint32_t(Decoration::Flat) });
                Module::EmitString(m_module.Debug(), Op::Name, { variable }, "record");
                m_entryInterface.push_back(variable);
            };
            if (m_type == shader::Type::Vertex)
            {
                m_module.RequireCapability(kCapabilityDrawParameters);
                m_baseVertex = m_module.Allocate();
                Module::Emit(m_module.Declarations(), Op::Variable,
                             { m_module.Pointer(StorageClass::Input, m_int), m_baseVertex,
                               uint32_t(StorageClass::Input) });
                Module::Emit(m_module.Decorations(), Op::Decorate,
                             { m_baseVertex, uint32_t(Decoration::BuiltIn),
                               uint32_t(BuiltIn::BaseVertex) });
                Module::EmitString(m_module.Debug(), Op::Name, { m_baseVertex }, "base_vertex");
                m_entryInterface.push_back(m_baseVertex);
                m_recordOutput = m_module.Allocate();
                flat(m_recordOutput, false);
            }
            else
            {
                // What the waterfall takes one record for a pass with
                // (EmitBody).
                if (m_waterfall)
                {
                    m_module.RequireCapability(kCapabilityGroupNonUniform);
                    m_module.RequireCapability(kCapabilityGroupNonUniformBallot);
                }
                m_recordInput = m_module.Allocate();
                flat(m_recordInput, true);
            }
        }

        uint32_t texels = 0;
        for (uint32_t slot = 0; slot < 32; slot++)
        {
            if (!(m_result.textureMask & (1u << slot))) continue;
            // Dimensionality comes from the fetch. A cube map is a cube, sampled
            // by the direction its face and coordinates stand for.
            // A 1D fetch samples a 2D image at v = 0: the texture cache makes
            // every 1D texture a 2D image one row tall, and a slot may be bound
            // to a 2D texture the program only ever reads along a line, so a 1D
            // type here was a view-type mismatch on every such draw.
            uint32_t dim = 1;   // SPIR-V Dim: 1 = 2D, 2 = 3D, 3 = Cube
            switch (m_textureDimensions[slot])
            {
            case FetchDimension::D3:   dim = 2; break;
            case FetchDimension::Cube: dim = 3; break;
            default:                   dim = 1; break;
            }
            const uint32_t kind = dim == 2 ? 2 : dim == 3 ? 1 : 0;
            m_result.textureKinds[slot] = uint8_t(kind);
            // One texel of the record a slot, and a volume's depth in a
            // second (bindings::kRecordPixelTexels).
            m_slotTexel[slot] = texels;
            texels += kind == 2 ? 2 : 1;
            Id image = m_module.Image(m_float, dim, false);
            m_textureImageTypes[slot] = image;
            m_textureTypes[slot] = m_module.SampledImage(image);
            m_textures[slot] = true;
            // Set 1's image array, as this kind, and the samplers (bindings.h).
            // Every kind's variable names the same binding.
            auto declare = [&](Id element, uint32_t count, uint32_t binding, const char* name) {
                Id pointer = m_module.Pointer(StorageClass::UniformConstant,
                                              m_module.ArrayOf(element, count));
                Id variable = m_module.Allocate();
                Module::Emit(m_module.Declarations(), Op::Variable,
                             { pointer, variable, uint32_t(StorageClass::UniformConstant) });
                Module::Emit(m_module.Decorations(), Op::Decorate,
                             { variable, uint32_t(Decoration::DescriptorSet), bindings::kTextureSet });
                Module::Emit(m_module.Decorations(), Op::Decorate,
                             { variable, uint32_t(Decoration::Binding), binding });
                Module::EmitString(m_module.Debug(), Op::Name, { variable }, name);
                return variable;
            };
            if (!m_imageArrays[kind])
                m_imageArrays[kind] = declare(image, m_images, bindings::kImages,
                                              kind == 2 ? "volumes" : kind == 1 ? "cubes" : "images");
            if (!m_samplers)
                m_samplers = declare(m_module.Sampler(), bindings::kSamplerCount,
                                     bindings::kSamplers, "samplers");
            // Before SPIR-V 1.4 the entry point's interface lists only Input and
            // Output variables.
        }
        if (m_pixelTexels && m_type == shader::Type::Pixel) m_result.textureTexels = texels;

        for (uint32_t i = 0; i < kInterpolatorCount; i++)
        {
            if (!(m_result.interpolatorMask & (1u << i))) continue;
            const bool input = m_type == shader::Type::Pixel;
            Id variable = m_module.Allocate();
            Module::Emit(m_module.Declarations(), Op::Variable,
                         { input ? pointerInputFloat4 : pointerOutputFloat4, variable,
                           uint32_t(input ? StorageClass::Input : StorageClass::Output) });
            Module::Emit(m_module.Decorations(), Op::Decorate,
                         { variable, uint32_t(Decoration::Location), i });
            m_interpolators[i] = variable;
            m_entryInterface.push_back(variable);
        }

        if (m_type == shader::Type::Vertex)
        {
            m_position = m_module.Allocate();
            Module::Emit(m_module.Declarations(), Op::Variable,
                         { pointerOutputFloat4, m_position, uint32_t(StorageClass::Output) });
            Module::Emit(m_module.Decorations(), Op::Decorate,
                         { m_position, uint32_t(Decoration::BuiltIn), uint32_t(BuiltIn::Position) });
            // The same position from every program that computes it the same
            // way (see Emit): the depth pass and the lit pass are two. Until
            // December 2026 the decoration written here was number 0, which
            // is RelaxedPrecision and not Invariant (18), and no module had
            // the latter. On a Mali-G57 (r41p0, a K56) the middle meshes of
            // The Bog's palms were then drawn with black holes in their
            // fronds, and are whole with it (the black along that level's
            // horizon is something else and still there). The Mali form of
            // the module (finitePosition) says Invariant; the others keep the
            // word they had, so that they stay byte for byte what those
            // devices have compiled and cached.
            Module::Emit(m_module.Decorations(), Op::Decorate,
                         { m_position, uint32_t(m_finitePosition ? Decoration::Invariant
                                                                 : Decoration::RelaxedPrecision) });
            m_entryInterface.push_back(m_position);

            // A point list needs a point size written, and the program's own
            // export of one is not honoured yet; one pixel is Vulkan's default.
            const Id pointerOutputFloat = m_module.Pointer(StorageClass::Output, m_float);
            m_pointSize = m_module.Allocate();
            Module::Emit(m_module.Declarations(), Op::Variable,
                         { pointerOutputFloat, m_pointSize, uint32_t(StorageClass::Output) });
            Module::Emit(m_module.Decorations(), Op::Decorate,
                         { m_pointSize, uint32_t(Decoration::BuiltIn), uint32_t(BuiltIn::PointSize) });
            m_entryInterface.push_back(m_pointSize);

            // Xenos has no vertex input stage: the sequencer puts the index of the vertex
            // being shaded into r0.x as a float, and the program's own fetch computes an
            // address from it. Without this every vertex fetches vertex zero, collapsing
            // every primitive to a point.
            Id pointerInputInt = m_module.Pointer(StorageClass::Input, m_int);
            m_vertexIndex = m_module.Allocate();
            Module::Emit(m_module.Declarations(), Op::Variable,
                         { pointerInputInt, m_vertexIndex, uint32_t(StorageClass::Input) });
            Module::Emit(m_module.Decorations(), Op::Decorate,
                         { m_vertexIndex, uint32_t(Decoration::BuiltIn),
                           uint32_t(BuiltIn::VertexIndex) });
            Module::EmitString(m_module.Debug(), Op::Name, { m_vertexIndex }, "vertex_index");
            m_entryInterface.push_back(m_vertexIndex);
        }
        else
        {
            // Only the targets the program writes: an output left undefined would feed
            // the blender with whatever was in the register.
            for (uint32_t i = 0; i < 4; i++)
            {
                if (!(m_result.colourMask & (1u << i))) continue;
                m_colours[i] = m_module.Allocate();
                Module::Emit(m_module.Declarations(), Op::Variable,
                             { pointerOutputFloat4, m_colours[i], uint32_t(StorageClass::Output) });
                Module::Emit(m_module.Decorations(), Op::Decorate,
                             { m_colours[i], uint32_t(Decoration::Location), i });
                m_entryInterface.push_back(m_colours[i]);
            }
            const auto builtIn = [&](StorageClass storage, Id type, BuiltIn which) {
                const Id variable = m_module.Allocate();
                Module::Emit(m_module.Declarations(), Op::Variable,
                             { m_module.Pointer(storage, type), variable, uint32_t(storage) });
                Module::Emit(m_module.Decorations(), Op::Decorate,
                             { variable, uint32_t(Decoration::BuiltIn), uint32_t(which) });
                m_entryInterface.push_back(variable);
                return variable;
            };
            // And the depth, where the program exports one: gl_FragDepth takes the
            // rasteriser's place in the depth test and the depth write.
            if (m_result.writesDepth) m_fragDepth = builtIn(StorageClass::Output, m_float, BuiltIn::FragDepth);
            // The pixel's own position, for that and for the generated parameter.
            const bool generated = m_paramGen != shader::kNoParamGen;
            if (m_result.writesDepth || generated)
                m_fragCoord = builtIn(StorageClass::Input, m_float4, BuiltIn::FragCoord);
            if (generated) m_frontFacing = builtIn(StorageClass::Input, m_bool, BuiltIn::FrontFacing);
        }
    }


    Id Translator::LoadTemp(uint32_t reg)
    {
        return Emit(Op::Load, m_float4, { TempPointer(m_module.ConstantS(int32_t(reg & (kTempRegisterCount - 1)))) });
    }

    // The index is a value rather than a constant so that a destination
    // addressed relative to aL can use the same path.
    Id Translator::TempPointer(Id index)
    {
        Id pointer = m_module.Pointer(StorageClass::Function, m_float4);
        return Emit(Op::AccessChain, pointer, { m_temps, index });
    }

    Id Translator::TempIndex(uint32_t reg, bool relative)
    {
        if (!relative) return m_module.ConstantS(int32_t(reg & (kTempRegisterCount - 1)));
        Id at = Emit(Op::IAdd, m_int,
                     { Emit(Op::Load, m_int, { m_addressRegister }), m_module.ConstantS(int32_t(reg)) });
        return Emit(Op::Bitcast, m_int,
                    { Emit(Op::UMod, m_uint,
                           { Emit(Op::Bitcast, m_uint, { at }),
                             m_module.ConstantU(kTempRegisterCount) }) });
    }

    Id Translator::LoadConstant(uint32_t index)
    {
        const uint32_t at32 = index % kFloatConstantCount;
        // So the renderer can copy the window this program reads rather than
        // all 256 of them.
        m_result.constantsRead = std::max(m_result.constantsRead, at32 + 1);
        if (m_type == shader::Type::Vertex) return VertexConstant(at32);
        return PixelConstant(m_module.ConstantU(at32));
    }

    // The index is computed at run time, so it is wrapped into range rather
    // than masked at translation time.
    Id Translator::LoadConstantRelative(uint32_t index, bool useA0)
    {
        // The index is only known when the shader runs, so nothing can be left
        // out of the copy.
        m_result.addressedConstants = true;
        Id base = Emit(Op::Load, m_int, { useA0 ? m_a0 : m_addressRegister });
        Id at = Emit(Op::IAdd, m_int, { base, m_module.ConstantS(int32_t(index)) });
        Id wrapped = Emit(Op::UMod, m_uint,
                          { Emit(Op::Bitcast, m_uint, { at }),
                            m_module.ConstantU(kFloatConstantCount) });
        if (m_type == shader::Type::Vertex) return VertexConstantAt(wrapped);
        return PixelConstant(wrapped);
    }

    // Constant `window` (0-255) of a pixel program: in its uniform block, or
    // in the arena where the draw's record says the block is.
    Id Translator::PixelConstant(Id window)
    {
        if (m_uniformConstants)
            return Emit(Op::Load, m_float4,
                        { Emit(Op::AccessChain, m_module.Pointer(StorageClass::Uniform, m_float4),
                               { m_pixelConstants, m_module.ConstantS(0), window }) });
        return ArenaFloat4(Emit(Op::IAdd, m_uint,
                                { Emit(Op::ShiftRightLogical, m_uint,
                                       { ConstantBlock(bindings::kPixelFloats), m_module.ConstantU(2) }),
                                  window }));
    }

    // Where constant block `block` (bindings.h) is in the arena, in dwords, as
    // the draw's record says.
    Id Translator::ConstantBlock(uint32_t block)
    {
        return RecordWord(bindings::kRecordOffsets + block);
    }

    // Word `index` of the draw's record: one value for the whole program,
    // loaded where PlaceRecordLoads puts it once every read is known. One
    // value a vertex, that is, and one a pass of a pixel shader's waterfall
    // or a pixel without it: a hardware draw is many of the title's draws,
    // each with a record of its own. A pixel program that reads the arena
    // as texels takes the four words of bindings::kRecordPixel from their
    // texel.
    Id Translator::RecordWord(uint32_t index)
    {
        if (m_pixelTexels && m_type == shader::Type::Pixel &&
            index >= bindings::kRecordPixel && index < bindings::kRecordPixel + 4)
            return Emit(Op::CompositeExtract, m_uint,
                        { RecordTexel(bindings::kRecordPixel / 4), index - bindings::kRecordPixel });
        Id& word = m_recordWords[index];
        if (!word) word = m_module.Allocate();
        m_recordReads[index].push_back({ m_block, m_module.Code().size() });
        return word;
    }

    // Texel `texel` of the draw's record, four dwords, fetched once as a
    // word of it is loaded once.
    Id Translator::RecordTexel(uint32_t texel)
    {
        Id& value = m_recordWords[kTexelLoad + texel];
        if (!value) value = m_module.Allocate();
        m_recordReads[kTexelLoad + texel].push_back({ m_block, m_module.Code().size() });
        return value;
    }

    // Each record word's one load, in the narrowest block that dominates every
    // read of it -- the block all its reads are in, if they share one, else
    // the nearest block the blocks they are in all descend from -- and there
    // ahead of the first read. That is where a driver would sink a load made
    // in the entry block; RADV does, not every driver does, so none has to: a
    // straight-line program loads a word at its first read, and the
    // dispatcher in the one case that reads it, or at the top of the
    // iteration for several. Loading the words before the dispatcher's loop
    // instead, once a draw, kept each of them live across the whole loop, and
    // RADV spilled scalar registers in 1,089 pixel shaders.
    void Translator::PlaceRecordLoads()
    {
        // The blocks' dominator tree: the entry block, then the loop header,
        // which dominates the dispatch block and the block after the loop;
        // the dispatch block dominates the cases.
        // When forward jumps were lowered to selections instead, each block
        // one opened says which block dominates it (m_jumpBlocks), and so
        // does each a loop opened.
        const auto parent = [this](uint32_t block) -> uint32_t {
            if (Structured()) return block >= kInCase ? m_jumpBlocks[block - kInCase].parent : kInEntry;
            if (block >= kInCase) return kInDispatch;
            if (block == kInDispatch || block == kAfterLoop) return kInLoopHeader;
            return kInEntry;
        };
        const auto depth = [this](uint32_t block) -> uint32_t {
            if (Structured()) return block >= kInCase ? m_jumpBlocks[block - kInCase].depth : 0;
            if (block >= kInCase) return 3;
            if (block == kInDispatch || block == kAfterLoop) return 2;
            return block == kInLoopHeader ? 1 : 0;
        };
        const auto end = [this](uint32_t block) -> size_t {
            return Structured() && block >= kInCase ? m_jumpBlocks[block - kInCase].end : m_blockEnd[block];
        };
        struct Load { size_t at; uint32_t index; };
        std::vector<Load> loads;
        for (uint32_t index = 0; index < kPlacedWords; index++)
        {
            const std::vector<RecordRead>& reads = m_recordReads[index];
            if (reads.empty()) continue;
            uint32_t common = reads[0].block;
            for (const RecordRead& read : reads)
            {
                uint32_t block = read.block;
                while (depth(block) > depth(common)) block = parent(block);
                while (depth(common) > depth(block)) common = parent(common);
                while (block != common) { block = parent(block); common = parent(common); }
            }
            // The first read is in that block, or in one it dominates.
            loads.push_back({ reads[0].block == common ? reads[0].at : end(common), index });
        }
        // From the last place back, so the places before stay where they
        // were; of the loads for one place the highest word first, which
        // leaves it last there: a word of the constant table after the
        // record's word that says where the table is.
        std::sort(loads.begin(), loads.end(), [](const Load& a, const Load& b) {
            return a.at != b.at ? a.at > b.at : a.index > b.index;
        });
        auto& code = m_module.Code();
        for (const Load& load : loads)
        {
            std::vector<uint32_t> words;
            const Id at = m_module.Allocate(), pointer = m_module.Allocate();
            const bool ofTable = load.index >= kTableWord && load.index < kTexelLoad;
            m_result.loads[ofTable ? shader::kLoadConstantTable : shader::kLoadRecord]++;
            if (load.index >= kTexelLoad)
            {
                // The record starts at a texel.
                const Id first = m_module.Allocate(), image = m_module.Allocate();
                Module::Emit(words, Op::ShiftRightLogical, { m_uint, first, m_record, m_module.ConstantU(2) });
                Module::Emit(words, Op::IAdd, { m_uint, at, first, m_module.ConstantU(load.index - kTexelLoad) });
                Module::Emit(words, Op::Bitcast, { m_int, pointer, at });
                Module::Emit(words, Op::Load, { m_module.Image(m_uint, kDimBuffer), image, m_arenaWords4 });
                Module::Emit(words, Op::ImageFetch, { m_uint4, m_recordWords[load.index], image, pointer });
                code.insert(code.begin() + std::ptrdiff_t(load.at), words.begin(), words.end());
                continue;
            }
            if (ofTable)
                Module::Emit(words, Op::IAdd, { m_uint, at, m_recordWords[bindings::kRecordOffsets + bindings::kVertexFloats],
                                                m_module.ConstantU(load.index - kTableWord) });
            else
                Module::Emit(words, Op::IAdd, { m_uint, at, m_record, m_module.ConstantU(load.index) });
            Module::Emit(words, Op::AccessChain, { m_module.Pointer(StorageClass::Uniform, m_uint), pointer,
                                                   m_arena, m_module.ConstantS(0), at });
            Module::Emit(words, Op::Load, { m_uint, m_recordWords[load.index], pointer });
            code.insert(code.begin() + std::ptrdiff_t(load.at), words.begin(), words.end());
        }
    }

    Id Translator::RecordFloat(uint32_t index)
    {
        return Emit(Op::Bitcast, m_float, { RecordWord(index) });
    }

    // The generated parameter, stored in its temporary before the program's
    // first instruction, as Xenia builds it (BSD-3; spirv_shader_translator.cc
    // and dxbc_shader_translator.cc, StartPixelShader):
    //   x  the pixel's column on the title's surface; negative, nought
    //      included, on a polygon's back face
    //   y  its row; negative on a point
    //   z  nought; negative on a line
    //   w  nought
    // The position is the image's pixel rounded down, then taken to the
    // title's pixels (the record's bindings::kRecordParamGen): under a
    // scale it is a title's pixel and how far into it, so a fetch at it
    // reads the larger copy's own texel, and with more samples than one it
    // is the pixel's whichever sample is shaded. On a point the console has
    // the sprite's coordinates in z and w; points are a pixel each here
    // (kExportPointSize), and those stay nought.
    void Translator::EmitParamGen()
    {
        const auto word = [&](uint32_t index) {
            return m_pixelTexels ? Emit(Op::CompositeExtract, m_uint, { RecordTexel(index / 4), index % 4 })
                                 : RecordWord(index);
        };
        const Id flags = word(bindings::kRecordParamGen + 2);
        const Id none = m_module.ConstantU(0), sign = m_module.ConstantU(0x80000000u);
        const auto is = [&](uint32_t flag) {
            return Emit(Op::INotEqual, m_bool,
                        { Emit(Op::BitwiseAnd, m_uint, { flags, m_module.ConstantU(flag) }), none });
        };
        // The sign bit and not a negation: a column or a row of nought has it too.
        const auto signedBy = [&](Id magnitude, Id negative) {
            return Emit(Op::Bitcast, m_float,
                        { Emit(Op::BitwiseOr, m_uint, { Emit(Op::Bitcast, m_uint, { magnitude }),
                                                        Emit(Op::Select, m_uint, { negative, sign, none }) }) });
        };
        const Id coordinates = Emit(Op::Load, m_float4, { m_fragCoord });
        Id place[2];
        for (uint32_t i = 0; i < 2; i++)
            place[i] = Emit(Op::FMul, m_float,
                            { Glsl450(Glsl::Floor, m_float, { Emit(Op::CompositeExtract, m_float, { coordinates, i }) }),
                              Emit(Op::Bitcast, m_float, { word(bindings::kRecordParamGen + i) }) });
        const Id back = Emit(Op::LogicalAnd, m_bool,
                             { is(bindings::kParamGenPolygonal),
                               Emit(Op::LogicalNot, m_bool, { Emit(Op::Load, m_bool, { m_frontFacing }) }) });
        const Id zero = m_module.ConstantF(0.0f);
        const Id value = Emit(Op::CompositeConstruct, m_float4,
                              { signedBy(place[0], back), signedBy(place[1], is(bindings::kParamGenPoint)),
                                signedBy(zero, is(bindings::kParamGenLine)), zero });
        Module::Emit(m_module.Code(), Op::Store, { TempPointer(m_module.ConstantS(int32_t(m_paramGen))), value });
    }

    Id Translator::ArenaWord(Id dword)
    {
        return Emit(Op::Load, m_uint,
                    { Emit(Op::AccessChain, m_module.Pointer(StorageClass::Uniform, m_uint),
                           { m_arena, m_module.ConstantS(0), dword }) });
    }

    // Vec4 `vec4` of the arena. As a texel of the texel buffer where a
    // vertex program has one (shader::VertexArena::Texels): one fetch for
    // the four floats, which a storage buffer's load is not on every GPU.
    Id Translator::ArenaFloat4(Id vec4)
    {
        if (m_arenaTexels)
            return Emit(Op::ImageFetch, m_float4,
                        { Emit(Op::Load, m_module.Image(m_float, kDimBuffer), { m_arenaTexels }),
                          Emit(Op::Bitcast, m_int, { vec4 }) });
        return Emit(Op::Load, m_float4,
                    { Emit(Op::AccessChain, m_module.Pointer(StorageClass::Uniform, m_float4),
                           { m_arenaFloats, m_module.ConstantS(0), vec4 }) });
    }

    // Texel `texel` of the arena as four dwords (bindings::kArenaTexelWords).
    Id Translator::ArenaWords4(Id texel)
    {
        return Emit(Op::ImageFetch, m_uint4,
                    { Emit(Op::Load, m_module.Image(m_uint, kDimBuffer), { m_arenaWords4 }),
                      Emit(Op::Bitcast, m_int, { texel }) });
    }

    // The word of the vertex's draw table entry that holds `what` -- a
    // fetch constant's first dword, or kHeaderBlock and a block of constants
    // for its place (bindings::kHeaderWords) -- given the next of the
    // entry's words the first time it is asked for; 0 once they are all
    // taken, and the program finds it through the record as before.
    Id Translator::HeaderWord(uint8_t what)
    {
        static_assert(sizeof m_result.vertexHeader == bindings::kHeaderWords);
        uint32_t at = 0;
        while (at < m_result.vertexHeaderWords && m_result.vertexHeader[at] != what) at++;
        if (at == m_result.vertexHeaderWords)
        {
            if (at == bindings::kHeaderWords) return 0;
            m_result.vertexHeader[m_result.vertexHeaderWords++] = what;
        }
        const uint32_t word = bindings::kTableTexelWords - bindings::kHeaderWords + at;
        return Emit(Op::CompositeExtract, m_uint, { m_entry[word / 4], word % 4 });
    }

    // Constant `window` (0-255) of a vertex program, found through the table
    // at the block of 16 it falls in. The table's word for the block is one
    // load however many of the block's constants the program reads: a
    // world shader reads twenty-two constants of three or four blocks, and
    // with a load of the word for each, which a driver does not join, two in
    // five of what a vertex fetched from the arena was the table.
    Id Translator::VertexConstant(uint32_t window)
    {
        const uint32_t block = window / 16;
        m_result.loads[shader::kLoadConstant]++;
        // The block's place from the vertex's draw table entry, where it
        // holds it.
        if (m_texels)
            if (const Id copy = HeaderWord(uint8_t(bindings::kHeaderBlock | block)))
                return ArenaFloat4(Emit(Op::IAdd, m_uint, { copy, m_module.ConstantU(window % 16) }));
        // Where the table is, read at this place too: its load comes before
        // the word's (PlaceRecordLoads).
        ConstantBlock(bindings::kVertexFloats);
        const Id copy = RecordWord(kTableWord + block);
        return ArenaFloat4(Emit(Op::IAdd, m_uint, { copy, m_module.ConstantU(window % 16) }));
    }

    // The same for an index only known when the shader runs.
    Id Translator::VertexConstantAt(Id window)
    {
        const Id table = ConstantBlock(bindings::kVertexFloats);
        m_result.loads[shader::kLoadConstantTable]++;
        m_result.loads[shader::kLoadConstant]++;
        const Id copy = ArenaWord(Emit(Op::IAdd, m_uint,
                                       { table, Emit(Op::ShiftRightLogical, m_uint, { window, m_module.ConstantU(4) }) }));
        return ArenaFloat4(Emit(Op::IAdd, m_uint,
                                { copy, Emit(Op::BitwiseAnd, m_uint, { window, m_module.ConstantU(15) }) }));
    }

    Id Translator::Swizzle(Id value, uint32_t swizzle, const Alu& op)
    {
        // Component-relative: field n is added to n. An identity swizzle is
        // 0b11100100 read that way, and is common enough to skip.
        uint32_t components[4];
        bool identity = true;
        for (uint32_t c = 0; c < 4; c++)
        {
            components[c] = op.SwizzledComponent(swizzle, c);
            if (components[c] != c) identity = false;
        }
        if (identity) return value;
        return Emit(Op::VectorShuffle, m_float4,
                    { value, value, components[0], components[1], components[2], components[3] });
    }

    Id Translator::SplatComponent(Id value, uint32_t component)
    {
        return Emit(Op::VectorShuffle, m_float4,
                    { value, value, component, component, component, component });
    }

    Id Translator::LoadSource(const Alu& op, uint32_t index)
    {
        const uint32_t reg = op.SourceRegister(index);
        Id value;
        bool absolute = false;
        if (op.SourceIsTemp(index))
        {
            // Bit 6 makes the number relative to aL, exactly as a destination
            // can be; the temporaries are an array, so either kind indexes it.
            value = (reg & 0x40)
                  ? Emit(Op::Load, m_float4, { TempPointer(TempIndex(reg & 0x3F, true)) })
                  : LoadTemp(reg & 0x3F);
            absolute = (reg & 0x80) != 0;
        }
        else
        {
            value = op.SourceConstantIsAddressed(index)
                  ? LoadConstantRelative(reg, op.ConstantAddressUsesA0())
                  : LoadConstant(reg);
            absolute = op.AbsoluteConstants();
        }
        value = Swizzle(value, op.SourceSwizzle(index), op);
        if (absolute) value = Glsl450(Glsl::FAbs, m_float4, { value });
        if (op.SourceNegate(index)) value = Emit(Op::FNegate, m_float4, { value });
        return value;
    }


    void Translator::StoreMasked(Id pointer, Id value, uint32_t mask)
    {
        if (!mask) return;
        Id merged = value;
        if (mask != 0xF || m_condition)
        {
            Id current = Emit(Op::Load, m_float4, { pointer });
            if (mask != 0xF)
            {
                // Shuffle picks from `current` (0..3) or `value` (4..7).
                uint32_t pick[4];
                for (uint32_t c = 0; c < 4; c++) pick[c] = (mask & (1u << c)) ? (4 + c) : c;
                merged = Emit(Op::VectorShuffle, m_float4,
                              { current, value, pick[0], pick[1], pick[2], pick[3] });
            }
            if (m_condition)
            {
                // SPIR-V 1.0 wants the condition to match the operands in shape.
                Id wide = Emit(Op::CompositeConstruct, m_bool4,
                               { m_condition, m_condition, m_condition, m_condition });
                merged = Emit(Op::Select, m_float4, { wide, merged, current });
            }
        }
        Module::Emit(m_module.Code(), Op::Store, { pointer, merged });
    }

    void Translator::StoreResult(const Alu& op, Id vectorResult, Id scalarResult)
    {
        if (!op.IsExport())
        {
            if (op.VectorWriteMask() && vectorResult)
                StoreMasked(TempPointer(TempIndex(op.VectorDest(), op.VectorDestRelative())),
                            vectorResult, op.VectorWriteMask());
            if (op.ScalarWriteMask() && scalarResult)
                StoreMasked(TempPointer(TempIndex(op.ScalarDest(), op.ScalarDestRelative())),
                            scalarResult, op.ScalarWriteMask());
            return;
        }

        // An export is one destination written by both halves under complementary
        // masks, plus literal 0 and 1 where the masks say so.
        const uint32_t dest = op.VectorDest();
        Id target = 0;
        if (m_type == shader::Type::Vertex)
        {
            if (dest < kInterpolatorCount) target = m_interpolators[dest];
            else if (dest == kExportPosition) target = m_position;
            else if (dest == kExportPointSize) return;      // no point sprites yet
            else if (dest >= kExportMemoryAddress && dest <= kExportMemoryLast)
            {
                // A memory export writes to a guest physical address, and set 2
                // is not guest memory: it is the frame arena, holding copies of
                // only the vertex data each draw reads, at rewritten addresses.
                // There is nowhere for this to land without mapping guest RAM to
                // the GPU, which is a change to the whole design and not to this
                // program. The geometry it draws is perfectly good, though, and
                // refusing the program threw that away too -- 2376 draws a run,
                // whose absence left holes in the depth buffer that the sky then
                // filled in, white, over the floor. So the write is dropped and
                // counted, and the drawing goes ahead.
                m_result.droppedMemoryExports++;
                return;
            }
        }
        else
        {
            if (dest < 4) target = m_colours[dest];
            else if (dest == kExportDepth)
            {
                // The depth is the export's x alone, from whichever half writes it or the
                // literal the masks stand for. It is what the depth buffer takes, a fraction
                // of its range, not a clip-space z: kept 0 to 1 whatever the instruction's
                // own clamp says, a NaN at 0, as Xenia has it. Advanced Warfare's
                // `dof_depthhack` (B0152EA4B37DCB0B, drawn the moment the player aims with
                // the depth of field on) exports saturate(z / w * c.y + c.x) so and nothing
                // to the colour; refused here, every draw of it was skipped.
                Id depth = 0;
                if (op.VectorResultMask() & 1) { if (vectorResult) depth = Component(vectorResult, 0); }
                else if (op.ScalarResultMask() & 1) { if (scalarResult) depth = Component(scalarResult, 0); }
                else if (op.ConstantOneMask() & 1) depth = m_module.ConstantF(1.0f);
                else if (op.ConstantZeroMask() & 1) depth = m_module.ConstantF(0.0f);
                if (!depth) return;
                depth = Glsl450(Glsl::NClamp, m_float,
                                { depth, m_module.ConstantF(0.0f), m_module.ConstantF(1.0f) });
                if (m_condition)
                    depth = Emit(Op::Select, m_float,
                                 { m_condition, depth, Emit(Op::Load, m_float, { m_depth }) });
                Module::Emit(m_module.Code(), Op::Store, { m_depth, depth });
                return;
            }
            else
            {
                // A pixel shader has four colour outputs and depth. An export to anything else
                // has nowhere to land, on this hardware as much as here, so it is dropped --
                // but counted.
                m_result.droppedExports++;
                return;
            }
        }
        if (!target) { Fail("export register", dest); return; }

        if (vectorResult) StoreMasked(target, vectorResult, op.VectorResultMask());
        if (scalarResult) StoreMasked(target, scalarResult, op.ScalarResultMask());
        if (uint32_t mask = op.ConstantZeroMask()) StoreMasked(target, Splat(0.0f), mask);
        if (uint32_t mask = op.ConstantOneMask()) StoreMasked(target, Splat(1.0f), mask);
    }


    Id Translator::VectorOperation(const Alu& op)
    {
        const uint32_t operands = VectorOperandCount(op.Vector());
        Id a = operands >= 1 ? LoadSource(op, 1) : 0;
        Id b = operands >= 2 ? LoadSource(op, 2) : 0;
        Id c = operands >= 3 ? LoadSource(op, 3) : 0;

        auto compare = [&](Op comparison) {
            Id mask = Emit(comparison, m_bool4, { a, b });
            return Emit(Op::Select, m_float4, { mask, Splat(1.0f), Splat(0.0f) });
        };
        auto select = [&](Op comparison) {
            // cnd* pick b or c per component according to a's comparison to 0.
            Id mask = Emit(comparison, m_bool4, { a, Splat(0.0f) });
            return Emit(Op::Select, m_float4, { mask, b, c });
        };
        // The push family write the predicate and produce a counter: p0 = (a.w == 0 &&
        // b.w op 0), and the result steps a.x by one unless the same test on x holds.
        auto push = [&](Op comparison) {
            Id zero = m_module.ConstantF(0.0f);
            auto both = [&](uint32_t component) {
                Id x = Component(a, component), y = Component(b, component);
                return Emit(Op::LogicalAnd, m_bool,
                            { Emit(Op::FOrdEqual, m_bool, { x, zero }),
                              Emit(comparison, m_bool, { y, zero }) });
            };
            StorePredicate(both(3));
            Id restart = both(0);
            Id stepped = Emit(Op::Select, m_float,
                              { restart, m_module.ConstantF(-1.0f), Component(a, 0) });
            Id result = Emit(Op::FAdd, m_float, { stepped, m_module.ConstantF(1.0f) });
            return BuildVector(result, result, result, result);
        };
        // The hardware stops the invocation at a kill; here the discard is deferred to
        // the end, which differs only for a shader exporting to memory after killing.
        auto kill = [&](Op comparison) {
            Id mask = Emit(comparison, m_bool4, { a, b });
            Id any = Emit(Op::Any, m_bool, { mask });
            RequestKill(any);
            return Splat(0.0f);
        };
        auto cube = [&]() { return CubeCoordinates(a, b); };
        auto dot = [&](uint32_t count) {
            Id x = Component(a, 0), y = Component(b, 0);
            Id sum = Emit(Op::FMul, m_float, { x, y });
            for (uint32_t i = 1; i < count; i++)
                sum = Glsl450(Glsl::Fma, m_float,
                              { Component(a, i), Component(b, i), sum });
            return BuildVector(sum, sum, sum, sum);
        };

        switch (op.Vector())
        {
        case VectorOpcode::Add:   return Emit(Op::FAdd, m_float4, { a, b });
        case VectorOpcode::Mul:   return Emit(Op::FMul, m_float4, { a, b });
        case VectorOpcode::Max:   return Glsl450(Glsl::FMax, m_float4, { a, b });
        case VectorOpcode::Min:   return Glsl450(Glsl::FMin, m_float4, { a, b });
        case VectorOpcode::Seq:   return compare(Op::FOrdEqual);
        case VectorOpcode::Sgt:   return compare(Op::FOrdGreaterThan);
        case VectorOpcode::Sge:   return compare(Op::FOrdGreaterThanEqual);
        case VectorOpcode::Sne:   return compare(Op::FOrdNotEqual);
        case VectorOpcode::Frc:   return Glsl450(Glsl::Fract, m_float4, { a });
        case VectorOpcode::Trunc: return Glsl450(Glsl::Trunc, m_float4, { a });
        case VectorOpcode::Floor: return Glsl450(Glsl::Floor, m_float4, { a });
        case VectorOpcode::Mad:   return Glsl450(Glsl::Fma, m_float4, { a, b, c });
        case VectorOpcode::CndEq: return select(Op::FOrdEqual);
        case VectorOpcode::CndGe: return select(Op::FOrdGreaterThanEqual);
        case VectorOpcode::CndGt: return select(Op::FOrdGreaterThan);
        case VectorOpcode::SetpEqPush: return push(Op::FOrdEqual);
        case VectorOpcode::SetpNePush: return push(Op::FOrdNotEqual);
        case VectorOpcode::SetpGtPush: return push(Op::FOrdGreaterThan);
        case VectorOpcode::SetpGePush: return push(Op::FOrdGreaterThanEqual);
        case VectorOpcode::KillEq: return kill(Op::FOrdEqual);
        case VectorOpcode::KillGt: return kill(Op::FOrdGreaterThan);
        case VectorOpcode::KillGe: return kill(Op::FOrdGreaterThanEqual);
        case VectorOpcode::KillNe: return kill(Op::FOrdNotEqual);
        case VectorOpcode::Cube:  return cube();
        case VectorOpcode::Dp4:   return dot(4);
        case VectorOpcode::Dp3:   return dot(3);
        case VectorOpcode::Dp2Add:
        {
            Id two = dot(2);
            return Emit(Op::FAdd, m_float4, { two, SplatComponent(c, 0) });
        }
        case VectorOpcode::Max4:
        {
            Id best = Component(a, 0);
            for (uint32_t i = 1; i < 4; i++)
                best = Glsl450(Glsl::FMax, m_float, { best, Component(a, i) });
            return BuildVector(best, best, best, best);
        }
        default:
            Fail("vector opcode", uint32_t(op.Vector()));
            return Splat(0.0f);
        }
    }

    Id Translator::ScalarOperation(const Alu& op)
    {
        // Scalar operations read source 3: one operand takes its x and y, the
        // mulsc/addsc/subsc family take its x and a constant's x.
        const ScalarOpcode opcode = op.Scalar();
        if (opcode == ScalarOpcode::RetainPrev)
        {
            if (!m_havePreviousScalar) return 0;
            Id previous = Emit(Op::Load, m_float, { m_previousScalar });
            return BuildVector(previous, previous, previous, previous);
        }
        if (opcode == ScalarOpcode::SetpClr)
        {
            // Reads nothing. Evaluating source 3 anyway would report an addressing
            // mode this instruction does not use.
            StorePredicate(m_module.ConstantFalseValue());
            Id maximum = m_module.ConstantF(3.402823466e+38f);          // FLT_MAX
            Module::Emit(m_module.Code(), Op::Store, { m_previousScalar, maximum });
            m_havePreviousScalar = true;
            return BuildVector(maximum, maximum, maximum, maximum);
        }

        Id x, y;
        if (opcode >= ScalarOpcode::Mulsc0 && opcode <= ScalarOpcode::Subsc1)
        {
            // These read a constant and a temporary, and neither is where source 3
            // says: the constant is c[source 3's register number] whatever the
            // source-is-temporary bit claims, and the temporary's index is
            // assembled from bits scattered across the instruction. Both take
            // their absolute value from the constant flag, not the register one.
            const uint32_t swizzle = op.SourceSwizzle(3);
            const uint32_t reg = op.SourceRegister(3);
            Id constant = op.SourceConstantIsAddressed(3)
                        ? LoadConstantRelative(reg, op.ConstantAddressUsesA0())
                        : LoadConstant(reg);
            Id temporary = LoadTemp(op.ScalarConstantFormTemp());
            auto sign = [&](Id v) {
                if (op.AbsoluteConstants()) v = Glsl450(Glsl::FAbs, m_float, { v });
                if (op.SourceNegate(3)) v = Emit(Op::FNegate, m_float, { v });
                return v;
            };
            x = sign(Component(constant, op.SwizzledComponent(swizzle, 3)));
            y = sign(Component(temporary, op.SwizzledComponent(swizzle, 0)));
        }
        else
        {
            // The left operand is the swizzle's fourth slot, not its first, and the
            // right one is the first -- or the third, when the vector half has
            // already claimed source 3 for a third operand of its own.
            Id source = LoadSource(op, 3);
            x = Component(source, 3);
            y = Component(source, VectorOperandCount(op.Vector()) == 3 ? 2 : 0);
        }

        Id r = 0;
        auto unary = [&](Glsl instruction) { return Glsl450(instruction, m_float, { x }); };
        // The scalar comparisons test one component against zero -- they are not
        // the two-operand form the vector half uses. Comparing against a second
        // component instead gives a per-pixel 0 or 1, which is a speckle.
        auto compare = [&](Op comparison) {
            Id b = Emit(comparison, m_module.Bool(), { x, m_module.ConstantF(0.0f) });
            return Emit(Op::Select, m_float, { b, m_module.ConstantF(1.0f), m_module.ConstantF(0.0f) });
        };

        switch (opcode)
        {
        case ScalarOpcode::Adds:   r = Emit(Op::FAdd, m_float, { x, y }); break;
        case ScalarOpcode::Muls:   r = Emit(Op::FMul, m_float, { x, y }); break;
        case ScalarOpcode::Subs:   r = Emit(Op::FSub, m_float, { x, y }); break;
        case ScalarOpcode::MulsPrev2:
        {
            // src.x * ps, except that a previous scalar of -FLT_MAX, or a src.y that
            // is negative or not a number, forces -FLT_MAX through.
            Id previous = Emit(Op::Load, m_float, { m_previousScalar });
            Id negativeMax = m_module.ConstantF(-3.402823466e+38f);
            Id bad = Emit(Op::LogicalOr, m_bool,
                          { Emit(Op::FOrdEqual, m_bool, { previous, negativeMax }),
                            Emit(Op::LogicalNot, m_bool,
                                 { Emit(Op::FOrdGreaterThanEqual, m_bool,
                                        { y, m_module.ConstantF(0.0f) }) }) });
            r = Emit(Op::Select, m_float,
                     { bad, negativeMax, Emit(Op::FMul, m_float, { x, previous }) });
            break;
        }
        case ScalarOpcode::Maxs:   r = Glsl450(Glsl::FMax, m_float, { x, y }); break;
        // The maxa family is a max that also loads a0 from the first source.
        // maxas rounds to nearest, maxasf truncates towards minus infinity.
        case ScalarOpcode::MaxAs:
        case ScalarOpcode::MaxAsf:
        {
            Id rounded = opcode == ScalarOpcode::MaxAs
                ? Glsl450(Glsl::Floor, m_float, { Emit(Op::FAdd, m_float, { x, m_module.ConstantF(0.5f) }) })
                : Glsl450(Glsl::Floor, m_float, { x });
            Id clamped = Glsl450(Glsl::FClamp, m_float,
                                 { rounded, m_module.ConstantF(-256.0f), m_module.ConstantF(255.0f) });
            Module::Emit(m_module.Code(), Op::Store,
                         { m_a0, Emit(Op::ConvertFToS, m_int, { clamped }) });
            r = Glsl450(Glsl::FMax, m_float, { x, y });
            break;
        }
        case ScalarOpcode::Mins:   r = Glsl450(Glsl::FMin, m_float, { x, y }); break;
        case ScalarOpcode::Seqs:   r = compare(Op::FOrdEqual); break;
        case ScalarOpcode::Sgts:   r = compare(Op::FOrdGreaterThan); break;
        case ScalarOpcode::Sges:   r = compare(Op::FOrdGreaterThanEqual); break;
        case ScalarOpcode::Snes:   r = compare(Op::FOrdNotEqual); break;
        case ScalarOpcode::Frcs:   r = unary(Glsl::Fract); break;
        case ScalarOpcode::Truncs: r = unary(Glsl::Trunc); break;
        case ScalarOpcode::Floors: r = unary(Glsl::Floor); break;
        case ScalarOpcode::Exp:    r = unary(Glsl::Exp2); break;
        case ScalarOpcode::Log:
        case ScalarOpcode::Logc:   r = unary(Glsl::Log2); break;
        case ScalarOpcode::Sqrt:   r = unary(Glsl::Sqrt); break;
        case ScalarOpcode::Sin:    r = unary(Glsl::Sin); break;
        case ScalarOpcode::Cos:    r = unary(Glsl::Cos); break;
        case ScalarOpcode::Rcp:
        case ScalarOpcode::Rcpc:
        case ScalarOpcode::Rcpf:
            r = Emit(Op::FDiv, m_float, { m_module.ConstantF(1.0f), x });
            break;
        case ScalarOpcode::Rsq:
        case ScalarOpcode::Rsqc:
        case ScalarOpcode::Rsqf:
            r = unary(Glsl::InverseSqrt);
            break;
        case ScalarOpcode::AddsPrev:
            if (!m_havePreviousScalar) { Fail("scalar prev with no previous result", 0); return 0; }
            r = Emit(Op::FAdd, m_float, { x, Emit(Op::Load, m_float, { m_previousScalar }) });
            break;
        case ScalarOpcode::MulsPrev:
            if (!m_havePreviousScalar) { Fail("scalar prev with no previous result", 0); return 0; }
            r = Emit(Op::FMul, m_float, { x, Emit(Op::Load, m_float, { m_previousScalar }) });
            break;
        case ScalarOpcode::SubsPrev:
            if (!m_havePreviousScalar) { Fail("scalar prev with no previous result", 0); return 0; }
            r = Emit(Op::FSub, m_float, { x, Emit(Op::Load, m_float, { m_previousScalar }) });
            break;
        case ScalarOpcode::Mulsc0:
        case ScalarOpcode::Mulsc1: r = Emit(Op::FMul, m_float, { x, y }); break;
        case ScalarOpcode::Addsc0:
        case ScalarOpcode::Addsc1: r = Emit(Op::FAdd, m_float, { x, y }); break;
        case ScalarOpcode::Subsc0:
        case ScalarOpcode::Subsc1: r = Emit(Op::FSub, m_float, { x, y }); break;
        // The setp family write the predicate and a result together: the predicate
        // takes the comparison, the destination 0 when it holds and 1 when not.
        case ScalarOpcode::SetpEq:
        case ScalarOpcode::SetpNe:
        case ScalarOpcode::SetpGt:
        case ScalarOpcode::SetpGe:
        case ScalarOpcode::SetpRstr:
        {
            Id zero = m_module.ConstantF(0.0f);
            Id set;
            switch (opcode)
            {
            case ScalarOpcode::SetpNe: set = Emit(Op::FOrdNotEqual, m_bool, { x, zero }); break;
            case ScalarOpcode::SetpGt: set = Emit(Op::FOrdGreaterThan, m_bool, { x, zero }); break;
            case ScalarOpcode::SetpGe: set = Emit(Op::FOrdGreaterThanEqual, m_bool, { x, zero }); break;
            default:                   set = Emit(Op::FOrdEqual, m_bool, { x, zero }); break;
            }
            StorePredicate(set);
            // setp_rstr keeps the source when the predicate does not hold.
            Id otherwise = opcode == ScalarOpcode::SetpRstr ? x : m_module.ConstantF(1.0f);
            r = Emit(Op::Select, m_float, { set, zero, otherwise });
            break;
        }
        // The scalar kills test one component against zero, or against one, and
        // report whether they fired.
        case ScalarOpcode::KillsEq:
        case ScalarOpcode::KillsGt:
        case ScalarOpcode::KillsGe:
        case ScalarOpcode::KillsNe:
        case ScalarOpcode::KillsOne:
        {
            Id against = opcode == ScalarOpcode::KillsOne ? m_module.ConstantF(1.0f)
                                                          : m_module.ConstantF(0.0f);
            Op comparison = opcode == ScalarOpcode::KillsGt ? Op::FOrdGreaterThan
                          : opcode == ScalarOpcode::KillsGe ? Op::FOrdGreaterThanEqual
                          : opcode == ScalarOpcode::KillsNe ? Op::FOrdNotEqual
                                                            : Op::FOrdEqual;
            Id fired = Emit(comparison, m_bool, { x, against });
            RequestKill(fired);
            r = Emit(Op::Select, m_float,
                     { fired, m_module.ConstantF(1.0f), m_module.ConstantF(0.0f) });
            break;
        }
        case ScalarOpcode::SetpInv:
        {
            Id one = m_module.ConstantF(1.0f);
            Id zero = m_module.ConstantF(0.0f);
            Id isOne = Emit(Op::FOrdEqual, m_bool, { x, one });
            StorePredicate(isOne);
            Id isZero = Emit(Op::FOrdEqual, m_bool, { x, zero });
            Id notOne = Emit(Op::Select, m_float, { isZero, one, x });
            r = Emit(Op::Select, m_float, { isOne, zero, notOne });
            break;
        }
        case ScalarOpcode::SetpPop:
        {
            Id zero = m_module.ConstantF(0.0f);
            Id decremented = Emit(Op::FSub, m_float, { x, m_module.ConstantF(1.0f) });
            Id set = Emit(Op::FOrdLessThanEqual, m_bool, { decremented, zero });
            StorePredicate(set);
            r = Emit(Op::Select, m_float, { set, zero, decremented });
            break;
        }
        default:
            Fail("scalar opcode", uint32_t(opcode));
            return 0;
        }

        Module::Emit(m_module.Code(), Op::Store, { m_previousScalar, r });
        m_havePreviousScalar = true;
        return BuildVector(r, r, r, r);
    }

    void Translator::TranslateAlu(const Alu& op)
    {
        // A predicated instruction still executes; only its write is suppressed.
        const Id outer = m_condition;
        m_condition = ConditionFor(op.IsPredicated(), op.PredicateCondition());
        m_relax = m_relaxThis;

        // The vector unit carries no state between instructions, so a fully masked
        // operation need not be built -- unless it is a kill or a predicate push, which
        // discard the pixel and set the predicate with nowhere to write: `clip()` and the
        // test of an `if` are compiled so. Left unbuilt, the pixels World at War's sea
        // discards past its fade distance were written black (its program jumps over the
        // body there and ends in a `kill_gt` with no destination), and a predicate a push
        // was to set stayed what it was. The scalar unit carries its result on, so it
        // always runs.
        const bool written = op.IsExport() ? op.VectorResultMask() != 0 : op.VectorWriteMask() != 0;
        if (!written && op.VectorActs()) m_result.unwrittenActs++;
        Id vectorResult = 0;
        if (written || op.VectorActs())
        {
            vectorResult = VectorOperation(op);
            if (op.VectorClamp())
                vectorResult = Glsl450(Glsl::FClamp, m_float4,
                                       { vectorResult, Splat(0.0f), Splat(1.0f) });
        }

        Id scalarResult = 0;
        if (op.ScalarWriteMask() || op.Scalar() != ScalarOpcode::RetainPrev)
        {
            scalarResult = ScalarOperation(op);
            if (scalarResult && op.ScalarClamp())
                scalarResult = Glsl450(Glsl::FClamp, m_float4,
                                       { scalarResult, Splat(0.0f), Splat(1.0f) });
        }

        StoreResult(op, vectorResult, scalarResult);
        m_relax = false;
        m_condition = outer;
    }

    // The 256 boolean constants in the hardware's packed shape, 8 dwords, so
    // the block is a straight copy of the registers: bit index%32 of dword
    // index/32.
    Id Translator::BoolConstant(uint32_t index)
    {
        index &= 0xFF;
        m_result.loads[shader::kLoadOther]++;
        Id word = ArenaWord(Emit(Op::IAdd, m_uint,
                                 { ConstantBlock(bindings::kBoolConstants), m_module.ConstantU(index / 32) }));
        Id shifted = Emit(Op::ShiftRightLogical, m_uint,
                          { word, m_module.ConstantU(index % 32) });
        Id masked = Emit(Op::BitwiseAnd, m_uint, { shifted, m_module.ConstantU(1) });
        return Emit(Op::INotEqual, m_bool, { masked, m_module.ConstantU(0) });
    }

    // The 32 loop constants, one dword each, packing the iteration count, the
    // aL start value and the aL step.
    Id Translator::LoopConstant(Id index)
    {
        m_result.loads[shader::kLoadOther]++;
        return ArenaWord(Emit(Op::IAdd, m_uint, { ConstantBlock(bindings::kLoopConstants), index }));
    }

    Id Translator::ArrayElement(Id array, Id index)
    {
        Id pointer = m_module.Pointer(StorageClass::Function, m_uint);
        Id chain = Emit(Op::AccessChain, pointer, { array, index });
        return Emit(Op::Load, m_uint, { chain });
    }

    void Translator::SetArrayElement(Id array, Id index, Id value)
    {
        Id pointer = m_module.Pointer(StorageClass::Function, m_uint);
        Id chain = Emit(Op::AccessChain, pointer, { array, index });
        Module::Emit(m_module.Code(), Op::Store, { chain, value });
    }

    // Unconditional, or on the predicate, or on a boolean constant, in that
    // order of precedence.
    Id Translator::JumpTaken(const ControlFlow& cf)
    {
        if (cf.IsUnconditional()) return 0;
        Id wanted = cf.IsPredicatedJump()
            ? Emit(Op::Load, m_bool, { m_predicate })
            : BoolConstant(cf.JumpBoolAddress());
        return cf.JumpCondition() ? wanted : Emit(Op::LogicalNot, m_bool, { wanted });
    }

    // Dword `word` (0 or 1) of fetch constant pair `pair`: the fetch window is
    // 96 pairs of dwords, each padded to four. Vertex fetches read their
    // address and endianness from it, texture fetches their LOD bias and
    // exponent adjust. A vertex fetch reads a buffer the title described in a
    // fetch constant, at an address the shader computes itself: the renderer
    // has copied what the draw reaches into the arena and pointed the fetch
    // constants at the copies.
    Id Translator::FetchConstantWord(uint32_t pair, uint32_t word)
    {
        m_result.fetchPairsRead[pair / 32] |= 1u << (pair % 32);
        m_result.loads[shader::kLoadFetchConstant]++;
        return ArenaWord(Emit(Op::IAdd, m_uint,
                              { ConstantBlock(bindings::kFetchConstants), m_module.ConstantU(pair * 4 + word) }));
    }

    // The console stores everything big-endian, and the fetch constant says how:
    // none, 8-in-16, 8-in-32 or 16-in-32. Where the renderer copies vertex
    // data in host byte order the dword is loaded and that is all
    // (shader::VertexOrder). Where it lies as the guest has it, which of the
    // four is a run-time value, so the dword goes through both exchanges the
    // four are made of, each taken or not: the bytes within each half for
    // 8-in-16 and 8-in-32, then the halves for 8-in-32 and 16-in-32. Ten
    // operations a dword where computing all four and choosing was fourteen,
    // of some ten dwords a vertex.
    Id Translator::ReadGuestDword(Id addressInDwords, uint32_t index)
    {
        m_result.loads[shader::kLoadVertexData]++;
        Id at = addressInDwords;
        if (index)
            at = Emit(Op::IAdd, m_uint, { at, m_module.ConstantU(index) });

        Id pointer = m_module.Pointer(StorageClass::Uniform, m_uint);
        Id zero = m_module.ConstantS(0);
        Id chain = Emit(Op::AccessChain, pointer, { m_arena, zero, at });
        Id raw = Emit(Op::Load, m_uint, { chain });
        if (!m_exchange) return raw;

        Id endian = Emit(Op::Load, m_uint, { m_lastFetchEndian });
        // Bytes exchanged within each half: 1 and 2.
        Id in16 = Emit(Op::BitwiseOr, m_uint,
            { Emit(Op::ShiftLeftLogical, m_uint,
                   { Emit(Op::BitwiseAnd, m_uint, { raw, m_module.ConstantU(0x00FF00FFu) }),
                     m_module.ConstantU(8) }),
              Emit(Op::BitwiseAnd, m_uint,
                   { Emit(Op::ShiftRightLogical, m_uint, { raw, m_module.ConstantU(8) }),
                     m_module.ConstantU(0x00FF00FFu) }) });
        Id bytes = Emit(Op::ULessThan, m_module.Bool(),
                        { Emit(Op::ISub, m_uint, { endian, m_module.ConstantU(1) }), m_module.ConstantU(2) });
        Id value = Emit(Op::Select, m_uint, { bytes, in16, raw });
        // The halves exchanged: 2, which with the bytes is a full reversal, and 3.
        Id halves = Emit(Op::BitwiseOr, m_uint,
            { Emit(Op::ShiftRightLogical, m_uint, { value, m_module.ConstantU(16) }),
              Emit(Op::ShiftLeftLogical, m_uint, { value, m_module.ConstantU(16) }) });
        Id whole = Emit(Op::ULessThan, m_module.Bool(), { endian, m_module.ConstantU(2) });
        return Emit(Op::Select, m_uint, { whole, value, halves });
    }

    // Dword `dword` of the vertex the last full fetch named, from the texel
    // of four it lies in: each texel fetched once for that fetch and its
    // mini fetches, which only a straight-line program can promise comes
    // first (Analyze).
    Id Translator::ReadTexelDword(uint32_t dword)
    {
        Id& texel = m_dataTexels[dword / 4];
        if (!texel)
        {
            m_result.loads[shader::kLoadVertexData]++;
            texel = ArenaWords4(dword / 4 ? Emit(Op::IAdd, m_uint, { m_dataTexel, m_module.ConstantU(dword / 4) })
                                          : m_dataTexel);
        }
        return Emit(Op::CompositeExtract, m_uint, { texel, dword % 4 });
    }

    // Component 0 sits in the least significant bits of a packed word.
    bool Translator::DecodeVertexFormat(const Fetch& op, Id address, Id out[4], uint32_t& count)
    {
        const uint32_t format = op.VertexFormat();
        const bool isSigned = op.SignedComponents();
        const bool isInteger = op.IntegerComponents();

        // Normalised formats scale to [-1, 1] or [0, 1] by the largest value the
        // field can hold.
        auto scaleOf = [&](uint32_t width) {
            const double maximum = isSigned ? double((uint64_t(1) << (width - 1)) - 1)
                                            : double((uint64_t(1) << width) - 1);
            return m_module.ConstantF(float(1.0 / maximum));
        };
        // SPIR-V has no arithmetic right shift guaranteed on an unsigned type, so a
        // signed field is extracted unsigned and folded down by 2^width when its top
        // bit is set -- which is what sign extension is.
        auto unpack = [&](Id word, uint32_t offset, uint32_t width) {
            Id shifted = offset ? Emit(Op::ShiftRightLogical, m_uint,
                                       { word, m_module.ConstantU(offset) })
                                : word;
            Id field = width == 32
                     ? shifted
                     : Emit(Op::BitwiseAnd, m_uint,
                            { shifted, m_module.ConstantU((1u << width) - 1u) });

            Id value;
            if (isSigned)
            {
                Id asInt = Emit(Op::Bitcast, m_int, { field });
                if (width < 32)
                {
                    Id signBit = Emit(Op::BitwiseAnd, m_uint,
                                      { field, m_module.ConstantU(1u << (width - 1)) });
                    Id negative = Emit(Op::INotEqual, m_module.Bool(),
                                       { signBit, m_module.ConstantU(0) });
                    Id folded = Emit(Op::ISub, m_int,
                                     { asInt, m_module.ConstantS(int32_t(1u << width)) });
                    asInt = Emit(Op::Select, m_int, { negative, folded, asInt });
                }
                value = Emit(Op::ConvertSToF, m_float, { asInt });
            }
            else
            {
                value = Emit(Op::ConvertUToF, m_float, { field });
            }
            if (!isInteger) value = Emit(Op::FMul, m_float, { value, scaleOf(width) });
            return value;
        };

        // Each format names, per component, its width, its bit offset and which word
        // of the vertex it lives in. Component 0 is in the *least* significant bits.
        struct Layout
        {
            uint32_t count;
            uint32_t width[4];
            uint32_t offset[4];
            uint32_t word[4];
        };
        Layout layout{};
        enum class Kind { Packed, Float32, Float16 } kind = Kind::Packed;

        switch (format)
        {
        case 6:  layout = { 4, {8,8,8,8},     {0,8,16,24},  {0,0,0,0} }; break;   // 8_8_8_8
        case 7:  layout = { 4, {10,10,10,2},  {0,10,20,30}, {0,0,0,0} }; break;   // 2_10_10_10
        case 16: layout = { 3, {11,11,10,0},  {0,11,22,0},  {0,0,0,0} }; break;   // 10_11_11
        case 17: layout = { 3, {10,11,11,0},  {0,10,21,0},  {0,0,0,0} }; break;   // 11_11_10
        case 25: layout = { 2, {16,16,0,0},   {0,16,0,0},   {0,0,0,0} }; break;   // 16_16
        case 26: layout = { 4, {16,16,16,16}, {0,16,0,16},  {0,0,1,1} }; break;   // 16_16_16_16
        case 33: layout = { 1, {32,0,0,0},    {0,0,0,0},    {0,0,0,0} }; break;   // 32
        case 34: layout = { 2, {32,32,0,0},   {0,0,0,0},    {0,1,0,0} }; break;   // 32_32
        case 35: layout = { 4, {32,32,32,32}, {0,0,0,0},    {0,1,2,3} }; break;   // 32_32_32_32
        case 31: layout = { 2, {16,16,0,0},   {0,0,0,0},    {0,0,0,0} }; kind = Kind::Float16; break;
        case 32: layout = { 4, {16,16,16,16}, {0,0,0,0},    {0,0,1,1} }; kind = Kind::Float16; break;
        case 36: layout = { 1, {32,0,0,0},    {0,0,0,0},    {0,0,0,0} }; kind = Kind::Float32; break;
        case 37: layout = { 2, {32,32,0,0},   {0,0,0,0},    {0,1,0,0} }; kind = Kind::Float32; break;
        case 38: layout = { 4, {32,32,32,32}, {0,0,0,0},    {0,1,2,3} }; kind = Kind::Float32; break;
        case 57: layout = { 3, {32,32,32,0},  {0,0,0,0},    {0,1,2,0} }; kind = Kind::Float32; break;
        default:
            Fail("vertex format", format);
            return false;
        }
        count = layout.count;
        // Each dword once: the components of a packed format share one.
        Id dwords[4]{};
        auto dword = [&](uint32_t index) {
            if (!dwords[index])
                dwords[index] = m_fetchTexels ? ReadTexelDword(uint32_t(op.Offset()) + index)
                                              : ReadGuestDword(address, index);
            return dwords[index];
        };

        switch (kind)
        {
        case Kind::Float32:
            for (uint32_t i = 0; i < layout.count; i++)
                out[i] = Emit(Op::Bitcast, m_float, { dword(layout.word[i]) });
            return true;

        case Kind::Float16:
            for (uint32_t w = 0; w * 2 < layout.count; w++)
            {
                Id pair = Glsl450(Glsl::UnpackHalf2x16, m_module.Float2(), { dword(w) });
                for (uint32_t c = 0; c < 2 && w * 2 + c < layout.count; c++)
                    out[w * 2 + c] = Emit(Op::CompositeExtract, m_float, { pair, c });
            }
            return true;

        case Kind::Packed:
            for (uint32_t i = 0; i < layout.count; i++)
                out[i] = unpack(dword(layout.word[i]), layout.offset[i], layout.width[i]);
            return true;
        }
        return true;
    }

    // The destination swizzle picks components, or literal 0 or 1, or leaves a
    // component of the destination register alone.
    void Translator::WriteFetchResult(const Fetch& op, Id components[4], uint32_t count)
    {
        Id target = TempPointer(m_module.ConstantS(int32_t(op.DestRegister() & (kTempRegisterCount - 1))));
        Id current = Emit(Op::Load, m_float4, { target });
        Id result[4];
        for (uint32_t c = 0; c < 4; c++)
        {
            const uint32_t select = op.DestComponent(c);
            if (select < 4)
                result[c] = select < count ? components[select] : m_module.ConstantF(0.0f);
            else if (select == 4) result[c] = m_module.ConstantF(0.0f);
            else if (select == 5) result[c] = m_module.ConstantF(1.0f);
            else                  result[c] = Component(current, c);
        }
        // Through StoreMasked, so a predicated fetch gets the same suppression an
        // ALU instruction does.
        StoreMasked(target, BuildVector(result[0], result[1], result[2], result[3]), 0xF);
    }

    void Translator::TranslateVertexFetch(const Fetch& op)
    {
        // Bit 19 is set on every real vertex fetch -- the field is called must_be_one.
        // When it is clear the instruction is not one: either the exec's sequence word
        // pointed at an ALU instruction, or the program is not where it was thought.
        if (!op.MustBeOne()) { Fail("not a vertex fetch (must_be_one is clear)", 0); return; }

        // A mini fetch carries no vertex index or fetch constant: it reuses the
        // address the last full fetch computed and applies its own format.
        if (!op.IsMiniFetch())
        {
            const uint32_t constant = op.VertexFetchSlot();
            if (constant >= bindings::kFetchSlots) { Fail("vertex fetch constant", constant); return; }

            // The renderer's copy of dword 0 (WriteConstants): the biased BYTE
            // address of vertex zero, and in its low two bits the endianness of
            // dword 1 -- one load for both. Vertex data is not always stored
            // 8-in-32: a mesh with 16-bit positions is 8-in-16, and swapping it
            // as if it were whole dwords exchanges the halves of every pair,
            // which stretches triangles across the level. Where the renderer
            // made the exchange as it copied, those two bits are zero and
            // unread. The entry of the vertex's draw table holds it where a
            // vertex program reads that as texels (HeaderWord).
            Id word0 = m_texels ? HeaderWord(uint8_t(constant)) : 0;
            if (!word0) word0 = FetchConstantWord(constant, 0);
            // Keep the base in bytes until the vertex displacement has been
            // added. A copied high-index window may have a negative biased
            // base; shifting it first loses the wrap and reads 4 GB beyond
            // the arena on drivers that form storage-buffer addresses in 64
            // bits. Byte addition wraps explicitly before either access path
            // converts the address to dwords or texels (vertex_window.h).
            m_fetchTexels = (m_result.vertexFetchTexels[constant / 32] >> (constant % 32)) & 1;
            const Id strideBytes = m_module.ConstantU(op.Stride() * 4);
            if (m_exchange)
                Module::Emit(m_module.Code(), Op::Store,
                             { m_lastFetchEndian, Emit(Op::BitwiseAnd, m_uint, { word0, m_module.ConstantU(3) }) });

            // The vertex index arrives as a float, which is how the sequencer hands
            // it over.
            Id source = LoadTemp(op.SourceRegister());
            Id indexFloat = Component(source, op.SourceComponent());
            Id index = Emit(Op::ConvertFToU, m_uint, { indexFloat });
            const Id vertexBytes = Emit(Op::IAdd, m_uint,
                { word0, Emit(Op::IMul, m_uint, { index, strideBytes }) });
            if (m_fetchTexels)
            {
                m_dataTexel = Emit(Op::ShiftRightLogical, m_uint, { vertexBytes, m_module.ConstantU(4) });
                m_dataTexels.clear();
            }
            else
            {
                Module::Emit(m_module.Code(), Op::Store,
                             { m_lastFetchBase, Emit(Op::ShiftRightLogical, m_uint,
                                 { vertexBytes, m_module.ConstantU(2) }) });
            }
        }
        if (!m_haveFetchBase) { Fail("mini vertex fetch with no preceding full fetch", 0); return; }

        Id address = 0;
        if (!m_fetchTexels)
        {
            address = Emit(Op::Load, m_uint, { m_lastFetchBase });
            if (op.Offset())
                address = Emit(Op::IAdd, m_uint,
                               { address, m_module.ConstantU(uint32_t(op.Offset())) });
        }

        // A full fetch whose destination swizzle selects nothing exists to compute the
        // address for the mini fetches after it, which carry no format -- which is why
        // decoding one here would fail on format 0.
        bool readsMemory = false, writesAnything = false;
        for (uint32_t c = 0; c < 4; c++)
        {
            const uint32_t select = op.DestComponent(c);
            if (select < 4) readsMemory = true;
            if (select < 6) writesAnything = true;
        }

        Id components[4] = {};
        uint32_t count = 0;
        if (readsMemory && !DecodeVertexFormat(op, address, components, count)) return;
        if (!writesAnything) return;

        if (const int32_t exponent = op.ExponentAdjust())
        {
            Id scale = m_module.ConstantF(std::ldexp(1.0f, exponent));
            for (uint32_t i = 0; i < count; i++)
                components[i] = Emit(Op::FMul, m_float, { components[i], scale });
        }
        WriteFetchResult(op, components, count);
    }

    // getGradients: how fast two values change from one pixel to the next, for
    // a program that picks a mip level itself, hands a later fetch its
    // gradients, or builds the frame of a normal map out of them.
    void Translator::TranslateGetGradients(const Fetch& op)
    {
        // A vertex shader has no screen-space derivatives, and the hardware has
        // none to give it either.
        if (m_type != shader::Type::Pixel)
        {
            Id zero = m_module.ConstantF(0.0f);
            Id components[4] = { zero, zero, zero, zero };
            WriteFetchResult(op, components, 4);
            return;
        }
        // The instruction names two components of its source, as a fetch
        // names its coordinates, and answers with each one's change across
        // the screen and then down it: (d/dx a, d/dy a, d/dx b, d/dy b);
        // Xenia's ucode.h has it as "XZ = ddx(source.xy), YW = ddy(source.xy)".
        // It was read here as x and y of the register whatever was named,
        // with the two middle answers changed about: (d/dx x, d/dx y, d/dy x,
        // d/dy y). A program that takes a texture's gradients as two vectors
        // then had d(u)/dy where d(v)/dx belongs and the reverse, which is
        // the same thing only where the texture lies square to the screen.
        Id source = LoadTemp(op.SourceRegister());
        const uint32_t swizzle = op.TextureSourceSwizzle();
        Id a = Component(source, swizzle & 3), b = Component(source, (swizzle >> 2) & 3);
        Id components[4] = {
            Emit(Op::DPdx, m_float, { a }), Emit(Op::DPdy, m_float, { a }),
            Emit(Op::DPdx, m_float, { b }), Emit(Op::DPdy, m_float, { b }),
        };
        WriteFetchResult(op, components, 4);
    }

    // setGradientH, setGradientV: how fast a later fetch's coordinates change
    // across the screen and down it, stated by the program instead of taken
    // from its neighbours. Kept as the level of detail is.
    void Translator::TranslateSetGradients(const Fetch& op, uint32_t which)
    {
        const Id float3 = m_module.Float3();
        const Id source = LoadTemp(op.SourceRegister());
        const uint32_t swizzle = op.TextureSourceSwizzle();
        Id value = Emit(Op::CompositeConstruct, float3,
                        { Component(source, swizzle & 3), Component(source, (swizzle >> 2) & 3),
                          Component(source, (swizzle >> 4) & 3) });
        if (m_condition)
            value = Emit(Op::Select, float3,
                         { Emit(Op::CompositeConstruct, m_module.Vector(m_bool, 3), { m_condition, m_condition, m_condition }),
                           value, Emit(Op::Load, float3, { m_gradients[which] }) });
        Module::Emit(m_module.Code(), Op::Store, { m_gradients[which], value });
    }

    // The level of detail a later fetch uses instead of, or on top of, the one
    // the derivatives give it. It outlives the instruction, so it lives in a
    // variable, and its write is suppressed by the predicate like any other.
    void Translator::TranslateSetLod(const Fetch& op)
    {
        Id source = LoadTemp(op.SourceRegister());
        Id value = Component(source, op.TextureSourceSwizzle() & 3);
        if (m_condition)
            value = Emit(Op::Select, m_float,
                         { m_condition, value, Emit(Op::Load, m_float, { m_lod }) });
        Module::Emit(m_module.Code(), Op::Store, { m_lod, value });
    }

    // A dword of texture fetch constant `slot`, as the draw bound it. The
    // shader sees the fetch window as 96 pairs of dwords, each padded to a
    // vector, so dword `word` of the six is pair 3 * slot + word / 2.
    Id Translator::TextureFetchWord(uint32_t slot, uint32_t word)
    {
        return FetchConstantWord(slot * 3 + word / 2, word & 1);
    }

    // A signed bit field of a fetch constant dword, as a float.
    Id Translator::SignedField(Id word, uint32_t offset, uint32_t count)
    {
        Id field = Emit(Op::BitFieldSExtract, m_int,
                        { Emit(Op::Bitcast, m_int, { word }), m_module.ConstantU(offset),
                          m_module.ConstantU(count) });
        return Emit(Op::ConvertSToF, m_float, { field });
    }

    // The direction a cube fetch samples, from the face and the two
    // coordinates the `cube` instruction produced -- its exact inverse. The
    // hardware takes the face and coordinates as they are; a Vulkan cube wants
    // the direction, and sampling one rather than six layers of an array is
    // what keeps the level choice right where the face changes, because a
    // direction's derivatives do not jump there. Follows Xenia (BSD-3).
    Id Translator::CubeDirection(Id sc, Id tc, Id face)
    {
        // The coordinates arrive in 1..2, where the `cube` result plus the 1.5
        // the title adds leaves them.
        auto remap = [&](Id v) {
            return Emit(Op::FAdd, m_float, { Emit(Op::FMul, m_float, { v, m_module.ConstantF(2.0f) }),
                                             m_module.ConstantF(-3.0f) });
        };
        Id s = remap(sc), t = remap(tc);
        Id index = Emit(Op::ConvertFToU, m_uint,
                        { Glsl450(Glsl::NClamp, m_float,
                                  { face, m_module.ConstantF(0.0f), m_module.ConstantF(5.0f) }) });
        Id one = m_module.ConstantU(1);
        Id axis = Emit(Op::ShiftRightLogical, m_uint, { index, one });
        Id negative = Emit(Op::INotEqual, m_bool,
                           { Emit(Op::BitwiseAnd, m_uint, { index, one }), m_module.ConstantU(0) });
        Id xMajor = Emit(Op::IEqual, m_bool, { axis, m_module.ConstantU(0) });
        Id yMajor = Emit(Op::IEqual, m_bool, { axis, one });
        auto pick = [&](Id cond, Id t, Id f) { return Emit(Op::Select, m_float, { cond, t, f }); };
        auto negate = [&](Id v) { return Emit(Op::FNegate, m_float, { v }); };
        Id sign = pick(negative, m_module.ConstantF(-1.0f), m_module.ConstantF(1.0f));
        Id x = pick(xMajor, sign, pick(yMajor, s, pick(negative, negate(s), s)));
        Id y = pick(xMajor, negate(t), pick(yMajor, sign, negate(t)));
        Id z = pick(xMajor, pick(negative, s, negate(s)),
                    pick(yMajor, pick(negative, negate(t), t), sign));
        return Emit(Op::CompositeConstruct, m_module.Float3(), { x, y, z });
    }

    void Translator::TranslateTextureFetch(const Fetch& op)
    {
        const uint32_t slot = op.ConstantIndex() & 31;
        if (!m_textures[slot]) { Fail("texture fetch constant", slot); return; }

        Id source = LoadTemp(op.SourceRegister());
        // The fetch names which component of the source register each coordinate
        // comes from. A colour ramp looked up once per channel is three fetches of
        // one 1D texture reading x, then y, then z.
        const uint32_t swizzle = op.TextureSourceSwizzle();
        auto pick = [&](uint32_t i) { return Component(source, (swizzle >> (2 * i)) & 3); };
        const FetchDimension dimension = op.Dimension();
        // The coordinates that address texels: u for 1D, u and v for 2D and for
        // a cube's face, all three for a volume. A cube's third is its face.
        const uint32_t axes = dimension == FetchDimension::D1 ? 1
                            : dimension == FetchDimension::D3 ? 3 : 2;
        Id c[3] = { pick(0),
                    dimension == FetchDimension::D1 ? m_module.ConstantF(0.0f) : pick(1),
                    axes == 3 || dimension == FetchDimension::Cube ? pick(2) : 0 };

        // What the draw's record holds for the slot. Where a pixel program
        // reads the arena as texels, one texel has all of it
        // (bindings::kRecordPixelTexels): the slot's word, the fetch
        // constant's LOD bias and exponent adjust, and one over the size of
        // level 0, in texels -- offsets are in half texels of it, and
        // unnormalised coordinates are texels of it. Otherwise the word is
        // loaded here, the constant's two dwords where they are used, and the
        // image is asked its size.
        const bool texels = m_pixelTexels && m_type == shader::Type::Pixel;
        Id handle, perTexel[3]{}, constantLod = 0, scale = 0;
        if (texels)
        {
            const uint32_t first = bindings::kRecordPixelTexels / 4 + m_slotTexel[slot];
            const Id texel = RecordTexel(first);
            const auto word = [&](Id of, uint32_t i) { return Emit(Op::CompositeExtract, m_uint, { of, i }); };
            handle = word(texel, 0);
            const Id packed = word(texel, 1);
            const uint32_t exponent = (1u << bindings::kTexelExponentBits) - 1;
            constantLod = Emit(Op::Bitcast, m_float,
                               { Emit(Op::BitwiseAnd, m_uint, { packed, m_module.ConstantU(~exponent) }) });
            // Two to the power of the exponent adjust, made as the bits of
            // the float: its exponent field, and nothing below it.
            scale = Emit(Op::Bitcast, m_float,
                         { Emit(Op::ShiftLeftLogical, m_uint,
                                { Emit(Op::IAdd, m_uint,
                                       { Emit(Op::BitwiseAnd, m_uint, { packed, m_module.ConstantU(exponent) }),
                                         m_module.ConstantU(127 - bindings::kTexelExponentBias) }),
                                  m_module.ConstantU(23) }) });
            perTexel[0] = Emit(Op::Bitcast, m_float, { word(texel, 2) });
            perTexel[1] = Emit(Op::Bitcast, m_float, { word(texel, 3) });
            if (axes == 3) perTexel[2] = Emit(Op::Bitcast, m_float, { word(RecordTexel(first + 1), 0) });
        }
        else
        {
            m_module.RequireCapability(kCapabilityImageQuery);
            handle = RecordWord((m_type == shader::Type::Vertex
                                     ? (m_pixelTexels ? bindings::kRecordTexelVertexTextures
                                                      : bindings::kRecordVertexTextures)
                                     : bindings::kRecordTextures) + slot);
        }
        // The slot's image and sampler, by the indices the record holds for it.
        // A hardware draw is many of the title's, each with its own record. In
        // a vertex shader the indices are therefore not the same in every
        // invocation a GPU runs together, and it has to be told so: without
        // NonUniform a driver may take one invocation's texture for all of
        // them. A pixel shader's are the same in all of them when the
        // waterfall runs the program for one record at a time (EmitBody), and
        // saying otherwise makes the driver fetch each pixel's texture on its
        // own: three milliseconds a frame on Adreno. Without the waterfall
        // they are a pixel's own, as a vertex's are.
        const bool perInvocation = !m_waterfall;
        if (perInvocation)
        {
            m_module.RequireExtension("SPV_EXT_descriptor_indexing");
            m_module.RequireCapability(kCapabilityShaderNonUniform);
            m_module.RequireCapability(kCapabilitySampledImageArrayNonUniformIndexing);
        }
        const auto nonUniform = [this, perInvocation](Id id) {
            if (perInvocation)
                Module::Emit(m_module.Decorations(), Op::Decorate,
                             { id, uint32_t(Decoration::NonUniform) });
            return id;
        };
        Id imageIndex = Emit(Op::BitwiseAnd, m_uint,
                             { handle, m_module.ConstantU((1u << bindings::kHandleImageBits) - 1) });
        Id samplerIndex = Emit(Op::ShiftRightLogical, m_uint,
                               { handle, m_module.ConstantU(bindings::kHandleImageBits) });
        // A slot read back through the console's curve has a bit above the
        // sampler's index (bindings::kHandlePiecewise).
        const bool readBack = m_result.readBack >> slot & 1;
        if (readBack)
            samplerIndex = Emit(Op::BitwiseAnd, m_uint,
                                { samplerIndex, m_module.ConstantU(bindings::kSamplerCount - 1) });
        const uint32_t kind = m_result.textureKinds[slot];
        Id bare = nonUniform(Emit(Op::Load, m_textureImageTypes[slot],
                       { nonUniform(Emit(Op::AccessChain,
                              m_module.Pointer(StorageClass::UniformConstant, m_textureImageTypes[slot]),
                              { m_imageArrays[kind], imageIndex })) }));
        Id samplerObject = nonUniform(Emit(Op::Load, m_module.Sampler(),
                                { nonUniform(Emit(Op::AccessChain,
                                       m_module.Pointer(StorageClass::UniformConstant, m_module.Sampler()),
                                       { m_samplers, samplerIndex })) }));
        Id sampler = nonUniform(Emit(Op::SampledImage, m_textureTypes[slot], { bare, samplerObject }));
        Id size = 0;
        if (!texels)
        {
            // The image's own count, which is the fetch's except for a
            // volume read along two axes.
            const uint32_t sizeCount = m_result.textureKinds[slot] == 2 ? 3 : 2;
            size = Emit(Op::ConvertSToF, sizeCount == 3 ? m_module.Float3() : m_module.Float2(),
                        { Emit(Op::ImageQuerySizeLod, m_module.IntVector(sizeCount),
                               { bare, m_module.ConstantS(0) }) });
            size = GuestSize(size, slot, sizeCount);
        }

        // Offsets are in half texels, and every axis gets a sliver more: the
        // hardware turns a coordinate into fixed point with 8 bits below the
        // texel, and a point sample exactly between two texels has to land on
        // the one the console's rounding picks, not wherever float arithmetic
        // does. The sliver is Xenia's, 1.5/1024 of a texel (BSD-3).
        // getWeights asks where between texels the same coordinates fall, and
        // is given them without the sliver.
        const bool weights = op.Opcode() == FetchOpcode::GetWeights;
        const float rounding = weights ? 0.0f : 1.5f / 1024.0f;
        const int32_t offsets[3] = { op.OffsetX(), op.OffsetY(), op.OffsetZ() };
        for (uint32_t i = 0; i < axes; i++)
        {
            Id offset = m_module.ConstantF(float(offsets[i]) * 0.5f + rounding);
            if (texels)
                c[i] = op.CoordinatesUnnormalised()
                    ? Emit(Op::FMul, m_float, { Emit(Op::FAdd, m_float, { c[i], offset }), perTexel[i] })
                    : Emit(Op::FAdd, m_float, { c[i], Emit(Op::FMul, m_float, { offset, perTexel[i] }) });
            else
            {
                Id extent = Component(size, i);
                c[i] = op.CoordinatesUnnormalised()
                    ? Emit(Op::FDiv, m_float, { Emit(Op::FAdd, m_float, { c[i], offset }), extent })
                    : Emit(Op::FAdd, m_float, { c[i], Emit(Op::FDiv, m_float, { offset, extent }) });
            }
        }

        if (weights)
        {
            // getWeights: how far the coordinates are from the first of the
            // texels a linear filter would blend, along each axis: the
            // fraction of the place in texels, half a texel back, since a
            // texel's centre is at its half. Forty-one of Black Ops III's
            // pixel shaders have it, and none of them was usable without.
            // The fourth component is how far the level lies between two
            // mips, and is given as none.
            const Id zero = m_module.ConstantF(0.0f);
            Id components[4] = { zero, zero, zero, zero };
            for (uint32_t i = 0; i < axes; i++)
            {
                const Id texel = texels ? Emit(Op::FDiv, m_float, { c[i], perTexel[i] })
                                        : Emit(Op::FMul, m_float, { c[i], Component(size, i) });
                components[i] = Glsl450(Glsl::Fract, m_float, { Emit(Op::FSub, m_float, { texel, m_module.ConstantF(0.5f) }) });
            }
            WriteFetchResult(op, components, 4);
            return;
        }

        Id coordinates;
        if (dimension == FetchDimension::Cube)
        {
            Id face = offsets[2] ? Emit(Op::FAdd, m_float,
                                        { c[2], m_module.ConstantF(float(offsets[2]) * 0.5f) })
                                 : c[2];
            coordinates = CubeDirection(c[0], c[1], face);
        }
        else if (axes == 3)
            coordinates = Emit(Op::CompositeConstruct, m_module.Float3(), { c[0], c[1], c[2] });
        else if (m_result.textureKinds[slot] == 2)
            // Two axes of a volume: its first slice.
            coordinates = Emit(Op::CompositeConstruct, m_module.Float3(),
                               { c[0], c[1], m_module.ConstantF(0.0f) });
        else
            coordinates = Emit(Op::CompositeConstruct, m_module.Float2(), { c[0], c[1] });

        if (op.Opcode() == FetchOpcode::GetComputedLod)
        {
            // getCompTexLOD: the level of detail the derivatives of these
            // coordinates pick in this texture, before the sampler's clamp,
            // in x. A vertex shader has no derivatives: level 0.
            const Id zero = m_module.ConstantF(0.0f);
            Id level = zero;
            if (m_type == shader::Type::Pixel)
            {
                m_module.RequireCapability(kCapabilityImageQuery);
                level = Emit(Op::CompositeExtract, m_float,
                             { Emit(Op::ImageQueryLod, m_module.Float2(), { sampler, coordinates }), 1u });
            }
            Id components[4] = { level, zero, zero, zero };
            WriteFetchResult(op, components, 4);
            return;
        }

        // The level of detail: the derivatives, the register setTexLOD wrote, or
        // both, moved by the fetch constant's bias (in 32nds) and the
        // instruction's (in 16ths). Implicit LOD needs derivatives, which only a
        // fragment shader has, so a vertex shader always states the level.
        const bool computed = op.UseComputedLod() && m_type == shader::Type::Pixel;
        if (!constantLod)
            constantLod = Emit(Op::FMul, m_float,
                               { SignedField(TextureFetchWord(slot, 4), 12, 10), m_module.ConstantF(1.0f / 32.0f) });
        Id lod = constantLod;
        if (op.UseRegisterLod())
            lod = Emit(Op::FAdd, m_float, { Emit(Op::Load, m_float, { m_lod }), lod });
        if (op.LodBias())
            lod = Emit(Op::FAdd, m_float, { lod, m_module.ConstantF(float(op.LodBias()) / 16.0f) });
        Id sampled;
        if (op.UseRegisterGradients() && m_haveGradients)
        {
            // The gradients the program set, in the coordinates' units (texels
            // where those are texels), and the bias as the factor it is on
            // them: a level is a doubling.
            const Id factor = Glsl450(Glsl::Exp2, m_float, { lod });
            const bool three = m_result.textureKinds[slot] == 2 || dimension == FetchDimension::Cube || axes == 3;
            Id gradients[2];
            for (uint32_t which = 0; which < 2; which++)
            {
                const Id stored = Emit(Op::Load, m_module.Float3(), { m_gradients[which] });
                Id g[3];
                for (uint32_t i = 0; i < 3; i++)
                {
                    g[i] = Component(stored, i);
                    if (op.CoordinatesUnnormalised() && i < axes)
                        g[i] = texels ? Emit(Op::FMul, m_float, { g[i], perTexel[i] })
                                      : Emit(Op::FDiv, m_float, { g[i], Component(size, i) });
                    g[i] = Emit(Op::FMul, m_float, { g[i], factor });
                }
                gradients[which] = three ? Emit(Op::CompositeConstruct, m_module.Float3(), { g[0], g[1], g[2] })
                                         : Emit(Op::CompositeConstruct, m_module.Float2(), { g[0], g[1] });
            }
            sampled = Emit(Op::ImageSampleExplicitLod, m_float4,
                           { sampler, coordinates, kImageOperandGrad, gradients[0], gradients[1] });
        }
        else
            sampled = computed
                ? Emit(Op::ImageSampleImplicitLod, m_float4,
                       { sampler, coordinates, kImageOperandBias, lod })
                : Emit(Op::ImageSampleExplicitLod, m_float4,
                       { sampler, coordinates, kImageOperandLod, lod });
        // The texel, and what is made of it below, in sixteen bits where the
        // temporary it goes to does not keep its precision.
        m_relax = m_relaxThis;
        Relax(sampled, m_float4);

        // A resolve's copy the fetch asks to have linearised, sampled as it
        // is stored (bindings::kPiecewiseReadBack): the inverse of the curve
        // a pixel shader's colour goes through into a gamma target, below
        // (pwl::Linear). The filter has run by then, over stored values
        // where the console's runs over linear ones; within a piece of the
        // curve the two are the same. Only in the slots a draw was seen to
        // bind such a copy in (Translation::readBack): on every fetch of
        // every pixel program it was a tenth more of the graphics chip's
        // time a frame on an Adreno 740 and half as long again to compile.
        if (readBack)
        {
            Id float3 = m_module.Float3();
            Id bool3 = m_module.Vector(m_module.Bool(), 3);
            auto splat = [&](float v) {
                Id c = m_module.ConstantF(v);
                return Emit(Op::CompositeConstruct, float3, { c, c, c });
            };
            Id wanted = Emit(Op::INotEqual, m_bool,
                             { Emit(Op::BitwiseAnd, m_uint, { handle, m_module.ConstantU(bindings::kHandlePiecewise) }),
                               m_module.ConstantU(0) });
            Id rgb = Emit(Op::VectorShuffle, float3, { sampled, sampled, 0, 1, 2 });
            Id stored = Emit(Op::VectorTimesScalar, float3, { rgb, m_module.ConstantF(255.0f) });
            auto atLeast = [&](float edge) {
                return Emit(Op::FOrdGreaterThanEqual, bool3, { stored, splat(edge) });
            };
            const pwl::Piece* const pieces = pwl::kPieces;
            const auto scaleAt = [&](const pwl::Piece& piece) { return splat(piece.slope / pwl::kLinearSteps); };
            const auto offsetAt = [&](const pwl::Piece& piece) { return splat(pwl::Offset(piece)); };
            Id high = atLeast(pieces[3].stored), mid = atLeast(pieces[2].stored), low = atLeast(pieces[1].stored);
            Id scaleOf = Emit(Op::Select, float3,
                              { mid, Emit(Op::Select, float3, { high, scaleAt(pieces[3]), scaleAt(pieces[2]) }),
                                Emit(Op::Select, float3, { low, scaleAt(pieces[1]), scaleAt(pieces[0]) }) });
            Id offsetOf = Emit(Op::Select, float3,
                               { mid, Emit(Op::Select, float3, { high, offsetAt(pieces[3]), offsetAt(pieces[2]) }),
                                 Emit(Op::Select, float3, { low, offsetAt(pieces[1]), offsetAt(pieces[0]) }) });
            Id linear = Emit(Op::FMul, float3, { Emit(Op::FSub, float3, { stored, offsetOf }), scaleOf });
            Id wanted3 = Emit(Op::CompositeConstruct, bool3, { wanted, wanted, wanted });
            Id chosen = Emit(Op::Select, float3, { wanted3, linear, rgb });
            sampled = Emit(Op::CompositeConstruct, m_float4,
                           { Emit(Op::CompositeExtract, m_float, { chosen, 0 }),
                             Emit(Op::CompositeExtract, m_float, { chosen, 1 }),
                             Emit(Op::CompositeExtract, m_float, { chosen, 2 }),
                             Emit(Op::CompositeExtract, m_float, { sampled, 3 }) });
        }
        // The fetch constant's exponent adjust scales what comes back by a
        // power of two.
        if (!scale) scale = Glsl450(Glsl::Exp2, m_float, { SignedField(TextureFetchWord(slot, 3), 13, 6) });
        Id components[4];
        for (uint32_t i = 0; i < 4; i++)
            components[i] = Emit(Op::FMul, m_float, { Component(sampled, i), scale });
        WriteFetchResult(op, components, 4);
        m_relax = false;
    }

    void Translator::TranslateFetch(const Fetch& op)
    {
        // As with the ALU: the fetch happens, its write is suppressed.
        const Id outer = m_condition;
        m_condition = ConditionFor(op.IsPredicated(), op.PredicateCondition());

        switch (op.Opcode())
        {
        case FetchOpcode::VertexFetch:  TranslateVertexFetch(op); break;
        case FetchOpcode::TextureFetch:
        case FetchOpcode::GetWeights:
        case FetchOpcode::GetComputedLod: TranslateTextureFetch(op); break;
        case FetchOpcode::GetGradients: TranslateGetGradients(op); break;
        case FetchOpcode::SetLod:       TranslateSetLod(op); break;
        case FetchOpcode::SetGradientsH: TranslateSetGradients(op, 0); break;
        case FetchOpcode::SetGradientsV: TranslateSetGradients(op, 1); break;
        case FetchOpcode::GetBorderColourFrac:
        {
            // How much of the sample fell outside the texture. No sampler here has a
            // border, so nothing ever does.
            Id zero = m_module.ConstantF(0.0f);
            Id components[4] = { zero, zero, zero, zero };
            WriteFetchResult(op, components, 4);
            break;
        }
        default: Fail("fetch opcode", uint32_t(op.Opcode())); break;
        }
        m_condition = outer;
    }

    // The predicate register, or its negation.
    Id Translator::PredicateIs(bool value)
    {
        Id predicate = Emit(Op::Load, m_bool, { m_predicate });
        return value ? predicate : Emit(Op::LogicalNot, m_bool, { predicate });
    }

    // What an instruction's writes are suppressed under: the block's condition,
    // and the instruction's own predicate when it has one.
    Id Translator::ConditionFor(bool predicated, bool condition)
    {
        if (!predicated) return m_condition;
        Id wanted = PredicateIs(condition);
        return m_condition ? Emit(Op::LogicalAnd, m_bool, { m_condition, wanted }) : wanted;
    }

    // Suppressed under the condition in force exactly as a register write is:
    // the hardware does not run an instruction whose predicate fails, so a
    // predicated setp leaves the predicate as it was. (Call of Duty 4's sun
    // shadow chooses its cascade with a setp_ne inside the predicated half:
    // stored regardless, it sent the pixels of the near cascade through the
    // far one's blend as well.)
    void Translator::StorePredicate(Id value)
    {
        if (m_condition)
            value = Emit(Op::Select, m_bool,
                         { m_condition, value, Emit(Op::Load, m_bool, { m_predicate }) });
        Module::Emit(m_module.Code(), Op::Store, { m_predicate, value });
    }

    // OpKill terminates its block and every block here belongs to the dispatch
    // switch, so the discard is recorded and performed once the sequencer
    // finishes. Observable only to a shader exporting to memory after killing.
    void Translator::RequestKill(Id condition)
    {
        if (m_condition) condition = Emit(Op::LogicalAnd, m_bool, { m_condition, condition });
        Id already = Emit(Op::Load, m_bool, { m_killed });
        Module::Emit(m_module.Code(), Op::Store,
                     { m_killed, Emit(Op::LogicalOr, m_bool, { already, condition }) });
        m_haveKill = true;
        m_result.kills = true;
    }

    // The operand arrives swizzled .z_xy -- the title writes `cube r, src.zzxy,
    // src.yxzz` -- so Z is component 0, X is component 2 and Y is component 3.
    // Component 1 is the one that is skipped. The result is (T, S, 2 * major
    // axis, face). Selects rather than branches, to stay in one basic block. The
    // second operand is decorative: the hardware reads XYZ from the first alone.
    Id Translator::CubeCoordinates(Id a, Id)
    {
        Id x = Component(a, 2), y = Component(a, 3), z = Component(a, 0);
        auto abs = [&](Id v) { return Glsl450(Glsl::FAbs, m_float, { v }); };
        Id ax = abs(x), ay = abs(y), az = abs(z);
        auto negate = [&](Id v) { return Emit(Op::FNegate, m_float, { v }); };
        auto ge = [&](Id p, Id q) { return Emit(Op::FOrdGreaterThanEqual, m_bool, { p, q }); };
        auto pick = [&](Id cond, Id t, Id f) { return Emit(Op::Select, m_float, { cond, t, f }); };

        Id zero = m_module.ConstantF(0.0f);
        Id zMajor = Emit(Op::LogicalAnd, m_bool, { ge(az, ax), ge(az, ay) });
        Id yMajor = Emit(Op::LogicalAnd, m_bool,
                         { Emit(Op::LogicalNot, m_bool, { zMajor }), ge(ay, ax) });
        Id zNeg = Emit(Op::FOrdLessThan, m_bool, { z, zero });
        Id yNeg = Emit(Op::FOrdLessThan, m_bool, { y, zero });
        Id xNeg = Emit(Op::FOrdLessThan, m_bool, { x, zero });

        Id sc = pick(zMajor, pick(zNeg, negate(x), x),
                pick(yMajor, x, pick(xNeg, z, negate(z))));
        Id tc = pick(zMajor, negate(y),
                pick(yMajor, pick(yNeg, negate(z), z), negate(y)));
        Id ma = pick(zMajor, z, pick(yMajor, y, x));
        Id face = pick(zMajor, pick(zNeg, m_module.ConstantF(5.0f), m_module.ConstantF(4.0f)),
                  pick(yMajor, pick(yNeg, m_module.ConstantF(3.0f), m_module.ConstantF(2.0f)),
                               pick(xNeg, m_module.ConstantF(1.0f), m_module.ConstantF(0.0f))));
        Id twoMa = Emit(Op::FMul, m_float, { ma, m_module.ConstantF(2.0f) });
        return BuildVector(tc, sc, twoMa, face);
    }


    void Translator::EmitSequencerState()
    {
        Id uintPointer = m_module.Pointer(StorageClass::Function, m_uint);
        Id zero = m_module.ConstantU(0);
        auto scalar = [&](Id& slot, const char* name) {
            slot = m_module.Allocate();
            Module::Emit(m_module.Code(), Op::Variable,
                         { uintPointer, slot, uint32_t(StorageClass::Function), zero });
            Module::EmitString(m_module.Debug(), Op::Name, { slot }, name);
        };
        const bool needsSequencer = !m_linear && !Structured();
        if (needsSequencer) scalar(m_pc, "pc");
        scalar(m_lastFetchBase, "vertex_fetch_address");
        if (m_exchange) scalar(m_lastFetchEndian, "vertex_fetch_endian");

        Id floatPointer = m_module.Pointer(StorageClass::Function, m_float);
        m_previousScalar = m_module.Allocate();
        Module::Emit(m_module.Code(), Op::Variable,
                     { floatPointer, m_previousScalar, uint32_t(StorageClass::Function),
                       m_module.ConstantF(0.0f) });
        Module::EmitString(m_module.Debug(), Op::Name, { m_previousScalar }, "previous_scalar");
        if (needsSequencer)
        {
            scalar(m_loopDepth, "loop_depth");
            scalar(m_callDepth, "call_depth");
        }

        // aL is signed and clamped to [-256, 256] by the sequencer.
        Id intPointer = m_module.Pointer(StorageClass::Function, m_int);
        m_addressRegister = m_module.Allocate();
        Module::Emit(m_module.Code(), Op::Variable,
                     { intPointer, m_addressRegister, uint32_t(StorageClass::Function),
                       m_module.ConstantS(0) });
        Module::EmitString(m_module.Debug(), Op::Name, { m_addressRegister }, "aL");
        m_a0 = m_module.Allocate();
        Module::Emit(m_module.Code(), Op::Variable,
                     { intPointer, m_a0, uint32_t(StorageClass::Function),
                       m_module.ConstantS(0) });
        Module::EmitString(m_module.Debug(), Op::Name, { m_a0 }, "a0");
        m_lod = m_module.Allocate();
        Module::Emit(m_module.Code(), Op::Variable,
                     { floatPointer, m_lod, uint32_t(StorageClass::Function),
                       m_module.ConstantF(0.0f) });
        Module::EmitString(m_module.Debug(), Op::Name, { m_lod }, "lod");
        if (m_haveGradients)
        {
            const Id float3 = m_module.Float3();
            const Id pointer3 = m_module.Pointer(StorageClass::Function, float3);
            for (uint32_t which = 0; which < 2; which++)
            {
                m_gradients[which] = m_module.Allocate();
                Module::Emit(m_module.Code(), Op::Variable,
                             { pointer3, m_gradients[which], uint32_t(StorageClass::Function),
                               m_module.ConstantNull(float3) });
                Module::EmitString(m_module.Debug(), Op::Name, { m_gradients[which] }, which ? "gradientV" : "gradientH");
            }
        }

        Id boolPointer2 = m_module.Pointer(StorageClass::Function, m_bool);
        m_killed = m_module.Allocate();
        Module::Emit(m_module.Code(), Op::Variable,
                     { boolPointer2, m_killed, uint32_t(StorageClass::Function),
                       m_module.ConstantFalseValue() });
        Module::EmitString(m_module.Debug(), Op::Name, { m_killed }, "killed");
        if (m_forwardCrossing)
        {
            m_jumpTaken.assign(m_flow.size(), 0);
            for (uint32_t i = 0; i < m_flow.size(); i++)
            {
                if (m_flow[i].Opcode() != ControlFlowOpcode::CondJmp) continue;
                m_jumpTaken[i] = m_module.Allocate();
                Module::Emit(m_module.Code(), Op::Variable,
                             { boolPointer2, m_jumpTaken[i], uint32_t(StorageClass::Function),
                               m_module.ConstantFalseValue() });
                Module::EmitString(m_module.Debug(), Op::Name, { m_jumpTaken[i] }, "jump_taken");
            }
        }

        if (needsSequencer)
        {
            Id stack = m_module.ArrayOf(m_uint, kLoopStackDepth);
            Id stackPointer = m_module.Pointer(StorageClass::Function, stack);
            auto array = [&](Id& slot, const char* name) {
                slot = m_module.Allocate();
                Module::Emit(m_module.Code(), Op::Variable,
                             { stackPointer, slot, uint32_t(StorageClass::Function),
                               m_module.ConstantNull(stack) });
                Module::EmitString(m_module.Debug(), Op::Name, { slot }, name);
            };
            array(m_loopIterators, "loop_iterators");
            array(m_loopIds, "loop_ids");
            array(m_callStack, "call_stack");
        }
        if (m_sequencerLoops)
        {
            m_loopCounters.assign(m_flow.size(), 0);
            for (uint32_t i = 0; i < m_flow.size(); i++)
                if (m_loopClose[i]) scalar(m_loopCounters[i], "loop_iterator");
        }
    }

    // aL = iterator * step + start, from the innermost loop's constant,
    // clamped to [-256, 256]. Step and start are signed 8-bit fields.
    void Translator::UpdateAddressRegister(Id constant, Id iterator)
    {
        Id start = Emit(Op::BitwiseAnd, m_uint,
                        { Emit(Op::ShiftRightLogical, m_uint, { constant, m_module.ConstantU(8) }),
                          m_module.ConstantU(0xFF) });
        Id step = Emit(Op::BitwiseAnd, m_uint,
                       { Emit(Op::ShiftRightLogical, m_uint, { constant, m_module.ConstantU(16) }),
                         m_module.ConstantU(0xFF) });
        // Values above 127 are negative.
        Id signedStep = Emit(Op::Bitcast, m_int, { step });
        Id negative = Emit(Op::SGreaterThan, m_bool, { signedStep, m_module.ConstantS(127) });
        signedStep = Emit(Op::Select, m_int,
                          { negative, Emit(Op::ISub, m_int, { signedStep, m_module.ConstantS(256) }),
                            signedStep });
        Id value = Emit(Op::IAdd, m_int,
                        { Emit(Op::IMul, m_int, { Emit(Op::Bitcast, m_int, { iterator }), signedStep }),
                          Emit(Op::Bitcast, m_int, { start }) });
        value = Glsl450(Glsl::SClamp, m_int,
                        { value, m_module.ConstantS(-256), m_module.ConstantS(256) });
        Module::Emit(m_module.Code(), Op::Store, { m_addressRegister, value });
    }

    // `self` is the instruction's index, and every path through has to leave
    // the program counter set.
    void Translator::EmitControlFlow(const ControlFlow& cf, uint32_t self)
    {
        const uint32_t next = self + 1;
        const uint32_t stop = uint32_t(m_flow.size());   // no case: falls to default

        switch (cf.Opcode())
        {
        case ControlFlowOpcode::Nop:
        case ControlFlowOpcode::Alloc:
        case ControlFlowOpcode::MarkVsFetchDone:
            SetPcTo(next);
            return;

        case ControlFlowOpcode::CondExec:
        case ControlFlowOpcode::CondExecEnd:
        {
            // Same shape as a predicated block, but on a boolean constant. Both are
            // uniform within the block, so a select on every store is exact.
            Id value = BoolConstant(cf.BoolAddress());
            m_condition = cf.PredicateCondition()
                        ? value
                        : Emit(Op::LogicalNot, m_bool, { value });
            break;
        }

        case ControlFlowOpcode::CondExecPred:
        case ControlFlowOpcode::CondExecPredEnd:
        case ControlFlowOpcode::CondExecPredClean:
        case ControlFlowOpcode::CondExecPredCleanEnd:
        {
            m_condition = PredicateIs(cf.PredicateCondition());
            break;
        }

        case ControlFlowOpcode::Exec:
        case ControlFlowOpcode::ExecEnd:
            break;

        case ControlFlowOpcode::LoopStart:
        {
            // Reset the iterator unless this is a repeat, then skip the whole loop if
            // it has already run its count.
            Id depth = Emit(Op::Load, m_uint, { m_loopDepth });
            Id id = m_module.ConstantU(cf.LoopId());
            SetArrayElement(m_loopIds, depth, id);
            if (!cf.IsRepeat()) SetArrayElement(m_loopIterators, depth, m_module.ConstantU(0));
            Id iterator = ArrayElement(m_loopIterators, depth);
            Id count = Emit(Op::BitwiseAnd, m_uint,
                            { LoopConstant(id), m_module.ConstantU(0xFF) });
            Id done = Emit(Op::UGreaterThanEqual, m_bool, { iterator, count });
            // Entering the loop pushes and sets aL; skipping it does neither.
            Id entered = Emit(Op::IAdd, m_uint, { depth, m_module.ConstantU(1) });
            Module::Emit(m_module.Code(), Op::Store,
                         { m_loopDepth, Emit(Op::Select, m_uint, { done, depth, entered }) });
            UpdateAddressRegister(LoopConstant(ArrayElement(m_loopIds, depth)), iterator);
            SetPc(Emit(Op::Select, m_uint,
                       { done, m_module.ConstantU(cf.Target()), m_module.ConstantU(next) }));
            return;
        }

        case ControlFlowOpcode::LoopEnd:
        {
            // Go round again unless the count is exhausted or a predicated break
            // fires.
            Id depth = Emit(Op::Load, m_uint, { m_loopDepth });
            Id inner = Emit(Op::ISub, m_uint, { depth, m_module.ConstantU(1) });
            Id id = ArrayElement(m_loopIds, inner);
            Id iterator = Emit(Op::IAdd, m_uint,
                               { ArrayElement(m_loopIterators, inner), m_module.ConstantU(1) });
            SetArrayElement(m_loopIterators, inner, iterator);
            Id count = Emit(Op::BitwiseAnd, m_uint,
                            { LoopConstant(id), m_module.ConstantU(0xFF) });
            Id more = Emit(Op::ULessThan, m_bool, { iterator, count });
            if (cf.IsPredicatedBreak())
            {
                Id breaks = PredicateIs(cf.LoopCondition());
                more = Emit(Op::LogicalAnd, m_bool,
                            { more, Emit(Op::LogicalNot, m_bool, { breaks }) });
            }
            // Leaving pops; going round again keeps the depth and steps aL.
            Module::Emit(m_module.Code(), Op::Store,
                         { m_loopDepth, Emit(Op::Select, m_uint, { more, depth, inner }) });
            UpdateAddressRegister(LoopConstant(ArrayElement(m_loopIds, inner)), iterator);
            SetPc(Emit(Op::Select, m_uint,
                       { more, m_module.ConstantU(cf.Target()), m_module.ConstantU(next) }));
            return;
        }

        case ControlFlowOpcode::CondCall:
        {
            Id depth = Emit(Op::Load, m_uint, { m_callDepth });
            Id room = Emit(Op::ULessThan, m_bool, { depth, m_module.ConstantU(kLoopStackDepth) });
            Id taken = JumpTaken(cf);
            taken = taken ? Emit(Op::LogicalAnd, m_bool, { taken, room }) : room;
            // The stack slot is written unconditionally and the depth only when the
            // call is taken, which keeps this one basic block.
            Id slot = Emit(Op::Select, m_uint,
                           { room, depth, m_module.ConstantU(kLoopStackDepth - 1) });
            SetArrayElement(m_callStack, slot, m_module.ConstantU(next));
            Module::Emit(m_module.Code(), Op::Store,
                         { m_callDepth, Emit(Op::Select, m_uint,
                             { taken, Emit(Op::IAdd, m_uint, { depth, m_module.ConstantU(1) }),
                               depth }) });
            SetPc(Emit(Op::Select, m_uint,
                       { taken, m_module.ConstantU(cf.Target()), m_module.ConstantU(next) }));
            return;
        }

        case ControlFlowOpcode::Return:
        {
            // A return outside a call is well defined: it does nothing.
            Id depth = Emit(Op::Load, m_uint, { m_callDepth });
            Id inCall = Emit(Op::ULessThan, m_bool, { m_module.ConstantU(0), depth });
            Id inner = Emit(Op::Select, m_uint,
                            { inCall, Emit(Op::ISub, m_uint, { depth, m_module.ConstantU(1) }),
                              m_module.ConstantU(0) });
            Module::Emit(m_module.Code(), Op::Store, { m_callDepth, inner });
            SetPc(Emit(Op::Select, m_uint,
                       { inCall, ArrayElement(m_callStack, inner), m_module.ConstantU(next) }));
            return;
        }

        case ControlFlowOpcode::CondJmp:
        {
            Id taken = JumpTaken(cf);
            if (!taken) { SetPcTo(cf.Target()); return; }
            SetPc(Emit(Op::Select, m_uint,
                       { taken, m_module.ConstantU(cf.Target()), m_module.ConstantU(next) }));
            return;
        }

        default:
            Fail("control flow opcode", uint32_t(cf.Opcode()));
            return;
        }

        for (uint32_t n = 0; n < cf.Count(); n++)
        {
            const size_t at = size_t(cf.Address() + n) * 3;
            if (at + 3 > m_count) { Fail("instruction past the end of the program", uint32_t(at)); return; }
            m_result.instructionCount++;
            m_relaxThis = m_relaxAt[at / 3] != 0;
            if (cf.IsFetch(n)) TranslateFetch({ m_words[at], m_words[at + 1], m_words[at + 2] });
            else               TranslateAlu({ m_words[at], m_words[at + 1], m_words[at + 2] });
            if (m_debug && cf.Address() + n == DebugConfig().instruction)
                Module::Emit(m_module.Code(), Op::Store, { m_debugValue, LoadTemp(DebugConfig().reg) });
        }
        m_condition = 0;
        SetPcTo(cf.IsEnd() ? stop : next);
    }


    // Control flow instructions first up to end of a program whose jumps are
    // loops (Analyze): each loop's instructions once, then again while its
    // jump is taken, as the sequencer runs them.
    void Translator::EmitLoopSpan(uint32_t first, uint32_t end)
    {
        auto& code = m_module.Code();
        for (uint32_t i = first; i < end; i++)
        {
            const uint32_t jump = m_loopEnd[i];
            if (!jump)
            {
                EmitControlFlow(m_flow[i], i);
                if (!m_result.error.empty()) return;
                continue;
            }
            const Id header = m_module.Allocate(), body = m_module.Allocate();
            const Id continueTarget = m_module.Allocate(), merge = m_module.Allocate();

            // The block that branches here dominates the loop and what comes
            // after it (PlaceRecordLoads).
            const uint32_t from = m_block;
            const uint32_t depth = from >= kInCase ? m_jumpBlocks[from - kInCase].depth + 1 : 1;
            (from >= kInCase ? m_jumpBlocks[from - kInCase].end : m_blockEnd[kInEntry]) = code.size();
            Module::Emit(code, Op::Branch, { header });
            Module::Emit(code, Op::Label, { header });
            Module::Emit(code, Op::LoopMerge, { merge, continueTarget, kLoopControlNone });
            Module::Emit(code, Op::Branch, { body });

            Module::Emit(code, Op::Label, { body });
            m_block = kInCase + uint32_t(m_jumpBlocks.size());
            m_jumpBlocks.push_back({ from, depth, 0 });
            // The opening is this span's own from here on.
            m_loopEnd[i] = 0;
            EmitLoopSpan(i, jump);
            if (!m_result.error.empty()) return;
            const Id taken = JumpTaken(m_flow[jump]);
            Module::Emit(code, Op::Branch, { continueTarget });
            Module::Emit(code, Op::Label, { continueTarget });
            Module::Emit(code, Op::BranchConditional, { taken, header, merge });

            Module::Emit(code, Op::Label, { merge });
            m_block = kInCase + uint32_t(m_jumpBlocks.size());
            m_jumpBlocks.push_back({ from, depth, 0 });
            i = jump;
        }
    }

    // Control flow instructions first up to end of a program whose loops are
    // the sequencer's own (Analyze): each loop_start ... loop_end a selection
    // that skips a loop of no turns and a loop around its instructions, with
    // the dispatcher's arithmetic (EmitControlFlow) -- the iterator from 0,
    // the count the loop constant's low byte, aL set at the start and at
    // every end, the predicated break -- and no counter or switch.
    void Translator::EmitSequencerLoopSpan(uint32_t first, uint32_t end)
    {
        auto& code = m_module.Code();
        for (uint32_t i = first; i < end; i++)
        {
            const ControlFlow& cf = m_flow[i];
            const uint32_t close = m_loopClose[i];
            if (!close)
            {
                EmitControlFlow(cf, i);
                if (!m_result.error.empty()) return;
                continue;
            }
            const Id iterator = m_loopCounters[i];
            const Id constant = LoopConstant(m_module.ConstantU(cf.LoopId()));
            const Id count = Emit(Op::BitwiseAnd, m_uint, { constant, m_module.ConstantU(0xFF) });
            Module::Emit(code, Op::Store, { iterator, m_module.ConstantU(0) });
            UpdateAddressRegister(constant, m_module.ConstantU(0));
            const Id enter = Emit(Op::ULessThan, m_bool, { m_module.ConstantU(0), count });

            const Id header = m_module.Allocate(), body = m_module.Allocate();
            const Id continueTarget = m_module.Allocate(), merge = m_module.Allocate(), after = m_module.Allocate();
            // The block that branches here dominates the loop and what comes
            // after it (PlaceRecordLoads).
            const uint32_t from = m_block;
            const uint32_t depth = from >= kInCase ? m_jumpBlocks[from - kInCase].depth + 1 : 1;
            (from >= kInCase ? m_jumpBlocks[from - kInCase].end : m_blockEnd[kInEntry]) = code.size();
            Module::Emit(code, Op::SelectionMerge, { after, kSelectionControlNone });
            Module::Emit(code, Op::BranchConditional, { enter, header, after });
            Module::Emit(code, Op::Label, { header });
            Module::Emit(code, Op::LoopMerge, { merge, continueTarget, kLoopControlNone });
            Module::Emit(code, Op::Branch, { body });

            Module::Emit(code, Op::Label, { body });
            m_block = kInCase + uint32_t(m_jumpBlocks.size());
            m_jumpBlocks.push_back({ from, depth, 0 });
            EmitSequencerLoopSpan(i + 1, close);
            if (!m_result.error.empty()) return;
            const ControlFlow& last = m_flow[close];
            const Id turned = Emit(Op::IAdd, m_uint, { Emit(Op::Load, m_uint, { iterator }), m_module.ConstantU(1) });
            Module::Emit(code, Op::Store, { iterator, turned });
            Id more = Emit(Op::ULessThan, m_bool, { turned, count });
            if (last.IsPredicatedBreak())
                more = Emit(Op::LogicalAnd, m_bool,
                            { more, Emit(Op::LogicalNot, m_bool, { PredicateIs(last.LoopCondition()) }) });
            UpdateAddressRegister(constant, turned);
            Module::Emit(code, Op::Branch, { continueTarget });
            Module::Emit(code, Op::Label, { continueTarget });
            Module::Emit(code, Op::BranchConditional, { more, header, merge });

            Module::Emit(code, Op::Label, { merge });
            Module::Emit(code, Op::Branch, { after });
            Module::Emit(code, Op::Label, { after });
            m_block = kInCase + uint32_t(m_jumpBlocks.size());
            m_jumpBlocks.push_back({ from, depth, 0 });
            i = close;
        }
    }


    // A program whose forward jumps cross (Analyze), without the dispatcher:
    // each jump has a flag, set where the jump is reached and taken, and a
    // run of control flow instructions that the same jumps pass over is a
    // selection on none of their flags being set. No loop and no counter: a
    // jump only ever leaves out what comes after it.
    void Translator::EmitCrossingJumps()
    {
        auto& code = m_module.Code();
        const uint32_t caseCount = uint32_t(m_flow.size());
        // The jumps that pass over an instruction: before it, landing after it.
        const auto over = [this](uint32_t at) {
            std::vector<uint32_t> jumps;
            for (uint32_t i = 0; i < at; i++)
                if (m_flow[i].Opcode() == ControlFlowOpcode::CondJmp && m_flow[i].Target() > at) jumps.push_back(i);
            return jumps;
        };
        for (uint32_t first = 0; first < caseCount;)
        {
            const std::vector<uint32_t> jumps = over(first);
            uint32_t end = first + 1;
            while (end < caseCount && over(end) == jumps) end++;

            Id merge = 0;
            const uint32_t from = m_block;
            const uint32_t depth = from >= kInCase ? m_jumpBlocks[from - kInCase].depth + 1 : 1;
            if (!jumps.empty())
            {
                Id skipped = Emit(Op::Load, m_bool, { m_jumpTaken[jumps[0]] });
                for (size_t i = 1; i < jumps.size(); i++)
                    skipped = Emit(Op::LogicalOr, m_bool, { skipped, Emit(Op::Load, m_bool, { m_jumpTaken[jumps[i]] }) });
                const Id reached = Emit(Op::LogicalNot, m_bool, { skipped });
                merge = m_module.Allocate();
                const Id run = m_module.Allocate();
                // Both blocks are dominated by the one that branches here.
                (from >= kInCase ? m_jumpBlocks[from - kInCase].end : m_blockEnd[kInEntry]) = code.size();
                Module::Emit(code, Op::SelectionMerge, { merge, kSelectionControlNone });
                Module::Emit(code, Op::BranchConditional, { reached, run, merge });
                Module::Emit(code, Op::Label, { run });
                m_block = kInCase + uint32_t(m_jumpBlocks.size());
                m_jumpBlocks.push_back({ from, depth, 0 });
            }
            for (uint32_t i = first; i < end; i++)
            {
                const ControlFlow& cf = m_flow[i];
                if (cf.Opcode() != ControlFlowOpcode::CondJmp)
                {
                    EmitControlFlow(cf, i);
                    if (!m_result.error.empty()) return;
                    continue;
                }
                Id taken = JumpTaken(cf);
                if (!taken) taken = Emit(Op::LogicalNot, m_bool, { m_module.ConstantFalseValue() });
                Module::Emit(code, Op::Store, { m_jumpTaken[i], taken });
            }
            if (merge)
            {
                Module::Emit(code, Op::Branch, { merge });
                Module::Emit(code, Op::Label, { merge });
                m_block = kInCase + uint32_t(m_jumpBlocks.size());
                m_jumpBlocks.push_back({ from, depth, 0 });
            }
            first = end;
        }
    }


    void Translator::EmitBody()
    {
        Id functionType = m_module.Allocate();
        Module::Emit(m_module.Declarations(), Op::TypeFunction, { functionType, m_void });

        Id entry = m_module.Allocate();
        m_module.EntryPoint(m_type == shader::Type::Vertex ? kExecutionModelVertex
                                                           : kExecutionModelFragment,
                            entry, "main", m_entryInterface);
        if (m_type == shader::Type::Pixel)
            Module::Emit(m_module.ExecutionModes(), Op::ExecutionMode,
                         { entry, kExecutionModeOriginUpperLeft });
        if (m_fragDepth)
            Module::Emit(m_module.ExecutionModes(), Op::ExecutionMode,
                         { entry, kExecutionModeDepthReplacing });

        Module::Emit(m_module.Code(), Op::Function,
                     { m_void, entry, kFunctionControlNone, functionType });
        Id label = m_module.Allocate();
        Module::Emit(m_module.Code(), Op::Label, { label });

        // SPIR-V wants every function variable declared in the entry block, and
        // drivers promote them to registers, so this saves building SSA by hand.
        // The registers start at zero, as Xenia has them: a title's shader may
        // read components it never wrote (a .xy written, the .xyzw read and the
        // rest multiplied away). An uninitialised SPIR-V variable is undefined:
        // llvmpipe happens to zero-fill it, a GPU may leave NaN there.
        Id temps = m_module.ArrayOf(m_float4, kTempRegisterCount);
        Id pointer = m_module.Pointer(StorageClass::Function, temps);
        m_temps = m_module.Allocate();
        Module::Emit(m_module.Code(), Op::Variable,
                     { pointer, m_temps, uint32_t(StorageClass::Function), m_module.ConstantNull(temps) });
        Module::EmitString(m_module.Debug(), Op::Name, { m_temps }, "r");
        if (m_debug)
        {
            const Id debugPointer = m_module.Pointer(StorageClass::Function, m_float4);
            m_debugValue = m_module.Allocate();
            Module::Emit(m_module.Code(), Op::Variable,
                         { debugPointer, m_debugValue, uint32_t(StorageClass::Function),
                           m_module.ConstantNull(m_float4) });
        }

        Id boolPointer = m_module.Pointer(StorageClass::Function, m_bool);
        m_predicate = m_module.Allocate();
        Module::Emit(m_module.Code(), Op::Variable,
                     { boolPointer, m_predicate, uint32_t(StorageClass::Function),
                       m_module.ConstantFalseValue() });
        if (m_fragDepth)
        {
            m_depth = m_module.Allocate();
            Module::Emit(m_module.Code(), Op::Variable,
                         { m_module.Pointer(StorageClass::Function, m_float), m_depth,
                           uint32_t(StorageClass::Function) });
            Module::EmitString(m_module.Debug(), Op::Name, { m_depth }, "depth");
        }

        EmitSequencerState();

        // The record's offset, for every block below. A vertex's index is two
        // things (bindings.h): less the base vertex, which is where the
        // hardware draw's draw table is, its high half is the entry of that
        // table the vertex's own draw has, and its low half counts from the
        // guest index that entry holds beside the record's offset. One
        // hardware draw is many of the title's, so the record is a value per
        // vertex here, and per primitive in the pixel stage (below).
        if (m_type == shader::Type::Vertex)
        {
            const Id baseVertex = Emit(Op::Load, m_int, { m_baseVertex });
            const Id encoded = Emit(Op::Bitcast, m_uint,
                                    { Emit(Op::ISub, m_int,
                                           { Emit(Op::Load, m_int, { m_vertexIndex }), baseVertex }) });
            const Id slot = Emit(Op::ShiftRightLogical, m_uint,
                                 { encoded, m_module.ConstantU(bindings::kTableIndexBits) });
            Id base;
            m_result.loads[shader::kLoadDrawTable] += 2;
            if (m_texels)
            {
                // The entry is two texels of four dwords, the table at a
                // multiple of four: both fetched here, the second for
                // nothing where the program reads none of its words, which
                // a driver drops.
                static_assert(bindings::kTableTexelWords == 8, "an entry is two texels");
                const Id texel = Emit(Op::IAdd, m_uint,
                    { Emit(Op::ShiftRightLogical, m_uint,
                           { Emit(Op::Bitcast, m_uint, { baseVertex }), m_module.ConstantU(2) }),
                      Emit(Op::ShiftLeftLogical, m_uint, { slot, m_module.ConstantU(1) }) });
                m_entry[0] = ArenaWords4(texel);
                m_entry[1] = ArenaWords4(Emit(Op::IAdd, m_uint, { texel, m_module.ConstantU(1) }));
                m_record = Emit(Op::CompositeExtract, m_uint, { m_entry[0], 0 });
                Module::Emit(m_module.Code(), Op::Store, { m_recordOutput, m_record });
                base = Emit(Op::CompositeExtract, m_uint, { m_entry[0], 1 });
            }
            else
            {
                static_assert(bindings::kTableWords == 2, "an entry is found with a shift");
                const Id entry = Emit(Op::IAdd, m_uint,
                                      { Emit(Op::Bitcast, m_uint, { baseVertex }),
                                        Emit(Op::ShiftLeftLogical, m_uint, { slot, m_module.ConstantU(1) }) });
                m_record = ArenaWord(entry);
                Module::Emit(m_module.Code(), Op::Store, { m_recordOutput, m_record });
                base = ArenaWord(Emit(Op::IAdd, m_uint, { entry, m_module.ConstantU(1) }));
            }

            // The index the title's draw names, which the sequencer puts in r0.x.
            const Id index = Emit(Op::IAdd, m_uint,
                                  { base, Emit(Op::BitwiseAnd, m_uint,
                                               { encoded, m_module.ConstantU(
                                                              (1u << bindings::kTableIndexBits) - 1) }) });
            Id asFloat = Emit(Op::ConvertSToF, m_float, { Emit(Op::Bitcast, m_int, { index }) });
            Id zero = m_module.ConstantF(0.0f);
            Id value = Emit(Op::CompositeConstruct, m_float4, { asFloat, zero, zero, zero });
            Module::Emit(m_module.Code(), Op::Store,
                         { TempPointer(m_module.ConstantS(0)), value });
        }

        if (m_type == shader::Type::Vertex)
        {
            const Id zero = m_module.ConstantF(0.0f);
            const Id zero4 = Emit(Op::CompositeConstruct, m_float4, { zero, zero, zero, zero });
            for (uint32_t i = 0; i < kInterpolatorCount; i++)
                if (m_interpolators[i])
                    Module::Emit(m_module.Code(), Op::Store, { m_interpolators[i], zero4 });
            if (m_pointSize)
                Module::Emit(m_module.Code(), Op::Store, { m_pointSize, m_module.ConstantF(1.0f) });
        }

        // A pixel shader takes the record as a flat value, and a subgroup may
        // hold pixels of two of the title's draws. Read as it comes, the record
        // is a value a pixel, and so is every address made from it and every
        // texture index: on Adreno that nearly doubled the pixel work of a
        // frame. So the program runs in a waterfall, once for each record the
        // subgroup holds:
        //
        //   loop { r = first(record); if (record == r) { program; break; } }
        //
        // A pass takes the record of the first invocation still in the loop
        // and runs the whole program for the invocations that share it, which
        // then leave; the rest go round again. Inside a pass the record is
        // one value for the subgroup, which the driver keeps in one scalar
        // register. Nearly every subgroup holds one draw and makes one pass.
        //
        // The four pixels of a quad are rasterised from one primitive, helper
        // invocations included, so they carry one flat value, make the same
        // pass and stay together for the derivatives a texture fetch or
        // getGradients takes. A driver that gave a helper invocation some
        // other flat value would split the quad, and the level of detail
        // chosen along that primitive's edge would be wrong.
        //
        // The loop ends because the first invocation always equals itself. It
        // would not on a driver whose broadcast answered with an invocation
        // that had already left.
        //
        // A device without subgroup ballot in the fragment stage has no
        // `first` (shader::PixelRecord): there each pixel reads the flat value
        // as it comes and pays what the waterfall saves.
        Id waterfallHeader = 0, waterfallSkip = 0, waterfallContinue = 0, waterfallMerge = 0;
        if (m_type == shader::Type::Pixel)
        {
            for (uint32_t i = 0; i < kInterpolatorCount; i++)
                if (m_interpolators[i] && i != m_paramGen)
                {
                    Id value = Emit(Op::Load, m_float4, { m_interpolators[i] });
                    Module::Emit(m_module.Code(), Op::Store,
                                 { TempPointer(m_module.ConstantS(int32_t(i))), value });
                }
            // The depth is the pixel's own until the program exports one.
            if (m_fragDepth)
                Module::Emit(m_module.Code(), Op::Store,
                             { m_depth, Emit(Op::CompositeExtract, m_float,
                                             { Emit(Op::Load, m_float4, { m_fragCoord }), 2 }) });
        }
        if (m_type == shader::Type::Pixel && !m_waterfall)
            m_record = Emit(Op::Load, m_uint, { m_recordInput });
        if (m_waterfall)
        {
            const Id flat = Emit(Op::Load, m_uint, { m_recordInput });
            waterfallHeader = m_module.Allocate();
            // The test needs a block of its own, a block having one merge
            // instruction, and a merge block that is not the loop's continue
            // target, as the dispatcher's switch does.
            const Id test = m_module.Allocate();
            const Id pass = m_module.Allocate();
            waterfallSkip = m_module.Allocate();
            waterfallContinue = m_module.Allocate();
            waterfallMerge = m_module.Allocate();
            Module::Emit(m_module.Code(), Op::Branch, { waterfallHeader });
            Module::Emit(m_module.Code(), Op::Label, { waterfallHeader });
            Module::Emit(m_module.Code(), Op::LoopMerge,
                         { waterfallMerge, waterfallContinue, kLoopControlNone });
            Module::Emit(m_module.Code(), Op::Branch, { test });

            Module::Emit(m_module.Code(), Op::Label, { test });
            m_record = Emit(Op::GroupNonUniformBroadcastFirst, m_uint,
                            { m_module.ConstantU(kScopeSubgroup), flat });
            const Id mine = Emit(Op::IEqual, m_bool, { flat, m_record });
            Module::Emit(m_module.Code(), Op::SelectionMerge, { waterfallSkip, kSelectionControlNone });
            Module::Emit(m_module.Code(), Op::BranchConditional, { mine, pass, waterfallSkip });

            // The program's entry block (m_block is kInEntry): every block
            // from here to the end of the program is dominated by it, and the
            // record words are loaded no earlier (PlaceRecordLoads).
            Module::Emit(m_module.Code(), Op::Label, { pass });
        }
        if (m_paramGen != shader::kNoParamGen) EmitParamGen();

        // The sequencer is a program counter over the control flow list, and Xenos
        // jumps, calls and loops move it arbitrarily. Rather than recover structured
        // control flow, the module runs one loop whose body is a switch on the
        // counter, each control flow instruction a case:
        //
        //   loop { switch (pc) { case 0: ...; pc = 1; ... default: break; } }
        //
        // Most programs have no jumps, calls or loops (nine in ten of the
        // game's pixel shaders, every vertex shader). The counter then only
        // ever steps through the cases in order, and the list ends at the
        // first End (DecodeControlFlow stops there), so those are emitted
        // straight-line instead. Drivers do not undo the loop themselves --
        // RADV keeps the switch, and every register live across it -- so the
        // straight-line form needs fewer registers and instructions. Neither
        // this form nor the next has a counter (Analyze, EmitSequencerState).
        const uint32_t caseCount = uint32_t(m_flow.size());
        if (m_linear)
        {
            for (uint32_t i = 0; i < caseCount; i++)
            {
                EmitControlFlow(m_flow[i], i);
                if (!m_result.error.empty()) return;
            }
        }
        else if (m_forwardJumpsOnly)
        {
            // Forward jumps alone, none inside another's span (Analyze): each
            // is a selection around the instructions it skips, with no loop
            // and no switch. Mali's compiler took minutes over the dispatcher
            // for such a program and takes milliseconds over this.
            uint32_t i = 0;
            while (i < caseCount)
            {
                const ControlFlow& cf = m_flow[i];
                if (cf.Opcode() != ControlFlowOpcode::CondJmp)
                {
                    EmitControlFlow(cf, i);
                    if (!m_result.error.empty()) return;
                    if (cf.IsEnd()) break;
                    i++;
                    continue;
                }
                const uint32_t target = cf.Target();
                if (Id taken = JumpTaken(cf))
                {
                    Id mergeBlock = m_module.Allocate();
                    Id thenBlock = m_module.Allocate();
                    Id notTaken = Emit(Op::LogicalNot, m_bool, { taken });

                    // Both blocks are dominated by the one that branches here.
                    const uint32_t from = m_block;
                    const uint32_t depth = from >= kInCase ? m_jumpBlocks[from - kInCase].depth + 1 : 1;
                    (from >= kInCase ? m_jumpBlocks[from - kInCase].end : m_blockEnd[kInEntry]) =
                        m_module.Code().size();
                    Module::Emit(m_module.Code(), Op::SelectionMerge, { mergeBlock, kSelectionControlNone });
                    Module::Emit(m_module.Code(), Op::BranchConditional, { notTaken, thenBlock, mergeBlock });

                    Module::Emit(m_module.Code(), Op::Label, { thenBlock });
                    m_block = kInCase + uint32_t(m_jumpBlocks.size());
                    m_jumpBlocks.push_back({ from, depth, 0 });
                    for (uint32_t j = i + 1; j < target && j < caseCount; j++)
                    {
                        EmitControlFlow(m_flow[j], j);
                        if (!m_result.error.empty()) return;
                        if (m_flow[j].IsEnd()) break;
                    }
                    Module::Emit(m_module.Code(), Op::Branch, { mergeBlock });

                    Module::Emit(m_module.Code(), Op::Label, { mergeBlock });
                    m_block = kInCase + uint32_t(m_jumpBlocks.size());
                    m_jumpBlocks.push_back({ from, depth, 0 });
                }
                i = target;
            }
        }
        else if (m_forwardCrossing)
        {
            EmitCrossingJumps();
            if (!m_result.error.empty()) return;
        }
        else if (m_loopsOnly)
        {
            EmitLoopSpan(0, caseCount);
            if (!m_result.error.empty()) return;
        }
        else if (m_sequencerLoops)
        {
            EmitSequencerLoopSpan(0, caseCount);
            if (!m_result.error.empty()) return;
        }
        else
        {
            Id header = m_module.Allocate();
            Id dispatch = m_module.Allocate();
            // The switch needs a merge block of its own: a selection construct
            // may not merge at the loop's continue target. This one exists only
            // to branch on.
            Id caseMerge = m_module.Allocate();
            Id continueTarget = m_module.Allocate();
            Id merge = m_module.Allocate();
            // The default needs its own block for the same reason. It breaks
            // out of the loop, which is how a shader ends.
            Id defaultBlock = m_module.Allocate();
            std::vector<Id> blocks(caseCount);
            for (uint32_t i = 0; i < caseCount; i++) blocks[i] = m_module.Allocate();

            m_blockEnd[kInEntry] = m_module.Code().size();
            Module::Emit(m_module.Code(), Op::Branch, { header });
            Module::Emit(m_module.Code(), Op::Label, { header });
            m_blockEnd[kInLoopHeader] = m_module.Code().size();
            Module::Emit(m_module.Code(), Op::LoopMerge, { merge, continueTarget, kDispatchLoopControl });
            Module::Emit(m_module.Code(), Op::Branch, { dispatch });

            Module::Emit(m_module.Code(), Op::Label, { dispatch });
            m_blockEnd[kInDispatch] = m_module.Code().size();
            Id current = Emit(Op::Load, m_uint, { m_pc });
            Module::Emit(m_module.Code(), Op::SelectionMerge, { caseMerge, kSelectionControlNone });
            {
                std::vector<uint32_t> operands{ current, defaultBlock };
                for (uint32_t i = 0; i < caseCount; i++)
                {
                    operands.push_back(i);
                    operands.push_back(blocks[i]);
                }
                auto& code = m_module.Code();
                code.push_back(Head(Op::Switch, uint32_t(operands.size()) + 1));
                code.insert(code.end(), operands.begin(), operands.end());
            }

            for (uint32_t i = 0; i < caseCount; i++)
            {
                Module::Emit(m_module.Code(), Op::Label, { blocks[i] });
                m_block = kInCase + i;
                EmitControlFlow(m_flow[i], i);
                if (!m_result.error.empty()) return;
                Module::Emit(m_module.Code(), Op::Branch, { caseMerge });
            }

            Module::Emit(m_module.Code(), Op::Label, { defaultBlock });
            Module::Emit(m_module.Code(), Op::Branch, { merge });

            Module::Emit(m_module.Code(), Op::Label, { caseMerge });
            Module::Emit(m_module.Code(), Op::Branch, { continueTarget });
            Module::Emit(m_module.Code(), Op::Label, { continueTarget });
            Module::Emit(m_module.Code(), Op::Branch, { header });
            Module::Emit(m_module.Code(), Op::Label, { merge });
            m_block = kAfterLoop;
        }

        // MW2_DEBUG_PS: the captured register in place of the colour, alpha kept.
        if (m_debug && m_colours[0])
        {
            const DebugCapture& debug = DebugConfig();
            const Id value = Emit(Op::Load, m_float4, { m_debugValue });
            Id shown[3];
            if (debug.flags)
            {
                const Id one = m_module.ConstantF(1.0f), zero = m_module.ConstantF(0.0f);
                const Id nan = Emit(Op::Any, m_bool, { Emit(static_cast<Op>(156), m_bool4, { value }) });
                const Id inf = Emit(Op::Any, m_bool, { Emit(static_cast<Op>(157), m_bool4, { value }) });
                const Id big = Emit(Op::Any, m_bool,
                                    { Emit(Op::FOrdGreaterThan, m_bool4,
                                           { Glsl450(Glsl::FAbs, m_float4, { value }), Splat(1.0f) }) });
                shown[0] = Emit(Op::Select, m_float, { nan, one, zero });
                shown[1] = Emit(Op::Select, m_float, { inf, one, zero });
                shown[2] = Emit(Op::Select, m_float, { big, one, zero });
            }
            else
            {
                for (uint32_t i = 0; i < 3; i++)
                    shown[i] = Emit(Op::FAdd, m_float,
                                    { Emit(Op::FMul, m_float, { Component(value, debug.swizzle[i]),
                                                                m_module.ConstantF(debug.scale) }),
                                      m_module.ConstantF(debug.bias) });
            }
            const Id original = Emit(Op::Load, m_float4, { m_colours[0] });
            Module::Emit(m_module.Code(), Op::Store,
                         { m_colours[0], BuildVector(shown[0], shown[1], shown[2], Component(original, 3)) });
        }

        // The alpha test, folded into the same discard. The three comparison
        // results are exactly the bits of the console's compare function --
        // 001 less, 010 equal, 100 greater -- so the whole test is one mask and
        // one and, with `never` and `always` falling out of it for free.
        if (m_type == shader::Type::Pixel && m_colours[0] && !m_untested)
        {
            Id uint32 = m_module.Int(false);
            Id function = RecordWord(bindings::kRecordPixel);
            Id reference = RecordFloat(bindings::kRecordPixel + 1);
            Id alpha = Emit(Op::CompositeExtract, m_float,
                            { Emit(Op::Load, m_float4, { m_colours[0] }), 3 });
            Id zero = m_module.ConstantU(0);
            auto bit = [&](Op comparison, uint32_t value) {
                return Emit(Op::Select, uint32,
                            { Emit(comparison, m_bool, { alpha, reference }),
                              m_module.ConstantU(value), zero });
            };
            Id mask = Emit(Op::BitwiseOr, uint32,
                           { Emit(Op::BitwiseOr, uint32,
                                  { bit(Op::FOrdLessThan, 1), bit(Op::FOrdEqual, 2) }),
                             bit(Op::FOrdGreaterThan, 4) });
            // `always` has to be inert, not merely a function that happens to match
            // every comparison. The three comparisons are ordered, so an alpha that
            // is not a number answers false to all of them, the mask comes out zero
            // and the pixel dies whatever the function says -- and a shader that
            // does not write its alpha leaves exactly that. The prepass shaders do
            // not write alpha, which is why their fragments were being discarded
            // and their depth never written, and the sky then filled the hole in.
            Id enabled = Emit(Op::INotEqual, m_bool, { function, m_module.ConstantU(7) });
            Id rejected = Emit(Op::IEqual, m_bool,
                               { Emit(Op::BitwiseAnd, uint32, { function, mask }), zero });
            Id failed = Emit(Op::LogicalAnd, m_bool, { enabled, rejected });
            Id already = Emit(Op::Load, m_bool, { m_killed });
            Module::Emit(m_module.Code(), Op::Store,
                         { m_killed, Emit(Op::LogicalOr, m_bool, { already, failed }) });
            m_haveKill = true;
        }

        // The console scales what a pixel shader wrote by two to the power of
        // RB_COLOR_INFO's exponent bias on the way into EDRAM, and the title
        // renders the world with a bias -- so a shader's output is not the
        // colour the screen gets, and ignoring it left every lit surface a
        // fixed fraction of its brightness. After the alpha test, which the
        // hardware runs on the unbiased alpha.
        if (m_type == shader::Type::Pixel)
        {
            Id scale = RecordFloat(bindings::kRecordPixel + 2);
            for (Id colour : m_colours)
            {
                if (!colour) continue;
                Id value = Emit(Op::Load, m_float4, { colour });
                Module::Emit(m_module.Code(), Op::Store,
                             { colour, Emit(Op::VectorTimesScalar, m_float4,
                                            { value, scale }) });
            }
        }

        // Xenos runs a pixel shader's colour through a piecewise-linear gamma
        // curve on the way into an 8_8_8_8_GAMMA target, and MW2 draws the
        // world's colour pass into one -- 4.4 million draws a run against
        // 230 thousand into a plain 8_8_8_8. Storing the linear value instead
        // left the whole world both too dark and too saturated, which is what a
        // missing gamma encode looks like from the outside. Follows Xenia's
        // SpirvShaderTranslator::LinearToPWLGamma (BSD-3), the numbers
        // pwl_gamma.h's (pwl::Stored). Alpha is not converted, and neither is
        // anything drawn into a target that is not the gamma form.
        if (m_type == shader::Type::Pixel)
        {
            Id uint32 = m_module.Int(false);
            Id flag = RecordWord(bindings::kRecordPixel + 3);
            Id wanted = Emit(Op::INotEqual, m_bool, { flag, m_module.ConstantU(0) });
            Id float3 = m_module.Float3();
            Id bool3 = m_module.Vector(m_module.Bool(), 3);
            Id wanted3 = Emit(Op::CompositeConstruct, bool3, { wanted, wanted, wanted });
            auto splat = [&](float v) {
                Id c = m_module.ConstantF(v);
                return Emit(Op::CompositeConstruct, float3, { c, c, c });
            };
            for (Id colour : m_colours)
            {
                if (!colour) continue;
                Id value = Emit(Op::Load, m_float4, { colour });
                Id rgb = Emit(Op::VectorShuffle, float3, { value, value, 0, 1, 2 });
                // Saturate first; NClamp puts a NaN at zero rather than leaving
                // it to the driver, which is how the alpha test got caught out.
                Id linear = Glsl450(Glsl::NClamp, float3, { rgb, splat(0.0f), splat(1.0f) });
                auto atLeast = [&](float edge) {
                    return Emit(Op::FOrdGreaterThanEqual, bool3, { linear, splat(edge) });
                };
                const pwl::Piece* const pieces = pwl::kPieces;
                const auto scaleAt = [&](const pwl::Piece& piece) { return splat(pwl::kLinearSteps / piece.slope); };
                const auto offsetAt = [&](const pwl::Piece& piece) {
                    return splat(pwl::Offset(piece) / pwl::kStoredSteps);
                };
                Id high  = atLeast(pieces[3].linear / pwl::kLinearSteps);
                Id mid   = atLeast(pieces[2].linear / pwl::kLinearSteps);
                Id low   = atLeast(pieces[1].linear / pwl::kLinearSteps);
                Id scaleHigh  = Emit(Op::Select, float3, { high, scaleAt(pieces[3]), scaleAt(pieces[2]) });
                Id offsetHigh = Emit(Op::Select, float3, { high, offsetAt(pieces[3]), offsetAt(pieces[2]) });
                Id scaleLow   = Emit(Op::Select, float3, { low, scaleAt(pieces[1]), scaleAt(pieces[0]) });
                Id offsetLow  = Emit(Op::Select, float3, { low, offsetAt(pieces[1]), offsetAt(pieces[0]) });
                Id scaleOf    = Emit(Op::Select, float3, { mid, scaleHigh, scaleLow });
                Id offsetOf   = Emit(Op::Select, float3, { mid, offsetHigh, offsetLow });
                Id stepped = Glsl450(Glsl::Trunc, float3,
                                     { Emit(Op::FMul, float3, { linear, scaleOf }) });
                Id encoded = Emit(Op::FAdd, float3,
                                  { Emit(Op::VectorTimesScalar, float3,
                                         { stepped, m_module.ConstantF(1.0f / 255.0f) }),
                                    offsetOf });
                Id chosen = Emit(Op::Select, float3, { wanted3, encoded, rgb });
                Id alpha = Emit(Op::CompositeExtract, m_float, { value, 3 });
                Module::Emit(m_module.Code(), Op::Store,
                             { colour, Emit(Op::CompositeConstruct, m_float4,
                                            { Emit(Op::CompositeExtract, m_float, { chosen, 0 }),
                                              Emit(Op::CompositeExtract, m_float, { chosen, 1 }),
                                              Emit(Op::CompositeExtract, m_float, { chosen, 2 }),
                                              alpha }) });
            }
        }

        // Window coordinates to clip space, from the transform in the draw's
        // record: xy = xy * scale + offset * w. The identity when the viewport
        // transform is on, which is every draw but the EDRAM clears.
        if (m_type == shader::Type::Vertex && m_position)
        {
            // Its four floats are one vec4 of the arena (bindings.h).
            static_assert(bindings::kRecordNdc % 4 == 0);
            m_result.loads[shader::kLoadRecord]++;
            Id ndc = ArenaFloat4(Emit(Op::ShiftRightLogical, m_uint,
                                      { Emit(Op::IAdd, m_uint, { m_record, m_module.ConstantU(bindings::kRecordNdc) }),
                                        m_module.ConstantU(2) }));
            Id value = Emit(Op::Load, m_float4, { m_position });
            // A title computes a NaN position on purpose to throw a vertex
            // away: 798D0AC0CE591FE9 (Modern Warfare 2, Advanced Warfare)
            // sets r0.x to the largest float and exports the square root of
            // its negative. Mesa folds that to a constant (nan, nan, nan, nan),
            // and a Mali's compiler at r32p1 aborts the whole process on it
            // (aw-recomp #2: "LLVM ERROR: Cannot select ... In function
            // __start__position_shader"). There a NaN anywhere in the position
            // becomes a vertex far outside the clip volume in x and y, which the
            // transform below (a scale and an offset of a few units) does not
            // bring back: the same vertex thrown away, as a value the compiler
            // folds to finite constants. The test is on the bits, exponent all
            // ones and a mantissa, so that no fast-math rule can take OpIsNan
            // to false. Only where asked (vk::pipeline::FinitePosition, a Mali):
            // everywhere else the module is as it was, word for word.
            if (m_finitePosition)
            {
                const Id uint4 = m_module.Vector(m_uint, 4);
                const auto splat = [&](uint32_t bits) {
                    const Id c = m_module.ConstantU(bits);
                    return Emit(Op::CompositeConstruct, uint4, { c, c, c, c });
                };
                const Id magnitude = Emit(Op::BitwiseAnd, uint4,
                                          { Emit(Op::Bitcast, uint4, { value }), splat(0x7FFFFFFFu) });
                const Id nan = Emit(Op::Any, m_bool,
                                    { Emit(Op::UGreaterThan, m_bool4, { magnitude, splat(0x7F800000u) }) });
                const Id away = m_module.ConstantF(1.0e30f);
                const Id clipped = Emit(Op::CompositeConstruct, m_float4,
                                        { away, away, m_module.ConstantF(0.0f), m_module.ConstantF(1.0f) });
                value = Emit(Op::Select, m_float4,
                             { Emit(Op::CompositeConstruct, m_bool4, { nan, nan, nan, nan }), clipped, value });
            }
            Id w = Emit(Op::CompositeExtract, m_float, { value, 3 });
            auto term = [&](uint32_t component) {
                return Glsl450(Glsl::Fma, m_float,
                               { Emit(Op::CompositeExtract, m_float, { value, component }),
                                 Emit(Op::CompositeExtract, m_float, { ndc, component }),
                                 Emit(Op::FMul, m_float,
                                      { Emit(Op::CompositeExtract, m_float,
                                             { ndc, component + 2 }), w }) });
            };
            // The console clips nothing where the title turned clipping off, and clamps the
            // depth to the viewport's range; here a depth outside 0..w is outside the clip
            // volume and takes the primitive with it. D3D's Clear draws the strips round
            // the tiles it clears whole at a depth a rounding below nought (-3.7e-9): not
            // one of them was drawn. Only the programs built for such draws (unclipped).
            Id depth = Emit(Op::CompositeExtract, m_float, { value, 2 });
            if (m_unclipped)
            {
                const Id zero = m_module.ConstantF(0.0f);
                depth = Glsl450(Glsl::FClamp, m_float, { depth, zero, Glsl450(Glsl::FMax, m_float, { w, zero }) });
            }
            Module::Emit(m_module.Code(), Op::Store,
                         { m_position, Emit(Op::CompositeConstruct, m_float4, { term(0), term(1), depth, w }) });
        }

        // The depth the program exported, in the rasteriser's place.
        if (m_fragDepth)
            Module::Emit(m_module.Code(), Op::Store,
                         { m_fragDepth, Emit(Op::Load, m_float, { m_depth }) });

        // The discard any kill asked for, now that OpKill can terminate a block
        // without breaking the switch. A straight-line program defers it too,
        // so a memory export after a kill behaves the same in both forms.
        if (m_haveKill && m_type == shader::Type::Pixel)
        {
            Id discard = m_module.Allocate();
            Id carryOn = m_module.Allocate();
            Id killed = Emit(Op::Load, m_bool, { m_killed });
            Module::Emit(m_module.Code(), Op::SelectionMerge, { carryOn, kSelectionControlNone });
            Module::Emit(m_module.Code(), Op::BranchConditional, { killed, discard, carryOn });
            Module::Emit(m_module.Code(), Op::Label, { discard });
            Module::Emit(m_module.Code(), Op::Kill, {});
            Module::Emit(m_module.Code(), Op::Label, { carryOn });
        }

        // A pixel that has run the program leaves the waterfall; one whose
        // record this pass was not for goes round. The discard above is
        // inside the pass, where OpKill ends the invocation and with it its
        // part in the loop.
        if (m_waterfall)
        {
            Module::Emit(m_module.Code(), Op::Branch, { waterfallMerge });
            Module::Emit(m_module.Code(), Op::Label, { waterfallSkip });
            Module::Emit(m_module.Code(), Op::Branch, { waterfallContinue });
            Module::Emit(m_module.Code(), Op::Label, { waterfallContinue });
            Module::Emit(m_module.Code(), Op::Branch, { waterfallHeader });
            Module::Emit(m_module.Code(), Op::Label, { waterfallMerge });
        }
        Module::Emit(m_module.Code(), Op::Return, {});
        Module::Emit(m_module.Code(), Op::FunctionEnd, {});
        PlaceRecordLoads();
    }

    shader::Translation Translator::Run()
    {
        if (m_count < 3) { m_result.error = "program is too short"; return m_result; }
        if (!DecodeControlFlow()) return m_result;
        Analyze();
        FindPrecise();
        m_result.readBack = m_readBack & m_result.textureMask;
        DeclareInterface();
        EmitBody();
        if (!m_result.error.empty()) return m_result;
        m_result.spirv = m_module.Finish();
        m_result.ok = true;
        return m_result;
    }
}

shader::Translation shader::Translate(Type type, const uint32_t* words, size_t count,
                                      bool scaled, PixelRecord record, PixelConstants constants,
                                      VertexOrder order, VertexArena arena, PixelArena pixels, uint32_t readBack,
                                      bool finitePosition, bool untested, bool relaxed, uint32_t images,
                                      bool unclipped, uint32_t paramGen)
{
    Translator translator(type, words, count, scaled, record, constants, order, arena, pixels, readBack,
                          finitePosition, untested, relaxed, images, unclipped, paramGen);
    return translator.Run();
}

std::string shader::Describe(const Translation& result)
{
    char text[320];
    if (!result.ok)
    {
        std::snprintf(text, sizeof text, "not translated: %s", result.error.c_str());
        return text;
    }
    char dropped[48] = "";
    if (result.droppedExports || result.droppedMemoryExports)
        std::snprintf(dropped, sizeof dropped, ", %u export%s dropped%s",
                      result.droppedExports + result.droppedMemoryExports,
                      result.droppedExports + result.droppedMemoryExports == 1 ? "" : "s",
                      result.droppedMemoryExports ? " (to memory)" : "");
    std::snprintf(text, sizeof text,
                  "%u instructions -> %zu SPIR-V words; interpolators %04X, colours %X,"
                  " textures %08X, vertex fetches %08X%s%s%s",
                  result.instructionCount, result.spirv.size(), result.interpolatorMask,
                  result.colourMask, result.textureMask, result.vertexFetchMask,
                  result.writesDepth ? ", writes depth" : "",
                  result.writesMemory ? ", memory export" : "", dropped);
    return text;
}
