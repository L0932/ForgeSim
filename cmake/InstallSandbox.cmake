# Install only the application runtime, not engine development libraries.
install(
    TARGETS ForgeSimSandbox
    RUNTIME
        DESTINATION .
        COMPONENT SandboxRuntime
        CONFIGURATIONS Release RelWithDebInfo MinSizeRel
)

# The default template opens as an unsaved copy at startup and New Scene.
install(FILES
    "${PROJECT_SOURCE_DIR}/apps/Sandbox/assets/scenes/Default.scene.json"
    DESTINATION assets/scenes
    COMPONENT SandboxRuntime
    CONFIGURATIONS Release RelWithDebInfo MinSizeRel)

# Keep the template environment portable in installed/relocated applications.
install(FILES
    "${PROJECT_SOURCE_DIR}/apps/Sandbox/assets/environments/lonely_road_afternoon_puresky_4k.hdr"
    DESTINATION assets/environments
    COMPONENT SandboxRuntime
    CONFIGURATIONS Release RelWithDebInfo MinSizeRel)

# Explicitly select bundled samples, not arbitrary user documents.
install(
    FILES
        "${PROJECT_SOURCE_DIR}/apps/Sandbox/assets/scenes/DirectionalShadowTest.forgesim.json"
        "${PROJECT_SOURCE_DIR}/apps/Sandbox/assets/scenes/MaterialGallery.scene.json"
        "${PROJECT_SOURCE_DIR}/apps/Sandbox/assets/scenes/ChessBoard.scene.json"
    DESTINATION assets/scenes
    COMPONENT SandboxRuntime
    CONFIGURATIONS Release RelWithDebInfo MinSizeRel
)

# Keep the editor font and its redistribution license with the runtime.
install(
    FILES
        "${PROJECT_SOURCE_DIR}/apps/Sandbox/assets/fonts/Karla-Regular.ttf"
        "${PROJECT_SOURCE_DIR}/apps/Sandbox/assets/fonts/Karla-OFL.txt"
    DESTINATION assets/fonts
    COMPONENT SandboxRuntime
    CONFIGURATIONS Release RelWithDebInfo MinSizeRel
)

install(
    FILES "${PROJECT_SOURCE_DIR}/apps/Sandbox/assets/textures/ForgeSimIcon.png"
    DESTINATION assets/textures
    COMPONENT SandboxRuntime
    CONFIGURATIONS Release RelWithDebInfo MinSizeRel
)

# Install shaders from source rather than potentially stale build output.
install(
    DIRECTORY "${PROJECT_SOURCE_DIR}/apps/Sandbox/assets/shaders/"
    DESTINATION assets/shaders
    COMPONENT SandboxRuntime
    CONFIGURATIONS Release RelWithDebInfo MinSizeRel
    FILES_MATCHING
        PATTERN "*.vert"
        PATTERN "*.frag"
)

# Explicitly select bundled models. Do not package arbitrary local assets.
install(
    FILES
        "${PROJECT_SOURCE_DIR}/apps/Sandbox/assets/models/PbrMaterialGallery.glb"
        "${PROJECT_SOURCE_DIR}/apps/Sandbox/assets/models/ShadowTestCube.gltf"
        "${PROJECT_SOURCE_DIR}/apps/Sandbox/assets/models/chess_set_1k.glb"
        "${PROJECT_SOURCE_DIR}/apps/Sandbox/assets/models/chinese_tea_table_1k.glb"
        "${PROJECT_SOURCE_DIR}/apps/Sandbox/assets/models/TextureTransformTest.gltf"
        "${PROJECT_SOURCE_DIR}/apps/Sandbox/assets/models/BoxVertexColors.glb"
        "${PROJECT_SOURCE_DIR}/apps/Sandbox/assets/models/README.md"
    DESTINATION assets/models
    COMPONENT SandboxRuntime
    CONFIGURATIONS Release RelWithDebInfo MinSizeRel
)

install(
    FILES
        "${PROJECT_SOURCE_DIR}/apps/Sandbox/assets/environments/studio_small_01_4k.hdr"
        "${PROJECT_SOURCE_DIR}/apps/Sandbox/assets/environments/thatch_chapel_4k.hdr"
        "${PROJECT_SOURCE_DIR}/apps/Sandbox/assets/environments/lonely_road_afternoon_puresky_4k.hdr"
        "${PROJECT_SOURCE_DIR}/apps/Sandbox/assets/environments/README.md"
    DESTINATION assets/environments
    COMPONENT SandboxRuntime
    CONFIGURATIONS Release RelWithDebInfo MinSizeRel
)

# Collect redistributable compiler runtime libraries for MSVC builds.
if(MSVC)
    set(CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS_SKIP TRUE)
    set(CMAKE_INSTALL_DEBUG_LIBRARIES FALSE)

    include(InstallRequiredSystemLibraries)

    if(CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS)
        install(
            PROGRAMS ${CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS}
            DESTINATION .
            COMPONENT SandboxRuntime
            CONFIGURATIONS Release RelWithDebInfo MinSizeRel
        )
    endif()
endif()

install(
    FILES "${PROJECT_SOURCE_DIR}/docs/InstalledApplication.md"
    DESTINATION .
    RENAME README.md
    COMPONENT SandboxRuntime
    CONFIGURATIONS Release RelWithDebInfo MinSizeRel
)

install(
    FILES "${PROJECT_SOURCE_DIR}/THIRD_PARTY_NOTICES.md"
    DESTINATION .
    COMPONENT SandboxRuntime
    CONFIGURATIONS Release RelWithDebInfo MinSizeRel
)

