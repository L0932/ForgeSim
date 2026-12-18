#include "ModelDropPlacement.hpp"
#include "ModelImportPanel.hpp"
#include "SceneSaveTransferPanel.hpp"
#include "ModelImportLocation.hpp"
#include "ProjectFolder.hpp"
#include "SceneAssetPath.hpp"
#include "FreeCameraController.hpp"
#include "BundledSamples.hpp"
#include "ExternalSample.hpp"
#include "SceneAssetRoot.hpp"
#include "SceneAssetRecovery.hpp"
#include "ConsoleProjectRoot.hpp"
#include "ConsoleTextureFallback.hpp"
#include "ConsoleImageCache.hpp"
#include "ConsoleLoadingDiagnostics.hpp"
#include "LightDebugLayout.hpp"
#include "FocusDistanceNavigation.hpp"
#include "GridScaleOverlay.hpp"
#include "GridPrecisionNavigation.hpp"
#include "LightPicking.hpp"
#include "SandboxApplication.hpp"
#include "SandboxPaths.hpp"
#include "SceneCameraFraming.hpp"
#include "SceneCameraState.hpp"
#include "SceneEnvironment.hpp"
#include "PlayerExport.hpp"
#include "EnvironmentImageImport.hpp"
#include "ImportHeightImage.hpp"
#include "SceneDocumentIO.hpp"
#include "SceneHierarchyTransforms.hpp"
#include "SceneFilePanel.hpp"
#include "SceneHierarchyPanel.hpp"
#include "SceneInspectorPanel.hpp"
#include "SceneTransformEditor.hpp"
#include "SceneViewportPanel.hpp"
#include "ScreenshotTools.hpp"
#include "SceneSelection.hpp"
#include "SelectionFocus.hpp"
#include "SelectionFocusToggle.hpp"
#include "SelectionOrbitController.hpp"
#include "SceneSelectionValidation.hpp"
#include "TransformEditorUIState.hpp"
#include "ViewportSelectionController.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

#include <glm/mat4x4.hpp>
#include <glm/trigonometric.hpp>
#include <glm/vec3.hpp>

#include <ForgeSim/Core/FixedStepScheduler.hpp>
#include <ForgeSim/Core/RuntimeDiagnostics.hpp>
#include <ForgeSim/Core/Log.hpp>
#include <ForgeSim/Core/Timer.hpp>
#include <ForgeSim/Assets/GltfLoader.hpp>
#include <ForgeSim/Assets/ModelAssetImport.hpp>
#include <ForgeSim/Editor/AssetBrowser.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <ForgeSim/Platform/FileDialogs.hpp>
#include <ForgeSim/Platform/InputState.hpp>
#include <ForgeSim/Renderer/PerspectiveCamera.hpp>

namespace ForgeSim::Sandbox
{
    namespace
    {
        void PresentLoadingFrame(Platform::GlfwWindow& window, SandboxDebugUI& ui,
            const Assets::GltfLoadProgress& progress)
        {
            window.PollEvents();
            const auto extent = window.GetFramebufferExtent();
            if (extent.width > 0 && extent.height > 0)
            {
                ui.DrawLoadingFrame(progress, extent.width, extent.height);
                window.SwapBuffers();
            }
        }

        SandboxRendererSpecification InitialRendererSpecification(
            const SandboxApplicationSpecification& specification,
            Platform::GlfwWindow& window, SandboxDebugUI& ui)
        {
            auto renderer = specification.rendererSpec;
            renderer.backgroundFaceSize = specification.initialScene
                ? specification.initialScene->rendering.backgroundFaceSize : EnvironmentBackgroundQuality::DefaultFaceSize;
            if (specification.initialScene)
            {
                renderer.environmentFilename = ResolveSceneEnvironment(
                    specification.initialScene->rendering,
                    specification.projectRoot.value_or(BundledAssetDirectory().parent_path()),
                    BundledAssetDirectory() / "environments");
            }
            renderer.drawStartupProgress = [&window, &ui](const Assets::GltfLoadProgress& progress)
            {
                PresentLoadingFrame(window, ui, progress);
            };
            window.Show();
            renderer.drawStartupProgress({"Starting ForgeSim", Assets::GltfProgressPhase::Started,
                0, std::nullopt, std::chrono::milliseconds{0}});
            return renderer;
        }

        void PresentStartupError(Platform::GlfwWindow& window, SandboxDebugUI& ui,
            std::string_view message)
        {
            window.Show();
            const Assets::GltfLoadProgress failed{"Startup failed", Assets::GltfProgressPhase::Started,
                0, std::nullopt, std::chrono::milliseconds{0}};
            while (!window.ShouldClose())
            {
                window.PollEvents();
                if (window.ShouldClose())
                    break;
                const auto extent = window.GetFramebufferExtent();
                if (extent.width <= 0 || extent.height <= 0)
                {
                    std::this_thread::sleep_for(std::chrono::milliseconds{16});
                    continue;
                }
                const bool dismissed = ui.DrawLoadingFrame(failed, extent.width, extent.height,
                    message);
                window.SwapBuffers();
                if (dismissed)
                    break;
            }
        }

        SandboxRenderer CreateInitialRenderer(
            const SandboxApplicationSpecification& specification,
            Platform::GlfwWindow& window, SandboxDebugUI& ui)
        {
            try
            {
                return SandboxRenderer{InitialRendererSpecification(specification, window, ui)};
            }
            catch (const std::exception& exception)
            {
                PresentStartupError(window, ui, exception.what());
                throw;
            }
        }
    }

    void SandboxApplication::ShowStartupError(
        const Platform::WindowSpecification& specification, std::string_view message)
    {
        Platform::GlfwWindow window{specification};
        SandboxDebugUI ui{window};
        PresentStartupError(window, ui, message);
    }

	SandboxApplication::SandboxApplication(
		const SandboxApplicationSpecification& spec)
		: m_Window(spec.windowSpec)
		, m_DebugUI(m_Window)
		, m_Renderer(CreateInitialRenderer(spec, m_Window, m_DebugUI))
		, m_LoadedScene(spec.initialScene.has_value())
        , m_ExplicitSceneRoot(spec.explicitSceneRoot)
	{
		const std::filesystem::path projectRoot =
			std::filesystem::weakly_canonical(
				std::filesystem::absolute(
					spec.projectRoot.value_or(
						BundledAssetDirectory().parent_path())));

		SandboxScene initialScene =
			spec.initialScene
			? SandboxScene{ *spec.initialScene }
		: SandboxScene{};

		if (!m_LoadedScene)
		{
			SandboxObject& object =
				initialScene.Objects().front();

			const std::u8string name =
				m_Renderer.ObjectModelPath()
				.stem().generic_u8string();

			object.name.assign(name.begin(), name.end());

			const std::u8string reference =
				m_Renderer.ObjectModelPath()
				.lexically_relative(projectRoot)
				.generic_u8string();

			object.modelPath.assign(
				reference.begin(),
				reference.end());

			initialScene.MainDirectionalLight().position =
				CalculateInitialLightAnchor(
					m_Renderer.ObjectLocalBounds());
		}

		SceneDocument document = initialScene.ToDocument();

		if (!m_LoadedScene)
		{
			const std::u8string modelName =
				m_Renderer.ObjectModelPath().filename().generic_u8string();

			document.name.assign(
				modelName.begin(),
				modelName.end());
		}

		m_EditorSession = std::make_unique<EditorSession>(
			document,
			projectRoot,
			spec.scenePath,
			DefaultSceneDirectory());

        m_Renderer.LoadSceneModels(projectRoot, m_EditorSession->Scene().Objects(),
            ResolveSceneEnvironment(m_EditorSession->Scene().RenderingSettings(), projectRoot,
                BundledAssetDirectory() / "environments"), {}, std::nullopt, true, {},
            m_Renderer.EnvironmentBackgroundFaceSize());
        m_EditorSession->ResetChangeBaseline();

		Core::LogInfo(
			"Scene project root: " + projectRoot.string());
        Core::LogInfo("Scene loaded: " + m_EditorSession->DisplayName());
	}

