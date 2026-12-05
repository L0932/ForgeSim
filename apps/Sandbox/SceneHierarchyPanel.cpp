#include "SceneHierarchyPanel.hpp"
#include "ModelLinkStatus.hpp"
#include "SceneKeyboardShortcuts.hpp"
#include "SceneEditHistory.hpp"
#include "EditorSectionHeader.hpp"

#include <algorithm>
#include <cfloat>
#include <iterator>
#include <utility>
#include <string>
#include <cstring>
#include <unordered_map>

namespace ForgeSim::Sandbox
{
    namespace
    {
        std::string LightLabel(const char* typeName, SceneLightId id, bool enabled)
        {
            return std::string(typeName) + " " + std::to_string(id) +
                (enabled ? "" : " (disabled)");
        }
        struct NavigationRow
        {
            SandboxObjectId objectId;
            std::optional<std::size_t> nodeIndex;
            std::optional<std::size_t> parentRow;
            ImGuiID treeId;
            bool sceneBranch;
            float localY;
        };

        bool FindVisibleNodePath(const Assets::SceneAsset& asset, const SandboxObject& object,
            std::size_t index, std::size_t target, std::vector<bool>& path, unsigned depth)
        {
            if (index >= asset.nodes.size() || depth >= 128 || path[index] ||
                object.nodeOverrides.IsSuppressed(index)) return false;
            path[index] = true;
            if (index == target) return true;
            for (const auto child : asset.nodes[index].childIndices)
                if (FindVisibleNodePath(asset, object, child, target, path, depth + 1)) return true;
            path[index] = false;
            return false;
        }

        void DrawAssetNode(const Assets::SceneAsset& asset, std::size_t index,
            std::vector<bool>& ancestors, std::size_t depth, const SandboxObject& object, SceneSelection& selection,
            bool& focusRequested, std::vector<NavigationRow>& navigationRows, std::size_t parentRow,
            const std::vector<bool>& revealPath, std::optional<std::size_t> revealNode)
        {
            if (object.nodeOverrides.IsSuppressed(index)) return;
            if (index >= asset.nodes.size()) { ImGui::TextDisabled("Invalid node reference"); return; }
            if (ancestors[index] || depth >= 128) { ImGui::TextDisabled("Hierarchy depth/cycle limit"); return; }
            const auto& node = asset.nodes[index];
            ImGui::PushID(static_cast<int>(index));
            const auto name = node.name.empty() ? "Node " + std::to_string(index) : node.name;
            ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow;
            const bool hasChildren = std::ranges::any_of(node.childIndices, [&](std::size_t child) {
                return child < asset.nodes.size() && !ancestors[child] && child != index && depth + 1 < 128 &&
                    !object.nodeOverrides.IsSuppressed(child);
            });
            if (!hasChildren) flags |= ImGuiTreeNodeFlags_Leaf;
            if (selection.IsNodeSelected(object.id, index)) flags |= ImGuiTreeNodeFlags_Selected;
            const auto label = name + (node.meshIndex ? " [Mesh " + std::to_string(*node.meshIndex) + "]" : " [Node]") +
                (object.nodeOverrides.contains(index) && !IsIdentityNodeAdjustment(object.nodeOverrides.at(index))
                    ? " [Transform override]" : "");
            const auto rowIndex = navigationRows.size();
            navigationRows.push_back({object.id, index, parentRow, hasChildren ? ImGui::GetID("##AssetNode") : 0,
                false, ImGui::GetCursorScreenPos().y - ImGui::GetWindowPos().y});
            if (!revealPath.empty() && revealPath[index] && revealNode != index)
                ImGui::SetNextItemOpen(true);
            const bool expanded = ImGui::TreeNodeEx("##AssetNode", flags, "%s", label.c_str());
            if (revealNode == index) ImGui::SetScrollHereY();
            const bool labelClicked = ImGui::IsItemClicked(ImGuiMouseButton_Left) && !ImGui::IsItemToggledOpen();
            if (labelClicked) selection.SelectNode(object.id, index, object.modelPath);
            const auto& io = ImGui::GetIO();
            if (labelClicked && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) &&
                !io.KeyCtrl && !io.KeyShift && !io.KeyAlt && !io.KeySuper)
                focusRequested = true;
            if (ImGui::IsItemHovered())
            {
                ImGui::BeginTooltip();
                ImGui::TextUnformatted("Select to edit this node with Scene gizmos or Inspector fields, inspect, or focus.");
                ImGui::Text("Node index: %zu   Children: %zu", index, node.childIndices.size());
                if (node.localTransform.matrix) ImGui::TextUnformatted("Local transform: authored matrix");
                else ImGui::Text("Local translation: %.4f, %.4f, %.4f", node.localTransform.translation[0],
                    node.localTransform.translation[1], node.localTransform.translation[2]);
                if (node.meshIndex && *node.meshIndex < asset.meshes.size())
                {
                    const auto& mesh = asset.meshes[*node.meshIndex];
                    ImGui::Text("Mesh: %s (%zu primitives)", mesh.name.c_str(), mesh.primitives.size());
                    for (std::size_t primitive = 0; primitive < mesh.primitives.size(); ++primitive)
                    {
                        const auto& item = mesh.primitives[primitive];
                        if (item.materialIndex) ImGui::Text("Primitive %zu: Material %zu", primitive, *item.materialIndex + 1);
                        else ImGui::Text("Primitive %zu: Default material", primitive);
                    }
                }
                ImGui::EndTooltip();
            }
            if (expanded)
            {
                ancestors[index] = true;
                for (const auto child : node.childIndices) DrawAssetNode(asset, child, ancestors, depth + 1, object, selection, focusRequested, navigationRows, rowIndex, revealPath, revealNode);
                ancestors[index] = false;
                ImGui::TreePop();
            }
            ImGui::PopID();
        }

