#pragma once
// Which vertices a draw reaches, and what of a vertex buffer is copied for
// it. The rules only, with no device in them (tests/vertex_window_test.cpp);
// renderer_draw.cpp and renderer_arena.cpp apply them.
//
// VGT adds the offset, keeps 24 bits, then clamps to MIN/MAX_VTX_INDX
// before converting the index to the float in r0.x. The CPU applies the
// same mapping before sizing the copied vertex window.
#include <algorithm>
#include <cstdint>

namespace vk::vertex_window
{
    constexpr uint32_t kMostVertex = 0x00FFFFFF;

    constexpr uint32_t Index(uint32_t index, int32_t offset, uint32_t least, uint32_t most)
    {
        const uint32_t sum = (index + uint32_t(offset)) & kMostVertex;
        return std::min(std::max(sum, least & kMostVertex), most & kMostVertex);
    }

    // Map an inclusive raw index range. True means every index still maps
    // consecutively, so the existing draw-table encoding can be used without
    // rewriting indices. A range crossing the 24-bit wrap needs its indices
    // mapped individually; these bounds conservatively cover both halves.
    constexpr bool Reach(uint32_t& lowest, uint32_t& highest, int32_t offset,
                         uint32_t least, uint32_t most)
    {
        const uint64_t span = uint64_t(highest) - lowest;
        const uint32_t first = (lowest + uint32_t(offset)) & kMostVertex;
        if (span <= kMostVertex - first)
        {
            const uint32_t last = first + uint32_t(span);
            lowest = Index(lowest, offset, least, most);
            highest = Index(highest, offset, least, most);
            return lowest == first && highest == last;
        }
        lowest = Index(0, 0, least, most);
        highest = Index(kMostVertex, 0, least, most);
        return false;
    }

    // The dwords of a vertex buffer a draw reads through one fetch constant:
    // `first` dwords into the buffer, `words` of them; none where the draw
    // starts past the buffer's end.
    struct Span
    {
        uint32_t first = 0, words = 0;
    };

    // For a draw reaching vertices `lowest` to `highest` of a buffer the
    // fetch constant declares `declared` dwords long, a vertex being `stride`
    // dwords of which the program reads `tail`. The copy stops at the end of
    // the buffer the constant declares.
    constexpr Span Read(uint32_t lowest, uint32_t highest, uint32_t stride, uint32_t tail, uint32_t declared)
    {
        const uint64_t from = uint64_t(lowest) * stride;
        const uint64_t to = uint64_t(highest) * stride + tail;
        if (from >= declared) return {};
        const uint32_t first = uint32_t(from);
        const uint32_t last = uint32_t(std::min<uint64_t>(to, declared));
        if (last <= first) return {};
        return { first, last - first };
    }

    // A rectangle list's vertices are copied whole, `given` of them from the
    // draw's first vertex, and the corners it does not carry are written
    // after them: the dwords the buffer has of those.
    constexpr Span ReadRectangles(uint32_t lowest, uint32_t given, uint32_t stride, uint32_t declared)
    {
        const uint64_t from = uint64_t(lowest) * stride;
        if (from >= declared) return {};
        return { uint32_t(from), uint32_t(std::min<uint64_t>(uint64_t(given) * stride, declared - from)) };
    }

    // The copy's byte address is biased back to where vertex zero would be.
    // This may wrap below zero. Add the vertex's BYTE displacement before
    // shifting to dwords/texels, so 32-bit arithmetic cancels that bias on
    // every driver, even when the window starts beyond the entire arena.
    // Shifting the biased base first loses two/four wrap bits and produces
    // an out-of-bounds dword/texel index.
    constexpr uint32_t Dword(uint32_t named, uint32_t vertex, uint32_t stride)
    {
        return (named + vertex * (stride * 4)) >> 2;
    }

    constexpr uint32_t Texel(uint32_t named, uint32_t vertex, uint32_t stride)
    {
        return (named + vertex * (stride * 4)) >> 4;
    }

    // What the vertex program is handed for a copy at `at` bytes into the
    // share: the byte the buffer's first vertex would be at.
    constexpr uint32_t Named(uint32_t at, const Span& span) { return at - span.first * 4; }
}
