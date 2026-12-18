add_executable(ForgeSimPlayer Main.cpp)
target_link_libraries(ForgeSimPlayer PRIVATE ForgeSim::SceneRuntime ForgeSim::Glad)
forgesim_set_project_warnings(ForgeSimPlayer)

# The scene and its model files stay in their project.
add_custom_target(ForgeSimPlayerAssets
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${PROJECT_SOURCE_DIR}/apps/Sandbox/assets/shaders"
        "$<TARGET_FILE_DIR:ForgeSimPlayer>/assets/shaders"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${PROJECT_SOURCE_DIR}/apps/Sandbox/assets/environments"
        "$<TARGET_FILE_DIR:ForgeSimPlayer>/assets/environments"
    VERBATIM
)
add_dependencies(ForgeSimPlayer ForgeSimPlayerAssets)
