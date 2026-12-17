#include <ForgeSim/Editor/AssetBrowserPanel.hpp>
#include <ForgeSim/Editor/ModelAssetPayload.hpp>
#include "AssetBrowserIcons.hpp"
#include <imgui.h>
#include <ForgeSim/Platform/FileManager.hpp>
#include <stdexcept>

#include "AssetBrowserThumbnails.hpp"
#include <array>
#include <utility>

namespace ForgeSim::Editor
{
    struct AssetBrowserPanel::State
    {
        void DrawMenu();
        void Draw(const std::filesystem::path& root, bool interactionAllowed);
        void DrawFolder(const std::filesystem::path& folder, unsigned depth);
        void DrawEntry(const AssetBrowserEntry& entry, float width, bool tiles);
        AssetBrowser m_Browser;
        AssetBrowserThumbnails m_Thumbnails;
        std::filesystem::path m_ThumbnailRoot, m_Selected, m_RevealRequest;
        bool m_ScrollToSelection = false;
        std::array<char, 256> m_Search{};
        AssetBrowserFilter m_Filter = AssetBrowserFilter::All;
        std::string m_FileManagerError;
        bool m_ThumbnailView = true;
        bool m_Open = true;
        bool m_RefreshRequested = false;
        bool m_Focused = false;
        bool m_Hovered = false;
        bool m_ProjectFolderRequested = false;
    };

    AssetBrowserPanel::AssetBrowserPanel() : m_State(std::make_unique<State>()) {}
    AssetBrowserPanel::~AssetBrowserPanel() = default;

    void AssetBrowserPanel::DrawMenu() { m_State->DrawMenu(); }

    void AssetBrowserPanel::Draw(const std::filesystem::path& root, bool interactionAllowed)
    {
        m_State->Draw(root, interactionAllowed);
    }

    void AssetBrowserPanel::Reveal(std::filesystem::path path) { m_State->m_RevealRequest = std::move(path); }
    void AssetBrowserPanel::Refresh() noexcept { m_State->m_RefreshRequested = true; }

    bool AssetBrowserPanel::ConsumeProjectFolderRequest() noexcept
    {
        return std::exchange(m_State->m_ProjectFolderRequested, false);
    }

    bool AssetBrowserPanel::WantsKeyboard() const
    {
        // Retained tab focus must not suppress scene shortcuts after the mouse leaves.
        return m_State->m_Focused && m_State->m_Hovered;
    }

    void AssetBrowserPanel::State::DrawMenu()
    {
        if (ImGui::BeginMenu("View"))
        {
            ImGui::MenuItem("Asset Browser", nullptr, &m_Open);
            ImGui::EndMenu();
        }
    }

