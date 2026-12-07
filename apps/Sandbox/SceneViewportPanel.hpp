#pragma once

#include <glm/vec2.hpp>
#include <filesystem>
#include <optional>

#include <ForgeSim/Platform/GlfwWindow.hpp>

namespace ForgeSim::Sandbox
{
    struct SceneViewportState
    {
        glm::vec2 position{ 0.0f };
        glm::vec2 size{ 0.0f };
        glm::vec2 cursorPixels{ 0.0f };

        Platform::FramebufferExtent framebufferExtent{};

        bool hovered = false;
        bool focusSelectionRequested = false;
        bool orbitSelectionRequested = false;
        bool toggleSelectionHighlightRequested = false;
        bool deleteSelectionRequested = false;
        bool duplicateSelectionRequested = false;

        [[nodiscard]] bool IsDrawable() const noexcept
        {
            return framebufferExtent.IsDrawable();
        }
    };

    class SceneViewportPanel final
    {
    public:
        // Begin and End must be paired, including when not drawable.
        [[nodiscard]] const SceneViewportState& Begin(
            const glm::vec2& framebufferScale, bool modeShortcutsBlocked = false);

        void DrawImage(unsigned int textureHandle);
        // Call immediately after DrawImage: the image is the only drop target.
        [[nodiscard]] std::optional<std::filesystem::path> AcceptModelDrop(
            const std::filesystem::path& root, bool allowed);
        [[nodiscard]] bool Maximized() const noexcept { return m_Maximized; }
        void SetMaximized(bool maximized) noexcept
        { if(m_Maximized!=maximized) { m_Maximized=maximized;m_FocusRequested=true; } }
        [[nodiscard]] bool PresentationMode() const noexcept { return m_PresentationMode; }
        void RequestPresentationToggle() noexcept { m_TogglePresentationAfterFrame = true; }
        void End();

    private:
        SceneViewportState m_State;
        bool m_ImageDrawn = false;
        bool m_Maximized=false,m_ToggleMaximizeAfterFrame=false,m_FocusRequested=false;
        bool m_PresentationMode = false;
        bool m_TogglePresentationAfterFrame = false;
    };
}
