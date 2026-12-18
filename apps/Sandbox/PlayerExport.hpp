#pragma once
#include <filesystem>

namespace ForgeSim::Sandbox
{
    // Publish a new, self-contained folder without replacing existing builds.
    [[nodiscard]] std::filesystem::path ExportWindowsPlayer(
        const std::filesystem::path& scene, const std::filesystem::path& assetRoot,
        const std::filesystem::path& destination, const std::filesystem::path& application);
}
