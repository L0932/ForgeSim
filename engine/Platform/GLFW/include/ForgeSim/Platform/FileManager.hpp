#pragma once

#include <filesystem>

namespace ForgeSim::Platform
{
    // Windows: open the containing Explorer folder and select this file/folder.
    // Throws on a missing path, shell failure, or unsupported platform.
    void RevealInFileManager(const std::filesystem::path& path);
}
