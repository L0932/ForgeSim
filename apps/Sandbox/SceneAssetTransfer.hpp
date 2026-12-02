#pragma once

#include "SceneDocument.hpp"

#include <cstdint>
#include <filesystem>
#include <vector>

namespace ForgeSim::Sandbox
{
    struct SceneTransferFile
    {
        std::filesystem::path source;
        // Location relative to the source project; not a URI-encoded filename.
        std::filesystem::path relativePath;
        std::uintmax_t bytes{};
    };

    struct SceneAssetTransferPlan
    {
        std::filesystem::path sourceRoot;
        std::vector<SceneTransferFile> files;
        std::size_t modelCount{};
        std::uintmax_t sourceBytes{};
    };

    // Read-only preflight for cross-project Save As. Includes disabled external
    // height settings because enabling them later must still work. Built-in
    // geometry and bundled environment options need no project file copies.
    // Reports missing/unsupported dependencies before any transfer can begin.
    [[nodiscard]] SceneAssetTransferPlan PlanSceneAssetTransfer(
        const SceneDocument& document, const std::filesystem::path& sourceRoot);
}
