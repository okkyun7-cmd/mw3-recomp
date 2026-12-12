// Which vertices a draw reaches under a vertex index offset, what of a vertex
// buffer is copied for it, and that the vertex stage's own arithmetic then
// finds every vertex of the draw inside that copy (runtime/gpu/vulkan/vertex_window.h).
// An offset of nought changes nothing: the draws of the titles that never set
// one are made as they were.
#include "vertex_window.h"

#include <cstdint>
#include <cstdio>
#include <string>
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

    using namespace vk::vertex_window;

    // A whole draw as renderer_arena.cpp makes it: every index mapped through
    // the chip's offset, clamp and wrap (Index), the window the mapped
    // vertices reach copied (Read), and the vertex stage's own arithmetic
    // (Dword) then finding every vertex inside that copy at the buffer's own
    // vertex. `at` is where the copy is made in the frame slot's share.
    void DrawFindsItsVertices(const char* what, const std::vector<uint32_t>& indices, int32_t offset,
                              uint32_t least, uint32_t most, uint32_t stride, uint32_t tail,
                              uint32_t declared, uint32_t at)
    {
        uint32_t lowest = UINT32_MAX, highest = 0;
        for (const uint32_t raw : indices)
        {
            const uint32_t v = Index(raw, offset, least, most);
            if (v < lowest) lowest = v;
            if (v > highest) highest = v;
        }
        const Span span = Read(lowest, highest, stride, tail, declared);
        Check(span.words != 0, std::string(what) + ": something is copied");
        if (!span.words) return;
        const uint32_t named = Named(at, span);
        for (const uint32_t raw : indices)
        {
            const uint32_t v = Index(raw, offset, least, most);
            const uint32_t dword = Dword(named, v, stride);
            Check(dword >= at / 4 && dword < at / 4 + span.words,
                  std::string(what) + ": a vertex is read inside the copy");
            Check(dword - at / 4 == v * stride - span.first,
                  std::string(what) + ": and is the buffer's own vertex");
        }
    }
}

