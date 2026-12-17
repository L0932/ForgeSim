#pragma once
#include <filesystem>
#include <memory>

namespace ForgeSim::Editor
{
    // Own and destroy on the editor thread while the graphics context is current.
    class AssetBrowserPanel final
    {
    public:
        AssetBrowserPanel();
        ~AssetBrowserPanel();

        void DrawMenu();
        void Draw(const std::filesystem::path& root, bool interactionAllowed);
        void Reveal(std::filesystem::path path);
        void Refresh() noexcept;
        [[nodiscard]] bool ConsumeProjectFolderRequest() noexcept;
        [[nodiscard]] bool WantsKeyboard() const;

    private:
        struct State;
        std::unique_ptr<State> m_State;
    };
}
