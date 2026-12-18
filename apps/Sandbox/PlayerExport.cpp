#include "PlayerExport.hpp"
#include "PlayerPackage.hpp"
#include "SceneAssetPath.hpp"
#include "SceneAssetTransfer.hpp"
#include "SceneDocumentIO.hpp"
#include "SceneEnvironment.hpp"

#include <chrono>
#include <fstream>
#include <stdexcept>
#include <string>
#include <thread>

namespace ForgeSim::Sandbox
{
    namespace
    {
        namespace fs = std::filesystem;

        void Write(const fs::path& file, const char* text)
        {
            std::ofstream output(file);
            output << text;
            output.close();
            if (!output) throw std::runtime_error("Could not write " + file.string());
        }

        void Copy(const fs::path& source, const fs::path& target)
        {
            fs::create_directories(target.parent_path());
            fs::copy_file(source, target);
        }
    }

    fs::path ExportWindowsPlayer(const fs::path& scene, const fs::path& assetRoot,
        const fs::path& destination, const fs::path& application)
    {
        const auto document = LoadSceneDocument(scene, assetRoot);
        const auto plan = PlanSceneAssetTransfer(document, assetRoot);
        const auto runtime = application / "PlayerRuntime";
        const auto manifest = runtime / "runtime-files.txt";
        std::ifstream input(manifest);
        if (!input) throw std::runtime_error("Missing player runtime list: " + manifest.string());

        const auto parent = fs::canonical(destination);
        auto result = parent / "Windows-x64";
        for (unsigned i = 2; fs::exists(result); ++i)
            result = parent / ("Windows-x64-" + std::to_string(i));
        const auto staging = parent / (".ForgeSim-build-" +
            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        if (!fs::create_directory(staging))
            throw std::runtime_error("Cannot create staging folder: " + staging.string());
        try
        {
            std::string name;
            while (std::getline(input, name))
            {
                if (!IsValidSceneAssetPath(name))
                    throw std::runtime_error("Invalid player runtime entry: " + name);
                Copy(runtime / name, staging / name);
            }
            if (!input.eof() || !fs::is_regular_file(staging / "ForgeSimPlayer.exe"))
                throw std::runtime_error("Incomplete player runtime list: " + manifest.string());

            const auto environments = fs::path("assets") / "environments";
            const auto& settings = document.rendering;
            if (settings.environmentSource != SceneEnvironmentSource::ProjectAsset)
                if (const auto hdr = ResolveSceneEnvironment(settings, assetRoot, application / environments))
                    Copy(*hdr, staging / environments / hdr->filename());

            // Separate authored paths from the executable, shaders and notices.
            fs::create_directory(staging / "content");
            for (const auto& file : plan.files)
                Copy(file.source, staging / "content" / file.relativePath);
            Copy(scene, staging / "startup.scene.json");
            const auto attribution = assetRoot / "ATTRIBUTION.md";
            if (fs::exists(attribution))
            {
                if (!fs::is_regular_file(attribution) ||
                    !fs::equivalent(fs::canonical(attribution).parent_path(), assetRoot))
                    throw std::runtime_error("Expected project credits inside the asset root: " + attribution.string());
                Copy(attribution, staging / "ATTRIBUTION.md");
            }
            Write(staging / "ForgeSimPlayer.json",
                R"({"version":1,"startupScene":"startup.scene.json","assetRoot":"content"})");
            Write(staging / "README.txt",
                "Double-click ForgeSimPlayer.exe. Keep this folder together.\n"
                "WASD moves, hold right mouse to look, scroll for speed, left Ctrl slows.\n"
                "Close the window to exit. See THIRD_PARTY_NOTICES.md and any ATTRIBUTION.md.\n");

            const auto package = LoadPlayerPackage(staging);
            const auto saved = LoadSceneDocument(package.startupScene, package.assetRoot);
            (void)PlanSceneAssetTransfer(saved, package.assetRoot);
            (void)ResolveSceneEnvironment(saved.rendering, package.assetRoot, staging / environments);
            // Windows scanners can briefly hold newly copied executables open.
            // Retry only access/sharing errors, never replace another build.
            for (int attempt = 0; ; ++attempt)
            {
                if (fs::exists(result))
                    throw std::runtime_error("Build folder already exists: " + result.string());
                std::error_code error;
                fs::rename(staging, result, error);
                if (!error) break;
                if (attempt >= 10 || (error != std::errc::permission_denied &&
                    error != std::errc::device_or_resource_busy))
                    throw fs::filesystem_error("Cannot publish build", staging, result, error);
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
            }
        }
        catch (...)
        {
            std::error_code ignored;
            fs::remove_all(staging, ignored);
            throw;
        }
        return result;
    }
}
