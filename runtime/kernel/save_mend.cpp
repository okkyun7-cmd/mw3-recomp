// A save package the title cannot read back: see save_mend.h.
#include "save_mend.h"

#include <fstream>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;

namespace
{
    uint32_t BigEndian(const uint8_t* p)
    {
        return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | uint32_t(p[3]);
    }

    std::string Shown(const fs::path& package)
    {
        return package.filename().string();
    }
}

namespace kernel::save
{
    State Judge(const Layout& layout, const uint8_t* head, size_t have, uint64_t size)
    {
        // The title reads the whole header first and fails on fewer bytes.
        if (size < layout.header) return State::Broken;
        if (have < layout.header) return State::Unknown;       // not read: not judged
        if (BigEndian(head) != layout.version) return State::Unknown;

        const uint32_t a = BigEndian(head + layout.lengthA);
        const uint32_t b = BigEndian(head + layout.lengthB);
        if (a == 0 || b == 0 || a > layout.maxA || b > layout.maxB) return State::Broken;
        return size >= uint64_t(layout.header) + a + b ? State::Whole : State::Broken;
    }

    State Judge(const Layout& layout, const fs::path& file)
    {
        std::error_code ec;
        const uint64_t size = fs::is_regular_file(file, ec) ? uint64_t(fs::file_size(file, ec)) : 0;
        if (ec || !size) return State::Broken;                 // not there, or empty
        std::vector<uint8_t> head(layout.header);
        std::ifstream in(file, std::ios::binary);
        in.read(reinterpret_cast<char*>(head.data()), std::streamsize(head.size()));
        const size_t have = in ? head.size() : size_t(in.gcount());
        return Judge(layout, head.data(), have, size);
    }

    Mended Mend(const Layout& layout, const fs::path& package, bool reading)
    {
        Mended out;
        std::error_code ec;
        fs::path backup = package;
        backup += ".bak";

        if (!fs::is_directory(package, ec))
        {
            // Nothing there: the run that made the backup was cut off before
            // it made the package that was to take its place.
            if (reading && fs::is_directory(backup, ec) && Judge(layout, backup / layout.file) == State::Whole)
            {
                ec.clear();
                fs::rename(backup, package, ec);
                if (!ec)
                {
                    out.kind = Mended::Restored;
                    out.note = Shown(package) + " was not there; its backup is the save again";
                }
            }
            return out;
        }
        if (Judge(layout, package / layout.file) != State::Broken) return out;

        // One generation of the unreadable package is kept: it may be a
        // save whose reader is the title's and not this check's.
        fs::path bad = package;
        bad += ".bad";
        const bool restorable = Judge(layout, backup / layout.file) == State::Whole;
        fs::remove_all(bad, ec);
        ec.clear();
        fs::rename(package, bad, ec);
        if (ec)
        {
            out.note = Shown(package) + " cannot be read by the title and cannot be moved aside (" + ec.message() + ")";
            return out;
        }
        if (restorable)
        {
            fs::rename(backup, package, ec);
            if (!ec)
            {
                out.kind = Mended::Restored;
                out.note = Shown(package) + " cannot be read by the title (kept as " + Shown(bad) +
                           "); the save before it is the save again";
                return out;
            }
        }
        out.kind = Mended::Refused;
        out.note = Shown(package) + " cannot be read by the title (kept as " + Shown(bad) + ")" +
                   (restorable ? ", and its backup could not be put in its place (" + ec.message() + ")"
                               : "; there is no whole backup, so there is no save");
        return out;
    }
}
