#pragma once
#include <ForgeSim/Editor/AssetBrowser.hpp>
#include <array>
#include "AssetBrowserThumbnails.hpp"

namespace ForgeSim::Sandbox
{
    class AssetBrowserPanel final
    {
    public:
        void DrawMenu();
        void Reveal(std::filesystem::path path) { m_RevealRequest = std::move(path); }
        void Refresh() noexcept { m_RefreshRequested = true; }
        void Draw(const std::filesystem::path& root, bool interactionAllowed);
        [[nodiscard]] bool ConsumeProjectFolderRequest() noexcept
        {
            const bool requested = m_ProjectFolderRequested;
            m_ProjectFolderRequested = false;
            return requested;
        }
        // Retained tab focus must not suppress scene shortcuts after the mouse
        // returns to the viewport. Text-entry and active-item guards remain in
        // the shortcut handlers.
        [[nodiscard]] bool WantsKeyboard() const { return m_Focused && m_Hovered; }
    private:
        void DrawFolder(const std::filesystem::path& folder, unsigned depth);
        void DrawEntry(const Editor::AssetBrowserEntry& entry, float width, bool tiles);
        Editor::AssetBrowser m_Browser;
        AssetBrowserThumbnails m_Thumbnails;
        std::filesystem::path m_ThumbnailRoot, m_Selected, m_RevealRequest;
        bool m_ScrollToSelection = false;
        std::array<char, 256> m_Search{};
        Editor::AssetBrowserFilter m_Filter = Editor::AssetBrowserFilter::All;
        std::string m_FileManagerError;
        bool m_ThumbnailView = true;
        bool m_Open = true;
        bool m_RefreshRequested = false;
        bool m_Focused = false;
        bool m_Hovered = false;
        bool m_ProjectFolderRequested = false;
    };
}
