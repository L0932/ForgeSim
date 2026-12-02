#pragma once

#include <cstdint>
#include <filesystem>
#include <vector>

namespace ForgeSim::Assets
{
    struct ModelImportFile
    {
        std::filesystem::path source;
        std::filesystem::path relativePath;
    };

    struct ModelImportPlan
    {
        std::filesystem::path model;
        std::vector<ModelImportFile> files;
        std::uintmax_t sourceBytes{};
    };

    // Read-only preflight. Supports standard glTF/GLB buffer and image URIs,
    // embedded data, and dependencies beneath the selected model's directory.
    // Unsupported or missing dependencies fail before any destination is created.
    [[nodiscard]] ModelImportPlan PlanModelImport(const std::filesystem::path& model);

    // Copy into a new models/<name> directory, choosing a suffix on collision.
    // Never overwrites existing assets. Removes its new directory on failure.
    // Returns the model path relative to projectRoot. Files already in the root
    // are reused after preflight. Does not change scene state or create a project.
    [[nodiscard]] std::filesystem::path CopyModelIntoProject(
        const std::filesystem::path& model,
        const std::filesystem::path& projectRoot);
}
