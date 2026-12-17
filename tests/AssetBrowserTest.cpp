#include <ForgeSim/Editor/AssetBrowser.hpp>
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace fs = std::filesystem;
using namespace ForgeSim::Editor;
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
    void TestSearch()
    {
        TemporaryDirectory temp;
        const auto root = temp.path / "project";
        const auto outside = temp.path / "outside";
        fs::create_directories(root / "models" / "nested");
        fs::create_directories(outside);
        std::ofstream(root / "Helmet.GLB") << "fixture";
        std::ofstream(root / "models" / "nested" / "helmet.gltf") << "fixture";
        std::ofstream(root / "models" / fs::path{u8"stone-石.png"}) << "fixture";
        std::ofstream(outside / "helmet-external.glb") << "fixture";
        AssetBrowser browser;
        browser.SetRoot(root);
        const auto& matches = browser.Search("HELMET");
        Require(matches.entries.size() == 2, "Search must ignore ASCII case and include nested files");
        Require(matches.entries[1].name == "models/nested/helmet.gltf" && matches.entries[1].model,
            "Search must retain relative path labels and model classification");
        Require(browser.Search(".gltf").entries.size() == 1, "Extension search failed");
        Require(browser.Search("models").entries.size() == 1 && browser.Search("models").entries[0].directory,
            "Matching folder must remain navigable");
        const auto utf8 = AssetBrowserText(fs::path{u8"石"});
        Require(browser.Search(utf8).entries.size() == 1 && browser.Search(utf8).entries[0].image,
            "UTF-8 substring or image classification was lost");
        Require(browser.Search("missing").entries.empty(), "No-match query returned entries");
        Require(browser.Search("").entries.size() == 2, "Clearing search must restore the current folder listing");
        static_cast<void>(browser.Search("helmet"));
        std::ofstream(root / "helmet-new.glb") << "fixture";
        Require(browser.Search("helmet").entries.size() == 2, "Search must use cached snapshots until Refresh");
        browser.Refresh();
        Require(browser.Search("helmet").entries.size() == 3, "Refresh did not invalidate search");
        Require(browser.Navigate(root / "models"), "Search scope navigation failed");
        Require(browser.Search("helmet").entries.size() == 1, "Search escaped the current folder scope");
        Require(browser.Navigate(root), "Return to search root failed");
        std::error_code error;
        fs::create_directory_symlink(outside, root / "external", error);
        if (!error)
        {
            fs::create_directory_symlink(root, root / "models" / "loop", error);
            browser.Refresh();
            Require(browser.Search("helmet").entries.size() == 3,
                "Search followed an external link or recursed through a cycle");
        }
        browser.SetRoot(outside);
        Require(browser.Search("helmet").entries.size() == 1 &&
            browser.Search("helmet").entries[0].name == "helmet-external.glb",
            "Project switch retained stale search results");
    }
    void TestTypeFilters()
    {
        TemporaryDirectory temp;
        fs::create_directories(temp.path / "nested");
        for (const auto* name : {"shared.GLB", "shared.gltf", "shared.PNG", "shared.HDR",
            "shared.scene.JSON", "shared.json", "shared.txt", "shared.KTX2"})
            std::ofstream(temp.path / name) << "fixture";
        std::ofstream(temp.path / "nested" / "shared-child.GLB") << "fixture";
        AssetBrowser browser;
        browser.SetRoot(temp.path);
        const auto fileCount = [](const AssetBrowserListing& listing)
        {
            return std::count_if(listing.entries.begin(), listing.entries.end(),
                [](const auto& entry) { return !entry.directory; });
        };
        Require(fileCount(browser.Search("", AssetBrowserFilter::Models)) == 2,
            "Type-only filtering must remain in the current folder");
        Require(browser.Search("", AssetBrowserFilter::Models).entries.front().directory,
            "Type filters must keep folders available for navigation");
        Require(fileCount(browser.Search("shared", AssetBrowserFilter::Models)) == 3,
            "Model filter plus recursive name search failed");
        Require(fileCount(browser.Search("shared", AssetBrowserFilter::Glb)) == 2 &&
            fileCount(browser.Search("shared", AssetBrowserFilter::Gltf)) == 1,
            "GLB/glTF filter switch returned stale results");
        Require(fileCount(browser.Search("shared", AssetBrowserFilter::Textures)) == 3,
            "Texture filter must include raster, HDR and KTX formats");
        Require(fileCount(browser.Search("shared", AssetBrowserFilter::Hdr)) == 1,
            "HDR-only filtering failed");
        Require(fileCount(browser.Search("shared", AssetBrowserFilter::Scenes)) == 1,
            "Scene filter must distinguish .scene.json from generic .json");
        Require(fileCount(browser.Search("no-match", AssetBrowserFilter::Textures)) == 0,
            "Type filter ignored search text");
        Require(fileCount(browser.Search("", AssetBrowserFilter::All)) == 8,
            "All files did not restore the ordinary listing");
        Require(browser.Navigate(temp.path / "nested"), "Filtered folder navigation failed");
        Require(fileCount(browser.Search("", AssetBrowserFilter::Glb)) == 1 &&
            fileCount(browser.Search("", AssetBrowserFilter::Textures)) == 0,
            "Folder navigation retained stale filtered results");
        std::ofstream(temp.path / "nested" / "new.png") << "fixture";
        browser.Refresh();
        Require(fileCount(browser.Search("", AssetBrowserFilter::Textures)) == 1,
            "Refresh did not update the filtered listing");
        browser.SetRoot(temp.path);
        // SetRoot with the same root preserves the valid current folder.
        Require(fileCount(browser.Search("", AssetBrowserFilter::Hdr)) == 0,
            "Same-root update unexpectedly changed filter scope");
    }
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
        TestSearch();
        TestTypeFilters();
        std::cout << "Asset Browser filesystem and search checks passed\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
