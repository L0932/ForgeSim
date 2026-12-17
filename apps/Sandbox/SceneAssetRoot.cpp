#include "SceneAssetRoot.hpp"
#include "SceneAssetPath.hpp"

#include <nlohmann/json.hpp>

#include <chrono>
#include <cstdint>
#include <fstream>
#include <stdexcept>
#include <string>

namespace ForgeSim::Sandbox
{
    namespace
    {
        constexpr int ProjectManifestSchemaVersion = 1;

        namespace fs = std::filesystem;

        fs::path RecoveryRecordPath(const fs::path& directory, const std::string& scene)
        {
            // Use a stable filename across runs. The record also stores the
            // full scene path, which is checked before trusting the root.
            std::uint64_t hash = 14695981039346656037ull;
            for (const auto byte : scene)
            {
                hash ^= static_cast<unsigned char>(byte);
                hash *= 1099511628211ull;
            }
            return directory / (std::to_string(hash) + ".json");
        }

        std::string PathText(const fs::path& path)
        {
            const auto text = path.generic_u8string();
            return {text.begin(), text.end()};
        }

        fs::path ExistingDirectory(const fs::path& path)
        {
            const auto result = fs::canonical(path);
            if (!fs::is_directory(result))
                throw std::runtime_error("Asset root must be an existing directory: " + path.string());
            return result;
        }

        fs::path ReadManifestRoot(const fs::path& manifest)
        {
            try
            {
                std::ifstream input(manifest, std::ios::binary);
                if (!input) throw std::runtime_error("Cannot read project manifest.");
                const auto json = nlohmann::json::parse(input);
                if (input.bad()) throw std::runtime_error("Cannot finish reading project manifest.");
                if (!json.is_object() || !json.contains("version") ||
                    !json.at("version").is_number_integer() || json.at("version") != ProjectManifestSchemaVersion)
                    throw std::runtime_error("Expected project manifest version " +
                        std::to_string(ProjectManifestSchemaVersion) + ".");
                if (!json.contains("assetRoot") || !json.at("assetRoot").is_string())
                    throw std::runtime_error("assetRoot must be a relative folder path or '.'.");
                const auto text = json.at("assetRoot").get<std::string>();
                if (text != "." && !IsValidSceneAssetPath(text))
                    throw std::runtime_error("assetRoot must be '.' or a portable relative path without '..'.");
                const fs::path relative{std::u8string{text.begin(), text.end()}};
                return ExistingDirectory(manifest.parent_path() / relative);
            }
            catch (const std::exception& error)
            {
                throw std::runtime_error("Invalid project manifest '" + manifest.string() + "': " + error.what());
            }
        }
    }

    SceneAssetRoot ResolveSceneAssetRoot(
        const std::filesystem::path& scenePath,
        const std::optional<std::filesystem::path>& explicitRoot,
        const std::filesystem::path& legacyRoot)
    {
        const auto scene = fs::canonical(scenePath);
        if (!fs::is_regular_file(scene))
            throw std::runtime_error("Scene must be an existing regular file: " + scenePath.string());
        if (explicitRoot)
            return {ExistingDirectory(*explicitRoot), SceneAssetRootSource::ExplicitOverride, std::nullopt};

        return ResolveSceneSaveAssetRoot(scene, legacyRoot);
    }
    SceneAssetRoot ResolveSceneSaveAssetRoot(
        const std::filesystem::path& scenePath,
        const std::filesystem::path& legacyRoot)
    {
        if (scenePath.empty() || scenePath.filename().empty())
            throw std::invalid_argument("Save destination must name a scene file.");
        auto directory = fs::weakly_canonical(fs::absolute(scenePath)).parent_path();
        for (;;)
        {
            const auto manifest = directory / "ForgeSim.project.json";
            // symlink_status also detects broken links, which are invalid
            // manifests rather than a reason to adopt an unrelated parent.
            if (fs::exists(fs::symlink_status(manifest)))
                return {ReadManifestRoot(manifest), SceneAssetRootSource::ProjectManifest, manifest};
            const auto parent = directory.parent_path();
            if (parent == directory) break;
            directory = parent;
        }
        return {ExistingDirectory(legacyRoot), SceneAssetRootSource::LegacyFallback, std::nullopt};
    }

    std::optional<fs::path> ReadRecoveredSceneRoot(
        const fs::path& settingsDirectory, const fs::path& scenePath) noexcept
    {
        try
        {
            const auto scene = PathText(fs::canonical(scenePath));
            std::ifstream input(RecoveryRecordPath(settingsDirectory / "scene-roots", scene));
            if (!input) return std::nullopt;
            const auto record = nlohmann::json::parse(input);
            if (record.at("version") != 1 || record.at("scene") != scene)
                return std::nullopt;
            const auto root = record.at("root").get<std::string>();
            const fs::path path{std::u8string{root.begin(), root.end()}};
            if (path.is_absolute()) return ExistingDirectory(path);
        }
        catch (const std::exception&) { /* Ignore stale or unreadable preferences. */ }
        return std::nullopt;
    }

    bool SaveRecoveredSceneRoot(const fs::path& settingsDirectory,
        const fs::path& scenePath, const fs::path& root) noexcept
    {
        fs::path temporaryDirectory;
        try
        {
            const auto scene = PathText(fs::canonical(scenePath));
            const auto record = nlohmann::json{
                {"version", 1}, {"scene", scene}, {"root", PathText(ExistingDirectory(root))}
            }.dump(2);
            const auto directory = settingsDirectory / "scene-roots";
            fs::create_directories(directory);
            const auto destination = RecoveryRecordPath(directory, scene);
            const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
            const auto candidate = directory / (".write-" + std::to_string(stamp));
            if (!fs::create_directory(candidate)) return false;
            temporaryDirectory = candidate;
            const auto temporaryFile = temporaryDirectory / "record.json";
            std::ofstream output(temporaryFile, std::ios::binary);
            output << record << '\n';
            output.close();
            if (!output) throw std::runtime_error("Cannot write recovered root.");
            fs::rename(temporaryFile, destination);
            std::error_code ignored;
            fs::remove(temporaryDirectory, ignored);
            return true;
        }
        catch (const std::exception&)
        {
            std::error_code ignored;
            if (!temporaryDirectory.empty()) fs::remove_all(temporaryDirectory, ignored);
            return false;
        }
    }
}
