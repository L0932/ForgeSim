#include "SceneAssetTransfer.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace fs = std::filesystem;
using namespace ForgeSim::Sandbox;
namespace
{
    void Require(bool valid, const char* message) { if (!valid) throw std::runtime_error(message); }
    void Write(const fs::path& file, const std::string& bytes)
    {
        fs::create_directories(file.parent_path());
        std::ofstream(file, std::ios::binary) << bytes;
    }
    template<class F> void Reject(F action)
    {
        bool rejected = false;
        try { action(); } catch (const std::exception&) { rejected = true; }
        Require(rejected, "Expected invalid transfer preflight to fail.");
    }
}
int main()
{
    const auto temp = fs::temp_directory_path() / ("ForgeSimSceneTransfer-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    try
    {
        const auto root = temp / "source";
        const auto destination = temp / "destination";
        fs::create_directories(destination);
        const std::string model = R"({"asset":{"version":"2.0"},"buffers":[{"uri":"mesh.bin","byteLength":4}],"images":[{"uri":"textures/color%20map.png"}]})";
        Write(root / "models/Helmet/Helmet.gltf", model);
        Write(root / "models/Helmet/mesh.bin", "mesh");
        Write(root / "models/Helmet/textures/color map.png", "color");
        Write(root / "environments/sky.hdr", "sky");
        Write(root / "textures/heights/height.png", "height");
        SceneDocument scene;
        for (std::uint64_t id = 1; id <= 3; ++id)
        {
            SceneObjectData object;
            object.id = id;
            object.modelPath = "models/Helmet/Helmet.gltf";
            MaterialDisplacement height;
            height.heightAsset = "textures/heights/height.png";
            // Disabled heights must survive transfer as well.
            object.displacement.emplace(0, height);
            scene.objects.push_back(object);
        }
        SceneObjectData cube;
        cube.id = 4; cube.modelPath = std::string{BuiltinCubeReference};
        scene.objects.push_back(cube);
        scene.rendering.environmentSource = SceneEnvironmentSource::ProjectAsset;
        scene.rendering.environmentAsset = "environments/sky.hdr";
        const auto plan = PlanSceneAssetTransfer(scene, root);
        Require(plan.modelCount == 1 && plan.files.size() == 5, "Instances or shared height images were duplicated.");
        Require(plan.sourceBytes == model.size() + 4 + 5 + 3 + 6, "Incorrect transfer byte summary.");
        Require(plan.files[2].relativePath == fs::path{"models/Helmet/textures/color map.png"}, "URI decoding lost texture layout.");
        Require(fs::is_empty(destination), "Preflight wrote destination files.");
        Require(scene.objects.size() == 4 && scene.objects[0].id == 1 &&
            !scene.objects[0].displacement.find(0)->second.enabled,
            "Preflight mutated authored scene state.");
        auto bundled = scene;
        bundled.rendering.environmentSource = SceneEnvironmentSource::BundledSky;
        Require(PlanSceneAssetTransfer(bundled, root).files.size() == 4, "Bundled sky was collected as a project image.");
        auto missing = scene;
        missing.rendering.environmentAsset = "missing.hdr";
        Reject([&] { (void)PlanSceneAssetTransfer(missing, root); });
        missing = scene;
        missing.objects[0].displacement.find(0)->second.heightAsset = "../outside.png";
        Reject([&] { (void)PlanSceneAssetTransfer(missing, root); });
        fs::remove(root / "models/Helmet/mesh.bin");
        Reject([&] { (void)PlanSceneAssetTransfer(scene, root); });
        Write(root / "models/Helmet/mesh.bin", "mesh");
        Write(temp / "outside.png", "outside");
        std::error_code linkError;
        fs::create_symlink(temp / "outside.png", root / "escape.png", linkError);
        if (!linkError)
        {
            missing = scene;
            missing.rendering.environmentAsset = "escape.png";
            Reject([&] { (void)PlanSceneAssetTransfer(missing, root); });
        }
        else std::cout << "Source symlink test skipped: " << linkError.message() << '\n';
        Require(fs::is_empty(destination), "Failed preflight modified destination.");
        fs::remove_all(temp); return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        std::error_code ignored; fs::remove_all(temp, ignored); return 1;
    }
}
