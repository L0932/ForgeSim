#pragma once

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace ForgeSim::Sandbox
{
    inline std::string AssetBrowserText(const std::filesystem::path& path)
    {
        const auto bytes = path.generic_u8string();
        return {bytes.begin(), bytes.end()};
    }

    struct AssetBrowserEntry
    {
        std::filesystem::path path;
        std::string name;
        bool directory = false;
        bool model = false;
        bool available = true;
        bool image = false;
    };

    enum class AssetBrowserFilter { All, Models, Glb, Gltf, Textures, Hdr, Scenes };

    inline bool MatchesAssetBrowserFilter(const AssetBrowserEntry& entry, AssetBrowserFilter filter)
    {
        if (entry.directory || filter == AssetBrowserFilter::All) return true;
        auto extension = AssetBrowserText(entry.path.extension());
        for (char& c : extension)
            if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
        switch (filter)
        {
        case AssetBrowserFilter::Models: return extension == ".glb" || extension == ".gltf";
        case AssetBrowserFilter::Glb: return extension == ".glb";
        case AssetBrowserFilter::Gltf: return extension == ".gltf";
        case AssetBrowserFilter::Textures:
            return extension == ".png" || extension == ".jpg" || extension == ".jpeg" ||
                extension == ".bmp" || extension == ".tga" || extension == ".gif" ||
                extension == ".hdr" || extension == ".exr" || extension == ".dds" ||
                extension == ".ktx" || extension == ".ktx2" || extension == ".webp" ||
                extension == ".tif" || extension == ".tiff";
        case AssetBrowserFilter::Hdr: return extension == ".hdr";
        case AssetBrowserFilter::Scenes:
        {
            auto name = AssetBrowserText(entry.path.filename());
            for (char& c : name)
                if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
            return name.ends_with(".scene.json");
        }
        default: return false;
        }
    }

    struct AssetBrowserListing
    {
        std::vector<AssetBrowserEntry> entries;
        std::string error;
    };

    // Read-only filesystem snapshots. No scene data or rendering dependencies.
    class AssetBrowser final
    {
    public:
        void SetRoot(const std::filesystem::path& root)
        {
            if (m_Initialized && root == m_RequestedRoot) return;
            m_Initialized = true;
            m_RequestedRoot = root;
            RefreshRoot();
        }

        void Refresh()
        {
            const auto previous = m_Current;
            RefreshRoot();
            if (Contains(previous)) Navigate(previous);
        }

        [[nodiscard]] const std::filesystem::path& Root() const { return m_Root; }
        [[nodiscard]] const std::filesystem::path& Current() const { return m_Current; }
        [[nodiscard]] const std::string& Error() const { return m_Error; }

        [[nodiscard]] bool Contains(const std::filesystem::path& path) const
        {
            if (m_Root.empty() || path.empty()) return false;
            std::error_code error;
            const auto canonical = std::filesystem::canonical(path, error);
            if (error) return false;
            auto candidate = canonical.begin();
            for (const auto& part : m_Root)
            {
                if (candidate == canonical.end() || *candidate != part) return false;
                ++candidate;
            }
            return true;
        }

        bool Navigate(const std::filesystem::path& path)
        {
            std::error_code error;
            if (!Contains(path) || !std::filesystem::is_directory(path, error) || error)
            {
                m_Error = "Folder is unavailable or outside the active asset root. Refresh to retry.";
                return false;
            }
            m_Current = std::filesystem::canonical(path, error);
            m_SearchDirectory.clear();
            m_Error.clear();
            return true;
        }

        const AssetBrowserListing& Listing(const std::filesystem::path& directory)
        {
            if (const auto found = m_Listings.find(directory); found != m_Listings.end())
                return found->second;
            AssetBrowserListing listing;
            if (!Contains(directory))
                listing.error = "Folder is unavailable or outside the active asset root.";
            else
            {
                std::error_code error;
                std::filesystem::directory_iterator it(directory, error), end;
                if (error) listing.error = "Cannot read folder: " + error.message();
                while (!error && it != end)
                {
                    const auto path = it->path();
                    if (path.filename() == ".detached" && directory.filename() == "models")
                    {
                        it.increment(error);
                        continue;
                    }
                    std::error_code statusError;
                    const auto status = it->status(statusError);
                    const bool isDirectory = !statusError && std::filesystem::is_directory(status);
                    auto extension = AssetBrowserText(path.extension());
                    std::transform(extension.begin(), extension.end(), extension.begin(),
                        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                    listing.entries.push_back({path, AssetBrowserText(path.filename()), isDirectory,
                        !statusError && std::filesystem::is_regular_file(status) &&
                            (extension == ".glb" || extension == ".gltf"),
                        !statusError && Contains(path),
                        !statusError && std::filesystem::is_regular_file(status) &&
                            (extension == ".png" || extension == ".jpg" || extension == ".jpeg" ||
                             extension == ".bmp" || extension == ".tga" || extension == ".gif")});
                    it.increment(error);
                }
                if (error && listing.error.empty()) listing.error = "Folder read interrupted: " + error.message();
                std::sort(listing.entries.begin(), listing.entries.end(), [](const auto& a, const auto& b)
                {
                    if (a.directory != b.directory) return a.directory;
                    return a.name < b.name;
                });
            }
            return m_Listings.emplace(directory, std::move(listing)).first->second;
        }

        // Search cached folder snapshots, not the filesystem on every UI frame.
        // ASCII case folding preserves UTF-8 bytes for exact non-ASCII matching.
        const AssetBrowserListing& Search(std::string_view query, AssetBrowserFilter filter = AssetBrowserFilter::All)
        {
            if (query.empty() && filter == AssetBrowserFilter::All) return Listing(m_Current);
            if (m_SearchDirectory == m_Current && m_SearchQuery == query && m_SearchFilter == filter)
                return m_SearchListing;
            m_SearchDirectory = m_Current;
            m_SearchQuery = query;
            m_SearchFilter = filter;
            m_SearchListing = {};
            const auto fold = [](std::string value)
            {
                for (char& c : value)
                    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
                return value;
            };
            const auto needle = fold(std::string{query});
            const auto visit = [&](const auto& self, const std::filesystem::path& directory, unsigned depth) -> void
            {
                const auto& listing = Listing(directory);
                if (!listing.error.empty() && m_SearchListing.error.empty())
                    m_SearchListing.error = listing.error;
                for (const auto& entry : listing.entries)
                {
                    if (!entry.available) continue;
                    if (fold(entry.name).find(needle) != std::string::npos && MatchesAssetBrowserFilter(entry, filter))
                    {
                        auto result = entry;
                        result.name = AssetBrowserText(entry.path.lexically_relative(m_Current));
                        m_SearchListing.entries.push_back(std::move(result));
                    }
                    if (entry.directory && !query.empty())
                    {
                        // Match the folder tree's policy: never recurse through aliases.
                        std::error_code error;
                        const auto resolved = std::filesystem::canonical(entry.path, error);
                        if (error || resolved != entry.path) continue;
                        if (depth < 32) self(self, entry.path, depth + 1);
                        else if (m_SearchListing.error.empty())
                            m_SearchListing.error = "Search stopped at the 32-folder depth limit.";
                    }
                }
            };
            if (!m_Current.empty()) visit(visit, m_Current, 0);
            std::sort(m_SearchListing.entries.begin(), m_SearchListing.entries.end(), [](const auto& a, const auto& b)
            {
                if (a.directory != b.directory) return a.directory;
                return a.name < b.name;
            });
            return m_SearchListing;
        }

    private:
        void RefreshRoot()
        {
            m_Listings.clear();
            m_SearchDirectory.clear();
            m_SearchQuery.clear();
            m_SearchListing = {};
            m_Root.clear();
            m_Current.clear();
            m_Error.clear();
            std::error_code error;
            if (!m_RequestedRoot.empty()) m_Root = std::filesystem::canonical(m_RequestedRoot, error);
            if (error || m_Root.empty() || !std::filesystem::is_directory(m_Root, error) || error)
            {
                m_Root.clear();
                m_Error = "The active asset root is unavailable. Check the project folder, then Refresh.";
                return;
            }
            m_Current = m_Root;
        }

        bool m_Initialized = false;
        std::filesystem::path m_RequestedRoot;
        std::filesystem::path m_Root;
        std::filesystem::path m_Current;
        std::string m_Error;
        std::map<std::filesystem::path, AssetBrowserListing> m_Listings;
        std::filesystem::path m_SearchDirectory;
        std::string m_SearchQuery;
        AssetBrowserFilter m_SearchFilter = AssetBrowserFilter::All;
        AssetBrowserListing m_SearchListing;
    };
}
