#pragma once
// The textures the first frames after a load bound, uploaded while the same
// level loads the next time.
//
// The first frames after a load make the ring consumer read, swap and upload
// every texture they bind for the first time, and make an image for each, in
// the middle of the frame that binds it. Call of Duty 4's The Bog on a
// Retroid Pocket Flip 2 (Adreno 650) took 158 to 192 ms over its second world
// frame on every start, where the frames after it took 13 to 18 ms with the
// same 9,418 draws: half of the consumer's 316 ms of processor in that
// stretch was in vk::textures::Upload, the driver's share was 52 ms against 6
// in a stretch as long later (an image for each texture, and a staging
// buffer for each of the 757 uploads that overflowed their slot's), and the
// title's back end waited for room in its command arena while its main
// thread waited for the back end (D:\recomp\FlipQueue16\report.md). Nothing a
// title loads says which textures a frame will bind: a fetch constant is only
// ever in the commands of the draws that bind it. So a first visit pays.
//
// A later load of the same level puts the same bytes at the same physical
// addresses: the loader allocates in the same order. So the texture cache
// keeps a list of what the first kWindowFrames frames after a load bound --
// each fetch constant, the signature of the bytes it was read from and a few
// of their words (Entry) -- in a file of the app's, and while the next load
// runs, each texture of the list whose memory holds those bytes again is
// uploaded through the same Upload a draw would have used, a few milliseconds
// of a frame of the loading screen at a time (texture_cache.cpp).
//
// What a wrong list costs. An entry is uploaded only once the memory its fetch
// constant names signs as the bytes the list holds: the image made is then the
// one the first draw that binds the constant would have made, from the same
// bytes by the same routine, only sooner, and from then on the cache's write
// watch and signatures treat it as any other image (bytes written before that
// draw are read again at it). An entry whose memory never holds its bytes --
// another level's, another executable's, a texture a pool has moved -- is never
// uploaded and costs a look at a few of its words. So a list can be useless or
// late, never wrong, and a level met for the first time is drawn as before.
//
// Memory. What is uploaded is what the first frames would have uploaded, and
// no more than the cache's budget leaves room for; spread over the frames of a
// load, the uploads stay inside a slot's staging buffer, where one frame of
// them all overflowed it hundreds of times.
//
// This header is the list's file, the merge of a load's entries into it, and
// when a load and the frames after it are; no device in it
// (tests/textures_ahead_test.cpp).
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <unordered_set>
#include <vector>

namespace vk::textures::ahead
{
    // Of each of a texture's two ranges, its base level and its mip chain, the
    // first eight bytes and the last eight: a texture the loader is still
    // writing seldom has both, and the signature has the last word.
    constexpr uint32_t kSamples = 4;

    struct Entry
    {
        uint32_t fetch[6];             // the fetch constant, all six dwords: the cache's key
        uint32_t baseBytes, mipBytes;  // the two ranges as Upload read them; zero: not read
        uint64_t signature;            // of those bytes, as the cache signs them
        uint64_t samples[kSamples];    // the words at SampleAt
    };
    static_assert(sizeof(Entry) == 72, "the file holds entries as they are");

    // Where sample `i` is: in the mip chain or the base level, and at what
    // offset. False where that range has fewer than eight bytes.
    constexpr bool SampleAt(uint32_t i, uint32_t baseBytes, uint32_t mipBytes, bool& mip, uint32_t& offset)
    {
        mip = i >= 2;
        const uint32_t bytes = mip ? mipBytes : baseBytes;
        if (bytes < 8) return false;
        offset = (i & 1) ? (bytes - 8) & ~7u : 0;
        return true;
    }

    // The list's file: a head, then the entries. `identity` is the
    // executable's entry point, so the campaign's list and the multiplayer's,
    // in one app's folder, are never taken for each other.
    constexpr char kMagic[8] = { 'M', 'W', '2', 'T', 'X', 'A', 'H', '1' };
    struct Head
    {
        char magic[8];
        uint32_t identity, count;
    };
    static_assert(sizeof(Head) == 16);

    // More than a level's first frames bind (The Bog: 1,116 textures held 10 s
    // into play), so a few levels' entries stay; 576 KB at most.
    constexpr size_t kMostEntries = 8192;

