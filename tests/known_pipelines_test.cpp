// The pipelines a level is known to be drawn with (runtime/gpu/vulkan/known_pipelines.h): how a program the title
// has just loaded is told to be one a list names, under each of the names a draw may ask for it by, which of the
// programs a loader hands over go to the renderer's shader workers (the ones the list does not name do: another
// level of the title has thousands), and what the lists the app carries hold.
#include "known_pipelines.h"

#include <cstdio>
#include <iterator>
#include <set>
#include <string>
#include <tuple>
#include <vector>

namespace
{
    int g_failures = 0;

    void Check(bool ok, const std::string& what)
    {
        if (ok) return;
        g_failures++;
        std::printf("FAILED: %s\n", what.c_str());
    }

    using vk::known::Names;
    using vk::known::Pipeline;
    using vk::known::Variant;
    using vk::known::VariantOf;

    std::set<uint64_t> Of(const Names& names, bool pixel, uint64_t hash)
    {
        std::set<uint64_t> found;
        names.Of(pixel, hash, [&](uint64_t name) { found.insert(name); });
        return found;
    }

    // The lists as the app is built with them, a title each.
    constexpr Pipeline kBlackOps[] = {
#include "known_bo1.inc"
        {},
    };
    constexpr Pipeline kBlackOpsMultiplayer[] = {
#include "known_bo1mp.inc"
        {},
    };
    constexpr Pipeline kCallOfDuty4Multiplayer[] = {
#include "known_cod4mp.inc"
        {},
    };
    constexpr Pipeline kCallOfDuty4[] = {
#include "known_cod4.inc"
        {},
    };
    constexpr Pipeline kModernWarfare3Multiplayer[] = {
#include "known_mw3mp.inc"
        {},
    };
    constexpr Pipeline kModernWarfare3[] = {
#include "known_mw3.inc"
        {},
    };
    constexpr Pipeline kAdvancedWarfare[] = {
#include "known_aw.inc"
        {},
    };
    constexpr Pipeline kBlackOps3Zombies[] = {
#include "known_bo3zm.inc"
        {},
    };

    // Every list the app carries, a title each, without the array's end.
    struct Carried
    {
        const char* title;
        std::span<const Pipeline> list;
    };
    template <size_t N> constexpr std::span<const Pipeline> Listed(const Pipeline (&list)[N]) { return { list, N - 1 }; }
    const Carried kCarried[] = {
        { "Black Ops", Listed(kBlackOps) },
        { "Black Ops' multiplayer", Listed(kBlackOpsMultiplayer) },
        { "Call of Duty 4", Listed(kCallOfDuty4) },
        { "Call of Duty 4's multiplayer", Listed(kCallOfDuty4Multiplayer) },
        { "Modern Warfare 3", Listed(kModernWarfare3) },
        { "Modern Warfare 3's multiplayer", Listed(kModernWarfare3Multiplayer) },
        { "Advanced Warfare", Listed(kAdvancedWarfare) },
        { "Black Ops III's zombies", Listed(kBlackOps3Zombies) },
    };

    // A list as the app may carry it: no pipeline twice, none without a program, one colour target's mask, a
    // sample count, one depth format (the devices a list's runs were on share it, and StartKnown takes or leaves a
    // list by that format), no mark but kShadowsOnly, and not empty, which a list written from logs that built
    // nothing would be.
    void CheckList(const char* title, std::span<const Pipeline> list)
    {
        std::set<std::tuple<uint64_t, uint64_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t>> seen;
        uint32_t depth = 0;
        Check(!list.empty(), std::string(title) + ": the list is empty");
        for (const Pipeline& p : list)
        {
            Check(seen.emplace(p.vertexShader, p.pixelShader, p.colourFormat, p.depthFormat, p.topology, p.blendControl,
                               p.colourMask, p.samples).second,
                  std::string(title) + ": a pipeline is in the list twice");
            Check(p.vertexShader && p.pixelShader, std::string(title) + ": a pipeline without a program");
            Check(p.colourMask <= 0xF, std::string(title) + ": a colour mask of more than one target");
            Check(p.samples >= 1 && p.samples <= 8, std::string(title) + ": a sample count that is none");
            Check(p.flags == 0 || p.flags == vk::known::kShadowsOnly, std::string(title) + ": a mark the runtime has no use for");
            if (p.depthFormat)
            {
                Check(!depth || depth == p.depthFormat, std::string(title) + ": two depth formats in one list");
                depth = p.depthFormat;
            }
        }
    }

