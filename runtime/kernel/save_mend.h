// A save package the title cannot read back, and what is done about it.
//
// The title's own error for a save it cannot read is a screen that ends the
// level ("Unable to read from memory device") with Resume Game still on the
// menu, so the player meets it again at every try. A save is the title's own
// file and this runtime knows nothing of it, except for a title whose file it
// has taken apart (World at War's, title.h): a header, then two buffers whose
// lengths the header gives. The title reads each buffer whole and takes a read
// of nothing for a device that failed, so a save is unreadable when a length
// is 0, when one is more than the title accepts, or when the file is shorter
// than its header says -- the file of a write that was cut short, or one made
// before the second buffer was (checkpoint_save.cpp).
//
// The previous generation of the package is kept beside it as `<package>.bak`
// (content.cpp, RotatePackage). A package judged unreadable is moved aside as
// `<package>.bad`, one generation, and the backup takes its place when it is
// whole: the player goes back to the save before. When it is not, there is no
// package, which the title meets as a player who has not saved yet.
#pragma once
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>

namespace kernel::save
{
    // The file of a title's saves.
    struct Layout
    {
        const char* file;           // the package's name on disk, and the file in it
        uint32_t version;           // its first word, big-endian
        uint32_t header;            // bytes before the first buffer
        uint32_t lengthA, lengthB;  // where in the header the buffers' lengths are (big-endian words)
        uint32_t maxA, maxB;        // the most the title takes of each
    };

    enum class State
    {
        Whole,      // the title can read it
        Broken,     // it cannot
        Unknown,    // not a file of this layout (another version): left to the title
    };

    // `head` is the first `have` bytes of a file of `size` bytes.
    State Judge(const Layout& layout, const uint8_t* head, size_t have, uint64_t size);
    // The file as it lies; one that is not there is Broken.
    State Judge(const Layout& layout, const std::filesystem::path& file);

    struct Mended
    {
        enum Kind
        {
            Left,       // nothing was wrong, or nothing could be done
            Restored,   // the backup is the package now
            Refused,    // the package was unreadable and there is no backup to put in its place
        } kind = Left;
        std::string note;           // what was done, for the log
    };

    // `package` is the directory of the package, its file `layout.file`. A
    // package that is broken is moved aside and the backup, when it is whole,
    // put in its place. With `reading`, a package that is not there while a
    // whole backup is gets it too (a run cut off between the backup being
    // made and the new package).
    Mended Mend(const Layout& layout, const std::filesystem::path& package, bool reading);
}
