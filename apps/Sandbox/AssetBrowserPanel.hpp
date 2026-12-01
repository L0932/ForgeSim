#pragma once
#include "AssetBrowser.hpp"

namespace ForgeSim::Sandbox
{
    class AssetBrowserPanel final
    {
    public:
        void DrawMenu();
        void Draw(const std::filesystem::path& root, bool interactionAllowed);
        [[nodiscard]] bool WantsKeyboard() const { return m_Focused; }
    private:
        void DrawFolder(const std::filesystem::path& folder, unsigned depth);
        AssetBrowser m_Browser;
        bool m_Open = false;
        bool m_Focused = false;
    };
}