    uint32_t ShadowsOnly(std::span<const Pipeline> list)
    {
        uint32_t marked = 0;
        for (const Pipeline& p : list) marked += (p.flags & vk::known::kShadowsOnly) != 0;
        return marked;
    }
}

int main()
{
    constexpr uint64_t kVertex = 0x1111'2222'3333'4444ull, kClamped = 0x5555'6666'7777'8888ull;
    constexpr uint64_t kPixel = 0x9999'AAAA'BBBB'CCCCull, kUntested = 0x0123'4567'89AB'CDEFull;
    constexpr uint64_t kOther = 0xFEDC'BA98'7654'3210ull;
    // A second program whose hash is within 32 bits of kPixel's: its name reads as kPixel's with slots.
    constexpr uint64_t kNear = kPixel + 0x1234'5678ull;

    const uint64_t readBack = vk::bindings::ReadBackProgram(kPixel, 0x5);
    // The name a draw asks for with the alpha test off by the program built without it (MW2_UNTESTED_PROGRAMS):
    // no list has such names, and one that did would have nothing built ahead under them.
    const uint64_t untested = vk::bindings::UntestedProgram(kUntested);
    const uint64_t clamped = vk::bindings::UnclippedProgram(kClamped);
    const Pipeline list[] = {
        { kVertex, kPixel, 37, 129, 3, 0x00010001, 0xF, 1 },
        { kVertex, readBack, 37, 129, 3, 0x00010001, 0xF, 1 },
        { clamped, untested, 37, 129, 3, 0x00010001, 0xF, 1 },
        { kVertex, kNear, 37, 129, 3, 0x00010001, 0x0, 1 },
    };
    const Names names{ std::span<const Pipeline>(list) };

    // A vertex program: its own name, or the one with its depth clamped, whichever the list has.
    Check(Of(names, false, kVertex) == std::set<uint64_t>{ kVertex }, "a vertex program is found by its hash");
    Check(Of(names, false, kClamped) == std::set<uint64_t>{ clamped }, "a vertex program is found by its clamped name");
    Check(Of(names, false, kOther).empty(), "a vertex program the list does not name is not found");
    Check(Of(names, false, kPixel).empty(), "a pixel program's name is not a vertex program's");

    // A pixel program: every form the list has it in.
    Check(Of(names, true, kPixel) == std::set<uint64_t>{ kPixel, readBack, kNear },
          "a pixel program is found by its hash and by its names with slots to read back in");
    Check(Of(names, true, kUntested).empty(), "a pixel program is not found by a name without the alpha test");
    Check(Of(names, true, kOther).empty(), "a pixel program the list does not name is not found");
    Check(Of(names, true, kVertex).empty(), "a vertex program's name is not a pixel program's");
    Check(Of(names, true, kPixel - 1) == std::set<uint64_t>{ kPixel, readBack, kNear } &&
          Of(names, true, kPixel + 1) == std::set<uint64_t>{ readBack, kNear },
          "the names offered are those from the hash up, a count of 32 bits");
    Check(Of(names, true, kNear) == std::set<uint64_t>{ kNear }, "the nearer program is found by its own hash too");
    Check(Of(Names{}, true, kPixel).empty() && Of(Names{}, false, kVertex).empty(), "an empty list names nothing");

    // What each name says of the program, as a draw's name does (ShaderFor).
    const auto same = [](const Variant& v, bool named, uint32_t slots, bool unclipped) {
        return v.named == named && v.readBack == slots && v.unclipped == unclipped;
    };
    Check(same(VariantOf(true, kPixel, kPixel), true, 0, false), "a pixel program as loaded");
    Check(same(VariantOf(true, readBack, kPixel), true, 0x5, false), "a pixel program read back in slots 0 and 2");
    Check(same(VariantOf(false, kVertex, kVertex), true, 0, false), "a vertex program as loaded");
    Check(same(VariantOf(false, clamped, kClamped), true, 0, true), "a vertex program with its depth clamped");
    Check(!VariantOf(true, kPixel, kOther).named && !VariantOf(false, kVertex, kOther).named &&
          !VariantOf(false, clamped, kVertex).named && !VariantOf(true, untested, kPixel).named,
          "a name of another program's is not this one's");
    Check(same(VariantOf(true, untested, kUntested), false, 0, false) &&
          same(VariantOf(true, vk::bindings::UntestedProgram(vk::bindings::ReadBackProgram(kUntested, 0x3)), kUntested),
               false, 0, false),
          "a name of the program built without the alpha test is none a list's pipeline is built ahead under");
    // The one case the hash does not settle: the builder tells it by the slots the program samples.
    Check(same(VariantOf(true, kNear, kPixel), true, 0x1234'5678u, false),
          "a program within 32 bits reads as this one with slots: what is built for it has to say they are its own");

    // How many names Of offers is how many times it calls back, and none where the list does not name the
    // program: that is what vk::renderer::LoadedShader answers by (renderer_pipelines.cpp), and so what
    // shader_preload.cpp keeps for the list and what it hands to the workers.
    {
        size_t calls = 0;
        const auto count = [&](uint64_t) { calls++; };
        Check(names.Of(true, kPixel, count) == 3 && calls == 3, "a pixel program with three names is offered three times");
        calls = 0;
        Check(names.Of(false, kVertex, count) == 1 && calls == 1, "a vertex program with a name is offered once");
        calls = 0;
        Check(names.Of(false, kClamped, count) == 1 && calls == 1, "a vertex program named in its clamped form is offered once");
        calls = 0;
        Check(names.Of(false, kOther, count) == 0 && names.Of(true, kOther, count) == 0 &&
                  names.Of(true, kUntested, count) == 0 && calls == 0,
              "a program the list has no name for is offered none");
        Check(Names{}.Of(true, kPixel, count) == 0 && Names{}.Of(false, kVertex, count) == 0 && calls == 0,
              "an empty list names no program");
    }

    // A pixel program drawn with the generated parameter in a temporary (bindings::ParamGenProgram): Black Ops III
    // draws many of its programs so (294 of the 836 records of a Thor's Shadows of Evil cache were of programs it went
    // on to draw with the parameter), and a list that could not name them would have those built at the draw.
    // The name differs from the program's (or its name with slots) in the top half alone, so a program whose hash
    // is near the end of its low half, with slots that carry into the top, is found as well.
    {
        constexpr uint64_t kCarrying = 0x2468'ACE0'FFFF'FFF0ull;
        const uint64_t plain3 = vk::bindings::ParamGenProgram(kPixel, 3);
        const uint64_t slots7 = vk::bindings::ParamGenProgram(vk::bindings::ReadBackProgram(kPixel, 0x5), 7);
        const uint64_t carried = vk::bindings::ParamGenProgram(vk::bindings::ReadBackProgram(kCarrying, 0x30), 15);
        const uint64_t untestedGen = vk::bindings::UntestedProgram(vk::bindings::ParamGenProgram(kUntested, 2));
        const Pipeline generated[] = {
            { kVertex, plain3, 37, 129, 3, 0x00010001, 0xF, 1 },
            { kVertex, slots7, 37, 129, 3, 0x00010001, 0xF, 1 },
            { kVertex, kPixel, 37, 129, 3, 0x00010001, 0xF, 1 },
            { kVertex, carried, 37, 129, 3, 0x00010001, 0xF, 1 },
            { kVertex, untestedGen, 37, 129, 3, 0x00010001, 0xF, 1 },
        };
        const Names withParameter{ std::span<const Pipeline>(generated) };
        Check(Of(withParameter, true, kPixel) == std::set<uint64_t>{ kPixel, plain3, slots7 },
              "a pixel program is found by its names with the generated parameter, with and without slots");
        Check(Of(withParameter, true, kCarrying) == std::set<uint64_t>{ carried },
              "a program whose slots carry into the top half is found with the parameter too");
        Check(Of(withParameter, true, kUntested).empty() && Of(withParameter, true, kOther).empty(),
              "the parameter's names without the alpha test, and other programs', are not this one's");
        Check(Of(withParameter, false, kPixel).empty(), "a pixel program's names are not a vertex program's");
        size_t calls = 0;
        Check(withParameter.Of(true, kPixel, [&](uint64_t) { calls++; }) == 3 && calls == 3,
              "three names with and without the parameter are offered three times");

        const auto variant = [](const Variant& v, uint32_t slots, uint32_t reg) {
            return v.named && v.readBack == slots && !v.unclipped && v.paramGen == reg;
        };
        Check(variant(VariantOf(true, plain3, kPixel), 0, 3), "the parameter in temporary 3, no slots");
        Check(variant(VariantOf(true, slots7, kPixel), 0x5, 7), "the parameter in temporary 7, slots 0 and 2");
        Check(variant(VariantOf(true, carried, kCarrying), 0x30, 15), "the parameter in temporary 15, slots carried");
        Check(variant(VariantOf(true, kPixel, kPixel), 0, UINT32_MAX) &&
                  variant(VariantOf(true, readBack, kPixel), 0x5, UINT32_MAX),
              "a name without the parameter says none (shader::kNoParamGen)");
        Check(!VariantOf(true, plain3, kOther).named && !VariantOf(true, untestedGen, kUntested).named &&
                  !VariantOf(false, plain3, kPixel).named,
              "a name with the parameter of another program, or without the alpha test, or of a vertex program, is not one");
    }

    // Where the programs go. Modern Warfare 3's multiplayer had every program built by the workers before it had
    // a list; with one in use it keeps those the list names for the list's pipelines, and a map the list was not
    // made from (the list is Dome's) loads programs it has no name for, which only the workers would build before
    // the draw that waits for each of them. shader_preload.cpp's hand-over, with the renderer's answers made of
    // the list: `wanted` is vk::renderer::LoadsWanted (a list is in use or waited for), `decided` is LoadsDecided.
    struct Handed
    {
        bool kept, workers;
    };
    const auto handOver = [](const Names& listed, bool wanted, bool decided, bool pixel, uint64_t hash) {
        const bool listDecides = wanted && decided;
        const bool named = wanted && listed.Of(pixel, hash, [](uint64_t) {}) != 0;
        return Handed{ named, vk::known::ToWorkers(listDecides, named) };
    };
    {
        // The condition itself.
        Check(!vk::known::ToWorkers(true, true), "a program the list decides on and names is the list's alone");
        Check(vk::known::ToWorkers(true, false), "a program the list decides on and does not name goes to the workers");
        Check(vk::known::ToWorkers(false, false) && vk::known::ToWorkers(false, true),
              "with no list deciding (none in use, or the renderer not up) every program goes to the workers");

        // One of a list's own programs and one it has not heard of, as a loader hands them over.
        Check(handOver(names, true, true, false, kVertex).kept && !handOver(names, true, true, false, kVertex).workers,
              "a vertex program of the list is kept and not given to the workers");
        Check(handOver(names, true, true, true, kPixel).kept && !handOver(names, true, true, true, kPixel).workers,
              "a pixel program of the list is kept and not given to the workers");
        Check(!handOver(names, true, true, false, kOther).kept && handOver(names, true, true, false, kOther).workers,
              "a vertex program the list has no name for is given to the workers");
        Check(!handOver(names, true, true, true, kOther).kept && handOver(names, true, true, true, kOther).workers,
              "a pixel program the list has no name for is given to the workers");
        Check(handOver(names, true, false, true, kPixel).kept && handOver(names, true, false, true, kPixel).workers,
              "before the renderer says, a program of the list is kept and given to the workers as well");
        Check(!handOver(names, false, true, true, kPixel).kept && handOver(names, false, true, true, kPixel).workers &&
                  !handOver(names, false, true, false, kVertex).kept && handOver(names, false, true, false, kVertex).workers,
              "where no list is in use every program goes to the workers and the list keeps none");
    }

    // A level of each title that has a list, and the same level on another map: its programs are the list's and
    // as many again that it has no name for.
    {
        uint64_t seed = 0x2545F4914F6CDD1Dull;
        const auto next = [&seed] {
            uint64_t z = (seed += 0x9E3779B97F4A7C15ull);
            z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
            z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
            return z ^ (z >> 31);
        };
        for (const auto& [title, theList] : kCarried)
        {
            const Names listed{ theList };
            std::set<uint64_t> vertex, pixel;
            for (const Pipeline& p : theList)
            {
                vertex.insert(p.vertexShader);
                pixel.insert(p.pixelShader);
            }
            // The list's own programs, each found by the name it is listed under.
            uint32_t named = 0, keptAlone = 0, strangers = 0, strangersKept = 0, strangersToWorkers = 0;
            for (const bool isPixel : { false, true })
                for (const uint64_t hash : isPixel ? pixel : vertex)
                {
                    const Handed handed = handOver(listed, true, true, isPixel, hash);
                    named += handed.kept;
                    keptAlone += handed.kept && !handed.workers;
                }
            // As many programs again that no name of the list is within reach of.
            for (size_t i = 0; i < vertex.size() + pixel.size(); i++)
            {
                const bool isPixel = i & 1;
                const uint64_t hash = next();
                if (listed.Of(isPixel, hash, [](uint64_t) {})) continue;
                const Handed handed = handOver(listed, true, true, isPixel, hash);
                strangers++;
                strangersKept += handed.kept;
                strangersToWorkers += handed.workers;
            }
            Check(named == vertex.size() + pixel.size() && keptAlone == named,
                  std::string(title) + ": every program the list has is kept for it and none goes to the workers");
            Check(strangers > 0 && strangersKept == 0 && strangersToWorkers == strangers,
                  std::string(title) + ": every program the list has no name for goes to the workers and none is kept");
        }
    }

    for (const auto& [title, theList] : kCarried) CheckList(title, theList);

    // The sun's shadows' own pipelines: The Bog's on the Flip 2 and Black Tuesday's on the Thor, which the K56's runs
    // never drew; none in Advanced Warfare's (no run turned them on), none in Black Ops III's (its shadows are the
    // title's, and its logs say nothing of them), none in the lists of the K56's alone.
    Check(ShadowsOnly(Listed(kCallOfDuty4)) == 58 && ShadowsOnly(Listed(kModernWarfare3)) == 91,
          "The Bog's and Black Tuesday's shadowed pipelines are marked");
    Check(!ShadowsOnly(Listed(kAdvancedWarfare)) && !ShadowsOnly(Listed(kBlackOps3Zombies)) &&
              !ShadowsOnly(Listed(kBlackOps)) && !ShadowsOnly(Listed(kBlackOpsMultiplayer)) &&
              !ShadowsOnly(Listed(kCallOfDuty4Multiplayer)) && !ShadowsOnly(Listed(kModernWarfare3Multiplayer)),
          "a list whose runs never drew with the shadows on marks nothing");

    // Where MW2_KNOWN_PIPELINES is unset (renderer.cpp): a list is used on a Mali of one or two shader cores and on an Adreno under Turnip, and nowhere
    // else, in every title the app has a list for, Black Ops' multiplayer included (the K56's six runs of c3gate2: CHANGELOG.md); a build with no list
    // never uses one.
    {
        using vk::known::OnByDefault;
        using vk::known::Title;
        using vk::known::TitleDefault;
        const Title withList[] = { Title::BlackOps,      Title::BlackOpsMultiplayer,       Title::CallOfDuty4,     Title::CallOfDuty4Multiplayer,
                                   Title::ModernWarfare3, Title::ModernWarfare3Multiplayer, Title::AdvancedWarfare, Title::BlackOps3Zombies };
        for (const Title title : withList)
        {
            Check(TitleDefault(title), "a title the app has a list for: its list is on by default");
            for (const bool arm : { false, true })
                for (const bool smallMali : { false, true })
                    for (const bool turnip : { false, true })
                        Check(OnByDefault(arm, smallMali, turnip, title) == ((arm && smallMali) || turnip),
                              "a title with a list: used by default on a small Mali and under Turnip, and nowhere else");
        }
        for (const bool arm : { false, true })
            for (const bool smallMali : { false, true })
                for (const bool turnip : { false, true })
                    Check(!OnByDefault(arm, smallMali, turnip, Title::None), "a build with no list never uses one by default");
        Check(TitleDefault(Title::BlackOpsMultiplayer), "Black Ops' multiplayer: the list is on by default");
    }

    // The entries drawn only with the sun's shadows on: asked for where the player turned the shadows on, and unset
    // (the adaptive rule) everywhere but a Mali of one or two shader cores, where it never turned them on; never where
    // the player turned them off.
    {
        using vk::known::ShadowEntries;
        for (const bool smallMali : { false, true })
        {
            Check(ShadowEntries(1, smallMali), "the shadows on: their pipelines are built ahead");
            Check(!ShadowEntries(0, smallMali), "the shadows off: theirs are left out");
        }
        Check(ShadowEntries(-1, false) && !ShadowEntries(-1, true),
              "the shadows the runtime's: built ahead but on a small Mali, where they never come on");
    }

    if (g_failures) return 1;
    std::printf("known pipelines:");
    for (const auto& [title, theList] : kCarried) std::printf(" %zu of %s (%u with the shadows),", theList.size(), title, ShadowsOnly(theList));
    std::printf("\n");
    return 0;
}
