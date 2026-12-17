#pragma once

#include "EditorConsole.hpp"
#include <ForgeSim/Editor/AssetBrowserPanel.hpp>
#include "SceneLight.hpp"
#include <optional>
#include "BundledSamples.hpp"
#include "SamplePreview.hpp"

#include <array>
#include <filesystem>
#include <string>
#include <string_view>

namespace ForgeSim::Sandbox
{
    struct SceneFilePanelContext
    {
        std::string_view sceneName;
        std::string_view scenePath;
        std::string_view message;

        bool dirty = false;
        bool editingActive = false;
        bool navigationActive = false;
        bool confirmationPending = false;
        std::string_view pendingActionText;
        std::string_view recoveryMessage;
        std::string_view textureRecoveryDetails;
        bool canLocateModel = false;
        std::filesystem::path projectRoot;
    };

    enum class SceneFileAction
    {
        None,
        New,
        Open,
        ImportModel,
        ChooseProjectFolder,
        OpenSample,
        BrowseExternalSample,
        OpenExternalSample,
        Save,
        SaveAs,
        SaveAndContinue,
        DiscardAndContinue,
        LocateMissingAssets,
        LocateMissingModel,
        RetryMissingAssets,
        OpenWithTextureFallback,
        CancelPending
    };

    struct SceneFileRequest
    {
        SceneFileAction action = SceneFileAction::None;
        std::string path;
        bool allowTextureFallbacks = true;
        std::optional<SceneLightKind> createLight;
        bool createCube = false;
        bool createEmptyGroup = false;
    };

    struct SceneToolbarContext
    {
        bool actionsAllowed = false;
        bool hasScenePath = false;
        bool canUndo = false;
        bool canRedo = false;
        std::string_view sceneName;
        bool dirty = false;
    };

    struct SceneToolbarRequest
    {
        bool undo = false;
        bool redo = false;
    };

    class SceneFilePanel final
    {
    public:
        [[nodiscard]] bool ConsoleWantsKeyboard() const noexcept { return m_Console.WantsKeyboard() || m_SampleBrowserFocused || m_AssetBrowser.WantsKeyboard(); }

        [[nodiscard]] bool BlocksViewportNavigation() const noexcept
        {
            return m_Console.WantsKeyboard() || m_SampleBrowserFocused;
        }

        void RegisterConsoleCommand(std::string name, std::string description, std::string usage,
            std::size_t minimumArguments, std::size_t maximumArguments, ConsoleCommands::Handler handler)
        {
            m_Console.RegisterCommand(std::move(name), std::move(description), std::move(usage),
                minimumArguments, maximumArguments, std::move(handler));
        }

        void RevealAsset(std::filesystem::path path) { m_AssetBrowser.Reveal(std::move(path)); }

        void RefreshAssets() { m_AssetBrowser.Refresh(); }

        void DrawMenu(bool actionsAllowed, bool hasScenePath, bool hasDirectionalLight);
        void ResetSampleBrowserLayout();
        void SetExternalSamplePath(const std::filesystem::path& path);
        // Draw before creating the workspace dockspace.
        [[nodiscard]] SceneToolbarRequest DrawToolbar(const SceneToolbarContext& context);

        [[nodiscard]] SceneFileRequest Draw(
            const SceneFilePanelContext& context);

    private:
        void DrawSampleBrowser(bool actionsAllowed, SceneFileRequest& request);

        bool m_KeyboardControlsOpen = false;
        ImGuiTextFilter m_KeyboardControlsFilter;
        EditorConsole m_Console;
        Editor::AssetBrowserPanel m_AssetBrowser;
        std::optional<SceneLightKind> m_CreateLightRequest;
        bool m_CreateCubeRequest = false;
        bool m_CreateEmptyGroupRequest = false;
        SceneFileAction m_MenuAction = SceneFileAction::None;
        std::string m_SampleFilename;
        std::array<SamplePreview, BundledSamples.size()> m_SamplePreviews;
        bool m_SampleBrowserOpen = false;
        bool m_SampleBrowserFocused = false;
        bool m_ResetSampleBrowserLayout = false;
        bool m_AllowSampleTextureFallbacks = true;
        std::array<char, 4096> m_ExternalSamplePath{};
        std::string m_SampleBrowserMessage;
    };
}
