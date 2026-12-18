#include "PlayerExport.hpp"
#include "PlayerPackage.hpp"
#include "SceneDocumentIO.hpp"
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

namespace fs = std::filesystem;
using namespace ForgeSim::Sandbox;

namespace
{
    void Require(bool test, const char* message)
    {
        if (!test) throw std::runtime_error(message);
    }

    void Write(const fs::path& path, const std::string& data)
    {
        fs::create_directories(path.parent_path());
        std::ofstream(path, std::ios::binary) << data;
    }
}

int main(int argc, char** argv)
{
    try
    {
        Require(argc == 2 || argc == 3, "Expected Sandbox directory and optional demo destination");
        const fs::path app = argv[1];
        const auto sample = app / "assets/scenes/DirectionalShadowTest.forgesim.json";
        if (argc == 3)
        {
            std::cout << ExportWindowsPlayer(sample, app, argv[2], app) << '\n';
            return 0;
        }
        const auto temp = fs::current_path() / ("Export-" +
            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        Require(fs::create_directory(temp), "Could not reserve temporary folder");
        const auto demo = ExportWindowsPlayer(sample, app, temp, app);
        for (const auto* file : {"ForgeSimPlayer.exe", "assets/shaders/Object.frag",
            "assets/environments/studio_small_01_4k.hdr", "content/assets/models/ShadowTestCube.gltf",
            "THIRD_PARTY_NOTICES.md", "notices/glfw/LICENSE.md", "README.txt"})
            Require(fs::is_regular_file(demo / file), file);

        const auto root = temp / "Project";
        const auto scene = root / "test.scene.json";
        const auto model = root / "models/sample.gltf";
        Write(model, R"({"asset":{"version":"2.0"},"buffers":[{"uri":"mesh.bin","byteLength":4}],"images":[{"uri":"tex/a%20b.png"}]})");
        Write(root / "models/mesh.bin", "mesh");
        Write(root / "models/tex/a b.png", "texture");
        Write(root / "models/private.txt", "unrelated");
        Write(root / "sky.hdr", "sky");
        Write(root / "height.png", "height");
        Write(root / "ATTRIBUTION.md", "credits");
        SceneDocument doc;
        doc.rendering.environmentSource = SceneEnvironmentSource::ProjectAsset;
        doc.rendering.environmentAsset = "sky.hdr";
        auto& object = doc.objects.emplace_back();
        object.id = 1;
        object.name = "Object";
        object.modelPath = "models/sample.gltf";
        object.displacement[0].heightAsset = "height.png";
        SaveSceneDocument(doc, scene, root);
        const auto output = ExportWindowsPlayer(scene, root, temp, app);
        Require(output != demo, "Overwrote existing package");
        const auto package = ForgeSim::LoadPlayerPackage(output);
        (void)LoadSceneDocument(package.startupScene, package.assetRoot);
        for (const auto* file : {"models/mesh.bin", "models/tex/a b.png", "height.png", "sky.hdr"})
            Require(fs::is_regular_file(package.assetRoot / file), file);
        Require(!fs::exists(package.assetRoot / "models/private.txt"), "Copied unrelated file");
        Require(fs::exists(output / "ATTRIBUTION.md"), "Missing credits");

        const auto reject = [&](const fs::path& runtime, const std::string& expected)
        {
            try { (void)ExportWindowsPlayer(scene, root, temp, runtime); }
            catch (const std::exception& error)
            {
                if (std::string(error.what()).find(expected) != std::string::npos) return;
                throw;
            }
            throw std::runtime_error("Expected failure for " + expected);
        };
        Write(temp / "broken/PlayerRuntime/runtime-files.txt", "missing.dll\n");
        reject(temp / "broken", "missing.dll");
        fs::remove(root / "models/mesh.bin");
        reject(app, "mesh.bin");
        Write(model, R"({"asset":{"version":"2.0"},"images":[{"uri":"../external.png"}]})");
        reject(app, "../external.png");
        Require(fs::is_regular_file(scene) && fs::is_regular_file(demo / "ForgeSimPlayer.exe"),
            "Failed build damaged source or prior package");
        for (const auto& entry : fs::directory_iterator(temp))
            Require(!entry.path().filename().string().starts_with(".ForgeSim-build-"), "Leaked staging folder");
        fs::remove_all(temp);
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
