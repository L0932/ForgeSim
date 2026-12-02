#include "ProjectFolder.hpp"
#include "EnvironmentImageImport.hpp"
#include "ImportHeightImage.hpp"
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
        // Copy policy runs before creating any destination image folders.
        const auto external = temp / "external.hdr";
        std::ofstream(external) << "source";
        const auto height = temp / "height.png";
        std::ofstream(height) << "height";
        bool applied = false;
        const auto apply = [&](const std::string&) { applied = true; };
        Reject([&] { ImportEnvironmentImage(external, bundled, apply, bundled); });
        Reject([&] { ImportHeightImage(height, bundled, apply, bundled); });
        Require(!applied && !fs::exists(bundled / "environments") && !fs::exists(bundled / "textures"),
            "Rejected import changed the scene or wrote into installation.");
        Reject([&] { ImportHeightImage(height, bundled / "assets", apply, bundled); });
        Require(!fs::exists(bundled / "assets/textures"), "Nested installation root was modified.");
        std::ofstream(bundled / "existing.hdr") << "bundled";
        ImportEnvironmentImage(bundled / "existing.hdr", bundled, apply, bundled);
        Require(applied, "Existing bundled images should remain usable without copying.");
        const auto custom = temp / "custom";
        fs::create_directory(custom);
        std::string environmentReference;
        ImportEnvironmentImage(external, custom, [&](const std::string& path) { environmentReference = path; }, bundled);
        Require(environmentReference == "environments/external.hdr" && fs::exists(custom / environmentReference),
            "Custom HDR import did not return a portable reference.");
        std::string heightReference;
        ImportHeightImage(height, custom, [&](const std::string& path) { heightReference = path; }, bundled);
        Require(heightReference == "textures/heights/height.png" && fs::exists(custom / heightReference),
            "Custom height import did not return a portable reference.");
        Reject([&] { ImportEnvironmentImage(external, custom, [&](const std::string&) {
            throw std::runtime_error("Load failed"); }, bundled); });
        Require(fs::exists(custom / environmentReference) && !fs::exists(custom / "environments/external_1.hdr"),
            "Failed HDR load removed an existing asset or retained the failed copy.");
        Reject([&] { ImportHeightImage(height, custom, [&](const std::string&) {
            throw std::runtime_error("Load failed"); }, bundled); });
        Require(fs::exists(custom / heightReference) && !fs::exists(custom / "textures/heights/height_1.png"),
            "Failed height import removed an existing asset or retained the failed copy.");
        const auto linked = temp / "linked-project";
        fs::create_directory(linked);
        std::error_code linkError;
        fs::create_directory_symlink(bundled, linked / "textures", linkError);
        if (!linkError)
        {
            Reject([&] { ImportHeightImage(height, linked, apply, bundled); });
            Require(!fs::exists(bundled / "heights"), "Height destination link wrote into installation.");
        }
        else std::cout << "Height destination link case skipped: " << linkError.message() << '\n';
        linkError.clear();
        fs::create_directory_symlink(bundled, linked / "environments", linkError);
        if (!linkError)
        {
            Reject([&] { ImportEnvironmentImage(external, linked, apply, bundled); });
            Require(!fs::exists(bundled / "external.hdr"), "HDR destination link wrote into installation.");
        }
        fs::remove_all(temp); return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        std::error_code ignored; fs::remove_all(temp, ignored); return 1;
    }
}