    void AssetBrowserPanel::State::DrawFolder(const std::filesystem::path& folder, unsigned depth)
    {
        const auto key = AssetBrowserText(folder);
        ImGui::PushID(key.c_str());
        auto flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth |
            ImGuiTreeNodeFlags_FramePadding;
        if (folder == m_Browser.Current()) flags |= ImGuiTreeNodeFlags_Selected;
        // Limit expansion and exclude aliases from the tree to prevent link cycles.
        if (depth >= 32) flags |= ImGuiTreeNodeFlags_Leaf;
        const auto name = folder == m_Browser.Root() ? std::string{"Project"} : AssetBrowserText(folder.filename());
        const bool open = ImGui::TreeNodeEx("folder", flags, " ");
        const auto row = ImGui::GetItemRectMin();
        const float iconSize = ImGui::GetFontSize();
        const float rowHeight = ImGui::GetItemRectSize().y;
        const float contentTop = row.y + std::max(0.0f, (rowHeight - iconSize) * .5f);
        const ImVec2 icon(row.x + ImGui::GetTreeNodeToLabelSpacing(), contentTop);
        DrawAssetBrowserIcon(icon, iconSize, AssetBrowserIcon::Folder);
        ImGui::GetWindowDrawList()->AddText(ImVec2(icon.x + iconSize + 5, icon.y),
            ImGui::GetColorU32(ImGuiCol_Text), name.c_str());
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

    void AssetBrowserPanel::State::DrawEntry(const AssetBrowserEntry& entry, float width, bool tiles)
    {
        const auto entryId = AssetBrowserText(entry.path);
        ImGui::PushID(entryId.c_str());
        ImGui::BeginDisabled(!entry.available);
        const auto position = ImGui::GetCursorScreenPos();
        const float height = tiles ? 96.0f + ImGui::GetTextLineHeight() : ImGui::GetFrameHeight();
        if (ImGui::Selectable("##Entry", entry.path == m_Selected, ImGuiSelectableFlags_AllowDoubleClick,
            ImVec2(width, height))) m_Selected = entry.path;
        if (m_ScrollToSelection && entry.path == m_Selected)
        {
            ImGui::SetScrollHereY();
            m_ScrollToSelection = false;
        }
        const bool hovered = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled);
        if (entry.directory && entry.available && hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
            m_Browser.Navigate(entry.path);
        if (entry.model && entry.available && ImGui::BeginDragDropSource())
        {
            const auto payload = EncodeModelAssetDrag(m_Browser.Root(), entry.path);
            ImGui::SetDragDropPayload(ModelAssetDragType, payload.data(), payload.size(), ImGuiCond_Once);
            ImGui::TextUnformatted(entry.name.c_str());
            ImGui::EndDragDropSource();
        }
        if (ImGui::BeginPopupContextItem("##AssetContext"))
        {
            m_Selected = entry.path;
            if (ImGui::MenuItem("Show in Explorer"))
            {
                m_FileManagerError.clear();
                try
                {
                    if (!m_Browser.Contains(entry.path))
                        throw std::runtime_error("This asset is unavailable. Refresh the Asset Browser.");
                    Platform::RevealInFileManager(entry.path);
                }
                catch (const std::exception& error) { m_FileManagerError = error.what(); }
            }
            ImGui::EndPopup();
        }
        ImGui::EndDisabled();
        const auto iconType = entry.directory ? AssetBrowserIcon::Folder : entry.model ? AssetBrowserIcon::Model :
            entry.image ? AssetBrowserIcon::Image : AssetBrowserIcon::File;
        const float iconSize = tiles ? std::clamp(width - 8, 16.0f, 72.0f) : ImGui::GetFontSize();
        const ImVec2 iconPosition(position.x + (tiles ? std::max(0.0f, (width - iconSize) * .5f) : 3),
            position.y + (tiles ? 8 : ImGui::GetStyle().FramePadding.y));
        const auto* preview = entry.image && entry.available ? m_Thumbnails.Request(entry.path, m_Browser.Root()) : nullptr;
        auto* draw = ImGui::GetWindowDrawList();
        if (preview && preview->texture)
        {
            const float w = preview->aspect >= 1 ? iconSize : iconSize * preview->aspect;
            const float h = preview->aspect >= 1 ? iconSize / preview->aspect : iconSize;
            const ImVec2 low(iconPosition.x + (iconSize - w) * .5f, iconPosition.y + (iconSize - h) * .5f);
            const ImVec2 high(low.x + w, low.y + h);
            for (float y = low.y; y < high.y; y += 8)
            for (float x = low.x; x < high.x; x += 8)
            {
                const bool dark = (static_cast<int>((x - low.x) / 8) + static_cast<int>((y - low.y) / 8)) % 2 != 0;
                draw->AddRectFilled(ImVec2(x, y), ImVec2(std::min(x + 8, high.x), std::min(y + 8, high.y)),
                    ImGui::GetColorU32(dark ? ImGuiCol_FrameBg : ImGuiCol_WindowBg));
            }
            draw->AddImage(ImTextureRef{static_cast<ImTextureID>(preview->texture->Handle())}, low, high);
        }
        else DrawAssetBrowserIcon(iconPosition, iconSize, iconType);
        const float textLeft = tiles ? position.x + 4 : iconPosition.x + iconSize + 6;
        const float textRight = position.x + width - 4;
        const float availableTextWidth = std::max(0.0f, textRight - textLeft);
        std::string label = entry.name;
        float labelWidth = ImGui::CalcTextSize(label.c_str(), nullptr, false).x;
        if (labelWidth > availableTextWidth)
        {
            constexpr const char* ellipsis = "...";
            std::size_t end = entry.name.size();
            do
            {
                if (end > 0)
                {
                    --end;
                    // Remove one complete UTF-8 code point, never part of it.
                    while (end > 0 && (static_cast<unsigned char>(entry.name[end]) & 0xC0) == 0x80) --end;
                }
                label = entry.name.substr(0, end) + ellipsis;
                labelWidth = ImGui::CalcTextSize(label.c_str(), nullptr, false).x;
            } while (end > 0 && labelWidth > availableTextWidth);
            if (labelWidth > availableTextWidth) { label.clear(); labelWidth = 0; }
        }
        const ImVec2 textPosition(tiles ? position.x + (width - labelWidth) * .5f : textLeft,
            tiles ? position.y + 88 : iconPosition.y);
        draw->PushClipRect(ImVec2(textLeft, textPosition.y),
            ImVec2(std::max(textLeft, textRight), position.y + height), true);
        draw->AddText(textPosition, ImGui::GetColorU32(entry.available ? ImGuiCol_Text : ImGuiCol_TextDisabled), label.c_str());
        draw->PopClipRect();
        if (hovered)
        {
            ImGui::BeginTooltip();
            ImGui::TextUnformatted(entry.name.c_str());
            ImGui::TextUnformatted(entry.available ? entryId.c_str() : "Unavailable or outside the active asset root.");
            if (entry.image && entry.available)
                ImGui::TextWrapped("%s", preview ? preview->message.empty() ? "Image preview" : preview->message.c_str() : "Loading preview...");
            ImGui::EndTooltip();
        }
        ImGui::PopID();
    }

    void AssetBrowserPanel::State::Draw(const std::filesystem::path& root, bool interactionAllowed)
    {
        m_Focused = false;
        m_Hovered = false;
        if (root != m_ThumbnailRoot)
        {
            m_ThumbnailRoot = root;
            m_Thumbnails.Reset();
            m_Selected.clear();
            m_Search.fill(0);
            m_Filter = AssetBrowserFilter::All;
            m_FileManagerError.clear();
        }
        m_Browser.SetRoot(root);
        if (m_RefreshRequested)
        {
            m_Browser.Refresh();
            m_Thumbnails.Reset();
            m_RefreshRequested = false;
        }
        if (!m_RevealRequest.empty())
        {
            m_Open = true;
            ImGui::SetNextWindowFocus();
            std::error_code error;
            if (m_Browser.Contains(m_RevealRequest) &&
                std::filesystem::is_regular_file(m_RevealRequest, error) && !error &&
                m_Browser.Navigate(m_RevealRequest.parent_path()))
            {
                m_Selected = m_Browser.Current() / m_RevealRequest.filename();
                m_Search.fill(0);
                m_Filter = AssetBrowserFilter::All;
                m_FileManagerError.clear();
                m_ScrollToSelection = true;
            }
            else m_FileManagerError = "Source file is unavailable in the active project.";
            m_RevealRequest.clear();
        }
        if (!m_Open) return;
        m_Thumbnails.BeginFrame();
        ImGui::SetNextWindowSize(ImVec2(720, 320), ImGuiCond_FirstUseEver);
        if (ImGui::Begin("Asset Browser", &m_Open))
        {
            m_Focused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
            m_Hovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows);
            ImGui::BeginDisabled(!interactionAllowed);
            // Use the theme's accent colors and an outline to distinguish project
            // setup from the browser's ordinary navigation/view controls.
            ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_Header));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImGui::GetStyleColorVec4(ImGuiCol_HeaderHovered));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImGui::GetStyleColorVec4(ImGuiCol_HeaderActive));
            ImGui::PushStyleColor(ImGuiCol_Border, ImGui::GetStyleColorVec4(ImGuiCol_HeaderHovered));
            ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
            if (ImGui::Button("Choose Project Folder...")) m_ProjectFolderRequested = true;
            ImGui::PopStyleVar();
            ImGui::PopStyleColor(4);
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                ImGui::SetTooltip("Set the project folder shown here and used for imported assets.\n"
                    "Choose it in a new scene before adding objects.\n"
                    "Moving an existing scene to another project requires asset transfer.");
            ImGui::SameLine(0.0f, ImGui::GetStyle().ItemSpacing.x * 2.0f);
            if (ImGui::Button("Refresh")) { m_Browser.Refresh(); m_Thumbnails.Reset(); }
            ImGui::SameLine();
            if (ImGui::Button(m_ThumbnailView ? "List" : "Thumbnails")) m_ThumbnailView = !m_ThumbnailView;
            if (!m_FileManagerError.empty()) ImGui::TextWrapped("%s", m_FileManagerError.c_str());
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
                    // Compact search belongs to the file panel, aligned with its first tile.
                    const float fontSize = ImGui::GetFontSize();
                    const float groupWidth = std::min(fontSize * 22.0f, ImGui::GetContentRegionAvail().x);
                    const float frameHeight = ImGui::GetFrameHeight();
                    const float spacing = ImGui::GetStyle().ItemSpacing.x;
                    const float inputWidth = std::max(1.0f, groupWidth - frameHeight - spacing);
                    const auto padding = ImGui::GetStyle().FramePadding;
                    ImGui::SetNextItemWidth(inputWidth);
                    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(padding.x + fontSize, padding.y));
                    ImGui::InputTextWithHint("##AssetSearch", "Search assets...", m_Search.data(), m_Search.size());
                    ImGui::PopStyleVar();
                    const auto low = ImGui::GetItemRectMin();
                    const auto high = ImGui::GetItemRectMax();
                    const float radius = fontSize * 0.24f;
                    const ImVec2 center(low.x + padding.x + fontSize * 0.37f, (low.y + high.y) * 0.5f - radius * 0.2f);
                    auto* searchDraw = ImGui::GetWindowDrawList();
                    const auto color = ImGui::GetColorU32(ImGuiCol_TextDisabled);
                    searchDraw->PushClipRect(low, high, true);
                    searchDraw->AddCircle(center, radius, color, 16, std::max(1.0f, fontSize * 0.08f));
                    searchDraw->AddLine(ImVec2(center.x + radius * 0.7f, center.y + radius * 0.7f),
                        ImVec2(center.x + radius * 1.6f, center.y + radius * 1.6f), color,
                        std::max(1.0f, fontSize * 0.08f));
                    searchDraw->PopClipRect();
                    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Search names in this folder and its subfolders. Use Project to search everything.");
                    ImGui::SameLine();
                    if (ImGui::Button("x##ClearAssetSearch", ImVec2(frameHeight, frameHeight))) m_Search.fill(0);
                    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Clear search");
                    const float nextFilterX = ImGui::GetItemRectMax().x - ImGui::GetWindowPos().x + spacing;
                    const float filterRight = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;
                    if (filterRight - nextFilterX >= frameHeight) ImGui::SameLine();
                    const bool filtered = m_Filter != AssetBrowserFilter::All;
                    if (filtered)
                        ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_Header));
                    if (ImGui::Button("##AssetTypeFilter", ImVec2(frameHeight, frameHeight)))
                        ImGui::OpenPopup("##AssetTypeFilterMenu");
                    if (filtered) ImGui::PopStyleColor();
                    const auto filterLow = ImGui::GetItemRectMin();
                    const float inset = frameHeight * 0.24f;
                    const float left = filterLow.x + inset, right = filterLow.x + frameHeight - inset;
                    const float top = filterLow.y + inset, middle = filterLow.y + frameHeight * 0.54f;
                    const float stem = frameHeight * 0.08f, centerX = filterLow.x + frameHeight * 0.5f;
                    const float bottom = filterLow.y + frameHeight - inset;
                    const ImVec2 funnel[] = {{left, top}, {right, top}, {centerX + stem, middle},
                        {centerX + stem, bottom - stem}, {centerX - stem, bottom}, {centerX - stem, middle}};
                    ImGui::GetWindowDrawList()->AddPolyline(funnel, 6, ImGui::GetColorU32(ImGuiCol_Text),
                        ImDrawFlags_Closed, std::max(1.0f, fontSize * 0.08f));
                    constexpr const char* filterLabels[] = {
                        "All files", "Models (.glb/.gltf)", "GLB (.glb)", "glTF (.gltf)",
                        "Textures", "HDR (.hdr)", "Scenes (.scene.json)"};
                    if (ImGui::IsItemHovered())
                        ImGui::SetTooltip("File type: %s", filterLabels[static_cast<int>(m_Filter)]);
                    if (ImGui::BeginPopup("##AssetTypeFilterMenu"))
                    {
                        ImGui::TextUnformatted("File type");
                        ImGui::Separator();
                        for (int index = 0; index < 7; ++index)
                            if (ImGui::MenuItem(filterLabels[index], nullptr,
                                static_cast<int>(m_Filter) == index))
                                m_Filter = static_cast<AssetBrowserFilter>(index);
                        ImGui::EndPopup();
                    }
                    if (ImGui::BeginChild("##Files", ImVec2(0, 0)))
                    {
                        const bool searching = m_Search[0] != '\0';
                        const auto& listing = m_Browser.Search(m_Search.data(), m_Filter);
                        if (searching || m_Filter != AssetBrowserFilter::All)
                            ImGui::Text("%zu items (including folders)", listing.entries.size());
                        if (!listing.error.empty()) ImGui::TextWrapped("%s", listing.error.c_str());
                        if (listing.entries.empty() && listing.error.empty())
                            ImGui::TextUnformatted(searching || m_Filter != AssetBrowserFilter::All ? "No assets match the current search and type filter." : "This folder is empty.");
                        const float available = ImGui::GetContentRegionAvail().x;
                        const int columns = m_ThumbnailView ? std::max(1, static_cast<int>(available / 108.0f)) : 1;
                        const int count = static_cast<int>(listing.entries.size());
                        const int rows = (count + columns - 1) / columns;
                        const float height = m_ThumbnailView ? 96.0f + ImGui::GetTextLineHeight() : ImGui::GetFrameHeight();
                        if (ImGui::BeginTable("##AssetItems", columns, ImGuiTableFlags_SizingStretchSame))
                        {
                            ImGuiListClipper clipper;
                            clipper.Begin(rows);
                            if (m_ScrollToSelection)
                            {
                                const auto selected = std::ranges::find(listing.entries, m_Selected, &AssetBrowserEntry::path);
                                if (selected != listing.entries.end())
                                    clipper.IncludeItemByIndex(static_cast<int>(selected - listing.entries.begin()) / columns);
                                else m_ScrollToSelection = false;
                            }
                            while (clipper.Step()) for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row)
                            {
                                ImGui::TableNextRow(ImGuiTableRowFlags_None, height);
                                for (int column = 0; column < columns; ++column)
                                {
                                    const int index = row * columns + column;
                                    if (index >= count) break;
                                    ImGui::TableSetColumnIndex(column);
                                    DrawEntry(listing.entries[static_cast<std::size_t>(index)],
                                        ImGui::GetContentRegionAvail().x, m_ThumbnailView);
                                }
                            }
                            ImGui::EndTable();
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
