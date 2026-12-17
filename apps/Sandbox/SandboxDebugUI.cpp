#include "SandboxDebugUI.hpp"
#include "SceneBounds.hpp"
#include "EnvironmentBackgroundQuality.hpp"
#include "EditorSectionHeader.hpp"
#include "SceneViewportToolbar.hpp"
#include "SandboxScene.hpp"
#include "SandboxPaths.hpp"
#include "SceneCameraState.hpp"
#include "SandboxObject.hpp"
#include "SceneLightEditing.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <limits>
#include <stdexcept>
#include <string>

#include <glad/gl.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include <glm/trigonometric.hpp>

#include <ForgeSim/Assets/ImageLoader.hpp>
#include <ForgeSim/Build/Version.hpp>
#include <ForgeSim/Core/Log.hpp>
#include <ForgeSim/Core/RuntimeDiagnostics.hpp>
#include <ForgeSim/Platform/GlfwWindow.hpp>
#include <ForgeSim/Renderer/Bounds.hpp>
#include <ForgeSim/Renderer/PerspectiveCamera.hpp>

namespace ForgeSim::Sandbox
{
    void SandboxDebugUI::ResetSceneControls()
    {
        m_SelectedBookmark.clear();
        m_BookmarkName.fill(0);
        m_EnvironmentAsset.fill(0);
        m_EnvironmentInputInitialized = false;
        m_PresentationMessage.clear();
    }

	SandboxDebugUI::SandboxDebugUI(
		Platform::GlfwWindow& window)
	{
		IMGUI_CHECKVERSION();
		ImGui::CreateContext();

		ImGuiIO& io = ImGui::GetIO();
		io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;

		m_Workspace.Initialize(EditorSettingsDirectory(),
            BundledAssetDirectory() / "fonts" / "Karla-Regular.ttf");
        m_ViewportTools.Load(EditorSettingsDirectory() / "viewport-tools.json");


		if (!ImGui_ImplGlfw_InitForOpenGL(
			window.NativeHandle(),
			true))
		{
			ImGui::DestroyContext();

			throw std::runtime_error(
				"Failed to initialize the Dear ImGui "
				"GLFW backend.");
		}

		if (!ImGui_ImplOpenGL3_Init(
			"#version 460 core"))
		{
			ImGui_ImplGlfw_Shutdown();
			ImGui::DestroyContext();

			throw std::runtime_error(
				"Failed to initialize the Dear ImGui "
				"OpenGL backend.");
		}
	}

	TransformEditorUIState SandboxDebugUI::UpdateTransformEditorShortcuts(
		bool editingActive,
		bool navigationActive)
	{
		auto& state = m_TransformEditorState;

		state.undoRequested = false;
		state.redoRequested = false;

		const ImGuiIO& io = ImGui::GetIO();

		const bool operationShortcutsAllowed =
			!editingActive &&
			!navigationActive &&
			!io.WantTextInput &&
			!ImGui::IsAnyItemActive() &&
			!io.KeyCtrl &&
			!io.KeyAlt &&
			!io.KeyShift;

		if (operationShortcutsAllowed)
		{
			if (ImGui::IsKeyPressed(ImGuiKey_W, false))
			{
				state.operation = GizmoOperation::Translate;
			}
			else if (ImGui::IsKeyPressed(ImGuiKey_E, false))
			{
				state.operation = GizmoOperation::Rotate;
			}
			else if (ImGui::IsKeyPressed(ImGuiKey_R, false))
			{
				state.operation = GizmoOperation::Scale;
			}
			else if (ImGui::IsKeyPressed(ImGuiKey_X, false))
			{
				state.space =
					state.space == GizmoSpace::World
					? GizmoSpace::Local
					: GizmoSpace::World;
			}
		}


		// Let active UI controls handle their own keyboard input.
		if (!editingActive &&
			!ImGui::IsAnyItemActive() &&
			!io.WantTextInput &&
			io.KeyCtrl &&
			!io.KeyAlt)
		{
			const bool zPressed =
				ImGui::IsKeyPressed(ImGuiKey_Z, false);

			state.undoRequested =
				!io.KeyShift && zPressed;

			state.redoRequested =
				(io.KeyShift && zPressed) ||
				(!io.KeyShift &&
					ImGui::IsKeyPressed(ImGuiKey_Y, false));
		}

		return state;
	}


    TransformEditorUIState SandboxDebugUI::DrawTransformEditorToolbar(
        SceneViewportState& viewport, bool disabled)
    {
        if (viewport.IsDrawable() && m_ViewportTools.Draw(m_TransformEditorState,
            {viewport.position.x, viewport.position.y}, {viewport.size.x, viewport.size.y}, disabled))
            viewport.hovered = false;
        return m_TransformEditorState;
    }