function(forgesim_install_notice dependency source_file)
    set_property(GLOBAL APPEND PROPERTY FORGESIM_NOTICE_FILES "${dependency}|${source_file}")
    if(NOT EXISTS "${source_file}")
        message(
            FATAL_ERROR
            "Missing ${dependency} notice: ${source_file}"
        )
    endif()

    install(
        FILES "${source_file}"
        DESTINATION "notices/${dependency}"
        COMPONENT SandboxRuntime
        CONFIGURATIONS Release RelWithDebInfo MinSizeRel
    )
endfunction()

forgesim_install_notice(
    glfw "${glfw_SOURCE_DIR}/LICENSE.md"
)

forgesim_install_notice(
    glm "${glm_SOURCE_DIR}/copying.txt"
)

forgesim_install_notice(
    cgltf "${cgltf_SOURCE_DIR}/LICENSE"
)

forgesim_install_notice(
    imgui "${imgui_SOURCE_DIR}/LICENSE.txt"
)

forgesim_install_notice(
    imguizmo "${imguizmo_SOURCE_DIR}/LICENSE"
)

forgesim_install_notice(
    stb "${stb_SOURCE_DIR}/LICENSE"
)

forgesim_install_notice(
    nlohmann_json "${nlohmann_json_SOURCE_DIR}/LICENSE.MIT"
)

forgesim_install_notice(
    glad "${PROJECT_SOURCE_DIR}/external/glad/LICENSE"
)

forgesim_install_notice(
    glad "${PROJECT_SOURCE_DIR}/external/glad/Apache-2.0.txt"
)

forgesim_install_notice(
    glad "${PROJECT_SOURCE_DIR}/external/glad/CC0-1.0.txt"
)

# Preserve the embedded Khronos platform-header notice.
forgesim_install_notice(
    glad "${PROJECT_SOURCE_DIR}/external/glad/include/KHR/khrplatform.h"
)

install(
    FILES "${PROJECT_SOURCE_DIR}/CHANGELOG.md"
    DESTINATION .
    COMPONENT SandboxRuntime
    CONFIGURATIONS Release RelWithDebInfo MinSizeRel
)

set(
    FORGESIM_RELEASE_NOTES
    "${PROJECT_SOURCE_DIR}/docs/releases/${FORGESIM_VERSION_STRING}.md"
)

if(EXISTS "${FORGESIM_RELEASE_NOTES}")
    install(
        FILES "${FORGESIM_RELEASE_NOTES}"
        DESTINATION .
        RENAME RELEASE_NOTES.md
        COMPONENT SandboxRuntime
        CONFIGURATIONS Release RelWithDebInfo MinSizeRel
    )
endif()

# Sample usage and distribution guidance accompany the installed application.
# Source-checkout links differ from paths inside the application package.
file(READ "${PROJECT_SOURCE_DIR}/docs/SampleScenes.md" FORGESIM_SAMPLE_GUIDE)
string(REPLACE "../apps/Sandbox/assets/" "assets/"
    FORGESIM_SAMPLE_GUIDE "${FORGESIM_SAMPLE_GUIDE}")
string(REPLACE "# ForgeSim Sample Scenes\n"
    "# ForgeSim Sample Scenes\n\nBundled with ForgeSim ${FORGESIM_VERSION_STRING}. Use the executable and assets from this same package.\n"
    FORGESIM_SAMPLE_GUIDE "${FORGESIM_SAMPLE_GUIDE}")
set(FORGESIM_INSTALLED_SAMPLE_GUIDE "${CMAKE_CURRENT_BINARY_DIR}/SampleScenes.md")
file(CONFIGURE OUTPUT "${FORGESIM_INSTALLED_SAMPLE_GUIDE}"
    CONTENT "${FORGESIM_SAMPLE_GUIDE}" @ONLY)
# Refresh the generated guide when its source changes without a CMake edit.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${PROJECT_SOURCE_DIR}/docs/SampleScenes.md")
install(FILES "${FORGESIM_INSTALLED_SAMPLE_GUIDE}"
    DESTINATION . COMPONENT SandboxRuntime
    CONFIGURATIONS Release RelWithDebInfo MinSizeRel)

# Explicit preview allowlist; never include arbitrary local screenshots.
install(FILES
    "${PROJECT_SOURCE_DIR}/apps/Sandbox/assets/previews/DirectionalShadows.png"
    "${PROJECT_SOURCE_DIR}/apps/Sandbox/assets/previews/MaterialGallery.png"
    "${PROJECT_SOURCE_DIR}/apps/Sandbox/assets/previews/ChessBoard.png"
    "${PROJECT_SOURCE_DIR}/apps/Sandbox/assets/previews/README.md"
    DESTINATION assets/previews COMPONENT SandboxRuntime
    CONFIGURATIONS Release RelWithDebInfo MinSizeRel)

# One manifest covers all bundled scenes and their portable asset references.
install(FILES "${PROJECT_SOURCE_DIR}/apps/Sandbox/ForgeSim.project.json"
    DESTINATION . COMPONENT SandboxRuntime
    CONFIGURATIONS Release RelWithDebInfo MinSizeRel)

install(FILES "${PROJECT_SOURCE_DIR}/docs/ProjectAssetRoots.md"
    DESTINATION . COMPONENT SandboxRuntime
    CONFIGURATIONS Release RelWithDebInfo MinSizeRel)

if(FORGESIM_ACCELERATE_PNG)
    forgesim_install_notice(libdeflate "${libdeflate_SOURCE_DIR}/COPYING")
endif()

forgesim_install_notice(lz4 "${forgesim_lz4_SOURCE_DIR}/lib/LICENSE")
