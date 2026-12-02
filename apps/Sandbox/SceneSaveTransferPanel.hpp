#pragma once
#include "SceneAssetTransfer.hpp"
#include "SceneSaveDestination.hpp"
#include <imgui.h>
#include <optional>
#include <utility>

namespace ForgeSim::Sandbox
{
    struct SceneSaveTransferRequest
    {
        SceneDocument document;
        SceneAssetTransferPlan plan;
        SceneSaveDestination destination;
        bool clearHistory = false;
        bool continuePending = false;
    };
    enum class SceneSaveTransferChoice { None, Confirm, ChooseLocation, Cancel };

    class SceneSaveTransferPanel final
    {
    public:
        void Open(SceneSaveTransferRequest request)
        {
            m_Request = std::move(request);
            m_ManifestConsent = false;
            m_HistoryConsent = false;
        }
        [[nodiscard]] bool Pending() const noexcept { return m_Request.has_value(); }
        [[nodiscard]] SceneSaveTransferRequest Take()
        {
            auto request = std::move(*m_Request);
            m_Request.reset();
            return request;
        }
        [[nodiscard]] SceneSaveTransferChoice Draw()
        {
            if (!m_Request) return SceneSaveTransferChoice::None;
            ImGui::OpenPopup("Copy scene assets and save?");
            ImGui::SetNextWindowSize(ImVec2(640, 0), ImGuiCond_Appearing);
            auto choice = SceneSaveTransferChoice::None;
            if (ImGui::BeginPopupModal("Copy scene assets and save?", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
            {
                const auto text = [](const std::filesystem::path& path)
                { const auto bytes = path.generic_u8string(); return std::string{bytes.begin(), bytes.end()}; };
                ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 600);
                ImGui::TextWrapped("This save uses a different project. Copy the required assets before saving?");
                ImGui::TextWrapped("Source: %s", text(m_Request->plan.sourceRoot).c_str());
                ImGui::TextWrapped("Destination project: %s", text(m_Request->destination.root).c_str());
                ImGui::TextWrapped("Scene: %s", text(m_Request->destination.scenePath).c_str());
                ImGui::Text("%llu models, %llu files, %.2f MiB",
                    static_cast<unsigned long long>(m_Request->plan.modelCount),
                    static_cast<unsigned long long>(m_Request->plan.files.size()),
                    static_cast<double>(m_Request->plan.sourceBytes) / (1024.0 * 1024.0));
                ImGui::TextWrapped("Source assets stay unchanged. Copies use a new destination folder.");
                if (m_Request->destination.createManifest)
                    ImGui::Checkbox("Create ForgeSim.project.json in the destination project", &m_ManifestConsent);
                if (m_Request->clearHistory)
                {
                    ImGui::TextWrapped("Transferring keeps the current scene and selection, but cannot retain edits that reference the old project.");
                    ImGui::Checkbox("Clear undo/redo history after saving", &m_HistoryConsent);
                }
                ImGui::BeginDisabled((m_Request->destination.createManifest && !m_ManifestConsent) ||
                    (m_Request->clearHistory && !m_HistoryConsent));
                if (ImGui::Button("Copy required assets and save")) choice = SceneSaveTransferChoice::Confirm;
                if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled) &&
                    ((m_Request->destination.createManifest && !m_ManifestConsent) ||
                     (m_Request->clearHistory && !m_HistoryConsent)))
                    ImGui::SetTooltip("Confirm the project creation and history options above before saving.");
                ImGui::EndDisabled();
                if (ImGui::Button("Choose another save location...")) choice = SceneSaveTransferChoice::ChooseLocation;
                ImGui::SameLine();
                if (ImGui::Button("Cancel")) choice = SceneSaveTransferChoice::Cancel;
                ImGui::PopTextWrapPos();
                if (choice != SceneSaveTransferChoice::None) ImGui::CloseCurrentPopup();
                ImGui::EndPopup();
            }
            return choice;
        }
    private:
        std::optional<SceneSaveTransferRequest> m_Request;
        bool m_ManifestConsent = false;
        bool m_HistoryConsent = false;
    };
}
