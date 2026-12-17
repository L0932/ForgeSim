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
    PUBLIC
        FILE_SET HEADERS
        BASE_DIRS include
        FILES include/ForgeSim/Editor/AssetBrowserPanel.hpp
)
target_link_libraries(ForgeSimEditor
    PUBLIC ForgeSim::EditorContracts
    PRIVATE ForgeSim::Assets ForgeSim::RendererOpenGL ForgeSim::PlatformGLFW ForgeSim::ImGui
)
forgesim_set_project_warnings(ForgeSimEditor)
set_target_properties(ForgeSimEditor PROPERTIES FOLDER "ForgeSim/Engine")
