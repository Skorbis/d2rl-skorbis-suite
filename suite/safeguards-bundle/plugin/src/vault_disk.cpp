// Skorbis Safeguards Bundle - the file of vault_in.h on the real disk (see vault_disk.h).

#include "vault_disk.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace VaultIn {

namespace {

constexpr DWORD Most = 64U * 1024 * 1024;

struct File {
	HANDLE handle;
	~File() { Close(); }
	auto Close() -> bool {
		const bool good = handle == INVALID_HANDLE_VALUE || CloseHandle(handle) != 0;
		handle = INVALID_HANDLE_VALUE;
		return good;
	}
};

}  // namespace

auto RealDisk::Read(std::string& bytes) -> Got {
	bytes.clear();
	if (path_.empty()) return Got::Failed;
	File file {CreateFileW(path_.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr)};
	if (file.handle == INVALID_HANDLE_VALUE) {
		const DWORD why = GetLastError();
		return why == ERROR_FILE_NOT_FOUND || why == ERROR_PATH_NOT_FOUND ? Got::None : Got::Failed;
	}
	LARGE_INTEGER size {};
	if (GetFileSizeEx(file.handle, &size) == 0 || size.QuadPart < 0 || size.QuadPart > Most) return Got::Failed;
	bytes.resize(static_cast<std::size_t>(size.QuadPart));
	DWORD read = 0;
	if (!bytes.empty() && (ReadFile(file.handle, bytes.data(), static_cast<DWORD>(bytes.size()), &read, nullptr) == 0 || read != bytes.size())) return Got::Failed;
	return Got::Data;
}

auto RealDisk::Write(const std::string& bytes) -> bool {
	if (path_.empty() || bytes.size() > Most) return false;
	const std::wstring fresh = path_ + L".new";
	{
		File  file {CreateFileW(fresh.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr)};
		DWORD wrote = 0;
		const bool good = file.handle != INVALID_HANDLE_VALUE && WriteFile(file.handle, bytes.data(), static_cast<DWORD>(bytes.size()), &wrote, nullptr) != 0 && wrote == bytes.size()
			&& FlushFileBuffers(file.handle) != 0 && file.Close();
		if (!good) return false;
	}
	if (MoveFileExW(fresh.c_str(), path_.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0) return true;
	std::string now;                                       // "no", but it may have done it
	return Read(now) == Got::Data && now == bytes;
}

}  // namespace VaultIn
