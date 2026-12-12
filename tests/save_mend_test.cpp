// A save package the title cannot read back (runtime/kernel/save_mend.h).
//
// World at War's Resume Game ended in "Unable to read from memory device"
// (GAME_SAVE_UNABLE_TO_READ_FROM_DEVICE) on a save the runtime had written
// itself: a checkpoint written before the client's half of the save was made,
// whose header gives the second buffer's length as 0 (C0262). The title reads
// each buffer whole and takes a read of nothing for a failed device, so it can
// never read such a file. This checks what is judged unreadable, and what is
// done with the package: the backup takes its place when it is whole, the
// broken one is kept aside, and a file this layout does not describe is left
// alone. Every file is made here, byte by byte; no game file is involved.
#include "runtime/kernel/save_mend.h"

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace kernel::save;

namespace
{
    int g_failures = 0;
    int g_checks = 0;

    void Check(bool ok, const std::string& what)
    {
        g_checks++;
        if (ok) return;
        g_failures++;
        std::fprintf(stderr, "FAIL: %s\n", what.c_str());
    }

    // World at War's file (title.h).
    const Layout kLayout{ "savegame.svg", 294u, 1112u, 1104u, 1108u, 0x140000u, 0x100000u };
    constexpr uint32_t kHeader = 1112;

    void Put(std::vector<uint8_t>& bytes, size_t at, uint32_t value)
    {
        for (int i = 0; i < 4; i++) bytes[at + size_t(i)] = uint8_t(value >> (24 - 8 * i));
    }

    // A file of `size` bytes whose header says `version`, `a` and `b`; the
    // body is `tag`, so that one file can be told from another.
    std::vector<uint8_t> Save(uint32_t version, uint32_t a, uint32_t b, uint64_t size, uint8_t tag)
    {
        std::vector<uint8_t> bytes(size_t(size), tag);
        if (size >= kHeader)
        {
            Put(bytes, 0, version);
            Put(bytes, kLayout.lengthA, a);
            Put(bytes, kLayout.lengthB, b);
        }
        return bytes;
    }
    // One the title reads whole, of two small buffers.
    std::vector<uint8_t> Whole(uint8_t tag, uint32_t a = 300, uint32_t b = 200)
    {
        return Save(294, a, b, kHeader + uint64_t(a) + b, tag);
    }