int main()
{
    // ---- one index: the offset added, 24 bits kept, clamped to the bounds ----
    {
        Check(Index(0, 0, 0, kMostVertex) == 0, "no offset: the index is the vertex");
        Check(Index(7, 100, 0, kMostVertex) == 107, "the offset is added");
        Check(Index(7, -3, 0, kMostVertex) == 4, "an offset below nought wraps through 24 bits");
        Check(Index(kMostVertex, 1, 0, kMostVertex) == 0, "past the chip's last vertex it wraps to nought");
        Check(Index(1000, 0, 14, 15) == 15, "above the bounds it is clamped to the upper");
        Check(Index(1000, 0, 0, 5) == 5, "and below them, to the lower");
        Check(Index(3, 100, 50, 60) == 60, "clamped after the offset is added");
        Check(Index(0, 0, 14, 15) == 14, "clamped up to the lower bound");
    }

    // ---- Reach: the mapped range, and whether it stays consecutive ----------
    {
        uint32_t lowest = 0, highest = 383;
        Check(Reach(lowest, highest, 171125, 0, kMostVertex) && lowest == 171125 && highest == 171508,
              "a mesh 171,125 vertices into its buffer");
        lowest = 300; highest = 900;
        Check(Reach(lowest, highest, -300, 0, kMostVertex) && lowest == 0 && highest == 600,
              "an offset below nought that the indices make up for");
        // A range that crosses the chip's last vertex is not consecutive: the
        // bounds cover both halves of the wrap.
        lowest = 0; highest = 0xFFFF;
        Check(!Reach(lowest, highest, int32_t(kMostVertex) - 0xFFFE, 0, kMostVertex) &&
              lowest == 0 && highest == kMostVertex,
              "a range across the wrap covers the chip's whole index space");
        // Clamping leaves the endpoints outside the range they came from.
        lowest = 0; highest = 20;
        Check(!Reach(lowest, highest, 0, 14, 15) && lowest == 14 && highest == 15,
              "clamped to the bounds, the range is the bounds");
        lowest = 0; highest = 5;
        Check(Reach(lowest, highest, 16, 0, kMostVertex) && lowest == 16 && highest == 21,
              "unclamped, the offset is added to each");
    }

    // ---- the copy: the window the mapped vertices reach ----------------------
    {
        const Span whole = Read(10, 19, 8, 6, 100000);
        Check(whole.first == 80 && whole.words == 19 * 8 + 6 - 80,
              "a window is lowest * stride to highest * stride + tail");
        const Span cut = Read(10, 19, 8, 6, 100);
        Check(cut.first == 80 && cut.words == 20, "cut at the buffer's declared end");
        Check(Read(10, 19, 8, 6, 80).words == 0, "nothing where the window starts at the buffer's end");
        Check(Read(0, 0, 8, 0, 100).words == 0, "nor where the program reads nothing of a vertex");
        const Span corners = ReadRectangles(0, 6, 5, 1000);
        Check(corners.first == 0 && corners.words == 30, "two rectangles' corners from the buffer's start");
        Check(ReadRectangles(0, 6, 5, 12).words == 12, "as many of them as the buffer declares");
        Check(Named(4096, Span{ 0, 64 }) == 4096, "a window at the buffer's start is named by its own place");
    }

    // ---- the vertex stage's arithmetic: the biased base is added before the
    // shift, so a copy made near the share's start for a window far into its
    // buffer reads the right dword on every driver ---------------------------
    {
        const Span span = Read(289217, 289300, 11, 11, 1u << 23);
        Check(span.first == 289217u * 11, "a window far into its buffer starts where it does");
        const uint32_t at = 4096;
        const uint32_t named = Named(at, span);
        Check(named > at, "the copy made 4 KB into the share is named by a place that wrapped below nought");
        // The first vertex of the window is the first dword of the copy.
        Check(Dword(named, 289217, 11) == at / 4, "its first vertex is the copy's first dword");
        Check(Dword(named, 289218, 11) == at / 4 + 11, "the next vertex, a stride on");
        // Shifting the wrapped base first, as the translator did, loses the
        // wrap and names a dword 2^30 past the right one.
        Check((named >> 2) + 289217u * 11u == at / 4 + (1u << 30), "shifting the base first is 2^30 dwords off");
        Check(Texel(named, 289217, 11) == at / 16, "the same in texels, four dwords to a texel");
    }

    // ---- a whole draw: every vertex the chip maps is read inside the copy ---
    {
        DrawFindsItsVertices("no offset", { 0, 1, 2, 2, 1, 3 }, 0, 0, kMostVertex, 8, 8, 1u << 20, 4096);
        DrawFindsItsVertices("a mesh far into its buffer", { 0, 1, 2, 383, 200, 7 }, 171125, 0, kMostVertex,
                             11, 11, 1u << 23, 4096);
        DrawFindsItsVertices("the buffer's last vertices", { 65533, 65534, 65534 }, 289217, 0, kMostVertex,
                             8, 5, 1u << 23, 1u << 20);
        DrawFindsItsVertices("an offset below nought", { 300, 301, 899 }, -300, 0, kMostVertex, 6, 6, 1u << 20, 0);
        DrawFindsItsVertices("clamped to the bounds", { 100, 200, 300 }, 16, 14, 15, 4, 4, 1u << 16, 8192);
        DrawFindsItsVertices("a copy near the share's start", { 289217, 289218, 289300 }, 0, 0, kMostVertex,
                             11, 11, 1u << 23, 4096);
        DrawFindsItsVertices("a counted draw from the offset", { 0, 1, 2, 3, 4, 5 }, 4096, 0, kMostVertex,
                             5, 5, 1u << 20, 0);
    }

    if (g_failures)
    {
        std::printf("%d failure(s)\n", g_failures);
        return 1;
    }
    std::printf("vertex window ok\n");
    return 0;
}