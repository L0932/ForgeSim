add_library(ForgeSimEditorContracts INTERFACE)
add_library(ForgeSim::EditorContracts ALIAS ForgeSimEditorContracts)
target_sources(ForgeSimEditorContracts INTERFACE
    FILE_SET HEADERS
    BASE_DIRS include
    FILES
        include/ForgeSim/Editor/AssetBrowser.hpp
        include/ForgeSim/Editor/ModelAssetPayload.hpp
)
target_compile_features(ForgeSimEditorContracts INTERFACE cxx_std_20)

add_library(ForgeSimEditor STATIC)
add_library(ForgeSim::Editor ALIAS ForgeSimEditor)
target_sources(ForgeSimEditor
    PRIVATE
        src/AssetBrowser/AssetBrowserPanel.cpp
        src/AssetBrowser/AssetBrowserIcons.hpp
        src/AssetBrowser/AssetBrowserThumbnails.hpp
        src/Workspace/EditorWorkspace.cpp
        src/Workspace/EditorDockLayout.hpp
        src/Workspace/EditorTheme.cpp
        src/Workspace/EditorTheme.hpp
    PUBLIC
        FILE_SET HEADERS
        BASE_DIRS include
        FILES
            include/ForgeSim/Editor/AssetBrowserPanel.hpp
            include/ForgeSim/Editor/EditorWorkspace.hpp
)
target_link_libraries(ForgeSimEditor
    PUBLIC ForgeSim::EditorContracts
    PRIVATE ForgeSim::Assets ForgeSim::RendererOpenGL ForgeSim::PlatformGLFW ForgeSim::ImGui
            ForgeSim::Core nlohmann_json::nlohmann_json
)
forgesim_set_project_warnings(ForgeSimEditor)
set_target_properties(ForgeSimEditor PROPERTIES FOLDER "ForgeSim/Engine")
