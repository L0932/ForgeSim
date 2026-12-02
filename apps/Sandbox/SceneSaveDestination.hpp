#pragma once
#include "SceneAssetRoot.hpp"
#include "ProjectFolder.hpp"

namespace ForgeSim::Sandbox
{
    struct SceneSaveDestination
    {
        std::filesystem::path scenePath;
        std::filesystem::path root;
        bool createManifest = false;
        bool transfer = false;
    };

    // Missing manifests outside the current project require explicit creation
    // consent; a bare save path must not silently inherit the previous root.
    [[nodiscard]] inline SceneSaveDestination ResolveSceneTransferDestination(
        const std::filesystem::path& path, const std::filesystem::path& currentRoot)
    {
        namespace fs = std::filesystem;
        if (path.empty() || path.filename().empty())
            throw std::runtime_error("Choose a scene filename.");
        const auto scene = fs::absolute(path).lexically_normal();
        const auto parent = fs::canonical(scene.parent_path());
        if (!fs::is_directory(parent)) throw std::runtime_error("Scene destination folder must exist.");
        const auto discovered = ResolveSceneSaveAssetRoot(scene, currentRoot);
        if (discovered.manifest)
            return {scene, discovered.root, false, !fs::equivalent(discovered.root, currentRoot)};
        if (IsApplicationAssetRoot(parent, currentRoot))
            return {scene, fs::canonical(currentRoot), false, false};
        return {scene, parent, true, !fs::equivalent(parent, currentRoot)};
    }
}
