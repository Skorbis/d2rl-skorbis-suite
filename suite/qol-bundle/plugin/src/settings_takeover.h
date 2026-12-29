// Skorbis QoL Bundle - the settings of modules that were in the Skorbis UI Bundle of Skorbis Suite 0.1.0: Perfect Items and the Charm Inventory.
//
// The first start without such a section in our own file takes it over, all its keys. Asked in this order, the first one that has the section wins:
//   our own file, its copy (a D2RMM Install wipes the settings folder), the file of the UI Bundle, its copy.
// After that our own file has the section, and nobody is asked again.
// Our own file is missing or empty and its copy is good: the whole copy comes back, every setting. The Plugin Settings Guard of the Safeguards Bundle does the same
// before we load; this is for a player without it. A file with anything in it is never changed as a whole. To reset all settings: delete the file and its copy.
// The size of the Charm Inventory matters most: a page smaller than the one in the save = the loader refuses the character. So it never silently becomes the
// default while there is a file that may say something else (sizeUnsure). A file that is there but can not be read is never written.
// Our own file always has a size. One without (cut in the middle or emptied by a power cut) = not sure, unless its copy knows it. Then it gets the size
// "unknown": it stays unsure until the player picks one, whatever else is written into it meanwhile. The UI Bundle's file only has the keys that were
// changed once, so a section without a size there is the default.
// Files only, no call of the loader: tests/takeover_tests.cpp.
#pragma once

#include <filesystem>
#include <string>

namespace SkTakeOver {

struct Files { std::filesystem::path own, ownCopy, ui, uiCopy; };   // an empty path = there is no such file
enum class Do { Nothing, Create, Write, OnlyUse };                   // OnlyUse: the text counts for this start, no file is touched
struct Taken {
	std::string text;                 // the settings that count now
	Do          what       = Do::Nothing;
	bool        sizeUnsure = false;   // the size could not be found out: take the biggest page, every charm fits there
	std::string log;                  // empty = nothing to tell
};
auto Look(const Files& files, const std::string& defaults) -> Taken;

}  // namespace SkTakeOver
