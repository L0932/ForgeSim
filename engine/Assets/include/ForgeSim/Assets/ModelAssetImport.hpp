#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string_view>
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

    enum class ModelCopyMode { ReuseProjectAsset, IndependentCopy, DetachedSnapshot };

    [[nodiscard]] ModelAssetCopy CopyModelAssets(
        const std::filesystem::path& model,
        const std::filesystem::path& projectRoot,
        ModelCopyMode mode = ModelCopyMode::ReuseProjectAsset);

    struct ModelSubtreeNode
    {
        std::size_t index;
        std::array<float, 16> transform;
    };

    // Export a static subtree with its visible nodes and model-local transforms.
    // The root transform may include its former ancestors.
    [[nodiscard]] ModelAssetCopy SaveModelSubtree(
        const std::filesystem::path& model, const std::filesystem::path& projectRoot,
        std::size_t rootNode, std::span<const ModelSubtreeNode> visibleNodes, std::string_view name);

    // Copy into a new models/<name> directory, choosing a suffix on collision.
    // Never overwrites existing assets. Removes its new directory on failure.
    // Returns the model path relative to projectRoot. Files already in the root
    // are reused after preflight. Does not change scene state or create a project.
    [[nodiscard]] std::filesystem::path CopyModelIntoProject(
        const std::filesystem::path& model,
        const std::filesystem::path& projectRoot);
}