        constexpr char SceneObjectPayload[] = "FORGESIM_SCENE_OBJECT";

        void AcceptSceneParentDrop(std::optional<SandboxObjectId> parent, std::optional<SceneParentDrop>& request)
        {
            if (!ImGui::BeginDragDropTarget()) return;
            if (const auto* payload = ImGui::AcceptDragDropPayload(SceneObjectPayload);
                payload && payload->DataSize == sizeof(SandboxObjectId))
            {
                SandboxObjectId child;
                std::memcpy(&child, payload->Data, sizeof(child));
                request = SceneParentDrop{child, parent};
            }
            ImGui::EndDragDropTarget();
        }

        enum class ObjectMenuAction { None, Rename, Duplicate, Delete, CreateEmptyChild };

        struct HierarchyRowAction
        {
            bool select = false;
            bool toggle = false;
            bool focus = false;
            ObjectMenuAction menu = ObjectMenuAction::None;
        };

        HierarchyRowAction DrawVisibilityRow(const std::string& label, const std::string& buttonId,
            bool selected, bool visible, ModelLinkStatus status = ModelLinkStatus::Local,
            const SandboxObject* object = nullptr, std::optional<SceneParentDrop>* parentDrop = nullptr, bool canRename = false, bool multipleSelected = false)
        {
            const auto& style = ImGui::GetStyle();
            const float buttonSize = ImGui::GetFrameHeight();
            const float rowWidth = std::max(1.0f,
                ImGui::GetContentRegionAvail().x - buttonSize - style.ItemSpacing.x);
            const bool linked = status == ModelLinkStatus::Linked || status == ModelLinkStatus::Overridden;
            if (!visible || linked)
                ImGui::PushStyleColor(ImGuiCol_Text, style.Colors[visible ? ImGuiCol_TextLink : ImGuiCol_TextDisabled]);
            ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, ImVec2(0,.5f));
            const bool select = ImGui::Selectable(label.c_str(), selected,
                ImGuiSelectableFlags_AllowDoubleClick, ImVec2(rowWidth,buttonSize));
            const auto& io = ImGui::GetIO();
            const bool focus = select && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) &&
                !io.KeyCtrl && !io.KeyShift && !io.KeyAlt && !io.KeySuper;
            ImGui::PopStyleVar();
            if (!visible || linked) ImGui::PopStyleColor();
            if (status != ModelLinkStatus::Local) ImGui::SetItemTooltip("%s", ModelLinkLabel(status));
            if (object && parentDrop)
            {
                if (ImGui::BeginDragDropSource())
                {
                    ImGui::SetDragDropPayload(SceneObjectPayload, &object->id, sizeof(object->id));
                    ImGui::TextUnformatted(object->name.c_str());
                    ImGui::EndDragDropSource();
                }
                AcceptSceneParentDrop(object->id, *parentDrop);
            }
            auto menu = ObjectMenuAction::None;
            if (object && parentDrop && ImGui::BeginPopupContextItem("##ObjectActions"))
            {
                if (ImGui::MenuItem("Rename", "F2", false, canRename)) menu = ObjectMenuAction::Rename;
                if (ImGui::MenuItem("Create Empty Child")) menu = ObjectMenuAction::CreateEmptyChild;
                ImGui::Separator();
                if (ImGui::MenuItem(multipleSelected ? "Duplicate Selection" : "Duplicate", "Ctrl+D"))
                    menu = ObjectMenuAction::Duplicate;
                if (ImGui::MenuItem(multipleSelected ? "Delete Selection" : "Delete", "Del"))
                    menu = ObjectMenuAction::Delete;
                ImGui::EndPopup();
            }
            ImGui::SameLine();
            const bool toggle = ImGui::Button(buttonId.c_str(), ImVec2(buttonSize,buttonSize));
            ImGui::SetItemTooltip(visible ? "Hide in Scene (saved with the scene)" : "Show in Scene (saved with the scene)");
            const auto min = ImGui::GetItemRectMin();
            const ImVec2 center{min.x + buttonSize*.5f,min.y + buttonSize*.5f};
            const float radius = buttonSize*.29f;
            const float weight = std::max(1.0f,buttonSize*.055f);
            const auto color = ImGui::GetColorU32(visible ? ImGuiCol_Text : ImGuiCol_TextDisabled);
            auto* draw = ImGui::GetWindowDrawList();
            draw->AddBezierCubic({center.x-radius,center.y},
                {center.x-radius*.5f,center.y-radius}, {center.x+radius*.5f,center.y-radius},
                {center.x+radius,center.y},color,weight);
            draw->AddBezierCubic({center.x-radius,center.y},
                {center.x-radius*.5f,center.y+radius}, {center.x+radius*.5f,center.y+radius},
                {center.x+radius,center.y},color,weight);
            draw->AddCircleFilled(center,radius*.28f,color);
            if (!visible) draw->AddLine({center.x-radius,center.y-radius},
                {center.x+radius,center.y+radius},color,weight);
            return {select,toggle,focus,menu};
        }

    }

    void SceneHierarchyPanel::DrawLightEntry(const char* typeName, SceneLightId id,
        bool enabled, SceneSelection& selection, SandboxScene& scene)
    {
        const auto visible = LightLabel(typeName, id, enabled);
        if (!m_Filter.PassFilter(visible.c_str())) return;
        const auto label = visible + "###Light_" + std::to_string(id);
        const bool visibleInScene = scene.IsLightVisible(id);
        const auto action = DrawVisibilityRow(label, "##VisibilityLight_" + std::to_string(id),
            selection.IsLightSelected(id), visibleInScene);
        if (action.select) selection.SelectLight(id);
        if (action.focus) m_FocusSelectionRequested = true;
        if (action.toggle) scene.SetLightVisible(id, !visibleInScene);
    }

    void SceneHierarchyPanel::Draw(const SceneHierarchyPanelContext& context)
    {
        m_SelectionVisibilityRequested.reset();
        m_FocusSelectionRequested = false;
        m_OrbitSelectionRequested = false;
        m_ToggleSelectionHighlightRequested = false;
        m_DeleteSelectionRequested = false;
        m_DuplicateSelectionRequested = false;
        m_CreateEmptyRequested = false;
        m_EmptyChildParent.reset();
        m_ParentDrop.reset();
        if (!ImGui::Begin("Hierarchy"))
        {
            ImGui::End();
            return;
        }
        if (context.interactionDisabled || context.selection.SelectedObjectIds().size() != 1 ||
            context.selection.SelectedObjectId() != m_RenamingObject)
            m_RenamingObject.reset();
        const bool renameShortcut = !context.interactionDisabled && context.renameObject &&
            !ImGui::GetIO().WantTextInput && !ImGui::IsAnyItemActive() &&
            ImGui::IsWindowFocused() && ImGui::Shortcut(ImGuiKey_F2) &&
            context.selection.SelectedObjectIds().size() == 1;
        bool renameRowDrawn = false;
        m_FocusSelectionRequested = FocusSelectionShortcutPressed(context.interactionDisabled);
        m_OrbitSelectionRequested = OrbitSelectionShortcutPressed(context.interactionDisabled);
        m_ToggleSelectionHighlightRequested = ToggleSelectionHighlightShortcutPressed(context.interactionDisabled);
        m_DeleteSelectionRequested = DeleteSelectionShortcutPressed(context.interactionDisabled);
        m_DuplicateSelectionRequested = DuplicateSelectionShortcutPressed(context.interactionDisabled);
        // Compact list density belongs to the Hierarchy, independent of the
        // larger form controls in the Inspector and Debug panels.
        const auto padding = ImGui::GetStyle().FramePadding;
        const auto spacing = ImGui::GetStyle().ItemSpacing;
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,
            ImVec2(padding.x, std::max(1.0f, padding.y * 0.5f)));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,
            ImVec2(spacing.x, std::max(1.0f, ImGui::GetFontSize() * 0.125f)));

        ImGui::BeginDisabled(context.interactionDisabled);

        const auto& style = ImGui::GetStyle();
        const float clearWidth = ImGui::CalcTextSize("Clear").x + 2.0f * style.FramePadding.x;
        ImGui::SetNextItemWidth(std::max(1.0f,
            ImGui::GetContentRegionAvail().x - clearWidth - style.ItemSpacing.x));
        bool changed = ImGui::InputTextWithHint("##HierarchySearch", "Search hierarchy...",
            m_Filter.InputBuf, IM_ARRAYSIZE(m_Filter.InputBuf));
        ImGui::SetItemTooltip("Filter names and light types (case-insensitive).\nSeparate alternatives with commas; exclude terms with a leading minus.");
        ImGui::SameLine();
        ImGui::BeginDisabled(m_Filter.InputBuf[0] == '\0');
        if (ImGui::Button("Clear"))
        {
            m_Filter.Clear();
            changed = true;
        }
        ImGui::EndDisabled();
        if (changed)
        {
            m_Filter.Build();
            // Exclusions take precedence regardless of their position in the query.
            std::stable_partition(m_Filter.Filters.begin(), m_Filter.Filters.end(),
                [](const ImGuiTextFilter::ImGuiTextRange& term)
                { return term.b != term.e && term.b[0] == '-'; });
        }
        const bool filtering = m_Filter.IsActive();
        const auto reveal = std::exchange(m_RevealObject, std::nullopt);
        const auto nodeToReveal = context.selection.SelectedNode();
        const bool revealNodeSelected = reveal && nodeToReveal && nodeToReveal->objectId == reveal;
        const auto* revealTarget = reveal && (context.selection.SelectedObjectId() == reveal || revealNodeSelected)
            ? context.scene.FindObject(*reveal) : nullptr;
        if (revealTarget && !m_Filter.PassFilter(revealTarget->name.c_str())) revealTarget = nullptr;
        if (revealTarget && !filtering)
        {
            for (auto parent = revealTarget->parentId; parent;)
            {
                m_CollapsedParents.erase(*parent);
                const auto* ancestor = context.scene.FindObject(*parent);
                parent = ancestor ? ancestor->parentId : std::nullopt;
            }
        }
        struct ObjectRow { const SandboxObject* object; unsigned depth; };
        std::unordered_map<SandboxObjectId, std::vector<const SandboxObject*>> children;
        for (const auto& object : context.scene.Objects())
            children[object.parentId.value_or(0)].push_back(&object);
        std::vector<ObjectRow> rows, pending;
        const auto addChildren = [&](SandboxObjectId parent, unsigned depth)
        {
            const auto found = children.find(parent);
            if (found == children.end()) return;
            for (auto child = found->second.rbegin(); child != found->second.rend(); ++child)
                pending.push_back({*child, depth});
        };
        addChildren(0, 0);
        std::vector<SandboxObjectId> rangeOrder;
        while (!pending.empty())
        {
            const auto row = pending.back();
            pending.pop_back();
            if (m_Filter.PassFilter(row.object->name.c_str()))
            {
                rows.push_back(row);
                rangeOrder.push_back(row.object->id);
            }
            if (filtering || !m_CollapsedParents.contains(row.object->id))
                addChildren(row.object->id, row.depth + 1);
        }
        std::vector<NavigationRow> navigationRows;
        std::unordered_map<SandboxObjectId, std::size_t> objectNavigationRows;
        if (context.selection.SelectedObjectIds().size() > 1)
            ImGui::Text("%zu objects selected", context.selection.SelectedObjectIds().size());
        if (context.scene.HasHiddenObjects() && ImGui::Button("Show all objects", ImVec2(-1,0)))
            context.scene.ShowAllObjects();
        if (context.scene.HasHiddenLights() && ImGui::Button("Show all lights", ImVec2(-1,0)))
            context.scene.ShowAllLights();

        // Count matches independently of section expansion. Filtering never
        // changes selection, including a selected item hidden by the query.
        std::size_t objectMatches = 0, lightMatches = 0;
        bool selectedMatches = context.selection.Empty();
        std::size_t selectedObjectMatches = 0;
        for (const auto& object : context.scene.Objects())
        {
            if (!m_Filter.PassFilter(object.name.c_str())) continue;
            ++objectMatches;
            selectedMatches |= context.selection.IsObjectSelected(object.id) ||
                (context.selection.SelectedNode() && context.selection.SelectedNode()->objectId == object.id);
            if (context.selection.IsObjectSelected(object.id)) ++selectedObjectMatches;
        }
        const auto countLight = [&](const char* type, const auto& light)
        {
            const auto label = LightLabel(type, light.id, light.enabled);
            if (!m_Filter.PassFilter(label.c_str())) return;
            ++lightMatches;
            selectedMatches |= context.selection.IsLightSelected(light.id);
        };
        const auto& directional = context.scene.MainDirectionalLight();
        if (context.scene.HasDirectionalLight()) countLight("Directional Light", directional);
        for (const auto& light : context.scene.PointLights()) countLight("Point Light", light);
        for (const auto& light : context.scene.SpotLights()) countLight("Spot Light", light);

        if (filtering && (!selectedMatches || selectedObjectMatches < context.selection.SelectedObjectIds().size()))
        {
            ImGui::PushStyleColor(ImGuiCol_Text, style.Colors[ImGuiCol_TextDisabled]);
            ImGui::TextWrapped("Some selected items are hidden by the filter. Operations still affect the full selection.");
            ImGui::PopStyleColor();
        }
        if (ImGui::Selectable("Scene root", context.selection.Empty())) context.selection.Clear();
        if (!context.interactionDisabled) AcceptSceneParentDrop(std::nullopt, m_ParentDrop);
        ImGui::SetItemTooltip("Drop a scene object here to unparent it.");

        if (filtering && objectMatches + lightMatches == 0)
            ImGui::TextWrapped("No matching objects or lights.");

        if (!filtering || objectMatches > 0)
        {
            if (revealTarget || (changed && filtering)) ImGui::SetNextItemOpen(true);
            if (EditorSectionHeader("Objects", ImGuiTreeNodeFlags_DefaultOpen))
            {
                ImGui::Indent();
                if (context.scene.Objects().empty()) ImGui::TextDisabled("No objects.");
                for (const auto& row : rows)
                {
                    const auto& object = *row.object;
                    const auto depth = filtering ? 0u : std::min(row.depth, 16u);
                    const float indent = static_cast<float>(depth) * ImGui::GetTreeNodeToLabelSpacing();
                    if (depth) ImGui::Indent(indent);
                    const auto id = std::to_string(object.id);
                    const bool visible = context.scene.IsObjectVisible(object.id);
                    const auto* asset = context.inspectModel ? context.inspectModel(object.modelPath) : nullptr;
                    const auto status = GetModelLinkStatus(object, asset != nullptr);
                    const auto label = (object.modelPath == EmptyGroupReference ? std::string{"[Group] "} :
                        status == ModelLinkStatus::Local ? std::string{} :
                        "[" + std::string{ModelLinkLabel(status)} + "] ") + object.name + "###Object_" + id;
                    ImGui::PushID(id.c_str());
                    const bool sceneChildren = children.contains(object.id);
                    const bool modelChildren = asset && !asset->rootNodeIndices.empty();
                    const bool sceneBranch = !filtering && sceneChildren;
                    const auto rowIndex = navigationRows.size();
                    const auto parent = objectNavigationRows.find(object.parentId.value_or(0));
                    navigationRows.push_back({object.id, std::nullopt,
                        parent == objectNavigationRows.end() ? std::nullopt : std::optional{parent->second},
                        sceneBranch || modelChildren ? ImGui::GetID("##ModelHierarchy") : 0,
                        sceneBranch, ImGui::GetCursorScreenPos().y - ImGui::GetWindowPos().y});
                    objectNavigationRows.emplace(object.id, rowIndex);
                    const auto revealNode = revealTarget == &object && revealNodeSelected && modelChildren &&
                        nodeToReveal->modelReference == object.modelPath
                        ? std::optional{nodeToReveal->nodeIndex} : std::nullopt;
                    bool expanded = false;
                    if (sceneBranch || modelChildren)
                    {
                        if (revealNode) ImGui::SetNextItemOpen(true);
                        else if (!filtering && sceneChildren)
                            ImGui::SetNextItemOpen(!m_CollapsedParents.contains(object.id), ImGuiCond_Always);
                        expanded = ImGui::TreeNodeEx("##ModelHierarchy", ImGuiTreeNodeFlags_NoTreePushOnOpen |
                            ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick);
                        if (!filtering && sceneChildren)
                        {
                            if (expanded) m_CollapsedParents.erase(object.id);
                            else m_CollapsedParents.insert(object.id);
                        }
                        ImGui::SameLine();
                    }
                    const auto beginRename = [&] {
                        m_RenamingObject = object.id;
                        m_RenameBuffer.assign(std::max<std::size_t>(256, object.name.size() + 1), '\0');
                        std::copy(object.name.begin(), object.name.end(), m_RenameBuffer.begin());
                        m_FocusRename = true;
                    };
                    if (renameShortcut && context.selection.IsObjectSelected(object.id)) beginRename();
                    HierarchyRowAction action;
                    if (m_RenamingObject == object.id)
                    {
                        renameRowDrawn = true;
                        const bool requestFocus = std::exchange(m_FocusRename, false);
                        if (requestFocus) ImGui::SetKeyboardFocusHere();
                        ImGui::SetNextItemWidth(-FLT_MIN);
                        if (ImGui::InputText("##RenameObject", m_RenameBuffer.data(), m_RenameBuffer.size(),
                                ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll))
                        {
                            context.renameObject(object.id, m_RenameBuffer.data());
                            m_RenamingObject.reset();
                        }
                        else if (!requestFocus && (ImGui::IsItemDeactivated() || !ImGui::IsItemActive()))
                            m_RenamingObject.reset();
                    }
                    else action = DrawVisibilityRow(label, "##VisibilityObject_" + id,
                        context.selection.IsObjectSelected(object.id), visible, status, &object,
                        context.interactionDisabled ? nullptr : &m_ParentDrop,
                        static_cast<bool>(context.renameObject),
                        context.selection.IsObjectSelected(object.id) &&
                            context.selection.SelectedObjectIds().size() > 1);
                    if (action.menu != ObjectMenuAction::None)
                    {
                        if (action.menu != ObjectMenuAction::CreateEmptyChild &&
                            (action.menu == ObjectMenuAction::Rename || !context.selection.IsObjectSelected(object.id)))
                            context.selection.SelectObject(object.id);
                        switch (action.menu)
                        {
                        case ObjectMenuAction::Rename:
                            beginRename();
                            renameRowDrawn = true;
                            break;
                        case ObjectMenuAction::Duplicate:
                            m_DuplicateSelectionRequested = true;
                            break;
                        case ObjectMenuAction::Delete:
                            m_DeleteSelectionRequested = true;
                            break;
                        case ObjectMenuAction::CreateEmptyChild:
                            m_CreateEmptyRequested = true;
                            m_EmptyChildParent = object.id;
                            m_CollapsedParents.erase(object.id);
                            break;
                        case ObjectMenuAction::None:
                            break;
                        }
                    }
                    if (revealTarget == &object && !revealNode) ImGui::SetScrollHereY();
                    if (action.focus) m_FocusSelectionRequested = true;
                    if (action.select)
                        context.selection.ClickObject(object.id, ImGui::GetIO().KeyCtrl, ImGui::GetIO().KeyShift, rangeOrder);
                    if (action.toggle)
                    {
                        if (context.selection.IsObjectSelected(object.id)) m_SelectionVisibilityRequested = !visible;
                        else context.scene.SetObjectVisible(object.id, !visible);
                    }
                    if (expanded && modelChildren)
                    {
                        // NoTreePushOnOpen leaves indentation to us. Offset asset
                        // arrows beneath the model label, rather than its arrow.
                        const float assetIndent = ImGui::GetTreeNodeToLabelSpacing() * 1.5f;
                        ImGui::Indent(assetIndent);
                        std::vector<bool> ancestors(asset->nodes.size(), false);
                        std::vector<bool> revealPath;
                        if (revealNode)
                        {
                            revealPath.resize(asset->nodes.size());
                            for (const auto root : asset->rootNodeIndices)
                                if (FindVisibleNodePath(*asset, object, root, *revealNode, revealPath, 0)) break;
                        }
                        for (const auto root : asset->rootNodeIndices)
                            DrawAssetNode(*asset, root, ancestors, 0, object, context.selection,
                                m_FocusSelectionRequested, navigationRows, rowIndex, revealPath, revealNode);
                        ImGui::Unindent(assetIndent);
                    }
                    ImGui::PopID();
                    if (depth) ImGui::Unindent(indent);
                }
                ImGui::Unindent();
            }
        }
        if (!context.interactionDisabled && !navigationRows.empty() && ImGui::IsWindowFocused() &&
            !ImGui::GetIO().WantTextInput && !ImGui::IsAnyItemActive() && !ImGui::GetDragDropPayload())
        {
            const auto current = std::ranges::find_if(navigationRows, [&](const NavigationRow& row) {
                return row.nodeIndex ? context.selection.IsNodeSelected(row.objectId, *row.nodeIndex)
                    : context.selection.SelectedObjectId() == row.objectId;
            });
            const auto end = navigationRows.end();
            auto destination = end;
            if (ImGui::Shortcut(ImGuiKey_UpArrow, ImGuiInputFlags_Repeat))
            {
                if (current != navigationRows.begin()) destination = std::prev(current);
            }
            else if (ImGui::Shortcut(ImGuiKey_DownArrow, ImGuiInputFlags_Repeat))
                destination = current == end ? navigationRows.begin() : std::next(current);
            else if (current != end)
            {
                const bool left = ImGui::Shortcut(ImGuiKey_LeftArrow);
                const bool right = ImGui::Shortcut(ImGuiKey_RightArrow);
                if (left || right)
                {
                    auto* storage = ImGui::GetStateStorage();
                    const bool open = current->treeId != 0 && storage->GetInt(current->treeId) != 0;
                    if (current->treeId != 0 && ((left && open) || (right && !open)))
                    {
                        storage->SetInt(current->treeId, right ? 1 : 0);
                        if (current->sceneBranch)
                        {
                            if (right) m_CollapsedParents.erase(current->objectId);
                            else m_CollapsedParents.insert(current->objectId);
                        }
                    }
                    else if (left && current->parentRow)
                        destination = navigationRows.begin() + static_cast<std::ptrdiff_t>(*current->parentRow);
                    else if (right && open && std::next(current) != end &&
                        std::next(current)->parentRow == static_cast<std::size_t>(current - navigationRows.begin()))
                        destination = std::next(current);
                }
            }
            if (destination != end)
            {
                if (destination->nodeIndex)
                {
                    const auto* owner = context.scene.FindObject(destination->objectId);
                    if (owner) context.selection.SelectNode(owner->id, *destination->nodeIndex, owner->modelPath);
                }
                else context.selection.SelectObject(destination->objectId);
                ImGui::SetScrollFromPosY(destination->localY, 0.5f);
            }
        }
        if (!filtering || lightMatches > 0)
        {
            if (changed && filtering) ImGui::SetNextItemOpen(true);
            if (EditorSectionHeader("Lights", ImGuiTreeNodeFlags_DefaultOpen))
            {
                ImGui::Indent();
                if (context.scene.HasDirectionalLight())
                    DrawLightEntry("Directional Light", directional.id, directional.enabled, context.selection, context.scene);
                if (lightMatches == 0) ImGui::TextDisabled("No lights.");
                for (const auto& light : context.scene.PointLights())
                    DrawLightEntry("Point Light", light.id, light.enabled, context.selection, context.scene);
                for (const auto& light : context.scene.SpotLights())
                    DrawLightEntry("Spot Light", light.id, light.enabled, context.selection, context.scene);
                ImGui::Unindent();
            }
        }
        ImGui::Separator();
        if (context.selection.SelectedNode())
            ImGui::TextWrapped("Node selected. F or double-click toggles focus. Select the model row for whole-instance editing.");
        if (!context.selection.SelectedObjectIds().empty())
        {
            if (ImGui::Button("Show selection")) m_SelectionVisibilityRequested = true;
            ImGui::SameLine();
            if (ImGui::Button("Hide selection")) m_SelectionVisibilityRequested = false;
        }
        const bool hasSelectedParent = SelectionIncludesSceneParent(context.scene, context.selection);
        ImGui::BeginDisabled(!CanDuplicateSceneSelection(context.scene, context.selection));
        if (ImGui::Button("Duplicate selection", ImVec2(-1, 0)))
            m_DuplicateSelectionRequested = true;
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip(hasSelectedParent ? "Duplicate selected objects and their descendants (Ctrl+D)." :
                "Duplicate at the same position (Ctrl+D), then use Move to separate the copy.");
        ImGui::EndDisabled();
        const auto& selectedNode = context.selection.SelectedNode();
        const auto* owner = selectedNode ? context.scene.FindObject(selectedNode->objectId) : nullptr;
        const bool canDeleteNode = owner && owner->sourceRevision && !owner->unresolvedSourceOverrides;
        ImGui::BeginDisabled(!canDeleteNode && !CanDeleteSceneSelection(context.scene, context.selection));
        if (ImGui::Button("Delete selection", ImVec2(-1, 0)))
            m_DeleteSelectionRequested = true;
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip(hasSelectedParent ? "Delete the selected objects and their descendants after confirmation." :
                "Remove the selected model node, model instance, or light (Delete). Undo restores it.");
        ImGui::EndDisabled();
        ImGui::EndDisabled();
        ImGui::PopStyleVar(2);
        if (m_ParentDrop && m_ParentDrop->parentId) m_CollapsedParents.erase(*m_ParentDrop->parentId);
        if (!renameRowDrawn) m_RenamingObject.reset();
        if (ImGui::BeginPopupContextWindow("##HierarchyActions",
                ImGuiPopupFlags_MouseButtonRight | ImGuiPopupFlags_NoOpenOverItems))
        {
            if (ImGui::MenuItem("Create Empty", nullptr, false, !context.interactionDisabled))
                m_CreateEmptyRequested = true;
            ImGui::EndPopup();
        }
        ImGui::End();
    }
}
