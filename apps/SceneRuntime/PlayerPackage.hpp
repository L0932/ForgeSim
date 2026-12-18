#pragma once

#include <filesystem>

namespace ForgeSim
{
    struct PlayerPackage
    {
        std::filesystem::path startupScene;
        std::filesystem::path assetRoot;
    };

    [[nodiscard]] PlayerPackage LoadPlayerPackage(const std::filesystem::path& directory);
}
