#include "SceneViewportPanel.hpp"
#include "ModelAssetDrag.hpp"
#include <ForgeSim/Editor/ModelAssetPayload.hpp>
#include "SceneKeyboardShortcuts.hpp"

#include <algorithm>
#include <cmath>
#include <imgui.h>
#include <limits>

namespace ForgeSim::Sandbox
{
    const SceneViewportState& SceneViewportPanel::Begin(
        const glm::vec2& framebufferScale, bool modeShortcutsBlocked)
    {
        m_State = {};
        m_ImageDrawn = false;

        const bool expanded = m_Maximized || m_PresentationMode;
        if (expanded)
        {
            // Keep the docked Scene alive behind a temporary, unsaved window.
            // Maximizing must not rewrite the user's dock layout.
            ImGui::Begin("Scene",nullptr,ImGuiWindowFlags_NoInputs|ImGuiWindowFlags_NoCollapse);
            ImGui::End();
            const auto* viewport=ImGui::GetMainViewport();
            ImGui::SetNextWindowPos(m_PresentationMode ? viewport->Pos : viewport->WorkPos);
            ImGui::SetNextWindowSize(m_PresentationMode ? viewport->Size : viewport->WorkSize);
            ImGui::SetNextWindowViewport(viewport->ID);
        }
        else
        {
            ImGui::SetNextWindowSize(
                ImVec2{ 800.0f, 600.0f },
                ImGuiCond_FirstUseEver);

            const float maximumSize =
                std::numeric_limits<float>::max();

            ImGui::SetNextWindowSizeConstraints(
                ImVec2{ 240.0f, 160.0f },
                ImVec2{ maximumSize, maximumSize });
        }
        if(m_FocusRequested) { ImGui::SetNextWindowFocus();m_FocusRequested=false; }

        ImGui::PushStyleVar(
            ImGuiStyleVar_WindowPadding,
            ImVec2{ 0.0f, 0.0f });

        const bool visible = ImGui::Begin(
            expanded ? "Scene (expanded)###ForgeSimMaximizedScene" : "Scene",
            nullptr,
            (expanded ? ImGuiWindowFlags_NoDocking|ImGuiWindowFlags_NoSavedSettings|
                ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoResize : 0) |
            ImGuiWindowFlags_NoScrollbar |
            ImGuiWindowFlags_NoScrollWithMouse |
            ImGuiWindowFlags_NoCollapse);

        ImGui::PopStyleVar();

        if (!visible)
        {
            return m_State;
        }

        const ImVec2 position = ImGui::GetCursorScreenPos();
        const ImVec2 size = ImGui::GetContentRegionAvail();

        if (size.x < 1.0f || size.y < 1.0f)
        {
            return m_State;
        }

        m_State.position = { position.x, position.y };
        m_State.size = { size.x, size.y };

        m_State.framebufferExtent = {
            std::max(
                1,
                static_cast<int>(
                    std::floor(size.x * framebufferScale.x))),
            std::max(
                1,
                static_cast<int>(
                    std::floor(size.y * framebufferScale.y)))
        };

        const ImVec2 mouse = ImGui::GetMousePos();

        m_State.cursorPixels = {
            (mouse.x - position.x) / size.x *
                static_cast<float>(
                    m_State.framebufferExtent.width),

            (mouse.y - position.y) / size.y *
                static_cast<float>(
                    m_State.framebufferExtent.height)
        };

        m_State.hovered =
            ImGui::IsWindowHovered() &&
            ImGui::IsMouseHoveringRect(
                position,
                ImVec2{
                    position.x + size.x,
                    position.y + size.y
                });

        // Route viewport shortcuts over scene content even when another panel has focus.
        m_State.focusSelectionRequested = FocusSelectionShortcutPressed(false, m_State.hovered);
        m_State.orbitSelectionRequested = OrbitSelectionShortcutPressed(false, m_State.hovered);
        const bool escapeRequested =
            SceneShortcutPressed(ImGuiKey_Escape, modeShortcutsBlocked, false, false, m_State.hovered);
        if (SceneShortcutPressed(ImGuiKey_F11, modeShortcutsBlocked, false, false, m_State.hovered) ||
            (m_PresentationMode && escapeRequested))
            RequestPresentationToggle();

        if (!m_PresentationMode)
        {
            m_State.duplicateSelectionRequested = DuplicateSelectionShortcutPressed();
            m_State.toggleSelectionHighlightRequested =
                ToggleSelectionHighlightShortcutPressed(false, m_State.hovered);
            m_State.deleteSelectionRequested = DeleteSelectionShortcutPressed(false, m_State.hovered);
            m_ToggleMaximizeAfterFrame =
                SceneShortcutPressed(ImGuiKey_Space, modeShortcutsBlocked, false, true, m_State.hovered) ||
                (m_Maximized && escapeRequested);
        }

        return m_State;
    }

    void SceneViewportPanel::DrawImage(unsigned int textureHandle)
    {
        if (!m_State.IsDrawable() || textureHandle == 0)
        {
            return;
        }

        m_ImageDrawn = true;
        ImGui::Image(
            ImTextureRef{
                static_cast<ImTextureID>(textureHandle)
            },
            ImVec2{ m_State.size.x, m_State.size.y },
            ImVec2{ 0.0f, 1.0f },
            ImVec2{ 1.0f, 0.0f });
    }

    std::optional<std::filesystem::path> SceneViewportPanel::AcceptModelDrop(
        const std::filesystem::path& root, bool allowed)
    {
        std::optional<std::filesystem::path> result;
        if (allowed && m_ImageDrawn && m_State.IsDrawable() && ImGui::BeginDragDropTarget())
        {
            if (const auto* payload = ImGui::AcceptDragDropPayload(Editor::ModelAssetDragType))
            {
                if (payload->Data && payload->DataSize > 0)
                    result = ResolveModelAssetDrag(std::string_view{
                        static_cast<const char*>(payload->Data), static_cast<std::size_t>(payload->DataSize)}, root);
            }
            ImGui::EndDragDropTarget();
        }
        return result;
    }

    void SceneViewportPanel::End()
    {
        ImGui::End();
        if (m_TogglePresentationAfterFrame)
        {
            m_PresentationMode = !m_PresentationMode;
            m_FocusRequested = true;
        }
        else if (m_ToggleMaximizeAfterFrame)
        {
            SetMaximized(!m_Maximized);
        }
        m_TogglePresentationAfterFrame = false;
        m_ToggleMaximizeAfterFrame = false;
    }
}
