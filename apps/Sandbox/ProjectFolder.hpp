#pragma once

#include "SceneAssetRoot.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>

namespace ForgeSim::Sandbox
{
    [[nodiscard]] inline bool IsApplicationAssetRoot(
        const std::filesystem::path& selected, const std::filesystem::path& bundledRoot)
    {
        namespace fs = std::filesystem;
        auto directory = fs::canonical(selected);
        const auto bundled = fs::canonical(bundledRoot);
        for (;;)
        {
            if (fs::equivalent(directory, bundled)) return true;
            const auto parent = directory.parent_path();
            if (parent == directory) return false;
            directory = parent;
        }
    }

    inline void RequireExternalAssetDestination(const std::filesystem::path& root,
        const std::filesystem::path& bundledRoot)
    {
        if (!bundledRoot.empty() && IsApplicationAssetRoot(root, bundledRoot))
            throw std::runtime_error("External images cannot be copied into the application directory. "
                "For a new scene, use Choose Project Folder in Asset Browser before adding objects or images. "
                "Existing scenes need asset transfer to change projects.");
    }

    // Explicit folder selection establishes a project; never edits an existing
    // manifest. The temporary probe checks actual writes, not permission bits.
    [[nodiscard]] inline std::filesystem::path PrepareWritableProjectFolder(
        const std::filesystem::path& selected, const std::filesystem::path& bundledRoot)
    {
        namespace fs = std::filesystem;
        const auto folder = fs::canonical(selected);
        if (!fs::is_directory(folder)) throw std::runtime_error("Choose an existing project folder.");
        const auto bundled = fs::canonical(bundledRoot);
        const auto outsideInstallation = [&](const fs::path& path)
        {
            if (IsApplicationAssetRoot(path, bundled))
                throw std::runtime_error("Choose a project folder outside the application directory.");
        };
        outsideInstallation(folder);
        const auto discovered = ResolveSceneSaveAssetRoot(folder / "Untitled.scene.json", folder);
        const auto root = discovered.root;
        outsideInstallation(root);
        fs::path probe;
        for (unsigned suffix = 0; suffix < 100; ++suffix)
        {
            const auto candidate = root / (".forgesim-project-probe-" +
                std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + "-" + std::to_string(suffix));
            if (fs::create_directory(candidate)) { probe = candidate; break; }
        }
        if (probe.empty()) throw std::runtime_error("Cannot create a writable project probe.");
        struct Cleanup
        {
            fs::path path;
            ~Cleanup() { std::error_code ignored; fs::remove_all(path, ignored); }
        } cleanup{probe};
        const auto temporary = probe / "ForgeSim.project.json";
        {
            std::ofstream output{temporary, std::ios::binary};
            output << "{\n  \"version\": 1,\n  \"assetRoot\": \".\"\n}\n";
            output.close();
            if (!output) throw std::runtime_error("Cannot write into the selected project folder.");
        }
        if (!discovered.manifest)
            fs::copy_file(temporary, root / "ForgeSim.project.json", fs::copy_options::none);
        return root;
    }
}
