#pragma once

#include <filesystem>
#include <functional>
#include <memory>

namespace ForgeSim::Editor
{
    class EditorWorkspace final
    {
    public:
        EditorWorkspace();
        ~EditorWorkspace();

        // Initialize after creating ImGui and keep alive through context shutdown.
        void Initialize(const std::filesystem::path& settingsDirectory,
            const std::filesystem::path& fontPath);

        // Returns true when the default layout was applied.
        [[nodiscard]] bool Draw(const std::function<void()>& drawMainToolbar = {},
            bool presentationMode = false);

    private:
        struct State;
        std::unique_ptr<State> m_State;
    };
}