    inline std::vector<uint8_t> Write(uint32_t identity, std::span<const Entry> entries)
    {
        Head head{};
        std::memcpy(head.magic, kMagic, sizeof kMagic);
        head.identity = identity;
        head.count = uint32_t(entries.size());
        std::vector<uint8_t> bytes(sizeof head + entries.size_bytes());
        std::memcpy(bytes.data(), &head, sizeof head);
        if (!entries.empty()) std::memcpy(bytes.data() + sizeof head, entries.data(), entries.size_bytes());
        return bytes;
    }

    // The entries of a file Write made for this executable; false, with
    // nothing in `out`, for anything else: another executable's, another
    // version's, a file cut short or with bytes past its entries.
    inline bool Read(const uint8_t* bytes, size_t size, uint32_t identity, std::vector<Entry>& out)
    {
        out.clear();
        Head head{};
        if (!bytes || size < sizeof head) return false;
        std::memcpy(&head, bytes, sizeof head);
        if (std::memcmp(head.magic, kMagic, sizeof kMagic) != 0 || head.identity != identity ||
            head.count > kMostEntries || size != sizeof head + size_t(head.count) * sizeof(Entry))
            return false;
        out.resize(head.count);
        if (head.count) std::memcpy(out.data(), bytes + sizeof head, size_t(head.count) * sizeof(Entry));
        return true;
    }

    struct FetchHash
    {
        size_t operator()(const Entry& entry) const
        {
            uint64_t h = 0x9E3779B97F4A7C15ull;
            for (uint32_t word : entry.fetch) h = (h ^ word) * 0x100000001B3ull;
            return size_t(h ^ (h >> 29));
        }
    };
    struct SameFetch
    {
        bool operator()(const Entry& a, const Entry& b) const
        {
            return std::memcmp(a.fetch, b.fetch, sizeof a.fetch) == 0;
        }
    };

    // The list after a load: what the load's first frames bound (`fresh`),
    // each fetch constant once, then the list's older entries whose fetch
    // constants the load did not bind, `most` in all. An entry the load bound
    // again is the load's, with the signature it has now.
    inline std::vector<Entry> Merge(std::span<const Entry> fresh, std::span<const Entry> older,
                                    size_t most = kMostEntries)
    {
        std::vector<Entry> merged;
        std::unordered_set<Entry, FetchHash, SameFetch> seen;
        for (std::span<const Entry> part : { fresh, older })
            for (const Entry& entry : part)
            {
                if (merged.size() >= most) return merged;
                if (seen.insert(entry).second) merged.push_back(entry);
            }
        return merged;
    }

    // A load is kLoadFrames frames in a row or more that drew no world: a
    // loading screen, a menu, a film. A title that shows the interface over
    // the last world pass between two of them (more than half the frames of
    // Modern Warfare 2's training level) breaks no run of world frames into a
    // load. The window is the kWindowFrames frames from the first that draws
    // the world after a load, whatever they draw; a load that begins inside it
    // ends it there.
    constexpr uint32_t kLoadFrames = 60;
    constexpr uint32_t kWindowFrames = 240;
    static_assert(kLoadFrames >= 1 && kWindowFrames >= 2);

    class Course
    {
    public:
        enum class Step { None, Open, Close };

        // Once a finished frame: what is due after it.
        Step Frame(bool world)
        {
            if (!world)
            {
                if (m_unlit < kLoadFrames && ++m_unlit == kLoadFrames && m_window)
                {
                    m_window = 0;
                    return Step::Close;
                }
                return m_window && --m_window == 0 ? Step::Close : Step::None;
            }
            const bool afterLoad = m_unlit >= kLoadFrames;
            m_unlit = 0;
            // A load closed any window open before it. The frame that opens
            // the window is its first.
            if (afterLoad)
            {
                m_window = kWindowFrames - 1;
                return Step::Open;
            }
            return m_window && --m_window == 0 ? Step::Close : Step::None;
        }

        // The frames lately have drawn no world: a load may be going on.
        bool Loading() const { return m_unlit >= kLoadFrames; }
        bool WindowOpen() const { return m_window != 0; }

    private:
        // A run begins as a load ends: its first frame that draws the world
        // opens a window.
        uint32_t m_unlit = kLoadFrames;
        uint32_t m_window = 0;
    };
}
