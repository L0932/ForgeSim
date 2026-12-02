#include "ProjectFolder.hpp"
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace fs = std::filesystem;
using namespace ForgeSim::Sandbox;
namespace
{
    void Require(bool valid, const char* message) { if (!valid) throw std::runtime_error(message); }
    template<class F> void Reject(F action)
    {
        bool rejected = false;
        try { action(); } catch (const std::exception&) { rejected = true; }
        Require(rejected, "Expected project selection rejection.");
    }
}
int main()
{
    const auto temp = fs::temp_directory_path() / ("ForgeSimProject-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    try
    {
        const auto bundled = temp / "application";
        const auto project = temp / "project";
        fs::create_directories(bundled / "assets");
        fs::create_directories(project);
        Reject([&] { (void)PrepareWritableProjectFolder(bundled, bundled); });
        Reject([&] { (void)PrepareWritableProjectFolder(bundled / "assets", bundled); });
        Require(!fs::exists(bundled / "ForgeSim.project.json"), "Bundled root was modified.");
        Require(PrepareWritableProjectFolder(project, bundled) == fs::canonical(project), "Wrong project root.");
        Require(fs::exists(project / "ForgeSim.project.json"), "New project manifest missing.");
        Require(ResolveSceneSaveAssetRoot(project / "scenes/Test.scene.json", bundled).root == fs::canonical(project), "Save discovery lost chosen project.");
        const auto before = fs::file_size(project / "ForgeSim.project.json");
        fs::create_directory(project / "nested");
        Require(PrepareWritableProjectFolder(project / "nested", bundled) == fs::canonical(project), "Nested selection must honor existing manifest.");
        Require(!fs::exists(project / "nested/ForgeSim.project.json"), "Nested project was created silently.");
        Require(fs::file_size(project / "ForgeSim.project.json") == before, "Existing manifest changed.");
        fs::create_directories(project / "data");
        std::ofstream(project / "ForgeSim.project.json") << R"({"version":1,"assetRoot":"data"})";
        Require(PrepareWritableProjectFolder(project, bundled) == fs::canonical(project / "data"), "Manifest assetRoot ignored.");
        Require(fs::is_empty(project / "data"), "Probe files left behind.");
        std::ofstream(project / "ForgeSim.project.json") << "broken";
        Reject([&] { (void)PrepareWritableProjectFolder(project, bundled); });
        Require(fs::file_size(project / "ForgeSim.project.json") == 6, "Broken manifest was overwritten.");
        fs::remove_all(temp); return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        std::error_code ignored; fs::remove_all(temp, ignored); return 1;
    }
}