	void SandboxApplication::Run(std::optional<std::chrono::steady_clock::time_point> startupStart)
	{
		if (m_RunAttempted)
		{
			throw std::logic_error(
				"Run() can only be called once per application instance.");
		}

		m_RunAttempted = true;
		bool firstFramePresented = false;
		
		SandboxScene& scene = m_EditorSession->Scene();

        RefreshSceneObjectTransforms(scene.Objects());
		m_Window.Show();

		const Renderer::AxisAlignedBoundingBox bounds =
			CalculateSceneBounds(
				scene.Objects(),
				m_Renderer.ObjectLocalBounds());

		const glm::vec3 modelCenter =
			(bounds.minimum + bounds.maximum) * 0.5f;

		const float modelRadius =
			std::max(
				glm::length(bounds.maximum - bounds.minimum) * 0.5f,
				0.001f);

		const auto initialExtent =
			m_Window.GetFramebufferExtent();

		const float initialAspectRatio =
			initialExtent.IsDrawable()
			? static_cast<float>(initialExtent.width) /
			static_cast<float>(initialExtent.height)
			: 1.0f;

		const Renderer::AxisAlignedBoundingBox emptySceneBounds{
			.minimum = glm::vec3{ -1.0f },
			.maximum = glm::vec3{ 1.0f }
		};

        SceneCameraFraming initialFraming = scene.Objects().empty()
            ? CreateEmptySceneCameraFraming(initialAspectRatio)
            : CreateSceneCameraFraming(bounds, initialAspectRatio);

		Renderer::PerspectiveCamera camera =
			std::move(initialFraming.camera);

		FreeCameraController cameraController =
			std::move(initialFraming.controller);

		SceneSelection selection;
		ViewportSelectionController selectionController;
		SceneTransformEditor transformEditor;

		ForgeSim::Core::Timer timer;
		ForgeSim::Core::RuntimeDiagnostics runtimeDiagnostics;

		std::optional<
			ForgeSim::Core::RuntimeDiagnosticsSnapshot>
			latestDiagnosticsSnapshot;

		using FixedStepScheduler =
			ForgeSim::Core::FixedStepScheduler;

		const auto fixedStep =
			std::chrono::duration_cast<
			FixedStepScheduler::Duration>(
				std::chrono::seconds{ 1 }) / 60;

		constexpr std::uint32_t maximumStepsPerFrame = 4;

		FixedStepScheduler scheduler{
			fixedStep,
			maximumStepsPerFrame
		};

		if (!m_LoadedScene && scene.PointLights().empty())
		{
			static_cast<void>(scene.AddPointLight());

			PointLight& pointLight =
				scene.PointLights().back();

			const float visualizationScale =
				std::max(modelRadius, 0.001f);

			pointLight.position =
				modelCenter +
				glm::vec3{
					visualizationScale * 0.75f,
					visualizationScale * 0.5f,
					0.0f
			};

			pointLight.range =
				visualizationScale * 0.5f;

			pointLight.intensity = 10.0f;
		}

		if (!m_LoadedScene && scene.SpotLights().empty())
		{
			static_cast<void>(scene.AddSpotLight());

			SpotLight& spotLight =
				scene.SpotLights().back();

			const float visualizationScale =
				std::max(modelRadius, 0.001f);

			spotLight.position =
				modelCenter +
				glm::vec3{
					-visualizationScale * 0.5f,
					visualizationScale * 0.5f,
					0.0f
			};

			spotLight.emissionDirection = {
				0.0f,
				-1.0f,
				0.0f
			};

			spotLight.range =
				visualizationScale * 0.35f;

			spotLight.innerConeAngleRadians =
				glm::radians(15.0f);

			spotLight.outerConeAngleRadians =
				glm::radians(30.0f);

			spotLight.intensity = 10.0f;
		}

		if (!m_LoadedScene)
		{
			m_EditorSession->ResetChangeBaseline();
		}

		std::vector<LightPickTarget> lightPickTargets;

        ConsoleProjectRoot sceneOpenRoot{BundledAssetDirectory().parent_path(), m_ExplicitSceneRoot};
        SceneFilePanel sceneFilePanel;
        sceneFilePanel.RegisterConsoleCommand("project.root",
            "Show or set the project root for subsequent scene opens.",
            "project.root [directory]", 0, 1,
            [&sceneOpenRoot](auto arguments, const auto&)
            { return sceneOpenRoot.Execute(arguments); });
        sceneFilePanel.RegisterConsoleCommand("project.root.auto",
            "Clear the explicit root override and discover roots for subsequent opens.",
            "project.root.auto", 0, 0,
            [&sceneOpenRoot](auto, const auto&)
            {
                sceneOpenRoot.UseAutomaticDiscovery();
                return ConsoleCommandResult{"Automatic project-root discovery enabled for subsequent opens."};
            });
        sceneFilePanel.RegisterConsoleCommand("textures.fallback",
            "Show or set texture fallbacks for subsequent model loads.",
            "textures.fallback [on|off]", 0, 1,
            [this](auto arguments, const auto&)
            {
                bool enabled = m_Renderer.TexturePolicy() == Assets::GltfTexturePolicy::SkipUnusableTextures;
                auto result = ExecuteTextureFallbackCommand(arguments, enabled);
                if (!result.error && !arguments.empty())
                    m_Renderer.SetTexturePolicy(enabled ? Assets::GltfTexturePolicy::SkipUnusableTextures
                        : Assets::GltfTexturePolicy::Strict);
                return result;
            });
        sceneFilePanel.RegisterConsoleCommand("images.cache",
            "Show or set decoded-image caching for subsequent model loads.",
            "images.cache [on|off]", 0, 1,
            [this](auto arguments, const auto&)
            {
                bool enabled = m_Renderer.DecodedImageCaching();
                auto result = ExecuteImageCacheCommand(arguments, enabled);
                if (!result.error && !arguments.empty())
                    m_Renderer.SetDecodedImageCaching(enabled);
                return result;
            });

        sceneFilePanel.RegisterConsoleCommand("loading.diagnostics",
            "Show or set scene-load timing and import-stage diagnostics.",
            "loading.diagnostics [on|off]", 0, 1,
            [this](auto arguments, const auto&)
            {
                bool enabled = m_Renderer.LoadingDiagnostics();
                auto result = ExecuteLoadingDiagnosticsCommand(arguments, enabled);
                if (!result.error && !arguments.empty())
                    m_Renderer.SetLoadingDiagnostics(enabled);
                return result;
            });

		SceneHierarchyPanel hierarchyPanel;
		SceneInspectorPanel inspectorPanel;
		SceneViewportPanel sceneViewportPanel;
        ScreenshotTools screenshotTools;
        screenshotTools.Initialize();
		std::string sceneFileMessage;
        ModelImportPanel modelImportPanel;
        std::optional<ModelNodeSelection> pendingNodeDeletion;
        std::optional<SceneSelection> pendingSubtreeDeletion;
        SceneSaveTransferPanel sceneSaveTransferPanel;
        bool resumePendingAfterTransfer = false;

		enum class PendingSceneAction
		{
			None,
			New,
			Open,
			Close
		};

		PendingSceneAction pendingAction =
			PendingSceneAction::None;

		std::filesystem::path pendingOpenPath;
		bool pendingSample = false;
        std::optional<Assets::GltfTexturePolicy> pendingTexturePolicy;
        bool recoveringAssets = false;
        std::string assetRecoveryMessage;
        std::string textureRecoveryDetails;
        std::string missingModelReference;
        bool missingHeightImage = false;
		std::optional<std::filesystem::path> pendingProjectRoot;
        const auto editorSettingsDirectory = EditorSettingsDirectory();
        bool tryRecoveredRoot = false;
        bool rememberRecoveredRoot = false;

		// Committing a prepared session must not fail after the model changes.
		static_assert(
			std::is_nothrow_move_assignable_v<EditorSession>);

		bool exitRequested = false;
		bool cameraFramingRequested = true;
        bool sceneNavigationResetRequested = true;
        FocusDistanceNavigation focusDistanceNavigation;
        GridPrecisionNavigation gridPrecisionNavigation;
        std::optional<SceneCameraData> cameraRestoreRequest;
        SelectionFocusToggle selectionFocusToggle;
        SelectionOrbitController selectionOrbit;
        bool restoreSavedOrbitRequested = true;
        bool captureSavedOrbitRequested = false;
        std::vector<SandboxObject> visibleObjects;
        std::vector<PointLight> visiblePointLights;
        std::vector<SpotLight> visibleSpotLights;
        const auto refreshNodeBounds=[&]
        {
            RefreshSceneObjectTransforms(scene.Objects());
            m_Renderer.RefreshObjectBounds(scene.Objects());
        };
#ifdef FORGESIM_WINDOWS_EXPORT
        std::string buildResult;
        bool showBuildResult = false;
#endif
        const auto isVisibleInHierarchy = [&](SandboxObjectId id)
        {
            return scene.IsVisibleInHierarchy(id);
        };
		bool viewportNavigationActive = false;

		while (!exitRequested)
		{
			m_Window.PollEvents();

			if (m_Window.ShouldClose())
			{
				m_Window.SetShouldClose(false);

				// Keep an existing confirmation bound to its operation.
				if (pendingAction == PendingSceneAction::None)
				{
					if (!m_EditorSession->HasUnsavedChanges())
					{
						break;
					}

					sceneFileMessage.clear();
					pendingAction = PendingSceneAction::Close;
				}

				m_Window.SetCursorMode(
					Platform::CursorMode::Normal);
			}

			const bool changePending =
				pendingAction != PendingSceneAction::None || modelImportPanel.Pending() || sceneSaveTransferPanel.Pending();

			m_Renderer.ReloadChangedShaders();

			const Renderer::AxisAlignedBoundingBox editorBounds =
				scene.Objects().empty()
				? emptySceneBounds
				: m_Renderer.ObjectLocalBounds();

			const ForgeSim::Platform::InputState& input =
				m_Window.GetInputState();

			const auto framebufferExtent =
				m_Window.GetFramebufferExtent();

			if (!framebufferExtent.IsDrawable())
			{
				m_Window.WaitEvents();
				static_cast<void>(timer.Restart());
				continue;
			}

			m_DebugUI.BeginFrame();
			transformEditor.BeginFrame();
            refreshNodeBounds();

            const bool presentationMode = sceneViewportPanel.PresentationMode();
#ifdef FORGESIM_WINDOWS_EXPORT
            bool exportRequested = false;
#endif
            if (!presentationMode)
            {
                sceneFilePanel.DrawMenu(
                    !changePending &&
                    !transformEditor.IsActive() &&
                    !input.GetMouseButtonState(
                        Platform::MouseButton::Right).held,
                    m_EditorSession->ScenePath().has_value(), scene.HasDirectionalLight());

                screenshotTools.DrawMenu(sceneViewportPanel,!changePending && !transformEditor.IsActive() &&
                    !input.GetMouseButtonState(Platform::MouseButton::Right).held);
#ifdef FORGESIM_WINDOWS_EXPORT
                if (ImGui::BeginMainMenuBar())
                {
                    if (ImGui::BeginMenu("Build"))
                    {
                        exportRequested = ImGui::MenuItem("Windows x64...", nullptr, false,
                            !changePending && !transformEditor.IsActive() &&
                            !input.GetMouseButtonState(Platform::MouseButton::Right).held);
                        ImGui::EndMenu();
                    }
                    ImGui::EndMainMenuBar();
                }
                if (showBuildResult)
                {
                    ImGui::OpenPopup("Windows x64 build");
                    showBuildResult = false;
                }
                if (ImGui::BeginPopupModal("Windows x64 build", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
                {
                    ImGui::PushTextWrapPos(ImGui::GetFontSize() * 36);
                    ImGui::TextUnformatted(buildResult.c_str());
                    ImGui::PopTextWrapPos();
                    if (ImGui::Button("OK")) ImGui::CloseCurrentPopup();
                    ImGui::EndPopup();
                }
#endif
            }

            SceneToolbarRequest toolbarRequest;
            const bool layoutReset = m_DebugUI.BeginWorkspace([&]
            {
                toolbarRequest = sceneFilePanel.DrawToolbar(SceneToolbarContext{
                    .actionsAllowed = !changePending && !transformEditor.IsActive() &&
                        !input.GetMouseButtonState(Platform::MouseButton::Right).held,
                    .hasScenePath = m_EditorSession->ScenePath().has_value(),
                    .canUndo = transformEditor.CanUndo(),
                    .canRedo = transformEditor.CanRedo(),
                    .sceneName = m_EditorSession->DisplayName(),
                    .dirty = m_EditorSession->HasUnsavedChanges()
                });
            }, presentationMode);
            if (layoutReset) sceneFilePanel.ResetSampleBrowserLayout();

			runtimeDiagnostics.SetEnabled(
				m_DebugUI.RuntimeDiagnosticsEnabled());

			if (!runtimeDiagnostics.IsEnabled())
			{
				latestDiagnosticsSnapshot.reset();
			}

			std::string scenePathText;
			std::string sceneDisplayName = m_EditorSession->DisplayName();

			if (m_EditorSession->ScenePath())
			{
				const auto& path = *m_EditorSession->ScenePath();

				const std::u8string utf8Path =
					path.generic_u8string();

				scenePathText.assign(
					utf8Path.begin(),
					utf8Path.end());

				const std::u8string utf8Name =
					path.filename().generic_u8string();

				sceneDisplayName.assign(
					utf8Name.begin(),
					utf8Name.end());
			}

			const SceneFileRequest fileRequest =
				sceneFilePanel.Draw(
					SceneFilePanelContext{
						.sceneName = sceneDisplayName,
						.scenePath = scenePathText,
						.message = sceneFileMessage,
						.dirty =
							m_EditorSession->HasUnsavedChanges(),
						.editingActive = transformEditor.IsActive(),
						.navigationActive =
							input.GetMouseButtonState(
								Platform::MouseButton::Right).held,
						.confirmationPending = pendingAction != PendingSceneAction::None &&
                            !recoveringAssets && textureRecoveryDetails.empty() && !sceneSaveTransferPanel.Pending(),
						.pendingActionText =
							pendingAction == PendingSceneAction::New
								? "creating a new scene"
								: pendingAction == PendingSceneAction::Open
									? "opening another scene"
									: "closing",
                        .recoveryMessage = assetRecoveryMessage,
                        .textureRecoveryDetails = textureRecoveryDetails,
                        .canLocateModel = !missingModelReference.empty(),
                        .projectRoot = m_EditorSession->ProjectRoot()
					});

			TransformEditorUIState editorUI =
				m_DebugUI.UpdateTransformEditorShortcuts(
					transformEditor.IsActive(),
					sceneFilePanel.ConsoleWantsKeyboard() || changePending ||
					input.GetMouseButtonState(
						Platform::MouseButton::Right).held);


			hierarchyPanel.Draw(
				SceneHierarchyPanelContext{
					.scene = scene,
					.selection = selection,
					.interactionDisabled =
						changePending ||
						transformEditor.IsActive() ||
						input.GetMouseButtonState(
							Platform::MouseButton::Right).held,
                    .inspectModel = [this](const std::string& reference)
                    { return m_Renderer.InspectModelHierarchy(reference); },
                    .renameObject = [&](SandboxObjectId id, std::string name)
                    { static_cast<void>(transformEditor.RenameObject(scene, id, std::move(name))); }
				});

			const auto windowExtent = m_Window.GetWindowExtent();

			const glm::vec2 framebufferScale{
				windowExtent.IsValid()
					? static_cast<float>(framebufferExtent.width) /
						static_cast<float>(windowExtent.width)
					: 1.0f,

				windowExtent.IsValid()
					? static_cast<float>(framebufferExtent.height) /
						static_cast<float>(windowExtent.height)
					: 1.0f
			};

            const bool viewportModeShortcutsBlocked = changePending || transformEditor.IsActive() ||
                input.GetMouseButtonState(Platform::MouseButton::Right).held;
            SceneViewportState viewport = sceneViewportPanel.Begin(framebufferScale, viewportModeShortcutsBlocked);
            std::optional<std::filesystem::path> droppedModel;

			if (viewport.IsDrawable())
			{
				m_Renderer.PrepareSceneTexture(
					static_cast<std::uint32_t>(
						viewport.framebufferExtent.width),
					static_cast<std::uint32_t>(
						viewport.framebufferExtent.height));

				sceneViewportPanel.DrawImage(
					m_Renderer.SceneColorTexture());
                droppedModel = sceneViewportPanel.AcceptModelDrop(m_EditorSession->ProjectRoot(),
                    !presentationMode && !viewportModeShortcutsBlocked &&
                    fileRequest.action == SceneFileAction::None && !fileRequest.createCube && !fileRequest.createEmptyGroup && !fileRequest.createLight &&
                    !hierarchyPanel.CreateEmptyRequested() && !hierarchyPanel.ParentDrop());
			}

            screenshotTools.HandleShortcuts(viewportModeShortcutsBlocked);
            if (!presentationMode)
                editorUI = m_DebugUI.DrawTransformEditorToolbar(viewport, viewportModeShortcutsBlocked);

			const bool leftMouseDown =
				input.GetMouseButtonState(
					Platform::MouseButton::Left).held;

			const bool rightMouseDown =
				input.GetMouseButtonState(
					Platform::MouseButton::Right).held;

            const auto getSelectionBounds = [&]() -> std::optional<Renderer::AxisAlignedBoundingBox>
            {
                if (const auto& node = selection.SelectedNode())
                {
                    const auto* owner = scene.FindObject(node->objectId);
                    const auto* query = owner ? m_Renderer.InspectObjectNodes(*owner) : nullptr;
                    return owner && query ? query->WorldBounds(node->nodeIndex,owner->WorldMatrix(),owner->nodeOverrides) : std::nullopt;
                }
                return SelectionFocusBounds(scene.Objects(),
                    SceneLightingView{scene.MainDirectionalLight(),scene.PointLights(),scene.SpotLights()},
                    selection,m_Renderer.ObjectLocalBounds(),isVisibleInHierarchy);
            };
            const auto selectedLightPosition = [&]() -> std::optional<glm::vec3>
            {
                const auto id = selection.SelectedLightId();
                if (!id) return std::nullopt;
                if (scene.HasDirectionalLight() && scene.MainDirectionalLight().id == *id)
                    return scene.MainDirectionalLight().position;
                for (const auto& light : scene.PointLights()) if (light.id == *id) return light.position;
                for (const auto& light : scene.SpotLights()) if (light.id == *id) return light.position;
                return std::nullopt;
            };
            const auto trackedFocusSpeed = [&]
            {
                auto bounds = getSelectionBounds();
                // Light focus bounds are framing aids; navigation follows the actual anchor.
                if (const auto position = selectedLightPosition())
                    bounds = Renderer::AxisAlignedBoundingBox{*position, *position};
                return focusDistanceNavigation.EffectiveSpeed(selection,
                    cameraController.MovementSpeed(), camera.Position(), bounds);
            };
            const auto effectiveNavigationSpeed = [&]() -> std::optional<float>
            {
                const auto focused = trackedFocusSpeed();
                if (!gridPrecisionNavigation.Enabled() || !viewport.IsDrawable() ||
                    !scene.RenderingSettings().viewport.showReferenceGrid) return focused;
                const double verticalScale = 1 / std::tan(static_cast<double>(camera.VerticalFieldOfViewRadians()) * .5);
                const auto layout = Renderer::CalculateAdaptiveGridLayout(camera.PrecisePosition(),camera.ForwardDirection(),
                    verticalScale,static_cast<double>(viewport.size.x)/viewport.size.y,viewport.size.y);
                if (!layout) return focused;
                const auto grid = gridPrecisionNavigation.EffectiveSpeed(
                    focused.value_or(cameraController.MovementSpeed()),layout->navigationScale,true);
                return grid ? grid : focused;
            };
            selectionOrbit.ObserveSelection(selection);

			const bool previouslyNavigating = viewportNavigationActive;

			if (!rightMouseDown ||
                sceneFilePanel.BlocksViewportNavigation() ||
				changePending ||
				!viewport.IsDrawable())
			{
				viewportNavigationActive = false;
			}
			else if (
				input.GetMouseButtonState(
					Platform::MouseButton::Right).pressed &&
				viewport.hovered &&
				!transformEditor.IsActive() &&
				!leftMouseDown)
			{
				viewportNavigationActive = true;
			}

			if (viewportNavigationActive != previouslyNavigating)
			{
				m_Window.SetCursorMode(
					viewportNavigationActive
					? Platform::CursorMode::Captured
					: Platform::CursorMode::Normal);
			}

			const float aspectRatio =
				viewport.IsDrawable()
				? static_cast<float>(
					viewport.framebufferExtent.width) /
				static_cast<float>(
					viewport.framebufferExtent.height)
				: 1.0f;

            // A pose restore can bypass the framing branch. Reset navigation first
            // so it always belongs to the new scene, including empty scenes/imports.
            if (sceneNavigationResetRequested)
            {
                focusDistanceNavigation.Reset();
                selectionFocusToggle.Reset();
                selectionOrbit.Stop();
                captureSavedOrbitRequested = false;
                if (!restoreSavedOrbitRequested && scene.RenderingSettings().orbitObjectId)
                {
                    auto settings = scene.RenderingSettings();
                    settings.orbitObjectId.reset();
                    static_cast<void>(scene.TrySetRenderingSettings(settings));
                }
                const auto navigationBounds = scene.Objects().empty() ? emptySceneBounds :
                    CalculateSceneBounds(scene.Objects(), m_Renderer.ObjectLocalBounds());
                cameraController = CreateSceneCameraController(navigationBounds, scene.CameraMovementSpeed());
                sceneNavigationResetRequested = false;
                viewportNavigationActive = false;
                m_Window.SetCursorMode(Platform::CursorMode::Normal);
            }

            if (cameraRestoreRequest && viewport.IsDrawable())
            {
                selectionOrbit.Stop();
                camera = CreateSceneCamera(*cameraRestoreRequest);
                cameraRestoreRequest.reset();
                cameraFramingRequested = false;
                viewportNavigationActive = false;
                m_Window.SetCursorMode(Platform::CursorMode::Normal);
            }

			if (cameraFramingRequested && viewport.IsDrawable())
			{
				cameraFramingRequested = false;

				try
				{
					const Renderer::AxisAlignedBoundingBox framingBounds =
						scene.Objects().empty()
						? emptySceneBounds
						: CalculateSceneBounds(
							scene.Objects(),
							m_Renderer.ObjectLocalBounds());

					const float framingAspectRatio = aspectRatio;

                    SceneCameraFraming framing = scene.Objects().empty()
                        ? CreateEmptySceneCameraFraming(framingAspectRatio)
                        : CreateSceneCameraFraming(framingBounds, framingAspectRatio);

					if (const auto& savedCamera = scene.SavedCamera())
					{
                        framing.camera = CreateSceneCamera(*savedCamera);
					}

					camera = std::move(framing.camera);
                    // Scene switching resets/restores its controller above.
                    // Framing itself must preserve the current navigation speed.

					viewportNavigationActive = false;

					m_Window.SetCursorMode(
						Platform::CursorMode::Normal);

					// Exclude synchronous scene/model loading from navigation time.
					static_cast<void>(timer.Restart());
				}
				catch (const std::exception& exception)
				{
					sceneFileMessage =
						"Scene changed, but camera framing failed: " +
						std::string{ exception.what() };

					Core::LogError(sceneFileMessage);
				}
			}

            if (restoreSavedOrbitRequested && viewport.IsDrawable())
            {
                restoreSavedOrbitRequested = false;
                if (const auto target = scene.RenderingSettings().orbitObjectId; target && scene.FindObject(*target))
                {
                    selection.SelectObject(*target);
                    if (const auto orbitBounds = getSelectionBounds())
                        camera = selectionOrbit.Start(selection, *orbitBounds,
                            CalculateSceneBounds(scene.Objects(), m_Renderer.ObjectLocalBounds()), camera, aspectRatio, true);
                }
            }

			const auto frameDelta = timer.Restart();

			const float deltaSeconds =
				std::chrono::duration<float>{ frameDelta }.count();

			const auto fixedStepResult =
				scheduler.AddTime(frameDelta);

			for (std::uint32_t step = 0;
				step < fixedStepResult.stepCount;
				++step)
			{
				// Perform fixed-step update logic here.
			}

			if (const auto diagnosticsSnapshot =
				runtimeDiagnostics.AddFrame(
					frameDelta,
					fixedStepResult))
			{
				latestDiagnosticsSnapshot =
					*diagnosticsSnapshot;

				const double droppedMilliseconds =
					std::chrono::duration<double, std::milli>{
						diagnosticsSnapshot->droppedSimulationTime
				}.count();

				ForgeSim::Core::LogInfo(
					"FPS: " +
					std::to_string(
						diagnosticsSnapshot
						->frameStatistics
						.framesPerSecond) +

					", Average Frame Time: " +
					std::to_string(
						diagnosticsSnapshot
						->frameStatistics
						.averageFrameTimeMilliseconds) +
					" ms" +

					" | Fixed updates: " +
					std::to_string(
						diagnosticsSnapshot
						->fixedUpdateCount) +

					" | Catch-up limit events: " +
					std::to_string(
						diagnosticsSnapshot
						->catchUpLimitedFrameCount) +

					" | Dropped simulation time: " +
					std::to_string(droppedMilliseconds) +
					" ms");
			}

            if (selectionOrbit.Active())
            {
                const auto orbitBounds = getSelectionBounds();
                if (!orbitBounds) selectionOrbit.Stop();
                else if (!changePending && viewport.IsDrawable() && !sceneFilePanel.BlocksViewportNavigation() &&
                    !transformEditor.IsActive() && !leftMouseDown && !ImGui::IsAnyItemActive() &&
                    !ImGui::GetIO().WantTextInput && !ImGui::IsPopupOpen(nullptr,
                        ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel))
                {
                    const auto delta = input.GetCursorDelta();
                    const double wheel = viewport.hovered || viewportNavigationActive ? input.GetScrollDelta() : 0.0;
                    if (scene.RenderingSettings().orbitObjectId &&
                        ((viewportNavigationActive && (delta.x != 0.0 || delta.y != 0.0)) || wheel != 0.0))
                        captureSavedOrbitRequested = true;
                    camera = selectionOrbit.Update(*orbitBounds,
                        CalculateSceneBounds(scene.Objects(),m_Renderer.ObjectLocalBounds()),camera,
                        viewportNavigationActive ? delta.x : 0.0, viewportNavigationActive ? delta.y : 0.0,wheel);
                }
            }
            else
			if (viewportNavigationActive &&
				!changePending &&
				!transformEditor.IsActive() &&
				!leftMouseDown)
			{
                if (input.GetScrollDelta() != 0)
                {
                    if (const auto fixed = effectiveNavigationSpeed())
                    {
                        cameraController.SetMovementSpeed(*fixed);
                        static_cast<void>(scene.TrySetCameraMovementSpeed(*fixed));
                    }
                    focusDistanceNavigation.Reset();
                    gridPrecisionNavigation.SetEnabled(false);
                }
                if (cameraController.AdjustMovementSpeed(input.GetScrollDelta()))
                    static_cast<void>(scene.TrySetCameraMovementSpeed(cameraController.MovementSpeed()));

				camera = selectionFocusToggle.EndForNavigation(camera);

                // Use a copy for temporary precision: saved/manual base speed
                // is never rewritten by movement toward or away from the light.
                auto navigationController = cameraController;
                if (const auto speed = effectiveNavigationSpeed()) navigationController.SetMovementSpeed(*speed);
                navigationController.Update(camera, input, deltaSeconds);
                camera = selectionFocusToggle.ObserveNavigation(camera);
			}

			const glm::mat4 view =
				camera.ViewMatrix();

			const glm::mat4 projection =
				camera.ProjectionMatrix(aspectRatio);

			ClearMissingSceneSelection(
				selection,
				scene);

            if (const auto& node = selection.SelectedNode())
            {
                const auto* owner = scene.FindObject(node->objectId);
                const auto* query = owner ? m_Renderer.InspectObjectNodes(*owner) : nullptr;
                if (!query || !query->Find(node->nodeIndex)) selection.Clear();
            }

            if (const auto visible = hierarchyPanel.SelectionVisibilityRequested();
                visible && !changePending && !transformEditor.IsActive())
                static_cast<void>(transformEditor.SetSelectionVisible(scene, selection, *visible));

            if ((viewport.toggleSelectionHighlightRequested || hierarchyPanel.ToggleSelectionHighlightRequested()) &&
                !changePending && !transformEditor.IsActive() && !rightMouseDown &&
                !sceneFilePanel.ConsoleWantsKeyboard())
            {
                auto settings = scene.RenderingSettings();
                const bool show = !(settings.viewport.showSelectionHighlight || settings.viewport.showTransformGizmo);
                settings.viewport.showSelectionHighlight = show;
                settings.viewport.showTransformGizmo = show;
                static_cast<void>(scene.TrySetRenderingSettings(settings));
            }

            // Keep the Inspector selection when hiding an object, but omit its gizmo.
            SceneSelection gizmoSelection = selection;
            // Gizmo visibility is independent of selection tint. Keep the real
            // selection intact for the Inspector, focus/orbit and later restore.
            if (presentationMode || !scene.RenderingSettings().viewport.showTransformGizmo)
                gizmoSelection.Clear();
            // Hidden members still participate when another selected object has a visible gizmo.
            const bool anyVisibleObject = std::any_of(selection.SelectedObjectIds().begin(),
                selection.SelectedObjectIds().end(), [&](auto id) { return isVisibleInHierarchy(id); });
            if (!selection.SelectedObjectIds().empty() && !anyVisibleObject) gizmoSelection.Clear();
            if (const auto id = selection.SelectedLightId(); id && !scene.IsLightVisible(*id))
                gizmoSelection.Clear();

			transformEditor.Update(
				SceneTransformEditorContext{
					.scene = scene,
					.selection = gizmoSelection,
					.view = view,
					.projection = projection,
					.viewportPosition = viewport.position,
					.viewportSize = viewport.size,
					.viewportHovered = viewport.hovered && !changePending,
					.operation = editorUI.operation,
					.space = editorUI.space,
					.showLights = scene.RenderingSettings().viewport.showSceneLights,
					.navigationActive = changePending|| rightMouseDown,
                    .inspectNodes = [this](const std::string& reference) { return m_Renderer.InspectModelNodes(reference); },
                    .inspectObjectNodes = [this](const SandboxObject& object) { return m_Renderer.InspectObjectNodes(object); }
				});

            bool sceneEntitiesChanged = false;
			if (!changePending && !sceneFilePanel.ConsoleWantsKeyboard() && (editorUI.undoRequested || toolbarRequest.undo))
			{
				sceneEntitiesChanged = transformEditor.Undo(scene, &selection);
			}
			else if (!changePending && !sceneFilePanel.ConsoleWantsKeyboard() && (editorUI.redoRequested || toolbarRequest.redo))
			{
				sceneEntitiesChanged = transformEditor.Redo(scene, &selection);
			}

            else if (!changePending && !sceneFilePanel.ConsoleWantsKeyboard() && !rightMouseDown &&
                (viewport.duplicateSelectionRequested || hierarchyPanel.DuplicateSelectionRequested()))
            {
                sceneEntitiesChanged = transformEditor.DuplicateSelection(scene, selection);
                if (sceneEntitiesChanged) sceneFileMessage = "Selection duplicated at the same position. Use Move to separate the copy.";
            }
            else if (const auto& drop = hierarchyPanel.ParentDrop(); drop && !changePending)
            {
                const std::span<const SandboxObjectId> ids = selection.IsObjectSelected(drop->childId)
                    ? selection.SelectedObjectIds() : std::span{&drop->childId, 1};
                const auto error = transformEditor.ReparentObjects(scene, ids, drop->parentId);
                sceneEntitiesChanged = error.empty();
                if (sceneEntitiesChanged && !selection.IsObjectSelected(drop->childId))
                    selection.SelectObject(drop->childId);
                sceneFileMessage = error.empty() ? (drop->parentId ? "Object parent set." : "Object moved to scene root.") : error;
            }
            else if ((fileRequest.createEmptyGroup || hierarchyPanel.CreateEmptyRequested()) && !changePending && !rightMouseDown &&
                !sceneFilePanel.ConsoleWantsKeyboard())
            {
                const auto parent = hierarchyPanel.EmptyChildParent();
                const auto position = parent ? glm::vec3{0.0f} : camera.Position() + camera.ForwardDirection() * 3.0f;
                sceneEntitiesChanged = transformEditor.CreateEmptyGroup(scene, selection, position, parent);
                if (sceneEntitiesChanged) sceneFileMessage = "Empty group created.";
            }
            else if (fileRequest.createCube && !changePending && !rightMouseDown &&
                !sceneFilePanel.ConsoleWantsKeyboard())
            {
                try
                {
                    // Prepare resources before mutating the active scene/history.
                    SandboxScene prepared = scene;
                    static_cast<void>(prepared.AddModelObject("Cube", std::string{BuiltinCubeReference}));
                    m_Renderer.LoadSceneModels(m_EditorSession->ProjectRoot(), prepared.Objects(),
                        ResolveSceneEnvironment(scene.RenderingSettings(), m_EditorSession->ProjectRoot(),
                            BundledAssetDirectory() / "environments"));
                    const auto position = camera.Position() + camera.ForwardDirection() * 3.0f;
                    sceneEntitiesChanged = transformEditor.CreateCube(scene, selection, position);
                    if (sceneEntitiesChanged) sceneFileMessage = "Cube created. Undo removes it.";
                }
                catch (const std::exception& error)
                {
                    sceneFileMessage = std::string{"Could not create cube: "} + error.what();
                }
            }
            else if (fileRequest.createLight && !changePending && !rightMouseDown &&
                !sceneFilePanel.ConsoleWantsKeyboard())
            {
                const auto worldBounds = scene.Objects().empty() ? emptySceneBounds :
                    CalculateSceneBounds(scene.Objects(), m_Renderer.ObjectLocalBounds());
                const float radius = glm::length(worldBounds.maximum * 0.5f - worldBounds.minimum * 0.5f);
                const float distance = std::clamp(radius * 0.25f, 0.01f, 10.0f);
                const auto direction = camera.ForwardDirection();
                const auto position = camera.Position() + direction * distance;
                sceneEntitiesChanged = transformEditor.CreateLight(scene, selection, *fileRequest.createLight,
                    position, direction, std::max(distance * 4.0f, 0.1f));
                if (sceneEntitiesChanged) sceneFileMessage = "Light created. Undo removes it.";
            }
            else if (!changePending && !sceneFilePanel.ConsoleWantsKeyboard() && !rightMouseDown &&
                (viewport.deleteSelectionRequested || hierarchyPanel.DeleteSelectionRequested()))
            {
                if (const auto& node = selection.SelectedNode())
                {
                    const auto* owner = scene.FindObject(node->objectId);
                    const auto* asset = owner ? m_Renderer.InspectModelHierarchy(owner->modelPath) : nullptr;
                    if (!owner || !asset || !owner->sourceRevision || owner->unresolvedSourceOverrides)
                        sceneFileMessage = "Resolve the model source before deleting its nodes.";
                    else if (asset->rootNodeIndices.size() == 1 && asset->rootNodeIndices.front() == node->nodeIndex)
                        sceneFileMessage = "Select the model instance to delete its only root.";
                    else
                        pendingNodeDeletion = node;
                }
                else if (SelectionIncludesSceneParent(scene, selection))
                    pendingSubtreeDeletion = selection;
                else
                {
                    sceneEntitiesChanged = transformEditor.DeleteSelection(scene, selection);
                    if (sceneEntitiesChanged) sceneFileMessage = "Selection deleted. Undo restores it.";
                }
            }
            if (sceneEntitiesChanged)
            {
                refreshNodeBounds();
                ClearMissingSceneSelection(selection, scene);
                inspectorPanel.Reset();
                lightPickTargets.clear();
            }

			const bool pickingSuppressed =
				!viewport.hovered ||
				changePending ||
				viewportNavigationActive ||
				transformEditor.SuppressesPicking() || ImGui::GetDragDropPayload() != nullptr || droppedModel.has_value();

            // Feed the same visible subset to picking and all render passes,
            // including object bounds, highlights, and shadows.
            RefreshSceneObjectTransforms(scene.Objects());
            visibleObjects.clear();
            for (const auto& object : scene.Objects())
                if (isVisibleInHierarchy(object.id)) visibleObjects.push_back(object);

            // Evaluate after navigation and entity edits, using the same view,
            // projection and logical height as rendering this frame.
            lightPickTargets.clear();
            if (!presentationMode && scene.RenderingSettings().viewport.showSceneLights && viewport.IsDrawable())
            {
                const auto addLightTarget = [&](const auto& light)
                {
                    if (!scene.IsLightVisible(light.id)) return;
                    const auto layout = CalculateLightMarkerLayout(light.position, view, projection, viewport.size.y, camera.Position());
                    if (layout) lightPickTargets.push_back({light.id, {light.position, layout->pickRadius}});
                };
                if (scene.HasDirectionalLight()) addLightTarget(scene.MainDirectionalLight());
                for (const auto& light : scene.PointLights()) addLightTarget(light);
                for (const auto& light : scene.SpotLights()) addLightTarget(light);
            }

			const auto pickedOwner = selectionController.Update(
				input,
				viewport.cursorPixels,
				viewport.framebufferExtent,
				view,
				projection,
				m_Renderer.ObjectLocalBounds(),
				visibleObjects,
				lightPickTargets,
				selection,
				pickingSuppressed, ImGui::GetIO().KeyCtrl, ImGui::GetIO().KeyShift, ImGui::GetIO().KeyAlt,
                [this](const Renderer::Ray& ray, const SandboxObject& object) -> std::optional<ModelNodeHit>
                {
                    const auto* asset = m_Renderer.InspectObjectHierarchy(object);
                    const auto* query = m_Renderer.InspectObjectNodes(object);
                    return asset && query ? query->Pick(*asset, ray, object.WorldMatrix(),object.nodeOverrides) : std::nullopt;
                });

            if (pickedOwner) hierarchyPanel.RevealObject(*pickedOwner);

            selectionOrbit.ObserveSelection(selection);

			const SandboxRenderSettings renderSettings{
				.framebufferWidth =
					static_cast<std::uint32_t>(
						viewport.framebufferExtent.width),

				.framebufferHeight =
					static_cast<std::uint32_t>(
						viewport.framebufferExtent.height),

				.backgroundColor =
					scene.RenderingSettings().backgroundColor,

				.exposure = scene.RenderingSettings().exposure,
                .toneMapping = scene.RenderingSettings().toneMapping,

				.environmentIntensity =
					scene.RenderingSettings().environmentIntensity,

				.showEnvironmentBackground =
					scene.RenderingSettings().showEnvironmentBackground,

                .flipEnvironmentVertically = scene.RenderingSettings().flipEnvironmentVertically,

				.showGrid = !presentationMode && scene.RenderingSettings().viewport.showReferenceGrid,

				.showObjectBounds =
					!presentationMode && scene.RenderingSettings().viewport.showObjectBounds,

				.showLights = !presentationMode && scene.RenderingSettings().viewport.showSceneLights,
                .showDirectionalLightGuide = !presentationMode && scene.HasDirectionalLight() && scene.IsLightVisible(scene.MainDirectionalLight().id),

				.directionalShadows = scene.RenderingSettings().directionalShadows,
                .fxaa = m_DebugUI.Fxaa(),
                .lightMarkerViewportHeight = viewport.size.y,
                .gridCameraPosition = camera.PrecisePosition(),

				.selectedLightId = selection.SelectedLightId(),

				.selectionHighlight = {
					.enabled =
						!presentationMode && scene.RenderingSettings().viewport.showSelectionHighlight,

					.color =
						m_DebugUI.SelectionHighlightColor(),

					.strength =
						m_DebugUI.SelectionHighlightStrength()
					},

				.renderToTexture = true
			};

            DirectionalLight visibleDirectional = scene.MainDirectionalLight();
            visibleDirectional.enabled &= scene.HasDirectionalLight() && scene.IsLightVisible(visibleDirectional.id);
            visiblePointLights.clear();
            for (const auto& light : scene.PointLights())
                if (scene.IsLightVisible(light.id)) visiblePointLights.push_back(light);
            visibleSpotLights.clear();
            for (const auto& light : scene.SpotLights())
                if (scene.IsLightVisible(light.id)) visibleSpotLights.push_back(light);

			m_Renderer.Render(
				visibleObjects,
				selection.SelectedObjectIds(),
                selection.SelectedNode(),
				view,
				projection,
				camera.Position(),
				SceneLightingView{
					.directionalLight = visibleDirectional,
					.pointLights = visiblePointLights,
					.spotLights = visibleSpotLights
				},
				renderSettings);

            if (!presentationMode && viewport.IsDrawable() && scene.RenderingSettings().viewport.showReferenceGrid)
                DrawGridScaleOverlay({viewport.position.x,viewport.position.y},
                    {viewport.size.x,viewport.size.y},
                    m_Renderer.ReferenceGridSpacing(), selectionOrbit.Active());

            if (!presentationMode && selectionOrbit.Active() && viewport.IsDrawable())
                ImGui::GetWindowDrawList()->AddText(ImVec2(viewport.position.x+12,viewport.position.y+viewport.size.y-24),
                    IM_COL32(240,220,135,255),"Orbit mode | RMB drag: orbit | Wheel: zoom | Ctrl+F: return");
            if (!presentationMode && !transformEditor.NodeGizmoMessage().empty() && viewport.IsDrawable())
                ImGui::GetWindowDrawList()->AddText(nullptr,0,ImVec2(viewport.position.x+12,viewport.position.y+12),
                    IM_COL32(255,210,130,255),transformEditor.NodeGizmoMessage().data(),nullptr,
                    std::max(1.0f,viewport.size.x-24));
			sceneViewportPanel.End();

            selectionFocusToggle.ObserveSelection(selection);
            const auto focusSelection = [&]
            {
                // Focus and orbit own independent return views; never nest them.
                if (selectionOrbit.Active()) return;
                // Validate identity/deletion before treating F as an exit request.
                static_cast<void>(trackedFocusSpeed());
                if (focusDistanceNavigation.EndOnFocusPress())
                {
                    // Preserve the existing F return view if no movement occurred.
                    // After flying, exit precision mode at the current viewpoint.
                    if (selectionFocusToggle.HasReturnView(camera))
                    {
                        if (const auto bounds = getSelectionBounds())
                            cameraRestoreRequest = CaptureSceneCamera(selectionFocusToggle.Toggle(
                                selection, *bounds, CalculateSceneBounds(scene.Objects(),
                                    m_Renderer.ObjectLocalBounds()), camera, aspectRatio));
                    }
                    else selectionFocusToggle.Reset();
                    return;
                }
                const auto focusBounds = getSelectionBounds();
                if (!focusBounds) return;
                const auto sceneBounds = CalculateSceneBounds(scene.Objects(), m_Renderer.ObjectLocalBounds());
                selectionOrbit.Stop();
                const auto focused = selectionFocusToggle.Toggle(selection, *focusBounds, sceneBounds, camera, aspectRatio);
                cameraRestoreRequest = CaptureSceneCamera(focused);
                if (selectionFocusToggle.HasReturnView(focused))
                    focusDistanceNavigation.Start(selection, cameraController.MovementSpeed());
                else focusDistanceNavigation.Reset();
                // F activates temporary precision navigation, without changing saved speed.
            };
            if ((viewport.focusSelectionRequested || hierarchyPanel.FocusSelectionRequested()) &&
                !changePending && !transformEditor.IsActive() && !rightMouseDown &&
                !sceneFilePanel.ConsoleWantsKeyboard() && viewport.IsDrawable())
                focusSelection();

            const auto setSavedObjectOrbit = [&](bool enabled)
            {
                if (enabled && !selectionOrbit.Active() &&
                    (selectionFocusToggle.HasReturnView(camera) || cameraRestoreRequest)) return;
                auto settings = scene.RenderingSettings();
                if (enabled && selection.SelectedObjectIds().size() == 1 && !selection.SelectedLightId())
                {
                    const auto id = selection.SelectedObjectIds().front();
                    selection.SelectObject(id);
                    if (const auto orbitBounds = getSelectionBounds())
                    {
                        const bool preserveView = selectionOrbit.Active();
                        selectionOrbit.Stop();
                        camera = selectionOrbit.Start(selection, *orbitBounds,
                            CalculateSceneBounds(scene.Objects(), m_Renderer.ObjectLocalBounds()), camera, aspectRatio, preserveView);
                        settings.orbitObjectId = id;
                        captureSavedOrbitRequested = true;
                        cameraRestoreRequest.reset();
                        selectionFocusToggle.Reset();
                        focusDistanceNavigation.Reset();
                    }
                }
                else if (!enabled)
                {
                    camera = selectionOrbit.RestorePreviousView(camera);
                    settings.orbitObjectId.reset();
                    cameraRestoreRequest.reset();
                    selectionFocusToggle.Reset();
                }
                static_cast<void>(scene.TrySetRenderingSettings(settings));
                viewportNavigationActive = false;
                m_Window.SetCursorMode(Platform::CursorMode::Normal);
            };

            const auto toggleOrbit = [&]
            {
                // Object orbit uses the same saved state and action as the Camera checkbox.
                if ((selection.SelectedObjectIds().size() == 1 && !selection.SelectedLightId()) ||
                    scene.RenderingSettings().orbitObjectId)
                {
                    setSavedObjectOrbit(!selectionOrbit.Active());
                    return;
                }
                // Also guard panel callbacks and a focus request queued this frame.
                if (!selectionOrbit.Active() &&
                    (selectionFocusToggle.HasReturnView(camera) || cameraRestoreRequest)) return;
                if (selectionOrbit.Active())
                {
                    camera = selectionOrbit.RestorePreviousView(camera);
                    cameraRestoreRequest.reset();
                }
                else if (const auto orbitBounds = getSelectionBounds())
                {
                    camera = selectionOrbit.Start(selection,*orbitBounds,
                        CalculateSceneBounds(scene.Objects(),m_Renderer.ObjectLocalBounds()),camera,aspectRatio);
                    cameraRestoreRequest.reset();
                }
                selectionFocusToggle.Reset();
                focusDistanceNavigation.Reset();
                viewportNavigationActive=false;
                m_Window.SetCursorMode(Platform::CursorMode::Normal);
            };
            if ((viewport.orbitSelectionRequested || hierarchyPanel.OrbitSelectionRequested()) &&
                !changePending && !transformEditor.IsActive() && !rightMouseDown &&
                !sceneFilePanel.ConsoleWantsKeyboard() && viewport.IsDrawable()) toggleOrbit();

            bool browseEnvironmentAfterFrame = false;
            std::optional<std::uint32_t> backgroundFaceSizeAfterFrame;
            const auto applyEnvironment = [&](const SceneRenderingSettings& settings)
            {
                // Prepare authored state before touching GPU resources.
                SandboxScene replacement = scene;
                if (const auto error = replacement.TrySetRenderingSettings(settings))
                    throw std::invalid_argument(std::string{ error->message });
                const auto environment = ResolveSceneEnvironment(settings,
                    m_EditorSession->ProjectRoot(), BundledAssetDirectory() / "environments");
                m_Renderer.LoadSceneResources(std::nullopt, environment, {}, std::nullopt, {}, settings.backgroundFaceSize);
                static_assert(std::is_nothrow_move_assignable_v<SandboxScene>);
                scene = std::move(replacement);
                static_cast<void>(timer.Restart());
            };

			m_DebugUI.Draw(
				SandboxDebugUIContext{
					.diagnosticsSnapshot =
						latestDiagnosticsSnapshot 
							? &*latestDiagnosticsSnapshot 
							: nullptr,
					.camera = camera,
                    .cameraController = cameraController,
                    .referenceGridSpacing = m_Renderer.ReferenceGridSpacing(),
				.scene = scene,
				.cameraEditingDisabled =
                    changePending || transformEditor.IsActive() || rightMouseDown || !viewport.IsDrawable(),
                .referenceViewport = viewport.IsDrawable()
                    ? std::optional<SceneCaptureExtent>{ SceneCaptureExtent{
                        static_cast<std::uint32_t>(viewport.framebufferExtent.width),
                        static_cast<std::uint32_t>(viewport.framebufferExtent.height) } }
                    : std::nullopt,
                .cameraRestoreRequest = cameraRestoreRequest,
                .canFocusSelection = !selection.Empty(),
                .focusSelection = focusSelection,
                .focusDistanceEnabled = focusDistanceNavigation.Enabled(),
                .setFocusDistanceEnabled = [&](bool enabled) { focusDistanceNavigation.SetEnabled(enabled); },
                .focusDistanceTracking = trackedFocusSpeed().has_value(),
                .effectiveFlySpeed = effectiveNavigationSpeed().value_or(cameraController.MovementSpeed()),
                .gridPrecisionEnabled = gridPrecisionNavigation.Enabled(),
                .setGridPrecisionEnabled = [&](bool enabled) { gridPrecisionNavigation.SetEnabled(enabled); },
                .stopFocusDistanceTracking = [&]
                {
                    if (const auto fixed = effectiveNavigationSpeed())
                        if (!scene.TrySetCameraMovementSpeed(*fixed)) cameraController.SetMovementSpeed(*fixed);
                    focusDistanceNavigation.Reset();
                    gridPrecisionNavigation.SetEnabled(false);
                },
                .orbitActive = selectionOrbit.Active(),
                .focusActive = selectionFocusToggle.HasReturnView(camera),
                .toggleOrbit = toggleOrbit,
                .canOrbitObject = selection.SelectedObjectIds().size() == 1 && !selection.SelectedLightId() &&
                    (selectionOrbit.Active() || (!selectionFocusToggle.HasReturnView(camera) && !cameraRestoreRequest)),
                .setSavedObjectOrbit = setSavedObjectOrbit,
                .frameScene = [&]
                {
                    focusDistanceNavigation.Reset();
                    selectionFocusToggle.Reset();
                    selectionOrbit.Stop();
                    auto framing = scene.Objects().empty() ? CreateEmptySceneCameraFraming(aspectRatio) :
                        CreateSceneCameraFraming(CalculateSceneBounds(
                            scene.Objects(), m_Renderer.ObjectLocalBounds()), aspectRatio);
                    cameraRestoreRequest = CaptureSceneCamera(framing.camera);
                    // Frame scene changes pose/clipping, never the fly speed.
                },

                .applyEnvironment = applyEnvironment,
                .projectRoot = m_EditorSession->ProjectRoot(),
                .browseEnvironment = [&] { browseEnvironmentAfterFrame = true; },
                .backgroundFaceSize = scene.RenderingSettings().backgroundFaceSize,
                .activeBackgroundFaceSize = m_Renderer.EnvironmentBackgroundFaceSize(),
                .setBackgroundFaceSize = [&](std::uint32_t size) { backgroundFaceSizeAfterFrame = size; },
                .modelBounds = m_Renderer.ObjectLocalBounds(),
				}
			);

            if (scene.RenderingSettings().orbitObjectId)
            {
                if (!selectionOrbit.Active())
                {
                    auto settings = scene.RenderingSettings();
                    settings.orbitObjectId.reset();
                    static_cast<void>(scene.TrySetRenderingSettings(settings));
                }
                else if (captureSavedOrbitRequested)
                {
                    static_cast<void>(scene.TrySetSavedCamera(CaptureSceneCamera(camera,
                        viewport.IsDrawable() ? std::optional<SceneCaptureExtent>{SceneCaptureExtent{
                            static_cast<std::uint32_t>(viewport.framebufferExtent.width),
                            static_cast<std::uint32_t>(viewport.framebufferExtent.height)}} : std::nullopt)));
                }
            }

            captureSavedOrbitRequested = false;

            std::optional<SandboxObjectId> detachAfterFrame;
            std::optional<ModelNodeSelection> deleteNodeAfterFrame;
            std::optional<ModelNodeSelection> restoreNodeAfterFrame;
            std::optional<std::pair<ModelNodeSelection, std::string>> extractNodeAfterFrame;
            std::optional<ModelNodeSelection> exportNodeAfterFrame;
            std::optional<SandboxObjectId> exportObjectAfterFrame;
			inspectorPanel.Draw(
				SceneInspectorPanelContext{
					.scene = scene,
					.selection = selection,
					.modelBounds = editorBounds,
					.editingDisabled =
						changePending ||
						transformEditor.IsActive() ||
						rightMouseDown,
                    .transformEditor = &transformEditor,
                    .materials = [&]
                    {
                        const auto ownerId = selection.SelectedNode() ? std::optional{selection.SelectedNode()->objectId}
                            : selection.SelectedObjectId();
                        const auto* owner = ownerId ? scene.FindObject(*ownerId) : nullptr;
                        return owner ? m_Renderer.InspectModelMaterials(owner->modelPath) : ModelMaterialInspection{};
                    }(),
                    .nodeQuery = selection.SelectedNode() && scene.FindObject(selection.SelectedNode()->objectId)
                        ? m_Renderer.InspectObjectNodes(*scene.FindObject(selection.SelectedNode()->objectId)) : nullptr,
                    .applyDisplacement = [&](SandboxObject& object, const MaterialDisplacements& values)
                    {
                        m_Renderer.PrepareDisplacement(object,m_EditorSession->ProjectRoot(),values);
                        static_cast<void>(transformEditor.SetDisplacement(object,values));
                        refreshNodeBounds();
                        static_cast<void>(timer.Restart());
                    },
                    .browseHeightImage = [&]() -> std::optional<std::string>
                    {
                        const auto selected = Platform::ShowFileDialog(m_Window,Platform::FileDialogMode::Open,
                            Platform::FileDialogSpecification{
                                .defaultDirectory = m_EditorSession->ProjectRoot(),
                                .suggestedFileName = {}, .title = L"Choose height PNG", .filterName = L"Height PNG",
                                .filterPattern = L"*.png", .defaultExtension = L"png", .purpose = Platform::FileDialogPurpose::HeightImage});
                        static_cast<void>(timer.Restart());
                        if (!selected) return std::nullopt;
                        static_cast<void>(Assets::LoadHeightPng(*selected));
                        std::optional<std::string> imported;
                        ImportHeightImage(*selected,m_EditorSession->ProjectRoot(),[&](const std::string& path) { imported = path; },
                            BundledAssetDirectory().parent_path());
                        sceneFilePanel.RefreshAssets();
                        return imported;
                    },
                    .revealSource = [&](const std::string& reference)
                    {
                        sceneFilePanel.RevealAsset(m_EditorSession->ProjectRoot() /
                            std::filesystem::path{std::u8string{reference.begin(), reference.end()}});
                    },
                    .detachModel = [&](SandboxObjectId id) { detachAfterFrame = id; },
                    .requestNodeDeletion = [&](const ModelNodeSelection& node) { pendingNodeDeletion = node; },
                    .requestNodeRestore = [&](const ModelNodeSelection& node) { restoreNodeAfterFrame = node; },
                    .requestNodeExtraction = [&](const ModelNodeSelection& node, const std::string& name)
                    { extractNodeAfterFrame.emplace(node, name); },
                    .requestNodeAssetExport = [&](const ModelNodeSelection& node) { exportNodeAfterFrame = node; },
                    .requestObjectAssetExport = [&](SandboxObjectId id) { exportObjectAfterFrame = id; }
				});
            if (pendingNodeDeletion && !ImGui::IsPopupOpen("Delete model node?"))
                ImGui::OpenPopup("Delete model node?");
            if (ImGui::BeginPopupModal("Delete model node?", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
            {
                const auto* owner = pendingNodeDeletion ? scene.FindObject(pendingNodeDeletion->objectId) : nullptr;
                ImGui::TextUnformatted("Remove this node and its descendants from this instance?");
                ImGui::TextUnformatted("Other instances keep their hierarchy. Undo or reverting overrides restores the node.");
                ImGui::BeginDisabled(!owner);
                if (ImGui::Button("Delete node"))
                {
                    deleteNodeAfterFrame = pendingNodeDeletion;
                    pendingNodeDeletion.reset();
                    ImGui::CloseCurrentPopup();
                }
                ImGui::EndDisabled();
                ImGui::SameLine();
                if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape, false))
                {
                    pendingNodeDeletion.reset();
                    ImGui::CloseCurrentPopup();
                }
                ImGui::EndPopup();
            }
            else if (!ImGui::IsPopupOpen("Delete model node?")) pendingNodeDeletion.reset();

            std::optional<SceneSelection> deleteSubtreeAfterFrame;
            if (pendingSubtreeDeletion && !ImGui::IsPopupOpen("Delete scene hierarchy?"))
                ImGui::OpenPopup("Delete scene hierarchy?");
            if (ImGui::BeginPopupModal("Delete scene hierarchy?", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
            {
                ImGui::TextUnformatted("Delete the selected objects and all their descendants?");
                if (ImGui::Button("Delete hierarchy"))
                {
                    deleteSubtreeAfterFrame = std::exchange(pendingSubtreeDeletion, std::nullopt);
                    ImGui::CloseCurrentPopup();
                }
                ImGui::SameLine();
                if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape, false))
                {
                    pendingSubtreeDeletion.reset();
                    ImGui::CloseCurrentPopup();
                }
                ImGui::EndPopup();
            }
            else if (!ImGui::IsPopupOpen("Delete scene hierarchy?")) pendingSubtreeDeletion.reset();

			bool openAfterFrame = false;
            std::optional<std::filesystem::path> importAfterFrame = droppedModel;
            bool copyModelAfterFrame = false;
            if (auto confirmed = modelImportPanel.Draw())
            {
                importAfterFrame = std::move(confirmed);
                copyModelAfterFrame = true;
            }

            // Returns false when an explicit asset-transfer confirmation is pending.
            const auto saveOrRequestTransfer = [&](const std::filesystem::path& path, bool continuePending)
            {
                const auto destination = ResolveSceneTransferDestination(path, m_EditorSession->ProjectRoot());
                if (!destination.transfer)
                {
                    m_EditorSession->SaveAs(destination.scenePath);
                    sceneFileMessage = "Scene saved: " + destination.scenePath.string();
                    Core::LogInfo(sceneFileMessage);
                    return true;
                }
                if (IsApplicationAssetRoot(destination.root, BundledAssetDirectory().parent_path()))
                    throw std::runtime_error("Choose a destination project outside the application directory.");
                auto document = scene.ToDocument();
                auto plan = PlanSceneAssetTransfer(document, m_EditorSession->ProjectRoot());
                sceneSaveTransferPanel.Open({std::move(document), std::move(plan), destination,
                    transformEditor.CanUndo() || transformEditor.CanRedo(), continuePending});
                return false;
            };
            std::optional<SceneSaveTransferRequest> transferAfterFrame;
            if (const auto choice = sceneSaveTransferPanel.Draw(); choice != SceneSaveTransferChoice::None)
            {
                auto request = sceneSaveTransferPanel.Take();
                if (choice == SceneSaveTransferChoice::Confirm) transferAfterFrame = std::move(request);
                else if (choice == SceneSaveTransferChoice::ChooseLocation)
                {
                    try
                    {
                        if (const auto path = ChooseScenePath(true))
                        {
                            if (saveOrRequestTransfer(*path, request.continuePending) && request.continuePending)
                                resumePendingAfterTransfer = true;
                        }
                    }
                    catch (const std::exception& error)
                    {
                        sceneFileMessage = "Scene not saved; the previous destination remains unchanged: " + std::string{error.what()};
                        Core::LogError(sceneFileMessage);
                    }
                    static_cast<void>(timer.Restart());
                }
            }

			if (fileRequest.action != SceneFileAction::None || resumePendingAfterTransfer)
			{
				try
				{
					bool completePendingAction = std::exchange(resumePendingAfterTransfer, false);

					switch (fileRequest.action)
					{
                    case SceneFileAction::ChooseProjectFolder:
                    {
                        if (transformEditor.IsActive() || changePending || rightMouseDown) break;
                        // Reject incompatible sessions before creating any project files.
                        (void)m_EditorSession->PrepareProjectFolder(m_EditorSession->ProjectRoot());
                        const auto folder = Platform::ShowFileDialog(m_Window, Platform::FileDialogMode::SelectFolder,
                            Platform::FileDialogSpecification{
                                .defaultDirectory = m_EditorSession->ProjectRoot().parent_path(),
                                .suggestedFileName = {},
                                .title = L"Choose project folder (creates a manifest if needed)",
                                .defaultExtension = {}
                            });
                        if (folder)
                        {
                            const auto root = PrepareWritableProjectFolder(*folder, BundledAssetDirectory().parent_path());
                            auto replacement = m_EditorSession->PrepareProjectFolder(root);
                            *m_EditorSession = std::move(replacement);
                            sceneFileMessage = "Project folder selected: " + root.string() + ". Save the scene inside this project.";
                            Core::LogInfo(sceneFileMessage);
                        }
                        static_cast<void>(timer.Restart());
                        break;
                    }
                    case SceneFileAction::ImportModel:
                        if (transformEditor.IsActive() || changePending || rightMouseDown) break;
                        importAfterFrame = Platform::ShowFileDialog(m_Window,
                            Platform::FileDialogMode::Open,
                            Platform::FileDialogSpecification{
                                .defaultDirectory = m_EditorSession->ProjectRoot(),
                                .title = L"Import model into scene",
                                .filterName = L"glTF models",
                                .filterPattern = L"*.glb;*.gltf",
                                .purpose = Platform::FileDialogPurpose::ModelImport
                            });
                        if (importAfterFrame)
                        {
                            bool inProject = true;
                            try { (void)ResolveModelImportLocation(*importAfterFrame, m_EditorSession->ProjectRoot()); }
                            catch (const std::invalid_argument&) { inProject = false; }
                            if (!inProject)
                            {
                                if (IsApplicationAssetRoot(m_EditorSession->ProjectRoot(), BundledAssetDirectory().parent_path()))
                                {
                                    importAfterFrame.reset();
                                    throw std::runtime_error("Use Choose Project Folder in Asset Browser before importing external models. "
                                        "Bundled assets remain in the application directory.");
                                }
                                const auto external = std::move(*importAfterFrame);
                                importAfterFrame.reset();
                                auto plan = Assets::PlanModelImport(external);
                                modelImportPanel.Confirm(std::move(plan), m_EditorSession->ProjectRoot());
                            }
                        }
                        static_cast<void>(timer.Restart());
                        break;
					case SceneFileAction::New:
						if (transformEditor.IsActive() || changePending)
						{
							break;
						}

						sceneFileMessage.clear();
						pendingAction = PendingSceneAction::New;

						if (!m_EditorSession->HasUnsavedChanges())
						{
							completePendingAction = true;
						}
						break;

					case SceneFileAction::BrowseExternalSample:
					{
						if (transformEditor.IsActive() || changePending)
							break;
						const auto path = ChooseScenePath(false);
						static_cast<void>(timer.Restart());
						if (path)
							sceneFilePanel.SetExternalSamplePath(*path);
						break;
					}

					case SceneFileAction::OpenExternalSample:
					case SceneFileAction::OpenSample:
					case SceneFileAction::Open:
					{
						if (transformEditor.IsActive() || changePending)
						{
							break;
						}

						const bool bundledSample = fileRequest.action == SceneFileAction::OpenSample;
						const bool externalSample = fileRequest.action == SceneFileAction::OpenExternalSample;
						const bool sample = bundledSample || externalSample;
						if (bundledSample && !IsBundledSample(fileRequest.path))
							throw std::invalid_argument("Unknown bundled sample.");
						const auto path = bundledSample
							? std::optional<std::filesystem::path>{BundledAssetDirectory() / "scenes" / fileRequest.path}
							: externalSample
								? std::optional<std::filesystem::path>{SamplePathFromUtf8(fileRequest.path)}
								: ChooseScenePath(false);
						static_cast<void>(timer.Restart());

						if (!path)
						{
							break;
						}

						pendingOpenPath = *path;
						pendingSample = sample;
                        pendingTexturePolicy = externalSample
                            ? std::optional{fileRequest.allowTextureFallbacks
                                ? Assets::GltfTexturePolicy::SkipUnusableTextures
                                : Assets::GltfTexturePolicy::Strict}
                            : std::nullopt;
                        if (!sample && m_Renderer.TexturePolicy() == Assets::GltfTexturePolicy::Strict)
                            pendingTexturePolicy = Assets::GltfTexturePolicy::StrictWithRecoveryDiagnostics;
						pendingProjectRoot = bundledSample
							? BundledAssetDirectory().parent_path()
							: ResolveSceneAssetRoot(*path, sceneOpenRoot.Override(),
                                    BundledAssetDirectory().parent_path()).root;
                        tryRecoveredRoot = !sample && !sceneOpenRoot.Override();
                        rememberRecoveredRoot = false;
						sceneFileMessage.clear();
						pendingAction = PendingSceneAction::Open;

						if (!m_EditorSession->HasUnsavedChanges())
						{
							completePendingAction = true;
						}

						break;
					}

					case SceneFileAction::Save:
					{
						if (transformEditor.IsActive() || changePending)
						{
							break;
						}

						if (m_EditorSession->ScenePath())
						{
							m_EditorSession->Save();
						}
						else
						{
							const auto path = ChooseScenePath(true);
							static_cast<void>(timer.Restart());

							if (!path)
							{
								break;
							}

                            if (!saveOrRequestTransfer(*path, false)) break;
						}

						sceneFileMessage = "Scene saved: " + m_EditorSession->ScenePath()->string();
                        Core::LogInfo("Scene saved: " + m_EditorSession->ScenePath()->string());
						break;
					}

					case SceneFileAction::SaveAs:
					{
						if (transformEditor.IsActive() || changePending)
						{
							break;
						}

						const auto path = ChooseScenePath(true);
						static_cast<void>(timer.Restart());

						if (!path)
						{
							break;
						}

                        if (!saveOrRequestTransfer(*path, false)) break;
						sceneFileMessage = "Scene saved: " + m_EditorSession->ScenePath()->string();
                        Core::LogInfo("Scene saved: " + m_EditorSession->ScenePath()->string());
						break;
					}

					case SceneFileAction::SaveAndContinue:
					{
						if (pendingAction == PendingSceneAction::None)
						{
							break;
						}

						if (transformEditor.IsActive())
						{
							sceneFileMessage =
								"Finish the transform edit before saving.";
							break;
						}

						if (m_EditorSession->ScenePath())
						{
							m_EditorSession->Save();
						}
						else
						{
							const auto path = ChooseScenePath(true);
							static_cast<void>(timer.Restart());

							if (!path)
							{
								// Canceling the native picker leaves the
								// unsaved-changes confirmation pending.
								break;
							}

                            if (!saveOrRequestTransfer(*path, true)) break;
						}

                        Core::LogInfo("Scene saved: " + m_EditorSession->ScenePath()->string());
						completePendingAction = true;
						break;
					}

					case SceneFileAction::DiscardAndContinue:
						if (pendingAction == PendingSceneAction::Close)
						{
							m_SaveOnExit = false;
						}

						completePendingAction =
							pendingAction != PendingSceneAction::None || modelImportPanel.Pending();
						break;

                    case SceneFileAction::LocateMissingModel:
                    {
                        if (!recoveringAssets || missingModelReference.empty()) break;
                        const auto model = Platform::ShowFileDialog(m_Window,
                            Platform::FileDialogMode::Open,
                            Platform::FileDialogSpecification{
                                .defaultDirectory = pendingOpenPath.parent_path(),
                                .suggestedFileName = {},
                                .title = missingHeightImage ? L"Locate missing height PNG" : L"Locate missing model",
                                .filterName = missingHeightImage ? L"Height PNG" : L"glTF model",
                                .filterPattern = missingHeightImage ? L"*.png" : L"*.glb;*.gltf",
                                .purpose = missingHeightImage ? Platform::FileDialogPurpose::HeightImage : Platform::FileDialogPurpose::ModelRecovery
                            });
                        static_cast<void>(timer.Restart());
                        if (!model) break;
                        const auto root = InferSceneAssetRoot(*model, missingModelReference);
                        if (!root)
                        {
                            assetRecoveryMessage += "\n\nThe selected file does not match the scene's model path: " +
                                missingModelReference +
                                "\nRestore the original folder names, or update the scene's model reference. Selecting a file does not rename or remap assets.";
                            break;
                        }
                        pendingProjectRoot = *root;
                        rememberRecoveredRoot = !pendingSample;
                        recoveringAssets = false;
                        assetRecoveryMessage.clear();
                        completePendingAction = true;
                        break;
                    }
                    case SceneFileAction::LocateMissingAssets:
                    {
                        if (!recoveringAssets) break;
                        const auto folder = Platform::ShowFileDialog(m_Window,
                            Platform::FileDialogMode::SelectFolder,
                            Platform::FileDialogSpecification{
                                .defaultDirectory = pendingOpenPath.parent_path(),
                                .suggestedFileName = {},
                                .title = L"Choose asset folder (contains the referenced paths)"
                            });
                        static_cast<void>(timer.Restart());
                        if (!folder) break;
                        pendingProjectRoot = *folder;
                        rememberRecoveredRoot = !pendingSample;
                        recoveringAssets = false;
                        assetRecoveryMessage.clear();
                        completePendingAction = true;
                        break;
                    }
                    case SceneFileAction::RetryMissingAssets:
                        if (recoveringAssets)
                        {
                            recoveringAssets = false;
                            assetRecoveryMessage.clear();
                            completePendingAction = true;
                        }
                        break;

                    case SceneFileAction::OpenWithTextureFallback:
                        if (!textureRecoveryDetails.empty())
                        {
                            textureRecoveryDetails.clear();
                            pendingTexturePolicy = Assets::GltfTexturePolicy::SkipUnusableTextures;
                            completePendingAction = true;
                        }
                        break;

					case SceneFileAction::CancelPending:
                        recoveringAssets = false;
                        assetRecoveryMessage.clear();
                        textureRecoveryDetails.clear();
						pendingAction = PendingSceneAction::None;
						pendingOpenPath.clear();
						pendingProjectRoot.reset();
						pendingSample = false;
                    pendingTexturePolicy.reset();
						sceneFileMessage.clear();
						break;

					case SceneFileAction::None:
						break;
					}

					if (completePendingAction)
					{
						if (pendingAction == PendingSceneAction::Close)
						{
							exitRequested = true;
						}
						else if (
							pendingAction == PendingSceneAction::New)
						{
                            const auto bundledAssets = BundledAssetDirectory();
                            EditorSession replacement = m_EditorSession->PrepareSample(
                                bundledAssets / "scenes" / "Default.scene.json",
                                bundledAssets.parent_path());

                            m_Renderer.LoadSceneModels(replacement.ProjectRoot(), replacement.Scene().Objects(),
                                ResolveSceneEnvironment(replacement.Scene().RenderingSettings(),
                                    replacement.ProjectRoot(), BundledAssetDirectory() / "environments"), {}, std::nullopt, false,
                                [&] { replacement.ResetChangeBaseline(); },
                                replacement.Scene().RenderingSettings().backgroundFaceSize);

							// Keep the EditorSession and its SandboxScene
							// at their existing addresses.
							*m_EditorSession = std::move(replacement);
							sceneNavigationResetRequested = true;
                            m_DebugUI.ResetSceneControls();
                            cameraRestoreRequest.reset();

							selection.Clear();
							transformEditor.ClearHistory();
							inspectorPanel.Reset();
							lightPickTargets.clear();
							cameraFramingRequested = true;

							pendingAction = PendingSceneAction::None;
							sceneFileMessage = "New scene created.";
                            Core::LogInfo(sceneFileMessage);
						}
						else if (pendingAction == PendingSceneAction::Open)
						{
							openAfterFrame = true;
						}
					}
				}
				catch (const std::exception& exception)
				{
                    const bool saveFailed = fileRequest.action == SceneFileAction::Save ||
                        fileRequest.action == SceneFileAction::SaveAs || fileRequest.action == SceneFileAction::SaveAndContinue;
                    sceneFileMessage = saveFailed
                        ? "Scene not saved; previous destination remains unchanged: " + std::string{exception.what()}
                        : exception.what();
					Core::LogError(sceneFileMessage);
				}
			}

			m_Renderer.ClearWindow(
				static_cast<std::uint32_t>(framebufferExtent.width),
				static_cast<std::uint32_t>(framebufferExtent.height));

            if (!presentationMode) screenshotTools.DrawFeedback();
			m_DebugUI.EndFrame();
            screenshotTools.EndFrame(m_Renderer.SceneColorTexture(),static_cast<std::uint32_t>(framebufferExtent.width),
                static_cast<std::uint32_t>(framebufferExtent.height),viewport.IsDrawable());

			m_Window.SwapBuffers();
#ifdef FORGESIM_WINDOWS_EXPORT
            if (exportRequested)
            {
                try
                {
                    const auto startup = Platform::ShowFileDialog(m_Window, Platform::FileDialogMode::Open,
                        {.defaultDirectory = m_EditorSession->DefaultSceneDirectory(),
                         .suggestedFileName = {}, .title = L"Choose saved startup scene",
                         .filterName = L"ForgeSim scenes", .filterPattern = L"*.json", .defaultExtension = {}});
                    if (startup)
                    {
                        const auto destination = Platform::ShowFileDialog(m_Window, Platform::FileDialogMode::SelectFolder,
                            {.defaultDirectory = startup->parent_path(), .suggestedFileName = {},
                             .title = L"Choose parent folder for the Windows x64 build", .defaultExtension = {}});
                        if (destination)
                        {
                            const auto app = BundledAssetDirectory().parent_path();
                            const auto root = m_EditorSession->ScenePath() &&
                                std::filesystem::equivalent(*startup, *m_EditorSession->ScenePath())
                                ? m_EditorSession->ProjectRoot()
                                : ResolveSceneAssetRoot(*startup, sceneOpenRoot.Override(), app).root;
                            const auto output = ExportWindowsPlayer(*startup, root, *destination, app);
                            buildResult = "Built " + output.string();
                            Core::LogInfo(buildResult);
                            showBuildResult = true;
                        }
                    }
                }
                catch (const std::exception& error)
                {
                    buildResult = std::string("Build failed: ") + error.what();
                    Core::LogError(buildResult);
                    showBuildResult = true;
                }
                static_cast<void>(timer.Restart());
            }
#endif
            if (transferAfterFrame)
            {
                bool committed = false;
                try
                {
                    const auto& request = *transferAfterFrame;
                    const auto currentDestination = ResolveSceneTransferDestination(
                        request.destination.scenePath, m_EditorSession->ProjectRoot());
                    if (currentDestination.createManifest != request.destination.createManifest ||
                        !std::filesystem::equivalent(currentDestination.root, request.destination.root))
                        throw std::runtime_error("Destination project changed. Choose Save As again.");
                    if (IsApplicationAssetRoot(currentDestination.root, BundledAssetDirectory().parent_path()))
                        throw std::runtime_error("Destination project resolves into the application directory.");
                    auto staged = StageSceneAssetTransfer(request.document,
                        request.plan.sourceRoot, request.destination.root);
                    if (request.destination.createManifest) staged.CreateProjectManifest();
                    EditorSession replacement(staged.Document(), request.destination.root, request.destination.scenePath);
                    const auto savedMessage = "Scene saved: " + request.destination.scenePath.string();
                    const auto drawProgress = [this](const Assets::GltfLoadProgress& progress)
                    { PresentLoadingFrame(m_Window, m_DebugUI, progress); };
                    m_Renderer.LoadSceneModels(replacement.ProjectRoot(), replacement.Scene().Objects(),
                        ResolveSceneEnvironment(replacement.Scene().RenderingSettings(), replacement.ProjectRoot(),
                            BundledAssetDirectory() / "environments"), drawProgress, std::nullopt, false,
                        [&]
                        {
                            // Resources are fully prepared; a save failure leaves old GPU
                            // bindings, editor state and history intact. No throwing work
                            // remains in the authored-state commit after the file is saved.
                            replacement.ResetChangeBaseline();
                            SaveSceneDocument(replacement.Scene().ToDocument(), request.destination.scenePath, request.destination.root);
                            *m_EditorSession = std::move(replacement);
                            staged.Commit();
                            committed = true;
                            resumePendingAfterTransfer = request.continuePending;
                            transformEditor.ClearHistory();
                        }, replacement.Scene().RenderingSettings().backgroundFaceSize);
                    inspectorPanel.Reset();
                    lightPickTargets.clear();
                    sceneFilePanel.RefreshAssets();
                    m_DebugUI.RefreshEnvironmentInput();
                    sceneFileMessage = savedMessage;
                    Core::LogInfo(sceneFileMessage);
                    resumePendingAfterTransfer = request.continuePending;
                }
                catch (const std::exception& error)
                {
                    sceneFileMessage = committed
                        ? "Scene saved; editor refresh reported: " + std::string{error.what()}
                        : "Scene not saved; active scene and previous destination remain unchanged: " + std::string{error.what()};
                    Core::LogError(sceneFileMessage);
                }
                static_cast<void>(timer.Restart());
            }

            if (backgroundFaceSizeAfterFrame)
            {
                try
                {
                    auto settings = scene.RenderingSettings();
                    settings.backgroundFaceSize = *backgroundFaceSizeAfterFrame;
                    EditorSession replacement = *m_EditorSession;
                    if (const auto error = replacement.Scene().TrySetRenderingSettings(settings))
                        throw std::invalid_argument(std::string{error->message});
                    m_Renderer.SetEnvironmentBackgroundFaceSize(settings.backgroundFaceSize,
                        [this](const Assets::GltfLoadProgress& progress) { PresentLoadingFrame(m_Window, m_DebugUI, progress); });
                    *m_EditorSession = std::move(replacement);
                    sceneFileMessage = "HDR background resolution applied: " + std::to_string(settings.backgroundFaceSize) +
                        " pixels per face. Save the scene to keep it.";
                    Core::LogInfo(sceneFileMessage);
                }
                catch (const std::exception& error)
                {
                    sceneFileMessage = "Background resolution unchanged: " + std::string{error.what()};
                    Core::LogError(sceneFileMessage);
                }
                static_cast<void>(timer.Restart());
            }

            if (browseEnvironmentAfterFrame)
            {
                try
                {
                    const auto& root = m_EditorSession->ProjectRoot();
                    const auto selected = Platform::ShowFileDialog(m_Window, Platform::FileDialogMode::Open,
                        Platform::FileDialogSpecification{
                            .defaultDirectory = root,
                            .suggestedFileName = {},
                            .title = L"Choose environment HDR image",
                            .filterName = L"Radiance HDR images",
                            .filterPattern = L"*.hdr",
                            .defaultExtension = L"hdr",
                            .purpose = Platform::FileDialogPurpose::EnvironmentImage});
                    if (selected)
                    {
                        ImportEnvironmentImage(*selected, root, [&](const std::string& asset)
                        {
                            auto settings = scene.RenderingSettings();
                            settings.environmentSource = SceneEnvironmentSource::ProjectAsset;
                            settings.environmentAsset = asset;
                            applyEnvironment(settings);
                        }, BundledAssetDirectory().parent_path());
                        sceneFilePanel.RefreshAssets();
                        m_DebugUI.RefreshEnvironmentInput();
                        sceneFileMessage = "Environment applied. Save the scene to keep it.";
                        Core::LogInfo(sceneFileMessage);
                    }
                }
                catch (const std::exception& error)
                {
                    sceneFileMessage = "Cannot apply environment image: " + std::string{error.what()};
                    Core::LogError(sceneFileMessage);
                }
                static_cast<void>(timer.Restart());
            }

            if(screenshotTools.TakeDirectoryRequest())
            {
                try
                {
                    const auto directory=Platform::ShowFileDialog(m_Window,Platform::FileDialogMode::SelectFolder,
                        Platform::FileDialogSpecification{.defaultDirectory=screenshotTools.Directory(),.suggestedFileName={},
                            .title=L"Choose screenshot output folder",.defaultExtension={}});
                    if(directory) screenshotTools.SetDirectory(*directory);
                }
                catch(const std::exception& error) { Core::LogError(std::string{"Cannot change screenshot folder: "}+error.what()); }
                static_cast<void>(timer.Restart());
            }
			if (startupStart && !firstFramePresented && framebufferExtent.width > 0 && framebufferExtent.height > 0)
			{
				firstFramePresented = true;
				const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
					std::chrono::steady_clock::now() - *startupStart).count();
				Core::LogInfo("Startup through first editor buffer swap: " + std::to_string(elapsed) + " ms");
			}

            if (deleteSubtreeAfterFrame && transformEditor.DeleteSelection(scene, *deleteSubtreeAfterFrame))
            {
                selection = std::move(*deleteSubtreeAfterFrame);
                refreshNodeBounds();
                inspectorPanel.Reset();
                lightPickTargets.clear();
                sceneFileMessage = "Scene hierarchy deleted. Undo restores it.";
            }

            if (exportNodeAfterFrame || exportObjectAfterFrame)
            {
                std::optional<std::filesystem::path> createdDirectory;
                try
                {
                    const auto& root = m_EditorSession->ProjectRoot();
                    if (IsApplicationAssetRoot(root, BundledAssetDirectory().parent_path()))
                        throw std::runtime_error("Save the scene to a writable project before exporting.");
                    const auto* target = exportNodeAfterFrame ? &*exportNodeAfterFrame : nullptr;
                    const auto* object = scene.FindObject(target ? target->objectId : *exportObjectAfterFrame);
                    if (!object || (target && object->modelPath != target->modelReference) || !object->detachedModel ||
                        !object->sourceRevision || object->unresolvedSourceOverrides)
                        throw std::runtime_error("Select a verified detached model or one of its nodes.");
                    if (std::ranges::any_of(object->displacement, [](const auto& entry) { return entry.second.enabled; }))
                        throw std::runtime_error("Disable material displacement before exporting this model.");

                    const auto modelPath = root / std::filesystem::path{
                        std::u8string{object->modelPath.begin(), object->modelPath.end()}};
                    Assets::GltfImportOptions options;
                    options.texturePolicy = m_Renderer.TexturePolicy();
                    const auto source = Assets::LoadGltfScene(modelPath, options);
                    if (source.sourceRevision != object->sourceRevision)
                        throw std::runtime_error("The detached asset changed on disk. Reopen the scene before exporting.");
                    const ModelNodeQuery query{source};
                    const auto exportBounds = target ? query.WorldBounds(target->nodeIndex, glm::mat4{1}, object->nodeOverrides)
                        : query.ModelBounds(object->nodeOverrides);
                    if (!exportBounds) throw std::runtime_error("Select a model or node with visible geometry.");

                    const auto evaluated = query.Evaluate(object->nodeOverrides);
                    std::vector<Assets::ModelSubtreeNode> visible;
                    std::vector<std::size_t> roots;
                    for (std::size_t index = 0; index < source.nodes.size(); ++index)
                    {
                        const auto* nodeInfo = query.Find(index);
                        if (!nodeInfo || (target && !query.Contains(target->nodeIndex, index)) ||
                            query.IsSuppressed(index, object->nodeOverrides))
                            continue;
                        const bool isRoot = target ? index == target->nodeIndex : !nodeInfo->parent;
                        if (isRoot) roots.push_back(index);
                        const auto matrix = isRoot ? evaluated[index] :
                            nodeInfo->localTransform * NodeOverrideMatrix(object->nodeOverrides, index);
                        auto& node = visible.emplace_back(Assets::ModelSubtreeNode{.index = index, .transform = {}});
                        std::copy_n(glm::value_ptr(matrix), node.transform.size(), node.transform.begin());
                    }
                    auto name = target ? source.nodes.at(target->nodeIndex).name : object->name;
                    if (target && name.empty()) name = "Node " + std::to_string(target->nodeIndex);
                    auto receipt = Assets::SaveModelNodes(modelPath, root, roots, visible, name);
                    createdDirectory = std::move(receipt.createdDirectory);
                    static_cast<void>(Assets::LoadGltfScene(root / receipt.relativeModel, options));
                    createdDirectory.reset();
                    sceneFilePanel.RefreshAssets();
                    sceneFilePanel.RevealAsset(root / receipt.relativeModel);
                    sceneFileMessage = "Model asset saved to " + Editor::AssetBrowserText(receipt.relativeModel);
                }
                catch (const std::exception& error)
                {
                    if (createdDirectory)
                    {
                        std::error_code ignored;
                        std::filesystem::remove_all(*createdDirectory, ignored);
                    }
                    sceneFileMessage = std::string{"Could not save model asset: "} + error.what();
                    Core::LogError(sceneFileMessage);
                }
                static_cast<void>(timer.Restart());
            }

            if (extractNodeAfterFrame)
            {
                const auto& [target, name] = *extractNodeAfterFrame;
                const auto* object = scene.FindObject(target.objectId);
                const auto* query = object ? m_Renderer.InspectObjectNodes(*object) : nullptr;
                if (query && transformEditor.ExtractNode(scene, selection, target, *query, name))
                {
                    refreshNodeBounds();
                    inspectorPanel.Reset();
                    sceneFileMessage = "Model subtree copied to a scene object. Undo removes the copy.";
                }
                else sceneFileMessage = "Extraction requires a visible mesh subtree with mesh-free ancestors.";
            }

            if (deleteNodeAfterFrame || restoreNodeAfterFrame)
            {
                const bool suppress = deleteNodeAfterFrame.has_value();
                const auto& target = suppress ? *deleteNodeAfterFrame : *restoreNodeAfterFrame;
                const auto* object = scene.FindObject(target.objectId);
                const auto* query = object ? m_Renderer.InspectObjectNodes(*object) : nullptr;
                if (query && query->Find(target.nodeIndex) &&
                    transformEditor.SetNodeSuppressed(scene, selection, target, suppress))
                {
                    refreshNodeBounds();
                    inspectorPanel.Reset();
                    sceneFileMessage = suppress ? "Model node removed from this instance. Undo restores it."
                        : "Model node removal reverted.";
                }
                else sceneFileMessage = suppress ? "The selected model node could not be removed."
                    : "The selected model node could not be restored.";
            }

            if (detachAfterFrame)
            {
                std::optional<std::filesystem::path> copiedDirectory;
                std::vector<std::filesystem::path> copiedHeights;
                try
                {
                    const auto& root = m_EditorSession->ProjectRoot();
                    if (IsApplicationAssetRoot(root, BundledAssetDirectory().parent_path()))
                        throw std::runtime_error("Save the scene to a writable project before detaching a model.");
                    const auto* original = scene.FindObject(*detachAfterFrame);
                    if (!original || original->detachedModel || original->unresolvedSourceOverrides ||
                        !original->sourceRevision)
                        throw std::runtime_error("Select a linked model with a verified source.");
                    const auto pathFromReference = [](const std::string& reference)
                    {
                        return std::filesystem::path{std::u8string{reference.begin(), reference.end()}};
                    };
                    auto copy = Assets::CopyModelAssets(root / pathFromReference(original->modelPath), root,
                        Assets::ModelCopyMode::DetachedSnapshot);
                    copiedDirectory = std::move(copy.createdDirectory);

                    EditorSession replacement = *m_EditorSession;
                    auto& detached = *replacement.Scene().FindObject(original->id);
                    detached.modelPath = Editor::AssetBrowserText(copy.relativeModel);
                    detached.detachedModel = true;
                    copiedHeights.reserve(detached.displacement.size());
                    for (auto& [material, height] : detached.displacement)
                    {
                        if (height.heightAsset.empty()) continue;
                        const auto source = std::filesystem::canonical(root / pathFromReference(height.heightAsset));
                        const auto relative = source.lexically_relative(root);
                        if (relative.empty() || relative.is_absolute() || *relative.begin() == "..")
                            throw std::runtime_error("A height image resolves outside the active project.");
                        auto target = (root / copy.relativeModel).parent_path() / ("detached-height-" + std::to_string(material) + ".png");
                        while (std::filesystem::exists(target)) target.replace_filename(target.stem().native() +
                            std::filesystem::path{"-copy.png"}.native());
                        std::filesystem::copy_file(source, target);
                        copiedHeights.push_back(std::move(target));
                        height.heightAsset = Editor::AssetBrowserText(copiedHeights.back().lexically_relative(root));
                    }

                    const auto preparedRevision = detached.sourceRevision;
                    const auto index = static_cast<std::size_t>(original - scene.Objects().data());
                    const bool visible = scene.IsObjectVisible(original->id);
                    const auto drawProgress = [this](const Assets::GltfLoadProgress& progress)
                    { PresentLoadingFrame(m_Window, m_DebugUI, progress); };
                    m_Renderer.LoadSceneModels(root, replacement.Scene().Objects(),
                        ResolveSceneEnvironment(scene.RenderingSettings(), root, BundledAssetDirectory() / "environments"),
                        drawProgress, std::nullopt, true, [&]
                        {
                            if (detached.sourceRevision != preparedRevision || detached.unresolvedSourceOverrides)
                                throw std::runtime_error("The source changed on disk. Reopen the scene before detaching.");
                            ObjectBatchEdit edit;
                            edit.beforeSelection = selection;
                            edit.afterSelection = selection;
                            edit.edits.emplace_back(ObjectRemovalEdit{*original, index, visible});
                            edit.edits.emplace_back(ObjectCreationEdit{detached, index, visible});
                            transformEditor.RecordObjectEdits(std::move(edit));
                        }, scene.RenderingSettings().backgroundFaceSize);
                    *m_EditorSession = std::move(replacement);
                    copiedDirectory.reset();
                    copiedHeights.clear();
                    sceneFilePanel.RefreshAssets();
                    inspectorPanel.Reset();
                    sceneFileMessage = "Model detached. Save the scene to keep the independent copy.";
                }
                catch (const std::exception& error)
                {
                    if (copiedDirectory)
                    {
                        std::error_code cleanupError;
                        std::filesystem::remove_all(*copiedDirectory, cleanupError);
                        if (cleanupError) Core::LogError("Could not remove failed detached model copy.");
                    }
                    for (const auto& path : copiedHeights)
                    {
                        std::error_code cleanupError;
                        std::filesystem::remove(path, cleanupError);
                    }
                    sceneFileMessage = std::string{"Could not detach model: "} + error.what();
                    Core::LogError(sceneFileMessage);
                }
                static_cast<void>(timer.Restart());
            }

            if (importAfterFrame)
            {
                std::optional<std::filesystem::path> copiedDirectory;
                bool importCommitted = false;
                try
                {
                    const auto dropPosition = droppedModel ? std::optional{ModelDropPosition(
                        Renderer::CreateViewportRay(viewport.cursorPixels.x, viewport.cursorPixels.y,
                            viewport.framebufferExtent.width, viewport.framebufferExtent.height, view, projection),
                        camera.Position(), camera.ForwardDirection())} : std::nullopt;
                    if (copyModelAfterFrame)
                    {
                        auto copied = Assets::CopyModelAssets(*importAfterFrame, m_EditorSession->ProjectRoot());
                        copiedDirectory = std::move(copied.createdDirectory);
                        importAfterFrame = m_EditorSession->ProjectRoot() / copied.relativeModel;
                    }
                    EditorSession replacement = m_EditorSession->PrepareImportModel(*importAfterFrame, true);
                    auto& imported = replacement.Scene().Objects().back();
                    const auto drawProgress = [this](const Assets::GltfLoadProgress& progress)
                    { PresentLoadingFrame(m_Window, m_DebugUI, progress); };
                    m_Renderer.LoadSceneModels(replacement.ProjectRoot(), replacement.Scene().Objects(),
                        ResolveSceneEnvironment(replacement.Scene().RenderingSettings(), replacement.ProjectRoot(),
                            BundledAssetDirectory() / "environments"), drawProgress, std::nullopt, true, {},
                        replacement.Scene().RenderingSettings().backgroundFaceSize);
                    const auto previous = scene.Objects();
                    if (dropPosition) imported.transform.position = *dropPosition;
                    else if (!previous.empty())
                    {
                        const auto existing = CalculateSceneBounds(previous, m_Renderer.ObjectLocalBounds());
                        const auto& importedBounds = *imported.localBounds;
                        const float gap = std::max(existing.maximum.x - existing.minimum.x,
                            importedBounds.maximum.x - importedBounds.minimum.x) * 0.1f;
                        imported.transform.position.x = existing.maximum.x + gap - importedBounds.minimum.x;
                    }
                    SceneSelection importedSelection;
                    importedSelection.SelectObject(imported.id);
                    ObjectBatchEdit edit;
                    edit.beforeSelection = selection;
                    edit.afterSelection = importedSelection;
                    edit.edits.emplace_back(ObjectCreationEdit{imported, scene.Objects().size(), true});
                    // Allocate the history entry before committing the prepared session.
                    // Renderer staging retains existing and history-referenced resources.
                    transformEditor.RecordObjectEdits(std::move(edit));
                    static_assert(std::is_nothrow_move_assignable_v<EditorSession>);
                    static_assert(std::is_nothrow_move_assignable_v<SceneSelection>);
                    *m_EditorSession = std::move(replacement);
                    selection = std::move(importedSelection);
                    importCommitted = true;
                    sceneFilePanel.RefreshAssets();
                    inspectorPanel.Reset();
                    lightPickTargets.clear();
                    // Preserve camera pose, clipping, controller speed, and existing history.
                    sceneFileMessage = "Model imported. Undo removes it. Save the scene to keep it.";
                }
                catch (const std::exception& error)
                {
                    if (copiedDirectory && !importCommitted)
                    {
                        std::error_code cleanupError;
                        std::filesystem::remove_all(*copiedDirectory, cleanupError);
                        if (cleanupError) Core::LogError("Could not remove failed model copy: " + copiedDirectory->string());
                    }
                    sceneFileMessage = "Model import failed: " + std::string(error.what());
                    Core::LogError(sceneFileMessage);
                }
                static_cast<void>(timer.Restart());
            }

			// The editor frame must end before beginning a loading frame.
			while (openAfterFrame)
			{
                openAfterFrame = false;
                const bool logLoadTimings = m_Renderer.LoadingDiagnostics();
                const auto loadStart = std::chrono::steady_clock::now();
                const auto logTiming = [&](std::string_view label, auto start)
                {
                    if (logLoadTimings)
                    {
                        const double milliseconds = std::chrono::duration<double, std::milli>(
                            std::chrono::steady_clock::now() - start).count();
                        Core::LogInfo(std::string(label) + ": " + std::to_string(milliseconds) + " ms");
                    }
                };
				try
				{
					const auto drawProgress = [this](const Assets::GltfLoadProgress& progress)
					{
						PresentLoadingFrame(m_Window, m_DebugUI, progress);
					};
					drawProgress({"Reading scene document", Assets::GltfProgressPhase::Started,
						0, std::nullopt, std::chrono::milliseconds{0}});
					// Read after Save and Continue, so opening the same
					// file uses the version that was just saved.
                    const auto documentStart = std::chrono::steady_clock::now();
					EditorSession replacement =
						pendingSample
							? m_EditorSession->PrepareSample(pendingOpenPath, pendingProjectRoot.value_or(sceneOpenRoot.Path()))
							: m_EditorSession->PrepareOpen(pendingOpenPath, pendingProjectRoot);
                    logTiming("Scene document loaded", documentStart);
                    const auto resourcesStart = std::chrono::steady_clock::now();

                    m_Renderer.LoadSceneModels(replacement.ProjectRoot(), replacement.Scene().Objects(),
                        ResolveSceneEnvironment(replacement.Scene().RenderingSettings(),
							replacement.ProjectRoot(), BundledAssetDirectory() / "environments"), drawProgress, pendingTexturePolicy, false,
                        [&] { replacement.ResetChangeBaseline(); },
                        replacement.Scene().RenderingSettings().backgroundFaceSize);
                    logTiming("Scene resources ready", resourcesStart);
                    restoreSavedOrbitRequested = true;

					// Empty scenes render no objects and can retain
					// the renderer's existing unused model resources.
					*m_EditorSession = std::move(replacement);
                    if (rememberRecoveredRoot &&
                        !SaveRecoveredSceneRoot(editorSettingsDirectory, pendingOpenPath, m_EditorSession->ProjectRoot()))
                    {
                        Core::LogWarning("Scene opened, but its recovered asset root could not be remembered.");
                    }
					sceneNavigationResetRequested = true;
					m_DebugUI.ResetSceneControls();
					cameraRestoreRequest.reset();

					selection.Clear();
					transformEditor.ClearHistory();
					inspectorPanel.Reset();
					lightPickTargets.clear();
					cameraFramingRequested = true;

					pendingAction = PendingSceneAction::None;
					pendingOpenPath.clear();
					pendingProjectRoot.reset();
					pendingSample = false;
                    pendingTexturePolicy.reset();
					sceneFileMessage = "Scene opened.";
                    Core::LogInfo("Scene loaded: " + m_EditorSession->DisplayName());
                    logTiming("Scene open completed", loadStart);
				}
                catch (const MissingSceneAssets& missing)
                {
                    if (tryRecoveredRoot)
                    {
                        tryRecoveredRoot = false;
                        const auto root = ReadRecoveredSceneRoot(editorSettingsDirectory, pendingOpenPath);
                        if (root && *root != missing.root)
                        {
                            pendingProjectRoot = *root;
                            openAfterFrame = true;
                            continue;
                        }
                    }
                    // Retain the requested scene/root and load options for retry.
                    // No replacement session or renderer resources were committed.
                    recoveringAssets = true;
                    assetRecoveryMessage = DescribeMissingSceneAssets(pendingOpenPath, missing);
                    missingModelReference.clear();
                    for (const auto& asset : missing.assets)
                        if (asset.field != "rendering.environment.asset")
                        {
                            missingModelReference = asset.reference;
                            missingHeightImage = asset.field.ends_with(".heightAsset");
                            break;
                        }
                    sceneFileMessage = "Scene assets are missing. Locate their folder or cancel.";
                    Core::LogWarning(sceneFileMessage);
                }
                catch (const Assets::GltfUnusableTextureCoordinates& error)
                {
                    textureRecoveryDetails = error.what();
                    sceneFileMessage = "Scene textures require fallback approval.";
                    Core::LogWarning(sceneFileMessage);
                }
				catch (const std::exception& exception)
				{
					pendingAction = PendingSceneAction::None;
					pendingOpenPath.clear();
					pendingProjectRoot.reset();
					pendingSample = false;
                    pendingTexturePolicy.reset();
					sceneFileMessage = exception.what();
					Core::LogError(sceneFileMessage);
                    logTiming("Scene open failed after", loadStart);
				}
			}
		}
	}

	void SandboxApplication::SaveScene(
		const std::filesystem::path& path)
	{
		m_EditorSession->SaveAs(
			std::filesystem::absolute(path));
	}

	std::optional<std::filesystem::path>
		SandboxApplication::ChooseScenePath(bool saving)
	{
		Platform::FileDialogSpecification specification;

		specification.defaultDirectory =
			m_EditorSession->DefaultSceneDirectory();

		specification.suggestedFileName =
			m_EditorSession->ScenePath()
			? m_EditorSession->ScenePath()->filename()
			: std::filesystem::path{ "Untitled.scene.json" };

		specification.title =
			saving ? L"Save ForgeSim Scene" : L"Open ForgeSim Scene";

		specification.filterName = L"ForgeSim scene files";
		specification.filterPattern = L"*.scene.json;*.json";
		specification.defaultExtension = L"scene.json";

		m_Window.SetCursorMode(Platform::CursorMode::Normal);

		return Platform::ShowFileDialog(
			m_Window,
			saving
			? Platform::FileDialogMode::Save
			: Platform::FileDialogMode::Open,
			specification);
	}
}