    void Write(const fs::path& file, const std::vector<uint8_t>& bytes)
    {
        fs::create_directories(file.parent_path());
        std::ofstream out(file, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
    }

    // The tag of the file in a package, -1 for none: which save it is.
    int Tag(const fs::path& package)
    {
        std::ifstream in(package / kLayout.file, std::ios::binary);
        if (!in) return -1;
        in.seekg(kHeader + 10);
        char c = 0;
        return in.get(c) ? uint8_t(c) : -1;
    }

    bool Exists(const fs::path& path) { std::error_code ec; return fs::exists(path, ec); }

    fs::path Backup(const fs::path& package) { fs::path p = package; p += ".bak"; return p; }
    fs::path Bad(const fs::path& package)    { fs::path p = package; p += ".bad"; return p; }

    State JudgeBytes(const std::vector<uint8_t>& bytes)
    {
        return Judge(kLayout, bytes.data(), bytes.size() < kHeader ? bytes.size() : kHeader, bytes.size());
    }
}

int main()
{
    // ---- what is judged ------------------------------------------------------
    Check(JudgeBytes(Whole(1)) == State::Whole, "two buffers whole: readable");
    Check(JudgeBytes(Save(294, 300, 200, kHeader + 500 + 40, 1)) == State::Whole,
          "bytes after the second buffer do not matter, the title stops at its length");
    Check(JudgeBytes(Save(294, 0x140000, 0x100000, kHeader + 0x140000ull + 0x100000, 1)) == State::Whole,
          "the largest buffers the title takes are readable");

    // C0262: the checkpoint written at the commit, the second buffer 4 bytes
    // that the header does not count (the sizes of the saves of 7 December).
    Check(JudgeBytes(Save(294, 681419, 0, kHeader + 681419ull + 4, 1)) == State::Broken,
          "the checkpoint without the client's half (second length 0) is broken");
    Check(JudgeBytes(Save(294, 0, 200, kHeader + 200, 1)) == State::Broken, "a first length of 0 is broken");
    Check(JudgeBytes(Save(294, 300, 200, kHeader + 499, 1)) == State::Broken, "a file one byte short of its buffers is broken");
    Check(JudgeBytes(Save(294, 300, 200, kHeader + 300, 1)) == State::Broken, "a file with the first buffer only is broken");
    Check(JudgeBytes(Save(294, 300, 200, kHeader, 1)) == State::Broken, "a file that is the header only is broken");
    Check(JudgeBytes(Save(294, 0x140001, 200, kHeader + 0x140001ull + 200, 1)) == State::Broken,
          "a first buffer longer than the title takes is broken");
    Check(JudgeBytes(Save(294, 300, 0x100001, kHeader + 300 + 0x100001ull, 1)) == State::Broken,
          "a second buffer longer than the title takes is broken");
    Check(JudgeBytes(Save(294, 0xFFFFFFFFu, 200, kHeader + 200, 1)) == State::Broken,
          "a length that would be negative to the title is broken");
    Check(JudgeBytes(std::vector<uint8_t>()) == State::Broken, "an empty file is broken");
    Check(JudgeBytes(std::vector<uint8_t>(kHeader - 1, 7)) == State::Broken, "a file shorter than the header is broken");
    Check(JudgeBytes(Save(293, 0, 0, kHeader + 10, 1)) == State::Unknown,
          "another version is not judged, the title refuses it itself");
    Check(JudgeBytes(Save(0, 300, 0, kHeader, 1)) == State::Unknown, "a file of no version is not judged");
    {
        // The header could not be read: the file is there and the read failed.
        const std::vector<uint8_t> bytes = Whole(1);
        Check(Judge(kLayout, bytes.data(), 10, bytes.size()) == State::Unknown, "a header that was not read is not judged");
    }

    // ---- the file as it lies ----------------------------------------------------
    const fs::path root = fs::temp_directory_path() / "mw2-save-mend-test";
    std::error_code ec;
    fs::remove_all(root, ec);
    fs::create_directories(root);
    {
        const fs::path file = root / "judge.bin";
        Write(file, Whole(1));
        Check(Judge(kLayout, file) == State::Whole, "a whole file is read from disk and judged whole");
        Write(file, Save(294, 681419, 0, kHeader + 681419ull + 4, 1));
        Check(Judge(kLayout, file) == State::Broken, "the checkpoint of C0262 is read from disk and judged broken");
        Write(file, Save(294, 300, 200, 3, 1));
        Check(Judge(kLayout, file) == State::Broken, "three bytes are broken");
        Write(file, std::vector<uint8_t>());
        Check(Judge(kLayout, file) == State::Broken, "an empty file on disk is broken");
        Check(Judge(kLayout, root / "none.bin") == State::Broken, "a file that is not there is broken");
        Check(Judge(kLayout, root) == State::Broken, "a folder is not a save");
    }

    // ---- what is done with a package --------------------------------------------
    // The Thor's case (UpdateGateThor3, 7 December): the checkpoint written
    // without the client's half, the level's start save kept as the backup.
    {
        const fs::path package = root / "thor" / "savegame.svg";
        Write(package / kLayout.file, Save(294, 681419, 0, kHeader + 681419ull + 4, 2));
        Write(Backup(package) / kLayout.file, Whole(1, 4000, 3000));
        const Mended m = Mend(kLayout, package, true);
        Check(m.kind == Mended::Restored, "a broken package with a whole backup is restored");
        Check(!m.note.empty(), "and says so");
        Check(Tag(package) == 1 && Judge(kLayout, package / kLayout.file) == State::Whole,
              "the backup is the package now");
        Check(Tag(Bad(package)) == 2, "the broken one is kept aside as .bad");
        Check(!Exists(Backup(package)), "the backup is the package, not beside it too");
        Check(Mend(kLayout, package, true).kind == Mended::Left, "a package put right is left as it is");
        Check(Tag(package) == 1 && Tag(Bad(package)) == 2, "and nothing moved");
    }
    // The next time one is broken, one generation of them is kept: the older
    // .bad is replaced.
    {
        const fs::path package = root / "again" / "savegame.svg";
        Write(Bad(package) / kLayout.file, Save(294, 5, 0, kHeader + 9, 7));
        Write(package / kLayout.file, Save(294, 681419, 0, kHeader + 681419ull + 4, 2));
        Write(Backup(package) / kLayout.file, Whole(1));
        Check(Mend(kLayout, package, false).kind == Mended::Restored, "restored again");
        Check(Tag(Bad(package)) == 2, "the .bad of the earlier time is replaced");
    }
    // No backup, or none that is whole: there is no save, which the title meets
    // as a player who has not saved yet.
    {
        const fs::path package = root / "nobak" / "savegame.svg";
        Write(package / kLayout.file, Save(294, 300, 0, kHeader + 304, 2));
        const Mended m = Mend(kLayout, package, true);
        Check(m.kind == Mended::Refused, "a broken package with no backup is refused");
        Check(!Exists(package) && Tag(Bad(package)) == 2, "there is no package then, and the broken one is kept aside");
    }
    {
        const fs::path package = root / "badbak" / "savegame.svg";
        Write(package / kLayout.file, Save(294, 300, 0, kHeader + 304, 2));
        Write(Backup(package) / kLayout.file, Save(294, 300, 200, kHeader + 100, 1));
        Check(Mend(kLayout, package, true).kind == Mended::Refused, "a broken backup is no help");
        Check(!Exists(package) && Tag(Bad(package)) == 2 && Tag(Backup(package)) == 1,
              "the package is gone, both are kept");
    }
    {
        const fs::path package = root / "unknownbak" / "savegame.svg";
        Write(package / kLayout.file, Save(294, 300, 0, kHeader + 304, 2));
        Write(Backup(package) / kLayout.file, Save(77, 300, 200, kHeader + 500, 1));
        Check(Mend(kLayout, package, true).kind == Mended::Refused, "a backup of another layout is not put in its place");
    }
    // A package whose file is not there: a run cut off after making the
    // folder and before writing.
    {
        const fs::path package = root / "emptyfolder" / "savegame.svg";
        fs::create_directories(package);
        Write(Backup(package) / kLayout.file, Whole(1));
        Check(Mend(kLayout, package, false).kind == Mended::Restored && Tag(package) == 1,
              "a package with no file in it is broken, and the backup takes its place");
    }
    // A save of another layout, or a whole one, is left to the title whatever
    // is beside it.
    {
        const fs::path package = root / "other" / "savegame.svg";
        Write(package / kLayout.file, Save(77, 300, 0, kHeader + 30, 2));
        Write(Backup(package) / kLayout.file, Whole(1));
        Check(Mend(kLayout, package, true).kind == Mended::Left && Tag(package) == 2, "another version is left");
        const fs::path whole = root / "whole" / "savegame.svg";
        Write(whole / kLayout.file, Whole(2));
        Write(Backup(whole) / kLayout.file, Whole(1));
        Check(Mend(kLayout, whole, true).kind == Mended::Left && Tag(whole) == 2 && Tag(Backup(whole)) == 1,
              "a whole package is left, and its backup stays the backup");
    }
    // A package that is not there: its backup is the save again when the
    // title opens it to read (a run cut off between the backup being made and
    // the new package), and is left when the title is about to write.
    {
        const fs::path package = root / "missing" / "savegame.svg";
        Write(Backup(package) / kLayout.file, Whole(1));
        Check(Mend(kLayout, package, false).kind == Mended::Left && !Exists(package),
              "a missing package is not made up for a title that writes it");
        const Mended m = Mend(kLayout, package, true);
        Check(m.kind == Mended::Restored && Tag(package) == 1 && !Exists(Backup(package)),
              "a missing package is its whole backup for a title that reads it");
        const fs::path nothing = root / "nothing" / "savegame.svg";
        Check(Mend(kLayout, nothing, true).kind == Mended::Left && !Exists(nothing), "nothing there, nothing made");
        const fs::path brokenBackup = root / "brokenbackup" / "savegame.svg";
        Write(Backup(brokenBackup) / kLayout.file, Save(294, 300, 0, kHeader + 304, 1));
        Check(Mend(kLayout, brokenBackup, true).kind == Mended::Left && !Exists(brokenBackup),
              "a broken backup is not made the package");
    }
    // Not a package at all.
    {
        const fs::path file = root / "afile";
        Write(file, Whole(1));
        Check(Mend(kLayout, file, true).kind == Mended::Left && Exists(file), "a file where a package should be is left");
    }

    fs::remove_all(root, ec);
    if (g_failures)
    {
        std::fprintf(stderr, "%d of %d checks failed\n", g_failures, g_checks);
        return 1;
    }
    std::printf("save mend: %d checks passed\n", g_checks);
    return 0;
}
