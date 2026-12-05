#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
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

    struct ModelAssetCopy
    {
        std::filesystem::path relativeModel;
        // Present only for a fresh copy owned by this operation. Callers may
        // remove this directory if loading fails before committing scene state.
        std::optional<std::filesystem::path> createdDirectory;
    };

    enum class ModelCopyMode { ReuseProjectAsset, IndependentCopy };

    [[nodiscard]] ModelAssetCopy CopyModelAssets(
        const std::filesystem::path& model,
        const std::filesystem::path& projectRoot,
        ModelCopyMode mode = ModelCopyMode::ReuseProjectAsset);

    // Edit a newly staged private copy. Retains node and material indices,
    // removing only the selected subtree's connection to the active scene.
    void RemoveModelNodeFromCopy(const std::filesystem::path& model, std::size_t node,
        std::optional<std::size_t> parent, std::span<const std::size_t> activeRoots);

    // Copy into a new models/<name> directory, choosing a suffix on collision.
    // Never overwrites existing assets. Removes its new directory on failure.
    // Returns the model path relative to projectRoot. Files already in the root
    // are reused after preflight. Does not change scene state or create a project.
    [[nodiscard]] std::filesystem::path CopyModelIntoProject(
        const std::filesystem::path& model,
        const std::filesystem::path& projectRoot);
}
