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

    // A private copy of the active scene and its transferred files. Unless
    // Commit is called after saving succeeds, destruction removes newly created
    // transfer files. Moving transfers cleanup ownership exactly once.
    class StagedSceneAssetTransfer final
    {
    public:
        ~StagedSceneAssetTransfer();
        StagedSceneAssetTransfer(const StagedSceneAssetTransfer&) = delete;
        StagedSceneAssetTransfer& operator=(const StagedSceneAssetTransfer&) = delete;
        StagedSceneAssetTransfer(StagedSceneAssetTransfer&& other) noexcept;
        StagedSceneAssetTransfer& operator=(StagedSceneAssetTransfer&&) = delete;

        [[nodiscard]] const SceneDocument& Document() const noexcept { return m_Document; }
        [[nodiscard]] const std::filesystem::path& DestinationRoot() const noexcept { return m_Root; }
        [[nodiscard]] const std::filesystem::path& Directory() const noexcept { return m_Directory; }
        // Persist copied assets only after the caller successfully saves and
        // commits the replacement session. This never modifies the source.
        void Commit() noexcept { m_OwnsDirectory = false; m_OwnsManifest = false; m_NewSnapshots.clear(); }
        // Explicitly confirmed creation only. Never overwrites a manifest.
        void CreateProjectManifest();

    private:
        StagedSceneAssetTransfer(SceneDocument document, std::filesystem::path destinationRoot);
        friend StagedSceneAssetTransfer StageSceneAssetTransfer(const SceneDocument&,
            const std::filesystem::path&, const std::filesystem::path&);
        SceneDocument m_Document;
        std::filesystem::path m_Root;
        std::filesystem::path m_Directory;
        bool m_OwnsDirectory = false;
        std::vector<std::filesystem::path> m_NewSnapshots;
        std::filesystem::path m_Manifest;
        bool m_OwnsManifest = false;
    };

    // Stages detached models in the destination snapshot store and other
    // dependencies in a fresh imports/scene[-N] directory as needed.
    // Rewrites project asset references; model-internal bytes/URIs remain unchanged.
    // No scene file, manifest, renderer, or editor history is modified here.
    [[nodiscard]] StagedSceneAssetTransfer StageSceneAssetTransfer(
        const SceneDocument& document, const std::filesystem::path& sourceRoot,
        const std::filesystem::path& destinationRoot);

    // Read-only preflight for cross-project Save As. Includes disabled external
    // height settings because enabling them later must still work. Built-in
    // geometry and bundled environment options need no project file copies.
    // Reports missing/unsupported dependencies before any transfer can begin.
    [[nodiscard]] SceneAssetTransferPlan PlanSceneAssetTransfer(
        const SceneDocument& document, const std::filesystem::path& sourceRoot);
}