	SandboxDebugUI::~SandboxDebugUI()
	{
		ImGui_ImplOpenGL3_Shutdown();
		ImGui_ImplGlfw_Shutdown();
		ImGui::DestroyContext();
	}

	bool SandboxDebugUI::DrawLoadingFrame(
		const Assets::GltfLoadProgress& progress, int width, int height,
		std::optional<std::string_view> error)
	{
		if (!m_LoadingIconAttempted)
		{
			m_LoadingIconAttempted = true;
			try
			{
				const auto image = Assets::LoadImage(
					BundledAssetDirectory() / "textures" / "ForgeSimIcon.png");
				// Match the display-encoded colors used by the ImGui UI.
				m_LoadingIcon.emplace(image.width, image.height, image.pixels,
					Renderer::OpenGL::TextureColorSpace::Linear);
			}
			catch (const std::exception& exception)
			{
				Core::LogInfo("Could not load the ForgeSim loading icon: " +
					std::string{exception.what()});
			}
		}

		glBindFramebuffer(GL_FRAMEBUFFER, 0);
		glViewport(0, 0, width, height);
		glClearColor(0.04f, 0.05f, 0.07f, 1.0f);
		glClear(GL_COLOR_BUFFER_BIT);

		ImGui_ImplOpenGL3_NewFrame();
		ImGui_ImplGlfw_NewFrame();
		ImGui::NewFrame();

		const auto* viewport = ImGui::GetMainViewport();
		ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Always, ImVec2{0.5f, 0.5f});
		ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
		ImGui::Begin("##StartupLoading", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground |
			ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings |
			ImGuiWindowFlags_NoDocking | (error ? ImGuiWindowFlags_None : ImGuiWindowFlags_NoInputs));
		// Use ImGui's logical size; framebuffer pixels may include DPI scaling.
		const float layoutScale = std::min({
			viewport->Size.x / 1280.0f,
			viewport->Size.y / 720.0f,
			2.0f
		});
		const float barWidth = 320.0f * layoutScale;
		const float barHeight = ImGui::GetFrameHeight() * layoutScale;
		if (m_LoadingIcon)
		{
			const float iconSize = barWidth * 0.5f;
			ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (barWidth - iconSize) * 0.5f);
			ImGui::Image(ImTextureRef{static_cast<ImTextureID>(m_LoadingIcon->Handle())},
				ImVec2{iconSize, iconSize});
			ImGui::Spacing();
		}
		else
		{
			ImGui::TextUnformatted("ForgeSim");
		}
		bool dismissed = false;
		if (error)
		{
			ImGui::TextUnformatted("Could not start ForgeSim");
			ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + barWidth);
			ImGui::TextUnformatted(error->data(), error->data() + error->size());
			ImGui::PopTextWrapPos();
			ImGui::Spacing();
			dismissed = ImGui::Button("Close");
		}
		else
		{
			const float fraction = progress.total && *progress.total > 0
				? static_cast<float>(progress.completed) / static_cast<float>(*progress.total)
				: -static_cast<float>(ImGui::GetTime());
			ImGui::ProgressBar(fraction, ImVec2{barWidth, barHeight}, "");
			std::string status{progress.stage};
			if (progress.total && *progress.total > 0)
				status += " (" + std::to_string(progress.completed) + "/" +
					std::to_string(*progress.total) + ")";
			ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + barWidth);
			ImGui::TextUnformatted(status.c_str());
			ImGui::PopTextWrapPos();
		}
		ImGui::End();
		ImGui::PopStyleVar();
		EndFrame();
		return dismissed;
	}

	void SandboxDebugUI::BeginFrame()
	{
		ImGui_ImplOpenGL3_NewFrame();
		ImGui_ImplGlfw_NewFrame();
		ImGui::NewFrame();

		if (!ImGui::GetIO().WantTextInput && !ImGui::IsAnyItemActive() &&
            ImGui::IsKeyPressed(
			ImGuiKey_F1,
			false))
		{
			m_IsVisible = !m_IsVisible;
		}
	}

    void SandboxDebugUI::Draw(const SandboxDebugUIContext& context)
    {
        const Core::RuntimeDiagnosticsSnapshot*
            diagnosticsSnapshot =
            context.diagnosticsSnapshot;

        const Renderer::PerspectiveCamera& camera =
            context.camera;

        if (!m_IsVisible)
        {
            return;
        }

        auto viewportDisplay = context.scene.RenderingSettings().viewport;

        ImGui::Begin(
            "ForgeSim Debug",
            &m_IsVisible);

        if (m_ResetSectionState)
        {
            // This window's tree/header state only: leave scene settings intact.
            // Clear nested sections too, even while their parents are closed.
            ImGui::GetStateStorage()->Clear();
            m_ResetSectionState = false;
        }

        ImGui::Text(
            "ForgeSim Sandbox %s",
            ForgeSim::Build::Version);

        ImGui::TextUnformatted(
            "Press F1 to show or hide this panel.");

        ImGui::Spacing();
        if (EditorSectionHeader("Viewport"))
        {
            ImGui::Checkbox(
                "Show reference grid",
                &viewportDisplay.showReferenceGrid);
            if (viewportDisplay.showReferenceGrid && context.referenceGridSpacing > 0)
                ImGui::Text("Grid spacing: %.6g m | Major: %.6g m", context.referenceGridSpacing,
                    context.referenceGridSpacing * 10);
            ImGui::TextDisabled("World grid: Y = 0 m");

            ImGui::Checkbox(
                "Show object bounds",
                &viewportDisplay.showObjectBounds);

            ImGui::Checkbox(
                "Show scene lights",
                &viewportDisplay.showSceneLights);

            ImGui::Spacing();
        }

        const auto reportAction = [&](auto&& action)
        {
            try
            {
                action();
                m_PresentationMessage.clear();
            }
            catch (const std::exception& error)
            {
                m_PresentationMessage = error.what();
            }
        };

        if (EditorSectionHeader("Camera"))
        {
            const glm::vec3& cameraPosition =
                camera.Position();

            const glm::vec3 cameraForward =
                camera.ForwardDirection();

            const glm::vec3 cameraTarget =
                cameraPosition + cameraForward;

            ImGui::Text(
                "Position (m): %.6g, %.6g, %.6g",
                cameraPosition.x,
                cameraPosition.y,
                cameraPosition.z);

            ImGui::Text(
                "Forward: %.3f, %.3f, %.3f",
                cameraForward.x,
                cameraForward.y,
                cameraForward.z);

            ImGui::BeginDisabled(context.cameraEditingDisabled);
            if (ImGui::Button("Reset fly speed to 10 m/s"))
            {
                if (context.stopFocusDistanceTracking) context.stopFocusDistanceTracking();
                static_cast<void>(context.scene.TrySetCameraMovementSpeed(std::nullopt));
                context.cameraController.SetMovementSpeed(10.0f);
            }
            float speed = context.effectiveFlySpeed;
            if (ImGui::SliderFloat("Current fly speed (m/s)", &speed, MinimumCameraMovementSpeed, MaximumCameraMovementSpeed,
                "%.8f", ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_AlwaysClamp))
            {
                if (context.stopFocusDistanceTracking) context.stopFocusDistanceTracking();
                if (!context.scene.TrySetCameraMovementSpeed(speed))
                    context.cameraController.SetMovementSpeed(speed);
            }
            bool adaptFocusSpeed = context.focusDistanceEnabled;
            if (ImGui::Checkbox("Adapt fly speed while focused (F)", &adaptFocusSpeed) && context.setFocusDistanceEnabled)
                context.setFocusDistanceEnabled(adaptFocusSpeed);
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Enable distance-aware speed when pressing F.\n"
                    "Press F again to restore the original fixed speed.\n"
                    "This preference applies to this editor session.");
            bool gridPrecision = context.gridPrecisionEnabled;
            if (ImGui::Checkbox("Grid speed", &gridPrecision) && context.setGridPrecisionEnabled)
                context.setGridPrecisionEnabled(gridPrecision);
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Optional precision for inspecting the grid without a selection.\n"
                    "Precision pace at small scales; normal speed at larger scales.\n"
                    "Enabled by default with a visible grid; session-only.\n"
                    "Toggle off, edit speed or use the wheel for fixed-speed navigation.");
            if (context.focusDistanceTracking || context.gridPrecisionEnabled)
            {
                ImGui::TextDisabled(context.focusDistanceTracking
                    ? "Distance-aware navigation to focused selection" : "Grid speed (visible grid only)");
                ImGui::Text("Saved base speed: %.6g m/s", context.cameraController.MovementSpeed());
                if (ImGui::Button("Use fixed speed") && context.stopFocusDistanceTracking)
                    context.stopFocusDistanceTracking();
            }
            ImGui::TextWrapped("F focuses the selection. When enabled, speed adapts to distance; F again restores the original fixed speed. Speed edits stop adaptation.");
            ImGui::TextWrapped("Fly speed is saved with the scene. Capture the viewpoint to save position and clipping; saved object orbit updates it automatically.");
            ImGui::TextDisabled("RMB + WASD to fly; wheel adjusts speed. Ctrl moves 10x slower.");
            ImGui::TextDisabled("Ctrl-click the speed slider to type a precise value.");
            float nearPlane = camera.NearClippingPlane();
            float farPlane = camera.FarClippingPlane();
            const bool nearChanged = ImGui::InputFloat("Near clip (m)", &nearPlane, 0.0f, 0.0f,
                "%.6f", ImGuiInputTextFlags_EnterReturnsTrue);
            const bool farChanged = ImGui::InputFloat("Far clip (m)", &farPlane, 0.0f, 0.0f,
                "%.3f", ImGuiInputTextFlags_EnterReturnsTrue);
            if ((nearChanged || farChanged) && std::isfinite(nearPlane) && std::isfinite(farPlane) &&
                nearPlane > 0.0f && farPlane > nearPlane)
            {
                auto changed = CaptureSceneCamera(camera, context.referenceViewport);
                changed.nearClippingPlane = nearPlane;
                changed.farClippingPlane = farPlane;
                context.cameraRestoreRequest = changed;
            }
            ImGui::TextDisabled("Press Enter to apply clipping. Require 0 < near < far.");
            if (ImGui::Button("Frame scene") && context.frameScene) context.frameScene();
            ImGui::SameLine();
            ImGui::BeginDisabled(!context.canFocusSelection || context.orbitActive);
            if (ImGui::Button("Toggle focus (F)") && context.focusSelection) context.focusSelection();
            ImGui::SetItemTooltip("Frame the selection, or restore the previous view. Unavailable during orbit.");
            ImGui::EndDisabled();
            ImGui::BeginDisabled(!context.canFocusSelection || (context.focusActive && !context.orbitActive));
            if (ImGui::Button(context.orbitActive ? "Exit orbit (Ctrl+F)" : "Orbit selection (Ctrl+F)") && context.toggleOrbit)
                context.toggleOrbit();
            ImGui::SetItemTooltip("RMB drag orbits; wheel zooms. Ctrl+F exits orbit and returns to the previous view.");
            ImGui::EndDisabled();
            bool savedOrbit = context.scene.RenderingSettings().orbitObjectId.has_value();
            ImGui::BeginDisabled(!context.canOrbitObject);
            if (ImGui::Checkbox("Orbit selected object", &savedOrbit) && context.setSavedObjectOrbit)
                context.setSavedObjectOrbit(savedOrbit);
            ImGui::SetItemTooltip("Ctrl+F and this checkbox toggle the same saved object orbit. Select one object to enable.");
            ImGui::EndDisabled();
            ImGui::Checkbox("Show selection highlight##Camera", &viewportDisplay.showSelectionHighlight);
            ImGui::SetItemTooltip("Control selection tint independently. Shift+H hides or shows both tint and gizmo.");
            ImGui::Checkbox("Show transform gizmo##Camera", &viewportDisplay.showTransformGizmo);
            ImGui::SetItemTooltip("Control transform handles independently. Shift+H hides or shows both tint and gizmo.");
            ImGui::EndDisabled();

            if (ImGui::Button("Copy camera pose", ImVec2(-1.0f, 0.0f)))
            {
                std::array<char, 512> cameraPose{};

                std::snprintf(
                    cameraPose.data(),
                    cameraPose.size(),
                    "glm::vec3{ %.3ff, %.3ff, %.3ff },\n"
                    "glm::vec3{ %.3ff, %.3ff, %.3ff },",
                    cameraPosition.x,
                    cameraPosition.y,
                    cameraPosition.z,
                    cameraTarget.x,
                    cameraTarget.y,
                    cameraTarget.z);

                ImGui::SetClipboardText(
                    cameraPose.data());
            }

            ImGui::Spacing();
            ImGui::Indent();

            if (EditorSectionHeader("Saved viewpoint"))
            {
                ImGui::BeginDisabled(context.cameraEditingDisabled);

                if (ImGui::Button("Capture current viewpoint", ImVec2(-1.0f, 0.0f)))
                {
                    const SceneCameraData saved = CaptureSceneCamera(
                        context.camera, context.referenceViewport);

                    if (const auto error = context.scene.TrySetSavedCamera(saved))
                    {
                        Core::LogError(
                            std::string{ "Cannot save viewpoint at 'camera." } +
                            std::string{ error->property } +
                            "': " +
                            std::string{ error->message });
                    }
                }

                ImGui::BeginDisabled(!context.scene.SavedCamera());

                if (ImGui::Button("Clear saved viewpoint", ImVec2(-1.0f, 0.0f)))
                {
                    context.scene.ClearSavedCamera();
                }

                ImGui::EndDisabled();
                ImGui::EndDisabled();

                ImGui::TextUnformatted(
                    context.scene.SavedCamera()
                    ? "Scene has a saved viewpoint."
                    : "Scene will use automatic framing.");

                ImGui::TextWrapped(
                    "Capture stores the current position, direction, and clipping. Then save the scene file.\nNormal scene saving retains the captured viewpoint; it does not capture your current view.");
            }

            if (EditorSectionHeader("Camera bookmarks"))
            {
                ImGui::BeginDisabled(context.cameraEditingDisabled);
                ImGui::InputText("Bookmark name", m_BookmarkName.data(), m_BookmarkName.size());
                if (ImGui::Button("Add bookmark"))
                {
                    reportAction([&]
                    {
                        context.scene.AddCameraBookmark(m_BookmarkName.data(),
                            CaptureSceneCamera(context.camera, context.referenceViewport));
                        m_SelectedBookmark = m_BookmarkName.data();
                    });
                }

                std::optional<std::size_t> requestedBookmark;
                if (ImGui::BeginCombo("Bookmarks",
                    m_SelectedBookmark.empty() ? "Select a bookmark" : m_SelectedBookmark.c_str()))
                {
                    const auto bookmarks = context.scene.CameraBookmarks();
                    for (std::size_t index = 0; index < bookmarks.size(); ++index)
                    {
                        ImGui::PushID(static_cast<int>(index));
                        if (ImGui::Selectable(bookmarks[index].name.c_str(),
                            bookmarks[index].name == m_SelectedBookmark))
                        {
                            requestedBookmark = index;
                        }
                        ImGui::PopID();
                    }
                    ImGui::EndCombo();
                }
                if (requestedBookmark)
                {
                    reportAction([&]
                    {
                        const auto& bookmark = context.scene.CameraBookmarks()[*requestedBookmark];
                        // Verify restoration before changing the active authored viewpoint.
                        static_cast<void>(CreateSceneCamera(bookmark.camera));
                        m_SelectedBookmark = bookmark.name;
                        context.scene.SelectCameraBookmark(*requestedBookmark);
                        context.cameraRestoreRequest = context.scene.SavedCamera();
                    });
                }

                const auto bookmarks = context.scene.CameraBookmarks();
                const auto selected = std::find_if(bookmarks.begin(), bookmarks.end(), [&](const auto& bookmark)
                {
                    return bookmark.name == m_SelectedBookmark;
                });
                ImGui::BeginDisabled(selected == bookmarks.end());
                if (ImGui::Button("Update bookmark from current view"))
                {
                    reportAction([&]
                    {
                        context.scene.UpdateCameraBookmark(
                            static_cast<std::size_t>(selected - bookmarks.begin()),
                            CaptureSceneCamera(context.camera, context.referenceViewport));
                    });
                }
                if (ImGui::Button("Delete bookmark"))
                {
                    reportAction([&]
                    {
                        context.scene.RemoveCameraBookmark(
                            static_cast<std::size_t>(selected - bookmarks.begin()));
                        m_SelectedBookmark.clear();
                    });
                }
                ImGui::EndDisabled();
                ImGui::EndDisabled();
                ImGui::TextWrapped("Selecting a bookmark also saves it as the active viewpoint. "
                    "Updating a bookmark changes its stored view; select it to make that view active.");
                if (const auto& saved = context.scene.SavedCamera(); saved && saved->referenceViewport)
                {
                    const auto extent = *saved->referenceViewport;
                    ImGui::Text("Reference viewport: %u x %u (aspect %.4f)",
                        extent.width, extent.height,
                        static_cast<double>(extent.width) / extent.height);
                    if (context.referenceViewport &&
                        (context.referenceViewport->width != extent.width ||
                            context.referenceViewport->height != extent.height))
                        ImGui::TextWrapped("Current viewport dimensions differ from the reference capture.");
                }
            }

            ImGui::Unindent();
        }

        SceneRenderingSettings rendering = context.scene.RenderingSettings();
        bool renderingChanged = false;

        if (EditorSectionHeader("Rendering"))
        {
            ImGui::BeginDisabled(context.cameraEditingDisabled);

            ImGui::BeginDisabled(
                rendering.showEnvironmentBackground);

            ImGui::TextWrapped("Fallback background color");
            ImGui::SetNextItemWidth(-1.0f);
            renderingChanged |= ImGui::ColorEdit3(
                "##Fallback background color",
                &rendering.backgroundColor.x,
                ImGuiColorEditFlags_Float);

            ImGui::EndDisabled();

            ImGui::TextWrapped("Display transform");
            ImGui::SetNextItemWidth(-1.0f);
            int toneMapping = static_cast<int>(rendering.toneMapping);
            if (ImGui::Combo("##DisplayTransform", &toneMapping, "ACES approximation\0Standard / sRGB\0"))
            {
                rendering.toneMapping = static_cast<SceneToneMapping>(toneMapping);
                renderingChanged = true;
            }
            if (rendering.toneMapping == SceneToneMapping::Standard)
                ImGui::TextWrapped("Standard clips highlights above 1; exposure and sRGB conversion still apply.");

            ImGui::TextWrapped("Exposure (multiplier)");
            ImGui::SetNextItemWidth(-1.0f);
            renderingChanged |= ImGui::SliderFloat(
                "##Exposure",
                &rendering.exposure,
                0.05f,
                5.0f,
                "%.2f",
                ImGuiSliderFlags_Logarithmic |
                ImGuiSliderFlags_AlwaysClamp);

            ImGui::TextWrapped("Environment intensity");
            ImGui::SetNextItemWidth(-1.0f);
            renderingChanged |= ImGui::SliderFloat(
                "##Environment intensity",
                &rendering.environmentIntensity,
                0.0f,
                2.0f,
                "%.2f",
                ImGuiSliderFlags_AlwaysClamp);

            ImGui::EndDisabled();
        }

        if (EditorSectionHeader("Anti-aliasing"))
        {
            ImGui::BeginDisabled(context.cameraEditingDisabled);
            ImGui::Checkbox("Enable FXAA", &m_FxaaSettings.enabled);
            ImGui::BeginDisabled(!m_FxaaSettings.enabled);
            ImGui::TextWrapped("Relative edge threshold");
            ImGui::SetNextItemWidth(-1.0f);
            ImGui::SliderFloat("##Relative edge threshold", &m_FxaaSettings.relativeContrastThreshold,
                0.0f, 1.0f, "%.4f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::TextWrapped("Minimum edge threshold");
            ImGui::SetNextItemWidth(-1.0f);
            ImGui::SliderFloat("##Minimum edge threshold", &m_FxaaSettings.minimumContrastThreshold,
                0.0f, 1.0f, "%.4f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::TextWrapped("Subpixel smoothing");
            ImGui::SetNextItemWidth(-1.0f);
            ImGui::SliderFloat("##Subpixel smoothing", &m_FxaaSettings.subpixelBlending,
                0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::EndDisabled();
            if (ImGui::Button("Reset FXAA settings", ImVec2(-1.0f, 0.0f)))
                m_FxaaSettings = Renderer::FxaaSettings{};

            ImGui::EndDisabled();
        }

        if (EditorSectionHeader("Directional shadows"))
        {
            ImGui::BeginDisabled(context.cameraEditingDisabled);

            renderingChanged |= ImGui::Checkbox(
                "Enable shadows",
                &rendering.directionalShadows.enabled);

            ImGui::BeginDisabled(
                !rendering.directionalShadows.enabled);

            renderingChanged |= ImGui::Checkbox(
                "Enable PCF",
                &rendering.directionalShadows.filteringEnabled);

            ImGui::TextWrapped("Minimum bias");
            ImGui::SetNextItemWidth(-1.0f);
            renderingChanged |= ImGui::SliderFloat(
                "##Minimum bias",
                &rendering.directionalShadows.minimumBias,
                0.0f,
                0.01f,
                "%.6f",
                ImGuiSliderFlags_AlwaysClamp);

            ImGui::TextWrapped("Slope bias");
            ImGui::SetNextItemWidth(-1.0f);
            renderingChanged |= ImGui::SliderFloat(
                "##Slope bias",
                &rendering.directionalShadows.slopeBias,
                0.0f,
                0.02f,
                "%.6f",
                ImGuiSliderFlags_AlwaysClamp);

            ImGui::EndDisabled();

            if (ImGui::Button("Reset shadow settings", ImVec2(-1.0f, 0.0f)))
            {
                rendering.directionalShadows =
                    DirectionalShadowSettings{};
                renderingChanged = true;
            }

            ImGui::EndDisabled();
        }

        if (renderingChanged)
        {
            if (const auto error =
                context.scene.TrySetRenderingSettings(rendering))
            {
                ImGui::TextWrapped(
                    "Cannot update rendering.%.*s: %.*s",
                    static_cast<int>(error->property.size()),
                    error->property.data(),
                    static_cast<int>(error->message.size()),
                    error->message.data());
            }
        }

        if (EditorSectionHeader("Environment asset"))
        {
            ImGui::BeginDisabled(context.cameraEditingDisabled);
            auto environmentSettings=context.scene.RenderingSettings();
            bool environmentPresentationChanged=ImGui::Checkbox("Show environment background",
                &environmentSettings.showEnvironmentBackground);
            environmentPresentationChanged |= ImGui::Checkbox("Flip environment vertically",
                &environmentSettings.flipEnvironmentVertically);
            ImGui::SetItemTooltip("Flip the HDRI vertically for the background, lighting and reflections. Save the scene to keep it.");
            if (environmentPresentationChanged)
            {
                if (const auto error=context.scene.TrySetRenderingSettings(environmentSettings))
                    m_PresentationMessage=std::string(error->message);
                else m_PresentationMessage="Environment display updated. Save the scene to keep it.";
            }
            ImGui::TextUnformatted("Background resolution");
            int backgroundIndex = 0;
            for (std::size_t i = 0; i < EnvironmentBackgroundQuality::SupportedFaceSizes.size(); ++i)
                if (EnvironmentBackgroundQuality::SupportedFaceSizes[i] == context.backgroundFaceSize)
                    backgroundIndex = static_cast<int>(i);
            ImGui::SetNextItemWidth(-1.0f);
            if (ImGui::Combo("##EnvironmentBackgroundResolution", &backgroundIndex,
                "512 pixels per face\0" "1024 pixels per face\0" "2048 pixels per face\0") && context.setBackgroundFaceSize)
                context.setBackgroundFaceSize(EnvironmentBackgroundQuality::SupportedFaceSizes[static_cast<std::size_t>(backgroundIndex)]);
            ImGui::SetItemTooltip("Higher resolutions preserve more HDR background detail and use more GPU memory.\n"
                "Lighting and reflection quality are independent. Save the scene to keep this setting.");
            if (context.activeBackgroundFaceSize != context.backgroundFaceSize)
            {
                ImGui::TextWrapped("Active background: %u pixels per face. The scene's selected resolution could not be applied.",
                    static_cast<unsigned>(context.activeBackgroundFaceSize));
                if (ImGui::Button("Retry background resolution") && context.setBackgroundFaceSize)
                    context.setBackgroundFaceSize(context.backgroundFaceSize);
            }
            if (!m_EnvironmentInputInitialized)
            {
                std::snprintf(m_EnvironmentAsset.data(), m_EnvironmentAsset.size(), "%s",
                    context.scene.RenderingSettings().environmentAsset.c_str());
                m_EnvironmentInputInitialized = true;
            }
            int environmentSource = static_cast<int>(context.scene.RenderingSettings().environmentSource);
            ImGui::TextWrapped("Source");
            ImGui::SetNextItemWidth(-1.0f);
            const bool environmentSourceChanged = ImGui::Combo("##Source", &environmentSource,
                "Bundled studio\0None\0Project HDR asset\0Bundled Sky\0");
            const auto rootBytes = context.projectRoot.generic_u8string();
            const std::string rootText{rootBytes.begin(), rootBytes.end()};
            ImGui::TextWrapped("Asset root: %s", rootText.c_str());
            if (ImGui::Button("Browse HDR image...") && context.browseEnvironment)
                context.browseEnvironment();
            ImGui::SetItemTooltip("Choose a Radiance .hdr image. Images outside the asset root are copied into its environments folder without overwriting files.");
            ImGui::TextWrapped("Project-relative HDR path");
            ImGui::SetNextItemWidth(-1.0f);
            ImGui::InputText("##Project-relative HDR path", m_EnvironmentAsset.data(), m_EnvironmentAsset.size());
            const bool applyEnvironment = ImGui::Button("Apply project HDR");
            if (environmentSourceChanged || applyEnvironment)
            {
                try
                {
                    auto settings = context.scene.RenderingSettings();
                    settings.environmentSource = applyEnvironment ? SceneEnvironmentSource::ProjectAsset
                        : static_cast<SceneEnvironmentSource>(environmentSource);
                    settings.environmentAsset = settings.environmentSource == SceneEnvironmentSource::ProjectAsset
                        ? std::string{ m_EnvironmentAsset.data() } : std::string{};
                    context.applyEnvironment(settings);
                    m_PresentationMessage = "Environment applied. Save the scene to keep it.";
                }
                catch (const std::exception& error)
                {
                    m_PresentationMessage = error.what();
                }
            }
            ImGui::TextWrapped("Paths are relative to the asset root shown above. Save the scene after applying an image.");
            ImGui::EndDisabled();
        }

        if (!m_PresentationMessage.empty())
            ImGui::TextWrapped("%s", m_PresentationMessage.c_str());

        if (EditorSectionHeader("Selection"))
        {
            ImGui::Checkbox("Show selection highlight", &viewportDisplay.showSelectionHighlight);
            ImGui::Checkbox("Show transform gizmo", &viewportDisplay.showTransformGizmo);
            ImGui::TextDisabled("Shift+H: hide/show both");

            ImGui::BeginDisabled(
                !viewportDisplay.showSelectionHighlight);

            ImGui::TextWrapped("Highlight color");
            ImGui::SetNextItemWidth(-1.0f);
            ImGui::ColorEdit3(
                "##Highlight color",
                &m_SelectionHighlightColor.x);

            ImGui::TextWrapped("Highlight strength");
            ImGui::SetNextItemWidth(-1.0f);
            ImGui::SliderFloat(
                "##Highlight strength",
                &m_SelectionHighlightStrength,
                0.0f,
                1.0f,
                "%.2f");

            ImGui::EndDisabled();
        }

        if (EditorSectionHeader("Scene scale"))
        {
            ImGui::TextUnformatted("1 world unit = 1 meter");
            if (context.scene.Objects().empty())
                ImGui::TextWrapped("No model geometry. The reference grid is a workspace aid.");
            else
            {
                const auto bounds = CalculateSceneBounds(context.scene.Objects(), context.modelBounds);
                const auto dimensions = BoundsDimensionsMeters(bounds);
                ImGui::TextWrapped("Scene AABB size (X/Y/Z, m): %.6g, %.6g, %.6g",
                    dimensions.x, dimensions.y, dimensions.z);
                ImGui::TextWrapped("Min (m): %.6g, %.6g, %.6g", bounds.minimum.x, bounds.minimum.y, bounds.minimum.z);
                ImGui::TextWrapped("Max (m): %.6g, %.6g, %.6g", bounds.maximum.x, bounds.maximum.y, bounds.maximum.z);
                ImGui::TextWrapped("Includes all objects, including hidden ones. Rotations and gaps between objects can enlarge these axis-aligned bounds.");
            }
        }

        if (EditorSectionHeader("Runtime Diagnostics"))
        {
            ImGui::Checkbox(
                "Enable runtime diagnostics",
                &m_RuntimeDiagnosticsEnabled);

            if (!m_RuntimeDiagnosticsEnabled)
            {
                ImGui::TextDisabled(
                    "Runtime diagnostics are disabled.");
            }
            else if (diagnosticsSnapshot == nullptr)
            {
                ImGui::TextDisabled(
                    "Collecting runtime diagnostics...");
            }
            else
            {
                const double droppedMilliseconds =
                    std::chrono::duration<double, std::milli>{
                        diagnosticsSnapshot->droppedSimulationTime
                }.count();

                ImGui::Text(
                    "Frame rate: %.1f FPS",
                    diagnosticsSnapshot
                    ->frameStatistics
                    .framesPerSecond);

                ImGui::Text(
                    "Average frame time: %.3f ms",
                    diagnosticsSnapshot
                    ->frameStatistics
                    .averageFrameTimeMilliseconds);

                ImGui::Text(
                    "Frames sampled: %llu",
                    static_cast<unsigned long long>(
                        diagnosticsSnapshot
                        ->frameStatistics
                        .frameCount));

                ImGui::Text(
                    "Fixed updates: %llu",
                    static_cast<unsigned long long>(
                        diagnosticsSnapshot
                        ->fixedUpdateCount));

                ImGui::Text(
                    "Catch-up limit events: %llu",
                    static_cast<unsigned long long>(
                        diagnosticsSnapshot
                        ->catchUpLimitedFrameCount));

                ImGui::Text(
                    "Dropped simulation time: %.3f ms",
                    droppedMilliseconds);
            }
        }

        if (viewportDisplay != context.scene.RenderingSettings().viewport)
        {
            auto settings = context.scene.RenderingSettings();
            settings.viewport = viewportDisplay;
            static_cast<void>(context.scene.TrySetRenderingSettings(settings));
        }

        ImGui::End();
    }

	void SandboxDebugUI::EndFrame()
	{
		ImGui::Render();

		ImGui_ImplOpenGL3_RenderDrawData(
			ImGui::GetDrawData());
	}

	bool SandboxDebugUI::BeginWorkspace(const std::function<void()>& drawMainToolbar, bool presentationMode)
	{
        const bool reset = m_Workspace.Draw(drawMainToolbar, presentationMode);
        if (reset)
        {
            m_IsVisible = true;
            m_ResetSectionState = true;
        }
        return reset;
	}


	bool SandboxDebugUI::WantsMouseCapture()
		const noexcept
	{
		return ImGui::GetIO().WantCaptureMouse;
	}

	bool SandboxDebugUI::WantsKeyboardCapture()
		const noexcept
	{
		return ImGui::GetIO().WantCaptureKeyboard;
	}

	bool SandboxDebugUI::RuntimeDiagnosticsEnabled()
		const noexcept
	{
		return m_RuntimeDiagnosticsEnabled;
	}

	const glm::vec3&
		SandboxDebugUI::SelectionHighlightColor()
		const noexcept
	{
		return m_SelectionHighlightColor;
	}

	float SandboxDebugUI::SelectionHighlightStrength()
		const noexcept
	{
		return m_SelectionHighlightStrength;
	}
}
