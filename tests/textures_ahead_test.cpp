// The list of textures the first frames after a load bound (runtime/gpu/vulkan/textures_ahead.h): its file is read
// back as written and refused when it is anything else, a load's entries come first in the merged list with each
// fetch constant once, and the course of frames says when a load is and when the frames after it are -- a title that
// shows the interface over the last world pass between two of them does not make a load of it.
#include "textures_ahead.h"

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

    using vk::textures::ahead::Course;
    using vk::textures::ahead::Entry;
    namespace ahead = vk::textures::ahead;

    Entry Made(uint32_t address, uint64_t signature)
    {
        Entry entry{};
        entry.fetch[0] = 0x80000002u;
        entry.fetch[1] = address | 0x12u;
        entry.fetch[2] = 0x001FF1FFu;
        entry.baseBytes = 0x40000;
        entry.signature = signature;
        for (uint32_t i = 0; i < ahead::kSamples; i++) entry.samples[i] = signature * (i + 1);
        return entry;
    }

    bool Same(const Entry& a, const Entry& b) { return std::memcmp(&a, &b, sizeof a) == 0; }

    void TestSamples()
    {
        bool mip = true;
        uint32_t offset = 1;
        Check(ahead::SampleAt(0, 0x1000, 0, mip, offset) && !mip && offset == 0, "the base's first word");
        Check(ahead::SampleAt(1, 0x1000, 0, mip, offset) && !mip && offset == 0xFF8, "the base's last word");
        Check(ahead::SampleAt(1, 13, 0, mip, offset) && offset == 0, "a base of 13 bytes: its last whole word is its first");
        Check(!ahead::SampleAt(2, 0x1000, 0, mip, offset), "no mip chain, no word of it");
        Check(ahead::SampleAt(3, 0, 0x2004, mip, offset) && mip && offset == 0x1FF8,
              "the chain's last word, at a multiple of eight");
        Check(!ahead::SampleAt(0, 7, 0, mip, offset), "a range shorter than a word has none");
    }

    void TestFile()
    {
        const std::vector<Entry> entries = { Made(0x14D8B000u, 11), Made(0x15289000u, 22), Made(0x1985E000u, 33) };
        const std::vector<uint8_t> bytes = ahead::Write(0x826E19B0u, entries);
        Check(bytes.size() == sizeof(ahead::Head) + 3 * sizeof(Entry), "the file is the head and the entries");
        std::vector<Entry> read;
        Check(ahead::Read(bytes.data(), bytes.size(), 0x826E19B0u, read) && read.size() == 3 &&
                  Same(read[0], entries[0]) && Same(read[2], entries[2]),
              "a file is read back as it was written");
        Check(!ahead::Read(bytes.data(), bytes.size(), 0x82145960u, read) && read.empty(),
              "another executable's list is refused");
        Check(!ahead::Read(bytes.data(), bytes.size() - 1, 0x826E19B0u, read), "a file cut short is refused");
        std::vector<uint8_t> longer = bytes;
        longer.push_back(0);
        Check(!ahead::Read(longer.data(), longer.size(), 0x826E19B0u, read), "bytes past the entries are refused");
        std::vector<uint8_t> other = bytes;
        other[7] = '2';
        Check(!ahead::Read(other.data(), other.size(), 0x826E19B0u, read), "another version's file is refused");
        Check(!ahead::Read(nullptr, 0, 0x826E19B0u, read), "no file is no list");
        const std::vector<uint8_t> none = ahead::Write(0x826E19B0u, {});
        Check(ahead::Read(none.data(), none.size(), 0x826E19B0u, read) && read.empty(), "an empty list is a list");
        // A head that claims more entries than a list may have is refused before anything is allocated for them.
        ahead::Head head{};
        std::memcpy(head.magic, ahead::kMagic, sizeof ahead::kMagic);
        head.identity = 0x826E19B0u;
        head.count = uint32_t(ahead::kMostEntries + 1);
        std::vector<uint8_t> huge(sizeof head + size_t(head.count) * sizeof(Entry));
        std::memcpy(huge.data(), &head, sizeof head);
        Check(!ahead::Read(huge.data(), huge.size(), 0x826E19B0u, read), "a list longer than kMostEntries is refused");
    }

    void TestMerge()
    {
        const Entry a = Made(0x10000000u, 1), b = Made(0x10100000u, 2), c = Made(0x10200000u, 3);
        Entry aAgain = a;
        aAgain.signature = 99;
        const std::vector<Entry> older = { a, b };
        const std::vector<Entry> fresh = { c, aAgain, c };
        const std::vector<Entry> merged = ahead::Merge(fresh, older);
        Check(merged.size() == 3, "each fetch constant once");
        Check(merged.size() == 3 && Same(merged[0], c) && Same(merged[1], aAgain) && Same(merged[2], b),
              "the load's entries first, with the signature they have now, then the older ones it did not bind");
        Check(ahead::Merge(fresh, older, 2).size() == 2, "no more than `most`");
        Check(ahead::Merge({}, older).size() == 2, "a load that bound nothing leaves the list as it was");
        std::vector<Entry> many;
        for (uint32_t i = 0; i < ahead::kMostEntries + 10; i++) many.push_back(Made(i << 12, i));
        Check(ahead::Merge(many, older).size() == ahead::kMostEntries, "kMostEntries at most");
    }

    // Frames as a run has them: menus, a loading screen, play. Returns the steps in order.
    std::string Run(Course& course, const std::vector<std::pair<bool, uint32_t>>& stretches)
    {
        std::string steps;
        for (const auto& [world, frames] : stretches)
            for (uint32_t i = 0; i < frames; i++)
                switch (course.Frame(world))
                {
                case Course::Step::Open: steps += 'O'; break;
                case Course::Step::Close: steps += 'C'; break;
                case Course::Step::None: break;
                }
        return steps;
    }

    void TestCourse()
    {
        {
            Course course;
            Check(course.Loading(), "a run begins as a load ends: uploads ahead may run in its first menus");
            Check(Run(course, { { false, 300 } }).empty() && course.Loading() && !course.WindowOpen(),
                  "a loading screen opens nothing");
            Check(Run(course, { { true, 1 } }) == "O" && !course.Loading() && course.WindowOpen(),
                  "the first world frame after it opens the window");
            Check(Run(course, { { true, ahead::kWindowFrames - 2 } }).empty() && course.WindowOpen(),
                  "the window lasts kWindowFrames frames");
            Check(Run(course, { { true, 1 } }) == "C" && !course.WindowOpen(), "and closes after them");
            Check(Run(course, { { true, 1000 } }).empty(), "play opens nothing more");
        }
        {
            // Modern Warfare 2's training level shows the interface over the last world pass in more than half its
            // frames: one world frame in three for minutes is play, not loads.
            Course course;
            std::string steps;
            for (int i = 0; i < 2000; i++) steps += Run(course, { { true, 1 }, { false, 2 } });
            Check(steps == "OC", "world frames between frames of the interface alone make no load");
            Check(!course.Loading(), "nor a time to upload ahead");
        }
        {
            // A load that begins inside the window (a level changed within seconds) ends it, and the next level
            // has a window of its own.
            Course course;
            Check(Run(course, { { true, 10 } }) == "O", "the window opens");
            Check(Run(course, { { false, ahead::kLoadFrames - 1 } }).empty(), "a short stretch without the world");
            Check(Run(course, { { false, 1 } }) == "C" && course.Loading(), "a load inside the window closes it");
            Check(Run(course, { { false, 500 }, { true, 1 } }) == "O", "and the next level opens its own");
        }
        {
            // Fewer than kLoadFrames frames without the world (a menu brought up for a moment) end no window early
            // and open none.
            Course course;
            Run(course, { { true, 1 } });
            std::string steps = Run(course, { { true, 20 }, { false, ahead::kLoadFrames - 1 }, { true, 10 } });
            Check(steps.empty(), "a short menu inside the window is part of it");
            steps = Run(course, { { true, ahead::kWindowFrames } });
            Check(steps == "C", "and the window closes when its frames are done");
            Check(Run(course, { { false, ahead::kLoadFrames - 1 }, { true, 5 } }).empty(),
                  "a short stretch without the world in play is no load");
        }
    }
}

int main()
{
    TestSamples();
    TestFile();
    TestMerge();
    TestCourse();
    if (g_failures)
    {
        std::printf("%d check(s) failed\n", g_failures);
        return 1;
    }
    std::printf("textures-ahead: all checks passed\n");
    return 0;
}
