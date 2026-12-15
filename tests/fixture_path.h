#pragma once
#include <filesystem>
#include <string>

// Synthetic loader fixtures must be absolute on drive-letter hosts too.
inline std::string fixturePath(const char* name) {
    return (std::filesystem::temp_directory_path() / "u110-synthetic-tests" / name).string();
}
