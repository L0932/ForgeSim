#include <ForgeSim/Editor/EditorWorkspace.hpp>
#include <imgui_internal.h>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>

namespace
{
    namespace fs = std::filesystem;

    void Require(bool condition, const char* message)
    {
        if (!condition) throw std::runtime_error(message);
    }

    void RunSession(const fs::path& directory, bool firstRun)
    {
        ForgeSim::Editor::EditorWorkspace workspace;
        std::unique_ptr<ImGuiContext, decltype(&ImGui::DestroyContext)> context(
            ImGui::CreateContext(), ImGui::DestroyContext);
        auto& io = ImGui::GetIO();
        io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
        io.DisplaySize = {1280, 720};
        workspace.Initialize(directory, directory / "missing.ttf");
        const auto expected = (directory / "imgui.ini").generic_u8string();
        Require(io.IniFilename && std::string(expected.begin(), expected.end()) == io.IniFilename,
            "Wrong layout filename");
        if (!firstRun)
            Require(ImGui::GetStyle().Colors[ImGuiCol_WindowBg].x > 0.7f, "Light theme not loaded");

        unsigned char* pixels;
        int width, height;
        io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
        const auto frame = [&](bool presenting, bool expectDefault)
        {
            ImGui::NewFrame();
            bool toolbar = false;
            const bool applied = workspace.Draw([&] { toolbar = true; }, presenting);
            for (const char* name : {"Scene", "Hierarchy", "Inspector", "Asset Browser",
                                     "Console###Scene File", "ForgeSim Debug"})
            {
                ImGui::Begin(name);
                ImGui::End();
            }
            ImGui::Render();
            Require(applied == expectDefault, "Unexpected default layout rebuild");
            Require(toolbar == (firstRun && !presenting), "Unexpected toolbar visibility");
        };
        frame(false, firstRun);
        frame(true, false);
        frame(false, false);
        const auto scene = ImGui::FindWindowByName("Scene")->DockId;
        const auto browser = ImGui::FindWindowByName("Asset Browser")->DockId;
        Require(scene && browser && scene != browser, "Missing separate browser dock");
        Require(browser == ImGui::FindWindowByName("Console###Scene File")->DockId,
            "Console and browser should share a dock");
        ImGui::SaveIniSettingsToDisk(io.IniFilename);
    }
}

int main()
{
    const auto directory = fs::temp_directory_path() / ("ForgeSimWorkspace-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    try
    {
        Require(fs::create_directory(directory), "Cannot create temporary settings directory");
        RunSession(directory, true);
        std::ofstream(directory / "editor-theme.json") << R"({"version":1,"theme":"Light"})";
        std::ofstream(directory / "editor-view.json") << R"({"version":1,"showMainToolbar":false})";
        RunSession(directory, false);
        fs::remove_all(directory);
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << " in " << directory << '\n';
        return 1;
    }
}
