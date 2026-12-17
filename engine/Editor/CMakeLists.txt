add_library(ForgeSimEditor INTERFACE)
add_library(ForgeSim::Editor ALIAS ForgeSimEditor)

target_sources(ForgeSimEditor INTERFACE
    FILE_SET HEADERS
    BASE_DIRS include
    FILES include/ForgeSim/Editor/AssetBrowser.hpp
)
target_compile_features(ForgeSimEditor INTERFACE cxx_std_20)
