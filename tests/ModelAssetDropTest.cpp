#include <ForgeSim/Editor/ModelAssetPayload.hpp>
#include "ModelAssetDrag.hpp"
#include "ModelDropPlacement.hpp"
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace fs = std::filesystem;
using namespace ForgeSim::Sandbox;
namespace
{
    void Require(bool value, const char* message)
    { if (!value) throw std::runtime_error(message); }
    struct TemporaryDirectory
    {
        fs::path path = fs::temp_directory_path() / ("ForgeSimDrop-" +
            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        TemporaryDirectory() { fs::create_directories(path); }
        ~TemporaryDirectory() { std::error_code error; fs::remove_all(path, error); }
    };
    void RequirePosition(const glm::vec3& actual, const glm::vec3& expected, const char* message)
    { Require(glm::length(actual - expected) < 1e-4f, message); }
}
int main()
{
    try
    {
        TemporaryDirectory temp;
        const auto root = fs::canonical(temp.path);
        const auto folder = root / "models";
        fs::create_directories(folder);
        const auto model = folder / fs::path{u8"stone-\u77f3.GLB"};
        std::ofstream(model) << "fixture";
        const auto payload = ForgeSim::Editor::EncodeModelAssetDrag(root, model);
        const auto resolved = ResolveModelAssetDrag(payload, root);
        Require(resolved && *resolved == fs::canonical(model), "Model payload round trip failed");
        Require(!ResolveModelAssetDrag(payload, folder), "Project switch accepted a stale drag");
        Require(!ResolveModelAssetDrag("malformed", root), "Malformed payload accepted");
        const auto bad = ForgeSim::Editor::AssetBrowserText(root) + '\0' + "../outside.glb";
        Require(!ResolveModelAssetDrag(bad, root), "Parent traversal accepted");
        Require(!ResolveModelAssetDrag(payload + '\0', root), "Extra payload fields accepted");
        const auto notes = folder / "notes.txt";
        std::ofstream(notes) << "fixture";
        Require(!ResolveModelAssetDrag(ForgeSim::Editor::EncodeModelAssetDrag(root, notes), root), "Unsupported file accepted");
        fs::remove(model);
        Require(!ResolveModelAssetDrag(payload, root), "Deleted source accepted");
        const auto outside = root.parent_path() / (root.filename().string() + "-outside.glb");
        std::ofstream(outside) << "fixture";
        std::error_code error;
        fs::create_symlink(outside, model, error);
        if (!error) Require(!ResolveModelAssetDrag(payload, root), "Source replaced by outside symlink accepted");
        else std::cout << "Symlink test skipped: " << error.message() << '\n';
        fs::remove(outside);

        const glm::vec3 camera{0, 2, 0}, forward{0, 0, -1};
        RequirePosition(ModelDropPosition({camera, {0, -1, -1}}, camera, forward),
            {0, 0, -2}, "Ground intersection incorrect");
        RequirePosition(ModelDropPosition({camera, {0, -10, -10}}, camera, forward),
            {0, 0, -2}, "Ray length affected ground position");
        RequirePosition(ModelDropPosition({camera, {0, 0, -1}}, camera, forward),
            {0, 2, -3}, "Parallel ray fallback incorrect");
        RequirePosition(ModelDropPosition({camera, {0, 1, -1}}, camera, forward),
            {0, 2, -3}, "Behind-camera intersection accepted");
        RequirePosition(ModelDropPosition({camera, {0, -0.00015f, -1}}, camera, forward),
            {0, 2, -3}, "Distant horizon placement accepted");
        RequirePosition(ModelDropPosition({camera, {0, 0, 0}}, camera, forward),
            {0, 2, -3}, "Zero direction did not fall back");
        std::cout << "Model drag payload and drop placement checks passed\n";
        return 0;
    }
    catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
