#include "ScenePlayback.hpp"
#include "SandboxPaths.hpp"
#include "SandboxRenderer.hpp"
#include "SandboxScene.hpp"
#include "SceneAssetRoot.hpp"
#include "SceneBounds.hpp"
#include "SceneCameraFraming.hpp"
#include "SceneCameraState.hpp"
#include "SceneDocumentIO.hpp"
#include "SceneEnvironment.hpp"

#include <optional>
#include <vector>

namespace ForgeSim
{
    using namespace Sandbox;

    struct ScenePlayback::State
    {
        SandboxScene scene;
        std::optional<std::filesystem::path> environment;
        SandboxRenderer renderer;
        std::vector<SandboxObject> objects;
        DirectionalLight directional;
        std::vector<PointLight> points;
        std::vector<SpotLight> spots;
        SandboxRenderSettings settings;
        std::optional<SceneCameraFraming> navigation;

        State(const std::filesystem::path& path, const std::filesystem::path& root)
            : scene(LoadSceneDocument(path, root)),
              environment(ResolveSceneEnvironment(scene.RenderingSettings(), root,
                  BundledAssetDirectory() / "environments")),
              renderer(SandboxRendererSpecification{
                  .sceneFilename = {},
                  .environmentFilename = environment,
                  .backgroundFaceSize = scene.RenderingSettings().backgroundFaceSize}),
              directional(scene.MainDirectionalLight())
        {
            const auto& rendering = scene.RenderingSettings();
            renderer.LoadSceneModels(root, scene.Objects(), environment);

            // Visibility is static during playback, including inherited visibility.
            for (const auto& object : scene.Objects())
                if (scene.IsVisibleInHierarchy(object.id)) objects.push_back(object);
            directional.enabled &= scene.HasDirectionalLight() && scene.IsLightVisible(directional.id);
            for (const auto& light : scene.PointLights())
                if (scene.IsLightVisible(light.id)) points.push_back(light);
            for (const auto& light : scene.SpotLights())
                if (scene.IsLightVisible(light.id)) spots.push_back(light);

            settings.backgroundColor = rendering.backgroundColor;
            settings.exposure = rendering.exposure;
            settings.toneMapping = rendering.toneMapping;
            settings.environmentIntensity = rendering.environmentIntensity;
            settings.showEnvironmentBackground = rendering.showEnvironmentBackground;
            settings.flipEnvironmentVertically = rendering.flipEnvironmentVertically;
            settings.directionalShadows = rendering.directionalShadows;
            settings.showGrid = settings.showLights = settings.showDirectionalLightGuide = false;
            settings.selectionHighlight.enabled = false;
        }
    };

    ScenePlayback::ScenePlayback(const std::filesystem::path& scenePath,
        const std::optional<std::filesystem::path>& assetRoot)
    {
        const auto path = std::filesystem::absolute(scenePath);
        const auto root = ResolveSceneAssetRoot(path, assetRoot, path.parent_path());
        m_State = std::make_unique<State>(path, root.root);
    }

    ScenePlayback::~ScenePlayback() = default;

    void ScenePlayback::DrawFrame(Platform::GlfwWindow& window, float deltaSeconds)
    {
        auto& state = *m_State;
        const auto size = window.GetFramebufferExtent();
        if (!size.IsDrawable()) return;
        const float aspect = static_cast<float>(size.width) / static_cast<float>(size.height);
        if (!state.navigation)
        {
            state.navigation = state.objects.empty() ? CreateEmptySceneCameraFraming(aspect)
                : CreateSceneCameraFraming(CalculateSceneBounds(state.objects,
                    state.renderer.ObjectLocalBounds()), aspect);
            if (const auto& saved = state.scene.SavedCamera())
                state.navigation->camera = CreateSceneCamera(*saved);
            if (const auto speed = state.scene.CameraMovementSpeed())
                state.navigation->controller.SetMovementSpeed(*speed);
        }

        auto& [camera, controller] = *state.navigation;
        const auto& input = window.GetInputState();
        if (const auto mode = controller.RequestedCursorMode(input))
            window.SetCursorMode(*mode);
        static_cast<void>(controller.AdjustMovementSpeed(input.GetScrollDelta()));
        controller.Update(camera, input, deltaSeconds);

        state.settings.framebufferWidth = static_cast<std::uint32_t>(size.width);
        state.settings.framebufferHeight = static_cast<std::uint32_t>(size.height);
        state.renderer.Render(state.objects, {}, std::nullopt, camera.ViewMatrix(),
            camera.ProjectionMatrix(aspect), camera.Position(),
            SceneLightingView{state.directional, state.points, state.spots}, state.settings);
    }
}
