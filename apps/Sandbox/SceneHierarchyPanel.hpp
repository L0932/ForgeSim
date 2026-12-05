#pragma once

#include "SandboxScene.hpp"
#include "SceneSelection.hpp"

#include <imgui.h>
#include <functional>
#include <unordered_set>
#include <vector>
#include <ForgeSim/Assets/SceneAsset.hpp>

namespace ForgeSim::Sandbox
{
    struct SceneHierarchyPanelContext
    {
        SandboxScene& scene;
        SceneSelection& selection;

        bool interactionDisabled = false;
        // Borrow only during Draw; scene replacements invalidate asset pointers.
        std::function<const Assets::SceneAsset*(const std::string&)> inspectModel;
        std::function<void(SandboxObjectId, std::string)> renameObject;
    };

    struct SceneParentDrop
    {
        SandboxObjectId childId;
        std::optional<SandboxObjectId> parentId;
    };

    class SceneHierarchyPanel final
    {
    public:
        void Draw(const SceneHierarchyPanelContext& context);
        void RevealObject(SandboxObjectId id) noexcept { m_RevealObject = id; }
        [[nodiscard]] std::optional<bool> SelectionVisibilityRequested() const noexcept { return m_SelectionVisibilityRequested; }
        [[nodiscard]] bool DuplicateSelectionRequested() const noexcept { return m_DuplicateSelectionRequested; }
        [[nodiscard]] bool DeleteSelectionRequested() const noexcept { return m_DeleteSelectionRequested; }
        [[nodiscard]] bool OrbitSelectionRequested() const noexcept { return m_OrbitSelectionRequested; }
        [[nodiscard]] bool ToggleSelectionHighlightRequested() const noexcept { return m_ToggleSelectionHighlightRequested; }
        [[nodiscard]] std::optional<SandboxObjectId> EmptyChildParent() const noexcept { return m_EmptyChildParent; }
        [[nodiscard]] bool CreateEmptyRequested() const noexcept { return m_CreateEmptyRequested; }
        [[nodiscard]] const std::optional<SceneParentDrop>& ParentDrop() const noexcept { return m_ParentDrop; }
        [[nodiscard]] bool FocusSelectionRequested() const noexcept { return m_FocusSelectionRequested; }


    private:
        void DrawLightEntry(
            const char* typeName,
            SceneLightId id,
            bool enabled,
            SceneSelection& selection, SandboxScene& scene);

        std::optional<bool> m_SelectionVisibilityRequested;
        bool m_DeleteSelectionRequested = false;
        bool m_DuplicateSelectionRequested = false;
        bool m_FocusSelectionRequested = false;
        bool m_OrbitSelectionRequested = false;
        bool m_ToggleSelectionHighlightRequested = false;
        bool m_CreateEmptyRequested = false;
        std::optional<SandboxObjectId> m_EmptyChildParent;
        std::optional<SceneParentDrop> m_ParentDrop;
        std::unordered_set<SandboxObjectId> m_CollapsedParents;
        ImGuiTextFilter m_Filter;
        std::optional<SandboxObjectId> m_RenamingObject;
        std::optional<SandboxObjectId> m_RevealObject;
        std::vector<char> m_RenameBuffer;
        bool m_FocusRename = false;
    };
}
