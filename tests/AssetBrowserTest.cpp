#include "AssetBrowser.hpp"
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace fs = std::filesystem;
using namespace ForgeSim::Sandbox;
namespace
{
    void Require(bool value, const char* message)
    {
        if (!value) throw std::runtime_error(message);
    }
    struct TemporaryDirectory
    {
        fs::path path = fs::temp_directory_path() / ("ForgeSimBrowser-" +
            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        TemporaryDirectory() { fs::create_directories(path); }
        ~TemporaryDirectory() { std::error_code error; fs::remove_all(path, error); }
    };
}
int main()
{
    try
    {
        TemporaryDirectory temp;
        const auto root = temp.path / "project";
        const auto outside = temp.path / "project-other";
        fs::create_directories(root / "models" / "nested");
        fs::create_directories(outside);
        std::ofstream(root / "model.GLB") << "fixture";
        std::ofstream(root / "scene.gltf") << "fixture";
        std::ofstream(root / "notes.txt") << "fixture";
        std::ofstream(root / fs::path{u8"stone-\u77f3.glb"}) << "fixture";
        AssetBrowser browser;
        browser.SetRoot({});
        Require(!browser.Error().empty(), "Empty asset root not reported");
        browser.SetRoot(root);
        Require(browser.Error().empty(), "Valid root rejected");
        const auto& listing = browser.Listing(browser.Root());
        Require(listing.entries.size() == 5, "Directory listing incomplete");
        Require(listing.entries.front().directory, "Directories must sort first");
        Require(std::count_if(listing.entries.begin(), listing.entries.end(),
            [](const auto& e) { return e.model; }) == 3, "Model extension/UTF-8 classification failed");
        std::ofstream(root / "texture.PNG") << "fixture";
        browser.Refresh();
        const auto& withImage = browser.Listing(browser.Root());
        Require(std::count_if(withImage.entries.begin(), withImage.entries.end(),
            [](const auto& e) { return e.image && !e.model && !e.directory; }) == 1,
            "Image classification failed");
        fs::remove(root / "texture.PNG");
        browser.Refresh();
        static_cast<void>(browser.Listing(browser.Root()));
        Require(!browser.Contains(outside), "Sibling prefix escaped root");
        Require(!browser.Navigate(root / ".." / "project-other"), "Parent traversal escaped root");
        Require(browser.Navigate(root / "models" / "nested"), "Nested navigation failed");
        Require(browser.Navigate(browser.Current().parent_path()), "Parent navigation failed");
        std::ofstream(root / "new.glb") << "fixture";
        Require(browser.Listing(browser.Root()).entries.size() == 5, "Snapshot changed without refresh");
        browser.Refresh();
        Require(browser.Current() == fs::canonical(root / "models"), "Refresh lost valid location");
        Require(browser.Listing(browser.Root()).entries.size() == 6, "Refresh missed new file");
        fs::remove_all(root / "models");
        browser.Refresh();
        Require(browser.Current() == browser.Root(), "Removed folder did not recover to root");
        std::error_code linkError;
        fs::create_directory_symlink(outside, root / "external", linkError);
        if (!linkError)
        {
            browser.Refresh();
            Require(!browser.Contains(root / "external"), "External symlink escaped root");
            Require(!browser.Navigate(root / "external"), "External symlink navigation accepted");
        }
        else std::cout << "Symlink check skipped: " << linkError.message() << '\n';
        browser.SetRoot(outside);
        Require(browser.Current() == fs::canonical(outside), "Project switch retained old location");
        Require(browser.Listing(browser.Root()).entries.empty(), "Project switch retained old listing");
        fs::remove_all(outside);
        browser.Refresh();
        Require(browser.Root().empty() && !browser.Error().empty(), "Missing root not reported");
        fs::create_directories(outside);
        browser.Refresh();
        Require(!browser.Root().empty() && browser.Error().empty(), "Unavailable root did not recover");
        Require(!browser.Navigate(outside / "missing"), "Missing folder accepted");
        Require(!browser.Listing(outside / "missing").error.empty(), "Missing listing error hidden");
        std::cout << "Asset Browser filesystem checks passed\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
