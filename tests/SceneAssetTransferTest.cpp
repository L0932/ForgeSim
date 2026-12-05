#include "SceneAssetTransfer.hpp"
#include "SceneSaveDestination.hpp"
#include "SceneDocumentIO.hpp"
#include "SceneSerializer.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <utility>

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
            object.name = "Helmet " + std::to_string(id);
            object.modelPath = "models/Helmet/Helmet.gltf";
            MaterialDisplacement height;
            height.heightAsset = "textures/heights/height.png";
            // Disabled heights must survive transfer as well.
            object.displacement.emplace(0, height);
            scene.objects.push_back(object);
        }
        SceneObjectData cube;
        cube.id = 4; cube.name = "Cube"; cube.modelPath = std::string{BuiltinCubeReference};
        scene.objects.push_back(cube);
        scene.rendering.environmentSource = SceneEnvironmentSource::ProjectAsset;
        scene.rendering.environmentAsset = "environments/sky.hdr";
        SceneObjectData group;
        group.id = 5; group.name = "Group"; group.modelPath = std::string{EmptyGroupReference};
        auto withGroup = scene;
        withGroup.objects.push_back(group);
        {
            const auto groupedDestination = temp / "group-transfer";
            fs::create_directories(groupedDestination);
            auto grouped = StageSceneAssetTransfer(withGroup, root, groupedDestination);
            Require(grouped.Document().objects.back().modelPath == EmptyGroupReference,
                "Transferring a scene preserves groups without copying or rewriting a model reference.");
        }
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
        // Cancellation or a later load/save exception rolls back only this copy.
        Write(destination / "unrelated.txt", "keep");
        fs::path discarded;
        {
            auto staged = StageSceneAssetTransfer(scene, root, destination);
            discarded = staged.Directory();
            Require(fs::is_directory(discarded), "Transfer directory missing.");
            Require(PlanSceneAssetTransfer(staged.Document(), destination).files.size() == 5,
                "Staged scene has unresolved dependencies.");
            Require(staged.Document().objects[0].modelPath == staged.Document().objects[1].modelPath,
                "Repeated instances no longer share their copied model.");
            Require(staged.Document().objects[3].modelPath == BuiltinCubeReference, "Built-in reference was rewritten.");
            auto moved = std::move(staged);
            Require(moved.Directory() == discarded, "Move lost transfer ownership.");
        }
        Require(!fs::exists(discarded) && fs::file_size(destination / "unrelated.txt") == 4,
            "Rollback removed unrelated assets or left its transfer directory.");
        bool saveRejected = false;
        try
        {
            auto staged = StageSceneAssetTransfer(scene, root, destination);
            discarded = staged.Directory();
            throw std::runtime_error("Simulated later save failure");
        }
        catch (const std::runtime_error&) { saveRejected = true; }
        Require(saveRejected && !fs::exists(discarded), "Exception did not roll back staged files.");
        // A new project manifest also rolls back if a later scene save fails.
        {
            auto staged = StageSceneAssetTransfer(scene, root, destination);
            staged.CreateProjectManifest();
            Require(fs::exists(destination / "ForgeSim.project.json"), "Manifest not staged.");
            Write(destination / "existing.scene.json", "sentinel");
            Reject([&] { SaveSceneDocument(staged.Document(), destination / "missing/test.scene.json", destination); });
            Require(fs::file_size(destination / "existing.scene.json") == 8, "Failed save changed existing destination.");
        }
        Require(!fs::exists(destination / "ForgeSim.project.json"), "Failed save left a new manifest.");
        Require(ResolveSceneTransferDestination(destination / "new.scene.json", root).createManifest,
            "Bare external destination silently inherited the source root.");
        Require(!ResolveSceneTransferDestination(root / "test.scene.json", root).transfer,
            "Same-project save incorrectly requests transfer.");
        SceneDocument transferred;
        fs::path committed;
        {
            auto staged = StageSceneAssetTransfer(scene, root, destination);
            staged.CreateProjectManifest();
            transferred = staged.Document();
            committed = staged.Directory();
            SaveSceneDocument(transferred, destination / "saved.scene.json", destination);
            staged.Commit();
        }
        Require(fs::is_directory(committed), "Committed transfer was removed.");
        const auto savedDestination = ResolveSceneTransferDestination(destination / "other.scene.json", root);
        Require(savedDestination.transfer && !savedDestination.createManifest &&
            fs::equivalent(savedDestination.root, destination), "Saved project root was not discovered.");
        const auto persisted = LoadSceneDocument(destination / "saved.scene.json", destination);
        Require(SerializeSceneDocument(persisted) == SerializeSceneDocument(transferred),
            "Transferred scene did not round-trip through the actual writer/reader.");
        {
            auto collision = StageSceneAssetTransfer(scene, root, destination);
            Reject([&] { collision.CreateProjectManifest(); });
        }
        Require(fs::exists(destination / "ForgeSim.project.json"), "Manifest collision deleted existing project metadata.");
        {
            auto second = StageSceneAssetTransfer(scene, root, destination);
            Require(second.Directory() != committed, "Transfer reused an existing directory.");
        }
        Require(fs::is_directory(committed), "Second transfer rollback removed committed files.");
        Require(scene.objects[0].modelPath == "models/Helmet/Helmet.gltf" &&
            scene.rendering.environmentAsset == "environments/sky.hdr", "Transfer modified the source document.");
        Reject([&] { (void)StageSceneAssetTransfer(scene, root, root); });
        const auto unsafe = temp / "unsafe";
        fs::create_directory(unsafe);
        linkError.clear();
        fs::create_directory_symlink(root, unsafe / "imports", linkError);
        if (!linkError)
        {
            Reject([&] { (void)StageSceneAssetTransfer(scene, root, unsafe); });
            Require(!fs::exists(root / "scene"), "Transfer escaped destination through a folder link.");
        }
        const auto nestedProject = temp / "nested-project";
        fs::create_directories(nestedProject / "data");
        Write(nestedProject / "ForgeSim.project.json", R"({"version":1,"assetRoot":"data"})");
        const auto nestedDestination = ResolveSceneTransferDestination(nestedProject / "scene.scene.json", root);
        Require(nestedDestination.transfer && !nestedDestination.createManifest &&
            fs::equivalent(nestedDestination.root, nestedProject / "data"),
            "Destination manifest assetRoot was ignored.");
        SceneDocument empty;
        {
            auto staged = StageSceneAssetTransfer(empty, root, destination);
            Require(staged.Directory().empty(), "Asset-free scene created an unnecessary transfer directory.");
        }
        auto detached = scene;
        detached.objects.resize(1);
        detached.objects.front().detachedModel = true;
        detached.objects.front().displacement.clear();
        detached.rendering.environmentSource = SceneEnvironmentSource::None;
        detached.rendering.environmentAsset.clear();
        std::string snapshot;
        {
            auto staged = StageSceneAssetTransfer(detached, root, destination);
            snapshot = staged.Document().objects.front().modelPath;
            Require(snapshot.starts_with("models/.detached/") && staged.Directory().empty(),
                "A detached-only transfer uses the destination snapshot store without an imports folder.");
            Require(PlanSceneAssetTransfer(staged.Document(), destination).files.size() == 3,
                "Detached snapshot includes the model and dependencies.");
        }
        Require(!fs::exists(destination / snapshot), "Rollback must remove a newly transferred snapshot.");
        {
            auto staged = StageSceneAssetTransfer(detached, root, destination);
            snapshot = staged.Document().objects.front().modelPath;
            staged.Commit();
        }
        {
            auto staged = StageSceneAssetTransfer(detached, root, destination);
            Require(staged.Document().objects.front().modelPath == snapshot,
                "A later transfer must reuse the identical destination snapshot.");
        }
        Require(fs::exists(destination / snapshot), "Rollback must retain a reused snapshot.");
        // Prove relocation no longer depends on original project files.
        fs::remove_all(root);
        const auto relocated = temp / "relocated";
        fs::rename(destination, relocated);
        Require(PlanSceneAssetTransfer(LoadSceneDocument(relocated / "saved.scene.json", relocated), relocated).files.size() == 5,
            "Relocated transferred scene still depends on the original project.");
        fs::remove_all(temp); return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        std::error_code ignored; fs::remove_all(temp, ignored); return 1;
    }
}
