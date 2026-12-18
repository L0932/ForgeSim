add_library(ForgeSimSceneRuntime STATIC
    ../Sandbox/SandboxPaths.cpp
    ../Sandbox/SandboxRenderer.cpp
    ../Sandbox/SandboxScene.cpp
    ../Sandbox/SceneBounds.cpp
    ../Sandbox/SceneEnvironment.cpp
    ../Sandbox/SceneCameraState.cpp
    ../Sandbox/SceneCameraFraming.cpp
    ../Sandbox/SceneCameraValidation.cpp
    ../Sandbox/SceneLightValidation.cpp
    ../Sandbox/SceneRenderingValidation.cpp
    ../Sandbox/ShaderFileMonitor.cpp
    ../Sandbox/FreeCameraController.cpp
    ../Sandbox/LightSubmission.cpp
    ../Sandbox/SandboxSceneDocument.cpp
    ../Sandbox/SceneDocumentIO.cpp
    ../Sandbox/SceneDocumentValidation.cpp
    ../Sandbox/SceneSerializer.cpp
    ../Sandbox/Transform.cpp
    ../Sandbox/SceneAssetRoot.cpp
    ScenePlayback.cpp
    ScenePlayback.hpp
    PlayerPackage.cpp
    PlayerPackage.hpp
)
add_library(ForgeSim::SceneRuntime ALIAS ForgeSimSceneRuntime)
target_include_directories(ForgeSimSceneRuntime PUBLIC . PRIVATE ../Sandbox)
target_compile_definitions(ForgeSimSceneRuntime PRIVATE GLM_ENABLE_EXPERIMENTAL)
target_link_libraries(ForgeSimSceneRuntime
    PUBLIC ForgeSim::PlatformGLFW
    PRIVATE ForgeSim::Assets ForgeSim::Core ForgeSim::Renderer ForgeSim::RendererOpenGL
            ForgeSim::Glad glm::glm-header-only nlohmann_json::nlohmann_json
)
forgesim_set_project_warnings(ForgeSimSceneRuntime)
