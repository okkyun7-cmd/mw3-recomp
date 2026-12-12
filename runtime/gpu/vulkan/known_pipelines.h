#pragma once
// The pipelines a level is known to be drawn with, compiled before it is.
//
// A pipeline is a pair of programs and the state they are drawn with, and the
// state is nowhere in what a title loads: a run's own draws are the only
// place it is (renderer_pipelines.cpp). So the first time a level is played
// each of its pipelines is compiled when a draw first asks for it -- a tenth
// to a third of a second each on a Mali, three to four hundred of them in a
// level of Black Ops, one at a time and most of them as play begins: its
// surfaces come in one by one, the renderer's thread stands still for the
// ones it may not skip, and a processor core compiles through the first half
// minute of play.
//
// The app carries the list of a level's pipelines as runs of it built them
// (known_<title>.inc, written by tools/known_pipelines.py from those runs'
// logs: the names of the programs and the state they were drawn with,
// nothing of the title's own). The title's loader hands over each program as
// it makes it (shader_preload.cpp), minutes or seconds before the first draw
// with it; a pipeline of the list is built by the warm-up's threads once both
// of its programs are there, as a later visit's recorded ones are, behind the
// loading screen. They are taken in the list's order, which is the order the
// first run drew with them, and not in the order the loader hands their
// programs over: where the loading screen is too short for the whole list
// (a K56 builds eight to ten a second), what is left at the first frame is
// what play comes to last.
//
// What a list is keyed by, and what a wrong list costs. A list is a build's
// title's (known_pipelines.cpp), and an entry is the key a draw looks its
// pipeline up by: two program names, the two attachment formats, the
// topology, the blend control, the colour mask and the sample count. A name
// is the hash of a program's microcode (and of which form of it is built:
// with its depth clamped, with the console's gamma curve undone in some
// slots, with the generated parameter in a temporary), so it names that
// program in whatever executable holds it and no other program. An entry
// therefore does one of two things. Its key is one a draw asks for: the
// pipeline built for it is the one the draw would have had built, by the
// same routine from the same key, only sooner. Or no draw asks for it --
// another level, a title update with other programs, a device that draws
// into other formats or asks for other forms of a program -- and then it is
// never looked up: its programs are never both handed over and nothing is
// built, or it is built and costs its compile and its memory. Never a
// pipeline other than the one a draw asks for, and never one less: what a
// level needs beyond its list is compiled at the draw, as before.
//
// The keys are the device's only by their formats: the same level's first
// visit drew with the same keys on a Mali-G57 under Arm's r41, an Adreno 650
// and an Adreno 740 under Turnip (Call of Duty 4's The Bog: 208 and 216 of
// the K56's 224; Modern Warfare 3's Black Tuesday 450 of 456; Black Ops III's
// Shadows of Evil 357 of the K56's 434 and of the Thor's 388, the rest where
// the scripted player went). What a device adds is what its settings draw:
// the sun's shadows, which the adaptive rule turns on mid-level on an
// Adreno and never on the K56, come with programs of their own (61 new
// pipelines in The Bog on the Flip 2, 91 in Black Tuesday on the Thor). An
// entry the lists' runs drew only with the sun's shadows on is marked so
// (kShadowsOnly) and asked for only where they may come on (ShadowEntries).
//
// So a list can only be late or wasteful, and which it is depends on the
// device: it is used where its formats are the device's, the device makes
// whole pipelines by dynamic rendering, and either the device is of a class
// the lists were measured on or MW2_KNOWN_PIPELINES=1 says so (OnByDefault;
// renderer.cpp, StartKnown in renderer_pipelines.cpp; docs/switches.md).
// Not with the programs built without the alpha test (MW2_UNTESTED_PROGRAMS),
// which draws ask for under names no list here has.
//
// A list is made again, or added to, from the logs of runs of the renderer it
// is for, with the app's defaults, first visits on a fresh install (a later
// start's log names the recorded pipelines of every level it ever drew; the
// list's own name first among the sources keeps what it has):
//   python tools/known_pipelines.py known_<title>.inc known_<title>.inc <a run>/game.log ...
// and the run's last lines say how much of its list a run used
// (`renderer: MW2_KNOWN_PIPELINES: ...`).
//
// This header is the list, how a program just loaded is told to be one it
// names, and what is done with the programs it does not. No device in it
// (tests/known_pipelines_test.cpp).
#include "bindings.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace vk::known
{
    // A pipeline's key as a run's log has it (`building pipeline`), which is
    // renderer_state.h's Recorded without the registers a pipeline of
    // dynamic rendering does not hold, and what the lists' runs say of it
    // (`flags`: kShadowsOnly; an entry written without it has none).
    struct Pipeline
    {
        uint64_t vertexShader, pixelShader;
        uint32_t colourFormat, depthFormat, topology, blendControl, colourMask, samples;
        uint32_t flags = 0;
    };

    // Drawn by the lists' runs only while the sun cast shadows (the title's
    // sm_enable 1): its programs are those of the shadowed surfaces.
    constexpr uint32_t kShadowsOnly = 1;

    // The titles the app carries a list for.
    enum class Title
    {
        None,
        BlackOps,
        BlackOpsMultiplayer,
        CallOfDuty4,
        CallOfDuty4Multiplayer,
        ModernWarfare3,
        ModernWarfare3Multiplayer,
        AdvancedWarfare,
        BlackOps3Zombies,
    };

    // This build's title's list: empty where it has none (known_pipelines.cpp).
    std::span<const Pipeline> List();

    // The title this build's list is of (None: it has none; known_pipelines.cpp).
    Title ThisTitle();

    // The temporaries a pixel program's generated parameter may be asked for
    // in, as the draws ask (ShaderFor, ParamGenOf in renderer_draw.cpp).
    constexpr uint32_t kParamGenTemporaries = 16;

    // What a name says of the program whose microcode hashes to `program`, as
    // the draws name the programs they are made with (ShaderFor): the
    // program as loaded; a pixel program built to undo the console's gamma
    // curve in some slots, and either of those with the generated parameter
    // in a temporary; a vertex program with its depth clamped. `named`
    // false: not a name of it, or a name of a form no list here has (a pixel
    // program built without the alpha test). `paramGen`: the temporary, or
    // shader::kNoParamGen (all ones) for a program without the parameter.
    struct Variant
    {
        bool named = false;
        uint32_t readBack = 0;
        bool unclipped = false;
        uint32_t paramGen = UINT32_MAX;
    };
    constexpr Variant VariantOf(bool pixel, uint64_t name, uint64_t program)
    {
        Variant variant;
        if (!pixel)
        {
            variant.unclipped = name == bindings::UnclippedProgram(program);
            variant.named = variant.unclipped || name == program;
            return variant;
        }
        variant.named = bindings::ReadBackSlots(name, program, variant.readBack);
        // ParamGenProgram undoes itself: the name without the parameter.
        for (uint32_t reg = 0; reg < kParamGenTemporaries && !variant.named; reg++)
            if (bindings::ReadBackSlots(bindings::ParamGenProgram(name, reg), program, variant.readBack))
            {
                variant.named = true;
                variant.paramGen = reg;
            }
        if (!variant.named) variant.readBack = 0;
        return variant;
    }

    // The names a list has for a program, found by the hash of its microcode.
    class Names
    {
    public:
        Names() = default;
        explicit Names(std::span<const Pipeline> list)
        {
            for (const Pipeline& pipeline : list)
            {
                m_vertex.push_back(pipeline.vertexShader);
                m_pixel.push_back(pipeline.pixelShader);
            }
            for (std::vector<uint64_t>* names : { &m_vertex, &m_pixel })
            {
                std::sort(names->begin(), names->end());
                names->erase(std::unique(names->begin(), names->end()), names->end());
            }
        }

        // `each(name)` for every name in the list that VariantOf takes for
        // one of the program hashing to `hash`; how many it offered, none
        // where the list does not name the program. A pixel program's name
        // with slots to read back in is its hash and a count of 32 bits, so
        // a name within that of the hash is offered too, which another
        // program's is once in billions: whoever builds it looks at what the
        // slots come to in the program (Translation::readBack). The same
        // names with the generated parameter in a temporary differ from
        // those in their top half alone (bindings::ParamGenProgram): the
        // hash's top half, or the next where the slots carried into it.
        template <class Each> size_t Of(bool pixel, uint64_t hash, Each&& each) const
        {
            size_t offered = 0;
            if (!pixel)
            {
                for (const uint64_t name : { hash, bindings::UnclippedProgram(hash) })
                    if (std::binary_search(m_vertex.begin(), m_vertex.end(), name))
                    {
                        each(name);
                        offered++;
                    }
                return offered;
            }
            for (auto at = std::lower_bound(m_pixel.begin(), m_pixel.end(), hash);
                 at != m_pixel.end() && *at - hash <= UINT32_MAX; ++at)
            {
                each(*at);
                offered++;
            }
            // [first, last] of the sorted names, each one VariantOf takes for
            // the program with the parameter in `reg`.
            const auto scan = [&](uint64_t first, uint64_t last, uint32_t reg) {
                for (auto at = std::lower_bound(m_pixel.begin(), m_pixel.end(), first);
                     at != m_pixel.end() && *at <= last; ++at)
                {
                    uint32_t slots = 0;
                    if (!bindings::ReadBackSlots(bindings::ParamGenProgram(*at, reg), hash, slots)) continue;
                    each(*at);
                    offered++;
                }
            };
            const uint32_t top = uint32_t(hash >> 32), bottom = uint32_t(hash);
            for (uint32_t reg = 0; reg < kParamGenTemporaries; reg++)
            {
                const uint32_t flip = uint32_t(bindings::ParamGenProgram(0, reg) >> 32);
                const uint64_t same = uint64_t(top ^ flip) << 32;
                scan(same | bottom, same | UINT32_MAX, reg);
                if (bottom)
                {
                    const uint64_t carried = uint64_t((top + 1) ^ flip) << 32;
                    scan(carried, carried | (bottom - 1), reg);
                }
            }
            return offered;
        }

    private:
        // Sorted, each name once.
        std::vector<uint64_t> m_vertex, m_pixel;
    };

    // Whether a program the title's loader has just handed over is the
    // renderer's shader workers' too (PrepareShader), in a title whose every
    // program went to them before it had a list (T_SHADERS_ELSE_PREPARED,
    // shader_preload.cpp). `listDecides`: a list is in use, and the renderer
    // has said so; where none is, or the renderer is not up to say, every
    // program goes, as it did. Where a list decides, the programs it names
    // are built by the warm-up with the pipelines of the list they are in,
    // and a worker compiling them as well would do the work twice. **A
    // program it does not name is the workers' as it was**: a list is one
    // level's, and another level of the title loads programs it has no
    // name for, which nothing else would compile before the draw that waits
    // for each of them.
    constexpr bool ToWorkers(bool listDecides, bool named) { return !listDecides || !named; }

    // Whether a title's list is used where MW2_KNOWN_PIPELINES is unset: what a list pays and costs is a title's, so the title decides as well as the device.
    // Every list the app carries is on by default; Black Ops' multiplayer, whose list a single first-gate run suspected of costing frame rate, was measured
    // again against itself with the list off (CHANGELOG.md has the figures) and keeps it. A title whose list did not pay would be false here, and
    // `MW2_KNOWN_PIPELINES=1` would still try it.
    constexpr bool TitleDefault(Title title) { return title != Title::None; }

    // The rule renderer.cpp applies where the switch is unset: a list is in use on a Mali of one or two shader cores (the class the lists were first made
    // and measured on, where a first visit compiled a tenth to a third of a second a pipeline) and on an Adreno under Turnip, which builds whole
    // pipelines since it stopped being given libraries (the Retroid Pocket Flip 2's Adreno 650 and the AYN Thor's 740: the first run after an install
    // compiled at the draws, which halved Shadows of Evil's 1% low on the Thor, and the sun's shadows coming on mid-level in The Bog stood the Flip's
    // renderer still for theirs), in a title whose list pays there.
    constexpr bool OnByDefault(bool arm, bool smallMali, bool turnip, Title title)
    {
        return ((arm && smallMali) || turnip) && TitleDefault(title);
    }

    // Whether the entries drawn only with the sun's shadows on (kShadowsOnly) are asked for: where the shadows may come on in this run. `asked` is
    // MW2_SHADOWS as set (-1 unset: the runtime's own rule, adaptive.h). Not where the player turned them off, and not unset on a Mali of one or two
    // shader cores, where the adaptive rule never found the room for them (none of the K56's runs in Black Tuesday, Induction, The Bog or Shadows of
    // Evil turned them on) and each entry would be a tenth to a third of a second of a core compiling for nothing.
    constexpr bool ShadowEntries(int asked, bool smallMali) { return asked > 0 || (asked < 0 && !smallMali); }
}
