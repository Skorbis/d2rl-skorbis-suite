// Skorbis Safeguards Bundle - the file of vault_in.h on the real disk. No SDK in here.
#pragma once

#include "vault_in.h"

namespace VaultIn {

// A write makes a new file beside the old one, puts it on the disk and then into the place of the old one in one step: whenever the computer dies, the
// file is the old one or the new one. A new file that was left over is never read.
class RealDisk final : public Disk {
public:
	void At(std::wstring path) { path_ = std::move(path); }   // "" = there is no place for it: neither read nor written
	auto Read(std::string& bytes) -> Got override;
	auto Write(const std::string& bytes) -> bool override;
private:
	std::wstring path_;
};

}  // namespace VaultIn
