#include "AssetBrowserPanel.hpp"
#include "ModelAssetDrag.hpp"
#include <imgui.h>

namespace ForgeSim::Sandbox
{
    void AssetBrowserPanel::DrawMenu()
    {
        if (ImGui::BeginMenu("View"))
        {
            ImGui::MenuItem("Asset Browser", nullptr, &m_Open);
            ImGui::EndMenu();
        }
    }

    void AssetBrowserPanel::DrawFolder(const std::filesystem::path& folder, unsigned depth)
    {
        const auto key = AssetBrowserText(folder);
        ImGui::PushID(key.c_str());
        auto flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth;
        if (folder == m_Browser.Current()) flags |= ImGuiTreeNodeFlags_Selected;
        // Limit expansion and exclude aliases from the tree to prevent link cycles.
        if (depth >= 32) flags |= ImGuiTreeNodeFlags_Leaf;
        const auto name = folder == m_Browser.Root() ? std::string{"Project"} : AssetBrowserText(folder.filename());
        const bool open = ImGui::TreeNodeEx("folder", flags, "[Folder] %s", name.c_str());
        if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen()) m_Browser.Navigate(folder);
        if (open)
        {
            if (depth < 32)
            {
                const auto& listing = m_Browser.Listing(folder);
                for (const auto& entry : listing.entries)
                {
                    std::error_code error;
                    const auto resolved = std::filesystem::canonical(entry.path, error);
                    if (entry.directory && entry.available && !error && resolved == entry.path)
                        DrawFolder(entry.path, depth + 1);
                }
                if (!listing.error.empty()) ImGui::TextWrapped("%s", listing.error.c_str());
            }
            ImGui::TreePop();
        }
        ImGui::PopID();
    }

    void AssetBrowserPanel::Draw(const std::filesystem::path& root, bool interactionAllowed)
    {
        m_Focused = false;
        m_Browser.SetRoot(root);
        if (!m_Open) return;
        ImGui::SetNextWindowSize(ImVec2(720, 320), ImGuiCond_FirstUseEver);
        if (ImGui::Begin("Asset Browser", &m_Open))
        {
            m_Focused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
            ImGui::BeginDisabled(!interactionAllowed);
            if (ImGui::Button("Refresh")) m_Browser.Refresh();
            ImGui::SameLine();
            ImGui::TextWrapped("Asset root: %s", AssetBrowserText(root).c_str());
            if (!m_Browser.Error().empty()) ImGui::TextWrapped("%s", m_Browser.Error().c_str());
            if (!m_Browser.Root().empty())
            {
                ImGui::BeginDisabled(m_Browser.Current() == m_Browser.Root());
                if (ImGui::Button("Up")) m_Browser.Navigate(m_Browser.Current().parent_path());
                ImGui::EndDisabled();
                ImGui::SameLine();
                if (ImGui::SmallButton("Project")) m_Browser.Navigate(m_Browser.Root());
                auto breadcrumb = m_Browser.Root();
                const auto relative = m_Browser.Current().lexically_relative(m_Browser.Root());
                for (const auto& component : relative)
                {
                    if (component == ".") continue;
                    breadcrumb /= component;
                    ImGui::SameLine();
                    ImGui::TextUnformatted("/");
                    ImGui::SameLine();
                    const auto id = AssetBrowserText(breadcrumb);
                    ImGui::PushID(id.c_str());
                    if (ImGui::SmallButton(AssetBrowserText(component).c_str())) m_Browser.Navigate(breadcrumb);
                    ImGui::PopID();
                }
                if (ImGui::BeginTable("##AssetLayout", 2, ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInnerV))
                {
                    ImGui::TableSetupColumn("Folders", ImGuiTableColumnFlags_WidthFixed, 210);
                    ImGui::TableSetupColumn("Files", ImGuiTableColumnFlags_WidthStretch);
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    if (ImGui::BeginChild("##Folders", ImVec2(0, 0))) DrawFolder(m_Browser.Root(), 0);
                    ImGui::EndChild();
                    ImGui::TableNextColumn();
                    if (ImGui::BeginChild("##Files", ImVec2(0, 0)))
                    {
                        const auto& listing = m_Browser.Listing(m_Browser.Current());
                        if (!listing.error.empty()) ImGui::TextWrapped("%s", listing.error.c_str());
                        if (listing.entries.empty() && listing.error.empty()) ImGui::TextUnformatted("This folder is empty.");
                        ImGuiListClipper clipper;
                        clipper.Begin(static_cast<int>(listing.entries.size()));
                        while (clipper.Step()) for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i)
                        {
                            const auto& entry = listing.entries[static_cast<std::size_t>(i)];
                            const auto entryId = AssetBrowserText(entry.path);
                            ImGui::PushID(entryId.c_str());
                            ImGui::BeginDisabled(!entry.available);
                            const auto label = std::string(entry.directory ? "[Folder] " : entry.model ? "[Model] " : "[File] ") + entry.name;
                            ImGui::Selectable(label.c_str(), false, ImGuiSelectableFlags_AllowDoubleClick);
                            if (entry.directory && entry.available && ImGui::IsItemHovered() &&
                                ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) m_Browser.Navigate(entry.path);
                            if (entry.model && entry.available && ImGui::BeginDragDropSource())
                            {
                                const auto payload = EncodeModelAssetDrag(m_Browser.Root(), entry.path);
                                ImGui::SetDragDropPayload(ModelAssetDragType, payload.data(), payload.size(), ImGuiCond_Once);
                                ImGui::TextUnformatted(entry.name.c_str());
                                ImGui::EndDragDropSource();
                            }
                            ImGui::EndDisabled();
                            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                                ImGui::SetTooltip("%s", entry.available ? AssetBrowserText(entry.path).c_str() :
                                    "Unavailable or points outside the active asset root.");
                            ImGui::PopID();
                        }
                    }
                    ImGui::EndChild();
                    ImGui::EndTable();
                }
            }
            ImGui::EndDisabled();
        }
        ImGui::End();
    }
}
