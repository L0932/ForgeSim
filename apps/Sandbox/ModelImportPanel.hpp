#pragma once

#include <ForgeSim/Assets/ModelAssetImport.hpp>
#include <imgui.h>

#include <optional>
#include <string>
#include <utility>

namespace ForgeSim::Sandbox
{
    // Owns only copy confirmation; filesystem mutation happens after the frame.
    class ModelImportPanel final
    {
    public:
        void Confirm(Assets::ModelImportPlan plan, std::filesystem::path root)
        {
            m_Plan = std::move(plan);
            m_Root = std::move(root);
        }
        [[nodiscard]] bool Pending() const noexcept { return m_Plan.has_value(); }
        [[nodiscard]] std::optional<std::filesystem::path> Draw()
        {
            if (!m_Plan) return std::nullopt;
            ImGui::OpenPopup("Copy model into project?");
            std::optional<std::filesystem::path> result;
            if (ImGui::BeginPopupModal("Copy model into project?", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
            {
                const auto text = [](const std::filesystem::path& path)
                { const auto bytes = path.generic_u8string(); return std::string{bytes.begin(), bytes.end()}; };
                ImGui::TextUnformatted("Copy the model and its dependencies into this project?");
                ImGui::TextWrapped("Source: %s", text(m_Plan->model).c_str());
                ImGui::TextWrapped("Project: %s", text(m_Root).c_str());
                ImGui::Text("Files: %llu (%.2f MiB)", static_cast<unsigned long long>(m_Plan->files.size()),
                    static_cast<double>(m_Plan->sourceBytes) / (1024.0 * 1024.0));
                ImGui::TextUnformatted("Existing assets will be kept. Undo removes the instance, not the files.");
                if (ImGui::Button("Copy and import"))
                {
                    result = m_Plan->model;
                    m_Plan.reset();
                    ImGui::CloseCurrentPopup();
                }
                ImGui::SameLine();
                if (ImGui::Button("Cancel"))
                {
                    m_Plan.reset();
                    ImGui::CloseCurrentPopup();
                }
                ImGui::EndPopup();
            }
            return result;
        }
    private:
        std::optional<Assets::ModelImportPlan> m_Plan;
        std::filesystem::path m_Root;
    };
}
